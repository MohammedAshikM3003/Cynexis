// VA-3.4.9 Stage C — I2S Capture Isolation Firmware
// Reuses unmodified production inmp441_test.cpp (:8765 + I2S DMA + HPF + VAD),
// assistant_conversation.cpp (:8766), and stt_tx_sm.cpp.
// No LVGL, no TFT, no Touch, no AI, no robot control.

#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "wifi_config.h"
#include "system/inmp441_test.h"
#include "system/assistant_conversation.h"

static uint32_t g_last_conv_ver = 0;
static uint32_t g_last_tick_ms = 0;
static uint32_t g_max_loop_ms = 0;
static uint32_t g_wifi_disc_count = 0;

static void print_mem_snapshot(const char *tag) {
    uint32_t free_heap = ESP.getFreeHeap();
    uint32_t min_heap = ESP.getMinFreeHeap();
    uint32_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t largest_int = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t dma_free = heap_caps_get_free_size(MALLOC_CAP_DMA);
    UBaseType_t stack_hwm = uxTaskGetStackHighWaterMark(nullptr);
    Serial.printf(
        "[STAGE-C %s] wifi=%d rssi=%d disc=%lu mic=%d cap=%d audio=%d proc=%d evt=%d ver=%lu "
        "heap=%lu min_heap=%lu int=%lu largest=%lu dma=%lu stack_hwm=%u max_loop_ms=%lu\n",
        tag,
        (int)WiFi.status(),
        (WiFi.status() == WL_CONNECTED) ? WiFi.RSSI() : 0,
        (unsigned long)g_wifi_disc_count,
        inmp441_is_enabled() ? 1 : 0,
        inmp441_is_capture_active() ? 1 : 0,
        inmp441_is_backend_connected() ? 1 : 0,
        inmp441_is_processing() ? 1 : 0,
        assistant_conv_is_event_connected() ? 1 : 0,
        (unsigned long)assistant_conv_get_version(),
        (unsigned long)free_heap,
        (unsigned long)min_heap,
        (unsigned long)int_free,
        (unsigned long)largest_int,
        (unsigned long)dma_free,
        (unsigned int)stack_hwm,
        (unsigned long)g_max_loop_ms);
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
        if (c == 'm' || c == 'M') {
            bool next = !inmp441_is_enabled();
            inmp441_set_enabled(next);
            Serial.printf("[STAGE-C CMD] mic=%s\n", next ? "ENABLED" : "DISABLED");
        } else if (c == 's' || c == 'S') {
            print_mem_snapshot("STATS");
        } else if (c == 'r' || c == 'R') {
            g_max_loop_ms = 0;
            Serial.println("[STAGE-C CMD] max_loop_ms reset");
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(800);
    Serial.println("===================================================");
    Serial.println(" CYNEXIS VA-3.4.9 STAGE C: I2S CAPTURE ISOLATION   ");
    Serial.println(" Commands: m=ToggleMic s=Stats r=ResetMaxLoop      ");
    Serial.println("===================================================");

    print_mem_snapshot("PRE_INIT");
    assistant_conv_setup();
    print_mem_snapshot("POST_EVENT_INIT");
    inmp441_test_setup();
    inmp441_set_enabled(true);
    print_mem_snapshot("POST_I2S_INIT");

    WiFi.onEvent(on_wifi_event);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    print_mem_snapshot("POST_WIFI_INIT");
}

void loop() {
    uint32_t loop_t0 = millis();
    handle_serial_cmd();

    inmp441_test_loop();
    assistant_conv_loop();

    uint32_t ver = assistant_conv_get_version();
    if (ver != g_last_conv_ver) {
        g_last_conv_ver = ver;
        (void)assistant_conv_get_effective_state();
    }

    uint32_t now = millis();
    if ((uint32_t)(now - g_last_tick_ms) >= 5000) {
        g_last_tick_ms = now;
        print_mem_snapshot("TICK");
    }

    uint32_t loop_dt = millis() - loop_t0;
    if (loop_dt > g_max_loop_ms) g_max_loop_ms = loop_dt;
    delay(2);
}

