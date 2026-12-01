#ifndef DISPLAY_H
#define DISPLAY_H

#include <Arduino.h>
#include <TFT_eSPI.h>
#include <lvgl.h>

#define SCREEN_WIDTH  320
#define SCREEN_HEIGHT 240

extern TFT_eSPI tft;

void display_init();
void display_get_flush_stats(uint32_t *calls, uint32_t *mean_us, uint32_t *max_us);

#endif // DISPLAY_H
