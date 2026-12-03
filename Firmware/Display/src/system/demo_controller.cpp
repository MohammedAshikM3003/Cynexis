#include "demo_controller.h"
#include <cstdio>
#include <cstring>

static const DemoStep k_steps_full[6] = {
    {"System initialization (sim)", 900},
    {"Rover demonstration (sim)",   1100},
    {"Arm demonstration (sim)",     1100},
    {"Camera demonstration (sim)",  1000},
    {"Glove demonstration (sim)",   1000},
    {"Assistant demonstration (sim)", 1100}
};

static const DemoStep k_steps_rover[5] = {
    {"Readiness check (sim)",       700},
    {"Forward movement (sim)",      1000},
    {"Reverse movement (sim)",      1000},
    {"Turning simulation (sim)",    1000},
    {"Stop simulation (sim)",       700}
};

static const DemoStep k_steps_arm[4] = {
    {"Readiness check (sim)",       700},
    {"Joint movement (sim)",        1100},
    {"Gripper simulation (sim)",    1000},
    {"Safe position (sim)",         800}
};

static const DemoStep k_steps_camera[4] = {
    {"Readiness check (sim)",       700},
    {"Pan simulation (sim)",        1000},
    {"Tilt simulation (sim)",       1000},
    {"Center position (sim)",       800}
};

static const DemoStep k_steps_glove[3] = {
    {"Connection check (sim)",      800},
    {"Gesture recognition (sim)",   1100},
    {"Control verification (sim)",  900}
};

static const DemoStep k_steps_assistant[4] = {
    {"Microphone readiness (sim)",  800},
    {"Speech recognition (sim)",    1000},
    {"Intent processing (sim)",     900},
    {"AI response (sim)",           1000}
};

static const char *k_mode_titles[DEMO_MODE_COUNT] = {
    "FULL SYSTEM", "ROVER", "ARM", "CAMERA", "GLOVE", "ASSISTANT"
};

static const char *k_mode_descs[DEMO_MODE_COUNT] = {
    "Simulated end-to-end showcase across all subsystems.",
    "Simulated drive, turn, and safe stop sequence.",
    "Simulated multi-joint, gripper, and home sequence.",
    "Simulated pan, tilt, and center alignment sequence.",
    "Simulated glove link and gesture control sequence.",
    "Simulated mic readiness, STT, intent, and reply."
};

static DemoUiState g_demo = {};
static uint32_t g_last_tick_ms = 0;
static uint16_t g_init_elapsed_ms = 0;
static const uint16_t k_init_duration_ms = 400;

static uint8_t calc_pct(uint8_t completed, uint8_t total) {
    if (total == 0) return 0;
    if (completed >= total) return 100;
    return (uint8_t)((completed * 100U + (total / 2U)) / total);
}

static void reset_progress_fields(DemoState new_state, const char *msg) {
    g_demo.state = new_state;
    g_demo.current_step = 0;
    g_demo.completed_steps = 0;
    g_demo.total_steps = demo_mode_step_count(g_demo.mode);
    g_demo.progress_pct = 0;
    g_demo.step_elapsed_ms = 0;
    g_demo.step_duration_ms = 0;
    g_demo.fault_injected = false;
    g_init_elapsed_ms = 0;
    snprintf(g_demo.current_op, sizeof(g_demo.current_op), "%s",
             DEMO_UI_SIMULATION ? "Ready (Simulation Mode)" : "Coordinator offline (prod)");
    snprintf(g_demo.status_msg, sizeof(g_demo.status_msg), "%s", msg);
}

void demo_controller_init(bool wifi_connected) {
    memset(&g_demo, 0, sizeof(g_demo));
    g_demo.mode = DEMO_MODE_FULL_SYSTEM;
    g_demo.wifi_connected = wifi_connected;
    g_demo.sim_enabled = (DEMO_UI_SIMULATION != 0);
    g_last_tick_ms = 0;
    reset_progress_fields(DEMO_STATE_IDLE,
                          g_demo.sim_enabled ? "Simulation ready" : "Backend unavailable (prod)");
}

void demo_controller_reset() {
    bool wifi = g_demo.wifi_connected;
    demo_controller_init(wifi);
}

void demo_controller_set_wifi(bool wifi_connected) {
    g_demo.wifi_connected = wifi_connected;
}

