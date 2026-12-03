#include "ui_status_glove.h"
#include "ui.h"
#include "../system/status_controller.h"
#include <Arduino.h>
#include <WiFi.h>
#include <cstdio>

#include "assets/arm_icon.h"
#include "assets/calibration_icon.h"
#include "assets/camera_icon.h"
#include "assets/rover_icon.h"
#include "assets/voice_black_icon.h"

// -----------------------------------------------------------------------------
// LVGL Widget Pointers (all nulled in ui_status_glove_destroy)
// -----------------------------------------------------------------------------
static lv_obj_t *scr_status = NULL;
static lv_obj_t *glass_root = NULL;

// Header
static lv_obj_t *btn_apps_back = NULL;
static lv_obj_t *lbl_wifi_sym = NULL;
static lv_obj_t *dot_link = NULL;
static lv_obj_t *lbl_conn = NULL;
static lv_obj_t *lbl_batt_sym = NULL;
static lv_obj_t *lbl_batt_pct = NULL;

// Controls Card
static lv_obj_t *card_controls = NULL;
static lv_obj_t *bright_btns[3] = {NULL, NULL, NULL};
static lv_obj_t *bright_lbls[3] = {NULL, NULL, NULL};
static lv_obj_t *vib_btns[3] = {NULL, NULL, NULL};
static lv_obj_t *vib_lbls[3] = {NULL, NULL, NULL};
static lv_obj_t *mic_btns[2] = {NULL, NULL};
static lv_obj_t *mic_lbls[2] = {NULL, NULL};

// Bottom Row inside Controls Card
static lv_obj_t *btn_alert_banner = NULL;
static lv_obj_t *lbl_banner_ico = NULL;
static lv_obj_t *lbl_banner_count = NULL;
static lv_obj_t *lbl_banner_title = NULL;
static lv_obj_t *lbl_banner_detail = NULL;
static lv_obj_t *btn_calibrate = NULL;

// Bottom Navigation
static lv_obj_t *nav_btns[3] = {NULL, NULL, NULL};

// Modals
static lv_obj_t *modal_alerts = NULL;
static lv_obj_t *alerts_list_cont = NULL;
static lv_obj_t *modal_calib = NULL;
static lv_obj_t *calib_lbl_stage = NULL;
static lv_obj_t *calib_bar = NULL;
static lv_obj_t *calib_lbl_next = NULL;

// -----------------------------------------------------------------------------
// Styling Helpers
// -----------------------------------------------------------------------------
static void style_btn(lv_obj_t *btn, uint32_t bg_hex, uint32_t press_hex,
                      uint32_t border_hex, int radius, int shadow_w) {
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_hex), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(press_hex), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0xE2E8F0), LV_STATE_DISABLED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_60, LV_STATE_DISABLED);
    lv_obj_set_style_radius(btn, radius, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn, lv_color_hex(border_hex), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, shadow_w, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
}

static void sync_segment_3(lv_obj_t *btns[3], lv_obj_t *lbls[3], int active_idx, bool enabled) {
    for (int i = 0; i < 3; i++) {
        if (!btns[i] || !lbls[i]) continue;
        bool sel = (i == active_idx);
        lv_obj_set_style_bg_color(btns[i], lv_color_hex(sel ? 0x2563EB : 0xF1F5F9), LV_PART_MAIN);
        lv_obj_set_style_border_color(btns[i], lv_color_hex(sel ? 0x1D4ED8 : 0xCBD5E1), LV_PART_MAIN);
        lv_obj_set_style_text_color(lbls[i], lv_color_hex(sel ? 0xFFFFFF : 0x1E3A8A), LV_PART_MAIN);
        if (enabled) lv_obj_clear_state(btns[i], LV_STATE_DISABLED);
        else lv_obj_add_state(btns[i], LV_STATE_DISABLED);
    }
}

static const char *calib_stage_text(StatusCalibStage s) {
    switch (s) {
        case SH_CAL_INTRO:       return "Keep Status Glove ready (sim)";
        case SH_CAL_HAPTIC_TEST: return "Testing vibrator motor pulse (sim)";
        case SH_CAL_FLEX_CHECK:  return "Checking microphone & battery (sim)";
        case SH_CAL_DONE:        return "Calibration complete (sim)";
        default:                 return "Idle";
    }
}

static void sync_status_ui();
static void rebuild_alerts_list();

