#include "ui_camera.h"
#include "ui.h"
#include <Arduino.h>
#include <WiFi.h>
#include <cstdio>
#include <cstring>

// Existing LVGL Icon Asset Headers
#include "assets/arm_icon.h"
#include "assets/camera_down_icon.h"
#include "assets/camera_icon.h"
#include "assets/camera_left_icon.h"
#include "assets/camera_right_icon.h"
#include "assets/camera_up_icon.h"
#include "assets/capture_icon.h"
#include "assets/gallery_icon.h"
#include "assets/rover_icon.h"

// Isolated Camera UI State (default: offline & unknown; never fabricates hardware status)
static CameraUiState g_cam_state = {
    false,                  // wifi_connected
    false,                  // camera_connected
    CAM_CONN_DISCONNECTED,  // conn_state
    false,                  // stream_active
    false,                  // res_known
    "",                     // resolution
    false,                  // fps_known
    0,                      // fps
    false,                  // angles_known
    0,                      // pan_deg
    0,                      // tilt_deg
    CAM_ACTION_IDLE,        // action_state
    false,                  // recording_active
    0,                      // recording_start_ms
    0,                      // recording_elapsed_s
    false,                  // light_known
    false,                  // light_on
    CAM_NOTICE_UNAVAILABLE, // notice_type
    "Camera Offline",       // notice_primary
    "No camera link",       // notice_secondary
    true,                   // notice_visible
    false,                  // upload_in_progress
    0,                      // upload_progress_pct
    false,                  // fullscreen
    false                   // fs_menu_open
};

// LVGL Widget Pointers (all nulled in ui_camera_destroy)
static lv_obj_t *scr_camera = NULL;
static lv_obj_t *btn_apps_back = NULL;
static lv_obj_t *lbl_wifi_sym = NULL;
static lv_obj_t *dot_wifi = NULL;
static lv_obj_t *dot_cam = NULL;
static lv_obj_t *lbl_conn = NULL;

// Left Preview Panel
static lv_obj_t *preview_card = NULL;
static lv_obj_t *dot_live = NULL;
static lv_obj_t *lbl_live = NULL;
static lv_obj_t *lbl_res = NULL;
static lv_obj_t *lbl_fps = NULL;
static lv_obj_t *btn_fullscreen = NULL;
static lv_obj_t *lbl_preview_title = NULL;
static lv_obj_t *lbl_preview_sub = NULL;

// Right Control Panel
static lv_obj_t *btn_tilt_up = NULL;
static lv_obj_t *btn_pan_left = NULL;
static lv_obj_t *btn_pt_reset = NULL;
static lv_obj_t *btn_pan_right = NULL;
static lv_obj_t *btn_tilt_down = NULL;
static lv_obj_t *img_tilt_up = NULL;
static lv_obj_t *img_pan_left = NULL;
static lv_obj_t *img_pan_right = NULL;
static lv_obj_t *img_tilt_down = NULL;
static lv_obj_t *lbl_pan_val = NULL;
static lv_obj_t *lbl_tilt_val = NULL;

// Inline Notification Card
static lv_obj_t *notice_card = NULL;
static lv_obj_t *dot_notice = NULL;
static lv_obj_t *lbl_notice_1 = NULL;
static lv_obj_t *lbl_notice_2 = NULL;
static lv_obj_t *bar_upload = NULL;
static lv_obj_t *btn_notice_dismiss = NULL;

// Action Buttons Row
static lv_obj_t *btn_capture = NULL;
static lv_obj_t *lbl_capture = NULL;
static lv_obj_t *btn_record = NULL;
static lv_obj_t *dot_rec = NULL;
static lv_obj_t *lbl_record = NULL;
static lv_obj_t *btn_light = NULL;
static lv_obj_t *dot_light = NULL;
static lv_obj_t *lbl_light = NULL;

// Bottom Navigation
static lv_obj_t *nav_btns[3] = {NULL, NULL, NULL};

// Fullscreen Overlay
static lv_obj_t *fs_overlay = NULL;
static lv_obj_t *fs_dot_live = NULL;
static lv_obj_t *fs_lbl_live = NULL;
static lv_obj_t *fs_lbl_res_fps = NULL;
static lv_obj_t *fs_btn_exit = NULL;
static lv_obj_t *fs_lbl_status = NULL;
static lv_obj_t *fs_btn_tilt_up = NULL;
static lv_obj_t *fs_btn_pan_left = NULL;
static lv_obj_t *fs_btn_pt_reset = NULL;
static lv_obj_t *fs_btn_pan_right = NULL;
static lv_obj_t *fs_btn_tilt_down = NULL;
static lv_obj_t *fs_img_tilt_up = NULL;
static lv_obj_t *fs_img_pan_left = NULL;
static lv_obj_t *fs_img_pan_right = NULL;
static lv_obj_t *fs_img_tilt_down = NULL;
static lv_obj_t *fs_btn_menu = NULL;
static lv_obj_t *fs_action_panel = NULL;
static lv_obj_t *fs_btn_capture = NULL;
static lv_obj_t *fs_btn_record = NULL;
static lv_obj_t *fs_dot_rec = NULL;
static lv_obj_t *fs_btn_light = NULL;
static lv_obj_t *fs_lbl_light = NULL;

// Timers & Debounce
static lv_timer_t *rec_timer = NULL;
static lv_timer_t *notice_timer = NULL;
static uint32_t last_touch_cmd_ms = 0;

static void clear_all_pressed_states() {
    lv_obj_t *objs[] = {
        btn_apps_back, btn_fullscreen,
        btn_tilt_up, btn_pan_left, btn_pt_reset, btn_pan_right, btn_tilt_down,
        img_tilt_up, img_pan_left, img_pan_right, img_tilt_down,
        btn_notice_dismiss, btn_capture, btn_record, btn_light,
        nav_btns[0], nav_btns[1], nav_btns[2],
        fs_btn_exit, fs_btn_menu, fs_btn_capture, fs_btn_record, fs_btn_light,
        fs_btn_tilt_up, fs_btn_pan_left, fs_btn_pt_reset, fs_btn_pan_right, fs_btn_tilt_down,
        fs_img_tilt_up, fs_img_pan_left, fs_img_pan_right, fs_img_tilt_down
    };
    for (size_t i = 0; i < sizeof(objs) / sizeof(objs[0]); i++) {
        if (objs[i] && lv_obj_is_valid(objs[i])) {
            lv_obj_clear_state(objs[i], LV_STATE_PRESSED);
        }
    }
}

static void sync_header_ui() {
    if (!scr_camera || !lv_obj_is_valid(scr_camera)) return;

    // Wi-Fi status (independent of camera availability)
    uint32_t wifi_hex = g_cam_state.wifi_connected ? 0x22C55E : 0x94A3B8;
    if (dot_wifi && lv_obj_is_valid(dot_wifi)) {
        lv_obj_set_style_bg_color(dot_wifi, lv_color_hex(wifi_hex), LV_PART_MAIN);
    }
    if (lbl_wifi_sym && lv_obj_is_valid(lbl_wifi_sym)) {
        lv_obj_set_style_text_color(lbl_wifi_sym, lv_color_hex(g_cam_state.wifi_connected ? 0x2563EB : 0x94A3B8), LV_PART_MAIN);
    }

    // Camera connection status
    const char *cam_txt = "CAM OFF";
    uint32_t cam_hex = 0x94A3B8;
    switch (g_cam_state.conn_state) {
        case CAM_CONN_CONNECTING:
            cam_txt = "WAIT";
            cam_hex = 0xF59E0B;
            break;
        case CAM_CONN_CONNECTED:
            cam_txt = "CAM OK";
            cam_hex = 0x22C55E;
            break;
        case CAM_CONN_STREAMING:
            cam_txt = "LIVE";
            cam_hex = 0x22C55E;
            break;
        case CAM_CONN_STREAM_UNAVAILABLE:
            cam_txt = "NO STRM";
            cam_hex = 0xDC2626;
            break;
        case CAM_CONN_DISCONNECTED:
        default:
            cam_txt = "CAM OFF";
            cam_hex = 0x94A3B8;
            break;
    }

    if (dot_cam && lv_obj_is_valid(dot_cam)) {
        lv_obj_set_style_bg_color(dot_cam, lv_color_hex(cam_hex), LV_PART_MAIN);
    }
    if (lbl_conn && lv_obj_is_valid(lbl_conn)) {
        lv_label_set_text(lbl_conn, cam_txt);
        lv_obj_set_style_text_color(lbl_conn, lv_color_hex(cam_hex), LV_PART_MAIN);
    }
}

