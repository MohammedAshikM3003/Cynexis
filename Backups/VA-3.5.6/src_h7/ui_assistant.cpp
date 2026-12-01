#include "ui_assistant.h"
#include "ui.h"
#include "../system/inmp441_test.h"
#include "../system/assistant_conversation.h"
#include <Arduino.h>
#include <cstdio>

// LVGL Asset Headers for Assistant Screen
#include "assets/arm_icon.h"
#include "assets/assistant_icon.h"
#include "assets/camera_icon.h"
#include "assets/keyboard_close_icon.h"
#include "assets/keyboard_icon.h"
#include "assets/rover_icon.h"
#include "assets/speaker_icon.h"
#include "assets/stop_icon.h"
#include "assets/trash_icon.h"
#include "assets/voice_white_icon.h"

// State structure for Assistant UI
struct AssistantState {
    bool voice_listening;
};

static AssistantState assistant_state = {
    .voice_listening = false
};

// UI Object Pointers for Dynamic State, Waveform, Keyboard, and Pressed Effects
static lv_obj_t *scr_assistant = NULL;
static lv_obj_t *dot_status = NULL;
static lv_obj_t *lbl_status = NULL;
static lv_obj_t *conv_card = NULL;
static lv_obj_t *chat_list = NULL;
static lv_obj_t *btn_bin = NULL;
static lv_obj_t *btn_voice_stop = NULL;
static lv_obj_t *img_voice_stop = NULL;
static lv_obj_t *btn_keyboard = NULL;
static lv_obj_t *btn_speaker = NULL;
static lv_obj_t *nav_btns[3] = {NULL, NULL, NULL}; // CAMERA, ROVER, ARM
static lv_obj_t *btn_apps_back = NULL;
static lv_obj_t *box_waveform = NULL;
static lv_obj_t *wave_bars[5] = {NULL, NULL, NULL, NULL, NULL};
static lv_timer_t *wave_timer = NULL;
static uint32_t g_rendered_conv_version = 0;
static AssistantUiState g_rendered_ui_state = (AssistantUiState)255;

// H7.2/H7.3 UI-only rendering caches (reset on Assistant create/destroy)
static bool g_voice_btn_rendered = false;
static bool g_rendered_user_enabled = false;
static bool g_rendered_capture_active = false;
static bool g_wave_idle_rendered = false;
static bool g_wave_active_colored = false;

struct RenderedBubbleEntry {
    bool used;
    uint32_t session_id;
    uint32_t request_id;
    ConvRole role;
    ConvMsgStatus status;
    uint16_t text_len;
    lv_obj_t *bubble;
    lv_obj_t *lbl_role;
    lv_obj_t *lbl_body;
};

static RenderedBubbleEntry g_bubbles[ASSISTANT_CONV_MAX_MESSAGES] = {};
static size_t g_bubble_count = 0;
static lv_obj_t *g_empty_lbl = NULL;

// Keyboard overlay objects
static lv_obj_t *kb_overlay = NULL;
static lv_obj_t *ta_input = NULL;
static lv_obj_t *lv_kb = NULL;
static lv_obj_t *btn_kb_close = NULL;

static uint32_t last_touch_cmd_ms = 0;

static void reset_wave_bars_idle() {
    if (g_wave_idle_rendered || !box_waveform || !lv_obj_is_valid(box_waveform)) return;
    for (int i = 0; i < 5; i++) {
        if (wave_bars[i] && lv_obj_is_valid(wave_bars[i])) {
            lv_obj_set_size(wave_bars[i], 4, 3);
            lv_obj_set_pos(wave_bars[i], 5 + i * 9, 5);
            lv_obj_set_style_bg_color(wave_bars[i], lv_color_hex(0xCBD5E1), LV_PART_MAIN);
        }
    }
    g_wave_idle_rendered = true;
    g_wave_active_colored = false;
}

