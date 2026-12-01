#include "ui.h"
#include "ui_home.h"
#include "ui_rover.h"
#include "ui_arm.h"
#include "ui_apps.h"
#include "ui_assistant.h"
#include <Arduino.h>
#include <esp_heap_caps.h>

// Cached initial status for future lazy recreation of Home (H3+)
static SystemStatus g_cached_status;

// Screen object slots
static lv_obj_t *screen_home = NULL;
static lv_obj_t *screen_rover = NULL;
static lv_obj_t *screen_arm = NULL;
static lv_obj_t *screen_apps = NULL;
static lv_obj_t *screen_assistant = NULL;

// Lifecycle manager state
static ScreenId g_active_screen = SCREEN_BOOT;
static bool g_transition_in_progress = false;
static bool g_lazy_mode = false; // Retained false during H2 (eager mode); enabled per-screen in H3+

typedef lv_obj_t *(*ScreenCreateFn)();
typedef void (*ScreenDestroyFn)();

struct ScreenLifecycleEntry {
    ScreenId id;
    const char *name;
    lv_obj_t **slot;
    ScreenCreateFn create_fn;
    ScreenDestroyFn destroy_fn;
};

static lv_obj_t *create_home_wrapper() {
    return ui_home_create(g_cached_status);
}

static const ScreenLifecycleEntry k_screen_table[] = {
    { SCREEN_HOME,      "HOME",      &screen_home,      create_home_wrapper,  NULL },
    { SCREEN_ROVER,     "ROVER",     &screen_rover,     ui_rover_create,      NULL },
    { SCREEN_ARM,       "ARM",       &screen_arm,       ui_arm_create,        NULL },
    { SCREEN_APPS,      "APPS",      &screen_apps,      ui_apps_create,       NULL },
    { SCREEN_ASSISTANT, "ASSISTANT", &screen_assistant, ui_assistant_create,  NULL },
};

static const ScreenLifecycleEntry *find_screen_entry(ScreenId id) {
    const size_t count = sizeof(k_screen_table) / sizeof(k_screen_table[0]);
    for (size_t i = 0; i < count; i++) {
        if (k_screen_table[i].id == id) {
            return &k_screen_table[i];
        }
    }
    return NULL;
}

static void log_lifecycle_mem(const char *tag, const char *screen_name, uint32_t dur_ms) {
    uint32_t free_heap = ESP.getFreeHeap();
    uint32_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t dma_free = heap_caps_get_free_size(MALLOC_CAP_DMA);
    uint32_t largest_dma = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);
    Serial.printf("[UI LC %s] scr=%s dur_ms=%lu heap=%lu int=%lu dma=%lu largest_dma=%lu\n",
                  tag,
                  screen_name,
                  (unsigned long)dur_ms,
                  (unsigned long)free_heap,
                  (unsigned long)int_free,
                  (unsigned long)dma_free,
                  (unsigned long)largest_dma);
}

static lv_obj_t *ensure_screen_created(const ScreenLifecycleEntry *entry) {
    if (!entry || !entry->slot) {
        return NULL;
    }
    // Duplicate-creation prevention
    if (*entry->slot && lv_obj_is_valid(*entry->slot)) {
        return *entry->slot;
    }
    *entry->slot = NULL;
    if (!entry->create_fn) {
        return NULL;
    }

    uint32_t t0 = millis();
    lv_obj_t *created = entry->create_fn();
    uint32_t dt = millis() - t0;

    if (!created || !lv_obj_is_valid(created)) {
        Serial.printf("[UI LC ERR] Allocation failed creating screen=%s\n", entry->name);
        *entry->slot = NULL;
        return NULL;
    }

    *entry->slot = created;
    log_lifecycle_mem("CREATE", entry->name, dt);
    return created;
}

