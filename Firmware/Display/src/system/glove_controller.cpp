#include "glove_controller.h"
#include <cstdio>
#include <cstring>

static GloveUiState g_glv = {};
static bool g_initialized = false;
static bool g_mpu_fault = false;
static bool g_flex_fault = false;
static int8_t g_flex_fault_finger = -1;
static uint8_t g_sim_step = 0;

static void sort_alerts() {
    for (uint8_t i = 0; i < g_glv.alert_count; i++) {
        for (uint8_t j = (uint8_t)(i + 1); j < g_glv.alert_count; j++) {
            if (g_glv.alerts[j].severity > g_glv.alerts[i].severity) {
                GloveAlert tmp = g_glv.alerts[i];
                g_glv.alerts[i] = g_glv.alerts[j];
                g_glv.alerts[j] = tmp;
            }
        }
    }
}

static void upsert_alert(GloveAlertType type, GloveAlertSeverity sev, int8_t finger_idx,
                         const char *title, const char *detail) {
    for (uint8_t i = 0; i < g_glv.alert_count; i++) {
        if (g_glv.alerts[i].type == type) {
            g_glv.alerts[i].severity = sev;
            g_glv.alerts[i].finger_idx = finger_idx;
            snprintf(g_glv.alerts[i].title, sizeof(g_glv.alerts[i].title), "%s", title);
            snprintf(g_glv.alerts[i].detail, sizeof(g_glv.alerts[i].detail), "%s", detail);
            sort_alerts();
            return;
        }
    }
    if (g_glv.alert_count < GLV_MAX_ALERTS) {
        GloveAlert &a = g_glv.alerts[g_glv.alert_count++];
        a.type = type;
        a.severity = sev;
        a.finger_idx = finger_idx;
        a.acknowledged = false;
        snprintf(a.title, sizeof(a.title), "%s", title);
        snprintf(a.detail, sizeof(a.detail), "%s", detail);
        sort_alerts();
    }
}

static void remove_alert(GloveAlertType type) {
    for (uint8_t i = 0; i < g_glv.alert_count; i++) {
        if (g_glv.alerts[i].type == type) {
            for (uint8_t k = i; (uint8_t)(k + 1) < g_glv.alert_count; k++) {
                g_glv.alerts[k] = g_glv.alerts[k + 1];
            }
            g_glv.alert_count--;
            return;
        }
    }
}

static void recompute_inhibition() {
    g_glv.neutral_satisfied = glove_controller_is_neutral(
        g_glv.gesture_raw, g_glv.rover_dir, g_glv.target);

    bool critical_fault = g_mpu_fault || g_flex_fault || !g_glv.glove_connected;
    bool invalid_gest = !glove_controller_is_gesture_supported(g_glv.gesture_raw);
    g_glv.control_inhibited = (g_glv.stop_latched ||
                               critical_fault ||
                               invalid_gest ||
                               g_glv.state != GLV_ACTIVE ||
                               g_glv.neutral_required);
}

