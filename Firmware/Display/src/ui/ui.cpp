#include "ui.h"
#include "ui_home.h"
#include "ui_rover.h"
#include "ui_arm.h"
#include "ui_apps.h"
#include "ui_assistant.h"
#include "ui_camera.h"
#include "ui_demo.h"
#include "ui_gallery.h"
#include "ui_control_glove.h"
#include "ui_status_glove.h"
#include "ui_alerts.h"
#include "ui_emergency.h"
#include <Arduino.h>
#include <esp_heap_caps.h>

// Cached initial status for lazy recreation of Home
static SystemStatus g_cached_status;

// Screen object slots
static lv_obj_t *screen_home = NULL;
static lv_obj_t *screen_rover = NULL;
static lv_obj_t *screen_arm = NULL;
static lv_obj_t *screen_apps = NULL;
static lv_obj_t *screen_assistant = NULL;
static lv_obj_t *screen_camera = NULL;
static lv_obj_t *screen_demo = NULL;
static lv_obj_t *screen_gallery = NULL;
static lv_obj_t *screen_control = NULL;
static lv_obj_t *screen_status = NULL;
static lv_obj_t *screen_alerts = NULL;
static lv_obj_t *screen_emergency = NULL;

// Lifecycle manager state
static ScreenId g_active_screen = SCREEN_BOOT;
static bool g_transition_in_progress = false;

typedef lv_obj_t *(*ScreenCreateFn)();
typedef void (*ScreenDestroyFn)();

struct ScreenLifecycleEntry {
    ScreenId id;
    const char *name;
    ScreenPolicy policy;
    lv_obj_t **slot;
    ScreenCreateFn create_fn;
    ScreenDestroyFn destroy_fn;
};

struct ScreenRuntimeState {
    bool pending_delete;
    lv_obj_t *pending_delete_obj;
    uint32_t instance_id;
    uint32_t delete_req_ms;
};

static lv_obj_t *create_home_wrapper() {
    return ui_home_create(g_cached_status);
}

// Per-screen lifecycle policy (ALL implemented screens use POLICY_LAZY)
static const ScreenLifecycleEntry k_screen_table[] = {
    { SCREEN_HOME,      "HOME",      POLICY_LAZY, &screen_home,      create_home_wrapper, ui_home_destroy },
    { SCREEN_APPS,      "APPS",      POLICY_LAZY, &screen_apps,      ui_apps_create,      ui_apps_destroy },
    { SCREEN_ASSISTANT, "ASSISTANT", POLICY_LAZY, &screen_assistant, ui_assistant_create, ui_assistant_destroy },
    { SCREEN_CAMERA,    "CAMERA",    POLICY_LAZY, &screen_camera,    ui_camera_create,    ui_camera_destroy },
    { SCREEN_DEMO,      "DEMO",      POLICY_LAZY, &screen_demo,      ui_demo_create,      ui_demo_destroy },
    { SCREEN_GALLERY,   "GALLERY",   POLICY_LAZY, &screen_gallery,   ui_gallery_create,   ui_gallery_destroy },
    { SCREEN_CONTROL,   "CONTROL",   POLICY_LAZY, &screen_control,   ui_control_glove_create, ui_control_glove_destroy },
    { SCREEN_STATUS,    "STATUS",    POLICY_LAZY, &screen_status,    ui_status_glove_create,  ui_status_glove_destroy },
    { SCREEN_ALERTS,    "ALERTS",    POLICY_LAZY, &screen_alerts,    ui_alerts_create,        ui_alerts_destroy },
    { SCREEN_EMERGENCY, "EMERGENCY", POLICY_LAZY, &screen_emergency, ui_emergency_create,     ui_emergency_destroy },
    { SCREEN_ROVER,     "ROVER",     POLICY_LAZY, &screen_rover,     ui_rover_create,     ui_rover_destroy },
    { SCREEN_ARM,       "ARM",       POLICY_LAZY, &screen_arm,       ui_arm_create,       ui_arm_destroy },
};

static const size_t k_screen_count = sizeof(k_screen_table) / sizeof(k_screen_table[0]);
static ScreenRuntimeState g_screen_rt[k_screen_count] = {};

