#!/usr/bin/env python3
"""
CC_Mate 安装脚本 — 一键配置 Claude Code Hooks

用法:
    python setup.py          # 安装到用户级配置（所有项目生效）
    python setup.py --dir    # 安装到当前项目级配置（仅当前项目生效）
    python setup.py --check  # 检查配置状态
"""

import os
import sys
import json
import subprocess
import shutil

CLAUDE_SETTINGS_DIR = os.path.join(os.path.expanduser("~"), ".claude")
CLAUDE_SETTINGS_FILE = os.path.join(CLAUDE_SETTINGS_DIR, "settings.json")
SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
HOOK_HANDLER = os.path.join(SCRIPT_DIR, "hook_handler.py")

HOOK_EVENTS = [
    "SessionStart", "SessionEnd", "UserPromptSubmit",
    "TaskCreated", "TaskCompleted", "PreToolUse",
    "PostToolUse", "PermissionRequest", "Stop",
]


def find_python():
    """Return the absolute path to the current Python executable."""
    return sys.executable


def build_hooks(python_path, handler_path):
    """Build the hooks dict with correct absolute paths."""
    cmd_template = f'"{python_path}" "{handler_path}" --event {{{{EVENT}}}}'
    hooks = {}
    for event in HOOK_EVENTS:
        cmd = cmd_template.replace("{{EVENT}}", event)
        hooks[event] = [{"matcher": "", "hooks": [{"type": "command", "command": cmd}]}]
    return hooks


