# CC_Mate — Claude Code 桌面状态机器人

ESP32-S3 + RLCD 屏幕实时显示 Claude Code 运行状态。

## 前置要求

| 项目 | 要求 |
|------|------|
| 电脑蓝牙 | Bluetooth 5.0+（笔记本内置或 USB 适配器均可） |
| Python | 3.9+ |
| Claude Code | 已安装并可用 |

> **重要**：CC_Mate 使用 BLE（低功耗蓝牙）通信，不需要 USB 连线，也不需要 WiFi。

## 安装（4 步）

### 1. 安装 Python 依赖

```bash
cd cc_mate\bridge
pip install -r requirements.txt
```

安装 `bleak`（BLE 通信库）和 `pyserial`（USB 串口回退方案）。

> **Python 3.13 用户注意**：bleak 依赖的 winrt 原生模块可能存在安装后文件后缀错误（`.pyd.IPGSD` 未重命名为 `.pyd`）。
> 如果运行 `--demo` 时报 `No module named 'winrt._winrt'`，执行以下修复：
> ```powershell
> cd $env:APPDATA\Python\Python313\site-packages\winrt
> Get-ChildItem *.IPGSD | Rename-Item -NewName { $_.Name -replace '\.IPGSD$','' }
> ```

### 2. 运行安装脚本

```bash
python setup.py
```

自动完成：
- 安装缺失的 Python 依赖
- 检测蓝牙/串口设备
- 配置 Claude Code Hooks，写入 `~/.claude/settings.json`
- 所有路径自动填好，无需手动改任何配置

### 3. 上电 CC_Mate 并验证连接

**先给 ESP32 上电**，等屏幕亮起后再验证：

```bash
python hook_handler.py --demo
```

看到以下输出说明连接成功：

```
[CC Mate] BLE connected to CC_Mate (XX:XX:XX:XX:XX:XX)
[CC Mate] Running demo...
[CC Mate] Demo done.
```

屏幕应显示 IDLE → WORKING → EXECUTING → IDLE 状态变化动画。

### 4. 重启 Claude Code

打开 Claude Code，CC_Mate 屏幕自动同步状态。

> **启动顺序很重要**：必须先给 CC_Mate 上电，再启动 Claude Code。
> Claude Code 启动时触发 `SessionStart` hook，守护进程会在此时扫描并连接 CC_Mate。
> 如果 CC_Mate 还未上电，守护进程将无法连接，需要结束所有 Python 进程后重试。

## 验证连接

安装完成后跑一下 Demo，确认 CC_Mate 屏幕工作正常：

```bash
python hook_handler.py --demo
```

看到以下输出说明连接成功：

```
[CC Mate] BLE connected to CC_Mate (XX:XX:XX:XX:XX:XX)
[CC Mate] Running demo...
[CC Mate] Demo done.
```

屏幕应显示 IDLE → WORKING → EXECUTING → IDLE 状态变化动画。

## 连接方式

CC_Mate 支持两种连接方式，自动选择：

| 方式 | 优先级 | 说明 |
|------|--------|------|
| **BLE 无线** | 优先 | 通过蓝牙连接，无需任何线缆 |
| USB 串口 | 回退 | 通过 USB 线连接，需指定 COM 口 |

BLE 是默认和推荐方式。USB 串口仅在没有蓝牙的台式机上使用。

## BLE 连接注意事项

### 不要在 Windows 蓝牙设置里手动配对

CC_Mate 使用 BLE NUS（Nordic UART Service）协议，由 Python 程序自动完成配对和连接。如果手动在 Windows 设置里配对，会**抢占连接**导致程序无法访问 GATT 服务。

- ✅ 正确做法：直接运行 `hook_handler.py`，程序自动扫描并连接
- ❌ 错误做法：先在 Windows 蓝牙设置里手动添加 CC_Mate

### 如果之前手动配对过

移除配对记录后重试：

1. 打开 **设置 → 蓝牙和其他设备**
2. 找到 **CC_Mate** → 点击 → **移除设备**
3. 重新运行 `python hook_handler.py --demo`

### Windows 蓝牙面板里看不到 CC_Mate

