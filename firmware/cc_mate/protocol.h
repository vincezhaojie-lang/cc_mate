#pragma once
#include <Arduino.h>

enum DeviceState { STATE_IDLE, STATE_WORKING, STATE_EXECUTING, STATE_WAITING };

struct TaskInfo {
    bool active;
    char prompt[80];
    char id[20];
};

struct ToolInfo {
    bool active;
    char name[32];
    char detail[64];
    bool success;
    uint32_t duration_ms;
};

struct StatsInfo {
    uint16_t tasks_completed;
    uint16_t tools_called;
    uint16_t errors;
};

struct UsageInfo {
    uint8_t context_pct;
    float tokens_m;
};

struct ActivityEntry {
    char name[32];
    bool success;
    uint32_t duration_ms;
};

struct AppState {
    DeviceState state;
    TaskInfo task;
    ToolInfo tool;
    StatsInfo stats;
    UsageInfo usage;
    ActivityEntry history[8];
    uint8_t history_count;
    uint8_t history_head;
    uint32_t session_start_ms;
    bool ble_connected;   // BLE 连接状态 (由固件更新, 非 PC 端下发)
    uint8_t battery_pct;  // 电池电量 0-100 (由固件更新, 非 PC 端下发)
    char ble_peer_name[24]; // 已连接的对端蓝牙名称 (由 PC 端下发)
};

void protocol_init(AppState *state);
void protocol_parse_line(const char *line, AppState *state);
