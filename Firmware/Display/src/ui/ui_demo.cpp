#include "ui_demo.h"
#include "ui.h"
#include <Arduino.h>
#include <WiFi.h>
#include <cstdio>

// Reused Existing LVGL Icon Asset Headers
#include "assets/arm_icon.h"
#include "assets/assistant_icon.h"
#include "assets/camera_icon.h"
#include "assets/control_glove_icon.h"
#include "assets/pause_icon.h"
#include "assets/play_icon.h"
#include "assets/rover_icon.h"
#include "assets/stop_icon.h"

// -----------------------------------------------------------------------------
// LVGL Widget Pointers (all nulled in ui_demo_destroy)
// -----------------------------------------------------------------------------
static lv_obj_t *scr_demo = NULL;
static lv_obj_t *glass_root = NULL;

// Header
static lv_obj_t *btn_apps_back = NULL;
static lv_obj_t *lbl_wifi_sym = NULL;
static lv_obj_t *dot_wifi = NULL;
static lv_obj_t *lbl_conn = NULL;

// Mode Selection Grid (3x2)
static lv_obj_t *mode_btns[DEMO_MODE_COUNT] = {};
static lv_obj_t *mode_lbls[DEMO_MODE_COUNT] = {};
static lv_obj_t *mode_icons[DEMO_MODE_COUNT] = {};
static lv_obj_t *full_sys_icons[3] = {NULL, NULL, NULL};

// Description Panel
static lv_obj_t *desc_icon = NULL;
static lv_obj_t *desc_title = NULL;
static lv_obj_t *desc_body = NULL;

// Progress Panel
static lv_obj_t *prog_lbl_step = NULL;
static lv_obj_t *prog_lbl_op = NULL;
static lv_obj_t *prog_lbl_pct = NULL;
static lv_obj_t *prog_bar = NULL;

// Control Buttons
static lv_obj_t *btn_start = NULL;
static lv_obj_t *img_start = NULL;
static lv_obj_t *btn_pause = NULL;
static lv_obj_t *img_pause = NULL;
static lv_obj_t *lbl_pause = NULL;
static lv_obj_t *btn_stop = NULL;
static lv_obj_t *img_stop = NULL;

// Bottom Navigation
static lv_obj_t *nav_btns[3] = {NULL, NULL, NULL};

// Non-blocking Simulation Timer
static lv_timer_t *demo_tick_timer = NULL;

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
    lv_obj_set_style_shadow_opa(btn, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn, 0);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
}

static const lv_img_dsc_t *icon_for_mode(DemoMode m) {
    switch (m) {
        case DEMO_MODE_ROVER:     return &rover_icon;
        case DEMO_MODE_ARM:       return &arm_icon;
        case DEMO_MODE_CAMERA:    return &camera_icon;
        case DEMO_MODE_GLOVE:     return &control_glove_icon;
        case DEMO_MODE_ASSISTANT: return &assistant_icon;
        default:                  return &rover_icon;
    }
}

static void stop_demo_timer() {
    if (demo_tick_timer) {
        lv_timer_del(demo_tick_timer);
        demo_tick_timer = NULL;
    }
}

static void sync_demo_ui();

static void demo_timer_cb(lv_timer_t *t) {
    (void)t;
    if (!scr_demo || !lv_obj_is_valid(scr_demo)) {
        stop_demo_timer();
        return;
    }
    demo_controller_tick(millis());
    const DemoUiState &st = demo_controller_get_state();
    if (st.state != DEMO_STATE_INITIALIZING && st.state != DEMO_STATE_RUNNING) {
        stop_demo_timer();
    }
    sync_demo_ui();
}

static void ensure_demo_timer() {
    const DemoUiState &st = demo_controller_get_state();
    if (st.state == DEMO_STATE_INITIALIZING || st.state == DEMO_STATE_RUNNING) {
        if (!demo_tick_timer) {
            demo_tick_timer = lv_timer_create(demo_timer_cb, 100, NULL);
        }
    } else {
        stop_demo_timer();
    }
}