static void sync_status_ui() {
    if (!scr_status || !lv_obj_is_valid(scr_status)) return;
    const StatusUiState &st = status_controller_get_state();

    // 1. Header
    bool link_ok = st.glove_connected;
    uint32_t link_hex = link_ok ? 0x16A34A : (st.wifi_connected ? 0xD97706 : 0xDC2626);
    if (lbl_wifi_sym) lv_obj_set_style_text_color(lbl_wifi_sym, lv_color_hex(link_ok ? 0x2563EB : link_hex), LV_PART_MAIN);
    if (dot_link) lv_obj_set_style_bg_color(dot_link, lv_color_hex(link_hex), LV_PART_MAIN);
    if (lbl_conn) {
        lv_label_set_text(lbl_conn, link_ok ? "CONNECTED" : "OFFLINE");
        lv_obj_set_style_text_color(lbl_conn, lv_color_hex(link_hex), LV_PART_MAIN);
    }
    if (lbl_batt_sym && lbl_batt_pct) {
        if (st.battery_pct < 0) {
            lv_label_set_text(lbl_batt_sym, LV_SYMBOL_BATTERY_EMPTY);
            lv_label_set_text(lbl_batt_pct, "--%");
            lv_obj_set_style_text_color(lbl_batt_sym, lv_color_hex(0x64748B), LV_PART_MAIN);
            lv_obj_set_style_text_color(lbl_batt_pct, lv_color_hex(0x64748B), LV_PART_MAIN);
        } else {
            char bbuf[8];
            std::snprintf(bbuf, sizeof(bbuf), "%d%%", (int)st.battery_pct);
            lv_label_set_text(lbl_batt_sym, LV_SYMBOL_BATTERY_FULL);
            lv_label_set_text(lbl_batt_pct, bbuf);
            lv_obj_set_style_text_color(lbl_batt_sym, lv_color_hex(0x16A34A), LV_PART_MAIN);
            lv_obj_set_style_text_color(lbl_batt_pct, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
        }
    }

    // 2. Segmented Controls
    sync_segment_3(bright_btns, bright_lbls, (int)st.brightness, st.glove_connected);
    sync_segment_3(vib_btns, vib_lbls, (int)st.vibrator, st.glove_connected);

    for (int i = 0; i < 2; i++) {
        if (!mic_btns[i] || !mic_lbls[i]) continue;
        bool sel = (i == 0) ? st.mic_enabled : !st.mic_enabled;
        lv_obj_set_style_bg_color(mic_btns[i], lv_color_hex(sel ? 0x2563EB : 0xF1F5F9), LV_PART_MAIN);
        lv_obj_set_style_border_color(mic_btns[i], lv_color_hex(sel ? 0x1D4ED8 : 0xCBD5E1), LV_PART_MAIN);
        lv_obj_set_style_text_color(mic_lbls[i], lv_color_hex(sel ? 0xFFFFFF : 0x1E3A8A), LV_PART_MAIN);
        if (st.glove_connected) lv_obj_clear_state(mic_btns[i], LV_STATE_DISABLED);
        else lv_obj_add_state(mic_btns[i], LV_STATE_DISABLED);
    }

    // 3. Alert Banner
    if (btn_alert_banner && lbl_banner_ico && lbl_banner_count && lbl_banner_title && lbl_banner_detail) {
        if (st.alert_count == 0) {
            lv_obj_set_style_bg_color(btn_alert_banner, lv_color_hex(0xF0FDF4), LV_PART_MAIN);
            lv_obj_set_style_border_color(btn_alert_banner, lv_color_hex(0x86EFAC), LV_PART_MAIN);
            lv_label_set_text(lbl_banner_ico, LV_SYMBOL_OK);
            lv_obj_set_style_text_color(lbl_banner_ico, lv_color_hex(0x16A34A), LV_PART_MAIN);
            lv_label_set_text(lbl_banner_count, "0 ALERTS");
            lv_obj_set_style_text_color(lbl_banner_count, lv_color_hex(0x15803D), LV_PART_MAIN);
            lv_label_set_text(lbl_banner_title, "ALL SYSTEMS NOMINAL");
            lv_obj_set_style_text_color(lbl_banner_title, lv_color_hex(0x15803D), LV_PART_MAIN);
            lv_label_set_text(lbl_banner_detail, "Status glove ready");
        } else {
            const StatusAlert &top = st.alerts[0];
            bool warn = (top.severity == SH_SEV_WARNING);
            uint32_t bg = warn ? 0xFFFBEB : 0xFEF2F2;
            uint32_t bd = warn ? 0xFCD34D : 0xFCA5A5;
            uint32_t fg = warn ? 0xD97706 : 0xDC2626;
            lv_obj_set_style_bg_color(btn_alert_banner, lv_color_hex(bg), LV_PART_MAIN);
            lv_obj_set_style_border_color(btn_alert_banner, lv_color_hex(bd), LV_PART_MAIN);
            lv_label_set_text(lbl_banner_ico, LV_SYMBOL_WARNING);
            lv_obj_set_style_text_color(lbl_banner_ico, lv_color_hex(fg), LV_PART_MAIN);
            char cbuf[20];
            std::snprintf(cbuf, sizeof(cbuf), "%u ALERT%s", (unsigned)st.alert_count, st.alert_count > 1 ? "S" : "");
            lv_label_set_text(lbl_banner_count, cbuf);
            lv_obj_set_style_text_color(lbl_banner_count, lv_color_hex(fg), LV_PART_MAIN);
            lv_label_set_text(lbl_banner_title, top.title);
            lv_obj_set_style_text_color(lbl_banner_title, lv_color_hex(fg), LV_PART_MAIN);
            lv_label_set_text(lbl_banner_detail, top.detail);
        }
    }

    if (btn_calibrate) {
        if (st.sim_enabled && st.glove_connected) lv_obj_clear_state(btn_calibrate, LV_STATE_DISABLED);
        else lv_obj_add_state(btn_calibrate, LV_STATE_DISABLED);
    }

    if (modal_calib && !lv_obj_has_flag(modal_calib, LV_OBJ_FLAG_HIDDEN)) {
        if (calib_lbl_stage) lv_label_set_text(calib_lbl_stage, calib_stage_text(st.calib_stage));
        if (calib_bar) lv_bar_set_value(calib_bar, st.calib_pct, LV_ANIM_OFF);
        if (calib_lbl_next) lv_label_set_text(calib_lbl_next, st.calib_stage == SH_CAL_DONE ? "DONE" : "NEXT");
    }

    if (modal_alerts && !lv_obj_has_flag(modal_alerts, LV_OBJ_FLAG_HIDDEN)) {
        rebuild_alerts_list();
    }
}

// -----------------------------------------------------------------------------
// Modal Helpers
// -----------------------------------------------------------------------------
static void ack_alert_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    StatusAlertType t = (StatusAlertType)(uintptr_t)lv_event_get_user_data(e);
    status_controller_acknowledge_alert(t);
    sync_status_ui();
}

