#ifndef EMERGENCY_CONTROLLER_H
#define EMERGENCY_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

#ifndef EMERGENCY_UI_SIMULATION
#define EMERGENCY_UI_SIMULATION 0
#endif

enum EmergencySubsysStatus {
    EMG_SYS_OFFLINE = 0,
    EMG_SYS_READY = 1,
    EMG_SYS_STOPPED = 2
};

struct EmergencyUiState {
    bool wifi_connected;
    bool sim_enabled;
    bool stop_latched;
    bool sos_sent;
    uint16_t sos_count;
    EmergencySubsysStatus subsys[5]; // 0=ROVER, 1=CAMERA, 2=ASSISTANT, 3=ARM, 4=CONTROL_GLOVE
    char status_msg[48];
};

void emergency_controller_init(bool wifi_connected);
void emergency_controller_set_wifi(bool wifi_connected);
void emergency_controller_trigger_stop();
bool emergency_controller_send_sos();
bool emergency_controller_reset();
const EmergencyUiState &emergency_controller_get_state();

#endif // EMERGENCY_CONTROLLER_H