static void sync_preview_ui() {
    if (!scr_camera || !lv_obj_is_valid(scr_camera)) return;

    const char *live_txt = "OFFLINE";
    uint32_t live_hex = 0x94A3B8;
    const char *ph_title = "CAMERA OFFLINE";
    const char *ph_sub = "Preview unavailable";

    if (g_cam_state.stream_active) {
        live_txt = "LIVE";
        live_hex = 0x22C55E;
        ph_title = CAM_UI_SIMULATION ? "[SIMULATION]" : "STREAM ACTIVE";
        ph_sub = CAM_UI_SIMULATION ? "UI Test Pattern" : "Decoder pending (CAM-2)";
    } else if (g_cam_state.conn_state == CAM_CONN_CONNECTING) {
        live_txt = "WAIT";
        live_hex = 0xF59E0B;
        ph_title = "CONNECTING";
        ph_sub = "Waiting for stream";
    } else if (g_cam_state.conn_state == CAM_CONN_CONNECTED) {
        live_txt = "READY";
        live_hex = 0x2563EB;
        ph_title = "CAMERA READY";
        ph_sub = "Stream idle";
    }

    if (dot_live && lv_obj_is_valid(dot_live)) {
        lv_obj_set_style_bg_color(dot_live, lv_color_hex(live_hex), LV_PART_MAIN);
    }
    if (lbl_live && lv_obj_is_valid(lbl_live)) {
        lv_label_set_text(lbl_live, live_txt);
    }
    if (lbl_preview_title && lv_obj_is_valid(lbl_preview_title)) {
        lv_label_set_text(lbl_preview_title, ph_title);
    }
    if (lbl_preview_sub && lv_obj_is_valid(lbl_preview_sub)) {
        lv_label_set_text(lbl_preview_sub, ph_sub);
    }

    // Resolution & FPS
    const char *res_str = (g_cam_state.res_known && g_cam_state.resolution[0] != '\0')
                              ? g_cam_state.resolution
                              : "--";
    char fps_buf[20];
    if (g_cam_state.fps_known) {
        std::snprintf(fps_buf, sizeof(fps_buf), "FPS: %u", (unsigned)g_cam_state.fps);
    } else {
        std::snprintf(fps_buf, sizeof(fps_buf), "FPS: --");
    }

    if (lbl_res && lv_obj_is_valid(lbl_res)) {
        lv_label_set_text(lbl_res, res_str);
    }
    if (lbl_fps && lv_obj_is_valid(lbl_fps)) {
        lv_label_set_text(lbl_fps, fps_buf);
    }

    // Fullscreen mirror
    if (fs_dot_live && lv_obj_is_valid(fs_dot_live)) {
        lv_obj_set_style_bg_color(fs_dot_live, lv_color_hex(live_hex), LV_PART_MAIN);
    }
    if (fs_lbl_live && lv_obj_is_valid(fs_lbl_live)) {
        lv_label_set_text(fs_lbl_live, live_txt);
    }
    if (fs_lbl_res_fps && lv_obj_is_valid(fs_lbl_res_fps)) {
        char fs_meta[36];
        std::snprintf(fs_meta, sizeof(fs_meta), "%s | %s", res_str, fps_buf);
        lv_label_set_text(fs_lbl_res_fps, fs_meta);
    }
}

static void sync_angles_ui() {
    if (!scr_camera || !lv_obj_is_valid(scr_camera)) return;

    char pbuf[16];
    char tbuf[16];
    if (g_cam_state.angles_known) {
        std::snprintf(pbuf, sizeof(pbuf), "P:%d", (int)g_cam_state.pan_deg);
        std::snprintf(tbuf, sizeof(tbuf), "T:%d", (int)g_cam_state.tilt_deg);
    } else {
        std::snprintf(pbuf, sizeof(pbuf), "P:--");
        std::snprintf(tbuf, sizeof(tbuf), "T:--");
    }
    if (lbl_pan_val && lv_obj_is_valid(lbl_pan_val)) lv_label_set_text(lbl_pan_val, pbuf);
    if (lbl_tilt_val && lv_obj_is_valid(lbl_tilt_val)) lv_label_set_text(lbl_tilt_val, tbuf);
}