static void rebuild_alerts_list() {
    if (!alerts_list_cont || !lv_obj_is_valid(alerts_list_cont)) return;
    lv_obj_clean(alerts_list_cont);

    const StatusUiState &st = status_controller_get_state();
    if (st.alert_count == 0) {
        lv_obj_t *empty = lv_label_create(alerts_list_cont);
        lv_label_set_text(empty, "No active Status Glove alerts.");
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_text_color(empty, lv_color_hex(0x64748B), LV_PART_MAIN);
        lv_obj_set_pos(empty, 8, 12);
        return;
    }

    int y = 4;
    for (uint8_t i = 0; i < st.alert_count; i++) {
        const StatusAlert &a = st.alerts[i];
        lv_obj_t *row = lv_obj_create(alerts_list_cont);
        lv_obj_set_pos(row, 4, y);
        lv_obj_set_size(row, 286, 44);
        uint32_t bg = a.severity == SH_SEV_WARNING ? 0xFFFBEB : 0xFEF2F2;
        uint32_t bd = a.severity == SH_SEV_WARNING ? 0xFCD34D : 0xFCA5A5;
        uint32_t fg = a.severity == SH_SEV_WARNING ? 0xD97706 : 0xDC2626;
        lv_obj_set_style_bg_color(row, lv_color_hex(a.acknowledged ? 0xF8FAFC : bg), LV_PART_MAIN);
        lv_obj_set_style_border_width(row, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(row, lv_color_hex(bd), LV_PART_MAIN);
        lv_obj_set_style_radius(row, 7, LV_PART_MAIN);
        lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *lt = lv_label_create(row);
        lv_label_set_text(lt, a.title);
        lv_obj_set_style_text_font(lt, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(lt, lv_color_hex(fg), LV_PART_MAIN);
        lv_obj_set_pos(lt, 8, 5);

        lv_obj_t *ld = lv_label_create(row);
        lv_label_set_text(ld, a.detail);
        lv_obj_set_style_text_font(ld, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(ld, lv_color_hex(0x334155), LV_PART_MAIN);
        lv_obj_set_pos(ld, 8, 22);
        lv_obj_set_width(ld, 212);
        lv_label_set_long_mode(ld, LV_LABEL_LONG_CLIP);

        lv_obj_t *ab = lv_btn_create(row);
        lv_obj_set_pos(ab, 226, 10);
        lv_obj_set_size(ab, 52, 24);
        style_btn(ab, a.acknowledged ? 0xE2E8F0 : 0x2563EB, 0x1D4ED8, 0x1D4ED8, 5, 1);
        lv_obj_add_event_cb(ab, ack_alert_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)a.type);
        lv_obj_t *al = lv_label_create(ab);
        lv_label_set_text(al, a.acknowledged ? "ACKED" : "ACK");
        lv_obj_set_style_text_font(al, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(al, lv_color_hex(a.acknowledged ? 0x475569 : 0xFFFFFF), LV_PART_MAIN);
        lv_obj_center(al);

        y += 48;
    }
}

// -----------------------------------------------------------------------------
// Async Navigation & Event Callbacks
// -----------------------------------------------------------------------------
static void status_async_switch_cb(void *arg) {
    ui_switch_to((ScreenId)(uintptr_t)arg);
}

static void nav_away_to(ScreenId target) {
    status_controller_on_ui_exit();
    lv_async_call(status_async_switch_cb, (void *)(uintptr_t)target);
}

static void apps_back_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) nav_away_to(SCREEN_APPS);
}

static void bottom_nav_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        nav_away_to((ScreenId)(uintptr_t)lv_event_get_user_data(e));
    }
}