static int find_screen_index(ScreenId id) {
    for (size_t i = 0; i < k_screen_count; i++) {
        if (k_screen_table[i].id == id) {
            return (int)i;
        }
    }
    return -1;
}

static void log_lifecycle_mem(const char *tag, const char *screen_name, uint32_t dur_ms) {
    uint32_t free_heap = ESP.getFreeHeap();
    uint32_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t largest_int = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    uint32_t dma_free = heap_caps_get_free_size(MALLOC_CAP_DMA);
    uint32_t largest_dma = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);
    Serial.printf("[UI LC %s] scr=%s dur_ms=%lu heap=%lu int=%lu largest_int=%lu dma=%lu largest_dma=%lu\n",
                  tag,
                  screen_name,
                  (unsigned long)dur_ms,
                  (unsigned long)free_heap,
                  (unsigned long)int_free,
                  (unsigned long)largest_int,
                  (unsigned long)dma_free,
                  (unsigned long)largest_dma);
}

static void on_screen_deleted_cb(lv_event_t *e) {
    if (!e || lv_event_get_code(e) != LV_EVENT_DELETE) {
        return;
    }
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || (size_t)idx >= k_screen_count) {
        return;
    }
    lv_obj_t *deleted_obj = lv_event_get_target(e);
    ScreenRuntimeState &rt = g_screen_rt[idx];
    const ScreenLifecycleEntry &entry = k_screen_table[idx];

    // Guard: an old deletion callback must never clear a newer screen instance
    if (rt.pending_delete && rt.pending_delete_obj == deleted_obj) {
        uint32_t dt = millis() - rt.delete_req_ms;
        rt.pending_delete = false;
        rt.pending_delete_obj = NULL;
        log_lifecycle_mem("POST_DELETE", entry.name, dt);
    } else if (*entry.slot == deleted_obj) {
        *entry.slot = NULL;
    }
}

static bool any_delete_pending() {
    for (size_t i = 0; i < k_screen_count; i++) {
        if (g_screen_rt[i].pending_delete) {
            return true;
        }
    }
    return false;
}

static lv_obj_t *ensure_screen_created(int idx) {
    if (idx < 0 || (size_t)idx >= k_screen_count) {
        return NULL;
    }
    const ScreenLifecycleEntry &entry = k_screen_table[idx];
    ScreenRuntimeState &rt = g_screen_rt[idx];
    if (!entry.slot) {
        return NULL;
    }

    // Prevent premature recreation while previous instance of this screen is awaiting async deletion
    if (rt.pending_delete) {
        Serial.printf("[UI LC WARN] Screen %s awaiting async deletion; deferring creation\n", entry.name);
        return NULL;
    }

    // Duplicate-creation prevention
    if (*entry.slot && lv_obj_is_valid(*entry.slot)) {
        return *entry.slot;
    }
    *entry.slot = NULL;
    if (!entry.create_fn) {
        return NULL;
    }

    log_lifecycle_mem("PRE_CREATE", entry.name, 0);
    uint32_t t0 = millis();
    lv_obj_t *created = entry.create_fn();
    uint32_t dt = millis() - t0;

    if (!created || !lv_obj_is_valid(created)) {
        Serial.printf("[UI LC ERR] Allocation failed creating screen=%s\n", entry.name);
        *entry.slot = NULL;
        return NULL;
    }

    rt.instance_id++;
    lv_obj_add_event_cb(created, on_screen_deleted_cb, LV_EVENT_DELETE, (void *)(intptr_t)idx);
    *entry.slot = created;
    log_lifecycle_mem("POST_CREATE", entry.name, dt);
    return created;
}

