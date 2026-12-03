#include "ui_emergency.h"
#include "ui.h"
#include "../system/emergency_controller.h"
#include <Arduino.h>
#include <WiFi.h>
#include <cstdio>

#include "assets/arm_icon.h"
#include "assets/assistant_icon.h"
#include "assets/camera_icon.h"
#include "assets/control_glove_icon.h"
#include "assets/emergency_icon.h"
#include "assets/rover_icon.h"
#include "assets/stop_icon.h"

// -----------------------------------------------------------------------------
// LVGL Widget Pointers (all nulled in ui_emergency_destroy)
// -----------------------------------------------------------------------------
static lv_obj_t *scr_emg = NULL;
static lv_obj_t *glass_root = NULL;

// Header
static lv_obj_t *btn_apps_back = NULL;
static lv_obj_t *lbl_wifi_sym = NULL;
static lv_obj_t *dot_wifi = NULL;
static lv_obj_t *lbl_conn = NULL;

// Top E-Stop Card
static lv_obj_t *btn_estop = NULL;
static lv_obj_t *lbl_estop_hdr = NULL;
static lv_obj_t *lbl_estop_sub = NULL;

// System Status Pills (5 subsystems)
static lv_obj_t *sub_dots[5] = {NULL, NULL, NULL, NULL, NULL};
static lv_obj_t *sub_lbls[5] = {NULL, NULL, NULL, NULL, NULL};

// Action Buttons
static lv_obj_t *btn_sos = NULL;
static lv_obj_t *btn_reset = NULL;

// Bottom Navigation
static lv_obj_t *nav_btns[3] = {NULL, NULL, NULL};

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
static void apply_recolor(lv_obj_t *img, uint32_t hex_color) {
    if (!img || !lv_obj_is_valid(img)) return;
    lv_obj_set_style_img_recolor(img, lv_color_hex(hex_color), LV_PART_MAIN);
    lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, LV_PART_MAIN);
}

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

static void sync_emergency_ui() {
    if (!scr_emg || !lv_obj_is_valid(scr_emg)) return;
    const EmergencyUiState &st = emergency_controller_get_state();

    uint32_t whex = st.wifi_connected ? 0x16A34A : 0xDC2626;
    if (lbl_wifi_sym) lv_obj_set_style_text_color(lbl_wifi_sym, lv_color_hex(st.wifi_connected ? 0x2563EB : whex), LV_PART_MAIN);
    if (dot_wifi) lv_obj_set_style_bg_color(dot_wifi, lv_color_hex(whex), LV_PART_MAIN);
    if (lbl_conn) {
        lv_label_set_text(lbl_conn, st.wifi_connected ? "CONNECTED" : "OFFLINE");
        lv_obj_set_style_text_color(lbl_conn, lv_color_hex(whex), LV_PART_MAIN);
    }

    if (lbl_estop_hdr) {
        lv_label_set_text(lbl_estop_hdr, st.stop_latched ? "EMERGENCY STOP LATCHED" : "Immediately stop all motion");
    }
    if (lbl_estop_sub) {
        lv_label_set_text(lbl_estop_sub, st.status_msg[0] ? st.status_msg : "Rover, arm, camera & glove");
    }

    for (int i = 0; i < 5; i++) {
        uint32_t col = 0x64748B;
        const char *txt = "OFFLINE";
        if (st.subsys[i] == EMG_SYS_READY) {
            col = 0x16A34A;
            txt = "READY";
        } else if (st.subsys[i] == EMG_SYS_STOPPED) {
            col = 0xDC2626;
            txt = "STOPPED";
        }
        if (sub_dots[i]) lv_obj_set_style_bg_color(sub_dots[i], lv_color_hex(col), LV_PART_MAIN);
        if (sub_lbls[i]) {
            lv_label_set_text(sub_lbls[i], txt);
            lv_obj_set_style_text_color(sub_lbls[i], lv_color_hex(col), LV_PART_MAIN);
        }
    }

    if (btn_reset) {
        if (st.stop_latched || st.sos_sent) lv_obj_clear_state(btn_reset, LV_STATE_DISABLED);
        else lv_obj_add_state(btn_reset, LV_STATE_DISABLED);
    }
}

// -----------------------------------------------------------------------------
// Async Navigation & Callbacks
// -----------------------------------------------------------------------------
static void emg_async_switch_cb(void *arg) {
    ui_switch_to((ScreenId)(uintptr_t)arg);
}

static void nav_away_to(ScreenId target) {
    lv_async_call(emg_async_switch_cb, (void *)(uintptr_t)target);
}

static void apps_back_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) nav_away_to(SCREEN_APPS);
}

static void bottom_nav_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        nav_away_to((ScreenId)(uintptr_t)lv_event_get_user_data(e));
    }
}

static void estop_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        emergency_controller_trigger_stop();
        sync_emergency_ui();
    }
}

