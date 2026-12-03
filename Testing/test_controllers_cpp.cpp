// Direct executable C++ unit test harness for production glove_controller.cpp and demo_controller.cpp.
// Compile on host with:
//   g++ -std=c++17 -D GLOVE_UI_SIMULATION=1 -D DEMO_UI_SIMULATION=1 -I Firmware/Display/src \
//       Testing/test_controllers_cpp.cpp Firmware/Display/src/system/glove_controller.cpp \
//       Firmware/Display/src/system/demo_controller.cpp -o Testing/test_controllers_cpp.exe

#include <cassert>
#include <cstdio>
#include "system/glove_controller.h"
#include "system/demo_controller.h"

int main() {
    // 1. Glove controller init & neutral condition audit
    glove_controller_init(true);
    const GloveUiState &st0 = glove_controller_get_state();
    assert(st0.state == GLV_READY);
    assert(st0.target == GLV_TARGET_ROVER);

    // 2. Neither FIST nor OPEN_HAND is neutral in ARM mode; only GLV_GEST_NONE (0x00) + GLV_DIR_NONE is neutral
    assert(!glove_controller_is_neutral(GLV_GEST_FIST, GLV_DIR_NONE, GLV_TARGET_ARM));
    assert(!glove_controller_is_neutral(GLV_GEST_OPEN_HAND, GLV_DIR_NONE, GLV_TARGET_ARM));
    assert(glove_controller_is_neutral(GLV_GEST_NONE, GLV_DIR_NONE, GLV_TARGET_ARM));

    // 3. Target switch does not activate movement
    assert(glove_controller_select_target(GLV_TARGET_ARM));
    assert(glove_controller_get_state().state == GLV_READY);

    // 4. Invalid gesture inhibits control
    glove_controller_set_telemetry(GLV_GEST_NONE, GLV_DIR_NONE, 80, 100);
    assert(glove_controller_activate());
    assert(!glove_controller_get_state().control_inhibited);
    glove_controller_set_telemetry(0x06, GLV_DIR_NONE, 80, 150);
    assert(glove_controller_get_state().control_inhibited);

    // 5. Stop latch persists across UI exit and recovery does not auto-activate
    assert(glove_controller_software_stop());
    assert(glove_controller_get_state().stop_latched);
    glove_controller_on_ui_exit();
    assert(glove_controller_get_state().stop_latched);
    assert(glove_controller_get_state().state == GLV_STOP_LATCHED);
    assert(glove_controller_recover_stop());
    assert(!glove_controller_get_state().stop_latched);
    assert(glove_controller_get_state().state == GLV_READY);

    // 6. Reconnection & calibration completion do not auto-activate
    glove_controller_set_connection(false, 200);
    assert(glove_controller_get_state().state == GLV_OFFLINE);
    glove_controller_set_connection(true, 300);
    assert(glove_controller_get_state().state == GLV_READY);
    assert(glove_controller_calib_start());
    for (int i = 0; i < 4; i++) assert(glove_controller_calib_next(310 + i));
    assert(glove_controller_get_state().state == GLV_READY);

    // 7. Demo controller basic lifecycle
    demo_controller_init(true);
    assert(demo_controller_get_state().state == DEMO_STATE_IDLE);
    assert(demo_controller_start(1000));
    demo_controller_stop();
    assert(demo_controller_get_state().state == DEMO_STATE_IDLE);

    std::printf("ALL C++ EXECUTABLE CONTROLLER TESTS PASSED\n");
    return 0;
}