static void bright_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        status_controller_set_brightness((StatusLevel)(uintptr_t)lv_event_get_user_data(e));
        sync_status_ui();
    }
}

static void vib_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        status_controller_set_vibrator((StatusLevel)(uintptr_t)lv_event_get_user_data(e));
        sync_status_ui();
    }
}

static void mic_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        bool on = ((uintptr_t)lv_event_get_user_data(e) == 0);
        status_controller_set_mic(on);
        sync_status_ui();
    }
}

static void open_alerts_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED && modal_alerts) {
        lv_obj_clear_flag(modal_alerts, LV_OBJ_FLAG_HIDDEN);
        rebuild_alerts_list();
    }
}

static void close_alerts_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED && modal_alerts) {
        lv_obj_add_flag(modal_alerts, LV_OBJ_FLAG_HIDDEN);
    }
}

static void open_calib_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if (status_controller_calib_start() && modal_calib) {
        lv_obj_clear_flag(modal_calib, LV_OBJ_FLAG_HIDDEN);
    }
    sync_status_ui();
}

static void calib_next_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const StatusUiState &st = status_controller_get_state();
    if (st.calib_stage == SH_CAL_DONE) {
        status_controller_calib_cancel();
        if (modal_calib) lv_obj_add_flag(modal_calib, LV_OBJ_FLAG_HIDDEN);
    } else {
        status_controller_calib_next();
    }
    sync_status_ui();
}

static void calib_cancel_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    status_controller_calib_cancel();
    if (modal_calib) lv_obj_add_flag(modal_calib, LV_OBJ_FLAG_HIDDEN);
    sync_status_ui();
}

