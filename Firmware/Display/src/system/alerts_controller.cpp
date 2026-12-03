#include "alerts_controller.h"
#include <cstdio>
#include <cstring>

static AlertsUiState g_alr = {};
static bool g_alr_initialized = false;

static void recompute_counts() {
    uint8_t act = 0;
    uint8_t clr = 0;
    for (uint8_t i = 0; i < g_alr.total_count; i++) {
        if (g_alr.entries[i].cleared) clr++;
        else act++;
    }
    g_alr.active_count = act;
    g_alr.cleared_count = clr;
}

static void add_entry(uint16_t id, AlertSeverity sev, bool cleared,
                      const char *title, const char *detail,
                      const char *source, const char *tstr, const char *dstr) {
    if (g_alr.total_count >= ALR_MAX_ENTRIES) return;
    SystemAlertEntry &e = g_alr.entries[g_alr.total_count++];
    e.id = id;
    e.severity = sev;
    e.cleared = cleared;
    std::snprintf(e.title, sizeof(e.title), "%s", title);
    std::snprintf(e.detail, sizeof(e.detail), "%s", detail);
    std::snprintf(e.source, sizeof(e.source), "%s", source);
    std::snprintf(e.time_str, sizeof(e.time_str), "%s", tstr);
    std::snprintf(e.date_str, sizeof(e.date_str), "%s", dstr);
}

void alerts_controller_init(bool wifi_connected) {
    if (g_alr_initialized) {
        g_alr.wifi_connected = wifi_connected;
        recompute_counts();
        return;
    }
    g_alr_initialized = true;
    std::memset(&g_alr, 0, sizeof(g_alr));
    g_alr.wifi_connected = wifi_connected;
    g_alr.sim_enabled = (ALERTS_UI_SIMULATION != 0);
    g_alr.active_tab = ALR_TAB_ACTIVE;

#if ALERTS_UI_SIMULATION
    add_entry(1, ALR_SEV_CRITICAL, false,
              "EMERGENCY STOP ACTIVE",
              "Emergency stop button is pressed",
              "Rover", "11:42 AM", "Sim Alert");
    add_entry(2, ALR_SEV_CRITICAL, false,
              "VIBRATOR MOTOR NOT CONNECTED",
              "Check status glove vibrator motor",
              "Status Glove", "11:39 AM", "Sim Alert");
    add_entry(3, ALR_SEV_WARNING, false,
              "MICROPHONE NOT CONNECTED",
              "Check status glove microphone",
              "Status Glove", "11:35 AM", "Sim Alert");
    add_entry(4, ALR_SEV_INFO, false,
              "GLOVE CALIBRATION REQUIRED",
              "Please calibrate the status glove",
              "Status Glove", "10:28 AM", "Sim Alert");
    add_entry(5, ALR_SEV_WARNING, true,
              "GLOVE LINK RECOVERED",
              "ESP-NOW link restored cleanly",
              "Control Glove", "09:50 AM", "Resolved");
    add_entry(6, ALR_SEV_INFO, true,
              "WIFI RECONNECTED",
              "Display reconnected to local AP",
              "Display", "09:12 AM", "Resolved");
#endif
    recompute_counts();
}

void alerts_controller_set_wifi(bool wifi_connected) {
    g_alr.wifi_connected = wifi_connected;
}

void alerts_controller_set_tab(AlertTab tab) {
    g_alr.active_tab = tab;
}

bool alerts_controller_clear_alert(uint16_t id) {
    for (uint8_t i = 0; i < g_alr.total_count; i++) {
        if (g_alr.entries[i].id == id && !g_alr.entries[i].cleared) {
            g_alr.entries[i].cleared = true;
            recompute_counts();
            return true;
        }
    }
    return false;
}

const AlertsUiState &alerts_controller_get_state() {
    return g_alr;
}

