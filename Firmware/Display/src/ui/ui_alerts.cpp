#include "ui_alerts.h"
#include "ui.h"
#include "../system/alerts_controller.h"
#include <Arduino.h>
#include <WiFi.h>
#include <cstdio>

#include "assets/arm_icon.h"
#include "assets/camera_icon.h"
#include "assets/rover_icon.h"

// -----------------------------------------------------------------------------
// LVGL Widget Pointers (all nulled in ui_alerts_destroy)
// -----------------------------------------------------------------------------
static lv_obj_t *scr_alerts = NULL;
static lv_obj_t *glass_root = NULL;

// Header
static lv_obj_t *btn_apps_back = NULL;
static lv_obj_t *lbl_wifi_sym = NULL;
static lv_obj_t *dot_wifi = NULL;
static lv_obj_t *lbl_conn = NULL;

// Summary Cards
static lv_obj_t *lbl_act_num = NULL;
static lv_obj_t *lbl_clr_num = NULL;

// Tabs & List
static lv_obj_t *btn_tab_active = NULL;
static lv_obj_t *lbl_tab_active = NULL;
static lv_obj_t *btn_tab_history = NULL;
static lv_obj_t *lbl_tab_history = NULL;
static lv_obj_t *list_cont = NULL;

// Detail Modal
static lv_obj_t *modal_detail = NULL;
static lv_obj_t *det_title = NULL;
static lv_obj_t *det_body = NULL;
static lv_obj_t *det_meta = NULL;
static lv_obj_t *det_btn_clear = NULL;
static uint16_t selected_alert_id = 0;

// Bottom Navigation
static lv_obj_t *nav_btns[3] = {NULL, NULL, NULL};

// -----------------------------------------------------------------------------
// Helpers
// -----------------------------------------------------------------------------
static void style_btn(lv_obj_t *btn, uint32_t bg_hex, uint32_t press_hex,
                      uint32_t border_hex, int radius, int shadow_w) {
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_hex), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(press_hex), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(btn, radius, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn, lv_color_hex(border_hex), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, shadow_w, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
}

static void sync_alerts_ui();

static void row_click_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    selected_alert_id = (uint16_t)(uintptr_t)lv_event_get_user_data(e);
    const AlertsUiState &st = alerts_controller_get_state();
    for (uint8_t i = 0; i < st.total_count; i++) {
        if (st.entries[i].id == selected_alert_id) {
            if (det_title) lv_label_set_text(det_title, st.entries[i].title);
            if (det_body) lv_label_set_text(det_body, st.entries[i].detail);
            if (det_meta) {
                char mbuf[64];
                std::snprintf(mbuf, sizeof(mbuf), "Source: %s  |  %s (%s)",
                              st.entries[i].source, st.entries[i].time_str, st.entries[i].date_str);
                lv_label_set_text(det_meta, mbuf);
            }
            if (det_btn_clear) {
                if (st.entries[i].cleared) lv_obj_add_flag(det_btn_clear, LV_OBJ_FLAG_HIDDEN);
                else lv_obj_clear_flag(det_btn_clear, LV_OBJ_FLAG_HIDDEN);
            }
            if (modal_detail) lv_obj_clear_flag(modal_detail, LV_OBJ_FLAG_HIDDEN);
            return;
        }
    }
}

