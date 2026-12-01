#ifndef UI_H
#define UI_H

#include <lvgl.h>
#include "ui_status_card.h"
#include "ui_boot.h"

enum ScreenId {
    SCREEN_BOOT,
    SCREEN_HOME,
    SCREEN_ROVER,
    SCREEN_ARM,
    SCREEN_APPS,
    SCREEN_ASSISTANT,
    SCREEN_CAMERA,
    SCREEN_DEMO,
    SCREEN_GALLERY,
    SCREEN_CONTROL,
    SCREEN_STATUS,
    SCREEN_ALERTS,
    SCREEN_EMERGENCY,
    SCREEN_SETTINGS,
    SCREEN_LOGS,
    SCREEN_CALIBRATION
};

void ui_init(const SystemStatus &initial_status);
void ui_switch_to(ScreenId screen);

// VA-3.5 H2 Screen Lifecycle Manager API
ScreenId ui_get_active_screen();
bool ui_is_transition_in_progress();
void ui_set_lazy_mode(bool enabled);
void ui_notify_boot_complete();

#endif // UI_H