static void refresh_alerts_and_state() {
    if (!g_glv.glove_connected) {
        upsert_alert(GLV_ALERT_WIRELESS_LOST, GLV_SEV_CRITICAL, -1,
                     "WIRELESS LOST",
                     g_glv.sim_enabled ? "Sim link disconnected" : "No glove telemetry");
    } else {
        remove_alert(GLV_ALERT_WIRELESS_LOST);
    }

    if (g_mpu_fault) {
        upsert_alert(GLV_ALERT_MPU6050_ERROR, GLV_SEV_CRITICAL, -1,
                     "MPU6050 ERROR", "IMU I2C read failed (sim)");
    } else {
        remove_alert(GLV_ALERT_MPU6050_ERROR);
    }

    if (g_flex_fault) {
        char det[48];
        snprintf(det, sizeof(det), "Sim flex fault: %s", glove_finger_name(g_flex_fault_finger));
        upsert_alert(GLV_ALERT_FLEX_FAULT, GLV_SEV_CRITICAL, g_flex_fault_finger,
                     "FLEX SENSOR FAULT", det);
    } else {
        remove_alert(GLV_ALERT_FLEX_FAULT);
    }

    if (g_glv.stop_latched) {
        upsert_alert(GLV_ALERT_STOP_LATCHED, GLV_SEV_CRITICAL, -1,
                     "STOP LATCHED", "Explicit recovery required");
    } else {
        remove_alert(GLV_ALERT_STOP_LATCHED);
    }

    if (g_glv.glove_connected && !g_glv.calibrated) {
        upsert_alert(GLV_ALERT_CALIBRATION_REQ, GLV_SEV_WARNING, -1,
                     "CALIBRATION REQ", "Run glove calibration (sim)");
    } else {
        remove_alert(GLV_ALERT_CALIBRATION_REQ);
    }

    if (g_glv.glove_connected && g_glv.battery_pct >= 0 && g_glv.battery_pct <= 20) {
        char det[48];
        snprintf(det, sizeof(det), "Transmitter battery %d%% (sim)", (int)g_glv.battery_pct);
        upsert_alert(GLV_ALERT_BATTERY_LOW, GLV_SEV_WARNING, -1,
                     "GLOVE BATTERY LOW", det);
    } else {
        remove_alert(GLV_ALERT_BATTERY_LOW);
    }

    if (g_glv.glove_connected && !glove_controller_is_gesture_supported(g_glv.gesture_raw)) {
        char det[48];
        snprintf(det, sizeof(det), "Unsupported gesture 0x%02X", (unsigned)g_glv.gesture_raw);
        upsert_alert(GLV_ALERT_INVALID_GESTURE, GLV_SEV_WARNING, -1,
                     "INVALID GESTURE", det);
    } else {
        remove_alert(GLV_ALERT_INVALID_GESTURE);
    }

    if (g_glv.state == GLV_PAUSED) {
        upsert_alert(GLV_ALERT_PAUSED, GLV_SEV_INFO, -1,
                     "GLOVE PAUSED", "Control inhibited");
    } else {
        remove_alert(GLV_ALERT_PAUSED);
    }

    recompute_inhibition();
}

void glove_controller_init(bool wifi_connected) {
    if (g_initialized) {
        // Preserve latched stop and active safety state across lazy UI recreation
        g_glv.wifi_connected = wifi_connected;
        refresh_alerts_and_state();
        return;
    }
    g_initialized = true;
    memset(&g_glv, 0, sizeof(g_glv));
    g_glv.target = GLV_TARGET_ROVER;
    g_glv.wifi_connected = wifi_connected;
    g_glv.sim_enabled = (GLOVE_UI_SIMULATION != 0);
    g_glv.gesture_raw = GLV_GEST_NONE;
    g_glv.rover_dir = GLV_DIR_NONE;
    g_glv.calib_stage = GLV_CAL_NONE;
    g_mpu_fault = false;
    g_flex_fault = false;
    g_flex_fault_finger = -1;
    g_sim_step = 0;

#if GLOVE_UI_SIMULATION
    g_glv.glove_connected = true;
    g_glv.battery_pct = 86;
    g_glv.calibrated = true;
    g_glv.state = GLV_READY;
    g_glv.neutral_required = false;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Sim ready");
#else
    g_glv.glove_connected = false;
    g_glv.battery_pct = -1; // Unknown ("--%"); never display hardcoded 100%
    g_glv.calibrated = false;
    g_glv.state = GLV_OFFLINE;
    g_glv.neutral_required = true;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Glove unavailable (prod)");
#endif
    refresh_alerts_and_state();
}

void glove_controller_set_wifi(bool wifi_connected) {
    g_glv.wifi_connected = wifi_connected;
}

void glove_controller_on_ui_exit() {
    // Leaving the screen inhibits active simulation control, but NEVER clears STOP_LATCHED!
    if (g_glv.state == GLV_CALIBRATING) {
        g_glv.calib_stage = GLV_CAL_NONE;
        g_glv.calib_pct = 0;
        g_glv.state = g_glv.glove_connected ? GLV_READY : GLV_OFFLINE;
    } else if (g_glv.state == GLV_ACTIVE) {
        g_glv.state = GLV_PAUSED;
    }
    refresh_alerts_and_state();
}

void glove_controller_tick(uint32_t now_ms) {
    if (g_glv.glove_connected && g_glv.last_rx_ms > 0) {
        if ((now_ms - g_glv.last_rx_ms) > GLV_TELEMETRY_TIMEOUT_MS) {
            glove_controller_set_connection(false, now_ms);
        }
    }
}

bool glove_controller_select_target(GloveTarget target) {
    if (g_glv.stop_latched || g_glv.state == GLV_CALIBRATING || g_glv.state == GLV_FAULT) {
        return false;
    }
    if (g_glv.target != target) {
        g_glv.target = target;
        g_glv.neutral_required = true;
        if (g_glv.state == GLV_ACTIVE) {
            g_glv.state = GLV_READY;
        }
        snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Target changed; neutral req");
        refresh_alerts_and_state();
    }
    return true;
}