def check_dependencies():
    """Check and install required Python dependencies (bleak + pyserial)."""
    missing = []
    try:
        import bleak
    except ImportError:
        missing.append("bleak")

    try:
        import serial
    except ImportError:
        missing.append("pyserial")

    if not missing:
        print("[+] 依赖已齐全 (bleak, pyserial)")
        return True

    print(f"[!] 缺少依赖: {', '.join(missing)}，正在安装...")
    try:
        subprocess.check_call(
            [sys.executable, "-m", "pip", "install"] + missing,
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        print(f"[+] {', '.join(missing)} 安装成功")
        return True
    except Exception as e:
        print(f"[!] 安装失败: {e}")
        print(f"    请手动执行: pip install {' '.join(missing)}")
        return False


def check_ble_adapter():
    """Check if a Bluetooth adapter is available."""
    try:
        import bleak
        return True
    except ImportError:
        pass
    return False


def check_serial_port():
    """Check if an ESP32 serial port is available (USB fallback)."""
    try:
        import serial.tools.list_ports
        ports = serial.tools.list_ports.comports()
        for p in ports:
            desc = (p.description or "").lower()
            if any(k in desc for k in ("esp32", "cp210", "ch340", "silabs")):
                return p.device
        if ports:
            return ports[0].device
    except Exception:
        pass
    return None


def install_user_level(python_path, handler_path):
    """Install hooks to user-level settings (~/.claude/settings.json)."""
    hooks = build_hooks(python_path, handler_path)

    existing = {}
    if os.path.exists(CLAUDE_SETTINGS_FILE):
        try:
            with open(CLAUDE_SETTINGS_FILE, "r", encoding="utf-8") as f:
                existing = json.load(f)
        except Exception:
            print("[!] 现有 settings.json 解析失败，将创建新文件")

    existing["hooks"] = hooks

    os.makedirs(CLAUDE_SETTINGS_DIR, exist_ok=True)
    with open(CLAUDE_SETTINGS_FILE, "w", encoding="utf-8") as f:
        json.dump(existing, f, indent=2, ensure_ascii=False)

    print(f"[+] 已写入 {CLAUDE_SETTINGS_FILE}")
    print(f"    Python: {python_path}")
    print(f"    Handler: {handler_path}")
    print(f"    Hook 事件: {len(HOOK_EVENTS)} 个")


def install_project_level(python_path, handler_path):
    """Install hooks to project-level .claude/settings.json."""
    project_dir = os.getcwd()
    settings_dir = os.path.join(project_dir, ".claude")
    settings_file = os.path.join(settings_dir, "settings.json")

    hooks = build_hooks(python_path, handler_path)

    existing = {}
    if os.path.exists(settings_file):
        try:
            with open(settings_file, "r", encoding="utf-8") as f:
                existing = json.load(f)
        except Exception:
            pass

    existing["hooks"] = hooks

    os.makedirs(settings_dir, exist_ok=True)
    with open(settings_file, "w", encoding="utf-8") as f:
        json.dump(existing, f, indent=2, ensure_ascii=False)

    print(f"[+] 已写入 {settings_file}")
    print(f"    Python: {python_path}")
    print(f"    Handler: {handler_path}")
    print(f"    仅对当前项目生效: {project_dir}")


def check_status():
    """Check current installation status."""
    print("=== CC_Mate 配置检查 ===\n")

    # Python
    print(f"Python: {sys.executable}")

    # Dependencies
    try:
        import bleak
        print(f"bleak: 已安装 (v{bleak.__version__})")
    except ImportError:
        print("bleak: 未安装 [!] (BLE 连接不可用)")

    try:
        import serial
        print(f"pyserial: 已安装 (v{serial.__version__})")
    except ImportError:
        print("pyserial: 未安装 [!] (USB 串口不可用)")

    # BLE adapter
    has_ble = check_ble_adapter()
    print(f"蓝牙适配器: {'可用' if has_ble else '不可用 [!]'}")

    # Serial port
    port = check_serial_port()
    if port:
        print(f"串口设备: {port}")
    else:
        print("串口设备: 未检测到")

    # Handler script
    if os.path.exists(HOOK_HANDLER):
        print(f"Hook Handler: {HOOK_HANDLER}")
    else:
        print(f"Hook Handler: 未找到 [!] {HOOK_HANDLER}")

    # User-level settings
    print()
    if os.path.exists(CLAUDE_SETTINGS_FILE):
        try:
            with open(CLAUDE_SETTINGS_FILE, "r", encoding="utf-8") as f:
                cfg = json.load(f)
            hooks = cfg.get("hooks", {})
            cc_hooks = [e for e in hooks if e in HOOK_EVENTS]
            if cc_hooks:
                print(f"用户级配置: {CLAUDE_SETTINGS_FILE}")
                print(f"  CC_Mate Hook 事件: {len(cc_hooks)}/{len(HOOK_EVENTS)}")
                # Check if paths are correct
                sample = hooks.get("SessionStart", [{}])
                if sample and isinstance(sample, list):
                    cmd = sample[0].get("hooks", [{}])[0].get("command", "")
                    if HOOK_HANDLER in cmd:
                        print(f"  路径: 正确")
                    else:
                        print(f"  路径: 可能需要重新安装 [!]")
            else:
                print(f"用户级配置: 存在但无 CC_Mate hooks")
        except Exception:
            print(f"用户级配置: 解析失败 [!]")
    else:
        print("用户级配置: 未创建")

    # Project-level settings
    project_settings = os.path.join(os.getcwd(), ".claude", "settings.json")
    if os.path.exists(project_settings):
        try:
            with open(project_settings, "r", encoding="utf-8") as f:
                cfg = json.load(f)
            hooks = cfg.get("hooks", {})
            cc_hooks = [e for e in hooks if e in HOOK_EVENTS]
            if cc_hooks:
                print(f"\n项目级配置: {project_settings}")
                print(f"  CC_Mate Hook 事件: {len(cc_hooks)}/{len(HOOK_EVENTS)}")
        except Exception:
            pass


def main():
    if "--check" in sys.argv:
        check_status()
        return

    print("=== CC_Mate 安装 ===\n")

    if not check_dependencies():
        sys.exit(1)

    # Connection check
    has_ble = check_ble_adapter()
    port = check_serial_port()

    if has_ble:
        print("[+] 蓝牙适配器可用 (BLE 连接)")
    else:
        print("[!] 未检测到蓝牙适配器，将使用 USB 串口连接")

    if port:
        print(f"[+] 检测到串口设备: {port} (USB 回退)")
    elif not has_ble:
        print("[!] 未检测到蓝牙和串口设备，请确认 CC_Mate 已上电")

    python_path = find_python()
    handler_path = HOOK_HANDLER

    print(f"\nPython:  {python_path}")
    print(f"Handler: {handler_path}\n")

    if "--dir" in sys.argv:
        install_project_level(python_path, handler_path)
    else:
        install_user_level(python_path, handler_path)

    print("\n[完成] 重启 Claude Code 后生效。")
    print("       首次使用可运行 python hook_handler.py --demo 测试屏幕。")

    if has_ble:
        print("\n提示: CC_Mate 通过 BLE 无线连接，无需 USB 线。")
        print("      不要在 Windows 蓝牙设置里手动配对 CC_Mate，程序会自动连接。")


if __name__ == "__main__":
    main()
