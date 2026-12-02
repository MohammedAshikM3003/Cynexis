#ifndef UI_CAMERA_H
#define UI_CAMERA_H

#include <lvgl.h>
#include <stdint.h>
#include <stdbool.h>

// Compile-time UI simulation mode (disabled by default in production)
#ifndef CAM_UI_SIMULATION
#define CAM_UI_SIMULATION 0
#endif

enum CameraConnState {
    CAM_CONN_DISCONNECTED = 0,
    CAM_CONN_CONNECTING,
    CAM_CONN_CONNECTED,
    CAM_CONN_STREAMING,
    CAM_CONN_STREAM_UNAVAILABLE
};

enum CameraActionState {
    CAM_ACTION_IDLE = 0,
    CAM_ACTION_CAPTURE_PENDING,
    CAM_ACTION_CAPTURE_SUCCESS,
    CAM_ACTION_RECORD_PENDING,
    CAM_ACTION_RECORD_ACTIVE,
    CAM_ACTION_COMMAND_FAILED
};

enum CameraNoticeType {
    CAM_NOTICE_UNAVAILABLE = 0,
    CAM_NOTICE_CAPTURE_REQUESTED,
    CAM_NOTICE_CAPTURE_SUCCESS,
    CAM_NOTICE_RECORD_STARTED,
    CAM_NOTICE_RECORD_STOPPED,
    CAM_NOTICE_UPLOADING,
    CAM_NOTICE_UPLOAD_COMPLETED,
    CAM_NOTICE_FAILED
};

struct CameraUiState {
    bool wifi_connected;
    bool camera_connected;
    CameraConnState conn_state;
    bool stream_active;
    bool res_known;
    char resolution[16];
    bool fps_known;
    uint16_t fps;
    bool angles_known;
    int16_t pan_deg;
    int16_t tilt_deg;
    CameraActionState action_state;
    bool recording_active;
    uint32_t recording_start_ms;
    uint32_t recording_elapsed_s;
    bool light_known;
    bool light_on;
    CameraNoticeType notice_type;
    char notice_primary[48];
    char notice_secondary[48];
    bool notice_visible;
    bool upload_in_progress;
    uint8_t upload_progress_pct;
    bool fullscreen;
    bool fs_menu_open;
};

// Screen lifecycle API (called by ui.cpp POLICY_LAZY manager)
lv_obj_t *ui_camera_create();
void ui_camera_destroy();

// Thread-safe / UI-thread state inspection and backend event hooks
const CameraUiState *ui_camera_get_state();
void ui_camera_set_wifi_connected(bool connected);
void ui_camera_set_conn_state(CameraConnState state);
void ui_camera_set_stream_metrics(bool known, uint16_t fps, const char *resolution);
void ui_camera_set_angles(bool known, int16_t pan_deg, int16_t tilt_deg);
void ui_camera_set_action_state(CameraActionState state, const char *primary, const char *secondary);
void ui_camera_set_light_state(bool known, bool on);
void ui_camera_set_upload_progress(bool active, uint8_t pct, const char *primary, const char *secondary);
void ui_camera_notify(CameraNoticeType type, const char *primary, const char *secondary);
void ui_camera_dismiss_notice();

#endif // UI_CAMERA_H