bool glove_controller_activate() {
    if (!g_glv.sim_enabled || !g_glv.glove_connected || g_glv.stop_latched ||
        g_mpu_fault || g_flex_fault || g_glv.state == GLV_CALIBRATING) {
        return false;
    }
    if (!glove_controller_is_neutral(g_glv.gesture_raw, g_glv.rover_dir, g_glv.target)) {
        g_glv.neutral_required = true;
        snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Hold neutral pose first");
        refresh_alerts_and_state();
        return false;
    }
    g_glv.neutral_required = false;
    g_glv.state = GLV_ACTIVE;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Sim control active");
    refresh_alerts_and_state();
    return true;
}

bool glove_controller_pause() {
    if (g_glv.stop_latched || g_glv.state == GLV_OFFLINE ||
        g_glv.state == GLV_FAULT || g_glv.state == GLV_CALIBRATING) {
        return false;
    }
    g_glv.state = GLV_PAUSED;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Control paused");
    refresh_alerts_and_state();
    return true;
}

bool glove_controller_resume() {
    if (g_glv.state != GLV_PAUSED || g_glv.stop_latched || !g_glv.glove_connected ||
        g_mpu_fault || g_flex_fault) {
        return false;
    }
    g_glv.state = GLV_READY;
    g_glv.neutral_required = true;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Ready; neutral to activate");
    refresh_alerts_and_state();
    return true;
}

bool glove_controller_software_stop() {
    // Software safe-stop latch (not a certified physical E-Stop; routing unavailable in GLV-1)
    g_glv.stop_latched = true;
    g_glv.state = GLV_STOP_LATCHED;
    g_glv.neutral_required = true;
    g_glv.calib_stage = GLV_CAL_NONE;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg),
             g_glv.sim_enabled ? "STOP latched (sim)" : "Stop route N/A (GLV-2)");
    refresh_alerts_and_state();
    return true;
}

bool glove_controller_recover_stop() {
    if (!g_glv.stop_latched) return false;
    if (g_mpu_fault || g_flex_fault) {
        g_glv.state = GLV_FAULT;
        refresh_alerts_and_state();
        return false;
    }
    g_glv.stop_latched = false;
    g_glv.neutral_required = true;
    g_glv.state = g_glv.glove_connected ? GLV_READY : GLV_OFFLINE;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg),
             g_glv.glove_connected ? "Recovered; ready" : "Offline");
    refresh_alerts_and_state();
    return true;
}

bool glove_controller_calib_start() {
    if (!g_glv.sim_enabled || !g_glv.glove_connected || g_glv.stop_latched ||
        g_mpu_fault || g_flex_fault) {
        return false;
    }
    g_glv.state = GLV_CALIBRATING;
    g_glv.calib_stage = GLV_CAL_INTRO;
    g_glv.calib_pct = 0;
    g_glv.neutral_required = true;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Calibrating (sim)");
    refresh_alerts_and_state();
    return true;
}

bool glove_controller_calib_next(uint32_t now_ms) {
    (void)now_ms;
    if (g_glv.state != GLV_CALIBRATING) return false;
    switch (g_glv.calib_stage) {
        case GLV_CAL_INTRO:
            g_glv.calib_stage = GLV_CAL_MPU_STILL;
            g_glv.calib_pct = 33;
            break;
        case GLV_CAL_MPU_STILL:
            g_glv.calib_stage = GLV_CAL_FLEX_OPEN;
            g_glv.calib_pct = 66;
            break;
        case GLV_CAL_FLEX_OPEN:
            g_glv.calib_stage = GLV_CAL_FLEX_CLOSED;
            g_glv.calib_pct = 90;
            break;
        case GLV_CAL_FLEX_CLOSED:
            g_glv.calib_stage = GLV_CAL_DONE;
            g_glv.calib_pct = 100;
            g_glv.calibrated = true;
            // Completion does NOT automatically enable active movement!
            g_glv.state = GLV_READY;
            g_glv.neutral_required = true;
            snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Calib done (sim); ready");
            break;
        default:
            return false;
    }
    refresh_alerts_and_state();
    return true;
}

void glove_controller_calib_fail(const char *reason) {
    g_glv.calib_stage = GLV_CAL_FAILED;
    g_glv.calib_pct = 0;
    g_glv.calibrated = false;
    g_glv.state = GLV_READY;
    g_glv.neutral_required = true;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "%s",
             reason ? reason : "Calib failed (sim)");
    refresh_alerts_and_state();
}

