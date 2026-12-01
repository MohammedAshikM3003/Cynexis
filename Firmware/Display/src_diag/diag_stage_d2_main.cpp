// VA-3.4.10 Stage D2 — UI Memory Isolation Firmware (Home + Assistant only)
// Mirrors Stage D (diag_stage_d_main.cpp) with skipped Rover/Arm/Apps pre-creation
// via diag_stage_d2_ui.cpp and added utterance/navigation instrumentation.
// Production src/** remains completely unmodified.

#include <Arduino.h>
#include <WiFi.h>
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

static SystemStatus sys_status = {
    .rover = {
        .title = "ROVER",
        .connected = true,
        .battery = 85,
        .state = "Ready",
        .hex_color = 0x2563EB
    },
    .control_glove = {
        .title = "CONTROL GLOVE",
        .connected = true,
        .battery = 92,
        .state = "Ready",
        .hex_color = 0x0D9488
    },
    .status_glove = {
        .title = "STATUS GLOVE",
        .connected = true,
        .battery = 78,
        .state = "Active",
        .hex_color = 0x4F46E5
    }
};

static TimeData g_time_data;
static uint32_t g_last_tick_ms = 0;
static uint32_t g_max_loop_ms = 0;
static uint32_t g_max_lvgl_ms = 0;
static uint32_t g_wifi_disc_count = 0;
static bool     g_prev_speech = false;
static bool     g_prev_proc = false;
static uint32_t g_prev_ver = 0;

// Non-blocking 20-cycle Home <-> Assistant navigation test (D2-6)
static bool     g_nav_test_active = false;
static uint8_t  g_nav_cycles_done = 0;
static uint32_t g_nav_last_step_ms = 0;
static uint32_t g_nav_start_dma = 0;

static void print_mem_snapshot(const char *tag) {
    uint32_t free_heap = ESP.getFreeHeap();
    uint32_t min_heap = ESP.getMinFreeHeap();
    uint32_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t largest_int = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t dma_free = heap_caps_get_free_size(MALLOC_CAP_DMA);
    uint32_t largest_dma = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);
    UBaseType_t stack_hwm = uxTaskGetStackHighWaterMark(nullptr);
    Serial.printf(
        "[STAGE-D2 %s] wifi=%d rssi=%d disc=%lu mic=%d cap=%d speech=%d audio=%d proc=%d evt=%d ver=%lu "
        "heap=%lu min_heap=%lu int=%lu largest_int=%lu dma=%lu largest_dma=%lu stack_hwm=%u max_loop_ms=%lu max_lvgl_ms=%lu\n",
        tag,
        (int)WiFi.status(),
        (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0,
        (unsigned long)g_wifi_disc_count,
        inmp441_is_enabled() ? 1 : 0,
        inmp441_is_capture_active() ? 1 : 0,
        inmp441_vad_is_speech() ? 1 : 0,
        inmp441_is_backend_connected() ? 1 : 0,
        inmp441_is_processing() ? 1 : 0,
        assistant_conv_is_event_connected() ? 1 : 0,
        (unsigned long)assistant_conv_get_version(),
        (unsigned long)free_heap,
        (unsigned long)min_heap,
        (unsigned long)int_free,
        (unsigned long)largest_int,
        (unsigned long)dma_free,
        (unsigned long)largest_dma,
        (unsigned int)stack_hwm,
        (unsigned long)g_max_loop_ms,
        (unsigned long)g_max_lvgl_ms);
}

static void on_wifi_event(WiFiEvent_t event, WiFiEventInfo_t info) {
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_CONNECTED:
            Serial.printf("[WIFI EVT] STA_CONNECTED ch=%u\n", info.wifi_sta_connected.channel);
            break;
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            Serial.printf("[WIFI EVT] GOT_IP ip=%s gw=%s rssi=%d\n",
                          WiFi.localIP().toString().c_str(),
                          WiFi.gatewayIP().toString().c_str(),
                          WiFi.RSSI());
            break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            g_wifi_disc_count++;
            Serial.printf("[WIFI EVT] STA_DISCONNECTED reason=%u total_disc=%lu\n",
                          info.wifi_sta_disconnected.reason,
                          (unsigned long)g_wifi_disc_count);
            break;
        default:
            break;
    }
}

