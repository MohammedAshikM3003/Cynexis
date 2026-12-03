#include "status_controller.h"
#include <cstdio>
#include <cstring>

static StatusUiState g_sh = {};
static bool g_sh_initialized = false;

static void upsert_alert(StatusAlertType type, StatusAlertSeverity sev,
                         const char *title, const char *detail) {
    for (uint8_t i = 0; i < g_sh.alert_count; i++) {
        if (g_sh.alerts[i].type == type) {
            g_sh.alerts[i].severity = sev;
            std::snprintf(g_sh.alerts[i].title, sizeof(g_sh.alerts[i].title), "%s", title);
            std::snprintf(g_sh.alerts[i].detail, sizeof(g_sh.alerts[i].detail), "%s", detail);
            return;
        }
    }
    if (g_sh.alert_count < SH_MAX_ALERTS) {
        StatusAlert &a = g_sh.alerts[g_sh.alert_count++];
        a.type = type;
        a.severity = sev;
        a.acknowledged = false;
        std::snprintf(a.title, sizeof(a.title), "%s", title);
        std::snprintf(a.detail, sizeof(a.detail), "%s", detail);
    }
}

static void remove_alert(StatusAlertType type) {
    for (uint8_t i = 0; i < g_sh.alert_count; i++) {
        if (g_sh.alerts[i].type == type) {
            for (uint8_t k = i; (uint8_t)(k + 1) < g_sh.alert_count; k++) {
                g_sh.alerts[k] = g_sh.alerts[k + 1];
            }
            g_sh.alert_count--;
            return;
        }
    }
}

static void refresh_alerts() {
    if (!g_sh.glove_connected) {
        upsert_alert(SH_ALERT_WIRELESS_LOST, SH_SEV_CRITICAL,
                     "STATUS GLOVE OFFLINE",
                     g_sh.sim_enabled ? "Sim link disconnected" : "Status glove unavailable");
    } else {
        remove_alert(SH_ALERT_WIRELESS_LOST);
    }

    if (g_sh.glove_connected && g_sh.battery_pct >= 0 && g_sh.battery_pct <= 20) {
        char det[48];
        std::snprintf(det, sizeof(det), "Status glove battery %d%%", (int)g_sh.battery_pct);
        upsert_alert(SH_ALERT_BATTERY_LOW, SH_SEV_WARNING, "GLOVE BATTERY LOW", det);
    } else {
        remove_alert(SH_ALERT_BATTERY_LOW);
    }

    if (g_sh.glove_connected && !g_sh.calibrated) {
        upsert_alert(SH_ALERT_CALIB_REQ, SH_SEV_WARNING,
                     "CALIBRATION REQUIRED", "Please calibrate status glove");
    } else {
        remove_alert(SH_ALERT_CALIB_REQ);
    }
}

void status_controller_init(bool wifi_connected) {
    if (g_sh_initialized) {
        g_sh.wifi_connected = wifi_connected;
        refresh_alerts();
        return;
    }
    g_sh_initialized = true;
    std::memset(&g_sh, 0, sizeof(g_sh));
    g_sh.wifi_connected = wifi_connected;
    g_sh.sim_enabled = (STATUS_UI_SIMULATION != 0);
    g_sh.brightness = STATUS_LVL_MED;
    g_sh.vibrator = STATUS_LVL_MED;
    g_sh.mic_enabled = true;
    g_sh.calib_stage = SH_CAL_NONE;

#if STATUS_UI_SIMULATION
    g_sh.glove_connected = true;
    g_sh.battery_pct = 78;
    g_sh.calibrated = true;
    upsert_alert(SH_ALERT_VIBRATOR_DISC, SH_SEV_CRITICAL,
                 "VIBRATOR MOTOR NOT CONNECTED",
                 "Check status glove vibrator connection");
#else
    g_sh.glove_connected = false;
    g_sh.battery_pct = -1;
    g_sh.calibrated = false;
#endif
    refresh_alerts();
}

void status_controller_set_wifi(bool wifi_connected) {
    g_sh.wifi_connected = wifi_connected;
}

void status_controller_on_ui_exit() {
    if (g_sh.calib_stage != SH_CAL_NONE) {
        g_sh.calib_stage = SH_CAL_NONE;
        g_sh.calib_pct = 0;
    }
}

bool status_controller_set_brightness(StatusLevel lvl) {
    if (!g_sh.glove_connected) return false;
    g_sh.brightness = lvl;
    return true;
}

bool status_controller_set_vibrator(StatusLevel lvl) {
    if (!g_sh.glove_connected) return false;
    g_sh.vibrator = lvl;
    return true;
}

bool status_controller_set_mic(bool enabled) {
    if (!g_sh.glove_connected) return false;
    g_sh.mic_enabled = enabled;
    return true;
}

bool status_controller_calib_start() {
    if (!g_sh.sim_enabled || !g_sh.glove_connected) return false;
    g_sh.calib_stage = SH_CAL_INTRO;
    g_sh.calib_pct = 15;
    return true;
}

bool status_controller_calib_next() {
    switch (g_sh.calib_stage) {
        case SH_CAL_INTRO:
            g_sh.calib_stage = SH_CAL_HAPTIC_TEST;
            g_sh.calib_pct = 45;
            return true;
        case SH_CAL_HAPTIC_TEST:
            g_sh.calib_stage = SH_CAL_FLEX_CHECK;
            g_sh.calib_pct = 75;
            return true;
        case SH_CAL_FLEX_CHECK:
            g_sh.calib_stage = SH_CAL_DONE;
            g_sh.calib_pct = 100;
            g_sh.calibrated = true;
            refresh_alerts();
            return true;
        default:
            return false;
    }
}

void status_controller_calib_cancel() {
    g_sh.calib_stage = SH_CAL_NONE;
    g_sh.calib_pct = 0;
}

void status_controller_acknowledge_alert(StatusAlertType type) {
    for (uint8_t i = 0; i < g_sh.alert_count; i++) {
        if (g_sh.alerts[i].type == type) {
            g_sh.alerts[i].acknowledged = true;
            return;
        }
    }
}

void status_controller_set_connection(bool connected) {
    g_sh.glove_connected = connected;
    refresh_alerts();
}

const StatusUiState &status_controller_get_state() {
    return g_sh;
}