void glove_controller_calib_cancel() {
    if (g_glv.state != GLV_CALIBRATING && g_glv.calib_stage == GLV_CAL_NONE) return;
    g_glv.calib_stage = GLV_CAL_NONE;
    g_glv.calib_pct = 0;
    if (!g_glv.stop_latched) {
        g_glv.state = g_glv.glove_connected ? GLV_READY : GLV_OFFLINE;
    }
    g_glv.neutral_required = true;
    snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Calib cancelled");
    refresh_alerts_and_state();
}

void glove_controller_set_telemetry(uint8_t gesture_raw, GloveRoverDir dir,
                                    int8_t battery_pct, uint32_t now_ms) {
    if (!g_glv.glove_connected) return;
    g_glv.last_rx_ms = now_ms;
    g_glv.gesture_raw = gesture_raw;
    g_glv.rover_dir = dir;
    g_glv.battery_pct = battery_pct;

    if (gesture_raw == GLV_GEST_EMERGENCY_STOP) {
        glove_controller_software_stop();
        return;
    }
    if (g_glv.neutral_required &&
        glove_controller_is_neutral(gesture_raw, dir, g_glv.target)) {
        g_glv.neutral_required = false;
    }
    refresh_alerts_and_state();
}

void glove_controller_set_connection(bool connected, uint32_t now_ms) {
    g_glv.glove_connected = connected;
    if (!connected) {
        g_glv.gesture_raw = GLV_GEST_NONE;
        g_glv.rover_dir = GLV_DIR_NONE;
        g_glv.neutral_required = true;
        if (!g_glv.stop_latched) {
            g_glv.state = GLV_OFFLINE;
        }
        snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Glove offline");
    } else {
        g_glv.last_rx_ms = now_ms;
        // Reconnection must NEVER automatically resume active movement!
        g_glv.neutral_required = true;
        if (!g_glv.stop_latched && !g_mpu_fault && !g_flex_fault) {
            g_glv.state = GLV_READY;
        }
        snprintf(g_glv.status_msg, sizeof(g_glv.status_msg), "Reconnected; ready");
    }
    refresh_alerts_and_state();
}

void glove_controller_inject_mpu_fault(bool fault) {
    g_mpu_fault = fault;
    if (fault && !g_glv.stop_latched) {
        g_glv.state = GLV_FAULT;
        g_glv.neutral_required = true;
    } else if (!fault && !g_flex_fault && !g_glv.stop_latched) {
        g_glv.state = g_glv.glove_connected ? GLV_READY : GLV_OFFLINE;
    }
    refresh_alerts_and_state();
}

void glove_controller_inject_flex_fault(bool fault, int8_t finger_idx) {
    g_flex_fault = fault;
    g_flex_fault_finger = fault ? finger_idx : -1;
    if (fault && !g_glv.stop_latched) {
        g_glv.state = GLV_FAULT;
        g_glv.neutral_required = true;
    } else if (!fault && !g_mpu_fault && !g_glv.stop_latched) {
        g_glv.state = g_glv.glove_connected ? GLV_READY : GLV_OFFLINE;
    }
    refresh_alerts_and_state();
}

void glove_controller_acknowledge_alert(GloveAlertType type) {
    // Acknowledging NEVER clears the underlying active hardware fault
    for (uint8_t i = 0; i < g_glv.alert_count; i++) {
        if (g_glv.alerts[i].type == type) {
            g_glv.alerts[i].acknowledged = true;
            return;
        }
    }
}

void glove_controller_step_sim_fixture(uint32_t now_ms) {
    if (!g_glv.sim_enabled || !g_glv.glove_connected || g_glv.state == GLV_CALIBRATING) {
        return;
    }
    static const struct { uint8_t g; GloveRoverDir d; } k_seq[8] = {
        {GLV_GEST_NONE,       GLV_DIR_NONE},
        {GLV_GEST_OPEN_HAND,  GLV_DIR_FORWARD},
        {GLV_GEST_OPEN_HAND,  GLV_DIR_LEFT},
        {GLV_GEST_OPEN_HAND,  GLV_DIR_RIGHT},
        {GLV_GEST_OPEN_HAND,  GLV_DIR_REVERSE},
        {GLV_GEST_POINT_UP,   GLV_DIR_NONE},
        {GLV_GEST_POINT_DOWN, GLV_DIR_NONE},
        {GLV_GEST_FIST,       GLV_DIR_NONE},
    };
    g_sim_step = (uint8_t)((g_sim_step + 1U) % 8U);
    glove_controller_set_telemetry(k_seq[g_sim_step].g, k_seq[g_sim_step].d, g_glv.battery_pct, now_ms);
}

