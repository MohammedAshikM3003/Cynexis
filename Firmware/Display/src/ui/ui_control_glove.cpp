#include "ui_control_glove.h"
#include "ui.h"
#include "../system/glove_controller.h"
#include <Arduino.h>
#include <WiFi.h>
#include <cstdio>
#include <cstring>

// Reused Existing LVGL Icon Asset Headers (zero new PNGs)
#include "assets/alerts_icon.h"
#include "assets/arm_icon.h"
#include "assets/arrow_backward_icon.h"
#include "assets/arrow_forward_icon.h"
#include "assets/arrow_left_icon.h"
#include "assets/arrow_right_icon.h"
#include "assets/calibration_icon.h"
#include "assets/camera_icon.h"
#include "assets/control_glove_icon.h"
#include "assets/emergency_icon.h"
#include "assets/gesture_black_icon.h"
#include "assets/pause_icon.h"
#include "assets/play_icon.h"
#include "assets/rover_icon.h"
#include "assets/stop_icon.h"

// -----------------------------------------------------------------------------
// LVGL Widget Pointers (all nulled in ui_control_glove_destroy)
// -----------------------------------------------------------------------------
static lv_obj_t *scr_glove = NULL;
static lv_obj_t *glass_root = NULL;

// Header
static lv_obj_t *btn_apps_back = NULL;
static lv_obj_t *lbl_wifi_sym = NULL;
static lv_obj_t *dot_link = NULL;
static lv_obj_t *lbl_conn = NULL;
static lv_obj_t *lbl_batt_sym = NULL;
static lv_obj_t *lbl_batt_pct = NULL;

// Status & Target Row
static lv_obj_t *badge_state = NULL;
static lv_obj_t *lbl_state = NULL;
static lv_obj_t *btn_target_rover = NULL;
static lv_obj_t *lbl_target_rover = NULL;
static lv_obj_t *btn_target_arm = NULL;
static lv_obj_t *lbl_target_arm = NULL;

// Gesture & Telemetry Card
static lv_obj_t *card_telemetry = NULL;
static lv_obj_t *img_gesture = NULL;
static lv_obj_t *lbl_gesture = NULL;
static lv_obj_t *lbl_status_msg = NULL;
static lv_obj_t *lbl_safety_hint = NULL;
static lv_obj_t *lbl_calib_badge = NULL;

// Control Buttons
static lv_obj_t *btn_activate = NULL;
static lv_obj_t *img_activate = NULL;
static lv_obj_t *lbl_activate = NULL;
static lv_obj_t *btn_stop = NULL;
static lv_obj_t *img_stop = NULL;
static lv_obj_t *lbl_stop = NULL;
static lv_obj_t *btn_calibrate = NULL;
static lv_obj_t *btn_alerts = NULL;
static lv_obj_t *lbl_alerts_btn = NULL;

// Bottom Navigation
static lv_obj_t *nav_btns[3] = {NULL, NULL, NULL};

// Modals
static lv_obj_t *modal_alerts = NULL;
static lv_obj_t *alerts_list_cont = NULL;
static lv_obj_t *modal_calib = NULL;
static lv_obj_t *calib_lbl_stage = NULL;
static lv_obj_t *calib_lbl_hint = NULL;
static lv_obj_t *calib_bar = NULL;
static lv_obj_t *calib_btn_next = NULL;
static lv_obj_t *calib_lbl_next = NULL;

// Non-blocking Timer
static lv_timer_t *glove_tick_timer = NULL;
static uint32_t last_sim_step_ms = 0;

// -----------------------------------------------------------------------------
// Styling Helpers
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
    lv_obj_set_style_shadow_opa(btn, (lv_opa_t)24, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
}

static uint32_t state_color_hex(GloveState s) {
    switch (s) {
        case GLV_ACTIVE:       return 0x16A34A;
        case GLV_READY:        return 0x2563EB;
        case GLV_PAUSED:       return 0xD97706;
        case GLV_CALIBRATING:  return 0x7C3AED;
        case GLV_STOP_LATCHED: return 0xDC2626;
        case GLV_FAULT:        return 0xB91C1C;
        case GLV_OFFLINE:
        default:               return 0x64748B;
    }
}

static const lv_img_dsc_t *gesture_icon_for(const GloveUiState &st) {
    if (st.state == GLV_STOP_LATCHED || st.state == GLV_FAULT || st.gesture_raw == GLV_GEST_EMERGENCY_STOP) {
        return &emergency_icon;
    }
    if (st.target == GLV_TARGET_ROVER) {
        switch (st.rover_dir) {
            case GLV_DIR_FORWARD: return &arrow_forward_icon;
            case GLV_DIR_REVERSE: return &arrow_backward_icon;
            case GLV_DIR_LEFT:    return &arrow_left_icon;
            case GLV_DIR_RIGHT:   return &arrow_right_icon;
            default:              return &gesture_black_icon;
        }
    }
    if (st.gesture_raw == GLV_GEST_FIST) return &stop_icon;
    return &gesture_black_icon;
}

