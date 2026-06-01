#pragma once
#include "driver_st7305.h"
#include "protocol.h"
#include <math.h>

// 96x96 pixel icons drawn directly to ST7305 framebuffer

#define ICON_SIZE 96
#define ICON_CX 200
#define ICON_CY 130

static void fb_set(DriverST7305 *fb, int x, int y, bool on) {
    if (x >= 0 && x < DISPLAY_WIDTH && y >= 0 && y < DISPLAY_HEIGHT)
        fb->setPixel(x, y, on ? 1 : 0);
}

static void fb_fill_circle(DriverST7305 *fb, int cx, int cy, int r, bool on) {
    for (int y = cy - r; y <= cy + r; y++)
        for (int x = cx - r; x <= cx + r; x++)
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r)
                fb_set(fb, x, y, on);
}

static void fb_ring(DriverST7305 *fb, int cx, int cy, int r_out, int r_in, bool on) {
    for (int y = cy - r_out; y <= cy + r_out; y++)
        for (int x = cx - r_out; x <= cx + r_out; x++) {
            int d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
            if (d2 <= r_out * r_out && d2 >= r_in * r_in)
                fb_set(fb, x, y, on);
        }
}

static void fb_fill_rect(DriverST7305 *fb, int x0, int y0, int x1, int y1, bool on) {
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++)
            fb_set(fb, x, y, on);
}

static void fb_fill_polygon(DriverST7305 *fb, int points[][2], int n, bool on) {
    // Find bounding box
    int minY = 999, maxY = -1;
    for (int i = 0; i < n; i++) {
        if (points[i][1] < minY) minY = points[i][1];
        if (points[i][1] > maxY) maxY = points[i][1];
    }
    // Scanline fill
    for (int y = minY; y <= maxY; y++) {
        int crossings[32], cnt = 0;
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            int y0 = points[i][1], y1 = points[j][1];
            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y)) {
                float x = points[i][0] + (float)(y - y0) / (y1 - y0) * (points[j][0] - points[i][0]);
                crossings[cnt++] = (int)x;
            }
        }
        // Sort crossings
        for (int i = 0; i < cnt - 1; i++)
            for (int j = i + 1; j < cnt; j++)
                if (crossings[i] > crossings[j]) { int t = crossings[i]; crossings[i] = crossings[j]; crossings[j] = t; }
        // Fill between pairs
        for (int i = 0; i + 1 < cnt; i += 2)
            for (int x = crossings[i]; x <= crossings[i + 1]; x++)
                fb_set(fb, x, y, on);
    }
}

static void icon_clear(DriverST7305 *fb) {
    for (int y = ICON_CY - 48; y <= ICON_CY + 47; y++)
        for (int x = ICON_CX - 48; x <= ICON_CX + 47; x++)
            fb_set(fb, x, y, false);
}

// IDLE: 3 concentric rings + center dot + 4 cardinal dots
static void icon_draw_idle(DriverST7305 *fb) {
    icon_clear(fb);
    fb_ring(fb, ICON_CX, ICON_CY, 40, 37, true);
    fb_ring(fb, ICON_CX, ICON_CY, 26, 24, true);
    fb_ring(fb, ICON_CX, ICON_CY, 12, 10, true);
    fb_fill_circle(fb, ICON_CX, ICON_CY, 4, true);
    fb_fill_circle(fb, ICON_CX, ICON_CY - 34, 2, true);
    fb_fill_circle(fb, ICON_CX, ICON_CY + 34, 2, true);
    fb_fill_circle(fb, ICON_CX - 34, ICON_CY, 2, true);
    fb_fill_circle(fb, ICON_CX + 34, ICON_CY, 2, true);
}