bool demo_controller_is_mode_locked() {
    return (g_demo.state == DEMO_STATE_INITIALIZING ||
            g_demo.state == DEMO_STATE_RUNNING ||
            g_demo.state == DEMO_STATE_PAUSED ||
            g_demo.state == DEMO_STATE_STOPPING);
}

bool demo_controller_select_mode(DemoMode mode) {
    if ((int)mode < 0 || mode >= DEMO_MODE_COUNT) return false;
    if (demo_controller_is_mode_locked()) return false;
    g_demo.mode = mode;
    reset_progress_fields(DEMO_STATE_IDLE,
                          g_demo.sim_enabled ? "Simulation ready" : "Backend unavailable (prod)");
    return true;
}

bool demo_controller_start(uint32_t now_ms) {
    if (g_demo.state != DEMO_STATE_IDLE &&
        g_demo.state != DEMO_STATE_STOPPED &&
        g_demo.state != DEMO_STATE_COMPLETED) {
        return false;
    }
    if (!g_demo.sim_enabled) {
        snprintf(g_demo.status_msg, sizeof(g_demo.status_msg), "Demo unavailable (prod)");
        return false;
    }
    g_demo.total_steps = demo_mode_step_count(g_demo.mode);
    g_demo.current_step = 0;
    g_demo.completed_steps = 0;
    g_demo.progress_pct = 0;
    g_demo.step_elapsed_ms = 0;
    g_demo.step_duration_ms = 0;
    g_demo.fault_injected = false;
    g_init_elapsed_ms = 0;
    g_last_tick_ms = now_ms;
    g_demo.state = DEMO_STATE_INITIALIZING;
    snprintf(g_demo.current_op, sizeof(g_demo.current_op), "Initializing (sim)...");
    snprintf(g_demo.status_msg, sizeof(g_demo.status_msg), "Starting %s (sim)", demo_mode_title(g_demo.mode));
    return true;
}

bool demo_controller_pause() {
    if (g_demo.state != DEMO_STATE_RUNNING) return false;
    g_demo.state = DEMO_STATE_PAUSED;
    snprintf(g_demo.status_msg, sizeof(g_demo.status_msg), "Paused (sim)");
    return true;
}

bool demo_controller_resume(uint32_t now_ms) {
    if (g_demo.state != DEMO_STATE_PAUSED) return false;
    g_last_tick_ms = now_ms;
    g_demo.state = DEMO_STATE_RUNNING;
    snprintf(g_demo.status_msg, sizeof(g_demo.status_msg), "Running (sim)");
    return true;
}

bool demo_controller_stop() {
    if (g_demo.state != DEMO_STATE_INITIALIZING &&
        g_demo.state != DEMO_STATE_RUNNING &&
        g_demo.state != DEMO_STATE_PAUSED) {
        return false;
    }
    g_demo.state = DEMO_STATE_STOPPING;
    reset_progress_fields(DEMO_STATE_STOPPED, "Stopped (sim)");
    return true;
}

bool demo_controller_recover() {
    if (g_demo.state != DEMO_STATE_ERROR) return false;
    reset_progress_fields(DEMO_STATE_IDLE,
                          g_demo.sim_enabled ? "Recovered; ready (sim)" : "Backend unavailable (prod)");
    return true;
}

void demo_controller_inject_fault(const char *reason) {
    g_demo.state = DEMO_STATE_ERROR;
    g_demo.fault_injected = true;
    snprintf(g_demo.current_op, sizeof(g_demo.current_op), "Fault: %s", reason ? reason : "Sim error");
    snprintf(g_demo.status_msg, sizeof(g_demo.status_msg), "Error; tap STOP/RESET");
}

