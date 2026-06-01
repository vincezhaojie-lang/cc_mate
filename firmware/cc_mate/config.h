#pragma once

// ---- 引脚定义 (微雪 ESP32-S3 RLCD 4.2" 官方接线) ----
#define PIN_MOSI  12
#define PIN_SCLK  11
#define PIN_DC     5
#define PIN_CS    40
#define PIN_RST   41

// ---- 屏幕参数 (横屏模式, 与官方 demo 一致) ----
// 面板物理: 400列 × 300行
// 横屏: 宽=400, 高=300
#define DISPLAY_WIDTH   400
#define DISPLAY_HEIGHT  300

// ---- 蓝牙 ----
#define BT_DEVICE_NAME "CC_Mate"

// ---- 电池检测 (微雪 ESP32-S3 RLCD 4.2 官方方案) ----
// ADC1_CHANNEL_3 = GPIO2, 3倍分压, 12bit, 11dB衰减(0~3.6V量程)
#define BAT_ADC_CHANNEL  ADC_CHANNEL_3
#define BAT_ADC_UNIT     ADC_UNIT_1
#define BAT_VOLTAGE_MIN  3.0f    // 对应 0%
#define BAT_VOLTAGE_MAX  4.12f   // 对应 100%
#define BAT_DIVIDER      3.0f    // 分压比: Vbat = Vadc * 3

// 横屏: 每字节 2宽×4高像素, 共 width/2 列 × height/4 行
#define FB_COLS   (DISPLAY_WIDTH  / 2)   // 200
#define FB_ROWS   (DISPLAY_HEIGHT / 4)   // 75
#define FB_SIZE   (FB_COLS * FB_ROWS)    // 15000
