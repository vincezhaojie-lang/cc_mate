#include "ui.h"
#include <string.h>
#include <stdio.h>

static uint8_t current_theme = 0;

static lv_color_t txt_color() {
    if (current_theme == 0) { lv_color_t c = LV_COLOR_MAKE(255,255,255); return c; }
    else { lv_color_t c = LV_COLOR_MAKE(0,0,0); return c; }
}
static lv_color_t bg_color() {
    if (current_theme == 0) { lv_color_t c = LV_COLOR_MAKE(0,0,0); return c; }
    else { lv_color_t c = LV_COLOR_MAKE(255,255,255); return c; }
}

void ui_set_theme(uint8_t theme) { current_theme = theme; }

void ui_init(UIElements *ui) {
    lv_obj_t *scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, bg_color(), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_pad_all(scr, 0, 0);

    // Battery indicator: top-left corner
    ui->bat_label = lv_label_create(scr);
    lv_obj_set_pos(ui->bat_label, 5, 5);
    lv_label_set_text(ui->bat_label, "");
    lv_obj_set_style_text_color(ui->bat_label, txt_color(), 0);
    lv_obj_set_style_text_font(ui->bat_label, &lv_font_montserrat_14, 0);

    // BLE status indicator: right-aligned at top-right corner
    ui->ble_label = lv_label_create(scr);
    lv_label_set_text(ui->ble_label, "BT");
    lv_obj_set_style_text_color(ui->ble_label, txt_color(), 0);
    lv_obj_set_style_text_font(ui->ble_label, &lv_font_montserrat_14, 0);
    lv_obj_align(ui->ble_label, LV_ALIGN_TOP_RIGHT, -5, 5);

    // State text: centered below 96px icon (icon bottom = 130+48=178)
    ui->state_label = lv_label_create(scr);
    lv_obj_set_pos(ui->state_label, 100, 182);
    lv_obj_set_size(ui->state_label, 200, 30);
    lv_label_set_text(ui->state_label, "IDLE");
    lv_obj_set_style_text_color(ui->state_label, txt_color(), 0);
    lv_obj_set_style_text_font(ui->state_label, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_align(ui->state_label, LV_TEXT_ALIGN_CENTER, 0);

    // Stats bar: bottom of screen
    ui->stats_label = lv_label_create(scr);
    lv_obj_set_pos(ui->stats_label, 5, 282);
    lv_label_set_text(ui->stats_label, "Ctx:0% 0.00M");
    lv_obj_set_style_text_color(ui->stats_label, txt_color(), 0);
    lv_obj_set_style_text_font(ui->stats_label, &lv_font_montserrat_14, 0);
}

void ui_update(UIElements *ui, AppState *state) {
    switch (state->state) {
        case STATE_IDLE:
            lv_label_set_text(ui->state_label, "IDLE");
            break;
        case STATE_WORKING:
            lv_label_set_text(ui->state_label, "WORKING");
            break;
        case STATE_EXECUTING:
            lv_label_set_text(ui->state_label, "EXECUTING");
            break;
        case STATE_WAITING:
            lv_label_set_text(ui->state_label, "WAITING");
            break;
    }

    char buf[32];
    snprintf(buf, sizeof(buf), "Ctx:%d%% %.2fM", state->usage.context_pct, state->usage.tokens_m);
    lv_label_set_text(ui->stats_label, buf);

    // BLE status indicator: show peer name when connected
    if (state->ble_connected && state->ble_peer_name[0]) {
        char ble_buf[32];
        snprintf(ble_buf, sizeof(ble_buf), "BT+%s", state->ble_peer_name);
        lv_label_set_text(ui->ble_label, ble_buf);
    } else {
        lv_label_set_text(ui->ble_label, state->ble_connected ? "BT+" : "BT");
    }

    // Battery indicator: 用方块符号表示电量
    // ⬛███░░ = 50%, 5级显示
    uint8_t pct = state->battery_pct;
    uint8_t blocks = (pct + 9) / 20;  // 0-4级 (0%=0, 1-20%=1, 21-40%=2, ...81-100%=4)
    if (blocks > 4) blocks = 4;
    char bat_buf[16];
    snprintf(bat_buf, sizeof(bat_buf), "%d%%", pct);
    lv_label_set_text(ui->bat_label, bat_buf);
}