static void sync_demo_ui() {
    if (!scr_demo || !lv_obj_is_valid(scr_demo)) return;

    bool wifi = (WiFi.status() == WL_CONNECTED);
    demo_controller_set_wifi(wifi);
    const DemoUiState &st = demo_controller_get_state();

    // Header Wi-Fi / Mode indicator
    if (lbl_wifi_sym && lv_obj_is_valid(lbl_wifi_sym)) {
        lv_obj_set_style_text_color(lbl_wifi_sym,
            lv_color_hex(wifi ? 0x16A34A : 0x94A3B8), LV_PART_MAIN);
    }
    if (dot_wifi && lv_obj_is_valid(dot_wifi)) {
        lv_obj_set_style_bg_color(dot_wifi,
            lv_color_hex(wifi ? 0x16A34A : 0xDC2626), LV_PART_MAIN);
    }
    if (lbl_conn && lv_obj_is_valid(lbl_conn)) {
#if DEMO_UI_SIMULATION
        lv_label_set_text(lbl_conn, "SIM");
        lv_obj_set_style_text_color(lbl_conn, lv_color_hex(0x2563EB), LV_PART_MAIN);
#else
        lv_label_set_text(lbl_conn, wifi ? "WIFI OK" : "OFFLINE");
        lv_obj_set_style_text_color(lbl_conn,
            lv_color_hex(wifi ? 0x16A34A : 0xDC2626), LV_PART_MAIN);
#endif
    }

    // 3x2 Mode Cards
    bool locked = demo_controller_is_mode_locked();
    for (int i = 0; i < DEMO_MODE_COUNT; i++) {
        if (!mode_btns[i] || !lv_obj_is_valid(mode_btns[i])) continue;
        bool sel = (st.mode == (DemoMode)i);
        if (locked && !sel) lv_obj_add_state(mode_btns[i], LV_STATE_DISABLED);
        else lv_obj_clear_state(mode_btns[i], LV_STATE_DISABLED);

        lv_obj_set_style_bg_color(mode_btns[i],
            lv_color_hex(sel ? 0x2563EB : 0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_border_color(mode_btns[i],
            lv_color_hex(sel ? 0x1D4ED8 : 0xCBD5E1), LV_PART_MAIN);

        uint32_t fg = sel ? 0xFFFFFF : 0x2563EB;
        if (mode_lbls[i] && lv_obj_is_valid(mode_lbls[i])) {
            lv_obj_set_style_text_color(mode_lbls[i],
                lv_color_hex(sel ? 0xFFFFFF : 0x0F172A), LV_PART_MAIN);
        }
        if (i == DEMO_MODE_FULL_SYSTEM) {
            for (int k = 0; k < 3; k++) {
                apply_recolor(full_sys_icons[k], fg);
            }
        } else {
            apply_recolor(mode_icons[i], fg);
        }
    }

    // Description Panel
    if (desc_icon && lv_obj_is_valid(desc_icon)) {
        lv_img_set_src(desc_icon, icon_for_mode(st.mode));
        apply_recolor(desc_icon, 0x2563EB);
    }
    if (desc_title && lv_obj_is_valid(desc_title)) {
        lv_label_set_text(desc_title, demo_mode_title(st.mode));
    }
    if (desc_body && lv_obj_is_valid(desc_body)) {
        lv_label_set_text(desc_body, demo_mode_description(st.mode));
    }

    // Progress Panel
    char buf[64];
    if (prog_lbl_step && lv_obj_is_valid(prog_lbl_step)) {
        snprintf(buf, sizeof(buf), "STEP %u/%u", (unsigned)st.current_step, (unsigned)st.total_steps);
        lv_label_set_text(prog_lbl_step, buf);
    }
    if (prog_lbl_op && lv_obj_is_valid(prog_lbl_op)) {
        lv_label_set_text(prog_lbl_op, st.current_op);
        lv_obj_set_style_text_color(prog_lbl_op,
            lv_color_hex(st.state == DEMO_STATE_ERROR ? 0xDC2626 : 0x2563EB), LV_PART_MAIN);
    }
    if (prog_lbl_pct && lv_obj_is_valid(prog_lbl_pct)) {
        snprintf(buf, sizeof(buf), "%u%%", (unsigned)st.progress_pct);
        lv_label_set_text(prog_lbl_pct, buf);
    }
    if (prog_bar && lv_obj_is_valid(prog_bar)) {
        lv_bar_set_value(prog_bar, st.progress_pct, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(prog_bar,
            lv_color_hex(st.state == DEMO_STATE_ERROR ? 0xDC2626 :
                         (st.state == DEMO_STATE_COMPLETED ? 0x16A34A : 0x2563EB)),
            LV_PART_INDICATOR);
    }

    // Control Buttons
    bool can_start = st.sim_enabled &&
        (st.state == DEMO_STATE_IDLE || st.state == DEMO_STATE_STOPPED || st.state == DEMO_STATE_COMPLETED);
    bool can_pause = st.sim_enabled &&
        (st.state == DEMO_STATE_RUNNING || st.state == DEMO_STATE_PAUSED);
    bool can_stop = (st.state == DEMO_STATE_INITIALIZING ||
                     st.state == DEMO_STATE_RUNNING ||
                     st.state == DEMO_STATE_PAUSED ||
                     st.state == DEMO_STATE_ERROR);

    if (btn_start) {
        if (can_start) lv_obj_clear_state(btn_start, LV_STATE_DISABLED);
        else lv_obj_add_state(btn_start, LV_STATE_DISABLED);
    }
    if (btn_pause && lbl_pause && img_pause) {
        if (can_pause) lv_obj_clear_state(btn_pause, LV_STATE_DISABLED);
        else lv_obj_add_state(btn_pause, LV_STATE_DISABLED);

        if (st.state == DEMO_STATE_PAUSED) {
            lv_label_set_text(lbl_pause, "RESUME");
            lv_img_set_src(img_pause, &play_icon);
        } else {
            lv_label_set_text(lbl_pause, "PAUSE");
            lv_img_set_src(img_pause, &pause_icon);
        }
        apply_recolor(img_pause, 0xFFFFFF);
    }
    if (btn_stop) {
        if (can_stop) lv_obj_clear_state(btn_stop, LV_STATE_DISABLED);
        else lv_obj_add_state(btn_stop, LV_STATE_DISABLED);
    }
}

// -----------------------------------------------------------------------------
// Async Navigation & Event Callbacks
// -----------------------------------------------------------------------------
static void demo_async_switch_cb(void *arg) {
    ui_switch_to((ScreenId)(uintptr_t)arg);
}

static void nav_away_to(ScreenId target) {
    if (demo_controller_is_mode_locked()) {
        demo_controller_stop();
    }
    stop_demo_timer();
    lv_async_call(demo_async_switch_cb, (void *)(uintptr_t)target);
}

static void apps_back_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        nav_away_to(SCREEN_APPS);
    }
}

static void bottom_nav_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        ScreenId target = (ScreenId)(uintptr_t)lv_event_get_user_data(e);
        nav_away_to(target);
    }
}