static void rebuild_list() {
    if (!list_cont || !lv_obj_is_valid(list_cont)) return;
    lv_obj_clean(list_cont);

    const AlertsUiState &st = alerts_controller_get_state();
    bool show_history = (st.active_tab == ALR_TAB_HISTORY);
    int y = 2;
    int shown = 0;

    for (uint8_t i = 0; i < st.total_count; i++) {
        const SystemAlertEntry &a = st.entries[i];
        if (a.cleared != show_history) continue;
        shown++;

        uint32_t bg = 0xFEF2F2, bd = 0xFCA5A5, fg = 0xDC2626;
        const char *sev_txt = "CRITICAL";
        const char *ico_sym = LV_SYMBOL_WARNING;
        if (a.cleared) {
            bg = 0xF8FAFC; bd = 0xCBD5E1; fg = 0x16A34A;
            sev_txt = "RESOLVED";
            ico_sym = LV_SYMBOL_OK;
        } else if (a.severity == ALR_SEV_WARNING) {
            bg = 0xFFFBEB; bd = 0xFCD34D; fg = 0xD97706;
            sev_txt = "WARNING";
        } else if (a.severity == ALR_SEV_INFO) {
            bg = 0xEFF6FF; bd = 0x93C5FD; fg = 0x2563EB;
            sev_txt = "INFO";
            ico_sym = LV_SYMBOL_BELL;
        }

        lv_obj_t *row = lv_btn_create(list_cont);
        lv_obj_set_pos(row, 2, y);
        lv_obj_set_size(row, 294, 38);
        style_btn(row, bg, 0xE2E8F0, bd, 6, 1);
        lv_obj_add_event_cb(row, row_click_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)a.id);

        lv_obj_t *rico = lv_label_create(row);
        lv_label_set_text(rico, ico_sym);
        lv_obj_set_style_text_font(rico, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_text_color(rico, lv_color_hex(fg), LV_PART_MAIN);
        lv_obj_set_pos(rico, 14, 4);

        lv_obj_t *rsev = lv_label_create(row);
        lv_label_set_text(rsev, sev_txt);
        lv_obj_set_style_text_font(rsev, &lv_font_montserrat_8, LV_PART_MAIN);
        lv_obj_set_style_text_color(rsev, lv_color_hex(fg), LV_PART_MAIN);
        lv_obj_set_pos(rsev, 4, 22);

        lv_obj_t *rt = lv_label_create(row);
        lv_label_set_text(rt, a.title);
        lv_obj_set_style_text_font(rt, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(rt, lv_color_hex(fg), LV_PART_MAIN);
        lv_obj_set_pos(rt, 50, 3);
        lv_obj_set_width(rt, 168);
        lv_label_set_long_mode(rt, LV_LABEL_LONG_CLIP);

        lv_obj_t *rd = lv_label_create(row);
        char sbuf[72];
        std::snprintf(sbuf, sizeof(sbuf), "%s (%s)", a.detail, a.source);
        lv_label_set_text(rd, sbuf);
        lv_obj_set_style_text_font(rd, &lv_font_montserrat_8, LV_PART_MAIN);
        lv_obj_set_style_text_color(rd, lv_color_hex(0x334155), LV_PART_MAIN);
        lv_obj_set_pos(rd, 50, 19);
        lv_obj_set_width(rd, 168);
        lv_label_set_long_mode(rd, LV_LABEL_LONG_CLIP);

        lv_obj_t *rtm = lv_label_create(row);
        lv_label_set_text(rtm, a.time_str);
        lv_obj_set_style_text_font(rtm, &lv_font_montserrat_8, LV_PART_MAIN);
        lv_obj_set_style_text_color(rtm, lv_color_hex(0x475569), LV_PART_MAIN);
        lv_obj_set_pos(rtm, 224, 6);

        lv_obj_t *rdt = lv_label_create(row);
        lv_label_set_text(rdt, a.date_str);
        lv_obj_set_style_text_font(rdt, &lv_font_montserrat_8, LV_PART_MAIN);
        lv_obj_set_style_text_color(rdt, lv_color_hex(0x64748B), LV_PART_MAIN);
        lv_obj_set_pos(rdt, 224, 20);

        lv_obj_t *rch = lv_label_create(row);
        lv_label_set_text(rch, LV_SYMBOL_RIGHT);
        lv_obj_set_style_text_font(rch, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(rch, lv_color_hex(0x475569), LV_PART_MAIN);
        lv_obj_align(rch, LV_ALIGN_RIGHT_MID, -5, 0);

        y += 41;
    }

    if (shown == 0) {
        lv_obj_t *empty = lv_label_create(list_cont);
        lv_label_set_text(empty, show_history ? "No cleared alert history." : "No active system alerts.");
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_text_color(empty, lv_color_hex(0x64748B), LV_PART_MAIN);
        lv_obj_set_pos(empty, 16, 36);
    }
}

static void sync_alerts_ui() {
    if (!scr_alerts || !lv_obj_is_valid(scr_alerts)) return;
    const AlertsUiState &st = alerts_controller_get_state();

    uint32_t whex = st.wifi_connected ? 0x16A34A : 0xDC2626;
    if (lbl_wifi_sym) lv_obj_set_style_text_color(lbl_wifi_sym, lv_color_hex(st.wifi_connected ? 0x2563EB : whex), LV_PART_MAIN);
    if (dot_wifi) lv_obj_set_style_bg_color(dot_wifi, lv_color_hex(whex), LV_PART_MAIN);
    if (lbl_conn) {
        lv_label_set_text(lbl_conn, st.wifi_connected ? "CONNECTED" : "OFFLINE");
        lv_obj_set_style_text_color(lbl_conn, lv_color_hex(whex), LV_PART_MAIN);
    }

    if (lbl_act_num) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "%u", (unsigned)st.active_count);
        lv_label_set_text(lbl_act_num, buf);
    }
    if (lbl_clr_num) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "%u", (unsigned)st.cleared_count);
        lv_label_set_text(lbl_clr_num, buf);
    }

    bool act_sel = (st.active_tab == ALR_TAB_ACTIVE);
    if (btn_tab_active && lbl_tab_active) {
        lv_obj_set_style_bg_color(btn_tab_active, lv_color_hex(act_sel ? 0x2563EB : 0xF1F5F9), LV_PART_MAIN);
        lv_obj_set_style_border_color(btn_tab_active, lv_color_hex(act_sel ? 0x1D4ED8 : 0xCBD5E1), LV_PART_MAIN);
        lv_obj_set_style_text_color(lbl_tab_active, lv_color_hex(act_sel ? 0xFFFFFF : 0x1E3A8A), LV_PART_MAIN);
    }
    if (btn_tab_history && lbl_tab_history) {
        lv_obj_set_style_bg_color(btn_tab_history, lv_color_hex(!act_sel ? 0x2563EB : 0xF1F5F9), LV_PART_MAIN);
        lv_obj_set_style_border_color(btn_tab_history, lv_color_hex(!act_sel ? 0x1D4ED8 : 0xCBD5E1), LV_PART_MAIN);
        lv_obj_set_style_text_color(lbl_tab_history, lv_color_hex(!act_sel ? 0xFFFFFF : 0x1E3A8A), LV_PART_MAIN);
    }

    rebuild_list();
}

