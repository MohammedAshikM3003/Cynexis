#include "display.h"

TFT_eSPI tft = TFT_eSPI();

// LVGL Display Buffer (10 lines buffer for 320px width)
static lv_disp_draw_buf_t draw_buf;
static lv_color_t buf[SCREEN_WIDTH * 10];

// H7.5 Bounded display flush profiling
static uint32_t g_flush_calls = 0;
static uint64_t g_flush_total_us = 0;
static uint32_t g_flush_max_us = 0;

// Flush callback for LVGL display driver
static void my_disp_flush(lv_disp_drv_t *disp, const lv_area_t *area, lv_color_t *color_p) {
    uint64_t t0 = esp_timer_get_time();
    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);

    tft.startWrite();
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.pushColors((uint16_t *)&color_p->full, w * h, true);
    tft.endWrite();

    uint32_t dt = (uint32_t)(esp_timer_get_time() - t0);
    g_flush_calls++;
    g_flush_total_us += dt;
    if (dt > g_flush_max_us) g_flush_max_us = dt;

    lv_disp_flush_ready(disp);
}

void display_get_flush_stats(uint32_t *calls, uint32_t *mean_us, uint32_t *max_us) {
    if (calls) *calls = g_flush_calls;
    if (mean_us) *mean_us = (g_flush_calls > 0) ? (uint32_t)(g_flush_total_us / g_flush_calls) : 0;
    if (max_us) *max_us = g_flush_max_us;
}

void display_init() {
    // Initialize TFT Hardware
    tft.init();
    tft.setRotation(1); // Landscape 320x240

    // Initialize LVGL Engine
    lv_init();

    // Initialize LVGL Display Buffer
    lv_disp_draw_buf_init(&draw_buf, buf, NULL, SCREEN_WIDTH * 10);

    // Register LVGL Display Driver
    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = SCREEN_WIDTH;
    disp_drv.ver_res = SCREEN_HEIGHT;
    disp_drv.flush_cb = my_disp_flush;
    disp_drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&disp_drv);
}
