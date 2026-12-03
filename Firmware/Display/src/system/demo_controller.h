#ifndef DEMO_CONTROLLER_H
#define DEMO_CONTROLLER_H

#include <stdbool.h>
#include <stdint.h>

#ifndef DEMO_UI_SIMULATION
#define DEMO_UI_SIMULATION 0
#endif

enum DemoMode {
    DEMO_MODE_FULL_SYSTEM = 0,
    DEMO_MODE_ROVER = 1,
    DEMO_MODE_ARM = 2,
    DEMO_MODE_CAMERA = 3,
    DEMO_MODE_GLOVE = 4,
    DEMO_MODE_ASSISTANT = 5,
    DEMO_MODE_COUNT = 6
};

enum DemoState {
    DEMO_STATE_IDLE = 0,
    DEMO_STATE_INITIALIZING = 1,
    DEMO_STATE_RUNNING = 2,
    DEMO_STATE_PAUSED = 3,
    DEMO_STATE_STOPPING = 4,
    DEMO_STATE_STOPPED = 5,
    DEMO_STATE_COMPLETED = 6,
    DEMO_STATE_ERROR = 7
};

struct DemoStep {
    const char *op_text;
    uint16_t duration_ms;
};

struct DemoUiState {
    DemoMode mode;
    DemoState state;
    uint8_t current_step;      // 0 when idle/stopped; 1..total_steps when active/completed
    uint8_t completed_steps;   // 0..total_steps
    uint8_t total_steps;
    uint8_t progress_pct;      // 0..100 based on completed_steps
    bool wifi_connected;
    bool sim_enabled;
    uint16_t step_elapsed_ms;
    uint16_t step_duration_ms;
    bool fault_injected;
    char current_op[48];
    char status_msg[48];
};

void demo_controller_init(bool wifi_connected);
void demo_controller_reset();
void demo_controller_set_wifi(bool wifi_connected);

bool demo_controller_is_mode_locked();
bool demo_controller_select_mode(DemoMode mode);
bool demo_controller_start(uint32_t now_ms);
bool demo_controller_pause();
bool demo_controller_resume(uint32_t now_ms);
bool demo_controller_stop();
bool demo_controller_recover();
void demo_controller_inject_fault(const char *reason);
void demo_controller_tick(uint32_t now_ms);

const char *demo_mode_title(DemoMode mode);
const char *demo_mode_description(DemoMode mode);
const char *demo_state_name(DemoState st);
uint8_t demo_mode_step_count(DemoMode mode);
const DemoStep *demo_mode_steps(DemoMode mode);
const DemoUiState &demo_controller_get_state();

#endif // DEMO_CONTROLLER_H