bool glove_controller_is_gesture_supported(uint8_t gesture_raw) {
    switch (gesture_raw) {
        case GLV_GEST_NONE:
        case GLV_GEST_FIST:
        case GLV_GEST_OPEN_HAND:
        case GLV_GEST_POINT_UP:
        case GLV_GEST_POINT_DOWN:
        case GLV_GEST_THUMBS_UP:
        case GLV_GEST_EMERGENCY_STOP:
            return true;
        default:
            return false; // Includes reserved 0x06 (GESTURE_PEACE) and unknown IDs
    }
}

bool glove_controller_is_neutral(uint8_t gesture_raw, GloveRoverDir dir, GloveTarget target) {
    if (gesture_raw == GLV_GEST_EMERGENCY_STOP || !glove_controller_is_gesture_supported(gesture_raw)) {
        return false;
    }
    if (dir != GLV_DIR_NONE) {
        return false;
    }
    if (target == GLV_TARGET_ROVER) {
        // In DRIVE_MODE, no tilt (dir == NONE) means no motor drive command
        return true;
    }
    // In ARM_MODE, FIST closes gripper (20), OPEN_HAND opens gripper (180),
    // POINT_UP/POINT_DOWN move elbow; only GLV_GEST_NONE (0x00) is neutral.
    return (gesture_raw == GLV_GEST_NONE);
}

const char *glove_state_name(GloveState st) {
    switch (st) {
        case GLV_OFFLINE:      return "OFFLINE";
        case GLV_READY:        return "READY";
        case GLV_ACTIVE:       return "ACTIVE";
        case GLV_PAUSED:       return "PAUSED";
        case GLV_CALIBRATING:  return "CALIBRATING";
        case GLV_STOP_LATCHED: return "STOP LATCHED";
        case GLV_FAULT:        return "FAULT";
        default:               return "UNKNOWN";
    }
}

const char *glove_gesture_name(uint8_t gesture_raw, GloveRoverDir dir, GloveTarget target) {
    if (gesture_raw == GLV_GEST_EMERGENCY_STOP) return "E-STOP TILT";
    if (!glove_controller_is_gesture_supported(gesture_raw)) return "INVALID GESTURE";
    if (target == GLV_TARGET_ROVER && dir != GLV_DIR_NONE) {
        switch (dir) {
            case GLV_DIR_FORWARD: return "TILT FORWARD";
            case GLV_DIR_REVERSE: return "TILT REVERSE";
            case GLV_DIR_LEFT:    return "TILT LEFT";
            case GLV_DIR_RIGHT:   return "TILT RIGHT";
            default: break;
        }
    }
    switch (gesture_raw) {
        case GLV_GEST_NONE:       return "NEUTRAL";
        case GLV_GEST_FIST:       return "FIST (CLOSE)";
        case GLV_GEST_OPEN_HAND:  return target == GLV_TARGET_ARM ? "OPEN (GRIP)" : "OPEN HAND";
        case GLV_GEST_POINT_UP:   return "POINT UP";
        case GLV_GEST_POINT_DOWN: return "POINT DOWN";
        case GLV_GEST_THUMBS_UP:  return "THUMBS UP";
        default:                  return "INVALID GESTURE";
    }
}

const char *glove_finger_name(int8_t finger_idx) {
    switch (finger_idx) {
        case 0:  return "Thumb";
        case 1:  return "Index";
        case 2:  return "Middle";
        case 3:  return "Ring";
        case 4:  return "Pinky";
        default: return "Unknown";
    }
}

const char *glove_calib_stage_text(GloveCalibStage stage) {
    switch (stage) {
        case GLV_CAL_INTRO:       return "Keep glove flat & ready (sim)";
        case GLV_CAL_MPU_STILL:   return "MPU6050: Hold STILL (100 smp sim)";
        case GLV_CAL_FLEX_OPEN:   return "Open hand flat (proposed sim)";
        case GLV_CAL_FLEX_CLOSED: return "Close fist tight (proposed sim)";
        case GLV_CAL_DONE:        return "Calibration complete (sim)";
        case GLV_CAL_FAILED:      return "Calibration failed (sim)";
        default:                  return "Idle";
    }
}

const GloveAlert *glove_controller_top_alert() {
    if (g_glv.alert_count == 0) return NULL;
    return &g_glv.alerts[0];
}

const GloveUiState &glove_controller_get_state() {
    return g_glv;
}