// -----------------------------------------------------------------------------
// Screen Lifecycle: Create & Destroy
// -----------------------------------------------------------------------------
lv_obj_t *ui_status_glove_create() {
    status_controller_init(WiFi.status() == WL_CONNECTED);

    scr_status = lv_obj_create(NULL);
    lv_obj_set_size(scr_status, 320, 240);
    lv_obj_set_style_bg_color(scr_status, lv_color_hex(0xEEF2F7), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_status, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scr_status, 0, LV_PART_MAIN);
    lv_obj_clear_flag(scr_status, LV_OBJ_FLAG_SCROLLABLE);

    glass_root = lv_obj_create(scr_status);
    lv_obj_set_pos(glass_root, 4, 4);
    lv_obj_set_size(glass_root, 312, 232);
    lv_obj_set_style_bg_color(glass_root, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(glass_root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(glass_root, 12, LV_PART_MAIN);
    lv_obj_set_style_border_width(glass_root, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(glass_root, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(glass_root, 6, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(glass_root, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(glass_root, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(glass_root, 0, LV_PART_MAIN);
    lv_obj_clear_flag(glass_root, LV_OBJ_FLAG_SCROLLABLE);

    // A. Header (y=2..24)
    btn_apps_back = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_apps_back, 4, 2);
    lv_obj_set_size(btn_apps_back, 52, 20);
    style_btn(btn_apps_back, 0xFFFFFF, 0xE2E8F0, 0xCBD5E1, 5, 1);
    lv_obj_add_event_cb(btn_apps_back, apps_back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_back = lv_label_create(btn_apps_back);
    lv_label_set_text(lbl_back, "< APPS");
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_back, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_center(lbl_back);

    lv_obj_t *hdr_vdiv = lv_obj_create(glass_root);
    lv_obj_set_pos(hdr_vdiv, 59, 4);
    lv_obj_set_size(hdr_vdiv, 1, 16);
    lv_obj_set_style_bg_color(hdr_vdiv, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_border_width(hdr_vdiv, 0, LV_PART_MAIN);

    lv_obj_t *lbl_title = lv_label_create(glass_root);
    lv_label_set_text(lbl_title, "STATUS GLOVE");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_title, 66, 5);

    lv_obj_t *title_ul = lv_obj_create(glass_root);
    lv_obj_set_pos(title_ul, 66, 19);
    lv_obj_set_size(title_ul, 82, 2);
    lv_obj_set_style_bg_color(title_ul, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_border_width(title_ul, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(title_ul, 1, LV_PART_MAIN);

    lbl_wifi_sym = lv_label_create(glass_root);
    lv_label_set_text(lbl_wifi_sym, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(lbl_wifi_sym, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_pos(lbl_wifi_sym, 162, 6);

    dot_link = lv_obj_create(glass_root);
    lv_obj_set_pos(dot_link, 176, 9);
    lv_obj_set_size(dot_link, 5, 5);
    lv_obj_set_style_radius(dot_link, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_link, 0, LV_PART_MAIN);

    lbl_conn = lv_label_create(glass_root);
    lv_obj_set_pos(lbl_conn, 184, 6);
    lv_obj_set_style_text_font(lbl_conn, &lv_font_montserrat_10, LV_PART_MAIN);

    lbl_batt_sym = lv_label_create(glass_root);
    lv_obj_set_pos(lbl_batt_sym, 258, 6);
    lv_obj_set_style_text_font(lbl_batt_sym, &lv_font_montserrat_10, LV_PART_MAIN);

    lbl_batt_pct = lv_label_create(glass_root);
    lv_obj_set_pos(lbl_batt_pct, 274, 6);
    lv_obj_set_style_text_font(lbl_batt_pct, &lv_font_montserrat_10, LV_PART_MAIN);

    lv_obj_t *hdr_sep = lv_obj_create(glass_root);
    lv_obj_set_pos(hdr_sep, 4, 24);
    lv_obj_set_size(hdr_sep, 304, 1);
    lv_obj_set_style_bg_color(hdr_sep, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_border_width(hdr_sep, 0, LV_PART_MAIN);

    // B. Main CONTROLS Card (x=4..308, y=28..194)
    card_controls = lv_obj_create(glass_root);
    lv_obj_set_pos(card_controls, 4, 28);
    lv_obj_set_size(card_controls, 304, 166);
    lv_obj_set_style_bg_color(card_controls, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_width(card_controls, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card_controls, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_radius(card_controls, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card_controls, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card_controls, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lbl_ctrl = lv_label_create(card_controls);
    lv_label_set_text(lbl_ctrl, "CONTROLS");
    lv_obj_set_style_text_font(lbl_ctrl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_ctrl, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_ctrl, 8, 4);

    const char *k_lvls[3] = {"LOW", "MED", "HIGH"};

    // Row 1: DISPLAY BRIGHTNESS
    lv_obj_t *b_ico = lv_label_create(card_controls);
    lv_label_set_text(b_ico, LV_SYMBOL_EYE_OPEN);
    lv_obj_set_style_text_font(b_ico, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(b_ico, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_pos(b_ico, 10, 26);

    lv_obj_t *b_lbl = lv_label_create(card_controls);
    lv_label_set_text(b_lbl, "DISPLAY\nBRIGHTNESS");
    lv_obj_set_style_text_font(b_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(b_lbl, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(b_lbl, 34, 21);

    for (int i = 0; i < 3; i++) {
        bright_btns[i] = lv_btn_create(card_controls);
        lv_obj_set_pos(bright_btns[i], 116 + i * 60, 20);
        lv_obj_set_size(bright_btns[i], 58, 28);
        style_btn(bright_btns[i], 0xF1F5F9, 0xDBEAFE, 0xCBD5E1, 5, 1);
        lv_obj_add_event_cb(bright_btns[i], bright_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        bright_lbls[i] = lv_label_create(bright_btns[i]);
        lv_label_set_text(bright_lbls[i], k_lvls[i]);
        lv_obj_set_style_text_font(bright_lbls[i], &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_center(bright_lbls[i]);
    }

    // Row 2: VIBRATOR MOTOR
    lv_obj_t *v_ico = lv_label_create(card_controls);
    lv_label_set_text(v_ico, LV_SYMBOL_BELL);
    lv_obj_set_style_text_font(v_ico, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(v_ico, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(v_ico, 10, 62);

    lv_obj_t *v_lbl = lv_label_create(card_controls);
    lv_label_set_text(v_lbl, "VIBRATOR\nMOTOR");
    lv_obj_set_style_text_font(v_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(v_lbl, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(v_lbl, 34, 57);

    for (int i = 0; i < 3; i++) {
        vib_btns[i] = lv_btn_create(card_controls);
        lv_obj_set_pos(vib_btns[i], 116 + i * 60, 56);
        lv_obj_set_size(vib_btns[i], 58, 28);
        style_btn(vib_btns[i], 0xF1F5F9, 0xDBEAFE, 0xCBD5E1, 5, 1);
        lv_obj_add_event_cb(vib_btns[i], vib_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        vib_lbls[i] = lv_label_create(vib_btns[i]);
        lv_label_set_text(vib_lbls[i], k_lvls[i]);
        lv_obj_set_style_text_font(vib_lbls[i], &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_center(vib_lbls[i]);
    }

    // Row 3: MICROPHONE
    lv_obj_t *m_ico = lv_img_create(card_controls);
    lv_img_set_src(m_ico, &voice_black_icon);
    lv_obj_set_pos(m_ico, 8, 94);

    lv_obj_t *m_lbl = lv_label_create(card_controls);
    lv_label_set_text(m_lbl, "MICROPHONE");
    lv_obj_set_style_text_font(m_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(m_lbl, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(m_lbl, 34, 99);

    const char *k_mic[2] = {"ON", "OFF"};
    for (int i = 0; i < 2; i++) {
        mic_btns[i] = lv_btn_create(card_controls);
        lv_obj_set_pos(mic_btns[i], 116 + i * 90, 92);
        lv_obj_set_size(mic_btns[i], 88, 28);
        style_btn(mic_btns[i], 0xF1F5F9, 0xDBEAFE, 0xCBD5E1, 5, 1);
        lv_obj_add_event_cb(mic_btns[i], mic_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        mic_lbls[i] = lv_label_create(mic_btns[i]);
        lv_label_set_text(mic_lbls[i], k_mic[i]);
        lv_obj_set_style_text_font(mic_lbls[i], &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_center(mic_lbls[i]);
    }

    // Row 4: Alert Banner (left) + CALIBRATE GLOVE (right)
    btn_alert_banner = lv_btn_create(card_controls);
    lv_obj_set_pos(btn_alert_banner, 6, 126);
    lv_obj_set_size(btn_alert_banner, 154, 34);
    style_btn(btn_alert_banner, 0xFEF2F2, 0xFEE2E2, 0xFCA5A5, 6, 1);
    lv_obj_add_event_cb(btn_alert_banner, open_alerts_cb, LV_EVENT_CLICKED, NULL);

    lbl_banner_ico = lv_label_create(btn_alert_banner);
    lv_obj_set_style_text_font(lbl_banner_ico, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_pos(lbl_banner_ico, 6, 10);

    lbl_banner_count = lv_label_create(btn_alert_banner);
    lv_obj_set_pos(lbl_banner_count, 24, 2);
    lv_obj_set_style_text_font(lbl_banner_count, &lv_font_montserrat_8, LV_PART_MAIN);

    lbl_banner_title = lv_label_create(btn_alert_banner);
    lv_obj_set_pos(lbl_banner_title, 24, 12);
    lv_obj_set_width(lbl_banner_title, 114);
    lv_label_set_long_mode(lbl_banner_title, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(lbl_banner_title, &lv_font_montserrat_8, LV_PART_MAIN);

    lbl_banner_detail = lv_label_create(btn_alert_banner);
    lv_obj_set_pos(lbl_banner_detail, 24, 22);
    lv_obj_set_width(lbl_banner_detail, 114);
    lv_label_set_long_mode(lbl_banner_detail, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(lbl_banner_detail, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_banner_detail, lv_color_hex(0x334155), LV_PART_MAIN);

    lv_obj_t *lbl_chev = lv_label_create(btn_alert_banner);
    lv_label_set_text(lbl_chev, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(lbl_chev, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_chev, lv_color_hex(0x475569), LV_PART_MAIN);
    lv_obj_align(lbl_chev, LV_ALIGN_RIGHT_MID, -4, 0);

    btn_calibrate = lv_btn_create(card_controls);
    lv_obj_set_pos(btn_calibrate, 164, 126);
    lv_obj_set_size(btn_calibrate, 134, 34);
    style_btn(btn_calibrate, 0xFFFFFF, 0xDBEAFE, 0xCBD5E1, 6, 1);
    lv_obj_add_event_cb(btn_calibrate, open_calib_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *c_ico = lv_img_create(btn_calibrate);
    lv_img_set_src(c_ico, &calibration_icon);
    lv_obj_align(c_ico, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_clear_flag(c_ico, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *c_lbl = lv_label_create(btn_calibrate);
    lv_label_set_text(c_lbl, "CALIBRATE\nGLOVE");
    lv_obj_set_style_text_font(c_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(c_lbl, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_align(c_lbl, LV_ALIGN_CENTER, 8, 0);
    lv_obj_t *c_chev = lv_label_create(btn_calibrate);
    lv_label_set_text(c_chev, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(c_chev, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(c_chev, lv_color_hex(0x475569), LV_PART_MAIN);
    lv_obj_align(c_chev, LV_ALIGN_RIGHT_MID, -5, 0);

    // C. Bottom Navigation Row (y=199, 3 x 96x26 matching Rover App & reference: CAMERA, ROVER, ARM)
    const struct { const char *name; const lv_img_dsc_t *ico; ScreenId scr; int x; } k_nav[3] = {
        {"CAMERA", &camera_icon, SCREEN_CAMERA, 4},
        {"ROVER",  &rover_icon,  SCREEN_ROVER,  108},
        {"ARM",    &arm_icon,    SCREEN_ARM,    212}
    };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *nb = lv_btn_create(glass_root);
        lv_obj_set_pos(nb, k_nav[i].x, 199);
        lv_obj_set_size(nb, 96, 26);
        style_btn(nb, 0xFFFFFF, 0xE2E8F0, 0xE2E8F0, 6, 3);
        lv_obj_add_event_cb(nb, bottom_nav_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)k_nav[i].scr);
        if (k_nav[i].ico && k_nav[i].ico->data) {
            lv_obj_t *nimg = lv_img_create(nb);
            lv_img_set_src(nimg, k_nav[i].ico);
            lv_obj_align(nimg, LV_ALIGN_LEFT_MID, 4, 0);
            lv_obj_clear_flag(nimg, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_t *nlbl = lv_label_create(nb);
            lv_label_set_text(nlbl, k_nav[i].name);
            lv_obj_set_style_text_font(nlbl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_set_style_text_color(nlbl, lv_color_hex(0x0F172A), LV_PART_MAIN);
            lv_obj_align_to(nlbl, nimg, LV_ALIGN_OUT_RIGHT_MID, 4, 0);
            lv_obj_clear_flag(nlbl, LV_OBJ_FLAG_CLICKABLE);
        }
        nav_btns[i] = nb;
    }

    // D. Alerts Modal
    modal_alerts = lv_obj_create(glass_root);
    lv_obj_set_pos(modal_alerts, 4, 4);
    lv_obj_set_size(modal_alerts, 304, 224);
    lv_obj_set_style_bg_color(modal_alerts, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_width(modal_alerts, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(modal_alerts, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_radius(modal_alerts, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(modal_alerts, 0, LV_PART_MAIN);
    lv_obj_add_flag(modal_alerts, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(modal_alerts, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *ma_back = lv_btn_create(modal_alerts);
    lv_obj_set_pos(ma_back, 6, 5);
    lv_obj_set_size(ma_back, 28, 22);
    style_btn(ma_back, 0xFFFFFF, 0xE2E8F0, 0xCBD5E1, 5, 1);
    lv_obj_add_event_cb(ma_back, close_alerts_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ma_blbl = lv_label_create(ma_back);
    lv_label_set_text(ma_blbl, "<");
    lv_obj_set_style_text_font(ma_blbl, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(ma_blbl, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_center(ma_blbl);

    lv_obj_t *ma_hdr = lv_label_create(modal_alerts);
    lv_label_set_text(ma_hdr, "STATUS GLOVE ALERTS");
    lv_obj_set_style_text_font(ma_hdr, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(ma_hdr, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(ma_hdr, 44, 8);

    alerts_list_cont = lv_obj_create(modal_alerts);
    lv_obj_set_pos(alerts_list_cont, 4, 32);
    lv_obj_set_size(alerts_list_cont, 296, 186);
    lv_obj_set_style_bg_color(alerts_list_cont, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_border_width(alerts_list_cont, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(alerts_list_cont, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_radius(alerts_list_cont, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(alerts_list_cont, 0, LV_PART_MAIN);

    // E. Calibration Modal
    modal_calib = lv_obj_create(glass_root);
    lv_obj_set_pos(modal_calib, 4, 4);
    lv_obj_set_size(modal_calib, 304, 224);
    lv_obj_set_style_bg_color(modal_calib, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_width(modal_calib, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(modal_calib, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_radius(modal_calib, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(modal_calib, 0, LV_PART_MAIN);
    lv_obj_add_flag(modal_calib, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(modal_calib, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *mc_hdr = lv_label_create(modal_calib);
    lv_label_set_text(mc_hdr, "CALIBRATE STATUS GLOVE");
    lv_obj_set_style_text_font(mc_hdr, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(mc_hdr, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(mc_hdr, 10, 8);

    calib_lbl_stage = lv_label_create(modal_calib);
    lv_obj_set_pos(calib_lbl_stage, 12, 54);
    lv_obj_set_width(calib_lbl_stage, 280);
    lv_obj_set_style_text_font(calib_lbl_stage, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(calib_lbl_stage, lv_color_hex(0x2563EB), LV_PART_MAIN);

    calib_bar = lv_bar_create(modal_calib);
    lv_obj_set_pos(calib_bar, 12, 96);
    lv_obj_set_size(calib_bar, 280, 14);
    lv_bar_set_range(calib_bar, 0, 100);
    lv_obj_set_style_bg_color(calib_bar, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_bg_color(calib_bar, lv_color_hex(0x2563EB), LV_PART_INDICATOR);

    lv_obj_t *mc_cancel = lv_btn_create(modal_calib);
    lv_obj_set_pos(mc_cancel, 12, 180);
    lv_obj_set_size(mc_cancel, 130, 30);
    style_btn(mc_cancel, 0xE2E8F0, 0xCBD5E1, 0xCBD5E1, 6, 1);
    lv_obj_add_event_cb(mc_cancel, calib_cancel_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *mc_clbl = lv_label_create(mc_cancel);
    lv_label_set_text(mc_clbl, "CANCEL");
    lv_obj_set_style_text_font(mc_clbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(mc_clbl, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_center(mc_clbl);

    lv_obj_t *mc_next = lv_btn_create(modal_calib);
    lv_obj_set_pos(mc_next, 162, 180);
    lv_obj_set_size(mc_next, 130, 30);
    style_btn(mc_next, 0x2563EB, 0x1D4ED8, 0x1D4ED8, 6, 1);
    lv_obj_add_event_cb(mc_next, calib_next_cb, LV_EVENT_CLICKED, NULL);
    calib_lbl_next = lv_label_create(mc_next);
    lv_label_set_text(calib_lbl_next, "NEXT");
    lv_obj_set_style_text_font(calib_lbl_next, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(calib_lbl_next, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(calib_lbl_next);

    sync_status_ui();
    return scr_status;
}

void ui_status_glove_destroy() {
    status_controller_on_ui_exit();

    scr_status = NULL;
    glass_root = NULL;
    btn_apps_back = NULL;
    lbl_wifi_sym = NULL;
    dot_link = NULL;
    lbl_conn = NULL;
    lbl_batt_sym = NULL;
    lbl_batt_pct = NULL;

    card_controls = NULL;
    for (int i = 0; i < 3; i++) {
        bright_btns[i] = NULL;
        bright_lbls[i] = NULL;
        vib_btns[i] = NULL;
        vib_lbls[i] = NULL;
        nav_btns[i] = NULL;
    }
    for (int i = 0; i < 2; i++) {
        mic_btns[i] = NULL;
        mic_lbls[i] = NULL;
    }

    btn_alert_banner = NULL;
    lbl_banner_ico = NULL;
    lbl_banner_count = NULL;
    lbl_banner_title = NULL;
    lbl_banner_detail = NULL;
    btn_calibrate = NULL;

    modal_alerts = NULL;
    alerts_list_cont = NULL;
    modal_calib = NULL;
    calib_lbl_stage = NULL;
    calib_bar = NULL;
    calib_lbl_next = NULL;
}