void demo_controller_tick(uint32_t now_ms) {
    if (!g_demo.sim_enabled) return;
    if (g_demo.state != DEMO_STATE_INITIALIZING && g_demo.state != DEMO_STATE_RUNNING) {
        return;
    }

    uint32_t dt = now_ms - g_last_tick_ms; // wrap-safe unsigned subtraction
    g_last_tick_ms = now_ms;
    if (dt > 500U) dt = 500U;

    const DemoStep *steps = demo_mode_steps(g_demo.mode);
    uint8_t total = demo_mode_step_count(g_demo.mode);
    if (!steps || total == 0) return;

    if (g_demo.state == DEMO_STATE_INITIALIZING) {
        g_init_elapsed_ms = (uint16_t)(g_init_elapsed_ms + dt);
        if (g_init_elapsed_ms >= k_init_duration_ms) {
            g_demo.state = DEMO_STATE_RUNNING;
            g_demo.current_step = 1;
            g_demo.completed_steps = 0;
            g_demo.progress_pct = 0;
            g_demo.step_elapsed_ms = 0;
            g_demo.step_duration_ms = steps[0].duration_ms;
            snprintf(g_demo.current_op, sizeof(g_demo.current_op), "%s", steps[0].op_text);
            snprintf(g_demo.status_msg, sizeof(g_demo.status_msg), "Running (sim)");
        }
        return;
    }

    // DEMO_STATE_RUNNING
    if (g_demo.current_step == 0 || g_demo.current_step > total) {
        g_demo.current_step = 1;
        g_demo.step_duration_ms = steps[0].duration_ms;
    }

    g_demo.step_elapsed_ms = (uint16_t)(g_demo.step_elapsed_ms + dt);
    if (g_demo.step_elapsed_ms >= g_demo.step_duration_ms) {
        g_demo.completed_steps = g_demo.current_step;
        g_demo.progress_pct = calc_pct(g_demo.completed_steps, total);

        if (g_demo.completed_steps >= total) {
            g_demo.state = DEMO_STATE_COMPLETED;
            g_demo.progress_pct = 100;
            g_demo.step_elapsed_ms = 0;
            snprintf(g_demo.current_op, sizeof(g_demo.current_op), "Completed (sim)");
            snprintf(g_demo.status_msg, sizeof(g_demo.status_msg), "Demo complete (sim)");
        } else {
            g_demo.current_step++;
            g_demo.step_elapsed_ms = 0;
            g_demo.step_duration_ms = steps[g_demo.current_step - 1].duration_ms;
            snprintf(g_demo.current_op, sizeof(g_demo.current_op), "%s",
                     steps[g_demo.current_step - 1].op_text);
        }
    }
}

const char *demo_mode_title(DemoMode mode) {
    if ((int)mode < 0 || mode >= DEMO_MODE_COUNT) return "UNKNOWN";
    return k_mode_titles[mode];
}

const char *demo_mode_description(DemoMode mode) {
    if ((int)mode < 0 || mode >= DEMO_MODE_COUNT) return "";
    return k_mode_descs[mode];
}

const char *demo_state_name(DemoState st) {
    switch (st) {
        case DEMO_STATE_IDLE:         return "IDLE";
        case DEMO_STATE_INITIALIZING: return "INITIALIZING";
        case DEMO_STATE_RUNNING:      return "RUNNING";
        case DEMO_STATE_PAUSED:       return "PAUSED";
        case DEMO_STATE_STOPPING:     return "STOPPING";
        case DEMO_STATE_STOPPED:      return "STOPPED";
        case DEMO_STATE_COMPLETED:    return "COMPLETED";
        case DEMO_STATE_ERROR:        return "ERROR";
        default:                      return "UNKNOWN";
    }
}

uint8_t demo_mode_step_count(DemoMode mode) {
    switch (mode) {
        case DEMO_MODE_FULL_SYSTEM: return 6;
        case DEMO_MODE_ROVER:       return 5;
        case DEMO_MODE_ARM:         return 4;
        case DEMO_MODE_CAMERA:      return 4;
        case DEMO_MODE_GLOVE:       return 3;
        case DEMO_MODE_ASSISTANT:   return 4;
        default:                    return 0;
    }
}

const DemoStep *demo_mode_steps(DemoMode mode) {
    switch (mode) {
        case DEMO_MODE_FULL_SYSTEM: return k_steps_full;
        case DEMO_MODE_ROVER:       return k_steps_rover;
        case DEMO_MODE_ARM:         return k_steps_arm;
        case DEMO_MODE_CAMERA:      return k_steps_camera;
        case DEMO_MODE_GLOVE:       return k_steps_glove;
        case DEMO_MODE_ASSISTANT:   return k_steps_assistant;
        default:                    return NULL;
    }
}

const DemoUiState &demo_controller_get_state() {
    return g_demo;
}

