#include <Arduino.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "display/display.h"
#include "touch/touch.h"
#include "ui/ui.h"
#include "ui/ui_home.h"
#include "system/time_manager.h"

#include "system/inmp441_test.h"
#include "system/assistant_conversation.h"

// System status with plain integer POD color representations
static SystemStatus sys_status = {
    .rover = {
        .title = "ROVER",
        .connected = true,
        .battery = 85,
        .state = "Ready",
        .hex_color = 0x2563EB // Vibrant Blue
    },
    .control_glove = {
        .title = "CONTROL GLOVE",
        .connected = true,
        .battery = 92,
        .state = "Ready",
        .hex_color = 0x0D9488 // Teal
    },
    .status_glove = {
        .title = "STATUS GLOVE",
        .connected = true,
        .battery = 78,
        .state = "Active",
        .hex_color = 0x4F46E5 // Indigo
    }
};

static TimeData g_time_data;
static uint32_t g_last_mem_log_ms = 0;
static uint32_t g_max_loop_ms = 0;
static uint32_t g_max_lvgl_ms = 0;

static void log_system_metrics() {
    uint32_t free_heap = ESP.getFreeHeap();
    uint32_t min_heap = ESP.getMinFreeHeap();
    uint32_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t largest_int = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t dma_free = heap_caps_get_free_size(MALLOC_CAP_DMA);
    uint32_t largest_dma = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);
    UBaseType_t stack_hwm = uxTaskGetStackHighWaterMark(nullptr);
    Serial.printf(
        "[SYS MEM] scr=%d heap=%lu min_heap=%lu int=%lu largest_int=%lu dma=%lu largest_dma=%lu "
        "stack_hwm=%u max_lvgl_ms=%lu max_loop_ms=%lu\n",
        (int)ui_get_active_screen(),
        (unsigned long)free_heap,
        (unsigned long)min_heap,
        (unsigned long)int_free,
        (unsigned long)largest_int,
        (unsigned long)dma_free,
        (unsigned long)largest_dma,
        (unsigned int)stack_hwm,
        (unsigned long)g_max_lvgl_ms,
        (unsigned long)g_max_loop_ms);
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("=========================================");
    Serial.println("   CYNEXIS ESP32 TOUCH DISPLAY SYSTEM    ");
    Serial.println("=========================================");

    // INMP441 Microphone & VA-3 Conversation Model Setup
    inmp441_test_setup();
    assistant_conv_setup();

    // 1. Ensure TOUCH_CS is HIGH (deselected) before SPI initialization
    pinMode(TOUCH_CS, OUTPUT);
    digitalWrite(TOUCH_CS, HIGH);

    // 2. Hardware SPI touch setup FIRST (runs touch.begin())
    touch_hardware_init();

    // 3. Hardware TFT & LVGL setup SECOND (runs tft.init(), lv_init(), registers display driver)
    display_init();

    // 4. Register touch input driver with LVGL THIRD (after lv_init())
    touch_lvgl_init();

    // 5. Initialize Full UI (Home Screen + Wallpaper + Clock + Status Cards)
    ui_init(sys_status);

    // 6. Initialize Wi-Fi & NTP Time Manager
    time_manager_init();

    Serial.println("[SYSTEM] CYNEXIS Display Firmware Initialized Successfully!");
    Serial.println("=========================================");
}

void loop() {
    uint32_t loop_t0 = millis();

    // Run INMP441 Microphone & VA-3 Event Loop
    inmp441_test_loop();
    assistant_conv_loop();

    // 1. Precise millisecond tick increment for LVGL internal scheduler
    static uint32_t last_tick = millis();
    uint32_t now = millis();
    if (now != last_tick) {
        lv_tick_inc(now - last_tick);
        last_tick = now;
    }

    // 2. Execute LVGL internal task handler
    uint32_t lv_t0 = millis();
    lv_timer_handler();
    uint32_t lv_dt = millis() - lv_t0;
    if (lv_dt > g_max_lvgl_ms) {
        g_max_lvgl_ms = lv_dt;
    }

    // 3. Update NTP Time Manager & Refresh Home Clock UI
    if (time_manager_update(g_time_data)) {
        ui_home_update_clock(g_time_data);
    }

    // 4. Bounded periodic memory & timing diagnostics (every 10s)
    if ((uint32_t)(now - g_last_mem_log_ms) >= 10000) {
        g_last_mem_log_ms = now;
        log_system_metrics();
    }

    uint32_t loop_dt = millis() - loop_t0;
    if (loop_dt > g_max_loop_ms) {
        g_max_loop_ms = loop_dt;
    }

    delay(5);
}
