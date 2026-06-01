#pragma once
#include <lvgl.h>
#include "protocol.h"

struct UIElements {
    lv_obj_t *state_label;
    lv_obj_t *stats_label;
    lv_obj_t *ble_label;     // BLE 连接状态指示
    lv_obj_t *bat_label;     // 电池电量指示
};

void ui_set_theme(uint8_t theme);
void ui_init(UIElements *ui);
void ui_update(UIElements *ui, AppState *state);