static void sync_notice_ui() {
    if (!notice_card || !lv_obj_is_valid(notice_card)) return;

    if (!g_cam_state.notice_visible) {
        lv_obj_add_flag(notice_card, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_clear_flag(notice_card, LV_OBJ_FLAG_HIDDEN);

    uint32_t bg_hex = 0xEFF6FF;
    uint32_t brd_hex = 0xBFDBFE;
    uint32_t dot_hex = 0x2563EB;
    uint32_t txt_hex = 0x0F172A;

    switch (g_cam_state.notice_type) {
        case CAM_NOTICE_CAPTURE_SUCCESS:
        case CAM_NOTICE_UPLOAD_COMPLETED:
            bg_hex = 0xF0FDF4; brd_hex = 0xBBF7D0; dot_hex = 0x16A34A; txt_hex = 0x166534;
            break;
        case CAM_NOTICE_RECORD_STARTED:
        case CAM_NOTICE_FAILED:
            bg_hex = 0xFEF2F2; brd_hex = 0xFECACA; dot_hex = 0xDC2626; txt_hex = 0x991B1B;
            break;
        case CAM_NOTICE_UNAVAILABLE:
            bg_hex = 0xF8FAFC; brd_hex = 0xCBD5E1; dot_hex = 0x64748B; txt_hex = 0x334155;
            break;
        default:
            break;
    }

    lv_obj_set_style_bg_color(notice_card, lv_color_hex(bg_hex), LV_PART_MAIN);
    lv_obj_set_style_border_color(notice_card, lv_color_hex(brd_hex), LV_PART_MAIN);
    if (dot_notice && lv_obj_is_valid(dot_notice)) {
        lv_obj_set_style_bg_color(dot_notice, lv_color_hex(dot_hex), LV_PART_MAIN);
    }
    if (lbl_notice_1 && lv_obj_is_valid(lbl_notice_1)) {
        lv_label_set_text(lbl_notice_1, g_cam_state.notice_primary);
        lv_obj_set_style_text_color(lbl_notice_1, lv_color_hex(txt_hex), LV_PART_MAIN);
    }
    if (lbl_notice_2 && lv_obj_is_valid(lbl_notice_2)) {
        lv_label_set_text(lbl_notice_2, g_cam_state.notice_secondary);
    }
    if (bar_upload && lv_obj_is_valid(bar_upload)) {
        if (g_cam_state.upload_in_progress) {
            lv_obj_clear_flag(bar_upload, LV_OBJ_FLAG_HIDDEN);
            lv_bar_set_value(bar_upload, g_cam_state.upload_progress_pct, LV_ANIM_OFF);
        } else {
            lv_obj_add_flag(bar_upload, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (fs_lbl_status && lv_obj_is_valid(fs_lbl_status)) {
        lv_label_set_text(fs_lbl_status, g_cam_state.notice_primary);
    }
}

static void sync_actions_ui() {
    if (!scr_camera || !lv_obj_is_valid(scr_camera)) return;

    // CAPTURE button (icon-only)
    if (btn_capture && lv_obj_is_valid(btn_capture)) {
        if (g_cam_state.action_state == CAM_ACTION_CAPTURE_PENDING) {
            lv_obj_set_style_bg_color(btn_capture, lv_color_hex(0xEFF6FF), LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_color(btn_capture, lv_color_white(), LV_PART_MAIN);
        }
    }

    // RECORD button (icon-only: red circle idle, red stop square + light-red bg when recording)
    if (btn_record && lv_obj_is_valid(btn_record)) {
        if (g_cam_state.recording_active) {
            lv_obj_set_style_bg_color(btn_record, lv_color_hex(0xFEE2E2), LV_PART_MAIN);
            lv_obj_set_style_border_color(btn_record, lv_color_hex(0xDC2626), LV_PART_MAIN);
            if (dot_rec && lv_obj_is_valid(dot_rec)) {
                lv_obj_set_style_radius(dot_rec, 2, LV_PART_MAIN); // Stop square
                lv_obj_set_style_bg_color(dot_rec, lv_color_hex(0xDC2626), LV_PART_MAIN);
            }
        } else {
            lv_obj_set_style_bg_color(btn_record, lv_color_white(), LV_PART_MAIN);
            lv_obj_set_style_border_color(btn_record, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
            if (dot_rec && lv_obj_is_valid(dot_rec)) {
                lv_obj_set_style_radius(dot_rec, LV_RADIUS_CIRCLE, LV_PART_MAIN);
                lv_obj_set_style_bg_color(dot_rec, lv_color_hex(0xDC2626), LV_PART_MAIN);
            }
        }
    }

    // LIGHT button (icon-only: LV_SYMBOL_CHARGE)
    if (btn_light && lv_obj_is_valid(btn_light) && lbl_light && lv_obj_is_valid(lbl_light)) {
        if (!g_cam_state.light_known) {
            lv_obj_set_style_bg_color(btn_light, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
            lv_obj_set_style_border_color(btn_light, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
            lv_obj_set_style_text_color(lbl_light, lv_color_hex(0x64748B), LV_PART_MAIN);
        } else if (g_cam_state.light_on) {
            lv_obj_set_style_bg_color(btn_light, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
            lv_obj_set_style_border_color(btn_light, lv_color_hex(0xFACC15), LV_PART_MAIN);
            lv_obj_set_style_text_color(lbl_light, lv_color_hex(0xFACC15), LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_color(btn_light, lv_color_white(), LV_PART_MAIN);
            lv_obj_set_style_border_color(btn_light, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
            lv_obj_set_style_text_color(lbl_light, lv_color_hex(0x2563EB), LV_PART_MAIN);
        }
    }

    // Mirror CAPTURE/RECORD/LIGHT state in Fullscreen action bar
    if (fs_btn_record && lv_obj_is_valid(fs_btn_record) && fs_dot_rec && lv_obj_is_valid(fs_dot_rec)) {
        if (g_cam_state.recording_active) {
            lv_obj_set_style_bg_color(fs_btn_record, lv_color_hex(0xFEE2E2), LV_PART_MAIN);
            lv_obj_set_style_radius(fs_dot_rec, 2, LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_color(fs_btn_record, lv_color_white(), LV_PART_MAIN);
            lv_obj_set_style_radius(fs_dot_rec, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        }
    }
    if (fs_btn_light && lv_obj_is_valid(fs_btn_light) && fs_lbl_light && lv_obj_is_valid(fs_lbl_light)) {
        if (!g_cam_state.light_known) {
            lv_obj_set_style_bg_color(fs_btn_light, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
            lv_obj_set_style_border_color(fs_btn_light, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
            lv_obj_set_style_text_color(fs_lbl_light, lv_color_hex(0x64748B), LV_PART_MAIN);
        } else if (g_cam_state.light_on) {
            lv_obj_set_style_bg_color(fs_btn_light, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
            lv_obj_set_style_border_color(fs_btn_light, lv_color_hex(0xFACC15), LV_PART_MAIN);
            lv_obj_set_style_text_color(fs_lbl_light, lv_color_hex(0xFACC15), LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_color(fs_btn_light, lv_color_white(), LV_PART_MAIN);
            lv_obj_set_style_border_color(fs_btn_light, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
            lv_obj_set_style_text_color(fs_lbl_light, lv_color_hex(0x2563EB), LV_PART_MAIN);
        }
    }
}

static void sync_fullscreen_ui() {
    if (!fs_overlay || !lv_obj_is_valid(fs_overlay)) return;
    if (g_cam_state.fullscreen) {
        lv_obj_clear_flag(fs_overlay, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(fs_overlay);
        if (fs_action_panel && lv_obj_is_valid(fs_action_panel)) {
            if (g_cam_state.fs_menu_open) {
                lv_obj_clear_flag(fs_action_panel, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(fs_action_panel, LV_OBJ_FLAG_HIDDEN);
            }
        }
    } else {
        g_cam_state.fs_menu_open = false;
        lv_obj_add_flag(fs_overlay, LV_OBJ_FLAG_HIDDEN);
    }
}

static void sync_all_ui() {
    sync_header_ui();
    sync_preview_ui();
    sync_angles_ui();
    sync_notice_ui();
    sync_actions_ui();
    sync_fullscreen_ui();
}

static void rec_timer_cb(lv_timer_t *timer) {
    (void)timer;
    if (!scr_camera || !lv_obj_is_valid(scr_camera)) return;
    if (!g_cam_state.recording_active) return;

    g_cam_state.recording_elapsed_s = (millis() - g_cam_state.recording_start_ms) / 1000;
    sync_actions_ui();
}

static void ensure_rec_timer(bool run) {
    if (run) {
        if (!rec_timer) {
            rec_timer = lv_timer_create(rec_timer_cb, 1000, NULL);
        }
    } else {
        if (rec_timer) {
            lv_timer_del(rec_timer);
            rec_timer = NULL;
        }
    }
}

static void notice_timer_cb(lv_timer_t *timer) {
    (void)timer;
    if (notice_timer) {
        lv_timer_del(notice_timer);
        notice_timer = NULL;
    }
    if (!scr_camera || !lv_obj_is_valid(scr_camera)) return;
    if (g_cam_state.upload_in_progress) return;
    ui_camera_dismiss_notice();
}

static void ensure_notice_timer(bool run) {
    if (notice_timer) {
        lv_timer_del(notice_timer);
        notice_timer = NULL;
    }
    if (run && scr_camera && lv_obj_is_valid(scr_camera) && !g_cam_state.upload_in_progress) {
        notice_timer = lv_timer_create(notice_timer_cb, 3000, NULL);
        if (notice_timer) {
            lv_timer_set_repeat_count(notice_timer, 1);
        }
    }
}

// Local UI callback separation: never transmits unverified hardware commands in CAM-1
static void handle_camera_control_action(const char *cmd_name, const char *err_primary, const char *err_secondary) {
#if CAM_UI_SIMULATION
    if (std::strcmp(cmd_name, "TILT_UP") == 0) {
        ui_camera_set_angles(true, g_cam_state.pan_deg, g_cam_state.tilt_deg + 5);
    } else if (std::strcmp(cmd_name, "TILT_DOWN") == 0) {
        ui_camera_set_angles(true, g_cam_state.pan_deg, g_cam_state.tilt_deg - 5);
    } else if (std::strcmp(cmd_name, "PAN_LEFT") == 0) {
        ui_camera_set_angles(true, g_cam_state.pan_deg - 5, g_cam_state.tilt_deg);
    } else if (std::strcmp(cmd_name, "PAN_RIGHT") == 0) {
        ui_camera_set_angles(true, g_cam_state.pan_deg + 5, g_cam_state.tilt_deg);
    } else if (std::strcmp(cmd_name, "PAN_TILT_RESET") == 0) {
        ui_camera_set_angles(true, 0, 0);
    } else if (std::strcmp(cmd_name, "CAPTURE") == 0) {
        ui_camera_set_upload_progress(true, 65, "Uploading Photo", "Sim: 65%");
    } else if (std::strcmp(cmd_name, "RECORD") == 0) {
        if (!g_cam_state.recording_active) {
            ui_camera_set_action_state(CAM_ACTION_RECORD_ACTIVE, "Recording Started", "Sim timer active");
        } else {
            ui_camera_set_action_state(CAM_ACTION_IDLE, "Recording Stopped", "Sim saved");
        }
    } else if (std::strcmp(cmd_name, "LIGHT_TOGGLE") == 0) {
        ui_camera_set_light_state(true, !g_cam_state.light_on);
    }
    Serial.printf("[CAMERA SIM] Local simulation action=%s\n", cmd_name);
#else
    if (std::strcmp(cmd_name, "CAPTURE") == 0) {
        ui_camera_set_action_state(CAM_ACTION_CAPTURE_SUCCESS, "Captured", "Photo captured (UI)");
    } else if (std::strcmp(cmd_name, "RECORD") == 0) {
        if (!g_cam_state.recording_active) {
            ui_camera_set_action_state(CAM_ACTION_RECORD_ACTIVE, "Recording", "Tap again to stop");
        } else {
            ui_camera_set_action_state(CAM_ACTION_IDLE, "Recorded", "Recording stopped");
        }
    } else if (std::strcmp(cmd_name, "LIGHT_TOGGLE") == 0) {
        bool next_on = !(g_cam_state.light_known && g_cam_state.light_on);
        ui_camera_set_light_state(true, next_on);
        ui_camera_notify(next_on ? CAM_NOTICE_CAPTURE_SUCCESS : CAM_NOTICE_UNAVAILABLE,
                         next_on ? "Light ON" : "Light OFF",
                         "Flash UI state");
    } else {
        g_cam_state.action_state = CAM_ACTION_COMMAND_FAILED;
        ui_camera_notify(CAM_NOTICE_UNAVAILABLE, err_primary, err_secondary);
        sync_actions_ui();
    }
    Serial.printf("[CAMERA UI] Local action=%s (no hardware link)\n", cmd_name);
#endif
}

static inline void press_btn(lv_obj_t *btn, lv_obj_t *img = NULL) {
    if (btn && lv_obj_is_valid(btn)) {
        lv_obj_add_state(btn, LV_STATE_PRESSED);
        lv_obj_invalidate(btn);
    }
    if (img && lv_obj_is_valid(img)) {
        lv_obj_add_state(img, LV_STATE_PRESSED);
        lv_obj_invalidate(img);
    }
}

static void process_camera_touch_point(int16_t x, int16_t y) {
    uint32_t now = millis();
    if (now - last_touch_cmd_ms < 50) {
        return;
    }

    const char *action_name = NULL;

    if (g_cam_state.fullscreen) {
        // Top-right X (Exit) button (physical touch ~x=316..319, y=0..44)
        if (x >= 316 && x <= 319 && y >= 0 && y <= 44) {
            action_name = "EXIT_FULLSCREEN";
            press_btn(fs_btn_exit);
            g_cam_state.fullscreen = false;
            sync_fullscreen_ui();
        }
        // Top-right Light button (next to X, physical touch ~x=260..315, y=0..44)
        else if (x >= 260 && x <= 315 && y >= 0 && y <= 44) {
            action_name = "FS_LIGHT";
            press_btn(fs_btn_light);
            handle_camera_control_action("LIGHT_TOGGLE", "Camera Offline", "Light unavailable");
        }
        // Bottom-left Reset button
        else if (x >= 0 && x <= 46 && y >= 190 && y <= 239) {
            action_name = "FS_RESET";
            press_btn(fs_btn_pt_reset);
            handle_camera_control_action("PAN_TILT_RESET", "Camera Offline", "Reset unavailable");
        }
        // Bottom-right Hamburger menu toggle (same hitbox for open & close: x=314..319)
        else if (x >= 314 && x <= 319 && y >= 190 && y <= 239) {
            action_name = "FS_MENU_TOGGLE";
            press_btn(fs_btn_menu);
            g_cam_state.fs_menu_open = !g_cam_state.fs_menu_open;
            sync_fullscreen_ui();
        }
        // Revealed 2 equal Action Buttons (CAPTURE | RECORD) when menu is open
        else if (g_cam_state.fs_menu_open && x >= 220 && x <= 274 && y >= 190 && y <= 239) {
            action_name = "FS_CAPTURE";
            press_btn(fs_btn_capture);
            handle_camera_control_action("CAPTURE", "Camera Offline", "Capture unavailable");
        } else if (g_cam_state.fs_menu_open && x >= 275 && x <= 313 && y >= 190 && y <= 239) {
            action_name = "FS_RECORD";
            press_btn(fs_btn_record);
            handle_camera_control_action("RECORD", "Camera Offline", "Record unavailable");
        }
        // 4-Edge Directional Controls (Top=UP, Left=LEFT, Right=RIGHT, Bottom=DOWN)
        else if (x >= 135 && x <= 185 && y >= 0 && y <= 44) {
            action_name = "FS_TILT_UP";
            press_btn(fs_btn_tilt_up, fs_img_tilt_up);
            handle_camera_control_action("TILT_UP", "Camera Offline", "Tilt Up unavailable");
        } else if (x >= 0 && x <= 46 && y >= 94 && y <= 146) {
            action_name = "FS_PAN_LEFT";
            press_btn(fs_btn_pan_left, fs_img_pan_left);
            handle_camera_control_action("PAN_LEFT", "Camera Offline", "Pan Left unavailable");
        } else if (x >= 274 && x <= 319 && y >= 94 && y <= 146) {
            action_name = "FS_PAN_RIGHT";
            press_btn(fs_btn_pan_right, fs_img_pan_right);
            handle_camera_control_action("PAN_RIGHT", "Camera Offline", "Pan Right unavailable");
        } else if (x >= 135 && x <= 185 && y >= 194 && y <= 239) {
            action_name = "FS_TILT_DOWN";
            press_btn(fs_btn_tilt_down, fs_img_tilt_down);
            handle_camera_control_action("TILT_DOWN", "Camera Offline", "Tilt Down unavailable");
        }
        if (action_name) {
            last_touch_cmd_ms = now;
            Serial.printf("[CAMERA TOUCH] x=%d y=%d -> %s\n", x, y, action_name);
        } else {
            Serial.printf("[CAMERA TOUCH] x=%d y=%d -> UNMAPPED_FS\n", x, y);
        }
        return;
    }

    // 1. Header: < APPS back button
    if (x >= 4 && x <= 64 && y >= 2 && y <= 30) {
        action_name = "< APPS";
        press_btn(btn_apps_back);
        ui_switch_to(SCREEN_APPS);
    }
    // 2. Left Preview: Fullscreen button (bottom-right of 146x167 preview)
    else if (x >= 116 && x <= 165 && y >= 168 && y <= 207) {
        action_name = "FULLSCREEN";
        press_btn(btn_fullscreen);
        g_cam_state.fullscreen = true;
        sync_fullscreen_ui();
    }
    // 3. Right Control Panel: Enlarged Circular D-Pad (calibrated from physical XPT2046 measurements)
    else if (x >= 260 && x <= 312 && y >= 55 && y <= 82) {
        action_name = "TILT_UP";
        press_btn(btn_tilt_up, img_tilt_up);
        handle_camera_control_action(action_name, "Camera Offline", "Tilt Up unavailable");
    } else if (x >= 220 && x <= 261 && y >= 83 && y <= 122) {
        action_name = "PAN_LEFT";
        press_btn(btn_pan_left, img_pan_left);
        handle_camera_control_action(action_name, "Camera Offline", "Pan Left unavailable");
    } else if (x >= 262 && x <= 311 && y >= 83 && y <= 122) {
        action_name = "PAN_TILT_RESET";
        press_btn(btn_pt_reset);
        handle_camera_control_action(action_name, "Camera Offline", "Reset unavailable");
    } else if (x >= 312 && x <= 319 && y >= 83 && y <= 122) {
        action_name = "PAN_RIGHT";
        press_btn(btn_pan_right, img_pan_right);
        handle_camera_control_action(action_name, "Camera Offline", "Pan Right unavailable");
    } else if (x >= 260 && x <= 312 && y >= 123 && y <= 156) {
        action_name = "TILT_DOWN";
        press_btn(btn_tilt_down, img_tilt_down);
        handle_camera_control_action(action_name, "Camera Offline", "Tilt Down unavailable");
    }
    // 4. Top-Right Toast Notification Dismiss Button (scr x=288..315, y=26..54)
    else if (g_cam_state.notice_visible && x >= 288 && x <= 315 && y >= 26 && y <= 54) {
        action_name = "DISMISS_NOTICE";
        press_btn(btn_notice_dismiss);
        ui_camera_dismiss_notice();
    }
    // 5. Action Buttons inside Right Control Panel (CAPTURE | RECORD | LIGHT)
    else if (x >= 186 && x <= 245 && y >= 160 && y <= 201) {
        action_name = "CAPTURE";
        press_btn(btn_capture);
        handle_camera_control_action(action_name, "Camera Offline", "Capture unavailable");
    } else if (x >= 246 && x <= 311 && y >= 160 && y <= 201) {
        action_name = "RECORD";
        press_btn(btn_record);
        handle_camera_control_action(action_name, "Camera Offline", "Record unavailable");
    } else if (x >= 312 && x <= 319 && y >= 160 && y <= 201) {
        action_name = "LIGHT_TOGGLE";
        press_btn(btn_light);
        handle_camera_control_action(action_name, "Camera Offline", "Light unavailable");
    }
    // 6. Bottom Navigation Row (y=208..239)
    else if (x >= 4 && x <= 105 && y >= 208 && y <= 239) {
        action_name = "NAV_GALLERY";
        press_btn(nav_btns[0]);
        ui_switch_to(SCREEN_GALLERY);
    } else if (x >= 110 && x <= 210 && y >= 208 && y <= 239) {
        action_name = "NAV_ROVER";
        press_btn(nav_btns[1]);
        ui_switch_to(SCREEN_ROVER);
    } else if (x >= 214 && x <= 315 && y >= 208 && y <= 239) {
        action_name = "NAV_ARM";
        press_btn(nav_btns[2]);
        ui_switch_to(SCREEN_ARM);
    }

    if (action_name) {
        last_touch_cmd_ms = now;
        Serial.printf("[CAMERA TOUCH] x=%d y=%d -> %s\n", x, y, action_name);
    } else {
        Serial.printf("[CAMERA TOUCH] x=%d y=%d -> UNMAPPED\n", x, y);
    }
}

static void camera_screen_touch_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED) {
        lv_indev_t *indev = lv_indev_get_act();
        if (indev) {
            lv_point_t point;
            lv_indev_get_point(indev, &point);
            Serial.printf("[CAMERA TOUCH RAW] x=%d y=%d fs=%d menu=%d\n",
                          point.x, point.y, (int)g_cam_state.fullscreen, (int)g_cam_state.fs_menu_open);
            process_camera_touch_point(point.x, point.y);
        }
    } else if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST || code == LV_EVENT_DEFOCUSED) {
        clear_all_pressed_states();
    }
}

static void camera_screen_loaded_cb(lv_event_t *e) {
    (void)e;
    g_cam_state.wifi_connected = (WiFi.status() == WL_CONNECTED);
#if CAM_UI_SIMULATION
    g_cam_state.camera_connected = true;
    g_cam_state.conn_state = CAM_CONN_STREAMING;
    g_cam_state.stream_active = true;
    g_cam_state.res_known = true;
    std::snprintf(g_cam_state.resolution, sizeof(g_cam_state.resolution), "640x480");
    g_cam_state.fps_known = true;
    g_cam_state.fps = 25;
    g_cam_state.angles_known = true;
    g_cam_state.pan_deg = 12;
    g_cam_state.tilt_deg = 8;
#endif
    sync_all_ui();
    ensure_rec_timer(g_cam_state.recording_active);
    ensure_notice_timer(g_cam_state.notice_visible);
}

static void camera_screen_delete_cb(lv_event_t *e) {
    (void)e;
    ui_camera_destroy();
}

static lv_obj_t *create_card(lv_obj_t *parent, int x, int y, int w, int h) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(card, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(card, 4, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(card, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(card, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_CLICKABLE);
    return card;
}

static lv_obj_t *create_circle_dir_btn(lv_obj_t *parent, int x, int y, int size,
                                       const lv_img_dsc_t *icon, lv_obj_t **out_img) {
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_style_bg_color(btn, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x1D4ED8), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn, lv_color_hex(0xBFDBFE), LV_PART_MAIN);
    lv_obj_set_style_border_color(btn, lv_color_hex(0x1E40AF), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(btn, 3, LV_PART_MAIN);
    lv_obj_set_style_shadow_ofs_x(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_ofs_y(btn, 1, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn, 0);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *img = NULL;
    if (icon && icon->data) {
        img = lv_img_create(btn);
        lv_img_set_src(img, icon);
        lv_obj_set_style_img_recolor_opa(img, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_img_recolor(img, lv_color_white(), LV_STATE_PRESSED);
        lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_center(img);
        lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
    }
    if (out_img) *out_img = img;
    return btn;
}

void ui_camera_destroy() {
    ensure_rec_timer(false);
    ensure_notice_timer(false);

    g_cam_state.fullscreen = false;
    g_cam_state.fs_menu_open = false;
    scr_camera = NULL;
    btn_apps_back = NULL;
    lbl_wifi_sym = NULL;
    dot_wifi = NULL;
    dot_cam = NULL;
    lbl_conn = NULL;

    preview_card = NULL;
    dot_live = NULL;
    lbl_live = NULL;
    lbl_res = NULL;
    lbl_fps = NULL;
    btn_fullscreen = NULL;
    lbl_preview_title = NULL;
    lbl_preview_sub = NULL;

    btn_tilt_up = NULL;
    btn_pan_left = NULL;
    btn_pt_reset = NULL;
    btn_pan_right = NULL;
    btn_tilt_down = NULL;
    img_tilt_up = NULL;
    img_pan_left = NULL;
    img_pan_right = NULL;
    img_tilt_down = NULL;
    lbl_pan_val = NULL;
    lbl_tilt_val = NULL;

    notice_card = NULL;
    dot_notice = NULL;
    lbl_notice_1 = NULL;
    lbl_notice_2 = NULL;
    bar_upload = NULL;
    btn_notice_dismiss = NULL;

    btn_capture = NULL;
    lbl_capture = NULL;
    btn_record = NULL;
    dot_rec = NULL;
    lbl_record = NULL;
    btn_light = NULL;
    dot_light = NULL;
    lbl_light = NULL;

    for (int i = 0; i < 3; i++) nav_btns[i] = NULL;

    fs_overlay = NULL;
    fs_dot_live = NULL;
    fs_lbl_live = NULL;
    fs_lbl_res_fps = NULL;
    fs_btn_exit = NULL;
    fs_lbl_status = NULL;
    fs_btn_tilt_up = NULL;
    fs_btn_pan_left = NULL;
    fs_btn_pt_reset = NULL;
    fs_btn_pan_right = NULL;
    fs_btn_tilt_down = NULL;
    fs_img_tilt_up = NULL;
    fs_img_pan_left = NULL;
    fs_img_pan_right = NULL;
    fs_img_tilt_down = NULL;
    fs_btn_menu = NULL;
    fs_action_panel = NULL;
    fs_btn_capture = NULL;
    fs_btn_record = NULL;
    fs_dot_rec = NULL;
    fs_btn_light = NULL;
    fs_lbl_light = NULL;
}

lv_obj_t *ui_camera_create() {
    lv_obj_t *scr = lv_obj_create(NULL);
    if (!scr || !lv_obj_is_valid(scr)) {
        scr_camera = NULL;
        return NULL;
    }
    scr_camera = scr;
    g_cam_state.fullscreen = false;
    g_cam_state.fs_menu_open = false;
    g_cam_state.wifi_connected = (WiFi.status() == WL_CONNECTED);

    lv_obj_set_style_bg_color(scr, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scr, 0, LV_PART_MAIN);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_add_event_cb(scr, camera_screen_touch_cb, LV_EVENT_ALL, NULL);
    lv_obj_add_event_cb(scr, camera_screen_loaded_cb, LV_EVENT_SCREEN_LOADED, NULL);
    lv_obj_add_event_cb(scr, camera_screen_delete_cb, LV_EVENT_DELETE, NULL);

    // 1. Main Glass Panel Container (312x232 at 4,4)
    lv_obj_t *glass = lv_obj_create(scr);
    lv_obj_set_pos(glass, 4, 4);
    lv_obj_set_size(glass, 312, 232);
    lv_obj_set_style_bg_color(glass, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(glass, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(glass, 12, LV_PART_MAIN);
    lv_obj_set_style_border_width(glass, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(glass, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(glass, 6, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(glass, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(glass, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(glass, 0, LV_PART_MAIN);
    lv_obj_clear_flag(glass, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(glass, LV_OBJ_FLAG_CLICKABLE);

    // 2. Header (y=2..25)
    btn_apps_back = lv_btn_create(glass);
    lv_obj_set_pos(btn_apps_back, 4, 2);
    lv_obj_set_size(btn_apps_back, 54, 21);
    lv_obj_set_style_bg_color(btn_apps_back, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_apps_back, lv_color_hex(0xE2E8F0), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn_apps_back, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(btn_apps_back, 5, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn_apps_back, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn_apps_back, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn_apps_back, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn_apps_back, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn_apps_back, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_apps_back, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn_apps_back, 0);
    lv_obj_clear_flag(btn_apps_back, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *lbl_back = lv_label_create(btn_apps_back);
    lv_label_set_text(lbl_back, "< APPS");
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_back, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_center(lbl_back);

    // Centre: CAMERA title + blue underline
    lv_obj_t *lbl_title = lv_label_create(glass);
    lv_label_set_text(lbl_title, "CAMERA");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_title, 118, 4);

    lv_obj_t *title_ul = lv_obj_create(glass);
    lv_obj_set_pos(title_ul, 118, 20);
    lv_obj_set_size(title_ul, 54, 2);
    lv_obj_set_style_bg_color(title_ul, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_border_width(title_ul, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(title_ul, 1, LV_PART_MAIN);
    lv_obj_clear_flag(title_ul, LV_OBJ_FLAG_SCROLLABLE);

    // Right: Independent Wi-Fi icon + dot & Camera connection dot + status
    lbl_wifi_sym = lv_label_create(glass);
    lv_label_set_text(lbl_wifi_sym, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(lbl_wifi_sym, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_pos(lbl_wifi_sym, 212, 6);

    dot_wifi = lv_obj_create(glass);
    lv_obj_set_pos(dot_wifi, 226, 9);
    lv_obj_set_size(dot_wifi, 5, 5);
    lv_obj_set_style_radius(dot_wifi, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_wifi, 0, LV_PART_MAIN);
    lv_obj_clear_flag(dot_wifi, LV_OBJ_FLAG_SCROLLABLE);

    dot_cam = lv_obj_create(glass);
    lv_obj_set_pos(dot_cam, 240, 9);
    lv_obj_set_size(dot_cam, 6, 6);
    lv_obj_set_style_radius(dot_cam, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_cam, 0, LV_PART_MAIN);
    lv_obj_clear_flag(dot_cam, LV_OBJ_FLAG_SCROLLABLE);

    lbl_conn = lv_label_create(glass);
    lv_obj_set_pos(lbl_conn, 249, 6);
    lv_obj_set_style_text_font(lbl_conn, &lv_font_montserrat_10, LV_PART_MAIN);

    // Subtle Header Separator
    lv_obj_t *hdr_sep = lv_obj_create(glass);
    lv_obj_set_pos(hdr_sep, 4, 24);
    lv_obj_set_size(hdr_sep, 304, 1);
    lv_obj_set_style_bg_color(hdr_sep, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_border_width(hdr_sep, 0, LV_PART_MAIN);

    // 3. Left Camera Preview Panel (x=4, y=28, w=146, h=167)
    preview_card = create_card(glass, 4, 28, 146, 167);
    lv_obj_set_style_bg_color(preview_card, lv_color_hex(0xF1F5F9), LV_PART_MAIN);
    lv_obj_set_style_border_color(preview_card, lv_color_hex(0xBFDBFE), LV_PART_MAIN);

    // Top-left LIVE / OFFLINE pill
    lv_obj_t *live_pill = lv_obj_create(preview_card);
    lv_obj_set_pos(live_pill, 4, 4);
    lv_obj_set_size(live_pill, 54, 15);
    lv_obj_set_style_bg_color(live_pill, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(live_pill, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_radius(live_pill, 7, LV_PART_MAIN);
    lv_obj_set_style_border_width(live_pill, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(live_pill, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_pad_all(live_pill, 0, LV_PART_MAIN);
    lv_obj_clear_flag(live_pill, LV_OBJ_FLAG_SCROLLABLE);

    dot_live = lv_obj_create(live_pill);
    lv_obj_set_pos(dot_live, 5, 4);
    lv_obj_set_size(dot_live, 5, 5);
    lv_obj_set_style_radius(dot_live, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_live, 0, LV_PART_MAIN);
    lv_obj_clear_flag(dot_live, LV_OBJ_FLAG_SCROLLABLE);

    lbl_live = lv_label_create(live_pill);
    lv_obj_set_pos(lbl_live, 13, 2);
    lv_obj_set_style_text_font(lbl_live, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_live, lv_color_hex(0x0F172A), LV_PART_MAIN);

    // Top-right Resolution indicator
    lv_obj_t *res_pill = lv_obj_create(preview_card);
    lv_obj_set_pos(res_pill, 92, 4);
    lv_obj_set_size(res_pill, 48, 15);
    lv_obj_set_style_bg_color(res_pill, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(res_pill, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_radius(res_pill, 7, LV_PART_MAIN);
    lv_obj_set_style_border_width(res_pill, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(res_pill, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_pad_all(res_pill, 0, LV_PART_MAIN);
    lv_obj_clear_flag(res_pill, LV_OBJ_FLAG_SCROLLABLE);

    lbl_res = lv_label_create(res_pill);
    lv_obj_set_style_text_font(lbl_res, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_res, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_center(lbl_res);

    // Centre Camera Placeholder
    lv_obj_t *img_ph = lv_img_create(preview_card);
    lv_img_set_src(img_ph, &camera_icon);
    lv_obj_align(img_ph, LV_ALIGN_CENTER, 0, -10);
    lv_obj_clear_flag(img_ph, LV_OBJ_FLAG_CLICKABLE);

    lbl_preview_title = lv_label_create(preview_card);
    lv_obj_set_style_text_font(lbl_preview_title, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_preview_title, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_align(lbl_preview_title, LV_ALIGN_CENTER, 0, 12);

    lbl_preview_sub = lv_label_create(preview_card);
    lv_obj_set_style_text_font(lbl_preview_sub, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_preview_sub, lv_color_hex(0x64748B), LV_PART_MAIN);
    lv_obj_align(lbl_preview_sub, LV_ALIGN_CENTER, 0, 24);

    // Bottom-left FPS indicator
    lv_obj_t *fps_pill = lv_obj_create(preview_card);
    lv_obj_set_pos(fps_pill, 4, 147);
    lv_obj_set_size(fps_pill, 48, 15);
    lv_obj_set_style_bg_color(fps_pill, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(fps_pill, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_radius(fps_pill, 7, LV_PART_MAIN);
    lv_obj_set_style_border_width(fps_pill, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(fps_pill, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_pad_all(fps_pill, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fps_pill, LV_OBJ_FLAG_SCROLLABLE);

    lbl_fps = lv_label_create(fps_pill);
    lv_obj_set_style_text_font(lbl_fps, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_fps, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_center(lbl_fps);

    // Bottom-right Fullscreen button
    btn_fullscreen = lv_btn_create(preview_card);
    lv_obj_set_pos(btn_fullscreen, 117, 143);
    lv_obj_set_size(btn_fullscreen, 24, 20);
    lv_obj_set_style_bg_color(btn_fullscreen, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_fullscreen, lv_color_hex(0x1D4ED8), LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn_fullscreen, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_fullscreen, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn_fullscreen, 0);
    lv_obj_clear_flag(btn_fullscreen, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn_fullscreen, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *lbl_fs = lv_label_create(btn_fullscreen);
    lv_label_set_text(lbl_fs, "[ ]");
    lv_obj_set_style_text_font(lbl_fs, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_fs, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(lbl_fs);

    // 4. Right Camera Control Panel (x=154, y=28, w=154, h=167)
    lv_obj_t *ctrl_card = create_card(glass, 154, 28, 154, 167);

    lv_obj_t *lbl_ctrl_hdr = lv_label_create(ctrl_card);
    lv_label_set_text(lbl_ctrl_hdr, "CONTROL");
    lv_obj_set_style_text_font(lbl_ctrl_hdr, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_ctrl_hdr, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_ctrl_hdr, 6, 3);

    lbl_pan_val = lv_label_create(ctrl_card);
    lv_obj_set_pos(lbl_pan_val, 80, 3);
    lv_obj_set_style_text_font(lbl_pan_val, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_pan_val, lv_color_hex(0x2563EB), LV_PART_MAIN);

    lbl_tilt_val = lv_label_create(ctrl_card);
    lv_obj_set_pos(lbl_tilt_val, 114, 3);
    lv_obj_set_style_text_font(lbl_tilt_val, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_tilt_val, lv_color_hex(0x2563EB), LV_PART_MAIN);

    // Dark-blue directional labels flanking the enlarged circular pad
    lv_obj_t *lbl_pan_l = lv_label_create(ctrl_card);
    lv_label_set_text(lbl_pan_l, "PAN -");
    lv_obj_set_style_text_font(lbl_pan_l, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_pan_l, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_pan_l, 3, 62);

    lv_obj_t *lbl_pan_r = lv_label_create(ctrl_card);
    lv_label_set_text(lbl_pan_r, "PAN +");
    lv_obj_set_style_text_font(lbl_pan_r, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_pan_r, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_pan_r, 128, 62);

    // Enlarged Circular Pale-Blue Directional Background (98x98 at x=28, y=18)
    lv_obj_t *dpad_ring = lv_obj_create(ctrl_card);
    lv_obj_set_pos(dpad_ring, 28, 18);
    lv_obj_set_size(dpad_ring, 98, 98);
    lv_obj_set_style_bg_color(dpad_ring, lv_color_hex(0xEFF6FF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(dpad_ring, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(dpad_ring, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dpad_ring, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(dpad_ring, lv_color_hex(0xBFDBFE), LV_PART_MAIN);
    lv_obj_set_style_pad_all(dpad_ring, 0, LV_PART_MAIN);
    lv_obj_clear_flag(dpad_ring, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(dpad_ring, LV_OBJ_FLAG_CLICKABLE);

    // Concentric inner pale-blue ring (64x64 at 17,17)
    lv_obj_t *dpad_inner = lv_obj_create(dpad_ring);
    lv_obj_set_pos(dpad_inner, 17, 17);
    lv_obj_set_size(dpad_inner, 64, 64);
    lv_obj_set_style_bg_color(dpad_inner, lv_color_hex(0xDBEAFE), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(dpad_inner, LV_OPA_40, LV_PART_MAIN);
    lv_obj_set_style_radius(dpad_inner, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dpad_inner, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(dpad_inner, lv_color_hex(0xBFDBFE), LV_PART_MAIN);
    lv_obj_clear_flag(dpad_inner, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(dpad_inner, LV_OBJ_FLAG_CLICKABLE);

    // Symmetrical 28x28 circular directional buttons (center-to-center distance 33px from RESET)
    btn_tilt_up   = create_circle_dir_btn(dpad_ring, 35, 2,  28, &camera_up_icon,    &img_tilt_up);
    btn_pan_left  = create_circle_dir_btn(dpad_ring, 2,  35, 28, &camera_left_icon,  &img_pan_left);
    btn_pan_right = create_circle_dir_btn(dpad_ring, 68, 35, 28, &camera_right_icon, &img_pan_right);
    btn_tilt_down = create_circle_dir_btn(dpad_ring, 35, 68, 28, &camera_down_icon,  &img_tilt_down);

    // Blue Central RESET Button (32x32 at 33,33 — larger than 28x28 directional buttons)
    btn_pt_reset = lv_btn_create(dpad_ring);
    lv_obj_set_pos(btn_pt_reset, 33, 33);
    lv_obj_set_size(btn_pt_reset, 32, 32);
    lv_obj_set_style_bg_color(btn_pt_reset, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_pt_reset, lv_color_hex(0x1D4ED8), LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn_pt_reset, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn_pt_reset, 3, LV_PART_MAIN);
    lv_obj_set_style_shadow_ofs_y(btn_pt_reset, 1, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn_pt_reset, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn_pt_reset, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_pt_reset, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn_pt_reset, 0);
    lv_obj_clear_flag(btn_pt_reset, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn_pt_reset, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *lbl_rst_ico = lv_label_create(btn_pt_reset);
    lv_label_set_text(lbl_rst_ico, LV_SYMBOL_REFRESH);
    lv_obj_set_style_text_font(lbl_rst_ico, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_rst_ico, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(lbl_rst_ico);

    // 5. Action Buttons inside Right Control Panel (Icon-only: CAPTURE | RECORD | LIGHT)
    btn_capture = lv_btn_create(ctrl_card);
    lv_obj_set_pos(btn_capture, 4, 122);
    lv_obj_set_size(btn_capture, 46, 36);
    lv_obj_set_style_bg_color(btn_capture, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_capture, lv_color_hex(0xDBEAFE), LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn_capture, 7, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn_capture, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn_capture, lv_color_hex(0xBFDBFE), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn_capture, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn_capture, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn_capture, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_capture, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn_capture, 0);
    lv_obj_clear_flag(btn_capture, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn_capture, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *img_cap = lv_img_create(btn_capture);
    lv_img_set_src(img_cap, &capture_icon);
    lv_obj_center(img_cap);
    lv_obj_clear_flag(img_cap, LV_OBJ_FLAG_CLICKABLE);
    lbl_capture = NULL;

    btn_record = lv_btn_create(ctrl_card);
    lv_obj_set_pos(btn_record, 54, 122);
    lv_obj_set_size(btn_record, 46, 36);
    lv_obj_set_style_bg_color(btn_record, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_record, lv_color_hex(0xFEE2E2), LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn_record, 7, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn_record, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn_record, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn_record, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn_record, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn_record, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_record, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn_record, 0);
    lv_obj_clear_flag(btn_record, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn_record, LV_OBJ_FLAG_CLICKABLE);

    dot_rec = lv_obj_create(btn_record);
    lv_obj_set_size(dot_rec, 12, 12);
    lv_obj_set_style_border_width(dot_rec, 0, LV_PART_MAIN);
    lv_obj_center(dot_rec);
    lv_obj_clear_flag(dot_rec, LV_OBJ_FLAG_SCROLLABLE);
    lbl_record = NULL;

    btn_light = lv_btn_create(ctrl_card);
    lv_obj_set_pos(btn_light, 104, 122);
    lv_obj_set_size(btn_light, 46, 36);
    lv_obj_set_style_bg_color(btn_light, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_light, lv_color_hex(0xDBEAFE), LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn_light, 7, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn_light, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn_light, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn_light, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn_light, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn_light, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_light, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn_light, 0);
    lv_obj_clear_flag(btn_light, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn_light, LV_OBJ_FLAG_CLICKABLE);
    dot_light = NULL;

    lbl_light = lv_label_create(btn_light);
    lv_label_set_text(lbl_light, LV_SYMBOL_CHARGE);
    lv_obj_set_style_text_font(lbl_light, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_center(lbl_light);

    // Floating Toast Notification Card at Top-Right Corner (auto-closes after 3s)
    notice_card = lv_obj_create(glass);
    lv_obj_set_pos(notice_card, 162, 26);
    lv_obj_set_size(notice_card, 146, 28);
    lv_obj_set_style_radius(notice_card, 6, LV_PART_MAIN);
    lv_obj_set_style_border_width(notice_card, 1, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(notice_card, 6, LV_PART_MAIN);
    lv_obj_set_style_shadow_ofs_y(notice_card, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(notice_card, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(notice_card, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_pad_all(notice_card, 0, LV_PART_MAIN);
    lv_obj_clear_flag(notice_card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(notice_card, LV_OBJ_FLAG_CLICKABLE);

    dot_notice = lv_obj_create(notice_card);
    lv_obj_set_pos(dot_notice, 5, 5);
    lv_obj_set_size(dot_notice, 5, 5);
    lv_obj_set_style_radius(dot_notice, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_notice, 0, LV_PART_MAIN);
    lv_obj_clear_flag(dot_notice, LV_OBJ_FLAG_SCROLLABLE);

    lbl_notice_1 = lv_label_create(notice_card);
    lv_obj_set_pos(lbl_notice_1, 14, 2);
    lv_obj_set_width(lbl_notice_1, 110);
    lv_label_set_long_mode(lbl_notice_1, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(lbl_notice_1, &lv_font_montserrat_8, LV_PART_MAIN);

    lbl_notice_2 = lv_label_create(notice_card);
    lv_obj_set_pos(lbl_notice_2, 14, 12);
    lv_obj_set_width(lbl_notice_2, 110);
    lv_label_set_long_mode(lbl_notice_2, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(lbl_notice_2, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_notice_2, lv_color_hex(0x64748B), LV_PART_MAIN);

    bar_upload = lv_bar_create(notice_card);
    lv_obj_set_pos(bar_upload, 6, 22);
    lv_obj_set_size(bar_upload, 130, 3);
    lv_bar_set_range(bar_upload, 0, 100);
    lv_obj_set_style_bg_color(bar_upload, lv_color_hex(0xDBEAFE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar_upload, lv_color_hex(0x2563EB), LV_PART_INDICATOR);
    lv_obj_add_flag(bar_upload, LV_OBJ_FLAG_HIDDEN);

    btn_notice_dismiss = lv_btn_create(notice_card);
    lv_obj_set_pos(btn_notice_dismiss, 128, 2);
    lv_obj_set_size(btn_notice_dismiss, 14, 14);
    lv_obj_set_style_bg_opa(btn_notice_dismiss, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_notice_dismiss, lv_color_hex(0xE2E8F0), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(btn_notice_dismiss, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_notice_dismiss, 0, LV_PART_MAIN);
    lv_obj_clear_flag(btn_notice_dismiss, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *lbl_x = lv_label_create(btn_notice_dismiss);
    lv_label_set_text(lbl_x, "x");
    lv_obj_set_style_text_font(lbl_x, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_x, lv_color_hex(0x64748B), LV_PART_MAIN);
    lv_obj_center(lbl_x);

    // 6. Bottom Navigation Row (y=199, h=26): GALLERY | ROVER | ARM
    struct NavBtnDef {
        const char *label;
        const lv_img_dsc_t *icon;
        int x;
    } nav_defs[3] = {
        {"GALLERY", &gallery_icon, 4},
        {"ROVER",   &rover_icon,   108},
        {"ARM",     &arm_icon,     212}
    };

    for (int i = 0; i < 3; i++) {
        lv_obj_t *nbtn = lv_btn_create(glass);
        nav_btns[i] = nbtn;
        lv_obj_set_pos(nbtn, nav_defs[i].x, 199);
        lv_obj_set_size(nbtn, 96, 26);
        lv_obj_set_style_bg_color(nbtn, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_bg_color(nbtn, lv_color_hex(0xE2E8F0), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(nbtn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(nbtn, 6, LV_PART_MAIN);
        lv_obj_set_style_border_width(nbtn, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(nbtn, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
        lv_obj_set_style_shadow_width(nbtn, 3, LV_PART_MAIN);
        lv_obj_set_style_shadow_color(nbtn, lv_color_hex(0x0F172A), LV_PART_MAIN);
        lv_obj_set_style_shadow_opa(nbtn, LV_OPA_20, LV_PART_MAIN);
        lv_obj_set_style_pad_all(nbtn, 0, LV_PART_MAIN);
        lv_obj_set_ext_click_area(nbtn, 0);
        lv_obj_clear_flag(nbtn, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(nbtn, LV_OBJ_FLAG_CLICKABLE);

        if (nav_defs[i].icon && nav_defs[i].icon->data) {
            lv_obj_t *nimg = lv_img_create(nbtn);
            lv_img_set_src(nimg, nav_defs[i].icon);
            lv_obj_align(nimg, LV_ALIGN_LEFT_MID, 4, 0);
            lv_obj_clear_flag(nimg, LV_OBJ_FLAG_CLICKABLE);

            lv_obj_t *nlbl = lv_label_create(nbtn);
            lv_label_set_text(nlbl, nav_defs[i].label);
            lv_obj_set_style_text_font(nlbl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_set_style_text_color(nlbl, lv_color_hex(0x0F172A), LV_PART_MAIN);
            lv_obj_align_to(nlbl, nimg, LV_ALIGN_OUT_RIGHT_MID, 4, 0);
            lv_obj_clear_flag(nlbl, LV_OBJ_FLAG_CLICKABLE);
        }
    }

    // 7. Fullscreen Overlay (320x240, hidden by default)
    fs_overlay = lv_obj_create(scr);
    lv_obj_set_pos(fs_overlay, 0, 0);
    lv_obj_set_size(fs_overlay, 320, 240);
    lv_obj_set_style_bg_color(fs_overlay, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(fs_overlay, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(fs_overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_overlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_overlay, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(fs_overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(fs_overlay, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *fs_live_pill = lv_obj_create(fs_overlay);
    lv_obj_set_pos(fs_live_pill, 8, 8);
    lv_obj_set_size(fs_live_pill, 62, 20);
    lv_obj_set_style_bg_color(fs_live_pill, lv_color_hex(0x1E293B), LV_PART_MAIN);
    lv_obj_set_style_radius(fs_live_pill, 10, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_live_pill, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(fs_live_pill, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_live_pill, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_live_pill, LV_OBJ_FLAG_SCROLLABLE);

    fs_dot_live = lv_obj_create(fs_live_pill);
    lv_obj_set_pos(fs_dot_live, 7, 6);
    lv_obj_set_size(fs_dot_live, 7, 7);
    lv_obj_set_style_radius(fs_dot_live, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_dot_live, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_dot_live, LV_OBJ_FLAG_SCROLLABLE);

    fs_lbl_live = lv_label_create(fs_live_pill);
    lv_obj_set_pos(fs_lbl_live, 18, 4);
    lv_obj_set_style_text_font(fs_lbl_live, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_lbl_live, lv_color_white(), LV_PART_MAIN);

    fs_lbl_res_fps = lv_label_create(fs_overlay);
    lv_obj_set_pos(fs_lbl_res_fps, 78, 12);
    lv_obj_set_style_text_font(fs_lbl_res_fps, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_lbl_res_fps, lv_color_hex(0xCBD5E1), LV_PART_MAIN);

    // Top-right Light button (left of X so physical touch does not saturate into Exit at x=316..319)
    fs_btn_light = lv_btn_create(fs_overlay);
    lv_obj_set_pos(fs_btn_light, 224, 6);
    lv_obj_set_size(fs_btn_light, 30, 28);
    lv_obj_set_style_bg_color(fs_btn_light, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_bg_color(fs_btn_light, lv_color_hex(0xDBEAFE), LV_STATE_PRESSED);
    lv_obj_set_style_radius(fs_btn_light, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_btn_light, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(fs_btn_light, 0);
    lv_obj_clear_flag(fs_btn_light, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(fs_btn_light, LV_OBJ_FLAG_CLICKABLE);

    fs_lbl_light = lv_label_create(fs_btn_light);
    lv_label_set_text(fs_lbl_light, LV_SYMBOL_CHARGE);
    lv_obj_set_style_text_font(fs_lbl_light, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_center(fs_lbl_light);

    // Top-right X (Exit) button
    fs_btn_exit = lv_btn_create(fs_overlay);
    lv_obj_set_pos(fs_btn_exit, 284, 6);
    lv_obj_set_size(fs_btn_exit, 30, 28);
    lv_obj_set_style_bg_color(fs_btn_exit, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(fs_btn_exit, lv_color_hex(0x1D4ED8), LV_STATE_PRESSED);
    lv_obj_set_style_radius(fs_btn_exit, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_btn_exit, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(fs_btn_exit, 0);
    lv_obj_clear_flag(fs_btn_exit, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(fs_btn_exit, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *fs_lbl_exit = lv_label_create(fs_btn_exit);
    lv_label_set_text(fs_lbl_exit, "X");
    lv_obj_set_style_text_font(fs_lbl_exit, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_lbl_exit, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(fs_lbl_exit);

    lv_obj_t *fs_img = lv_img_create(fs_overlay);
    lv_img_set_src(fs_img, &camera_icon);
    lv_obj_align(fs_img, LV_ALIGN_CENTER, 0, -14);
    lv_obj_clear_flag(fs_img, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *fs_lbl_title = lv_label_create(fs_overlay);
    lv_label_set_text(fs_lbl_title, "CAMERA OFFLINE");
    lv_obj_set_style_text_font(fs_lbl_title, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_lbl_title, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(fs_lbl_title, LV_ALIGN_CENTER, 0, 14);

    fs_lbl_status = lv_label_create(fs_overlay);
    lv_obj_set_style_text_font(fs_lbl_status, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_lbl_status, lv_color_hex(0x94A3B8), LV_PART_MAIN);
    lv_obj_align(fs_lbl_status, LV_ALIGN_CENTER, 0, 34);

    // Fullscreen 4-Edge Directional Controls (Top=UP, Left=LEFT, Right=RIGHT, Bottom=DOWN)
    fs_btn_tilt_up   = create_circle_dir_btn(fs_overlay, 145, 6,   30, &camera_up_icon,    &fs_img_tilt_up);
    fs_btn_pan_left  = create_circle_dir_btn(fs_overlay, 6,   105, 30, &camera_left_icon,  &fs_img_pan_left);
    fs_btn_pan_right = create_circle_dir_btn(fs_overlay, 284, 105, 30, &camera_right_icon, &fs_img_pan_right);
    fs_btn_tilt_down = create_circle_dir_btn(fs_overlay, 145, 204, 30, &camera_down_icon,  &fs_img_tilt_down);

    // Bottom-left Reset Button (8, 204, 30x30)
    fs_btn_pt_reset = lv_btn_create(fs_overlay);
    lv_obj_set_pos(fs_btn_pt_reset, 8, 204);
    lv_obj_set_size(fs_btn_pt_reset, 30, 30);
    lv_obj_set_style_bg_color(fs_btn_pt_reset, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(fs_btn_pt_reset, lv_color_hex(0x1D4ED8), LV_STATE_PRESSED);
    lv_obj_set_style_radius(fs_btn_pt_reset, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_btn_pt_reset, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(fs_btn_pt_reset, 0);
    lv_obj_clear_flag(fs_btn_pt_reset, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(fs_btn_pt_reset, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *fs_rst_ico = lv_label_create(fs_btn_pt_reset);
    lv_label_set_text(fs_rst_ico, LV_SYMBOL_REFRESH);
    lv_obj_set_style_text_font(fs_rst_ico, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_rst_ico, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(fs_rst_ico);

    // Fullscreen Revealed Action Panel (2 equal 41x26 buttons: CAPTURE | RECORD)
    fs_action_panel = lv_obj_create(fs_overlay);
    lv_obj_set_pos(fs_action_panel, 186, 203);
    lv_obj_set_size(fs_action_panel, 94, 32);
    lv_obj_set_style_bg_color(fs_action_panel, lv_color_hex(0x1E293B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(fs_action_panel, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_radius(fs_action_panel, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_action_panel, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(fs_action_panel, lv_color_hex(0x475569), LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_action_panel, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_action_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(fs_action_panel, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(fs_action_panel, LV_OBJ_FLAG_HIDDEN);

    fs_btn_capture = lv_btn_create(fs_action_panel);
    lv_obj_set_pos(fs_btn_capture, 4, 2);
    lv_obj_set_size(fs_btn_capture, 41, 26);
    lv_obj_set_style_bg_color(fs_btn_capture, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(fs_btn_capture, lv_color_hex(0xDBEAFE), LV_STATE_PRESSED);
    lv_obj_set_style_radius(fs_btn_capture, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_btn_capture, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_btn_capture, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *fs_cap_img = lv_img_create(fs_btn_capture);
    lv_img_set_src(fs_cap_img, &capture_icon);
    lv_obj_center(fs_cap_img);
    lv_obj_clear_flag(fs_cap_img, LV_OBJ_FLAG_CLICKABLE);

    fs_btn_record = lv_btn_create(fs_action_panel);
    lv_obj_set_pos(fs_btn_record, 49, 2);
    lv_obj_set_size(fs_btn_record, 41, 26);
    lv_obj_set_style_bg_color(fs_btn_record, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_color(fs_btn_record, lv_color_hex(0xFEE2E2), LV_STATE_PRESSED);
    lv_obj_set_style_radius(fs_btn_record, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_btn_record, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_btn_record, LV_OBJ_FLAG_CLICKABLE);

    fs_dot_rec = lv_obj_create(fs_btn_record);
    lv_obj_set_size(fs_dot_rec, 10, 10);
    lv_obj_set_style_bg_color(fs_dot_rec, lv_color_hex(0xDC2626), LV_PART_MAIN);
    lv_obj_set_style_radius(fs_dot_rec, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_dot_rec, 0, LV_PART_MAIN);
    lv_obj_center(fs_dot_rec);
    lv_obj_clear_flag(fs_dot_rec, LV_OBJ_FLAG_SCROLLABLE);

    // Bottom-right Hamburger Button (toggles fs_action_panel)
    fs_btn_menu = lv_btn_create(fs_overlay);
    lv_obj_set_pos(fs_btn_menu, 284, 204);
    lv_obj_set_size(fs_btn_menu, 30, 30);
    lv_obj_set_style_bg_color(fs_btn_menu, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(fs_btn_menu, lv_color_hex(0x1D4ED8), LV_STATE_PRESSED);
    lv_obj_set_style_radius(fs_btn_menu, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_btn_menu, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(fs_btn_menu, 0);
    lv_obj_clear_flag(fs_btn_menu, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(fs_btn_menu, LV_OBJ_FLAG_CLICKABLE);

    for (int b = 0; b < 3; b++) {
        lv_obj_t *hbar = lv_obj_create(fs_btn_menu);
        lv_obj_set_pos(hbar, 7, 8 + b * 6);
        lv_obj_set_size(hbar, 16, 2);
        lv_obj_set_style_bg_color(hbar, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_border_width(hbar, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(hbar, 1, LV_PART_MAIN);
        lv_obj_clear_flag(hbar, LV_OBJ_FLAG_SCROLLABLE);
    }

    sync_all_ui();
    return scr;
}

const CameraUiState *ui_camera_get_state() {
    return &g_cam_state;
}

void ui_camera_set_wifi_connected(bool connected) {
    g_cam_state.wifi_connected = connected;
    sync_header_ui();
}

void ui_camera_set_conn_state(CameraConnState state) {
    g_cam_state.conn_state = state;
    g_cam_state.camera_connected = (state == CAM_CONN_CONNECTED || state == CAM_CONN_STREAMING);
    g_cam_state.stream_active = (state == CAM_CONN_STREAMING);
    if (!g_cam_state.stream_active) {
        g_cam_state.fps_known = false;
        g_cam_state.fps = 0;
    }
    sync_header_ui();
    sync_preview_ui();
}

void ui_camera_set_stream_metrics(bool known, uint16_t fps, const char *resolution) {
    g_cam_state.fps_known = known;
    g_cam_state.fps = known ? fps : 0;
    g_cam_state.res_known = known && resolution && resolution[0] != '\0';
    if (g_cam_state.res_known) {
        std::snprintf(g_cam_state.resolution, sizeof(g_cam_state.resolution), "%s", resolution);
    } else {
        g_cam_state.resolution[0] = '\0';
    }
    sync_preview_ui();
}

void ui_camera_set_angles(bool known, int16_t pan_deg, int16_t tilt_deg) {
    g_cam_state.angles_known = known;
    g_cam_state.pan_deg = known ? pan_deg : 0;
    g_cam_state.tilt_deg = known ? tilt_deg : 0;
    sync_angles_ui();
}

void ui_camera_set_action_state(CameraActionState state, const char *primary, const char *secondary) {
    g_cam_state.action_state = state;
    g_cam_state.recording_active = (state == CAM_ACTION_RECORD_ACTIVE);
    if (g_cam_state.recording_active) {
        g_cam_state.recording_start_ms = millis();
        g_cam_state.recording_elapsed_s = 0;
        ensure_rec_timer(scr_camera && lv_obj_is_valid(scr_camera));
        ui_camera_notify(CAM_NOTICE_RECORD_STARTED, primary ? primary : "Recording Started", secondary);
    } else {
        ensure_rec_timer(false);
        if (state == CAM_ACTION_CAPTURE_PENDING) {
            ui_camera_notify(CAM_NOTICE_CAPTURE_REQUESTED, primary ? primary : "Capture Requested", secondary);
        } else if (state == CAM_ACTION_CAPTURE_SUCCESS) {
            ui_camera_notify(CAM_NOTICE_CAPTURE_SUCCESS, primary ? primary : "Photo Captured", secondary);
        } else if (state == CAM_ACTION_COMMAND_FAILED) {
            ui_camera_notify(CAM_NOTICE_FAILED, primary ? primary : "Operation Failed", secondary);
        } else if (primary) {
            ui_camera_notify(CAM_NOTICE_RECORD_STOPPED, primary, secondary);
        }
    }
    sync_actions_ui();
}

void ui_camera_set_light_state(bool known, bool on) {
    g_cam_state.light_known = known;
    g_cam_state.light_on = known ? on : false;
    sync_actions_ui();
}

void ui_camera_set_upload_progress(bool active, uint8_t pct, const char *primary, const char *secondary) {
    g_cam_state.upload_in_progress = active;
    g_cam_state.upload_progress_pct = (pct > 100) ? 100 : pct;
    if (active) {
        ui_camera_notify(CAM_NOTICE_UPLOADING, primary ? primary : "Uploading", secondary);
    } else if (primary) {
        ui_camera_notify(CAM_NOTICE_UPLOAD_COMPLETED, primary, secondary);
    }
}

void ui_camera_notify(CameraNoticeType type, const char *primary, const char *secondary) {
    g_cam_state.notice_type = type;
    g_cam_state.notice_visible = true;
    std::snprintf(g_cam_state.notice_primary, sizeof(g_cam_state.notice_primary), "%s", primary ? primary : "");
    std::snprintf(g_cam_state.notice_secondary, sizeof(g_cam_state.notice_secondary), "%s", secondary ? secondary : "");
    sync_notice_ui();
    ensure_notice_timer(true);
}

void ui_camera_dismiss_notice() {
    ensure_notice_timer(false);
    g_cam_state.notice_visible = false;
    g_cam_state.upload_in_progress = false;
    sync_notice_ui();
}
