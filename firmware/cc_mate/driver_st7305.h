#pragma once
#include <Arduino.h>
#include <SPI.h>
#include "config.h"

class DriverST7305 {
public:
    void begin();
    void clear(uint8_t color);       // 0=黑 0xFF=白
    void setPixel(uint16_t x, uint16_t y, uint8_t color);
    void drawChar(uint16_t x, uint16_t y, char c,
                  const uint8_t *font, uint8_t fw, uint8_t fh,
                  uint8_t scale = 1);
    void drawText(uint16_t x, uint16_t y, const char *text,
                  const uint8_t *font, uint8_t fw, uint8_t fh,
                  uint8_t scale = 1);
    void display();                   // 全屏刷新

    uint8_t framebuffer[FB_SIZE];

private:
    uint8_t fb_dirty;
    void writeCommand(uint8_t cmd);
    void writeData(uint8_t data);
    void reset();
    void initRegs();
};
