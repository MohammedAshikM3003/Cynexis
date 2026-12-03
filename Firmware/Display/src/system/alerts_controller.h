#ifndef ALERTS_CONTROLLER_H
#define ALERTS_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

#ifndef ALERTS_UI_SIMULATION
#define ALERTS_UI_SIMULATION 0
#endif

#define ALR_MAX_ENTRIES 12

enum AlertSeverity {
    ALR_SEV_INFO = 1,
    ALR_SEV_WARNING = 2,
    ALR_SEV_CRITICAL = 3
};

enum AlertTab {
    ALR_TAB_ACTIVE = 0,
    ALR_TAB_HISTORY = 1
};

struct SystemAlertEntry {
    uint16_t id;
    AlertSeverity severity;
    bool cleared;
    char title[36];
    char detail[56];
    char source[20];
    char time_str[12];
    char date_str[14];
};

struct AlertsUiState {
    bool wifi_connected;
    bool sim_enabled;
    AlertTab active_tab;
    uint8_t total_count;
    uint8_t active_count;
    uint8_t cleared_count;
    SystemAlertEntry entries[ALR_MAX_ENTRIES];
};

void alerts_controller_init(bool wifi_connected);
void alerts_controller_set_wifi(bool wifi_connected);
void alerts_controller_set_tab(AlertTab tab);
bool alerts_controller_clear_alert(uint16_t id);
const AlertsUiState &alerts_controller_get_state();

#endif // ALERTS_CONTROLLER_H

