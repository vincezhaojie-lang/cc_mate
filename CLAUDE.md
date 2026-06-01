# CC_Mate — Claude Code 桌面状态机器人

## 项目目标

做一个桌面机器人，在 ESP32-S3 + 4.2寸 RLCD 屏幕上**实时展示 Claude Code 的运行状态**（当前任务、正在执行的工具、结果、统计等），通过 Claude Code 的 Hook 机制驱动。

## 硬件规格

| 项目 | 规格 |
|------|------|
| 主控 | ESP32-S3 |
| 屏幕 | 4.2寸 RLCD |
| 分辨率 | 300×400 |
| 灰度 | 2（黑白） |
| 接口 | SPI |
| 驱动IC | ST7305 |
| 开发环境 | Arduino IDE |

## 整体架构

```
PC (Windows)
  ├── Claude Code
  │     └── Hook 事件 → stdin JSON 传给 hook_handler.py
  ├── bridge/hook_handler.py          # 解析 Hook JSON，翻译为状态协议
  └── USB Serial ──────────────────→ ESP32-S3
                                        ├── 解析协议
                                        ├── 更新状态
                                        └── 渲染 RLCD UI
```

- **通信方式**: USB Serial（桌面场景最稳定，即插即用）
- **协议格式**: JSON Line（每行一个 JSON，`\n` 结尾）

## 需要拦截的 Hook 事件

| Hook | 用途 |
|------|------|
| `SessionStart` | 初始化连接 |
| `TaskCreated` | 显示新任务，状态 → Working |
| `PreToolUse` | 显示正在执行的工具名 |
| `PostToolUse` | 显示执行结果（成功/失败/耗时）|
| `TaskCompleted` | 状态 → Idle，更新统计 |
| `SessionEnd` | 显示会话结束 |

## 屏幕布局 (300×400 B&W)

```
┌──────────────────────────────┐
│ ● CC Mate     Sess: 01:23   │  状态栏 (16px)
├──────────────────────────────┤
│       [状态图标]              │
│    Claude 工作中...           │  主状态区
│  任务: fix the login bug     │
│  工具: Bash - npm run test   │
│  结果: ✔ 成功 (2.3s)         │
├──────────────────────────────┤
│  活动历史 (滚动)              │  活动日志区
│  Bash .............. ✔ 1.2s  │
│  Read .............. ✔ 0.3s  │
├──────────────────────────────┤
│ Tasks:3  Tools:12  Errs:0   │  统计栏 (16px)
└──────────────────────────────┘
```

## 通信协议

```json
{"type":"status","state":"idle|working|executing"}
{"type":"task","action":"start|end","prompt":"...","id":"..."}
{"type":"tool","action":"start|end","name":"Bash","detail":"...","result":"success|fail","duration_ms":1234}
{"type":"stats","tasks_completed":3,"tools_called":12,"errors":0}
```

## 接线指南 (ESP32-S3 ↔ ST7305)

| ESP32-S3 | RLCD (ST7305) | 说明 |
|----------|---------------|------|
| GPIO12   | SCLK          | SPI 时钟 |
| GPIO11   | MOSI/DIN      | SPI 数据 |
| GPIO10   | CS            | 片选 |
| GPIO9    | DC            | 数据/命令选择 |
| GPIO8    | RST           | 复位 |
| 3.3V     | VCC           | 供电 |
| GND      | GND           | 共地 |

> 引脚可在 `firmware/cc_mate/config.h` 中修改。

## 当前进度

- [x] ST7305 驱动 (帧缓冲 + SPI 刷新)
- [x] LVGL v8 集成 (Montserrat 4bpp 抗锯齿字体, 文字渲染达标)
- [x] 串口协议解析 (protocol.h/cpp, JSON Line 轻量解析)
- [x] UI 界面 (ui.h/cpp, LVGL flex 布局, 状态栏/主状态/活动日志/统计栏)
- [x] ESP32 主程序整合 (cc_mate.ino, 驱动+协议+UI 联调)
- [x] PC 端 Bridge 脚本 (hook_handler.py, daemon + socket 架构)
- [x] Hook 集成配置 (.claude/settings.json)

## 开发顺序

1. [x] ST7305 显示驱动（帧缓冲 + SPI 刷新）
2. [x] LVGL v8 集成（Montserrat 4bpp 抗锯齿字体，文字渲染达标）
3. [x] 串口协议解析（接收 PC 端 JSON Line 消息）
4. [x] UI 渲染引擎（状态栏、主状态区、活动日志、统计栏）
5. [x] ESP32 主程序整合（驱动 + 协议 + UI 联调）
6. [x] PC 端 Bridge 脚本（hook_handler.py）
7. [x] 联调 + Hook 配置

## 固件文件清单

所有文件在 `firmware/cc_mate/` 目录下（Arduino sketch 目录）：

| 文件 | 说明 |
|------|------|
| `cc_mate.ino` | 主程序：串口读取、协议解析、LVGL 刷新 |
| `config.h` | 引脚定义、屏幕尺寸、帧缓冲大小 |
| `driver_st7305.h/cpp` | ST7305 驱动（SPI + 帧缓冲） |
| `protocol.h/cpp` | JSON Line 协议解析（AppState 状态管理） |
| `ui.h/cpp` | LVGL UI 布局与更新逻辑 |
| `fonts.h` | 旧 5×7 位图字体（未使用，可删除） |

## Bridge 使用指南

### 安装依赖

```bash
cd bridge
pip install -r requirements.txt
```

### 启动 Daemon（持久化串口连接）

```bash
python hook_handler.py --daemon
# 或指定串口
python hook_handler.py --daemon --port COM3
```

### 测试 Demo

```bash
python hook_handler.py --demo
```

### Hook 自动配置

`.claude/settings.json` 已配置好所有 Hook 事件，Claude Code 启动时自动加载。每个 Hook 事件会通过 Unix socket 转发给 daemon，daemon 通过 USB Serial 发送到 ESP32。

### 工作流程

```
Claude Code 启动
  → SessionStart hook 触发
  → hook_handler.py --event SessionStart
  → 通过 socket 转发给 daemon
  → daemon 通过 Serial 发送 {"type":"status","state":"idle"} 到 ESP32
  → ESP32 更新 LVGL UI
```

## Arduino IDE 烧录步骤

1. 打开 Arduino IDE
2. 文件 → 打开 → `firmware/cc_mate/cc_mate.ino`
3. 工具 → 开发板 → ESP32S3 Dev Module
4. 工具 → PSRAM → Enabled
5. 工具 → Partition Scheme → Huge APP (3MB)
6. 上传
