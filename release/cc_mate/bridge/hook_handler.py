#!/usr/bin/env python3
"""
CC_Mate Bridge - Claude Code Hook Handler

Two modes:
  --daemon          Run as persistent background process (keeps BLE/serial open)
  --event <name>    Forward stdin event to daemon via socket
  --demo            Run demo sequence

Hook commands in settings.json use: hook_handler.py --event <hook_type>
The script reads JSON from stdin and forwards it to the daemon.

Connection: BLE NUS (primary) or Serial COM (fallback)
  - ESP32-S3 only supports BLE, no Bluetooth SPP
  - BLE NUS does not create COM ports on Windows
  - bleak is used for BLE, pyserial for USB serial fallback
"""

import sys
import json
import time
import argparse
import socket
import os
import asyncio
import threading
import platform

try:
    from bleak import BleakClient, BleakScanner
    HAS_BLEAK = True
except ImportError:
    HAS_BLEAK = False

# BLE NUS (Nordic UART Service) UUIDs — must match firmware
NUS_SERVICE_UUID = "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
NUS_RX_UUID      = "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"  # Client writes to ESP32
NUS_TX_UUID      = "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"  # ESP32 notifies client

DAEMON_HOST = '127.0.0.1'
DAEMON_PORT = 5678

CONTEXT_WINDOW = 200000  # 200K tokens


def parse_transcript_usage(transcript_path):
    if not transcript_path or not os.path.exists(transcript_path):
        return None
    last_usage = None
    try:
        with open(transcript_path, 'r', encoding='utf-8') as f:
            for line in f:
                line = line.strip()
                if not line:
                    continue
                try:
                    entry = json.loads(line)
                except Exception:
                    continue
                msg = entry.get('message', {})
                usage = msg.get('usage')
                if usage and msg.get('role') == 'assistant':
                    last_usage = usage
    except Exception:
        return None
    if not last_usage:
        return None
    input_t = last_usage.get('input_tokens', 0)
    output_t = last_usage.get('output_tokens', 0)
    cache_t = last_usage.get('cache_read_input_tokens', 0)
    total = input_t + output_t + cache_t
    pct = min(100, int(total * 100 / CONTEXT_WINDOW))
    total_m = round(total / 1000000.0, 2)
    return {"context_pct": pct, "tokens_m": total_m}


def find_esp32_port():
    """Find ESP32 serial port (USB connection, for serial fallback)."""
    try:
        import serial.tools.list_ports
        ports = serial.tools.list_ports.comports()
        # Priority 1: Bluetooth SPP (CC_Mate)
        for p in ports:
            desc = (p.description or '').lower()
            hwid = (p.hwid or '').lower()
            if 'cc_mate' in desc or 'cc_mate' in hwid:
                return p.device
        # Priority 2: USB serial adapters
        for p in ports:
            desc = (p.description or '').lower()
            if 'esp32' in desc or 'cp210' in desc or 'ch340' in desc or 'silabs' in desc:
                return p.device
        # Priority 3: Any Bluetooth serial port
        for p in ports:
            desc = (p.description or '').lower()
            if 'bluetooth' in desc or 'bt' in desc:
                return p.device
        # Fallback: first available port
        if ports:
            return ports[0].device
    except Exception:
        pass
    return None


