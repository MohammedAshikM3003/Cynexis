// VA-3.4.10 Stage D2 — Diagnostic UI Lifecycle (Home + Assistant only)
// Skips pre-creation of Rover, Arm, and Apps screens to measure reclaimed RAM.
// Production src/ui/ui.cpp remains unmodified.

#include <Arduino.h>
#include <esp_heap_caps.h>
#include "ui/ui.h"
#include "ui/ui_home.h"
#include "ui/ui_assistant.h"

static lv_obj_t *screen_home = NULL;
static lv_obj_t *screen_assistant = NULL;

static void log_ui_mem(const char *tag, uint32_t prev_dma) {
    uint32_t free_heap = ESP.getFreeHeap();
    uint32_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t largest_int = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t dma_free = heap_caps_get_free_size(MALLOC_CAP_DMA);
    int32_t delta = (int32_t)prev_dma - (int32_t)dma_free;
    Serial.printf("[STAGE-D2 %s] heap=%lu int=%lu largest=%lu dma=%lu delta_dma=-%ldB\n",
                  tag,
                  (unsigned long)free_heap,
                  (unsigned long)int_free,
                  (unsigned long)largest_int,
                  (unsigned long)dma_free,
                  (long)delta);
}

void ui_init(const SystemStatus &initial_status) {
    uint32_t dma0 = heap_caps_get_free_size(MALLOC_CAP_DMA);
    screen_home = ui_home_create(initial_status);
    log_ui_mem("POST_HOME", dma0);

    uint32_t dma1 = heap_caps_get_free_size(MALLOC_CAP_DMA);
    screen_assistant = ui_assistant_create();
    log_ui_mem("POST_ASSISTANT", dma1);

    Serial.println("[STAGE-D2 UI] Skipped pre-creation of Rover, Arm, and Apps screens");
    ui_boot_start(screen_home);
}

void ui_switch_to(ScreenId screen) {
    switch (screen) {
        case SCREEN_HOME:
            if (screen_home) lv_scr_load(screen_home);
            break;
        case SCREEN_ASSISTANT:
            if (screen_assistant) lv_scr_load(screen_assistant);
            break;
        case SCREEN_APPS:
            // Route Home <-> Assistant directly when Apps screen is skipped in Stage D2
            if (lv_scr_act() == screen_assistant) {
                if (screen_home) lv_scr_load(screen_home);
            } else {
                if (screen_assistant) lv_scr_load(screen_assistant);
            }
            break;
        default:
            Serial.printf("[STAGE-D2 UI] Screen %d skipped in Stage D2\n", (int)screen);
            break;
    }
}