// -----------------------------------------------------------------------------
// Async Navigation & Callbacks
// -----------------------------------------------------------------------------
static void alerts_async_switch_cb(void *arg) {
    ui_switch_to((ScreenId)(uintptr_t)arg);
}

static void nav_away_to(ScreenId target) {
    lv_async_call(alerts_async_switch_cb, (void *)(uintptr_t)target);
}

static void apps_back_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) nav_away_to(SCREEN_APPS);
}

static void bottom_nav_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        nav_away_to((ScreenId)(uintptr_t)lv_event_get_user_data(e));
    }
}

static void tab_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        alerts_controller_set_tab((AlertTab)(uintptr_t)lv_event_get_user_data(e));
        sync_alerts_ui();
    }
}

static void det_close_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED && modal_detail) {
        lv_obj_add_flag(modal_detail, LV_OBJ_FLAG_HIDDEN);
    }
}

static void det_clear_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    alerts_controller_clear_alert(selected_alert_id);
    if (modal_detail) lv_obj_add_flag(modal_detail, LV_OBJ_FLAG_HIDDEN);
    sync_alerts_ui();
}

// -----------------------------------------------------------------------------
// Screen Lifecycle: Create & Destroy
// -----------------------------------------------------------------------------
lv_obj_t *ui_alerts_create() {
    alerts_controller_init(WiFi.status() == WL_CONNECTED);

    scr_alerts = lv_obj_create(NULL);
    lv_obj_set_size(scr_alerts, 320, 240);
    lv_obj_set_style_bg_color(scr_alerts, lv_color_hex(0xEEF2F7), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_alerts, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scr_alerts, 0, LV_PART_MAIN);
    lv_obj_clear_flag(scr_alerts, LV_OBJ_FLAG_SCROLLABLE);

    glass_root = lv_obj_create(scr_alerts);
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
    lv_label_set_text(lbl_title, "ALERTS");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x1E3A8A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_title, 128, 4);

    lv_obj_t *title_ul = lv_obj_create(glass_root);
    lv_obj_set_pos(title_ul, 128, 19);
    lv_obj_set_size(title_ul, 48, 2);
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

    // B. Summary Cards (y=26..56)
    lv_obj_t *card_act = lv_obj_create(glass_root);
    lv_obj_set_pos(card_act, 4, 26);
    lv_obj_set_size(card_act, 149, 30);
    lv_obj_set_style_bg_color(card_act, lv_color_hex(0xFEF2F2), LV_PART_MAIN);
    lv_obj_set_style_border_width(card_act, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card_act, lv_color_hex(0xFCA5A5), LV_PART_MAIN);
    lv_obj_set_style_radius(card_act, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card_act, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card_act, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *a_ico = lv_label_create(card_act);
    lv_label_set_text(a_ico, LV_SYMBOL_WARNING);
    lv_obj_set_style_text_font(a_ico, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(a_ico, lv_color_hex(0xDC2626), LV_PART_MAIN);
    lv_obj_set_pos(a_ico, 8, 7);

    lbl_act_num = lv_label_create(card_act);
    lv_obj_set_style_text_font(lbl_act_num, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_act_num, lv_color_hex(0xDC2626), LV_PART_MAIN);
    lv_obj_set_pos(lbl_act_num, 28, 6);

    lv_obj_t *a_txt = lv_label_create(card_act);
    lv_label_set_text(a_txt, "ACTIVE ALERTS\nRequire attention");
    lv_obj_set_style_text_font(a_txt, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(a_txt, lv_color_hex(0xB91C1C), LV_PART_MAIN);
    lv_obj_set_pos(a_txt, 50, 4);

    lv_obj_t *card_clr = lv_obj_create(glass_root);
    lv_obj_set_pos(card_clr, 159, 26);
    lv_obj_set_size(card_clr, 149, 30);
    lv_obj_set_style_bg_color(card_clr, lv_color_hex(0xF0FDF4), LV_PART_MAIN);
    lv_obj_set_style_border_width(card_clr, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card_clr, lv_color_hex(0x86EFAC), LV_PART_MAIN);
    lv_obj_set_style_radius(card_clr, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card_clr, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card_clr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *c_ico = lv_label_create(card_clr);
    lv_label_set_text(c_ico, LV_SYMBOL_OK);
    lv_obj_set_style_text_font(c_ico, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(c_ico, lv_color_hex(0x16A34A), LV_PART_MAIN);
    lv_obj_set_pos(c_ico, 8, 7);

    lbl_clr_num = lv_label_create(card_clr);
    lv_obj_set_style_text_font(lbl_clr_num, &lv_font_montserrat_16, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_clr_num, lv_color_hex(0x16A34A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_clr_num, 28, 6);

    lv_obj_t *c_txt = lv_label_create(card_clr);
    lv_label_set_text(c_txt, "CLEARED ALERTS\nRecently resolved");
    lv_obj_set_style_text_font(c_txt, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(c_txt, lv_color_hex(0x15803D), LV_PART_MAIN);
    lv_obj_set_pos(c_txt, 50, 4);

    // C. Tab Bar (y=59..81)
    btn_tab_active = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_tab_active, 4, 59);
    lv_obj_set_size(btn_tab_active, 149, 22);
    style_btn(btn_tab_active, 0x2563EB, 0x1D4ED8, 0x1D4ED8, 6, 1);
    lv_obj_add_event_cb(btn_tab_active, tab_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)ALR_TAB_ACTIVE);
    lbl_tab_active = lv_label_create(btn_tab_active);
    lv_label_set_text(lbl_tab_active, LV_SYMBOL_BELL "  ACTIVE ALERTS");
    lv_obj_set_style_text_font(lbl_tab_active, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_center(lbl_tab_active);

    btn_tab_history = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_tab_history, 159, 59);
    lv_obj_set_size(btn_tab_history, 149, 22);
    style_btn(btn_tab_history, 0xF1F5F9, 0xDBEAFE, 0xCBD5E1, 6, 1);
    lv_obj_add_event_cb(btn_tab_history, tab_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)ALR_TAB_HISTORY);
    lbl_tab_history = lv_label_create(btn_tab_history);
    lv_label_set_text(lbl_tab_history, LV_SYMBOL_LIST "  HISTORY");
    lv_obj_set_style_text_font(lbl_tab_history, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_center(lbl_tab_history);

    // D. Scrollable Alert List (y=84..195)
    list_cont = lv_obj_create(glass_root);
    lv_obj_set_pos(list_cont, 4, 84);
    lv_obj_set_size(list_cont, 304, 110);
    lv_obj_set_style_bg_color(list_cont, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_border_width(list_cont, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(list_cont, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_radius(list_cont, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(list_cont, 2, LV_PART_MAIN);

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

    // F. Alert Detail / Resolve Modal
    modal_detail = lv_obj_create(glass_root);
    lv_obj_set_pos(modal_detail, 12, 28);
    lv_obj_set_size(modal_detail, 288, 168);
    lv_obj_set_style_bg_color(modal_detail, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_width(modal_detail, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(modal_detail, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_radius(modal_detail, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(modal_detail, 0, LV_PART_MAIN);
    lv_obj_add_flag(modal_detail, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(modal_detail, LV_OBJ_FLAG_SCROLLABLE);

    det_title = lv_label_create(modal_detail);
    lv_obj_set_pos(det_title, 12, 12);
    lv_obj_set_width(det_title, 264);
    lv_obj_set_style_text_font(det_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(det_title, lv_color_hex(0x0F172A), LV_PART_MAIN);

    det_body = lv_label_create(modal_detail);
    lv_obj_set_pos(det_body, 12, 40);
    lv_obj_set_width(det_body, 264);
    lv_label_set_long_mode(det_body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(det_body, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(det_body, lv_color_hex(0x334155), LV_PART_MAIN);

    det_meta = lv_label_create(modal_detail);
    lv_obj_set_pos(det_meta, 12, 82);
    lv_obj_set_width(det_meta, 264);
    lv_obj_set_style_text_font(det_meta, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(det_meta, lv_color_hex(0x64748B), LV_PART_MAIN);

    lv_obj_t *db_close = lv_btn_create(modal_detail);
    lv_obj_set_pos(db_close, 12, 126);
    lv_obj_set_size(db_close, 124, 30);
    style_btn(db_close, 0xE2E8F0, 0xCBD5E1, 0xCBD5E1, 6, 1);
    lv_obj_add_event_cb(db_close, det_close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *dbl = lv_label_create(db_close);
    lv_label_set_text(dbl, "CLOSE");
    lv_obj_set_style_text_font(dbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(dbl, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_center(dbl);

    det_btn_clear = lv_btn_create(modal_detail);
    lv_obj_set_pos(det_btn_clear, 152, 126);
    lv_obj_set_size(det_btn_clear, 124, 30);
    style_btn(det_btn_clear, 0x16A34A, 0x15803D, 0x15803D, 6, 1);
    lv_obj_add_event_cb(det_btn_clear, det_clear_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *dcl = lv_label_create(det_btn_clear);
    lv_label_set_text(dcl, "CLEAR ALERT");
    lv_obj_set_style_text_font(dcl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(dcl, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(dcl);

    sync_alerts_ui();
    return scr_alerts;
}

void ui_alerts_destroy() {
    scr_alerts = NULL;
    glass_root = NULL;
    btn_apps_back = NULL;
    lbl_wifi_sym = NULL;
    dot_wifi = NULL;
    lbl_conn = NULL;
    lbl_act_num = NULL;
    lbl_clr_num = NULL;
    btn_tab_active = NULL;
    lbl_tab_active = NULL;
    btn_tab_history = NULL;
    lbl_tab_history = NULL;
    list_cont = NULL;
    modal_detail = NULL;
    det_title = NULL;
    det_body = NULL;
    det_meta = NULL;
    det_btn_clear = NULL;
    for (int i = 0; i < 3; i++) {
        nav_btns[i] = NULL;
    }
}