// WORKING: gear with 10 trapezoidal teeth
static void icon_draw_working(DriverST7305 *fb) {
    icon_clear(fb);
    fb_fill_circle(fb, ICON_CX, ICON_CY, 24, true);
    fb_fill_circle(fb, ICON_CX, ICON_CY, 14, false);
    fb_fill_circle(fb, ICON_CX, ICON_CY, 5, true);

    float r_inner = 22, r_outer = 33;
    float w_inner = 8, w_outer = 5;
    for (int i = 0; i < 10; i++) {
        float a = i * 36.0f * 3.14159f / 180.0f;
        float tx = -sinf(a), ty = cosf(a);
        float ca = cosf(a), sa = sinf(a);
        int pts[4][2] = {
            { (int)(ICON_CX + r_inner*ca - w_inner*tx), (int)(ICON_CY + r_inner*sa - w_inner*ty) },
            { (int)(ICON_CX + r_inner*ca + w_inner*tx), (int)(ICON_CY + r_inner*sa + w_inner*ty) },
            { (int)(ICON_CX + r_outer*ca + w_outer*tx), (int)(ICON_CY + r_outer*sa + w_outer*ty) },
            { (int)(ICON_CX + r_outer*ca - w_outer*tx), (int)(ICON_CY + r_outer*sa - w_outer*ty) }
        };
        fb_fill_polygon(fb, pts, 4, true);
    }
}

// EXECUTING: terminal window
static void icon_draw_executing(DriverST7305 *fb) {
    icon_clear(fb);
    // Window frame
    fb_fill_rect(fb, 8, 12, 88, 84, false);
    // Border (2px)
    fb_fill_rect(fb, 8, 12, 88, 14, true);   // top
    fb_fill_rect(fb, 8, 82, 88, 84, true);   // bottom
    fb_fill_rect(fb, 8, 12, 10, 84, true);   // left
    fb_fill_rect(fb, 86, 12, 88, 84, true);  // right
    // Title bar separator
    fb_fill_rect(fb, 8, 24, 88, 26, true);
    // Title bar dots
    fb_fill_rect(fb, 16, 16, 22, 22, true);
    fb_fill_rect(fb, 28, 16, 34, 22, true);
    fb_fill_rect(fb, 40, 16, 46, 22, true);
    // Cursor block
    fb_fill_rect(fb, 16, 32, 24, 44, true);
    // Output lines
    fb_fill_rect(fb, 16, 62, 70, 63, true);
    fb_fill_rect(fb, 16, 70, 55, 71, true);
}

// WAITING: hourglass with sand
static void icon_draw_waiting(DriverST7305 *fb) {
    icon_clear(fb);
    // Top bar
    fb_fill_rect(fb, 20, 10, 76, 15, true);
    // Bottom bar
    fb_fill_rect(fb, 20, 81, 76, 86, true);
    // Top triangle (filled, then hollow out)
    int top_tri[3][2] = {{24, 18}, {72, 18}, {ICON_CX, ICON_CX - 2}};
    fb_fill_polygon(fb, top_tri, 3, true);
    int top_hollow[3][2] = {{34, 22}, {62, 22}, {ICON_CX, ICON_CX - 10}};
    fb_fill_polygon(fb, top_hollow, 3, false);
    // Bottom triangle
    int bot_tri[3][2] = {{24, 78}, {72, 78}, {ICON_CX, ICON_CX + 2}};
    fb_fill_polygon(fb, bot_tri, 3, true);
    int bot_hollow[3][2] = {{34, 74}, {62, 74}, {ICON_CX, ICON_CX + 10}};
    fb_fill_polygon(fb, bot_hollow, 3, false);
    // Sand grains falling
    for (int dy = -6; dy <= 6; dy += 3)
        fb_fill_rect(fb, ICON_CX - 1, ICON_CY + dy - 1, ICON_CX + 1, ICON_CY + dy + 1, true);
    // Sand pile at bottom
    fb_fill_circle(fb, ICON_CX, ICON_CY + 13, 7, true);
}

static DeviceState last_icon_state = (DeviceState)-1;

static void icon_update(DriverST7305 *fb, DeviceState state) {
    switch (state) {
        case STATE_IDLE:     icon_draw_idle(fb); break;
        case STATE_WORKING:  icon_draw_working(fb); break;
        case STATE_EXECUTING: icon_draw_executing(fb); break;
        case STATE_WAITING:  icon_draw_waiting(fb); break;
    }
}
