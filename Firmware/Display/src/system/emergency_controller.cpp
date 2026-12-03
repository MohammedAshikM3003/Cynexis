#include "emergency_controller.h"
#include "glove_controller.h"
#include "demo_controller.h"
#include <cstdio>
#include <cstring>

static EmergencyUiState g_emg = {};
static bool g_emg_initialized = false;

static void sync_subsystems() {
    EmergencySubsysStatus st = g_emg.stop_latched
                                   ? EMG_SYS_STOPPED
                                   : (g_emg.sim_enabled ? EMG_SYS_READY : EMG_SYS_OFFLINE);
    for (int i = 0; i < 5; i++) {
        g_emg.subsys[i] = st;
    }
}

void emergency_controller_init(bool wifi_connected) {
    if (g_emg_initialized) {
        g_emg.wifi_connected = wifi_connected;
        sync_subsystems();
        return;
    }
    g_emg_initialized = true;
    std::memset(&g_emg, 0, sizeof(g_emg));
    g_emg.wifi_connected = wifi_connected;
    g_emg.sim_enabled = (EMERGENCY_UI_SIMULATION != 0);
    g_emg.stop_latched = false;
    g_emg.sos_sent = false;
    g_emg.sos_count = 0;
    sync_subsystems();
    std::snprintf(g_emg.status_msg, sizeof(g_emg.status_msg),
                  g_emg.sim_enabled ? "Sim ready" : "Hardware offline (prod)");
}

void emergency_controller_set_wifi(bool wifi_connected) {
    g_emg.wifi_connected = wifi_connected;
}

void emergency_controller_trigger_stop() {
    g_emg.stop_latched = true;
    glove_controller_software_stop();
    demo_controller_stop();
    sync_subsystems();
    std::snprintf(g_emg.status_msg, sizeof(g_emg.status_msg),
                  g_emg.sim_enabled ? "E-STOP LATCHED (SIM)" : "SW STOP LATCHED (PROD)");
}

bool emergency_controller_send_sos() {
    g_emg.sos_sent = true;
    g_emg.sos_count++;
    std::snprintf(g_emg.status_msg, sizeof(g_emg.status_msg),
                  "SOS logged (#%u)", (unsigned)g_emg.sos_count);
    return true;
}

bool emergency_controller_reset() {
    if (!g_emg.stop_latched && !g_emg.sos_sent) return false;
    g_emg.stop_latched = false;
    g_emg.sos_sent = false;
    glove_controller_recover_stop();
    sync_subsystems();
    std::snprintf(g_emg.status_msg, sizeof(g_emg.status_msg),
                  g_emg.sim_enabled ? "Emergency cleared (sim)" : "Emergency cleared");
    return true;
}

const EmergencyUiState &emergency_controller_get_state() {
    return g_emg;
}

