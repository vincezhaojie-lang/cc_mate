# CC_Mate 新电脑部署指南

## 前置要求

| 项目 | 要求 |
|------|------|
| 电脑蓝牙 | Bluetooth 5.0+（笔记本内置或 USB 适配器均可） |
| Python | 3.9+ |
| Claude Code | 已安装并可用 |

> CC_Mate 使用 BLE（低功耗蓝牙）无线通信，不需要 USB 连线，不需要 WiFi。

## 部署步骤

### 1. 复制文件

把 `cc_mate` 文件夹拷到新电脑任意位置。

### 2. 安装 Python 依赖

```bash
cd cc_mate\bridge
pip install -r requirements.txt
```

安装 `bleak`（BLE 通信库）和 `pyserial`（USB 串口回退方案）。

### 3. 运行安装脚本

```bash
python setup.py
```

脚本自动完成：
- 安装缺失的 Python 依赖（bleak + pyserial）
- 检测蓝牙适配器和串口设备
- 配置 Claude Code Hooks，写入 `~/.claude/settings.json`
- 所有路径自动填好，无需手动改任何配置

### 4. 验证连接

```bash
python hook_handler.py --demo
```

看到以下输出说明连接成功：

```
[CC Mate] BLE connected to CC_Mate (XX:XX:XX:XX:XX:XX)
[CC Mate] Running demo...
[CC Mate] Demo done.
```

CC_Mate 屏幕应显示 IDLE → WORKING → EXECUTING → IDLE 状态变化动画。

### 5. 重启 Claude Code

Hook 配置在 Claude Code 启动时加载，需要重启才能生效。

## 安装选项

| 命令 | 说明 |
|------|------|
| `python setup.py` | 安装到用户级配置（所有项目生效，默认） |
| `python setup.py --dir` | 安装到当前项目级配置（仅当前项目生效） |
| `python setup.py --check` | 检查当前配置状态 |

## BLE 连接注意事项

### 不要在 Windows 蓝牙设置里手动配对

CC_Mate 使用 BLE NUS（Nordic UART Service）协议，由 Python 程序自动完成配对和连接。
Windows 手动配对会**抢占连接**，导致程序无法访问 GATT 服务。

- ✅ 正确：直接运行 `hook_handler.py`，程序自动扫描并连接
- ❌ 错误：先在 Windows 蓝牙设置里手动添加 CC_Mate

### 如果之前手动配对过

1. 打开 **设置 → 蓝牙和其他设备**
2. 找到 **CC_Mate** → 点击 → **移除设备**
3. 重新运行 `python hook_handler.py --demo`

### Windows 蓝牙面板看不到 CC_Mate

**正常的**。CC_Mate 使用 No Bond 模式，不在 Windows 蓝牙面板留配对记录，
但程序可以正常连接通信。

## 不同蓝牙适配器的兼容性

| 适配器类型 | 兼容性 | 备注 |
|-----------|--------|------|
| 笔记本内置蓝牙 | ✅ 大部分正常 | 关闭电源管理（设备管理器→属性→电源管理） |
| USB 蓝牙 5.0+ 适配器 | ✅ 正常 | 推荐 5.0 及以上版本 |
| USB 蓝牙 4.x 适配器 | ⚠️ 可能搜不到 | ESP32-S3 BLE 5.0，旧适配器可能不兼容 |
| 无蓝牙的台式机 | 使用 USB 串口 | 见下方"USB 串口连接" |

## USB 串口连接（无蓝牙的台式机）

如果电脑没有蓝牙，可以通过 USB 线连接 ESP32-S3：

```bash
python hook_handler.py --demo --port COM3
```

把 `COM3` 替换为实际串口号（设备管理器 → 端口 COM 和 LPT 中查看）。

## 主题切换

```bash
python hook_handler.py --theme 0   # 黑底白字（默认）
python hook_handler.py --theme 1   # 白底黑字
```

> 切换前需结束 daemon 进程（`Get-Process python* | Stop-Process -Force`），切换后自动恢复。

## 常见问题排查

### BLE 扫描不到 CC_Mate

1. 确认 CC_Mate 已上电（屏幕有显示）
2. 确认电脑蓝牙已开启
3. 确认蓝牙适配器版本为 5.0+（设备管理器 → 蓝牙 → 查看适配器型号）
4. 距离太远：BLE 有效范围约 10 米，请靠近再试

### 连上但发不了数据

说明 Windows 手动配对占用了连接：
1. Windows 蓝牙设置里**移除 CC_Mate**
2. 重新运行 `python hook_handler.py --demo`

### 蓝牙适配器电源管理导致断连

设备管理器 → 蓝牙适配器 → 右键属性 → **电源管理** → 取消勾选"允许计算机关闭此设备以节约电源"。

### Demo 正常但 Claude Code 无反应

重启 Claude Code。Hook 配置只在启动时加载。

### 状态卡住不动

```powershell
Get-Process python* | Stop-Process -Force
```

### 多台电脑抢连

BLE 是点对点连接，同一时刻只有一台电脑可以连接。断开其他电脑后再试。

## 架构概览

```
Claude Code (Hook 事件)
    ↓ stdin JSON
hook_handler.py --event <type>
    ↓ TCP socket (127.0.0.1:5678)
hook_handler.py --daemon
    ↓ BLE NUS (无线) / USB Serial (有线回退)
ESP32-S3 → 解析协议 → LVGL 渲染 → RLCD 屏幕
```

连接优先级：**BLE 无线优先 → USB 串口回退**