class BridgeDaemon:
    def __init__(self, port=None, baud=115200):
        self.port = port
        self.baud = baud
        self.ser = None  # serial connection (USB fallback)
        self.task_count = 0
        self.active_tools = 0
        self._last_heartbeat = time.time()

        # BLE state
        self._ble_client = None
        self._ble_connected = False
        self._ble_loop = None
        self._ble_thread = None

        # Connection mode tracking
        self._mode = None  # 'ble' or 'serial'

        self._connect()

    # ----------------------------------------------------------------
    # Connection: BLE (primary) then Serial (fallback)
    # ----------------------------------------------------------------

    def _connect(self):
        # If bleak not available, skip BLE
        if not HAS_BLEAK:
            print("[CC Mate] bleak not installed, BLE unavailable", file=sys.stderr)
        else:
            # Try BLE NUS first
            try:
                self._init_ble_loop()
                if self._connect_ble_sync(timeout=15):
                    self._mode = 'ble'
                    return
            except Exception as e:
                print(f"[CC Mate] BLE connect failed: {e}", file=sys.stderr)

        # If explicit COM port, try serial
        if self.port and self.port.upper().startswith('COM'):
            self._connect_serial()
            if self.ser and self.ser.is_open:
                self._mode = 'serial'
                return

        # Fallback: auto-detect serial port
        if not self.port:
            self.port = find_esp32_port()
        if self.port:
            self._connect_serial()
            if self.ser and self.ser.is_open:
                self._mode = 'serial'
                return

        print("[CC Mate] No connection established (BLE or serial)", file=sys.stderr)

    # ---- BLE ----

    def _init_ble_loop(self):
        """Start background asyncio event loop for BLE operations."""
        self._ble_loop = asyncio.new_event_loop()
        self._ble_thread = threading.Thread(target=self._run_ble_loop, daemon=True)
        self._ble_thread.start()

    def _run_ble_loop(self):
        asyncio.set_event_loop(self._ble_loop)
        self._ble_loop.run_forever()

    def _connect_ble_sync(self, timeout=15):
        """Connect via BLE from sync context."""
        future = asyncio.run_coroutine_threadsafe(self._connect_ble(), self._ble_loop)
        try:
            return future.result(timeout=timeout)
        except Exception as e:
            print(f"[CC Mate] BLE connect error: {e}", file=sys.stderr)
            return False

    async def _connect_ble(self):
        try:
            if self._ble_client and self._ble_client.is_connected:
                await self._ble_client.disconnect()

            # Find CC_Mate device
            device = await self._find_cc_mate()
            if not device:
                print("[CC Mate] BLE: CC_Mate not found in scan", file=sys.stderr)
                return False

            self._ble_client = BleakClient(device.address, timeout=10)
            await self._ble_client.connect()
            self._ble_connected = self._ble_client.is_connected
            if self._ble_connected:
                print(f"[CC Mate] BLE connected to {device.name or 'CC_Mate'} ({device.address})",
                      file=sys.stderr)
                # 连接成功后发送本机名称 (直接 await, 不能调 self.send 会死锁!)
                try:
                    hostname = platform.node() or "PC"
                    peer_msg = (json.dumps({"type": "peer", "name": hostname[:23]}) + '\n').encode('utf-8')
                    await self._write_ble(peer_msg)
                except Exception as e:
                    print(f"[CC Mate] BLE send peer name failed: {e}", file=sys.stderr)
            return self._ble_connected
        except Exception as e:
            print(f"[CC Mate] BLE connect failed: {e}", file=sys.stderr)
            self._ble_connected = False
            return False

    async def _find_cc_mate(self):
        """Scan for CC_Mate BLE device with multiple retries."""
        for attempt in range(3):
            timeout = 3 + attempt * 2  # 3s, 5s, 7s 递增
            devices = await BleakScanner.discover(timeout=timeout)
            # Priority: match by device name
            for d in devices:
                name = (d.name or '').lower()
                if 'cc_mate' in name:
                    return d
            # Fallback: match by NUS service UUID in advertisement
            for d in devices:
                uuids = d.metadata.get('uuids', []) if hasattr(d, 'metadata') else []
                for uuid in uuids:
                    if uuid.lower() == NUS_SERVICE_UUID.lower():
                        return d
            # Not found in this attempt, retry
            if attempt < 2:
                print(f"[CC Mate] BLE scan attempt {attempt+1} failed, retrying...", file=sys.stderr)
                await asyncio.sleep(1)
        return None

    async def _write_ble(self, data):
        """Write data to NUS RX characteristic in chunks."""
        chunk_size = 200  # conservative, within 247-byte MTU
        for i in range(0, len(data), chunk_size):
            chunk = data[i:i + chunk_size]
            await self._ble_client.write_gatt_char(NUS_RX_UUID, chunk, response=False)
            if i + chunk_size < len(data):
                await asyncio.sleep(0.02)

    async def _disconnect_ble(self):
        if self._ble_client and self._ble_client.is_connected:
            await self._ble_client.disconnect()
        self._ble_connected = False

    # ---- Serial (USB fallback) ----

    def _connect_serial(self):
        if not self.port:
            return
        try:
            import serial
            if self.ser and self.ser.is_open:
                self.ser.close()
            self.ser = serial.Serial(self.port, self.baud, timeout=1)
            time.sleep(0.5)
            print(f"[CC Mate] Serial connected to {self.port}", file=sys.stderr)
            # 连接成功后发送本机名称 (直接写入, 不经过 send)
            try:
                hostname = platform.node() or "PC"
                peer_line = (json.dumps({"type": "peer", "name": hostname[:23]}) + '\n').encode('utf-8')
                self.ser.write(peer_line)
                self.ser.flush()
            except Exception:
                pass
        except Exception:
            self.ser = None

    # ----------------------------------------------------------------
    # Send
    # ----------------------------------------------------------------

    def send(self, msg):
        line = json.dumps(msg) + '\n'
        data = line.encode('utf-8')

        if self._mode == 'ble' or (self._ble_connected and self._ble_client):
            try:
                future = asyncio.run_coroutine_threadsafe(
                    self._write_ble(data), self._ble_loop)
                future.result(timeout=5)
                self._last_heartbeat = time.time()  # 只在发送成功后更新
                return
            except Exception as e:
                print(f"[CC Mate] BLE send failed, reconnecting: {e}", file=sys.stderr)
                self._ble_connected = False
                # Reconnect
                if self._connect_ble_sync(timeout=10):
                    try:
                        future = asyncio.run_coroutine_threadsafe(
                            self._write_ble(data), self._ble_loop)
                        future.result(timeout=5)
                        self._last_heartbeat = time.time()
                        return
                    except Exception:
                        pass
                # BLE failed, fall through to serial

        # Serial path
        if self.ser and self.ser.is_open:
            try:
                self.ser.write(data)
                self.ser.flush()
                self._last_heartbeat = time.time()
                return
            except Exception:
                self._connect_serial()
        elif self.port:
            self._connect_serial()
            if self.ser and self.ser.is_open:
                try:
                    self.ser.write(data)
                    self.ser.flush()
                    self._last_heartbeat = time.time()
                    return
                except Exception:
                    pass

    # ----------------------------------------------------------------
    # Event handling
    # ----------------------------------------------------------------

    def handle_event(self, event):
        hook_type = event.get('hook_type', '')

        if hook_type == 'SessionStart':
            self.send({"type": "status", "state": "idle"})

        elif hook_type == 'UserPromptSubmit':
            self.send({"type": "status", "state": "working"})

        elif hook_type == 'TaskCreated':
            self.task_count += 1
            prompt = event.get('prompt', event.get('message', ''))[:79]
            self.send({"type": "status", "state": "working"})
            self.send({"type": "task", "action": "start",
                       "prompt": prompt, "id": str(self.task_count)})

        elif hook_type == 'PreToolUse':
            self.active_tools += 1
            name = event.get('tool_name', event.get('tool', ''))[:31]
            inp = event.get('tool_input', {})
            detail = ''
            if isinstance(inp, dict):
                for key in ('command', 'file_path', 'pattern'):
                    if key in inp:
                        detail = str(inp[key])[:63]
                        break
            self.send({"type": "status", "state": "executing"})
            self.send({"type": "tool", "action": "start",
                       "name": name, "detail": detail})

        elif hook_type == 'PostToolUse':
            self.active_tools = max(0, self.active_tools - 1)
            name = event.get('tool_name', event.get('tool', ''))[:31]
            is_err = event.get('is_error', False)
            dur = int(event.get('duration_ms', 0))
            self.send({"type": "tool", "action": "end",
                       "name": name,
                       "result": "fail" if is_err else "success",
                       "duration_ms": dur})
            if self.active_tools > 0:
                self.send({"type": "status", "state": "working"})
            else:
                self.send({"type": "status", "state": "working"})

        elif hook_type == 'Stop':
            self.active_tools = 0
            self.send({"type": "status", "state": "idle"})
            transcript = event.get('transcript_path', '')
            usage = parse_transcript_usage(transcript)
            if usage:
                self.send({"type": "usage",
                           "context_pct": usage["context_pct"],
                           "tokens_m": usage["tokens_m"]})

        elif hook_type == 'PermissionRequest':
            self.send({"type": "status", "state": "waiting"})

        elif hook_type == 'TaskCompleted':
            self.send({"type": "task", "action": "end"})
            self.send({"type": "status", "state": "idle"})

        elif hook_type == 'SessionEnd':
            self.send({"type": "status", "state": "idle"})

    # ----------------------------------------------------------------
    # Socket server (daemon mode)
    # ----------------------------------------------------------------

    def run_socket_server(self):
        server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        server.bind((DAEMON_HOST, DAEMON_PORT))
        server.listen(5)
        server.settimeout(5)  # 5秒超时, 允许心跳检测
        print(f"[CC Mate] Listening on {DAEMON_HOST}:{DAEMON_PORT}", file=sys.stderr)
        while True:
            # Heartbeat: 如果 5 秒内没有发送任何数据, 发心跳包
            if time.time() - self._last_heartbeat > 5:
                self.send({"type": "heartbeat"})
            try:
                conn, addr = server.accept()
            except socket.timeout:
                continue  # 超时后重新检查心跳
            data = b''
            conn.settimeout(3)
            try:
                while True:
                    chunk = conn.recv(4096)
                    if not chunk:
                        break
                    data += chunk
            except socket.timeout:
                pass
            if data:
                try:
                    event = json.loads(data.decode('utf-8'))
                    self.handle_event(event)
                    conn.sendall(b'ok')
                except Exception:
                    conn.sendall(b'err')
            conn.close()