static void sos_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        emergency_controller_send_sos();
        sync_emergency_ui();
    }
}

static void reset_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        emergency_controller_reset();
        sync_emergency_ui();
    }
}

// -----------------------------------------------------------------------------
// Screen Lifecycle: Create & Destroy
// -----------------------------------------------------------------------------
lv_obj_t *ui_emergency_create() {
    emergency_controller_init(WiFi.status() == WL_CONNECTED);

    scr_emg = lv_obj_create(NULL);
    lv_obj_set_size(scr_emg, 320, 240);
    lv_obj_set_style_bg_color(scr_emg, lv_color_hex(0xEEF2F7), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_emg, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scr_emg, 0, LV_PART_MAIN);
    lv_obj_clear_flag(scr_emg, LV_OBJ_FLAG_SCROLLABLE);

    glass_root = lv_obj_create(scr_emg);
    lv_obj_set_pos(glass_root, 4, 4);
    lv_obj_set_size(glass_root, 312, 232);
    lv_obj_set_style_bg_color(glass_root, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(glass_root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(glass_root, 12, LV_PART_MAIN);
    lv_obj_set_style_border_width(glass_root, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(glass_root, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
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
    lv_label_set_text(lbl_title, "EMERGENCY");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_title, 114, 4);

    lv_obj_t *title_ul = lv_obj_create(glass_root);
    lv_obj_set_pos(title_ul, 114, 19);
    lv_obj_set_size(title_ul, 76, 2);
    lv_obj_set_style_bg_color(title_ul, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_border_width(title_ul, 0, LV_PART_MAIN);

    lbl_wifi_sym = lv_label_create(glass_root);
    lv_label_set_text(lbl_wifi_sym, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(lbl_wifi_sym, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_pos(lbl_wifi_sym, 214, 6);

    dot_wifi = lv_obj_create(glass_root);
    lv_obj_set_pos(dot_wifi, 228, 9);
    lv_obj_set_size(dot_wifi, 5, 5);
    lv_obj_set_style_radius(dot_wifi, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_wifi, 0, LV_PART_MAIN);

    lbl_conn = lv_label_create(glass_root);
    lv_obj_set_pos(lbl_conn, 236, 6);
    lv_obj_set_style_text_font(lbl_conn, &lv_font_montserrat_10, LV_PART_MAIN);

    // B. Top EMERGENCY STOP Card (y=26..72)
    lv_obj_t *card_estop = lv_obj_create(glass_root);
    lv_obj_set_pos(card_estop, 4, 26);
    lv_obj_set_size(card_estop, 304, 46);
    lv_obj_set_style_bg_color(card_estop, lv_color_hex(0xFEF2F2), LV_PART_MAIN);
    lv_obj_set_style_border_width(card_estop, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card_estop, lv_color_hex(0xFCA5A5), LV_PART_MAIN);
    lv_obj_set_style_radius(card_estop, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card_estop, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card_estop, LV_OBJ_FLAG_SCROLLABLE);

    btn_estop = lv_btn_create(card_estop);
    lv_obj_set_pos(btn_estop, 6, 5);
    lv_obj_set_size(btn_estop, 158, 36);
    style_btn(btn_estop, 0xDC2626, 0xB91C1C, 0xB91C1C, 7, 2);
    lv_obj_add_event_cb(btn_estop, estop_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *es_ico = lv_img_create(btn_estop);
    lv_img_set_src(es_ico, &stop_icon);
    apply_recolor(es_ico, 0xFFFFFF);
    lv_obj_align(es_ico, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_clear_flag(es_ico, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *es_lbl = lv_label_create(btn_estop);
    lv_label_set_text(es_lbl, "EMERGENCY STOP");
    lv_obj_set_style_text_font(es_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(es_lbl, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(es_lbl, LV_ALIGN_RIGHT_MID, -8, 0);

    lbl_estop_hdr = lv_label_create(card_estop);
    lv_obj_set_pos(lbl_estop_hdr, 170, 6);
    lv_obj_set_width(lbl_estop_hdr, 128);
    lv_label_set_long_mode(lbl_estop_hdr, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(lbl_estop_hdr, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_estop_hdr, lv_color_hex(0xDC2626), LV_PART_MAIN);

    lbl_estop_sub = lv_label_create(card_estop);
    lv_obj_set_pos(lbl_estop_sub, 170, 20);
    lv_obj_set_width(lbl_estop_sub, 128);
    lv_label_set_long_mode(lbl_estop_sub, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(lbl_estop_sub, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_estop_sub, lv_color_hex(0x334155), LV_PART_MAIN);

    // C. SYSTEM STATUS Card (y=76..152)
    lv_obj_t *card_sys = lv_obj_create(glass_root);
    lv_obj_set_pos(card_sys, 4, 76);
    lv_obj_set_size(card_sys, 304, 76);
    lv_obj_set_style_bg_color(card_sys, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_border_width(card_sys, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card_sys, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_radius(card_sys, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card_sys, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card_sys, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *lbl_sys = lv_label_create(card_sys);
    lv_label_set_text(lbl_sys, "SYSTEM STATUS");
    lv_obj_set_style_text_font(lbl_sys, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_sys, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_sys, 8, 3);

    const struct { const char *name; const lv_img_dsc_t *ico; int x; int y; } k_sub[5] = {
        {"ROVER",     &rover_icon,         6,   17},
        {"CAMERA",    &camera_icon,        6,   36},
        {"ASSISTANT", &assistant_icon,     6,   55},
        {"ARM",       &arm_icon,           156, 17},
        {"GLOVE",     &control_glove_icon, 156, 36}
    };
    for (int i = 0; i < 5; i++) {
        lv_obj_t *pill = lv_obj_create(card_sys);
        lv_obj_set_pos(pill, k_sub[i].x, k_sub[i].y);
        lv_obj_set_size(pill, 142, 17);
        lv_obj_set_style_bg_color(pill, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_border_width(pill, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(pill, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
        lv_obj_set_style_radius(pill, 4, LV_PART_MAIN);
        lv_obj_set_style_pad_all(pill, 0, LV_PART_MAIN);
        lv_obj_clear_flag(pill, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *sl = lv_label_create(pill);
        lv_label_set_text(sl, k_sub[i].name);
        lv_obj_set_style_text_font(sl, &lv_font_montserrat_8, LV_PART_MAIN);
        lv_obj_set_style_text_color(sl, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
        lv_obj_set_pos(sl, 6, 3);

        sub_dots[i] = lv_obj_create(pill);
        lv_obj_set_pos(sub_dots[i], 78, 5);
        lv_obj_set_size(sub_dots[i], 6, 6);
        lv_obj_set_style_radius(sub_dots[i], LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_border_width(sub_dots[i], 0, LV_PART_MAIN);

        sub_lbls[i] = lv_label_create(pill);
        lv_obj_set_pos(sub_lbls[i], 88, 3);
        lv_obj_set_style_text_font(sub_lbls[i], &lv_font_montserrat_8, LV_PART_MAIN);
    }

    // D. Action Row: SEND SOS + RESET EMERGENCY (y=156..194)
    btn_sos = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_sos, 4, 156);
    lv_obj_set_size(btn_sos, 149, 38);
    style_btn(btn_sos, 0xF59E0B, 0xD97706, 0xD97706, 7, 2);
    lv_obj_add_event_cb(btn_sos, sos_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *sos_ico = lv_img_create(btn_sos);
    lv_img_set_src(sos_ico, &emergency_icon);
    apply_recolor(sos_ico, 0xFFFFFF);
    lv_obj_align(sos_ico, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_clear_flag(sos_ico, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *sos_lbl = lv_label_create(btn_sos);
    lv_label_set_text(sos_lbl, "SEND SOS\nLog emergency event");
    lv_obj_set_style_text_font(sos_lbl, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(sos_lbl, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(sos_lbl, LV_ALIGN_RIGHT_MID, -6, 0);

    btn_reset = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_reset, 159, 156);
    lv_obj_set_size(btn_reset, 149, 38);
    style_btn(btn_reset, 0x2563EB, 0x1D4ED8, 0x1D4ED8, 7, 2);
    lv_obj_add_event_cb(btn_reset, reset_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rst_ico = lv_label_create(btn_reset);
    lv_label_set_text(rst_ico, LV_SYMBOL_REFRESH);
    lv_obj_set_style_text_font(rst_ico, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(rst_ico, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(rst_ico, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_t *rst_lbl = lv_label_create(btn_reset);
    lv_label_set_text(rst_lbl, "RESET EMERGENCY\nClear stop state");
    lv_obj_set_style_text_font(rst_lbl, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(rst_lbl, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(rst_lbl, LV_ALIGN_RIGHT_MID, -6, 0);

    // E. Bottom Navigation Row (y=199, 3 x 96x26 matching Rover App)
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

    sync_emergency_ui();
    return scr_emg;
}

void ui_emergency_destroy() {
    scr_emg = NULL;
    glass_root = NULL;
    btn_apps_back = NULL;
    lbl_wifi_sym = NULL;
    dot_wifi = NULL;
    lbl_conn = NULL;
    btn_estop = NULL;
    lbl_estop_hdr = NULL;
    lbl_estop_sub = NULL;
    for (int i = 0; i < 5; i++) {
        sub_dots[i] = NULL;
        sub_lbls[i] = NULL;
    }
    btn_sos = NULL;
    btn_reset = NULL;
    for (int i = 0; i < 3; i++) {
        nav_btns[i] = NULL;
    }
}