static void sync_voice_button_visuals(bool user_enabled, bool capture_active) {
    if (!btn_voice_stop || !lv_obj_is_valid(btn_voice_stop) ||
        !img_voice_stop || !lv_obj_is_valid(img_voice_stop)) {
        return;
    }
    if (g_voice_btn_rendered &&
        g_rendered_user_enabled == user_enabled &&
        g_rendered_capture_active == capture_active) {
        return;
    }
    g_voice_btn_rendered = true;
    g_rendered_user_enabled = user_enabled;
    g_rendered_capture_active = capture_active;

    if (!user_enabled) {
        // Idle state: show VOICE icon & BLUE background
        lv_img_set_src(img_voice_stop, &voice_white_icon);
        lv_obj_set_style_bg_color(btn_voice_stop, lv_color_hex(0x2563EB), LV_PART_MAIN);
        lv_obj_set_style_border_color(btn_voice_stop, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
        reset_wave_bars_idle();
    } else if (capture_active) {
        // Active listening state: show STOP icon & RED background
        lv_img_set_src(img_voice_stop, &stop_icon);
        lv_obj_set_style_bg_color(btn_voice_stop, lv_color_hex(0xEF4444), LV_PART_MAIN);
        lv_obj_set_style_border_color(btn_voice_stop, lv_color_hex(0xDC2626), LV_PART_MAIN);
        g_wave_idle_rendered = false;
    } else {
        // MIC ON, but waiting for backend / processing / muted: show STOP icon & AMBER background
        lv_img_set_src(img_voice_stop, &stop_icon);
        lv_obj_set_style_bg_color(btn_voice_stop, lv_color_hex(0xF59E0B), LV_PART_MAIN);
        lv_obj_set_style_border_color(btn_voice_stop, lv_color_hex(0xD97706), LV_PART_MAIN);
        reset_wave_bars_idle();
    }
}

static void sync_status_header(AssistantUiState st) {
    if (!lbl_status || !lv_obj_is_valid(lbl_status) ||
        !dot_status || !lv_obj_is_valid(dot_status)) {
        return;
    }
    if (st == g_rendered_ui_state) {
        return;
    }
    g_rendered_ui_state = st;
    lv_label_set_text(lbl_status, assistant_conv_state_label(st));
    uint32_t dot_hex = 0x94A3B8;
    switch (st) {
        case AST_STATE_LISTENING:    dot_hex = 0x22C55E; break;
        case AST_STATE_RECORDING:    dot_hex = 0xEF4444; break;
        case AST_STATE_CONNECTING:
        case AST_STATE_TRANSCRIBING:
        case AST_STATE_THINKING:     dot_hex = 0xF59E0B; break;
        case AST_STATE_ERROR:        dot_hex = 0xEF4444; break;
        case AST_STATE_MIC_OFF:
        default:                     dot_hex = 0x94A3B8; break;
    }
    lv_obj_set_style_bg_color(dot_status, lv_color_hex(dot_hex), LV_PART_MAIN);
}

static void bubble_role_style(const ConversationMessage &msg, uint32_t *bg_hex, uint32_t *bd_hex,
                              uint32_t *title_hex, const char **role_hdr) {
    *bg_hex = 0xF8FAFC;
    *bd_hex = 0xE2E8F0;
    *title_hex = 0x2563EB;
    *role_hdr = "CYNEXIS:";
    if (msg.role == CONV_ROLE_USER) {
        *bg_hex = 0xEFF6FF;
        *bd_hex = 0xBFDBFE;
        if (msg.status == CONV_STATUS_CANCELLED) {
            *role_hdr = "You (Cancelled):";
            *title_hex = 0xD97706;
        } else {
            *role_hdr = "You:";
        }
    } else if (msg.role == CONV_ROLE_SYSTEM) {
        *bg_hex = 0xFEF2F2;
        *bd_hex = 0xFECACA;
        *title_hex = 0xDC2626;
        *role_hdr = "Notice:";
    }
}

static void clear_bubble_cache() {
    for (size_t i = 0; i < ASSISTANT_CONV_MAX_MESSAGES; i++) {
        g_bubbles[i] = {};
    }
    g_bubble_count = 0;
    g_empty_lbl = NULL;
}

static bool append_chat_bubble(size_t slot_idx, const ConversationMessage &msg) {
    if (slot_idx >= ASSISTANT_CONV_MAX_MESSAGES) return false;
    uint32_t bg_hex, bd_hex, title_hex;
    const char *role_hdr;
    bubble_role_style(msg, &bg_hex, &bd_hex, &title_hex, &role_hdr);

    lv_obj_t *bubble = lv_obj_create(chat_list);
    if (!bubble || !lv_obj_is_valid(bubble)) return false;
    lv_obj_set_size(bubble, 276, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(bubble, lv_color_hex(bg_hex), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(bubble, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(bubble, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(bubble, lv_color_hex(bd_hex), LV_PART_MAIN);
    lv_obj_set_style_pad_all(bubble, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_row(bubble, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(bubble, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(bubble, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(bubble, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *hdr_row = lv_obj_create(bubble);
    lv_obj_set_size(hdr_row, 264, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(hdr_row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(hdr_row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(hdr_row, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(hdr_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_clear_flag(hdr_row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(hdr_row, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *lbl_role = lv_label_create(hdr_row);
    lv_label_set_text(lbl_role, role_hdr);
    lv_obj_set_style_text_color(lbl_role, lv_color_hex(title_hex), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_role, &lv_font_montserrat_10, LV_PART_MAIN);

    if (msg.time_str[0] != '\0') {
        lv_obj_t *lbl_t = lv_label_create(hdr_row);
        lv_label_set_text(lbl_t, msg.time_str);
        lv_obj_set_style_text_color(lbl_t, lv_color_hex(0x64748B), LV_PART_MAIN);
        lv_obj_set_style_text_font(lbl_t, &lv_font_montserrat_10, LV_PART_MAIN);
    }

    lv_obj_t *lbl_body = lv_label_create(bubble);
    lv_label_set_text(lbl_body, msg.text);
    lv_obj_set_style_text_color(lbl_body, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_body, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_label_set_long_mode(lbl_body, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl_body, 264);
    lv_obj_set_height(lbl_body, LV_SIZE_CONTENT);

    g_bubbles[slot_idx].used = true;
    g_bubbles[slot_idx].session_id = msg.session_id;
    g_bubbles[slot_idx].request_id = msg.request_id;
    g_bubbles[slot_idx].role = msg.role;
    g_bubbles[slot_idx].status = msg.status;
    g_bubbles[slot_idx].text_len = (uint16_t)strlen(msg.text);
    g_bubbles[slot_idx].bubble = bubble;
    g_bubbles[slot_idx].lbl_role = lbl_role;
    g_bubbles[slot_idx].lbl_body = lbl_body;
    return true;
}

static void rebuild_chat_bubbles() {
    if (!chat_list || !lv_obj_is_valid(chat_list) ||
        !conv_card || !lv_obj_is_valid(conv_card)) {
        return;
    }

    size_t count = assistant_conv_get_count();
    if (count > ASSISTANT_CONV_MAX_MESSAGES) {
        count = ASSISTANT_CONV_MAX_MESSAGES;
    }

    if (count == 0) {
        if (!g_empty_lbl || !lv_obj_is_valid(g_empty_lbl)) {
            lv_obj_clean(chat_list);
            clear_bubble_cache();
            g_empty_lbl = lv_label_create(chat_list);
            lv_label_set_text(g_empty_lbl, "No messages yet. Tap mic to speak.");
            lv_obj_set_style_text_color(g_empty_lbl, lv_color_hex(0x94A3B8), LV_PART_MAIN);
            lv_obj_set_style_text_font(g_empty_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_set_width(g_empty_lbl, 270);
            lv_label_set_long_mode(g_empty_lbl, LV_LABEL_LONG_WRAP);
            lv_obj_update_layout(conv_card);
            lv_obj_scroll_to_y(conv_card, LV_COORD_MAX, LV_ANIM_OFF);
        }
        g_rendered_conv_version = assistant_conv_get_version();
        return;
    }

    bool any_changed = false;
    if (g_empty_lbl && lv_obj_is_valid(g_empty_lbl)) {
        lv_obj_del(g_empty_lbl);
        g_empty_lbl = NULL;
        any_changed = true;
    }

    ConversationMessage msgs[ASSISTANT_CONV_MAX_MESSAGES];
    for (size_t i = 0; i < count; i++) {
        if (!assistant_conv_get_message(i, &msgs[i])) {
            count = i;
            break;
        }
    }

    // Reconcile existing bubbles with current model by (session_id, request_id, role), handling eviction shifts
    bool reconciled = true;
    if (g_bubble_count > 0) {
        size_t shift = g_bubble_count;
        for (size_t s = 0; s < g_bubble_count; s++) {
            if (g_bubbles[s].used &&
                g_bubbles[s].session_id == msgs[0].session_id &&
                g_bubbles[s].request_id == msgs[0].request_id &&
                g_bubbles[s].role == msgs[0].role) {
                shift = s;
                break;
            }
        }
        if (shift == g_bubble_count || (g_bubble_count - shift) > count) {
            reconciled = false;
        } else {
            for (size_t k = 0; k < (g_bubble_count - shift); k++) {
                const RenderedBubbleEntry &b = g_bubbles[shift + k];
                if (!b.used || !b.bubble || !lv_obj_is_valid(b.bubble) ||
                    b.session_id != msgs[k].session_id ||
                    b.request_id != msgs[k].request_id ||
                    b.role != msgs[k].role) {
                    reconciled = false;
                    break;
                }
            }
            if (reconciled && shift > 0) {
                for (size_t e = 0; e < shift; e++) {
                    if (g_bubbles[e].bubble && lv_obj_is_valid(g_bubbles[e].bubble)) {
                        lv_obj_del(g_bubbles[e].bubble);
                    }
                }
                size_t remain = g_bubble_count - shift;
                for (size_t k = 0; k < remain; k++) {
                    g_bubbles[k] = g_bubbles[shift + k];
                }
                for (size_t k = remain; k < ASSISTANT_CONV_MAX_MESSAGES; k++) {
                    g_bubbles[k] = {};
                }
                g_bubble_count = remain;
                any_changed = true;
            }
        }
    }

    if (!reconciled) {
        lv_obj_clean(chat_list);
        clear_bubble_cache();
        any_changed = true;
    }

    for (size_t i = 0; i < count; i++) {
        uint16_t tlen = (uint16_t)strlen(msgs[i].text);
        if (i < g_bubble_count && g_bubbles[i].used) {
            if (g_bubbles[i].status != msgs[i].status || g_bubbles[i].text_len != tlen) {
                uint32_t bg_hex, bd_hex, title_hex;
                const char *role_hdr;
                bubble_role_style(msgs[i], &bg_hex, &bd_hex, &title_hex, &role_hdr);
                if (g_bubbles[i].lbl_role && lv_obj_is_valid(g_bubbles[i].lbl_role)) {
                    lv_label_set_text(g_bubbles[i].lbl_role, role_hdr);
                    lv_obj_set_style_text_color(g_bubbles[i].lbl_role, lv_color_hex(title_hex), LV_PART_MAIN);
                }
                if (g_bubbles[i].lbl_body && lv_obj_is_valid(g_bubbles[i].lbl_body)) {
                    lv_label_set_text(g_bubbles[i].lbl_body, msgs[i].text);
                }
                g_bubbles[i].status = msgs[i].status;
                g_bubbles[i].text_len = tlen;
                any_changed = true;
            }
        } else {
            if (append_chat_bubble(i, msgs[i])) {
                g_bubble_count = i + 1;
                any_changed = true;
            }
        }
    }

    g_rendered_conv_version = assistant_conv_get_version();
    if (any_changed) {
        lv_obj_update_layout(conv_card);
        lv_obj_scroll_to_y(conv_card, LV_COORD_MAX, LV_ANIM_OFF);
    }
}

static void wave_anim_cb(lv_timer_t *t) {
    (void)t;
    if (!scr_assistant || !lv_obj_is_valid(scr_assistant) || lv_scr_act() != scr_assistant) {
        return;
    }
    if (!box_waveform || !lv_obj_is_valid(box_waveform) ||
        !btn_voice_stop || !lv_obj_is_valid(btn_voice_stop)) {
        return;
    }

    bool user_enabled = inmp441_is_enabled();
    bool capture_active = inmp441_is_capture_active();
    assistant_state.voice_listening = user_enabled;
    sync_voice_button_visuals(user_enabled, capture_active);
    sync_status_header(assistant_conv_get_effective_state());

    if (g_rendered_conv_version != assistant_conv_get_version()) {
        rebuild_chat_bubbles();
    }

    if (!user_enabled || !capture_active) {
        return;
    }

    static const uint8_t heights[5][4] = {
        {3, 7, 11, 5},
        {6, 10, 4, 9},
        {10, 4, 12, 6},
        {4, 9, 5, 11},
        {7, 5, 9, 3}
    };
    static uint8_t step = 0;
    step = (step + 1) % 4;

    for (int i = 0; i < 5; i++) {
        if (wave_bars[i] && lv_obj_is_valid(wave_bars[i])) {
            int h = heights[i][step];
            lv_obj_set_size(wave_bars[i], 4, h);
            lv_obj_set_pos(wave_bars[i], 5 + i * 9, 7 - h / 2);
            if (!g_wave_active_colored) {
                lv_obj_set_style_bg_color(wave_bars[i], lv_color_hex(0xEF4444), LV_PART_MAIN);
            }
        }
    }
    g_wave_active_colored = true;
    g_wave_idle_rendered = false;
}

static void update_voice_button_ui() {
    if (!btn_voice_stop || !lv_obj_is_valid(btn_voice_stop) ||
        !img_voice_stop || !lv_obj_is_valid(img_voice_stop)) {
        return;
    }

    bool user_enabled = assistant_state.voice_listening;
    bool capture_active = inmp441_is_capture_active();
    sync_voice_button_visuals(user_enabled, capture_active);
    sync_status_header(assistant_conv_get_effective_state());

    if (!wave_timer) {
        wave_timer = lv_timer_create(wave_anim_cb, 120, NULL);
    } else {
        lv_timer_resume(wave_timer);
    }
    lv_obj_invalidate(btn_voice_stop);
}

static void show_keyboard_ui(bool show) {
    if (!kb_overlay) return;
    if (show) {
        lv_obj_clear_flag(kb_overlay, LV_OBJ_FLAG_HIDDEN);
        if (ta_input) {
            lv_textarea_set_text(ta_input, "");
        }
        Serial.println("[ASSISTANT UI] Keyboard opened");
    } else {
        lv_obj_add_flag(kb_overlay, LV_OBJ_FLAG_HIDDEN);
        Serial.println("[ASSISTANT UI] Keyboard closed");
    }
}

static void process_assistant_touch_point(int16_t x, int16_t y) {
    uint32_t now = millis();
    if (now - last_touch_cmd_ms < 100) { // 100ms touch debounce guard
        return;
    }

    const char *action_name = NULL;

    // Check if Keyboard Overlay is visible and handle close button touch & touch priority
    if (kb_overlay && !lv_obj_has_flag(kb_overlay, LV_OBJ_FLAG_HIDDEN)) {
        if (x >= 260 && x <= 319 && y >= 54 && y <= 93) {
            action_name = "Keyboard CLOSE";
            if (btn_kb_close) lv_obj_add_state(btn_kb_close, LV_STATE_PRESSED);
            show_keyboard_ui(false);
            last_touch_cmd_ms = now;
            Serial.printf("[ASSISTANT TOUCH] x=%d y=%d -> %s\n", x, y, action_name);
            return;
        }
        // Prevent touches from reaching underlying navigation buttons while keyboard is open
        if (y >= 54) {
            return;
        }
    }

    // 1. BACK TO APPS (< APPS)
    if (x >= 4 && x <= 62 && y >= 2 && y <= 30) {
        action_name = "APPS";
        if (btn_apps_back) lv_obj_add_state(btn_apps_back, LV_STATE_PRESSED);
        Serial.println("[ASSISTANT UI] Navigating to APP DRAWER");
        ui_switch_to(SCREEN_APPS);
    }
    // 2. LEFT BUTTON (BIN / CLEAR CHAT)
    else if (x >= 4 && x <= 100 && y >= 165 && y <= 198) {
        action_name = "BIN / CLEAR CHAT";
        if (btn_bin) lv_obj_add_state(btn_bin, LV_STATE_PRESSED);
        assistant_conv_clear();
        rebuild_chat_bubbles();
    }
    // 4. CENTER BUTTON (MICROPHONE / STOP TOGGLE)
    else if (x >= 104 && x <= 204 && y >= 150 && y <= 196) {
        action_name = "MICROPHONE/STOP";
        if (btn_voice_stop) lv_obj_add_state(btn_voice_stop, LV_STATE_PRESSED);
        bool next_enabled = !inmp441_is_enabled();
        inmp441_set_enabled(next_enabled);
        assistant_state.voice_listening = inmp441_is_enabled();
        update_voice_button_ui();
        if (assistant_state.voice_listening) {
            Serial.println("[ASSISTANT UI] Voice listening START");
        } else {
            Serial.println("[ASSISTANT UI] Voice listening STOP");
        }
    }
    // 5. RIGHT BUTTON (KEYBOARD)
    else if (x >= 208 && x <= 316 && y >= 150 && y <= 196) {
        action_name = "KEYBOARD";
        if (btn_keyboard) lv_obj_add_state(btn_keyboard, LV_STATE_PRESSED);
        show_keyboard_ui(true);
    }
    // 6. BOTTOM NAVIGATION - CAMERA (Matches Rover CAMERA hitbox exactly)
    else if (x >= 0 && x <= 105 && y >= 214 && y <= 239) {
        action_name = "CAMERA";
        if (nav_btns[0]) lv_obj_add_state(nav_btns[0], LV_STATE_PRESSED);
        Serial.println("[ASSISTANT UI] Navigating to CAMERA");
        ui_switch_to(SCREEN_CAMERA);
    }
    // 7. BOTTOM NAVIGATION - ROVER (Matches Rover Center hitbox exactly)
    else if (x >= 120 && x <= 245 && y >= 214 && y <= 239) {
        action_name = "ROVER";
        if (nav_btns[1]) lv_obj_add_state(nav_btns[1], LV_STATE_PRESSED);
        Serial.println("[ASSISTANT UI] Navigating to ROVER");
        ui_switch_to(SCREEN_ROVER);
    }
    // 8. BOTTOM NAVIGATION - ARM (Matches Rover ASSISTANT/Right hitbox exactly)
    else if (x >= 255 && x <= 319 && y >= 214 && y <= 239) {
        action_name = "ARM";
        if (nav_btns[2]) lv_obj_add_state(nav_btns[2], LV_STATE_PRESSED);
        Serial.println("[ASSISTANT UI] Navigating to ARM");
        ui_switch_to(SCREEN_ARM);
    }

    if (action_name) {
        last_touch_cmd_ms = now;
        Serial.printf("[ASSISTANT TOUCH] x=%d y=%d -> %s\n", x, y, action_name);
    }
}

static void assistant_screen_touch_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING) {
        lv_indev_t *indev = lv_indev_get_act();
        if (indev) {
            lv_point_t point;
            lv_indev_get_point(indev, &point);

            // Local Y-transformation ONLY when keyboard overlay is visible and touch is in keyboard area
            if (kb_overlay && !lv_obj_has_flag(kb_overlay, LV_OBJ_FLAG_HIDDEN)) {
                // Ignore keyboard close button (x:260..319, y:54..93)
                if (!(point.x >= 260 && point.x <= 319 && point.y >= 54 && point.y <= 93)) {
                    if (point.y >= 125 && point.y <= 235) {
                        int16_t mapped_y = 94 + (int16_t)(((int32_t)(point.y - 130) * 130) / 98);
                        if (mapped_y < 94) mapped_y = 94;
                        if (mapped_y > 228) mapped_y = 228;
                        indev->proc.types.pointer.act_point.y = mapped_y;
                    }
                }
            }

            if (code == LV_EVENT_PRESSED) {
                process_assistant_touch_point(point.x, point.y);
            }
        }
    } else if (code == LV_EVENT_RELEASED) {
        if (btn_apps_back) lv_obj_clear_state(btn_apps_back, LV_STATE_PRESSED);
        if (btn_speaker) lv_obj_clear_state(btn_speaker, LV_STATE_PRESSED);
        if (btn_bin) lv_obj_clear_state(btn_bin, LV_STATE_PRESSED);
        if (btn_voice_stop) lv_obj_clear_state(btn_voice_stop, LV_STATE_PRESSED);
        if (btn_keyboard) lv_obj_clear_state(btn_keyboard, LV_STATE_PRESSED);
        if (btn_kb_close) lv_obj_clear_state(btn_kb_close, LV_STATE_PRESSED);
        for (int i = 0; i < 3; i++) {
            if (nav_btns[i]) lv_obj_clear_state(nav_btns[i], LV_STATE_PRESSED);
        }
    }
}

// Helper: Card Container Creator matching Rover style
static lv_obj_t *create_card(lv_obj_t *parent, int x, int y, int w, int h) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(card, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(0xE2E8F0), LV_PART_MAIN);

    // Subtle Box Shadow
    lv_obj_set_style_shadow_width(card, 4, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(card, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(card, (lv_opa_t)20, LV_PART_MAIN);

    lv_obj_set_style_pad_all(card, 3, LV_PART_MAIN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_CLICKABLE);
    return card;
}

static void assistant_screen_loaded_cb(lv_event_t *e) {
    (void)e;
    assistant_state.voice_listening = inmp441_is_enabled();
    update_voice_button_ui();
    sync_status_header(assistant_conv_get_effective_state());
    if (g_rendered_conv_version != assistant_conv_get_version()) {
        rebuild_chat_bubbles();
    }
}

void ui_assistant_destroy() {
    if (wave_timer) {
        lv_timer_del(wave_timer);
        wave_timer = NULL;
    }
    scr_assistant = NULL;
    dot_status = NULL;
    lbl_status = NULL;
    conv_card = NULL;
    chat_list = NULL;
    btn_apps_back = NULL;
    btn_speaker = NULL;
    btn_bin = NULL;
    btn_voice_stop = NULL;
    img_voice_stop = NULL;
    btn_keyboard = NULL;
    box_waveform = NULL;
    for (int i = 0; i < 5; i++) wave_bars[i] = NULL;
    for (int i = 0; i < 3; i++) nav_btns[i] = NULL;
    kb_overlay = NULL;
    ta_input = NULL;
    lv_kb = NULL;
    btn_kb_close = NULL;
    g_rendered_conv_version = 0;
    g_rendered_ui_state = (AssistantUiState)255;
    g_voice_btn_rendered = false;
    g_wave_idle_rendered = false;
    g_wave_active_colored = false;
    clear_bubble_cache();
}

static void assistant_screen_delete_cb(lv_event_t *e) {
    (void)e;
    ui_assistant_destroy();
}

lv_obj_t *ui_assistant_create() {
    // 1. Root Screen Setup
    lv_obj_t *scr = lv_obj_create(NULL);
    if (!scr || !lv_obj_is_valid(scr)) {
        scr_assistant = NULL;
        return NULL;
    }
    scr_assistant = scr;
    assistant_state.voice_listening = inmp441_is_enabled();
    g_rendered_conv_version = 0;
    g_rendered_ui_state = (AssistantUiState)255;
    g_voice_btn_rendered = false;
    g_wave_idle_rendered = false;
    g_wave_active_colored = false;
    clear_bubble_cache();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    // Attach screen-level touch router, state sync, and cleanup callbacks
    lv_obj_add_event_cb(scr, assistant_screen_touch_cb, LV_EVENT_ALL, NULL);
    lv_obj_add_event_cb(scr, assistant_screen_loaded_cb, LV_EVENT_SCREEN_LOADED, NULL);
    lv_obj_add_event_cb(scr, assistant_screen_delete_cb, LV_EVENT_DELETE, NULL);

    // 2. Main Glass Panel (312x232 at 4,4) matching Rover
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
    lv_obj_set_style_shadow_opa(glass, (lv_opa_t)25, LV_PART_MAIN);
    lv_obj_set_style_pad_all(glass, 0, LV_PART_MAIN);
    lv_obj_clear_flag(glass, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(glass, LV_OBJ_FLAG_CLICKABLE);

    // 3. Header Setup
    // Back Button (< APPS) matching Rover App exact geometry & styling
    btn_apps_back = lv_btn_create(glass);
    lv_obj_set_pos(btn_apps_back, 4, 2);
    lv_obj_set_size(btn_apps_back, 54, 22);
    lv_obj_set_style_bg_color(btn_apps_back, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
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

    // Header Title (ASSISTANT)
    lv_obj_t *lbl_title = lv_label_create(glass);
    lv_label_set_text(lbl_title, "ASSISTANT");
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_pos(lbl_title, 115, 6);

    // Live Assistant Status Indicator (replaces hardcoded CONNECTED)
    dot_status = lv_obj_create(glass);
    lv_obj_set_pos(dot_status, 210, 10);
    lv_obj_set_size(dot_status, 6, 6);
    lv_obj_set_style_bg_color(dot_status, lv_color_hex(0x94A3B8), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(dot_status, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(dot_status, 3, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_status, 0, LV_PART_MAIN);
    lv_obj_clear_flag(dot_status, LV_OBJ_FLAG_SCROLLABLE);

    lbl_status = lv_label_create(glass);
    lv_label_set_text(lbl_status, "MIC OFF");
    lv_obj_set_style_text_color(lbl_status, lv_color_hex(0x64748B), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_status, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_pos(lbl_status, 220, 6);

    // 4. Conversation Card Container
    conv_card = create_card(glass, 4, 26, 304, 124);
    lv_obj_set_style_pad_all(conv_card, 4, LV_PART_MAIN);
    lv_obj_add_flag(conv_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(conv_card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(conv_card, LV_OBJ_FLAG_SCROLL_MOMENTUM);
    lv_obj_add_flag(conv_card, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_clear_flag(conv_card, LV_OBJ_FLAG_SCROLL_CHAIN);
    lv_obj_set_scroll_dir(conv_card, LV_DIR_VER); // Vertical scrolling ONLY
    lv_obj_set_scrollbar_mode(conv_card, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_width(conv_card, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(conv_card, lv_color_hex(0x2563EB), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(conv_card, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(conv_card, 2, LV_PART_SCROLLBAR);

    // Robot Icon on the LEFT
    lv_obj_t *img_bot = lv_img_create(conv_card);
    lv_img_set_src(img_bot, &assistant_icon);
    lv_img_set_zoom(img_bot, 220);
    lv_obj_set_pos(img_bot, 4, 4);

    // Prompt Header Text on the RIGHT of logo
    lv_obj_t *lbl_prompt_title = lv_label_create(conv_card);
    lv_label_set_text(lbl_prompt_title, "How can I help ?");
    lv_obj_set_style_text_color(lbl_prompt_title, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_prompt_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_pos(lbl_prompt_title, 38, 2);

    // Live Voice Waveform Box immediately to the RIGHT of "How can I help ?"
    box_waveform = lv_obj_create(conv_card);
    lv_obj_set_pos(box_waveform, 162, 2);
    lv_obj_set_size(box_waveform, 54, 14);
    lv_obj_set_style_bg_color(box_waveform, lv_color_hex(0xF1F5F9), LV_PART_MAIN);
    lv_obj_set_style_radius(box_waveform, 4, LV_PART_MAIN);
    lv_obj_set_style_border_width(box_waveform, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(box_waveform, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_pad_all(box_waveform, 0, LV_PART_MAIN);
    lv_obj_clear_flag(box_waveform, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(box_waveform, LV_OBJ_FLAG_CLICKABLE);

    for (int i = 0; i < 5; i++) {
        wave_bars[i] = lv_obj_create(box_waveform);
        lv_obj_set_pos(wave_bars[i], 5 + i * 9, 5);
        lv_obj_set_size(wave_bars[i], 4, 4);
        lv_obj_set_style_bg_color(wave_bars[i], lv_color_hex(0xCBD5E1), LV_PART_MAIN);
        lv_obj_set_style_radius(wave_bars[i], 2, LV_PART_MAIN);
        lv_obj_set_style_border_width(wave_bars[i], 0, LV_PART_MAIN);
        lv_obj_clear_flag(wave_bars[i], LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_clear_flag(wave_bars[i], LV_OBJ_FLAG_CLICKABLE);
    }

    lv_obj_t *lbl_prompt_sub1 = lv_label_create(conv_card);
    lv_label_set_text(lbl_prompt_sub1, "Tap the microphone to speak /");
    lv_obj_set_style_text_color(lbl_prompt_sub1, lv_color_hex(0x64748B), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_prompt_sub1, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_pos(lbl_prompt_sub1, 38, 18);

    lv_obj_t *lbl_prompt_sub2 = lv_label_create(conv_card);
    lv_label_set_text(lbl_prompt_sub2, "keyboard to type");
    lv_obj_set_style_text_color(lbl_prompt_sub2, lv_color_hex(0x64748B), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_prompt_sub2, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_pos(lbl_prompt_sub2, 38, 30);

    // Live VA-3 Conversation List (replaces static demo bubbles)
    chat_list = lv_obj_create(conv_card);
    lv_obj_set_pos(chat_list, 4, 46);
    lv_obj_set_size(chat_list, 286, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(chat_list, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(chat_list, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(chat_list, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_row(chat_list, 4, LV_PART_MAIN);
    lv_obj_set_flex_flow(chat_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_clear_flag(chat_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(chat_list, LV_OBJ_FLAG_CLICKABLE);
    btn_speaker = NULL; // Speaker TTS pending VA-4
    rebuild_chat_bubbles();
    if (!wave_timer) {
        wave_timer = lv_timer_create(wave_anim_cb, 120, NULL);
    }

    // 5. Bottom Assistant Control Row (3 Equal-Width Buttons: BIN | MICROPHONE | KEYBOARD)
    // Button 1: Left BIN / Trash Button (X=4, W=96, H=41)
    btn_bin = lv_obj_create(glass);
    lv_obj_set_pos(btn_bin, 4, 153);
    lv_obj_set_size(btn_bin, 96, 41);
    lv_obj_set_style_bg_color(btn_bin, lv_color_hex(0xF1F5F9), LV_PART_MAIN);
    lv_obj_set_style_radius(btn_bin, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn_bin, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn_bin, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn_bin, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn_bin, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn_bin, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_bin, 0, LV_PART_MAIN);
    lv_obj_clear_flag(btn_bin, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn_bin, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *img_trash = lv_img_create(btn_bin);
    lv_img_set_src(img_trash, &trash_icon);
    lv_obj_center(img_trash);

    // Button 2: Center Microphone / STOP Button (X=108, W=96, H=41)
    btn_voice_stop = lv_obj_create(glass);
    lv_obj_set_pos(btn_voice_stop, 108, 153);
    lv_obj_set_size(btn_voice_stop, 96, 41);
    lv_obj_set_style_bg_color(btn_voice_stop, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_radius(btn_voice_stop, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn_voice_stop, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn_voice_stop, lv_color_hex(0x1D4ED8), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn_voice_stop, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn_voice_stop, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn_voice_stop, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_voice_stop, 0, LV_PART_MAIN);
    lv_obj_clear_flag(btn_voice_stop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn_voice_stop, LV_OBJ_FLAG_CLICKABLE);

    img_voice_stop = lv_img_create(btn_voice_stop);
    lv_img_set_src(img_voice_stop, &voice_white_icon);
    lv_img_set_zoom(img_voice_stop, 220);
    lv_obj_center(img_voice_stop);

    // Button 3: Right Keyboard Button (X=212, W=96, H=41)
    btn_keyboard = lv_obj_create(glass);
    lv_obj_set_pos(btn_keyboard, 212, 153);
    lv_obj_set_size(btn_keyboard, 96, 41);
    lv_obj_set_style_bg_color(btn_keyboard, lv_color_hex(0xF1F5F9), LV_PART_MAIN);
    lv_obj_set_style_radius(btn_keyboard, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn_keyboard, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn_keyboard, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn_keyboard, 2, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn_keyboard, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn_keyboard, (lv_opa_t)20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_keyboard, 0, LV_PART_MAIN);
    lv_obj_clear_flag(btn_keyboard, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(btn_keyboard, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *img_kb = lv_img_create(btn_keyboard);
    lv_img_set_src(img_kb, &keyboard_icon);
    lv_obj_center(img_kb);

    // 6. Bottom Navigation (CAMERA | ROVER | ARM) matching Rover App exact geometry & styling
    struct ActionBtn {
        const char *label;
        const lv_img_dsc_t *icon;
        int x;
    } action_btns[3] = {{"CAMERA", &camera_icon, 4},
                        {"ROVER", &rover_icon, 108},
                        {"ARM", &arm_icon, 212}};

    for (int i = 0; i < 3; i++) {
        lv_obj_t *abtn = lv_btn_create(glass);
        nav_btns[i] = abtn;
        lv_obj_set_pos(abtn, action_btns[i].x, 199);
        lv_obj_set_size(abtn, 96, 26);
        lv_obj_set_style_bg_color(abtn, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_bg_color(abtn, lv_color_hex(0xE2E8F0), LV_STATE_PRESSED);
        lv_obj_set_style_bg_opa(abtn, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(abtn, 6, LV_PART_MAIN);
        lv_obj_set_style_border_width(abtn, 1, LV_PART_MAIN);
        lv_obj_set_style_border_color(abtn, lv_color_hex(0xE2E8F0), LV_PART_MAIN);

        // Subtle LVGL Box Shadow
        lv_obj_set_style_shadow_width(abtn, 3, LV_PART_MAIN);
        lv_obj_set_style_shadow_color(abtn, lv_color_hex(0x0F172A), LV_PART_MAIN);
        lv_obj_set_style_shadow_opa(abtn, LV_OPA_20, LV_PART_MAIN);

        lv_obj_set_style_pad_all(abtn, 0, LV_PART_MAIN);

        // Strict hitbox isolation: zero extended click area
        lv_obj_set_ext_click_area(abtn, 0);
        lv_obj_clear_flag(abtn, LV_OBJ_FLAG_CLICKABLE);

        if (action_btns[i].icon && action_btns[i].icon->data) {
            lv_obj_t *aimg = lv_img_create(abtn);
            lv_img_set_src(aimg, action_btns[i].icon);
            lv_obj_align(aimg, LV_ALIGN_LEFT_MID, 4, 0);
            lv_obj_clear_flag(aimg, LV_OBJ_FLAG_CLICKABLE);

            lv_obj_t *albl = lv_label_create(abtn);
            lv_label_set_text(albl, action_btns[i].label);
            lv_obj_set_style_text_font(albl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_set_style_text_color(albl, lv_color_hex(0x0F172A), LV_PART_MAIN);
            lv_obj_align_to(albl, aimg, LV_ALIGN_OUT_RIGHT_MID, 4, 0);
            lv_obj_clear_flag(albl, LV_OBJ_FLAG_CLICKABLE);
        } else {
            lv_obj_t *albl = lv_label_create(abtn);
            lv_label_set_text(albl, action_btns[i].label);
            lv_obj_set_style_text_font(albl, &lv_font_montserrat_10, LV_PART_MAIN);
            lv_obj_set_style_text_color(albl, lv_color_hex(0x0F172A), LV_PART_MAIN);
            lv_obj_center(albl);
            lv_obj_clear_flag(albl, LV_OBJ_FLAG_CLICKABLE);
        }
    }

    // 7. Full-size On-Screen Keyboard Overlay with Clean Collapse Handle
    kb_overlay = lv_obj_create(glass);
    lv_obj_set_pos(kb_overlay, 0, 56);
    lv_obj_set_size(kb_overlay, 312, 172);
    lv_obj_set_style_bg_color(kb_overlay, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(kb_overlay, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(kb_overlay, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(kb_overlay, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(kb_overlay, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_set_style_pad_all(kb_overlay, 2, LV_PART_MAIN);
    lv_obj_clear_flag(kb_overlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(kb_overlay, LV_OBJ_FLAG_HIDDEN); // Initially hidden

    // Textarea Input Field
    ta_input = lv_textarea_create(kb_overlay);
    lv_obj_set_pos(ta_input, 4, 2);
    lv_obj_set_size(ta_input, 260, 30);
    lv_textarea_set_one_line(ta_input, true);
    lv_textarea_set_placeholder_text(ta_input, "Type command...");
    lv_obj_set_style_text_font(ta_input, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_bg_color(ta_input, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_border_color(ta_input, lv_color_hex(0xBFDBFE), LV_PART_MAIN);
    lv_obj_set_style_radius(ta_input, 6, LV_PART_MAIN);

    // Clean Rounded Close / Collapse Handle Button at top-right
    btn_kb_close = lv_btn_create(kb_overlay);
    lv_obj_set_pos(btn_kb_close, 270, 2);
    lv_obj_set_size(btn_kb_close, 36, 30);
    lv_obj_set_style_bg_color(btn_kb_close, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn_kb_close, lv_color_hex(0x1D4ED8), LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn_kb_close, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn_kb_close, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn_kb_close, 0);
    lv_obj_clear_flag(btn_kb_close, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *img_kb_close = lv_img_create(btn_kb_close);
    lv_img_set_src(img_kb_close, &keyboard_close_icon);
    lv_obj_center(img_kb_close);
    lv_obj_clear_flag(img_kb_close, LV_OBJ_FLAG_CLICKABLE);

    // LVGL Keyboard Widget optimized for 320x240
    lv_kb = lv_keyboard_create(kb_overlay);
    lv_obj_set_pos(lv_kb, 2, 34);
    lv_obj_set_size(lv_kb, 304, 134);
    lv_obj_set_style_pad_all(lv_kb, 3, LV_PART_MAIN);
    lv_obj_set_style_pad_row(lv_kb, 2, LV_PART_ITEMS);
    lv_obj_set_style_pad_column(lv_kb, 2, LV_PART_ITEMS);
    lv_obj_set_style_text_font(lv_kb, &lv_font_montserrat_12, LV_PART_ITEMS);
    lv_obj_set_style_radius(lv_kb, 4, LV_PART_ITEMS);
    lv_keyboard_set_textarea(lv_kb, ta_input);

    // Sync visuals with current persistent mic and conversation state immediately
    sync_voice_button_visuals(assistant_state.voice_listening, inmp441_is_capture_active());
    sync_status_header(assistant_conv_get_effective_state());

    return scr;
}