这是**正常的**。CC_Mate 使用 `No Bond` 模式，不会在 Windows 蓝牙面板里留下配对记录，但程序可以正常连接通信。

## 屏幕显示说明

| 位置 | 显示 | 含义 |
|------|------|------|
| 左上角 | **XX%** | 电池剩余电量（0-100%） |
| 右上角 | **BT+** | BLE 已连接 |
| 右上角 | **BT** | BLE 未连接/广播中 |
| 中央 | **IDLE** | 空闲，等待输入 |
| 中央 | **WORKING** | 正在思考/处理 |
| 中央 | **EXECUTING** | 正在执行工具（Bash、Read、Edit 等） |
| 中央 | **WAITING** | 等待用户确认权限 |
| 底部 | `Ctx:XX%` | 上下文已使用百分比（200K 窗口） |
| 底部 | `X.XXM` | 会话消耗 token 总量（百万） |

## 主题切换

```bash
python hook_handler.py --theme 0   # 黑底白字（默认）
python hook_handler.py --theme 1   # 白底黑字
```

## 安装选项

| 命令 | 说明 |
|------|------|
| `python setup.py` | 安装到用户级配置（所有项目生效，默认） |
| `python setup.py --dir` | 安装到当前项目级配置（仅当前项目生效） |
| `python setup.py --check` | 检查当前配置状态 |

## 自动重连与心跳

CC_Mate 固件支持自动重连机制：

- **断开自动恢复广播**：BLE 断开后，ESP32 自动重启广播，PC 端守护进程可随时重新扫描并连接
- **心跳检测**：PC 端守护进程每 5 秒发送心跳包，ESP32 如果 30 秒内未收到任何数据，主动断开并重启广播
- **多次扫描重试**：BLE 扫描自动重试 3 次（3s/5s/7s 递增超时），提高设备发现概率

## 常见问题

### BLE 扫描不到 CC_Mate

1. 确认 CC_Mate 已上电（屏幕有显示）
2. 确认电脑蓝牙已开启
3. 确认蓝牙适配器版本为 5.0+（设备管理器 → 蓝牙 → 查看适配器型号）
4. 距离太远：BLE 有效范围约 10 米，请靠近再试
5. 多次重试：扫描会自动重试 3 次，耐心等待

### 连上但发不了数据（GATT 特征值找不到）

说明 Windows 手动配对占用了连接。解决方法：

1. Windows 蓝牙设置里**移除 CC_Mate**
2. 重新运行 `python hook_handler.py --demo`

### 蓝牙适配器电源管理导致断连

设备管理器 → 蓝牙适配器 → 右键属性 → **电源管理** → 取消勾选"允许计算机关闭此设备以节约电源"。

### Demo 正常但 Claude Code 无反应

重启 Claude Code。Hook 配置只在启动时加载。

### 状态卡住不动

结束所有 Python 进程后重新触发操作：

```powershell
Get-Process python* | Stop-Process -Force
```

### 多台电脑抢连

BLE 是点对点连接，同一时刻只有一台电脑可以连接 CC_Mate。如果另一台电脑正在连接，当前电脑会连不上。断开其他电脑的连接后再试。

### BLE 断开后无法重连

CC_Mate 固件已支持断开自动恢复广播。如果仍然无法重连：

1. 确认守护进程正在运行：`python hook_handler.py --demo`
2. 如果还是连不上，尝试 CC_Mate 重新上电
3. 结束所有 Python 进程后重试：`Get-Process python* | Stop-Process -Force`

### 如何确认守护进程是否在线

```bash
python hook_handler.py --demo
```

能连上说明 BLE 正常。再检查 hooks 配置：

```bash
python setup.py --check
```

### 使用 USB 串口连接（无蓝牙的台式机）

```bash
python hook_handler.py --demo --port COM3
```

把 `COM3` 替换为实际的串口号（设备管理器 → 端口 COM 和 LPT 中查看）。

## 架构概览

```
Claude Code (Hook 事件)
    ↓ stdin JSON
hook_handler.py --event <type>
    ↓ TCP socket (127.0.0.1:5678)
hook_handler.py --daemon
    ↓ BLE NUS / USB Serial (JSON Line)
ESP32-S3 → 解析协议 → LVGL 渲染 → RLCD 屏幕
```
