#ifndef STATUS_CONTROLLER_H
#define STATUS_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

#ifndef STATUS_UI_SIMULATION
#define STATUS_UI_SIMULATION 0
#endif

#define SH_MAX_ALERTS 6

enum StatusLevel {
    STATUS_LVL_LOW = 0,
    STATUS_LVL_MED = 1,
    STATUS_LVL_HIGH = 2
};

enum StatusAlertSeverity {
    SH_SEV_INFO = 1,
    SH_SEV_WARNING = 2,
    SH_SEV_CRITICAL = 3
};

enum StatusAlertType {
    SH_ALERT_NONE = 0,
    SH_ALERT_VIBRATOR_DISC = 1,
    SH_ALERT_WIRELESS_LOST = 2,
    SH_ALERT_BATTERY_LOW = 3,
    SH_ALERT_CALIB_REQ = 4
};

enum StatusCalibStage {
    SH_CAL_NONE = 0,
    SH_CAL_INTRO = 1,
    SH_CAL_HAPTIC_TEST = 2,
    SH_CAL_FLEX_CHECK = 3,
    SH_CAL_DONE = 4
};

struct StatusAlert {
    StatusAlertType type;
    StatusAlertSeverity severity;
    bool acknowledged;
    char title[32];
    char detail[48];
};

struct StatusUiState {
    bool wifi_connected;
    bool glove_connected;
    bool sim_enabled;
    int8_t battery_pct; // -1 = unknown ("--%")
    StatusLevel brightness;
    StatusLevel vibrator;
    bool mic_enabled;
    bool calibrated;
    StatusCalibStage calib_stage;
    uint8_t calib_pct;
    uint8_t alert_count;
    StatusAlert alerts[SH_MAX_ALERTS];
};

void status_controller_init(bool wifi_connected);
void status_controller_set_wifi(bool wifi_connected);
void status_controller_on_ui_exit();

bool status_controller_set_brightness(StatusLevel lvl);
bool status_controller_set_vibrator(StatusLevel lvl);
bool status_controller_set_mic(bool enabled);

bool status_controller_calib_start();
bool status_controller_calib_next();
void status_controller_calib_cancel();

void status_controller_acknowledge_alert(StatusAlertType type);
void status_controller_set_connection(bool connected);
const StatusUiState &status_controller_get_state();

#endif // STATUS_CONTROLLER_H