def send_to_daemon(event):
    try:
        client = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        client.settimeout(3)
        client.connect((DAEMON_HOST, DAEMON_PORT))
        payload = json.dumps(event).encode('utf-8')
        client.sendall(payload)
        client.shutdown(socket.SHUT_WR)
        data = client.recv(4096)
        client.close()
        return True
    except Exception as e:
        return False


def ensure_daemon(port=None):
    if send_to_daemon({"hook_type": "ping"}):
        return True
    import subprocess
    script = os.path.abspath(__file__)
    cmd = [sys.executable, script, '--daemon']
    if port:
        cmd.extend(['--port', port])
    subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(1)
    return send_to_daemon({"hook_type": "ping"})


def run_demo(port=None):
    bridge = BridgeDaemon(port=port)
    print("[CC Mate] Running demo...", file=sys.stderr)

    bridge.handle_event({"hook_type": "TaskCreated", "prompt": "Fix the login bug"})
    time.sleep(1)

    bridge.handle_event({"hook_type": "PreToolUse",
                         "tool_name": "Bash", "tool_input": {"command": "npm run test"}})
    time.sleep(2)
    bridge.handle_event({"hook_type": "PostToolUse",
                         "tool_name": "Bash", "is_error": False, "duration_ms": 2300})
    time.sleep(0.5)

    bridge.handle_event({"hook_type": "PreToolUse",
                         "tool_name": "Read", "tool_input": {"file_path": "src/login.ts"}})
    time.sleep(1)
    bridge.handle_event({"hook_type": "PostToolUse",
                         "tool_name": "Read", "is_error": False, "duration_ms": 300})
    time.sleep(0.5)

    bridge.handle_event({"hook_type": "PreToolUse",
                         "tool_name": "Edit", "tool_input": {"file_path": "src/login.ts"}})
    time.sleep(1.5)
    bridge.handle_event({"hook_type": "PostToolUse",
                         "tool_name": "Edit", "is_error": False, "duration_ms": 1500})
    time.sleep(0.5)

    bridge.handle_event({"hook_type": "TaskCompleted"})
    bridge.send({"type": "stats", "tasks_completed": 1, "tools_called": 3, "errors": 0})
    print("[CC Mate] Demo done.", file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description='CC_Mate Bridge')
    parser.add_argument('--port', help='Serial port (COMx) or BLE address')
    parser.add_argument('--daemon', action='store_true', help='Run as daemon')
    parser.add_argument('--event', help='Hook event type to forward')
    parser.add_argument('--demo', action='store_true', help='Run demo')
    parser.add_argument('--theme', type=int, choices=[0, 1], help='Set theme: 0=dark, 1=light')
    args = parser.parse_args()

    if args.daemon:
        daemon = BridgeDaemon(port=args.port)
        print("[CC Mate] Daemon running.", file=sys.stderr)
        daemon.run_socket_server()
    elif args.demo:
        run_demo(port=args.port)
    elif args.event:
        stdin_data = sys.stdin.read()
        event = {}
        if stdin_data.strip():
            try:
                event = json.loads(stdin_data)
            except Exception:
                pass
        event['hook_type'] = args.event
        if not ensure_daemon(port=args.port):
            print("[CC Mate] Cannot start daemon.", file=sys.stderr)
            sys.exit(1)
        send_to_daemon(event)
    elif args.theme is not None:
        bridge = BridgeDaemon(port=args.port)
        if bridge._ble_connected or (bridge.ser and bridge.ser.is_open):
            bridge.send({"type": "theme", "value": args.theme})
            print(f"[CC Mate] Theme set to {'dark' if args.theme == 0 else 'light'}", file=sys.stderr)
        else:
            print("[CC Mate] Cannot connect to CC_Mate.", file=sys.stderr)
    else:
        parser.print_help()


if __name__ == '__main__':
    main()