static void mode_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        DemoMode m = (DemoMode)(uintptr_t)lv_event_get_user_data(e);
        if (demo_controller_select_mode(m)) {
            sync_demo_ui();
        }
    }
}

static void start_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        if (demo_controller_start(millis())) {
            ensure_demo_timer();
        }
        sync_demo_ui();
    }
}

static void pause_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const DemoUiState &st = demo_controller_get_state();
    if (st.state == DEMO_STATE_RUNNING) {
        demo_controller_pause();
    } else if (st.state == DEMO_STATE_PAUSED) {
        demo_controller_resume(millis());
    }
    ensure_demo_timer();
    sync_demo_ui();
}

static void stop_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const DemoUiState &st = demo_controller_get_state();
    if (st.state == DEMO_STATE_ERROR) {
        demo_controller_recover();
    } else {
        demo_controller_stop();
    }
    ensure_demo_timer();
    sync_demo_ui();
}

// -----------------------------------------------------------------------------
// Screen Lifecycle: Create & Destroy
// -----------------------------------------------------------------------------
lv_obj_t *ui_demo_create() {
    demo_controller_init(WiFi.status() == WL_CONNECTED);

    scr_demo = lv_obj_create(NULL);
    lv_obj_set_size(scr_demo, 320, 240);
    lv_obj_set_style_bg_color(scr_demo, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_demo, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scr_demo, 0, LV_PART_MAIN);
    lv_obj_clear_flag(scr_demo, LV_OBJ_FLAG_SCROLLABLE);

    glass_root = lv_obj_create(scr_demo);
    lv_obj_set_pos(glass_root, 4, 4);
    lv_obj_set_size(glass_root, 312, 232);
    lv_obj_set_style_bg_color(glass_root, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(glass_root, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(glass_root, 12, LV_PART_MAIN);
    lv_obj_set_style_border_width(glass_root, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(glass_root, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(glass_root, 6, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(glass_root, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(glass_root, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(glass_root, 0, LV_PART_MAIN);
    lv_obj_clear_flag(glass_root, LV_OBJ_FLAG_SCROLLABLE);

    // A. Header (y=2..24)
    btn_apps_back = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_apps_back, 4, 2);
    lv_obj_set_size(btn_apps_back, 54, 21);
    style_btn(btn_apps_back, 0xFFFFFF, 0xE2E8F0, 0xE2E8F0, 5, 2);
    lv_obj_add_event_cb(btn_apps_back, apps_back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_back = lv_label_create(btn_apps_back);
    lv_label_set_text(lbl_back, "< APPS");
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_back, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_center(lbl_back);

    lv_obj_t *lbl_title = lv_label_create(glass_root);
    lv_label_set_text(lbl_title, "DEMO");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_title, 124, 4);

    lv_obj_t *title_ul = lv_obj_create(glass_root);
    lv_obj_set_pos(title_ul, 124, 20);
    lv_obj_set_size(title_ul, 44, 2);
    lv_obj_set_style_bg_color(title_ul, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_border_width(title_ul, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(title_ul, 1, LV_PART_MAIN);

    lbl_wifi_sym = lv_label_create(glass_root);
    lv_label_set_text(lbl_wifi_sym, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(lbl_wifi_sym, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_pos(lbl_wifi_sym, 212, 6);

    dot_wifi = lv_obj_create(glass_root);
    lv_obj_set_pos(dot_wifi, 226, 9);
    lv_obj_set_size(dot_wifi, 5, 5);
    lv_obj_set_style_radius(dot_wifi, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_wifi, 0, LV_PART_MAIN);

    lbl_conn = lv_label_create(glass_root);
    lv_obj_set_pos(lbl_conn, 236, 6);
    lv_obj_set_style_text_font(lbl_conn, &lv_font_montserrat_10, LV_PART_MAIN);

    lv_obj_t *hdr_sep = lv_obj_create(glass_root);
    lv_obj_set_pos(hdr_sep, 4, 24);
    lv_obj_set_size(hdr_sep, 304, 1);
    lv_obj_set_style_bg_color(hdr_sep, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_border_width(hdr_sep, 0, LV_PART_MAIN);

    // B. Mode Selection 3x2 Grid (x=4..308, y=27..88)
    for (int i = 0; i < DEMO_MODE_COUNT; i++) {
        int col = i % 3;
        int row = i / 3;
        lv_obj_t *mb = lv_btn_create(glass_root);
        lv_obj_set_pos(mb, 4 + col * 103, 27 + row * 31);
        lv_obj_set_size(mb, 98, 29);
        style_btn(mb, 0xFFFFFF, 0xDBEAFE, 0xCBD5E1, 7, 2);
        lv_obj_add_event_cb(mb, mode_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        if (i == DEMO_MODE_FULL_SYSTEM) {
            const lv_img_dsc_t *comp[3] = {&rover_icon, &arm_icon, &camera_icon};
            for (int k = 0; k < 3; k++) {
                lv_obj_t *ci = lv_img_create(mb);
                lv_img_set_src(ci, comp[k]);
                lv_img_set_zoom(ci, 115);
                lv_obj_align(ci, LV_ALIGN_TOP_MID, (k - 1) * 16, -2);
                lv_obj_clear_flag(ci, LV_OBJ_FLAG_CLICKABLE);
                full_sys_icons[k] = ci;
            }
            mode_icons[i] = NULL;
        } else {
            lv_obj_t *mi = lv_img_create(mb);
            lv_img_set_src(mi, icon_for_mode((DemoMode)i));
            lv_img_set_zoom(mi, 128);
            lv_obj_align(mi, LV_ALIGN_TOP_MID, 0, -2);
            lv_obj_clear_flag(mi, LV_OBJ_FLAG_CLICKABLE);
            mode_icons[i] = mi;
        }

        lv_obj_t *ml = lv_label_create(mb);
        lv_label_set_text(ml, demo_mode_title((DemoMode)i));
        lv_obj_set_style_text_font(ml, &lv_font_montserrat_8, LV_PART_MAIN);
        lv_obj_align(ml, LV_ALIGN_BOTTOM_MID, 0, -2);
        lv_obj_clear_flag(ml, LV_OBJ_FLAG_CLICKABLE);

        mode_btns[i] = mb;
        mode_lbls[i] = ml;
    }

    // C. Description Panel (x=4, y=92, w=304, h=30)
    lv_obj_t *desc_card = lv_obj_create(glass_root);
    lv_obj_set_pos(desc_card, 4, 92);
    lv_obj_set_size(desc_card, 304, 30);
    lv_obj_set_style_bg_color(desc_card, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_radius(desc_card, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(desc_card, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(desc_card, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_pad_all(desc_card, 0, LV_PART_MAIN);
    lv_obj_clear_flag(desc_card, LV_OBJ_FLAG_SCROLLABLE);

    desc_icon = lv_img_create(desc_card);
    lv_img_set_src(desc_icon, &rover_icon);
    lv_img_set_zoom(desc_icon, 160);
    lv_obj_align(desc_icon, LV_ALIGN_LEFT_MID, 4, 0);

    desc_title = lv_label_create(desc_card);
    lv_obj_set_pos(desc_title, 34, 3);
    lv_obj_set_style_text_font(desc_title, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(desc_title, lv_color_hex(0x0F172A), LV_PART_MAIN);

    desc_body = lv_label_create(desc_card);
    lv_obj_set_pos(desc_body, 34, 16);
    lv_obj_set_size(desc_body, 264, 12);
    lv_obj_set_style_text_font(desc_body, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(desc_body, lv_color_hex(0x475569), LV_PART_MAIN);
    lv_label_set_long_mode(desc_body, LV_LABEL_LONG_CLIP);

    // D. Progress Panel (x=4, y=125, w=304, h=38)
    lv_obj_t *prog_card = lv_obj_create(glass_root);
    lv_obj_set_pos(prog_card, 4, 125);
    lv_obj_set_size(prog_card, 304, 38);
    lv_obj_set_style_bg_color(prog_card, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_radius(prog_card, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(prog_card, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(prog_card, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_pad_all(prog_card, 0, LV_PART_MAIN);
    lv_obj_clear_flag(prog_card, LV_OBJ_FLAG_SCROLLABLE);

    prog_lbl_step = lv_label_create(prog_card);
    lv_obj_set_pos(prog_lbl_step, 8, 4);
    lv_obj_set_style_text_font(prog_lbl_step, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(prog_lbl_step, lv_color_hex(0x0F172A), LV_PART_MAIN);

    prog_lbl_op = lv_label_create(prog_card);
    lv_obj_set_pos(prog_lbl_op, 76, 5);
    lv_obj_set_size(prog_lbl_op, 180, 12);
    lv_obj_set_style_text_font(prog_lbl_op, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_label_set_long_mode(prog_lbl_op, LV_LABEL_LONG_CLIP);

    prog_lbl_pct = lv_label_create(prog_card);
    lv_obj_set_pos(prog_lbl_pct, 260, 4);
    lv_obj_set_size(prog_lbl_pct, 36, 12);
    lv_obj_set_style_text_align(prog_lbl_pct, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_style_text_font(prog_lbl_pct, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(prog_lbl_pct, lv_color_hex(0x0F172A), LV_PART_MAIN);

    prog_bar = lv_bar_create(prog_card);
    lv_obj_set_pos(prog_bar, 8, 22);
    lv_obj_set_size(prog_bar, 288, 10);
    lv_bar_set_range(prog_bar, 0, 100);
    lv_obj_set_style_bg_color(prog_bar, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_radius(prog_bar, 5, LV_PART_MAIN);
    lv_obj_set_style_radius(prog_bar, 5, LV_PART_INDICATOR);

    // E. Control Buttons (y=166..194, h=28)
    btn_start = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_start, 4, 166);
    lv_obj_set_size(btn_start, 98, 28);
    style_btn(btn_start, 0x16A34A, 0x15803D, 0x15803D, 7, 2);
    lv_obj_add_event_cb(btn_start, start_btn_cb, LV_EVENT_CLICKED, NULL);
    img_start = lv_img_create(btn_start);
    lv_img_set_src(img_start, &play_icon);
    apply_recolor(img_start, 0xFFFFFF);
    lv_obj_align(img_start, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_clear_flag(img_start, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *ls = lv_label_create(btn_start);
    lv_label_set_text(ls, "START");
    lv_obj_set_style_text_font(ls, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(ls, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(ls, LV_ALIGN_RIGHT_MID, -10, 0);

    btn_pause = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_pause, 107, 166);
    lv_obj_set_size(btn_pause, 98, 28);
    style_btn(btn_pause, 0x2563EB, 0x1D4ED8, 0x1D4ED8, 7, 2);
    lv_obj_add_event_cb(btn_pause, pause_btn_cb, LV_EVENT_CLICKED, NULL);
    img_pause = lv_img_create(btn_pause);
    lv_img_set_src(img_pause, &pause_icon);
    apply_recolor(img_pause, 0xFFFFFF);
    lv_obj_align(img_pause, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_clear_flag(img_pause, LV_OBJ_FLAG_CLICKABLE);
    lbl_pause = lv_label_create(btn_pause);
    lv_label_set_text(lbl_pause, "PAUSE");
    lv_obj_set_style_text_font(lbl_pause, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_pause, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(lbl_pause, LV_ALIGN_RIGHT_MID, -8, 0);

    btn_stop = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_stop, 210, 166);
    lv_obj_set_size(btn_stop, 98, 28);
    style_btn(btn_stop, 0xDC2626, 0xB91C1C, 0xB91C1C, 7, 2);
    lv_obj_add_event_cb(btn_stop, stop_btn_cb, LV_EVENT_CLICKED, NULL);
    img_stop = lv_img_create(btn_stop);
    lv_img_set_src(img_stop, &stop_icon);
    apply_recolor(img_stop, 0xFFFFFF);
    lv_obj_align(img_stop, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_clear_flag(img_stop, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *lx = lv_label_create(btn_stop);
    lv_label_set_text(lx, "STOP");
    lv_obj_set_style_text_font(lx, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lx, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(lx, LV_ALIGN_RIGHT_MID, -12, 0);

    // F. Bottom Navigation Row (y=199, 3 x 96x26 matching Rover App)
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
        nav_btns[i] = nb;
    }

    sync_demo_ui();
    return scr_demo;
}

void ui_demo_destroy() {
    if (demo_controller_is_mode_locked()) {
        demo_controller_stop();
    }
    stop_demo_timer();

    scr_demo = NULL;
    glass_root = NULL;
    btn_apps_back = NULL;
    lbl_wifi_sym = NULL;
    dot_wifi = NULL;
    lbl_conn = NULL;

    for (int i = 0; i < DEMO_MODE_COUNT; i++) {
        mode_btns[i] = NULL;
        mode_lbls[i] = NULL;
        mode_icons[i] = NULL;
    }
    for (int k = 0; k < 3; k++) {
        full_sys_icons[k] = NULL;
        nav_btns[k] = NULL;
    }

    desc_icon = NULL;
    desc_title = NULL;
    desc_body = NULL;
    prog_lbl_step = NULL;
    prog_lbl_op = NULL;
    prog_lbl_pct = NULL;
    prog_bar = NULL;
    btn_start = NULL;
    img_start = NULL;
    btn_pause = NULL;
    img_pause = NULL;
    lbl_pause = NULL;
    btn_stop = NULL;
    img_stop = NULL;
}