static void destroy_inactive_screen(const ScreenLifecycleEntry *entry, lv_obj_t *old_scr) {
    if (!entry || !entry->slot || !old_scr) {
        return;
    }
    if (lv_scr_act() == old_scr) {
        Serial.printf("[UI LC ERR] Refusing to delete active screen=%s\n", entry->name);
        return;
    }

    uint32_t t0 = millis();
    if (entry->destroy_fn) {
        entry->destroy_fn();
    }
    if (lv_obj_is_valid(old_scr)) {
        lv_obj_del_async(old_scr);
    }
    *entry->slot = NULL;
    uint32_t dt = millis() - t0;
    log_lifecycle_mem("DESTROY", entry->name, dt);
}

void ui_init(const SystemStatus &initial_status) {
    g_cached_status = initial_status;
    g_active_screen = SCREEN_BOOT;
    g_transition_in_progress = false;

    // H2 preserves eager creation; H3+ will switch to on-demand creation.
    ensure_screen_created(find_screen_entry(SCREEN_HOME));
    ensure_screen_created(find_screen_entry(SCREEN_ROVER));
    ensure_screen_created(find_screen_entry(SCREEN_ARM));
    ensure_screen_created(find_screen_entry(SCREEN_APPS));
    ensure_screen_created(find_screen_entry(SCREEN_ASSISTANT));

    log_lifecycle_mem("POST_INIT", "ALL_EAGER", 0);

    // Start non-blocking CYNEXIS boot animation (0.0s - 6.0s sequence)
    // Automatically transitions to screen_home when complete.
    if (screen_home && lv_obj_is_valid(screen_home)) {
        g_active_screen = SCREEN_HOME;
        ui_boot_start(screen_home);
    }
}

void ui_switch_to(ScreenId screen) {
    if (g_transition_in_progress) {
        Serial.printf("[UI LC] Transition already in progress; ignoring switch to %d\n", (int)screen);
        return;
    }

    const ScreenLifecycleEntry *target_entry = find_screen_entry(screen);
    if (!target_entry) {
        switch (screen) {
            case SCREEN_CAMERA:      Serial.println("[UI NAV] Camera App tapped (screen pending implementation)"); break;
            case SCREEN_DEMO:        Serial.println("[UI NAV] Demo App tapped (screen pending implementation)"); break;
            case SCREEN_GALLERY:     Serial.println("[UI NAV] Gallery App tapped (screen pending implementation)"); break;
            case SCREEN_CONTROL:     Serial.println("[UI NAV] Control App tapped (screen pending implementation)"); break;
            case SCREEN_STATUS:      Serial.println("[UI NAV] Status App tapped (screen pending implementation)"); break;
            case SCREEN_ALERTS:      Serial.println("[UI NAV] Alerts App tapped (screen pending implementation)"); break;
            case SCREEN_EMERGENCY:   Serial.println("[APP DRAWER] Emergency selected"); break;
            case SCREEN_SETTINGS:    Serial.println("[APP DRAWER] Settings selected"); break;
            case SCREEN_LOGS:        Serial.println("[APP DRAWER] Logs selected"); break;
            case SCREEN_CALIBRATION: Serial.println("[APP DRAWER] Calibration selected"); break;
            default:                 break;
        }
        return;
    }

    g_transition_in_progress = true;

    ScreenId prev_id = g_active_screen;
    const ScreenLifecycleEntry *prev_entry = find_screen_entry(prev_id);
    lv_obj_t *prev_scr = (prev_entry && prev_entry->slot) ? *prev_entry->slot : NULL;

    lv_obj_t *next_scr = ensure_screen_created(target_entry);
    if (!next_scr || !lv_obj_is_valid(next_scr)) {
        // Allocation failure: preserve current active screen
        g_transition_in_progress = false;
        return;
    }

    if (lv_scr_act() != next_scr) {
        lv_scr_load(next_scr);
    }
    g_active_screen = screen;

    if (g_lazy_mode && prev_entry && prev_entry->id != screen && prev_scr && prev_scr != next_scr && prev_entry->destroy_fn) {
        destroy_inactive_screen(prev_entry, prev_scr);
    }

    g_transition_in_progress = false;
}

ScreenId ui_get_active_screen() {
    return g_active_screen;
}

bool ui_is_transition_in_progress() {
    return g_transition_in_progress;
}

void ui_set_lazy_mode(bool enabled) {
    g_lazy_mode = enabled;
}