static void destroy_inactive_screen(int idx, lv_obj_t *old_scr) {
    if (idx < 0 || (size_t)idx >= k_screen_count || !old_scr) {
        return;
    }
    const ScreenLifecycleEntry &entry = k_screen_table[idx];
    ScreenRuntimeState &rt = g_screen_rt[idx];
    if (!entry.slot || entry.policy != POLICY_LAZY) {
        return;
    }
    if (lv_scr_act() == old_scr) {
        Serial.printf("[UI LC ERR] Refusing to delete active screen=%s\n", entry.name);
        return;
    }
    if (rt.pending_delete && rt.pending_delete_obj == old_scr) {
        Serial.printf("[UI LC WARN] Duplicate async delete ignored for screen=%s\n", entry.name);
        return;
    }

    if (entry.destroy_fn) {
        entry.destroy_fn();
    }
    *entry.slot = NULL;

    if (lv_obj_is_valid(old_scr)) {
        rt.pending_delete = true;
        rt.pending_delete_obj = old_scr;
        rt.delete_req_ms = millis();
        lv_obj_del_async(old_scr);
        Serial.printf("[UI LC DESTROY_SCHED] scr=%s\n", entry.name);
    }
}

void ui_init(const SystemStatus &initial_status) {
    g_cached_status = initial_status;
    g_active_screen = SCREEN_BOOT;
    g_transition_in_progress = false;
    for (size_t i = 0; i < k_screen_count; i++) {
        g_screen_rt[i] = {};
    }

    // H3: Create Home (required for boot transition) and legacy-eager screens only.
    // App Drawer (SCREEN_APPS) is NOT eagerly created at startup.
    ensure_screen_created(find_screen_index(SCREEN_HOME));
    for (size_t i = 0; i < k_screen_count; i++) {
        if (k_screen_table[i].policy == POLICY_LEGACY_EAGER) {
            ensure_screen_created((int)i);
        }
    }

    log_lifecycle_mem("POST_INIT", "H3_MIXED", 0);

    // Start non-blocking CYNEXIS boot animation (0.0s - 6.0s sequence).
    // g_active_screen remains SCREEN_BOOT until ui_notify_boot_complete().
    if (screen_home && lv_obj_is_valid(screen_home)) {
        ui_boot_start(screen_home);
    }
}

void ui_switch_to(ScreenId screen) {
    if (g_transition_in_progress || any_delete_pending()) {
        Serial.printf("[UI LC] Transition/deletion pending; ignoring switch to %d\n", (int)screen);
        return;
    }

    int target_idx = find_screen_index(screen);
    if (target_idx < 0) {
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

    if (screen == g_active_screen && k_screen_table[target_idx].slot &&
        *k_screen_table[target_idx].slot && lv_scr_act() == *k_screen_table[target_idx].slot) {
        return;
    }

    g_transition_in_progress = true;
    log_lifecycle_mem("PRE_TRANSITION", k_screen_table[target_idx].name, 0);

    ScreenId prev_id = g_active_screen;
    int prev_idx = find_screen_index(prev_id);
    lv_obj_t *prev_scr = (prev_idx >= 0 && k_screen_table[prev_idx].slot) ? *k_screen_table[prev_idx].slot : NULL;

    lv_obj_t *next_scr = ensure_screen_created(target_idx);
    if (!next_scr || !lv_obj_is_valid(next_scr)) {
        // Allocation failure or pending deletion: preserve current active screen
        g_transition_in_progress = false;
        return;
    }

    log_lifecycle_mem("TRANSITION_PEAK", k_screen_table[target_idx].name, 0);

    if (lv_scr_act() != next_scr) {
        lv_scr_load(next_scr);
    }
    g_active_screen = screen;

    if (prev_idx >= 0 && prev_id != screen && prev_scr && prev_scr != next_scr &&
        k_screen_table[prev_idx].policy == POLICY_LAZY) {
        destroy_inactive_screen(prev_idx, prev_scr);
    }

    log_lifecycle_mem("POST_TRANSITION", k_screen_table[target_idx].name, 0);
    g_transition_in_progress = false;
}

ScreenId ui_get_active_screen() {
    return g_active_screen;
}

bool ui_is_transition_in_progress() {
    return g_transition_in_progress || any_delete_pending();
}

ScreenPolicy ui_get_screen_policy(ScreenId screen) {
    int idx = find_screen_index(screen);
    if (idx < 0) {
        return POLICY_LEGACY_EAGER;
    }
    return k_screen_table[idx].policy;
}

void ui_notify_boot_complete() {
    if (screen_home && lv_obj_is_valid(screen_home) && lv_scr_act() == screen_home) {
        g_active_screen = SCREEN_HOME;
    }
}