// -----------------------------------------------------------------------------
// Forward Declarations & Sync
// -----------------------------------------------------------------------------
static void sync_glove_ui();
static void rebuild_alerts_list();

static void glove_timer_cb(lv_timer_t *t) {
    (void)t;
    uint32_t now = millis();
    glove_controller_tick(now);

#if GLOVE_UI_SIMULATION
    const GloveUiState &st = glove_controller_get_state();
    if (st.state == GLV_ACTIVE && (now - last_sim_step_ms) >= 1500U) {
        last_sim_step_ms = now;
        glove_controller_step_sim_fixture(now);
    }
#endif

    sync_glove_ui();
}

static void ensure_glove_timer() {
    if (!glove_tick_timer) {
        glove_tick_timer = lv_timer_create(glove_timer_cb, 250, NULL);
    }
}

static void stop_glove_timer() {
    if (glove_tick_timer) {
        lv_timer_del(glove_tick_timer);
        glove_tick_timer = NULL;
    }
}

static void sync_glove_ui() {
    if (!scr_glove || !lv_obj_is_valid(scr_glove)) return;
    const GloveUiState &st = glove_controller_get_state();

    // 1. Header connectivity & battery
    bool link_ok = st.glove_connected;
    uint32_t link_hex = link_ok ? 0x16A34A : (st.wifi_connected ? 0xD97706 : 0xDC2626);
    if (lbl_wifi_sym) lv_obj_set_style_text_color(lbl_wifi_sym, lv_color_hex(link_hex), LV_PART_MAIN);
    if (dot_link) lv_obj_set_style_bg_color(dot_link, lv_color_hex(link_hex), LV_PART_MAIN);
    if (lbl_conn) {
        if (st.sim_enabled) {
            lv_label_set_text(lbl_conn, link_ok ? "SIM LINK" : "SIM LOST");
        } else {
            lv_label_set_text(lbl_conn, link_ok ? "GLOVE OK" : "OFFLINE");
        }
        lv_obj_set_style_text_color(lbl_conn, lv_color_hex(link_hex), LV_PART_MAIN);
    }

    if (lbl_batt_sym && lbl_batt_pct) {
        if (st.battery_pct < 0) {
            lv_label_set_text(lbl_batt_sym, LV_SYMBOL_BATTERY_EMPTY);
            lv_label_set_text(lbl_batt_pct, "--%");
            lv_obj_set_style_text_color(lbl_batt_sym, lv_color_hex(0x64748B), LV_PART_MAIN);
            lv_obj_set_style_text_color(lbl_batt_pct, lv_color_hex(0x64748B), LV_PART_MAIN);
        } else {
            const char *bsym = LV_SYMBOL_BATTERY_FULL;
            uint32_t bhex = 0x16A34A;
            if (st.battery_pct <= 15) {
                bsym = LV_SYMBOL_BATTERY_EMPTY;
                bhex = 0xDC2626;
            } else if (st.battery_pct <= 35) {
                bsym = LV_SYMBOL_BATTERY_1;
                bhex = 0xD97706;
            } else if (st.battery_pct <= 70) {
                bsym = LV_SYMBOL_BATTERY_2;
                bhex = 0x2563EB;
            }
            char bbuf[8];
            std::snprintf(bbuf, sizeof(bbuf), "%d%%", (int)st.battery_pct);
            lv_label_set_text(lbl_batt_sym, bsym);
            lv_label_set_text(lbl_batt_pct, bbuf);
            lv_obj_set_style_text_color(lbl_batt_sym, lv_color_hex(bhex), LV_PART_MAIN);
            lv_obj_set_style_text_color(lbl_batt_pct, lv_color_hex(bhex), LV_PART_MAIN);
        }
    }

    // 2. State badge & Target pills
    if (badge_state && lbl_state) {
        uint32_t sc = state_color_hex(st.state);
        lv_obj_set_style_bg_color(badge_state, lv_color_hex(sc), LV_PART_MAIN);
        lv_label_set_text(lbl_state, glove_state_name(st.state));
    }

    bool target_locked = (st.state == GLV_CALIBRATING || st.state == GLV_STOP_LATCHED || st.state == GLV_FAULT);
    if (btn_target_rover && lbl_target_rover) {
        bool sel = (st.target == GLV_TARGET_ROVER);
        lv_obj_set_style_bg_color(btn_target_rover, lv_color_hex(sel ? 0x2563EB : 0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_border_color(btn_target_rover, lv_color_hex(sel ? 0x1D4ED8 : 0xCBD5E1), LV_PART_MAIN);
        lv_obj_set_style_text_color(lbl_target_rover, lv_color_hex(sel ? 0xFFFFFF : 0x0F172A), LV_PART_MAIN);
        if (target_locked) lv_obj_add_state(btn_target_rover, LV_STATE_DISABLED);
        else lv_obj_clear_state(btn_target_rover, LV_STATE_DISABLED);
    }
    if (btn_target_arm && lbl_target_arm) {
        bool sel = (st.target == GLV_TARGET_ARM);
        lv_obj_set_style_bg_color(btn_target_arm, lv_color_hex(sel ? 0x2563EB : 0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_border_color(btn_target_arm, lv_color_hex(sel ? 0x1D4ED8 : 0xCBD5E1), LV_PART_MAIN);
        lv_obj_set_style_text_color(lbl_target_arm, lv_color_hex(sel ? 0xFFFFFF : 0x0F172A), LV_PART_MAIN);
        if (target_locked) lv_obj_add_state(btn_target_arm, LV_STATE_DISABLED);
        else lv_obj_clear_state(btn_target_arm, LV_STATE_DISABLED);
    }

    // 3. Gesture & Telemetry Card
    if (img_gesture) {
        lv_img_set_src(img_gesture, gesture_icon_for(st));
        uint32_t ic = (st.state == GLV_STOP_LATCHED || st.state == GLV_FAULT)
                          ? 0xDC2626
                          : (st.state == GLV_ACTIVE ? 0x2563EB : 0x334155);
        apply_recolor(img_gesture, ic);
    }
    if (lbl_gesture) {
        lv_label_set_text(lbl_gesture, glove_gesture_name(st.gesture_raw, st.rover_dir, st.target));
    }
    if (lbl_status_msg) {
        lv_label_set_text(lbl_status_msg, st.status_msg[0] ? st.status_msg : "Idle");
    }
    if (lbl_calib_badge) {
        lv_label_set_text(lbl_calib_badge, st.calibrated ? "CAL:OK" : "CAL:REQ");
        lv_obj_set_style_text_color(lbl_calib_badge,
                                    lv_color_hex(st.calibrated ? 0x16A34A : 0xD97706),
                                    LV_PART_MAIN);
    }
    if (lbl_safety_hint) {
        if (st.stop_latched) {
            lv_label_set_text(lbl_safety_hint, "SW STOP LATCHED - RECOVER TO RESUME");
            lv_obj_set_style_text_color(lbl_safety_hint, lv_color_hex(0xDC2626), LV_PART_MAIN);
        } else if (st.state == GLV_FAULT) {
            lv_label_set_text(lbl_safety_hint, st.status_msg[0] ? st.status_msg : "HARDWARE FAULT");
            lv_obj_set_style_text_color(lbl_safety_hint, lv_color_hex(0xB91C1C), LV_PART_MAIN);
        } else if (st.neutral_required || !st.neutral_satisfied) {
            lv_label_set_text(lbl_safety_hint,
                              st.target == GLV_TARGET_ARM ? "SET NEUTRAL POSE (NO CMD) TO UNLOCK"
                                                          : "HOLD NEUTRAL TO ACTIVATE");
            lv_obj_set_style_text_color(lbl_safety_hint, lv_color_hex(0xD97706), LV_PART_MAIN);
        } else {
            lv_label_set_text(lbl_safety_hint, st.sim_enabled ? "SIMULATION TELEMETRY READY" : "LIVE TELEMETRY");
            lv_obj_set_style_text_color(lbl_safety_hint, lv_color_hex(0x475569), LV_PART_MAIN);
        }
    }

    // 4. Control Buttons
    if (btn_activate && lbl_activate && img_activate) {
        bool can_act = (st.state == GLV_READY || st.state == GLV_ACTIVE || st.state == GLV_PAUSED);
        if (can_act) lv_obj_clear_state(btn_activate, LV_STATE_DISABLED);
        else lv_obj_add_state(btn_activate, LV_STATE_DISABLED);

        if (st.state == GLV_ACTIVE) {
            lv_label_set_text(lbl_activate, "PAUSE");
            lv_img_set_src(img_activate, &pause_icon);
            lv_obj_set_style_bg_color(btn_activate, lv_color_hex(0x2563EB), LV_PART_MAIN);
        } else if (st.state == GLV_PAUSED) {
            lv_label_set_text(lbl_activate, "RESUME");
            lv_img_set_src(img_activate, &play_icon);
            lv_obj_set_style_bg_color(btn_activate, lv_color_hex(0x16A34A), LV_PART_MAIN);
        } else {
            lv_label_set_text(lbl_activate, "ACTIVATE");
            lv_img_set_src(img_activate, &play_icon);
            lv_obj_set_style_bg_color(btn_activate, lv_color_hex(0x16A34A), LV_PART_MAIN);
        }
        apply_recolor(img_activate, 0xFFFFFF);
    }

    if (btn_stop && lbl_stop && img_stop) {
        if (st.stop_latched) {
            lv_label_set_text(lbl_stop, "RECOVER");
            lv_obj_set_style_bg_color(btn_stop, lv_color_hex(0xD97706), LV_PART_MAIN);
        } else {
            lv_label_set_text(lbl_stop, "SW STOP");
            lv_obj_set_style_bg_color(btn_stop, lv_color_hex(0xDC2626), LV_PART_MAIN);
        }
        apply_recolor(img_stop, 0xFFFFFF);
    }

    if (btn_calibrate) {
        bool can_cal = (st.state != GLV_STOP_LATCHED && st.state != GLV_FAULT && st.glove_connected);
        if (can_cal) lv_obj_clear_state(btn_calibrate, LV_STATE_DISABLED);
        else lv_obj_add_state(btn_calibrate, LV_STATE_DISABLED);
    }

    if (btn_alerts && lbl_alerts_btn) {
        char abuf[24];
        std::snprintf(abuf, sizeof(abuf), "ALERTS (%u)", (unsigned)st.alert_count);
        lv_label_set_text(lbl_alerts_btn, abuf);
        bool has_crit = false;
        for (uint8_t i = 0; i < st.alert_count; i++) {
            if (st.alerts[i].severity == GLV_SEV_CRITICAL && !st.alerts[i].acknowledged) {
                has_crit = true;
                break;
            }
        }
        lv_obj_set_style_border_color(btn_alerts, lv_color_hex(has_crit ? 0xDC2626 : 0xCBD5E1), LV_PART_MAIN);
    }

    // 5. Calibration Modal Sync
    if (modal_calib && !lv_obj_has_flag(modal_calib, LV_OBJ_FLAG_HIDDEN)) {
        if (calib_lbl_stage) {
            lv_label_set_text(calib_lbl_stage, glove_calib_stage_text(st.calib_stage));
        }
        if (calib_bar) {
            lv_bar_set_value(calib_bar, st.calib_pct, LV_ANIM_OFF);
        }
        if (calib_lbl_hint) {
            if (st.calib_stage == GLV_CAL_FAILED) {
                lv_label_set_text(calib_lbl_hint, st.status_msg[0] ? st.status_msg : "Calibration failed");
                lv_obj_set_style_text_color(calib_lbl_hint, lv_color_hex(0xDC2626), LV_PART_MAIN);
            } else if (st.calib_stage == GLV_CAL_DONE) {
                lv_label_set_text(calib_lbl_hint, "Baseline saved. Tap DONE to exit.");
                lv_obj_set_style_text_color(calib_lbl_hint, lv_color_hex(0x16A34A), LV_PART_MAIN);
            } else {
                lv_label_set_text(calib_lbl_hint, "Follow prompt and hold steady, then tap NEXT.");
                lv_obj_set_style_text_color(calib_lbl_hint, lv_color_hex(0x475569), LV_PART_MAIN);
            }
        }
        if (calib_lbl_next) {
            lv_label_set_text(calib_lbl_next, st.calib_stage == GLV_CAL_DONE ? "DONE" : "NEXT");
        }
    }

    // 6. Alerts Modal Sync
    if (modal_alerts && !lv_obj_has_flag(modal_alerts, LV_OBJ_FLAG_HIDDEN)) {
        rebuild_alerts_list();
    }
}

// -----------------------------------------------------------------------------
// Modal Helpers
// -----------------------------------------------------------------------------
static void ack_alert_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    GloveAlertType t = (GloveAlertType)(uintptr_t)lv_event_get_user_data(e);
    glove_controller_acknowledge_alert(t);
    sync_glove_ui();
}

static void rebuild_alerts_list() {
    if (!alerts_list_cont || !lv_obj_is_valid(alerts_list_cont)) return;
    lv_obj_clean(alerts_list_cont);

    const GloveUiState &st = glove_controller_get_state();
    if (st.alert_count == 0) {
        lv_obj_t *empty = lv_label_create(alerts_list_cont);
        lv_label_set_text(empty, "No active Control Glove alerts.");
        lv_obj_set_style_text_font(empty, &lv_font_montserrat_12, LV_PART_MAIN);
        lv_obj_set_style_text_color(empty, lv_color_hex(0x64748B), LV_PART_MAIN);
        lv_obj_set_pos(empty, 8, 12);
        return;
    }

    int y = 4;
    for (uint8_t i = 0; i < st.alert_count; i++) {
        const GloveAlert &a = st.alerts[i];
        lv_obj_t *row = lv_obj_create(alerts_list_cont);
        lv_obj_set_pos(row, 4, y);
        lv_obj_set_size(row, 286, 42);
        uint32_t bcol = (a.severity == GLV_SEV_CRITICAL)
                            ? 0xDC2626
                            : (a.severity == GLV_SEV_WARNING ? 0xD97706 : 0xCBD5E1);
        lv_obj_set_style_bg_color(row, lv_color_hex(a.acknowledged ? 0xF8FAFC : 0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_border_width(row, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(row, lv_color_hex(bcol), LV_PART_MAIN);
        lv_obj_set_style_radius(row, 6, LV_PART_MAIN);
        lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *lt = lv_label_create(row);
        lv_label_set_text(lt, a.title);
        lv_obj_set_style_text_font(lt, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(lt, lv_color_hex(0x0F172A), LV_PART_MAIN);
        lv_obj_set_pos(lt, 6, 4);

        lv_obj_t *ld = lv_label_create(row);
        lv_label_set_text(ld, a.detail);
        lv_obj_set_style_text_font(ld, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(ld, lv_color_hex(0x475569), LV_PART_MAIN);
        lv_obj_set_pos(ld, 6, 20);
        lv_obj_set_width(ld, 212);
        lv_label_set_long_mode(ld, LV_LABEL_LONG_CLIP);

        lv_obj_t *ab = lv_btn_create(row);
        lv_obj_set_pos(ab, 224, 8);
        lv_obj_set_size(ab, 54, 24);
        style_btn(ab, a.acknowledged ? 0xE2E8F0 : 0x2563EB, 0x1D4ED8, 0x1D4ED8, 5, 1);
        lv_obj_add_event_cb(ab, ack_alert_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)a.type);
        lv_obj_t *al = lv_label_create(ab);
        lv_label_set_text(al, a.acknowledged ? "ACKED" : "ACK");
        lv_obj_set_style_text_font(al, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(al, lv_color_hex(a.acknowledged ? 0x475569 : 0xFFFFFF), LV_PART_MAIN);
        lv_obj_center(al);

        y += 46;
    }
}

// -----------------------------------------------------------------------------
// Async Navigation & Event Callbacks
// -----------------------------------------------------------------------------
static void glove_async_switch_cb(void *arg) {
    ui_switch_to((ScreenId)(uintptr_t)arg);
}

static void nav_away_to(ScreenId target) {
    glove_controller_on_ui_exit();
    stop_glove_timer();
    lv_async_call(glove_async_switch_cb, (void *)(uintptr_t)target);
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

static void target_rover_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        glove_controller_select_target(GLV_TARGET_ROVER);
        sync_glove_ui();
    }
}

static void target_arm_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        glove_controller_select_target(GLV_TARGET_ARM);
        sync_glove_ui();
    }
}

static void activate_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const GloveUiState &st = glove_controller_get_state();
    if (st.state == GLV_ACTIVE) {
        glove_controller_pause();
    } else if (st.state == GLV_PAUSED) {
        glove_controller_resume();
    } else {
        glove_controller_activate();
    }
    ensure_glove_timer();
    sync_glove_ui();
}

static void stop_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const GloveUiState &st = glove_controller_get_state();
    if (st.stop_latched) {
        glove_controller_recover_stop();
    } else {
        glove_controller_software_stop();
    }
    sync_glove_ui();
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
    if (glove_controller_calib_start() && modal_calib) {
        lv_obj_clear_flag(modal_calib, LV_OBJ_FLAG_HIDDEN);
    }
    sync_glove_ui();
}

static void calib_next_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const GloveUiState &st = glove_controller_get_state();
    if (st.calib_stage == GLV_CAL_DONE) {
        glove_controller_calib_cancel();
        if (modal_calib) lv_obj_add_flag(modal_calib, LV_OBJ_FLAG_HIDDEN);
    } else {
        glove_controller_calib_next(millis());
    }
    sync_glove_ui();
}

static void calib_cancel_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    glove_controller_calib_cancel();
    if (modal_calib) lv_obj_add_flag(modal_calib, LV_OBJ_FLAG_HIDDEN);
    sync_glove_ui();
}

// -----------------------------------------------------------------------------
// Screen Lifecycle: Create & Destroy
// -----------------------------------------------------------------------------
lv_obj_t *ui_control_glove_create() {
    glove_controller_init(WiFi.status() == WL_CONNECTED);
    last_sim_step_ms = millis();

    scr_glove = lv_obj_create(NULL);
    lv_obj_set_size(scr_glove, 320, 240);
    lv_obj_set_style_bg_color(scr_glove, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_glove, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scr_glove, 0, LV_PART_MAIN);
    lv_obj_clear_flag(scr_glove, LV_OBJ_FLAG_SCROLLABLE);

    glass_root = lv_obj_create(scr_glove);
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
    lv_obj_set_size(btn_apps_back, 52, 21);
    style_btn(btn_apps_back, 0xFFFFFF, 0xE2E8F0, 0xE2E8F0, 5, 2);
    lv_obj_add_event_cb(btn_apps_back, apps_back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_back = lv_label_create(btn_apps_back);
    lv_label_set_text(lbl_back, "< APPS");
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_back, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_center(lbl_back);

    lv_obj_t *lbl_title = lv_label_create(glass_root);
    lv_label_set_text(lbl_title, "CONTROL GLOVE");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_title, 62, 5);

    lv_obj_t *title_ul = lv_obj_create(glass_root);
    lv_obj_set_pos(title_ul, 62, 19);
    lv_obj_set_size(title_ul, 86, 2);
    lv_obj_set_style_bg_color(title_ul, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_border_width(title_ul, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(title_ul, 1, LV_PART_MAIN);

    lbl_wifi_sym = lv_label_create(glass_root);
    lv_label_set_text(lbl_wifi_sym, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(lbl_wifi_sym, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_pos(lbl_wifi_sym, 166, 6);

    dot_link = lv_obj_create(glass_root);
    lv_obj_set_pos(dot_link, 180, 9);
    lv_obj_set_size(dot_link, 5, 5);
    lv_obj_set_style_radius(dot_link, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_link, 0, LV_PART_MAIN);

    lbl_conn = lv_label_create(glass_root);
    lv_obj_set_pos(lbl_conn, 188, 6);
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

    // B. State Badge & Target Selector Row (y=27..53)
    badge_state = lv_obj_create(glass_root);
    lv_obj_set_pos(badge_state, 4, 28);
    lv_obj_set_size(badge_state, 90, 24);
    lv_obj_set_style_radius(badge_state, 6, LV_PART_MAIN);
    lv_obj_set_style_border_width(badge_state, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(badge_state, 0, LV_PART_MAIN);
    lv_obj_clear_flag(badge_state, LV_OBJ_FLAG_SCROLLABLE);
    lbl_state = lv_label_create(badge_state);
    lv_obj_set_style_text_font(lbl_state, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_state, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(lbl_state);

    btn_target_rover = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_target_rover, 102, 28);
    lv_obj_set_size(btn_target_rover, 100, 24);
    style_btn(btn_target_rover, 0x2563EB, 0x1D4ED8, 0x1D4ED8, 6, 1);
    lv_obj_add_event_cb(btn_target_rover, target_rover_cb, LV_EVENT_CLICKED, NULL);
    lbl_target_rover = lv_label_create(btn_target_rover);
    lv_label_set_text(lbl_target_rover, "ROVER MODE");
    lv_obj_set_style_text_font(lbl_target_rover, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_center(lbl_target_rover);

    btn_target_arm = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_target_arm, 208, 28);
    lv_obj_set_size(btn_target_arm, 100, 24);
    style_btn(btn_target_arm, 0xFFFFFF, 0xDBEAFE, 0xCBD5E1, 6, 1);
    lv_obj_add_event_cb(btn_target_arm, target_arm_cb, LV_EVENT_CLICKED, NULL);
    lbl_target_arm = lv_label_create(btn_target_arm);
    lv_label_set_text(lbl_target_arm, "ARM MODE");
    lv_obj_set_style_text_font(lbl_target_arm, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_center(lbl_target_arm);

    // C. Gesture & Telemetry Card (y=56..134)
    card_telemetry = lv_obj_create(glass_root);
    lv_obj_set_pos(card_telemetry, 4, 56);
    lv_obj_set_size(card_telemetry, 304, 78);
    lv_obj_set_style_bg_color(card_telemetry, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_border_width(card_telemetry, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card_telemetry, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_radius(card_telemetry, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card_telemetry, 0, LV_PART_MAIN);
    lv_obj_clear_flag(card_telemetry, LV_OBJ_FLAG_SCROLLABLE);

    img_gesture = lv_img_create(card_telemetry);
    lv_img_set_src(img_gesture, &gesture_black_icon);
    lv_obj_set_pos(img_gesture, 12, 10);

    lbl_gesture = lv_label_create(card_telemetry);
    lv_obj_set_pos(lbl_gesture, 54, 10);
    lv_obj_set_width(lbl_gesture, 180);
    lv_label_set_long_mode(lbl_gesture, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(lbl_gesture, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_gesture, lv_color_hex(0x0F172A), LV_PART_MAIN);

    lbl_calib_badge = lv_label_create(card_telemetry);
    lv_obj_set_pos(lbl_calib_badge, 240, 12);
    lv_obj_set_style_text_font(lbl_calib_badge, &lv_font_montserrat_10, LV_PART_MAIN);

    lbl_status_msg = lv_label_create(card_telemetry);
    lv_obj_set_pos(lbl_status_msg, 54, 30);
    lv_obj_set_width(lbl_status_msg, 240);
    lv_label_set_long_mode(lbl_status_msg, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(lbl_status_msg, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_status_msg, lv_color_hex(0x334155), LV_PART_MAIN);

    lbl_safety_hint = lv_label_create(card_telemetry);
    lv_obj_set_pos(lbl_safety_hint, 8, 56);
    lv_obj_set_width(lbl_safety_hint, 288);
    lv_label_set_long_mode(lbl_safety_hint, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_font(lbl_safety_hint, &lv_font_montserrat_10, LV_PART_MAIN);

    // D. Control Action Rows (y=138..194)
    btn_activate = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_activate, 4, 138);
    lv_obj_set_size(btn_activate, 148, 26);
    style_btn(btn_activate, 0x16A34A, 0x15803D, 0x15803D, 6, 2);
    lv_obj_add_event_cb(btn_activate, activate_btn_cb, LV_EVENT_CLICKED, NULL);
    img_activate = lv_img_create(btn_activate);
    lv_img_set_src(img_activate, &play_icon);
    apply_recolor(img_activate, 0xFFFFFF);
    lv_obj_align(img_activate, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_clear_flag(img_activate, LV_OBJ_FLAG_CLICKABLE);
    lbl_activate = lv_label_create(btn_activate);
    lv_label_set_text(lbl_activate, "ACTIVATE");
    lv_obj_set_style_text_font(lbl_activate, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_activate, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(lbl_activate, LV_ALIGN_CENTER, 8, 0);

    btn_stop = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_stop, 160, 138);
    lv_obj_set_size(btn_stop, 148, 26);
    style_btn(btn_stop, 0xDC2626, 0xB91C1C, 0xB91C1C, 6, 2);
    lv_obj_add_event_cb(btn_stop, stop_btn_cb, LV_EVENT_CLICKED, NULL);
    img_stop = lv_img_create(btn_stop);
    lv_img_set_src(img_stop, &stop_icon);
    apply_recolor(img_stop, 0xFFFFFF);
    lv_obj_align(img_stop, LV_ALIGN_LEFT_MID, 14, 0);
    lv_obj_clear_flag(img_stop, LV_OBJ_FLAG_CLICKABLE);
    lbl_stop = lv_label_create(btn_stop);
    lv_label_set_text(lbl_stop, "SW STOP");
    lv_obj_set_style_text_font(lbl_stop, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_stop, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(lbl_stop, LV_ALIGN_CENTER, 8, 0);

    btn_calibrate = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_calibrate, 4, 168);
    lv_obj_set_size(btn_calibrate, 148, 26);
    style_btn(btn_calibrate, 0xFFFFFF, 0xDBEAFE, 0xCBD5E1, 6, 2);
    lv_obj_add_event_cb(btn_calibrate, open_calib_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ic = lv_img_create(btn_calibrate);
    lv_img_set_src(ic, &calibration_icon);
    lv_obj_align(ic, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_clear_flag(ic, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *lc = lv_label_create(btn_calibrate);
    lv_label_set_text(lc, "CALIBRATE");
    lv_obj_set_style_text_font(lc, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lc, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_align(lc, LV_ALIGN_CENTER, 10, 0);

    btn_alerts = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_alerts, 160, 168);
    lv_obj_set_size(btn_alerts, 148, 26);
    style_btn(btn_alerts, 0xFFFFFF, 0xFEE2E2, 0xCBD5E1, 6, 2);
    lv_obj_add_event_cb(btn_alerts, open_alerts_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ia = lv_img_create(btn_alerts);
    lv_img_set_src(ia, &alerts_icon);
    lv_obj_align(ia, LV_ALIGN_LEFT_MID, 10, 0);
    lv_obj_clear_flag(ia, LV_OBJ_FLAG_CLICKABLE);
    lbl_alerts_btn = lv_label_create(btn_alerts);
    lv_label_set_text(lbl_alerts_btn, "ALERTS (0)");
    lv_obj_set_style_text_font(lbl_alerts_btn, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_alerts_btn, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_align(lbl_alerts_btn, LV_ALIGN_CENTER, 10, 0);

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

    // F. Sub-view 1: CONTROL GLOVE ALERTS Modal (hidden by default)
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

    lv_obj_t *ma_hdr = lv_label_create(modal_alerts);
    lv_label_set_text(ma_hdr, "CONTROL GLOVE ALERTS");
    lv_obj_set_style_text_font(ma_hdr, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(ma_hdr, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_pos(ma_hdr, 10, 8);

    lv_obj_t *ma_close = lv_btn_create(modal_alerts);
    lv_obj_set_pos(ma_close, 238, 5);
    lv_obj_set_size(ma_close, 58, 22);
    style_btn(ma_close, 0xE2E8F0, 0xCBD5E1, 0xCBD5E1, 5, 1);
    lv_obj_add_event_cb(ma_close, close_alerts_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ma_clbl = lv_label_create(ma_close);
    lv_label_set_text(ma_clbl, "CLOSE");
    lv_obj_set_style_text_font(ma_clbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(ma_clbl, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_center(ma_clbl);

    alerts_list_cont = lv_obj_create(modal_alerts);
    lv_obj_set_pos(alerts_list_cont, 4, 32);
    lv_obj_set_size(alerts_list_cont, 296, 186);
    lv_obj_set_style_bg_color(alerts_list_cont, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_border_width(alerts_list_cont, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(alerts_list_cont, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_radius(alerts_list_cont, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(alerts_list_cont, 0, LV_PART_MAIN);

    // G. Sub-view 2: CALIBRATE GLOVE Wizard Modal (hidden by default)
    modal_calib = lv_obj_create(glass_root);
    lv_obj_set_pos(modal_calib, 4, 4);
    lv_obj_set_size(modal_calib, 304, 224);
    lv_obj_set_style_bg_color(modal_calib, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_width(modal_calib, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(modal_calib, lv_color_hex(0x7C3AED), LV_PART_MAIN);
    lv_obj_set_style_radius(modal_calib, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_all(modal_calib, 0, LV_PART_MAIN);
    lv_obj_add_flag(modal_calib, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(modal_calib, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *mc_hdr = lv_label_create(modal_calib);
    lv_label_set_text(mc_hdr, "CALIBRATE GLOVE");
    lv_obj_set_style_text_font(mc_hdr, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(mc_hdr, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_pos(mc_hdr, 10, 8);

    calib_lbl_stage = lv_label_create(modal_calib);
    lv_obj_set_pos(calib_lbl_stage, 12, 48);
    lv_obj_set_width(calib_lbl_stage, 280);
    lv_obj_set_style_text_font(calib_lbl_stage, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_style_text_color(calib_lbl_stage, lv_color_hex(0x2563EB), LV_PART_MAIN);

    calib_bar = lv_bar_create(modal_calib);
    lv_obj_set_pos(calib_bar, 12, 86);
    lv_obj_set_size(calib_bar, 280, 14);
    lv_bar_set_range(calib_bar, 0, 100);
    lv_obj_set_style_bg_color(calib_bar, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_bg_color(calib_bar, lv_color_hex(0x7C3AED), LV_PART_INDICATOR);

    calib_lbl_hint = lv_label_create(modal_calib);
    lv_obj_set_pos(calib_lbl_hint, 12, 114);
    lv_obj_set_width(calib_lbl_hint, 280);
    lv_label_set_long_mode(calib_lbl_hint, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(calib_lbl_hint, &lv_font_montserrat_10, LV_PART_MAIN);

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

    calib_btn_next = lv_btn_create(modal_calib);
    lv_obj_set_pos(calib_btn_next, 162, 180);
    lv_obj_set_size(calib_btn_next, 130, 30);
    style_btn(calib_btn_next, 0x7C3AED, 0x6D28D9, 0x6D28D9, 6, 1);
    lv_obj_add_event_cb(calib_btn_next, calib_next_cb, LV_EVENT_CLICKED, NULL);
    calib_lbl_next = lv_label_create(calib_btn_next);
    lv_label_set_text(calib_lbl_next, "NEXT");
    lv_obj_set_style_text_font(calib_lbl_next, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(calib_lbl_next, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(calib_lbl_next);

    ensure_glove_timer();
    sync_glove_ui();
    return scr_glove;
}

void ui_control_glove_destroy() {
    glove_controller_on_ui_exit();
    stop_glove_timer();

    scr_glove = NULL;
    glass_root = NULL;
    btn_apps_back = NULL;
    lbl_wifi_sym = NULL;
    dot_link = NULL;
    lbl_conn = NULL;
    lbl_batt_sym = NULL;
    lbl_batt_pct = NULL;

    badge_state = NULL;
    lbl_state = NULL;
    btn_target_rover = NULL;
    lbl_target_rover = NULL;
    btn_target_arm = NULL;
    lbl_target_arm = NULL;

    card_telemetry = NULL;
    img_gesture = NULL;
    lbl_gesture = NULL;
    lbl_status_msg = NULL;
    lbl_safety_hint = NULL;
    lbl_calib_badge = NULL;

    btn_activate = NULL;
    img_activate = NULL;
    lbl_activate = NULL;
    btn_stop = NULL;
    img_stop = NULL;
    lbl_stop = NULL;
    btn_calibrate = NULL;
    btn_alerts = NULL;
    lbl_alerts_btn = NULL;

    for (int i = 0; i < 3; i++) {
        nav_btns[i] = NULL;
    }

    modal_alerts = NULL;
    alerts_list_cont = NULL;
    modal_calib = NULL;
    calib_lbl_stage = NULL;
    calib_lbl_hint = NULL;
    calib_bar = NULL;
    calib_btn_next = NULL;
    calib_lbl_next = NULL;
}
