#include "driver_st7305.h"

// ---- ST7305 命令 ----
#define CMD_SWRESET  0x01
#define CMD_SLPOUT   0x11
#define CMD_INVON    0x21
#define CMD_DISPON   0x29
#define CMD_CASET    0x2A
#define CMD_RASET    0x2B
#define CMD_RAMWR    0x2C
#define CMD_MADCTL   0x36
#define CMD_COLMOD   0x3A
#define CMD_TEON     0x35

// ---- SPI 底层 ----
void DriverST7305::writeCommand(uint8_t cmd) {
    digitalWrite(PIN_DC, LOW);
    digitalWrite(PIN_CS, LOW);
    SPI.transfer(cmd);
    digitalWrite(PIN_CS, HIGH);
}

void DriverST7305::writeData(uint8_t data) {
    digitalWrite(PIN_DC, HIGH);
    digitalWrite(PIN_CS, LOW);
    SPI.transfer(data);
    digitalWrite(PIN_CS, HIGH);
}

// ---- 硬件复位 (与微雪官方一致) ----
void DriverST7305::reset() {
    digitalWrite(PIN_RST, HIGH);
    delay(50);
    digitalWrite(PIN_RST, LOW);
    delay(20);
    digitalWrite(PIN_RST, HIGH);
    delay(50);
}

// ---- 完整初始化序列 (复制自微雪官方 display_bsp.cpp) ----
void DriverST7305::initRegs() {
    reset();

    writeCommand(0xD6); writeData(0x17); writeData(0x02);
    writeCommand(0xD1); writeData(0x01);
    writeCommand(0xC0); writeData(0x11); writeData(0x04);

    writeCommand(0xC1);
    writeData(0x69); writeData(0x69); writeData(0x69); writeData(0x69);

    writeCommand(0xC2);
    writeData(0x19); writeData(0x19); writeData(0x19); writeData(0x19);

    writeCommand(0xC4);
    writeData(0x4B); writeData(0x4B); writeData(0x4B); writeData(0x4B);

    writeCommand(0xC5);
    writeData(0x19); writeData(0x19); writeData(0x19); writeData(0x19);

    writeCommand(0xD8); writeData(0x80); writeData(0xE9);
    writeCommand(0xB2); writeData(0x02);

    writeCommand(0xB3);
    writeData(0xE5); writeData(0xF6); writeData(0x05); writeData(0x46);
    writeData(0x77); writeData(0x77); writeData(0x77); writeData(0x77);
    writeData(0x76); writeData(0x45);

    writeCommand(0xB4);
    writeData(0x05); writeData(0x46); writeData(0x77); writeData(0x77);
    writeData(0x77); writeData(0x77); writeData(0x76); writeData(0x45);

    writeCommand(0x62); writeData(0x32); writeData(0x03); writeData(0x1F);
    writeCommand(0xB7); writeData(0x13);
    writeCommand(0xB0); writeData(0x64);

    writeCommand(CMD_SLPOUT);
    delay(200);

    writeCommand(0xC9); writeData(0x00);
    writeCommand(CMD_MADCTL); writeData(0x48);   // 横屏
    writeCommand(CMD_COLMOD); writeData(0x11);   // 1bpp
    writeCommand(0xB9); writeData(0x20);
    writeCommand(0xB8); writeData(0x29);
    writeCommand(CMD_INVON);

    // 横屏地址: CASET 18-42, RASET 0-199
    writeCommand(CMD_CASET); writeData(0x12); writeData(0x2A);
    writeCommand(CMD_RASET); writeData(0x00); writeData(0xC7);

    writeCommand(CMD_TEON); writeData(0x00);
    writeCommand(0xD0); writeData(0xFF);
    writeCommand(0x38);
    writeCommand(CMD_DISPON);
}

// ---- 公开 API ----
void DriverST7305::begin() {
    pinMode(PIN_CS, OUTPUT);
    pinMode(PIN_DC, OUTPUT);
    pinMode(PIN_RST, OUTPUT);
    digitalWrite(PIN_CS, HIGH);
    digitalWrite(PIN_DC, HIGH);
    digitalWrite(PIN_RST, HIGH);

    SPI.begin(PIN_SCLK, -1, PIN_MOSI, PIN_CS);
    SPI.setFrequency(10000000);      // 10MHz
    SPI.setDataMode(SPI_MODE0);      // CPOL=0, CPHA=0
    SPI.setBitOrder(MSBFIRST);

    initRegs();

    clear(0xFF);  // 默认白色背景
    display();
}

void DriverST7305::clear(uint8_t color) {
    memset(framebuffer, color, FB_SIZE);
    fb_dirty = 1;
}

// 横屏像素设置: 每字节 2宽×4高像素块 (与官方 demo 一致)
void DriverST7305::setPixel(uint16_t x, uint16_t y, uint8_t color) {
    if (x >= DISPLAY_WIDTH || y >= DISPLAY_HEIGHT) return;

    uint16_t inv_y = DISPLAY_HEIGHT - 1 - y;
    uint16_t byte_x = x / 2;
    uint16_t block_y = inv_y / 4;

    uint32_t index = byte_x * (DISPLAY_HEIGHT / 4) + block_y;

    uint8_t local_x = x % 2;
    uint8_t local_y = inv_y % 4;
    uint8_t bit = 7 - (local_y * 2 + local_x);

    if (color)
        framebuffer[index] |= (1 << bit);
    else
        framebuffer[index] &= ~(1 << bit);
    fb_dirty = 1;
}

void DriverST7305::drawChar(uint16_t x0, uint16_t y0, char c,
                            const uint8_t *font,
                            uint8_t fw, uint8_t fh, uint8_t scale) {
    if (c < 32 || c > 127) c = '?';
    const uint8_t *glyph = font + (uint32_t)(c - 32) * fh;

    for (uint8_t row = 0; row < fh; row++) {
        uint8_t line = glyph[row];
        for (uint8_t col = 0; col < fw; col++) {
            if (!(line & (0x80 >> col))) continue;
            if (scale == 1) {
                setPixel(x0 + col, y0 + row, 1);
            } else {
                uint16_t px = x0 + col * scale;
                uint16_t py = y0 + row * scale;
                for (uint8_t sy = 0; sy < scale; sy++)
                    for (uint8_t sx = 0; sx < scale; sx++)
                        setPixel(px + sx, py + sy, 1);
            }
        }
    }
}

void DriverST7305::drawText(uint16_t x0, uint16_t y0, const char *text,
                            const uint8_t *font,
                            uint8_t fw, uint8_t fh, uint8_t scale) {
    uint16_t cx = x0;
    while (*text) {
        char ch = *text;
        if (ch == '\n') {
            cx = x0;
            y0 += fh * scale;
        } else {
            if (cx + fw * scale > DISPLAY_WIDTH) {
                cx = x0;
                y0 += fh * scale;
            }
            drawChar(cx, y0, ch, font, fw, fh, scale);
            cx += fw * scale;
        }
        text++;
    }
}

// 全屏刷新 (与官方 demo 一致)
void DriverST7305::display() {
    if (!fb_dirty) return;

    writeCommand(CMD_CASET);
    writeData(0x12); writeData(0x2A);

    writeCommand(CMD_RASET);
    writeData(0x00); writeData(0xC7);

    writeCommand(CMD_RAMWR);

    digitalWrite(PIN_DC, HIGH);
    digitalWrite(PIN_CS, LOW);
    SPI.writeBytes(framebuffer, FB_SIZE);
    digitalWrite(PIN_CS, HIGH);

    fb_dirty = 0;
}