static void handle_serial_cmd() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r' || c == '\n' || c == ' ') continue;
        if (c == 's' || c == 'S') {
            print_mem_snapshot("STATS");
        } else if (c == 'r' || c == 'R') {
            g_max_loop_ms = 0;
            g_max_lvgl_ms = 0;
            Serial.println("[STAGE-D2 CMD] timing watermarks reset");
        } else if (c == 'h' || c == 'H') {
            ui_switch_to(SCREEN_HOME);
            print_mem_snapshot("NAV_HOME");
        } else if (c == 'a' || c == 'A') {
            ui_switch_to(SCREEN_ASSISTANT);
            print_mem_snapshot("NAV_ASST");
        } else if (c == 'm' || c == 'M') {
            bool next = !inmp441_is_enabled();
            inmp441_set_enabled(next);
            Serial.printf("[STAGE-D2 CMD] mic=%s\n", next ? "ON" : "OFF");
            print_mem_snapshot("MIC_TOGGLE");
        } else if (c == 'n' || c == 'N') {
            g_nav_test_active = true;
            g_nav_cycles_done = 0;
            g_nav_last_step_ms = 0;
            g_nav_start_dma = heap_caps_get_free_size(MALLOC_CAP_DMA);
            print_mem_snapshot("NAV20_START");
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(1000);

    Serial.println("===================================================");
    Serial.println(" CYNEXIS VA-3.4.10 STAGE D2: UI MEMORY ISOLATION   ");
    Serial.println(" Commands: s=Stats r=Reset h=Home a=Asst m=Mic n=Nav20");
    Serial.println("===================================================");

    WiFi.onEvent(on_wifi_event);
    print_mem_snapshot("PRE_INIT");

    inmp441_test_setup();
    assistant_conv_setup();
    print_mem_snapshot("POST_I2S_EVT");

    pinMode(TOUCH_CS, OUTPUT);
    digitalWrite(TOUCH_CS, HIGH);

    touch_hardware_init();
    display_init();
    touch_lvgl_init();
    print_mem_snapshot("POST_DISP");

    ui_init(sys_status);
    print_mem_snapshot("POST_UI");

    time_manager_init();
    print_mem_snapshot("POST_WIFI");
    g_prev_ver = assistant_conv_get_version();
}

void loop() {
    uint32_t loop_t0 = millis();
    handle_serial_cmd();

    inmp441_test_loop();
    assistant_conv_loop();

    // Utterance lifecycle memory checkpoints
    bool cur_speech = inmp441_vad_is_speech();
    bool cur_proc = inmp441_is_processing();
    uint32_t cur_ver = assistant_conv_get_version();
    if (cur_speech && !g_prev_speech) {
        print_mem_snapshot("UTT_START");
    } else if (!cur_speech && g_prev_speech) {
        print_mem_snapshot("UTT_END");
    }
    if (cur_proc != g_prev_proc && !cur_proc) {
        print_mem_snapshot("POST_REPLY");
    }
    if (cur_ver != g_prev_ver) {
        g_prev_ver = cur_ver;
        print_mem_snapshot("POST_EVT");
    }
    g_prev_speech = cur_speech;
    g_prev_proc = cur_proc;

    // Non-blocking 20-cycle Home <-> Assistant navigation test (D2-6)
    if (g_nav_test_active && (uint32_t)(loop_t0 - g_nav_last_step_ms) >= 150) {
        g_nav_last_step_ms = loop_t0;
        if (g_nav_cycles_done < 40) {
            ui_switch_to((g_nav_cycles_done % 2 == 0) ? SCREEN_ASSISTANT : SCREEN_HOME);
            g_nav_cycles_done++;
        } else {
            g_nav_test_active = false;
            uint32_t end_dma = heap_caps_get_free_size(MALLOC_CAP_DMA);
            Serial.printf("[STAGE-D2 NAV20_DONE] start_dma=%lu end_dma=%lu diff=%ldB\n",
                          (unsigned long)g_nav_start_dma,
                          (unsigned long)end_dma,
                          (long)((int32_t)end_dma - (int32_t)g_nav_start_dma));
            print_mem_snapshot("NAV20_END");
        }
    }

    static uint32_t last_tick = millis();
    uint32_t now = millis();
    if (now != last_tick) {
        lv_tick_inc(now - last_tick);
        last_tick = now;
    }

    uint32_t lv_t0 = millis();
    lv_timer_handler();
    uint32_t lv_dt = millis() - lv_t0;
    if (lv_dt > g_max_lvgl_ms) g_max_lvgl_ms = lv_dt;

    if (time_manager_update(g_time_data)) {
        ui_home_update_clock(g_time_data);
    }

    if ((uint32_t)(now - g_last_tick_ms) >= 5000) {
        g_last_tick_ms = now;
        print_mem_snapshot("TICK");
    }

    uint32_t loop_dt = millis() - loop_t0;
    if (loop_dt > g_max_loop_ms) g_max_loop_ms = loop_dt;
    delay(5);
}

