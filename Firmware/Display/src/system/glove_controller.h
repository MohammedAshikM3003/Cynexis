#ifndef GLOVE_CONTROLLER_H
#define GLOVE_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

#ifndef GLOVE_UI_SIMULATION
#define GLOVE_UI_SIMULATION 0
#endif

#define GLV_MAX_ALERTS 8
#define GLV_TELEMETRY_TIMEOUT_MS 500U

enum GloveState {
    GLV_OFFLINE = 0,
    GLV_READY = 1,
    GLV_ACTIVE = 2,
    GLV_PAUSED = 3,
    GLV_CALIBRATING = 4,
    GLV_STOP_LATCHED = 5,
    GLV_FAULT = 6
};

enum GloveTarget {
    GLV_TARGET_ROVER = 0,
    GLV_TARGET_ARM = 1
};

// Matches Firmware/Protocol/cynexis_protocol.h detected IDs (0x06 reserved, not exposed)
enum GloveGestureId {
    GLV_GEST_NONE = 0x00,
    GLV_GEST_FIST = 0x01,
    GLV_GEST_OPEN_HAND = 0x02,
    GLV_GEST_POINT_UP = 0x03,
    GLV_GEST_POINT_DOWN = 0x04,
    GLV_GEST_THUMBS_UP = 0x05,
    GLV_GEST_EMERGENCY_STOP = 0xFF
};

enum GloveRoverDir {
    GLV_DIR_NONE = 0,
    GLV_DIR_FORWARD = 1,
    GLV_DIR_REVERSE = 2,
    GLV_DIR_LEFT = 3,
    GLV_DIR_RIGHT = 4
};

enum GloveAlertSeverity {
    GLV_SEV_INFO = 1,
    GLV_SEV_WARNING = 2,
    GLV_SEV_CRITICAL = 3
};

enum GloveAlertType {
    GLV_ALERT_NONE = 0,
    GLV_ALERT_MPU6050_ERROR = 1,
    GLV_ALERT_WIRELESS_LOST = 2,
    GLV_ALERT_FLEX_FAULT = 3,       // Simulation-only until hardware detection exists
    GLV_ALERT_STOP_LATCHED = 4,
    GLV_ALERT_CALIBRATION_REQ = 5,
    GLV_ALERT_BATTERY_LOW = 6,
    GLV_ALERT_INVALID_GESTURE = 7,
    GLV_ALERT_PAUSED = 8
};

enum GloveCalibStage {
    GLV_CAL_NONE = 0,
    GLV_CAL_INTRO = 1,
    GLV_CAL_MPU_STILL = 2,
    GLV_CAL_FLEX_OPEN = 3,
    GLV_CAL_FLEX_CLOSED = 4,
    GLV_CAL_DONE = 5,
    GLV_CAL_FAILED = 6
};

struct GloveAlert {
    GloveAlertType type;
    GloveAlertSeverity severity;
    int8_t finger_idx; // 0..4 for FLEX_FAULT, -1 otherwise
    bool acknowledged;
    char title[28];
    char detail[48];
};

struct GloveUiState {
    GloveState state;
    GloveTarget target;
    uint8_t gesture_raw;
    GloveRoverDir rover_dir;
    bool glove_connected;
    bool wifi_connected;
    bool sim_enabled;
    int8_t battery_pct; // -1 = unknown/unavailable ("--%")
    bool neutral_satisfied;
    bool neutral_required;
    bool control_inhibited;
    bool stop_latched;
    bool calibrated;
    GloveCalibStage calib_stage;
    uint8_t calib_pct;
    uint32_t last_rx_ms;
    uint8_t alert_count;
    GloveAlert alerts[GLV_MAX_ALERTS];
    char status_msg[48];
};

void glove_controller_init(bool wifi_connected);
void glove_controller_set_wifi(bool wifi_connected);
void glove_controller_on_ui_exit();
void glove_controller_tick(uint32_t now_ms);

bool glove_controller_select_target(GloveTarget target);
bool glove_controller_activate();
bool glove_controller_pause();
bool glove_controller_resume();
bool glove_controller_software_stop();
bool glove_controller_recover_stop();

// Calibration workflow (simulated in GLV-1; no NVS/EEPROM/TX writes)
bool glove_controller_calib_start();
bool glove_controller_calib_next(uint32_t now_ms);
void glove_controller_calib_fail(const char *reason);
void glove_controller_calib_cancel();

// Telemetry & Simulation injection
void glove_controller_set_telemetry(uint8_t gesture_raw, GloveRoverDir dir, int8_t battery_pct, uint32_t now_ms);
void glove_controller_set_connection(bool connected, uint32_t now_ms);
void glove_controller_inject_mpu_fault(bool fault);
void glove_controller_inject_flex_fault(bool fault, int8_t finger_idx);
void glove_controller_acknowledge_alert(GloveAlertType type);
void glove_controller_step_sim_fixture(uint32_t now_ms);

bool glove_controller_is_gesture_supported(uint8_t gesture_raw);
bool glove_controller_is_neutral(uint8_t gesture_raw, GloveRoverDir dir, GloveTarget target);
const char *glove_state_name(GloveState st);
const char *glove_gesture_name(uint8_t gesture_raw, GloveRoverDir dir, GloveTarget target);
const char *glove_finger_name(int8_t finger_idx);
const char *glove_calib_stage_text(GloveCalibStage stage);
const GloveAlert *glove_controller_top_alert();
const GloveUiState &glove_controller_get_state();

#endif // GLOVE_CONTROLLER_H

