#include "ui_gallery.h"
#include "ui.h"
#include <Arduino.h>
#include <WiFi.h>
#include <cstdio>
#include <cstring>

// Existing Reusable LVGL Icon Asset Headers
#include "assets/arm_icon.h"
#include "assets/camera_icon.h"
#include "assets/camera_left_icon.h"
#include "assets/camera_right_icon.h"
#include "assets/keyboard_close_icon.h"
#include "assets/rover_icon.h"
#include "assets/speaker_icon.h"
#include "assets/trash_icon.h"

// GAL-1 Newly Converted LVGL Icon Asset Headers
#include "assets/calendar_icon.h"
#include "assets/download_icon.h"
#include "assets/exit_fullscreen_icon.h"
#include "assets/fullscreen_icon.h"
#include "assets/info_icon.h"
#include "assets/mute_icon.h"
#include "assets/pause_icon.h"
#include "assets/photo_icon.h"
#include "assets/play_icon.h"
#include "assets/resolution_icon.h"
#include "assets/sync_icon.h"

// -----------------------------------------------------------------------------
// Bounded Media Storage & State
// -----------------------------------------------------------------------------
static GalleryMediaItem g_items[GALLERY_MAX_ITEMS];
static uint16_t g_visible_indices[GALLERY_MAX_ITEMS];

static GalleryUiState g_gal = {
    GAL_FILTER_ALL,      // filter
    GAL_VIEW_GRID,       // view
    0,                   // selected_id
    -1,                  // selected_index
    0,                   // visible_count
    0,                   // total_count
    false,               // wifi_connected
    GAL_CONN_OFFLINE,    // conn_state
    GAL_SYNC_IDLE,       // sync_state
    GAL_PLAY_UNAVAILABLE,// playback_state
    0,                   // playback_pos_s
    0,                   // playback_dur_s
    75,                  // volume_pct
    false,               // muted
    GAL_ACT_UNAVAILABLE, // download_state
    0,                   // download_pct
    false,               // delete_confirm_open
    false                // info_open
};

// -----------------------------------------------------------------------------
// LVGL Widget Pointers (All nulled in ui_gallery_destroy)
// -----------------------------------------------------------------------------
static lv_obj_t *scr_gallery = NULL;
static lv_obj_t *glass_root = NULL;

// Header
static lv_obj_t *btn_apps_back = NULL;
static lv_obj_t *lbl_wifi_sym = NULL;
static lv_obj_t *dot_wifi = NULL;
static lv_obj_t *dot_gal = NULL;
static lv_obj_t *lbl_conn = NULL;

// Filter & Sync Toolbar
static lv_obj_t *btn_filter_all = NULL;
static lv_obj_t *lbl_filter_all = NULL;
static lv_obj_t *btn_filter_photos = NULL;
static lv_obj_t *lbl_filter_photos = NULL;
static lv_obj_t *btn_filter_videos = NULL;
static lv_obj_t *lbl_filter_videos = NULL;
static lv_obj_t *btn_sync = NULL;
static lv_obj_t *img_sync = NULL;
static lv_obj_t *lbl_sync = NULL;
static lv_obj_t *lbl_count = NULL;

// Grid Container & Bounded Reusable Card Pool (12 cards max)
static lv_obj_t *grid_cont = NULL;
static lv_obj_t *grid_cards[GALLERY_MAX_ITEMS] = {};
static lv_obj_t *grid_thumbs[GALLERY_MAX_ITEMS] = {};
static lv_obj_t *grid_icons[GALLERY_MAX_ITEMS] = {};
static lv_obj_t *grid_dur_badges[GALLERY_MAX_ITEMS] = {};
static lv_obj_t *grid_dates[GALLERY_MAX_ITEMS] = {};
static lv_obj_t *empty_card = NULL;
static lv_obj_t *lbl_empty_title = NULL;
static lv_obj_t *lbl_empty_sub = NULL;

// Bottom Navigation
static lv_obj_t *nav_btns[3] = {NULL, NULL, NULL};

// Preview Overlay (GAL-1C)
static lv_obj_t *preview_backdrop = NULL;
static lv_obj_t *preview_card = NULL;
static lv_obj_t *pv_lbl_index = NULL;
static lv_obj_t *pv_btn_fs = NULL;
static lv_obj_t *pv_img_fs = NULL;
static lv_obj_t *pv_btn_close = NULL;
static lv_obj_t *pv_img_close = NULL;
static lv_obj_t *pv_thumb_box = NULL;
static lv_obj_t *pv_thumb_icon = NULL;
static lv_obj_t *pv_thumb_badge = NULL;
static lv_obj_t *pv_btn_prev = NULL;
static lv_obj_t *pv_img_prev = NULL;
static lv_obj_t *pv_btn_next = NULL;
static lv_obj_t *pv_img_next = NULL;
static lv_obj_t *pv_lbl_filename = NULL;
static lv_obj_t *pv_lbl_datetime = NULL;
static lv_obj_t *pv_lbl_res_size = NULL;
static lv_obj_t *pv_btn_delete = NULL;
static lv_obj_t *pv_img_delete = NULL;
static lv_obj_t *pv_btn_download = NULL;
static lv_obj_t *pv_img_download = NULL;
static lv_obj_t *pv_lbl_download = NULL;
static lv_obj_t *pv_btn_info = NULL;
static lv_obj_t *pv_img_info = NULL;
static lv_obj_t *pv_dl_bar = NULL;

// Delete Confirmation & Info Sub-panels
static lv_obj_t *confirm_panel = NULL;
static lv_obj_t *confirm_btn_yes = NULL;
static lv_obj_t *confirm_btn_no = NULL;
static lv_obj_t *info_panel = NULL;
static lv_obj_t *info_lbl_body = NULL;
static lv_obj_t *info_btn_close = NULL;

// Fullscreen Viewer (GAL-1D Photo & GAL-1E Video)
static lv_obj_t *fs_viewer = NULL;
static lv_obj_t *fs_btn_close = NULL;
static lv_obj_t *fs_img_close = NULL;
static lv_obj_t *fs_lbl_index = NULL;
static lv_obj_t *fs_btn_exit = NULL;
static lv_obj_t *fs_img_exit = NULL;
static lv_obj_t *fs_media_box = NULL;
static lv_obj_t *fs_media_icon = NULL;
static lv_obj_t *fs_lbl_media_name = NULL;
static lv_obj_t *fs_lbl_play_state = NULL;
static lv_obj_t *fs_btn_prev = NULL;
static lv_obj_t *fs_img_prev = NULL;
static lv_obj_t *fs_btn_next = NULL;
static lv_obj_t *fs_img_next = NULL;

// Fullscreen Photo Bottom Bar
static lv_obj_t *fs_photo_bar = NULL;
static lv_obj_t *fs_p_btn_del = NULL;
static lv_obj_t *fs_p_img_del = NULL;
static lv_obj_t *fs_p_btn_info = NULL;
static lv_obj_t *fs_p_img_info = NULL;

// Fullscreen Video Bottom Bar
static lv_obj_t *fs_video_bar = NULL;
static lv_obj_t *fs_v_btn_play = NULL;
static lv_obj_t *fs_v_img_play = NULL;
static lv_obj_t *fs_v_lbl_time = NULL;
static lv_obj_t *fs_v_slider_seek = NULL;
static lv_obj_t *fs_v_btn_mute = NULL;
static lv_obj_t *fs_v_img_mute = NULL;
static lv_obj_t *fs_v_slider_vol = NULL;
static lv_obj_t *fs_v_btn_del = NULL;
static lv_obj_t *fs_v_img_del = NULL;
static lv_obj_t *fs_v_btn_info = NULL;
static lv_obj_t *fs_v_img_info = NULL;

// Toast Notice
static lv_obj_t *toast_pill = NULL;
static lv_obj_t *toast_lbl = NULL;

// Timers (all stopped and deleted in ui_gallery_destroy)
static lv_timer_t *toast_timer = NULL;
static lv_timer_t *sim_play_timer = NULL;
static lv_timer_t *sim_sync_timer = NULL;
static lv_timer_t *sim_dl_timer = NULL;

static bool g_seeking_drag = false;

// -----------------------------------------------------------------------------
// Helpers: Styling, Recoloring, Formatting, Fixture
// -----------------------------------------------------------------------------
static void apply_img_recolor(lv_obj_t *img, uint32_t hex_color, lv_opa_t opa = LV_OPA_COVER) {
    if (!img || !lv_obj_is_valid(img)) return;
    lv_obj_set_style_img_recolor(img, lv_color_hex(hex_color), LV_PART_MAIN);
    lv_obj_set_style_img_recolor_opa(img, opa, LV_PART_MAIN);
}

static void setup_icon_for_btn(lv_obj_t *img, uint32_t normal_hex, uint32_t pressed_hex) {
    if (!img || !lv_obj_is_valid(img)) return;
    lv_obj_clear_flag(img, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_img_recolor(img, lv_color_hex(normal_hex), LV_PART_MAIN);
    lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_img_recolor(img, lv_color_hex(pressed_hex), LV_STATE_PRESSED);
    lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_set_style_img_recolor(img, lv_color_hex(0x94A3B8), LV_STATE_DISABLED);
    lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, LV_STATE_DISABLED);
}

static void style_standard_btn(lv_obj_t *btn, uint32_t bg_hex, uint32_t press_hex,
                               uint32_t border_hex, int radius, int shadow_w) {
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_hex), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(press_hex), LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0xF1F5F9), LV_STATE_DISABLED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_60, LV_STATE_DISABLED);
    lv_obj_set_style_radius(btn, radius, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(btn, lv_color_hex(border_hex), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(btn, shadow_w, LV_PART_MAIN);
    lv_obj_set_style_shadow_color(btn, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_shadow_opa(btn, LV_OPA_20, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
}

static void format_mmss(uint16_t sec, char *buf, size_t len) {
    snprintf(buf, len, "%02u:%02u", (unsigned)(sec / 60), (unsigned)(sec % 60));
}

static void toast_timer_cb(lv_timer_t *t) {
    (void)t;
    if (toast_pill && lv_obj_is_valid(toast_pill)) {
        lv_obj_add_flag(toast_pill, LV_OBJ_FLAG_HIDDEN);
    }
    if (toast_timer) {
        lv_timer_del(toast_timer);
        toast_timer = NULL;
    }
}

static void show_toast(const char *msg, uint32_t ms = 1600) {
    if (!toast_pill || !lv_obj_is_valid(toast_pill) || !toast_lbl || !lv_obj_is_valid(toast_lbl)) {
        return;
    }
    lv_label_set_text(toast_lbl, msg);
    lv_obj_clear_flag(toast_pill, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(toast_pill);
    if (toast_timer) {
        lv_timer_del(toast_timer);
        toast_timer = NULL;
    }
    toast_timer = lv_timer_create(toast_timer_cb, ms, NULL);
    lv_timer_set_repeat_count(toast_timer, 1);
}

static void stop_sim_timers() {
    if (sim_play_timer) {
        lv_timer_del(sim_play_timer);
        sim_play_timer = NULL;
    }
    if (sim_sync_timer) {
        lv_timer_del(sim_sync_timer);
        sim_sync_timer = NULL;
    }
    if (sim_dl_timer) {
        lv_timer_del(sim_dl_timer);
        sim_dl_timer = NULL;
    }
}

static void init_media_store() {
#if GALLERY_UI_SIMULATION
    static const struct {
        uint32_t id;
        bool is_video;
        const char *filename;
        const char *datetime;
        const char *resolution;
        const char *size_str;
        uint16_t dur_s;
        uint32_t color;
    } k_sim[GALLERY_MAX_ITEMS] = {
        {101, false, "IMG_20251002_102401.jpg", "10/02 10:24", "640x480",  "245 KB", 0,  0xDBEAFE},
        {102, true,  "VID_20251002_102615.mp4", "10/02 10:26", "640x480",  "1.8 MB", 18, 0xE0E7FF},
        {103, false, "IMG_20251002_103110.jpg", "10/02 10:31", "800x600",  "312 KB", 0,  0xE2E8F0},
        {104, false, "IMG_20251002_103542.jpg", "10/02 10:35", "640x480",  "228 KB", 0,  0xDCFCE7},
        {105, true,  "VID_20251002_104008.mp4", "10/02 10:40", "640x480",  "2.4 MB", 25, 0xFEF3C7},
        {106, false, "IMG_20251002_104419.jpg", "10/02 10:44", "1024x768", "418 KB", 0,  0xE0F2FE},
        {107, false, "IMG_20251002_104903.jpg", "10/02 10:49", "640x480",  "260 KB", 0,  0xF1F5F9},
        {108, true,  "VID_20251002_105230.mp4", "10/02 10:52", "800x600",  "3.1 MB", 32, 0xEDE9FE},
        {109, false, "IMG_20251002_105512.jpg", "10/02 10:55", "640x480",  "239 KB", 0,  0xCCFBF1},
        {110, false, "IMG_20251002_110145.jpg", "10/02 11:01", "800x600",  "295 KB", 0,  0xDBEAFE},
        {111, true,  "VID_20251002_110622.mp4", "10/02 11:06", "640x480",  "1.5 MB", 14, 0xFCE7F3},
        {112, false, "IMG_20251002_111209.jpg", "10/02 11:12", "640x480",  "251 KB", 0,  0xE2E8F0},
    };
    g_gal.total_count = GALLERY_MAX_ITEMS;
    for (uint16_t i = 0; i < GALLERY_MAX_ITEMS; i++) {
        g_items[i].id = k_sim[i].id;
        g_items[i].is_video = k_sim[i].is_video;
        snprintf(g_items[i].filename, sizeof(g_items[i].filename), "%s", k_sim[i].filename);
        snprintf(g_items[i].datetime, sizeof(g_items[i].datetime), "%s", k_sim[i].datetime);
        snprintf(g_items[i].resolution, sizeof(g_items[i].resolution), "%s", k_sim[i].resolution);
        snprintf(g_items[i].size_str, sizeof(g_items[i].size_str), "%s", k_sim[i].size_str);
        g_items[i].duration_s = k_sim[i].dur_s;
        g_items[i].thumb_color = k_sim[i].color;
        g_items[i].deleted = false;
    }
    g_gal.conn_state = GAL_CONN_ONLINE;
#else
    g_gal.total_count = 0;
    memset(g_items, 0, sizeof(g_items));
    g_gal.conn_state = GAL_CONN_OFFLINE;
#endif
    g_gal.wifi_connected = (WiFi.status() == WL_CONNECTED);
    g_gal.filter = GAL_FILTER_ALL;
    g_gal.view = GAL_VIEW_GRID;
    g_gal.selected_id = 0;
    g_gal.selected_index = -1;
    g_gal.visible_count = 0;
    g_gal.sync_state = GALLERY_UI_SIMULATION ? GAL_SYNC_IDLE : GAL_SYNC_UNAVAILABLE;
    g_gal.playback_state = GAL_PLAY_UNAVAILABLE;
    g_gal.playback_pos_s = 0;
    g_gal.playback_dur_s = 0;
    g_gal.download_state = GALLERY_UI_SIMULATION ? GAL_ACT_NONE : GAL_ACT_UNAVAILABLE;
    g_gal.download_pct = 0;
    g_gal.delete_confirm_open = false;
    g_gal.info_open = false;
}

static void rebuild_visible_list() {
    g_gal.visible_count = 0;
    uint16_t active_total = 0;
    for (uint16_t i = 0; i < g_gal.total_count && i < GALLERY_MAX_ITEMS; i++) {
        if (g_items[i].deleted) continue;
        active_total++;
        if (g_gal.filter == GAL_FILTER_PHOTOS && g_items[i].is_video) continue;
        if (g_gal.filter == GAL_FILTER_VIDEOS && !g_items[i].is_video) continue;
        g_visible_indices[g_gal.visible_count++] = i;
    }

    // Reconcile selected_id -> selected_index
    int16_t found_vis = -1;
    for (uint16_t v = 0; v < g_gal.visible_count; v++) {
        if (g_items[g_visible_indices[v]].id == g_gal.selected_id) {
            found_vis = (int16_t)v;
            break;
        }
    }
    if (found_vis < 0 && g_gal.visible_count > 0) {
        // Keep selection valid or clear if view is grid
        if (g_gal.view != GAL_VIEW_GRID) {
            found_vis = 0;
            g_gal.selected_id = g_items[g_visible_indices[0]].id;
        } else {
            g_gal.selected_id = 0;
        }
    } else if (g_gal.visible_count == 0) {
        g_gal.selected_id = 0;
        found_vis = -1;
    }
    g_gal.selected_index = found_vis;
    (void)active_total;
}

static const GalleryMediaItem *get_selected_item() {
    if (g_gal.selected_index < 0 || (uint16_t)g_gal.selected_index >= g_gal.visible_count) {
        return NULL;
    }
    uint16_t raw = g_visible_indices[g_gal.selected_index];
    if (raw >= GALLERY_MAX_ITEMS || g_items[raw].deleted) {
        return NULL;
    }
    return &g_items[raw];
}

// -----------------------------------------------------------------------------
// Forward UI Sync Declarations
// -----------------------------------------------------------------------------
static void sync_all_ui();
static void sync_playback_ui();

// -----------------------------------------------------------------------------
// Simulation Timers (only active when GALLERY_UI_SIMULATION == 1)
// -----------------------------------------------------------------------------
static void sim_play_timer_cb(lv_timer_t *t) {
    (void)t;
    if (g_gal.view != GAL_VIEW_FULLSCREEN_VIDEO || g_gal.playback_state != GAL_PLAY_PLAYING) {
        return;
    }
    if (!g_seeking_drag) {
        if (g_gal.playback_pos_s < g_gal.playback_dur_s) {
            g_gal.playback_pos_s++;
        } else {
            g_gal.playback_state = GAL_PLAY_ENDED;
            if (sim_play_timer) {
                lv_timer_del(sim_play_timer);
                sim_play_timer = NULL;
            }
        }
        sync_playback_ui();
    }
}

static void sim_sync_timer_cb(lv_timer_t *t) {
    (void)t;
    g_gal.sync_state = GAL_SYNC_DONE;
    if (sim_sync_timer) {
        lv_timer_del(sim_sync_timer);
        sim_sync_timer = NULL;
    }
    show_toast("Sync complete (sim)");
    sync_all_ui();
}

static void sim_dl_timer_cb(lv_timer_t *t) {
    (void)t;
    if (g_gal.download_state != GAL_ACT_PROGRESS) {
        if (sim_dl_timer) {
            lv_timer_del(sim_dl_timer);
            sim_dl_timer = NULL;
        }
        return;
    }
    if (g_gal.download_pct < 100) {
        uint8_t next_pct = (uint8_t)(g_gal.download_pct + 25);
        g_gal.download_pct = (next_pct > 100) ? 100 : next_pct;
    }
    if (g_gal.download_pct >= 100) {
        g_gal.download_state = GAL_ACT_SUCCESS;
        if (sim_dl_timer) {
            lv_timer_del(sim_dl_timer);
            sim_dl_timer = NULL;
        }
        show_toast("Downloaded (sim)");
    }
    sync_all_ui();
}

// -----------------------------------------------------------------------------
// View & Selection Transitions
// -----------------------------------------------------------------------------
static void load_item_for_view(int16_t vis_idx, GalleryViewMode target_view) {
    if (vis_idx < 0 || (uint16_t)vis_idx >= g_gal.visible_count) {
        g_gal.view = GAL_VIEW_GRID;
        g_gal.delete_confirm_open = false;
        g_gal.info_open = false;
        sync_all_ui();
        return;
    }

    g_gal.selected_index = vis_idx;
    const GalleryMediaItem &item = g_items[g_visible_indices[vis_idx]];
    g_gal.selected_id = item.id;
    g_gal.delete_confirm_open = false;
    g_gal.info_open = false;

    // Stop active playback timer on item switch
    if (sim_play_timer) {
        lv_timer_del(sim_play_timer);
        sim_play_timer = NULL;
    }
    if (sim_dl_timer) {
        lv_timer_del(sim_dl_timer);
        sim_dl_timer = NULL;
    }
    g_gal.download_state = GALLERY_UI_SIMULATION ? GAL_ACT_NONE : GAL_ACT_UNAVAILABLE;
    g_gal.download_pct = 0;

    if (target_view == GAL_VIEW_FULLSCREEN_PHOTO || target_view == GAL_VIEW_FULLSCREEN_VIDEO) {
        g_gal.view = item.is_video ? GAL_VIEW_FULLSCREEN_VIDEO : GAL_VIEW_FULLSCREEN_PHOTO;
        if (item.is_video) {
            g_gal.playback_dur_s = item.duration_s;
            g_gal.playback_pos_s = 0;
            g_gal.playback_state = GALLERY_UI_SIMULATION ? GAL_PLAY_READY : GAL_PLAY_UNAVAILABLE;
        } else {
            g_gal.playback_state = GAL_PLAY_IDLE;
        }
    } else {
        g_gal.view = target_view;
        g_gal.playback_state = item.is_video
            ? (GALLERY_UI_SIMULATION ? GAL_PLAY_READY : GAL_PLAY_UNAVAILABLE)
            : GAL_PLAY_IDLE;
    }
    sync_all_ui();
}

static void step_media(int delta) {
    if (g_gal.visible_count == 0) return;
    int16_t next = g_gal.selected_index + delta;
    if (next < 0 || next >= (int16_t)g_gal.visible_count) {
        return;
    }
    load_item_for_view(next, g_gal.view);
}

// -----------------------------------------------------------------------------
// UI Synchronization
// -----------------------------------------------------------------------------
static const char *playback_state_text(GalleryPlaybackState st) {
    switch (st) {
        case GAL_PLAY_LOADING:     return "LOADING";
        case GAL_PLAY_READY:       return "READY";
        case GAL_PLAY_PLAYING:     return "PLAYING";
        case GAL_PLAY_PAUSED:      return "PAUSED";
        case GAL_PLAY_SEEKING:     return "SEEKING";
        case GAL_PLAY_BUFFERING:   return "BUFFERING";
        case GAL_PLAY_ENDED:       return "ENDED";
        case GAL_PLAY_ERROR:       return "ERROR";
        case GAL_PLAY_UNAVAILABLE: return "UNAVAILABLE";
        default:                   return "IDLE";
    }
}

static void sync_header_ui() {
    bool wifi = (WiFi.status() == WL_CONNECTED);
    g_gal.wifi_connected = wifi;

    if (lbl_wifi_sym && lv_obj_is_valid(lbl_wifi_sym)) {
        lv_obj_set_style_text_color(lbl_wifi_sym,
            lv_color_hex(wifi ? 0x16A34A : 0x94A3B8), LV_PART_MAIN);
    }
    if (dot_wifi && lv_obj_is_valid(dot_wifi)) {
        lv_obj_set_style_bg_color(dot_wifi,
            lv_color_hex(wifi ? 0x16A34A : 0xDC2626), LV_PART_MAIN);
    }
    if (dot_gal && lv_obj_is_valid(dot_gal)) {
        uint32_t c = 0xDC2626;
        if (g_gal.conn_state == GAL_CONN_ONLINE) c = 0x16A34A;
        else if (g_gal.conn_state == GAL_CONN_LOADING) c = 0xF59E0B;
        lv_obj_set_style_bg_color(dot_gal, lv_color_hex(c), LV_PART_MAIN);
    }
    if (lbl_conn && lv_obj_is_valid(lbl_conn)) {
#if GALLERY_UI_SIMULATION
        lv_label_set_text(lbl_conn, "SIM");
        lv_obj_set_style_text_color(lbl_conn, lv_color_hex(0x2563EB), LV_PART_MAIN);
#else
        const char *txt = "OFFLINE";
        uint32_t col = 0xDC2626;
        if (g_gal.conn_state == GAL_CONN_ONLINE) { txt = "ONLINE"; col = 0x16A34A; }
        else if (g_gal.conn_state == GAL_CONN_LOADING) { txt = "LOADING"; col = 0xD97706; }
        else if (g_gal.conn_state == GAL_CONN_ERROR) { txt = "ERROR"; col = 0xDC2626; }
        lv_label_set_text(lbl_conn, txt);
        lv_obj_set_style_text_color(lbl_conn, lv_color_hex(col), LV_PART_MAIN);
#endif
    }
}

static void sync_toolbar_ui() {
    struct { lv_obj_t *btn; lv_obj_t *lbl; GalleryFilterMode mode; } filters[3] = {
        {btn_filter_all, lbl_filter_all, GAL_FILTER_ALL},
        {btn_filter_photos, lbl_filter_photos, GAL_FILTER_PHOTOS},
        {btn_filter_videos, lbl_filter_videos, GAL_FILTER_VIDEOS},
    };
    for (int i = 0; i < 3; i++) {
        if (!filters[i].btn || !lv_obj_is_valid(filters[i].btn)) continue;
        bool active = (g_gal.filter == filters[i].mode);
        lv_obj_set_style_bg_color(filters[i].btn,
            lv_color_hex(active ? 0x2563EB : 0xFFFFFF), LV_PART_MAIN);
        lv_obj_set_style_border_color(filters[i].btn,
            lv_color_hex(active ? 0x1D4ED8 : 0xCBD5E1), LV_PART_MAIN);
        if (filters[i].lbl && lv_obj_is_valid(filters[i].lbl)) {
            lv_obj_set_style_text_color(filters[i].lbl,
                lv_color_hex(active ? 0xFFFFFF : 0x0F172A), LV_PART_MAIN);
        }
    }

    if (btn_sync && lv_obj_is_valid(btn_sync)) {
        if (g_gal.sync_state == GAL_SYNC_SYNCING) {
            lv_obj_set_style_bg_color(btn_sync, lv_color_hex(0xDBEAFE), LV_PART_MAIN);
            if (lbl_sync) lv_label_set_text(lbl_sync, "SYNC..");
        } else {
            lv_obj_set_style_bg_color(btn_sync, lv_color_hex(0xEFF6FF), LV_PART_MAIN);
            if (lbl_sync) lv_label_set_text(lbl_sync, "SYNC");
        }
    }

    if (lbl_count && lv_obj_is_valid(lbl_count)) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%u", (unsigned)g_gal.visible_count);
        lv_label_set_text(lbl_count, buf);
    }
}

static void sync_grid_ui() {
    if (!grid_cont || !lv_obj_is_valid(grid_cont)) return;

    for (uint16_t c = 0; c < GALLERY_MAX_ITEMS; c++) {
        if (!grid_cards[c] || !lv_obj_is_valid(grid_cards[c])) continue;
        if (c < g_gal.visible_count) {
            const GalleryMediaItem &item = g_items[g_visible_indices[c]];
            lv_obj_clear_flag(grid_cards[c], LV_OBJ_FLAG_HIDDEN);

            bool selected = (item.id == g_gal.selected_id && g_gal.selected_id != 0);
            lv_obj_set_style_border_width(grid_cards[c], selected ? 2 : 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(grid_cards[c],
                lv_color_hex(selected ? 0x2563EB : 0xE2E8F0), LV_PART_MAIN);

            if (grid_thumbs[c]) {
                lv_obj_set_style_bg_color(grid_thumbs[c], lv_color_hex(item.thumb_color), LV_PART_MAIN);
            }
            if (grid_icons[c]) {
                lv_img_set_src(grid_icons[c], item.is_video ? &play_icon : &photo_icon);
                apply_img_recolor(grid_icons[c], 0x2563EB);
            }
            if (grid_dur_badges[c]) {
                if (item.is_video) {
                    char dbuf[12];
                    format_mmss(item.duration_s, dbuf, sizeof(dbuf));
                    lv_label_set_text(grid_dur_badges[c], dbuf);
                    lv_obj_clear_flag(grid_dur_badges[c], LV_OBJ_FLAG_HIDDEN);
                } else {
                    lv_obj_add_flag(grid_dur_badges[c], LV_OBJ_FLAG_HIDDEN);
                }
            }
            if (grid_dates[c]) {
                lv_label_set_text(grid_dates[c], item.datetime);
            }
        } else {
            lv_obj_add_flag(grid_cards[c], LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (empty_card && lv_obj_is_valid(empty_card)) {
        if (g_gal.visible_count == 0) {
            lv_obj_clear_flag(empty_card, LV_OBJ_FLAG_HIDDEN);
            const char *t = "No Media Available";
            const char *s = "Gallery offline";
            if (g_gal.conn_state == GAL_CONN_LOADING) {
                t = "Loading Media...";
                s = "Waiting for camera storage";
            } else if (g_gal.conn_state == GAL_CONN_ERROR) {
                t = "Media Loading Failed";
                s = "Check camera connection";
            } else if (g_gal.conn_state == GAL_CONN_OFFLINE && !GALLERY_UI_SIMULATION) {
                t = "Gallery Offline";
                s = "No camera media source linked";
            } else if (g_gal.filter == GAL_FILTER_PHOTOS) {
                t = "No Photos Available";
                s = "Switch filter or sync";
            } else if (g_gal.filter == GAL_FILTER_VIDEOS) {
                t = "No Videos Available";
                s = "Switch filter or sync";
            }
            if (lbl_empty_title) lv_label_set_text(lbl_empty_title, t);
            if (lbl_empty_sub) lv_label_set_text(lbl_empty_sub, s);
        } else {
            lv_obj_add_flag(empty_card, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void sync_preview_ui() {
    if (!preview_backdrop || !lv_obj_is_valid(preview_backdrop)) return;
    if (g_gal.view != GAL_VIEW_PREVIEW) {
        lv_obj_add_flag(preview_backdrop, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    const GalleryMediaItem *item = get_selected_item();
    if (!item) {
        g_gal.view = GAL_VIEW_GRID;
        lv_obj_add_flag(preview_backdrop, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_obj_clear_flag(preview_backdrop, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(preview_backdrop);

    char buf[48];
    snprintf(buf, sizeof(buf), "%d / %u", (int)(g_gal.selected_index + 1), (unsigned)g_gal.visible_count);
    if (pv_lbl_index) lv_label_set_text(pv_lbl_index, buf);

    if (pv_thumb_box) lv_obj_set_style_bg_color(pv_thumb_box, lv_color_hex(item->thumb_color), LV_PART_MAIN);
    if (pv_thumb_icon) {
        lv_img_set_src(pv_thumb_icon, item->is_video ? &play_icon : &photo_icon);
        apply_img_recolor(pv_thumb_icon, 0x2563EB);
    }
    if (pv_thumb_badge) {
        if (item->is_video) {
            char dbuf[12];
            format_mmss(item->duration_s, dbuf, sizeof(dbuf));
            lv_label_set_text(pv_thumb_badge, dbuf);
            lv_obj_clear_flag(pv_thumb_badge, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(pv_thumb_badge, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (pv_lbl_filename) lv_label_set_text(pv_lbl_filename, item->filename);
    if (pv_lbl_datetime) lv_label_set_text(pv_lbl_datetime, item->datetime);
    if (pv_lbl_res_size) {
        if (item->is_video) {
            char dbuf[12];
            format_mmss(item->duration_s, dbuf, sizeof(dbuf));
            snprintf(buf, sizeof(buf), "%s | %s | %s", item->resolution, item->size_str, dbuf);
        } else {
            snprintf(buf, sizeof(buf), "%s | %s", item->resolution, item->size_str);
        }
        lv_label_set_text(pv_lbl_res_size, buf);
    }

    // Boundary states for Prev / Next
    bool has_prev = (g_gal.selected_index > 0);
    bool has_next = ((uint16_t)(g_gal.selected_index + 1) < g_gal.visible_count);
    if (pv_btn_prev) {
        if (has_prev) lv_obj_clear_state(pv_btn_prev, LV_STATE_DISABLED);
        else lv_obj_add_state(pv_btn_prev, LV_STATE_DISABLED);
    }
    if (pv_btn_next) {
        if (has_next) lv_obj_clear_state(pv_btn_next, LV_STATE_DISABLED);
        else lv_obj_add_state(pv_btn_next, LV_STATE_DISABLED);
    }

    // Download state UI
    if (pv_lbl_download && pv_dl_bar) {
        if (g_gal.download_state == GAL_ACT_PROGRESS) {
            snprintf(buf, sizeof(buf), "%u%%", (unsigned)g_gal.download_pct);
            lv_label_set_text(pv_lbl_download, buf);
            lv_obj_clear_flag(pv_dl_bar, LV_OBJ_FLAG_HIDDEN);
            lv_bar_set_value(pv_dl_bar, g_gal.download_pct, LV_ANIM_OFF);
        } else if (g_gal.download_state == GAL_ACT_SUCCESS) {
            lv_label_set_text(pv_lbl_download, "SAVED");
            lv_obj_add_flag(pv_dl_bar, LV_OBJ_FLAG_HIDDEN);
        } else if (g_gal.download_state == GAL_ACT_FAILED) {
            lv_label_set_text(pv_lbl_download, "FAILED");
            lv_obj_add_flag(pv_dl_bar, LV_OBJ_FLAG_HIDDEN);
        } else if (g_gal.download_state == GAL_ACT_UNAVAILABLE) {
            lv_label_set_text(pv_lbl_download, "N/A");
            lv_obj_add_flag(pv_dl_bar, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_label_set_text(pv_lbl_download, "SAVE");
            lv_obj_add_flag(pv_dl_bar, LV_OBJ_FLAG_HIDDEN);
        }
    }

    if (confirm_panel) {
        if (g_gal.delete_confirm_open) {
            lv_obj_clear_flag(confirm_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(confirm_panel);
        } else {
            lv_obj_add_flag(confirm_panel, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (info_panel && info_lbl_body) {
        if (g_gal.info_open) {
            snprintf(buf, sizeof(buf), "%s\n%s  |  %s\nSize: %s",
                     item->filename, item->datetime, item->resolution, item->size_str);
            lv_label_set_text(info_lbl_body, buf);
            lv_obj_clear_flag(info_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(info_panel);
        } else {
            lv_obj_add_flag(info_panel, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void sync_playback_ui() {
    if (!fs_video_bar || !lv_obj_is_valid(fs_video_bar)) return;
    if (g_gal.view != GAL_VIEW_FULLSCREEN_VIDEO) return;

    if (fs_v_img_play) {
        lv_img_set_src(fs_v_img_play,
            (g_gal.playback_state == GAL_PLAY_PLAYING) ? &pause_icon : &play_icon);
        apply_img_recolor(fs_v_img_play, 0xFFFFFF);
    }
    if (fs_lbl_play_state) {
        lv_label_set_text(fs_lbl_play_state, playback_state_text(g_gal.playback_state));
    }
    if (fs_v_lbl_time) {
        char ebuf[10], tbuf[10], out[24];
        format_mmss(g_gal.playback_pos_s, ebuf, sizeof(ebuf));
        format_mmss(g_gal.playback_dur_s, tbuf, sizeof(tbuf));
        snprintf(out, sizeof(out), "%s/%s", ebuf, tbuf);
        lv_label_set_text(fs_v_lbl_time, out);
    }
    if (fs_v_slider_seek && !g_seeking_drag) {
        uint16_t max_s = (g_gal.playback_dur_s > 0) ? g_gal.playback_dur_s : 1;
        lv_slider_set_range(fs_v_slider_seek, 0, max_s);
        lv_slider_set_value(fs_v_slider_seek, g_gal.playback_pos_s, LV_ANIM_OFF);
    }
    if (fs_v_img_mute) {
        lv_img_set_src(fs_v_img_mute,
            (g_gal.muted || g_gal.volume_pct == 0) ? &mute_icon : &speaker_icon);
        apply_img_recolor(fs_v_img_mute, g_gal.muted ? 0xF87171 : 0xFFFFFF);
    }
    if (fs_v_slider_vol) {
        lv_slider_set_value(fs_v_slider_vol, g_gal.muted ? 0 : g_gal.volume_pct, LV_ANIM_OFF);
    }
}

static void sync_fullscreen_ui() {
    if (!fs_viewer || !lv_obj_is_valid(fs_viewer)) return;
    bool is_fs = (g_gal.view == GAL_VIEW_FULLSCREEN_PHOTO || g_gal.view == GAL_VIEW_FULLSCREEN_VIDEO);
    if (!is_fs) {
        lv_obj_add_flag(fs_viewer, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    const GalleryMediaItem *item = get_selected_item();
    if (!item) {
        g_gal.view = GAL_VIEW_GRID;
        lv_obj_add_flag(fs_viewer, LV_OBJ_FLAG_HIDDEN);
        return;
    }

    lv_obj_clear_flag(fs_viewer, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(fs_viewer);

    char buf[48];
    snprintf(buf, sizeof(buf), "%d / %u", (int)(g_gal.selected_index + 1), (unsigned)g_gal.visible_count);
    if (fs_lbl_index) lv_label_set_text(fs_lbl_index, buf);

    if (fs_media_box) lv_obj_set_style_bg_color(fs_media_box, lv_color_hex(0x1E293B), LV_PART_MAIN);
    if (fs_media_icon) {
        lv_img_set_src(fs_media_icon, item->is_video ? &play_icon : &photo_icon);
        apply_img_recolor(fs_media_icon, item->is_video ? 0x60A5FA : 0x93C5FD);
    }
    if (fs_lbl_media_name) lv_label_set_text(fs_lbl_media_name, item->filename);

    bool has_prev = (g_gal.selected_index > 0);
    bool has_next = ((uint16_t)(g_gal.selected_index + 1) < g_gal.visible_count);
    if (fs_btn_prev) {
        if (has_prev) lv_obj_clear_state(fs_btn_prev, LV_STATE_DISABLED);
        else lv_obj_add_state(fs_btn_prev, LV_STATE_DISABLED);
    }
    if (fs_btn_next) {
        if (has_next) lv_obj_clear_state(fs_btn_next, LV_STATE_DISABLED);
        else lv_obj_add_state(fs_btn_next, LV_STATE_DISABLED);
    }

    if (item->is_video) {
        if (fs_photo_bar) lv_obj_add_flag(fs_photo_bar, LV_OBJ_FLAG_HIDDEN);
        if (fs_video_bar) lv_obj_clear_flag(fs_video_bar, LV_OBJ_FLAG_HIDDEN);
        if (fs_btn_exit) lv_obj_clear_flag(fs_btn_exit, LV_OBJ_FLAG_HIDDEN);
        if (fs_lbl_play_state) lv_obj_clear_flag(fs_lbl_play_state, LV_OBJ_FLAG_HIDDEN);
        sync_playback_ui();
    } else {
        if (fs_video_bar) lv_obj_add_flag(fs_video_bar, LV_OBJ_FLAG_HIDDEN);
        if (fs_photo_bar) lv_obj_clear_flag(fs_photo_bar, LV_OBJ_FLAG_HIDDEN);
        if (fs_btn_exit) lv_obj_add_flag(fs_btn_exit, LV_OBJ_FLAG_HIDDEN);
        if (fs_lbl_play_state) lv_obj_add_flag(fs_lbl_play_state, LV_OBJ_FLAG_HIDDEN);
    }

    if (confirm_panel) {
        if (g_gal.delete_confirm_open) {
            lv_obj_clear_flag(confirm_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(confirm_panel);
        } else {
            lv_obj_add_flag(confirm_panel, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (info_panel && info_lbl_body) {
        if (g_gal.info_open) {
            snprintf(buf, sizeof(buf), "%s\n%s  |  %s\nSize: %s",
                     item->filename, item->datetime, item->resolution, item->size_str);
            lv_label_set_text(info_lbl_body, buf);
            lv_obj_clear_flag(info_panel, LV_OBJ_FLAG_HIDDEN);
            lv_obj_move_foreground(info_panel);
        } else {
            lv_obj_add_flag(info_panel, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

static void sync_all_ui() {
    rebuild_visible_list();
    sync_header_ui();
    sync_toolbar_ui();
    sync_grid_ui();
    sync_preview_ui();
    sync_fullscreen_ui();
}

// -----------------------------------------------------------------------------
// LVGL Event Callbacks
// -----------------------------------------------------------------------------
static void apps_back_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        ui_switch_to(SCREEN_APPS);
    }
}

static void nav_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        ScreenId target = (ScreenId)(uintptr_t)lv_event_get_user_data(e);
        ui_switch_to(target);
    }
}

static void filter_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        GalleryFilterMode f = (GalleryFilterMode)(uintptr_t)lv_event_get_user_data(e);
        g_gal.filter = f;
        g_gal.selected_id = 0;
        g_gal.selected_index = -1;
        sync_all_ui();
    }
}

static void sync_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
#if GALLERY_UI_SIMULATION
    if (g_gal.sync_state == GAL_SYNC_SYNCING) return;
    g_gal.sync_state = GAL_SYNC_SYNCING;
    sync_toolbar_ui();
    if (sim_sync_timer) lv_timer_del(sim_sync_timer);
    sim_sync_timer = lv_timer_create(sim_sync_timer_cb, 900, NULL);
    lv_timer_set_repeat_count(sim_sync_timer, 1);
#else
    g_gal.sync_state = GAL_SYNC_UNAVAILABLE;
    show_toast("Sync unavailable");
    sync_toolbar_ui();
#endif
}

static void grid_card_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    uint16_t card_idx = (uint16_t)(uintptr_t)lv_event_get_user_data(e);
    if (card_idx < g_gal.visible_count) {
        load_item_for_view((int16_t)card_idx, GAL_VIEW_PREVIEW);
    }
}

static void prev_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) step_media(-1);
}

static void next_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) step_media(1);
}

static void pv_close_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        g_gal.view = GAL_VIEW_GRID;
        g_gal.delete_confirm_open = false;
        g_gal.info_open = false;
        sync_all_ui();
    }
}

static void pv_fullscreen_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const GalleryMediaItem *item = get_selected_item();
    if (!item) return;
    load_item_for_view(g_gal.selected_index,
        item->is_video ? GAL_VIEW_FULLSCREEN_VIDEO : GAL_VIEW_FULLSCREEN_PHOTO);
}

static void fs_close_to_preview_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if (sim_play_timer) {
        lv_timer_del(sim_play_timer);
        sim_play_timer = NULL;
    }
    g_gal.view = GAL_VIEW_PREVIEW;
    g_gal.delete_confirm_open = false;
    g_gal.info_open = false;
    sync_all_ui();
}

static void delete_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    if (!get_selected_item()) return;
    g_gal.info_open = false;
    g_gal.delete_confirm_open = true;
    sync_all_ui();
}

static void confirm_yes_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    g_gal.delete_confirm_open = false;
#if GALLERY_UI_SIMULATION
    if (g_gal.selected_index >= 0 && (uint16_t)g_gal.selected_index < g_gal.visible_count) {
        uint16_t raw = g_visible_indices[g_gal.selected_index];
        g_items[raw].deleted = true;
        if (sim_play_timer) {
            lv_timer_del(sim_play_timer);
            sim_play_timer = NULL;
        }
        rebuild_visible_list();
        if (g_gal.visible_count == 0) {
            g_gal.view = GAL_VIEW_GRID;
        } else {
            int16_t nxt = g_gal.selected_index;
            if (nxt < 0) nxt = 0;
            if ((uint16_t)nxt >= g_gal.visible_count) nxt = (int16_t)(g_gal.visible_count - 1);
            load_item_for_view(nxt, g_gal.view);
        }
        show_toast("Deleted (sim)");
    }
#else
    show_toast("Delete unavailable");
#endif
    sync_all_ui();
}

static void confirm_no_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        g_gal.delete_confirm_open = false;
        sync_all_ui();
    }
}

static void download_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
#if GALLERY_UI_SIMULATION
    if (g_gal.download_state == GAL_ACT_PROGRESS) return;
    g_gal.download_state = GAL_ACT_PROGRESS;
    g_gal.download_pct = 25;
    if (sim_dl_timer) lv_timer_del(sim_dl_timer);
    sim_dl_timer = lv_timer_create(sim_dl_timer_cb, 350, NULL);
    sync_preview_ui();
#else
    g_gal.download_state = GAL_ACT_UNAVAILABLE;
    show_toast("Download unavailable");
    sync_preview_ui();
#endif
}

static void info_btn_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    g_gal.delete_confirm_open = false;
    g_gal.info_open = !g_gal.info_open;
    sync_all_ui();
}

static void info_close_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        g_gal.info_open = false;
        sync_all_ui();
    }
}

static void video_play_pause_cb(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
#if GALLERY_UI_SIMULATION
    if (g_gal.playback_state == GAL_PLAY_PLAYING) {
        g_gal.playback_state = GAL_PLAY_PAUSED;
        if (sim_play_timer) {
            lv_timer_del(sim_play_timer);
            sim_play_timer = NULL;
        }
    } else {
        if (g_gal.playback_state == GAL_PLAY_ENDED) {
            g_gal.playback_pos_s = 0;
        }
        g_gal.playback_state = GAL_PLAY_PLAYING;
        if (!sim_play_timer) {
            sim_play_timer = lv_timer_create(sim_play_timer_cb, 1000, NULL);
        }
    }
    sync_playback_ui();
#else
    g_gal.playback_state = GAL_PLAY_UNAVAILABLE;
    show_toast("Playback unavailable");
    sync_playback_ui();
#endif
}

static void video_seek_cb(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *sl = lv_event_get_target(e);
    if (code == LV_EVENT_PRESSING) {
        g_seeking_drag = true;
        g_gal.playback_state = GAL_PLAY_SEEKING;
    } else if (code == LV_EVENT_VALUE_CHANGED || code == LV_EVENT_RELEASED) {
        int32_t v = lv_slider_get_value(sl);
        if (v < 0) v = 0;
        if (v > g_gal.playback_dur_s) v = g_gal.playback_dur_s;
        g_gal.playback_pos_s = (uint16_t)v;
        if (code == LV_EVENT_RELEASED) {
            g_seeking_drag = false;
            g_gal.playback_state = sim_play_timer ? GAL_PLAY_PLAYING : GAL_PLAY_PAUSED;
        }
        sync_playback_ui();
    }
}

static void video_mute_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        g_gal.muted = !g_gal.muted;
        sync_playback_ui();
    }
}

static void video_vol_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
        int32_t v = lv_slider_get_value(lv_event_get_target(e));
        if (v < 0) v = 0;
        if (v > 100) v = 100;
        g_gal.volume_pct = (uint8_t)v;
        g_gal.muted = (v == 0);
        sync_playback_ui();
    }
}

// -----------------------------------------------------------------------------
// Screen Lifecycle: Create & Destroy
// -----------------------------------------------------------------------------
lv_obj_t *ui_gallery_create() {
    init_media_store();

    scr_gallery = lv_obj_create(NULL);
    lv_obj_set_size(scr_gallery, 320, 240);
    lv_obj_set_style_bg_color(scr_gallery, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(scr_gallery, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(scr_gallery, 0, LV_PART_MAIN);
    lv_obj_clear_flag(scr_gallery, LV_OBJ_FLAG_SCROLLABLE);

    // Root Glass Container (312x232 at (4,4))
    glass_root = lv_obj_create(scr_gallery);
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

    // 1. Header (y=2..24)
    btn_apps_back = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_apps_back, 4, 2);
    lv_obj_set_size(btn_apps_back, 54, 21);
    style_standard_btn(btn_apps_back, 0xFFFFFF, 0xE2E8F0, 0xE2E8F0, 5, 2);
    lv_obj_add_event_cb(btn_apps_back, apps_back_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl_back = lv_label_create(btn_apps_back);
    lv_label_set_text(lbl_back, "< APPS");
    lv_obj_set_style_text_font(lbl_back, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_back, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_center(lbl_back);

    lv_obj_t *lbl_title = lv_label_create(glass_root);
    lv_label_set_text(lbl_title, "GALLERY");
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_pos(lbl_title, 114, 4);

    lv_obj_t *title_ul = lv_obj_create(glass_root);
    lv_obj_set_pos(title_ul, 114, 20);
    lv_obj_set_size(title_ul, 56, 2);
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

    dot_gal = lv_obj_create(glass_root);
    lv_obj_set_pos(dot_gal, 240, 9);
    lv_obj_set_size(dot_gal, 6, 6);
    lv_obj_set_style_radius(dot_gal, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_width(dot_gal, 0, LV_PART_MAIN);

    lbl_conn = lv_label_create(glass_root);
    lv_obj_set_pos(lbl_conn, 249, 6);
    lv_obj_set_style_text_font(lbl_conn, &lv_font_montserrat_10, LV_PART_MAIN);

    lv_obj_t *hdr_sep = lv_obj_create(glass_root);
    lv_obj_set_pos(hdr_sep, 4, 24);
    lv_obj_set_size(hdr_sep, 304, 1);
    lv_obj_set_style_bg_color(hdr_sep, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_border_width(hdr_sep, 0, LV_PART_MAIN);

    // 2. Filter & Sync Toolbar (y=28..50)
    auto make_filter_btn = [&](int x, int w, const char *txt, GalleryFilterMode mode, lv_obj_t **out_lbl) {
        lv_obj_t *b = lv_btn_create(glass_root);
        lv_obj_set_pos(b, x, 28);
        lv_obj_set_size(b, w, 22);
        style_standard_btn(b, 0xFFFFFF, 0xDBEAFE, 0xCBD5E1, 6, 2);
        lv_obj_add_event_cb(b, filter_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)mode);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, txt);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_center(l);
        *out_lbl = l;
        return b;
    };
    btn_filter_all = make_filter_btn(4, 42, "ALL", GAL_FILTER_ALL, &lbl_filter_all);
    btn_filter_photos = make_filter_btn(50, 56, "PHOTOS", GAL_FILTER_PHOTOS, &lbl_filter_photos);
    btn_filter_videos = make_filter_btn(110, 56, "VIDEOS", GAL_FILTER_VIDEOS, &lbl_filter_videos);

    btn_sync = lv_btn_create(glass_root);
    lv_obj_set_pos(btn_sync, 174, 28);
    lv_obj_set_size(btn_sync, 64, 22);
    style_standard_btn(btn_sync, 0xEFF6FF, 0xDBEAFE, 0xBFDBFE, 6, 2);
    lv_obj_add_event_cb(btn_sync, sync_btn_cb, LV_EVENT_CLICKED, NULL);
    img_sync = lv_img_create(btn_sync);
    lv_img_set_src(img_sync, &sync_icon);
    setup_icon_for_btn(img_sync, 0x2563EB, 0x1D4ED8);
    lv_obj_align(img_sync, LV_ALIGN_LEFT_MID, 5, 0);
    lbl_sync = lv_label_create(btn_sync);
    lv_label_set_text(lbl_sync, "SYNC");
    lv_obj_set_style_text_font(lbl_sync, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_sync, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_align(lbl_sync, LV_ALIGN_RIGHT_MID, -6, 0);

    lbl_count = lv_label_create(glass_root);
    lv_obj_set_pos(lbl_count, 246, 33);
    lv_obj_set_size(lbl_count, 60, 14);
    lv_obj_set_style_text_align(lbl_count, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_count, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_count, lv_color_hex(0x64748B), LV_PART_MAIN);

    // 3. 4-Column Scrollable Media Grid (x=4, y=54, w=304, h=140)
    grid_cont = lv_obj_create(glass_root);
    lv_obj_set_pos(grid_cont, 4, 54);
    lv_obj_set_size(grid_cont, 304, 140);
    lv_obj_set_style_bg_opa(grid_cont, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(grid_cont, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(grid_cont, 2, LV_PART_MAIN);
    lv_obj_set_scroll_dir(grid_cont, LV_DIR_VER);

    for (uint16_t c = 0; c < GALLERY_MAX_ITEMS; c++) {
        int col = c % 4;
        int row = c / 4;
        lv_obj_t *card = lv_btn_create(grid_cont);
        lv_obj_set_pos(card, col * 74, row * 66);
        lv_obj_set_size(card, 70, 62);
        style_standard_btn(card, 0xFFFFFF, 0xEFF6FF, 0xE2E8F0, 8, 2);
        lv_obj_add_event_cb(card, grid_card_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)c);

        lv_obj_t *thumb = lv_obj_create(card);
        lv_obj_set_pos(thumb, 4, 4);
        lv_obj_set_size(thumb, 60, 38);
        lv_obj_set_style_radius(thumb, 6, LV_PART_MAIN);
        lv_obj_set_style_border_width(thumb, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(thumb, 0, LV_PART_MAIN);
        lv_obj_clear_flag(thumb, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *ico = lv_img_create(thumb);
        lv_img_set_src(ico, &photo_icon);
        lv_obj_center(ico);
        lv_obj_clear_flag(ico, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *badge = lv_label_create(thumb);
        lv_obj_set_style_bg_color(badge, lv_color_hex(0x0F172A), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(badge, LV_OPA_80, LV_PART_MAIN);
        lv_obj_set_style_text_color(badge, lv_color_white(), LV_PART_MAIN);
        lv_obj_set_style_text_font(badge, &lv_font_montserrat_8, LV_PART_MAIN);
        lv_obj_set_style_radius(badge, 3, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(badge, 3, LV_PART_MAIN);
        lv_obj_align(badge, LV_ALIGN_BOTTOM_RIGHT, -2, -2);
        lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);

        lv_obj_t *dt = lv_label_create(card);
        lv_obj_set_pos(dt, 2, 46);
        lv_obj_set_size(dt, 64, 12);
        lv_obj_set_style_text_align(dt, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_style_text_font(dt, &lv_font_montserrat_8, LV_PART_MAIN);
        lv_obj_set_style_text_color(dt, lv_color_hex(0x475569), LV_PART_MAIN);
        lv_label_set_long_mode(dt, LV_LABEL_LONG_CLIP);

        grid_cards[c] = card;
        grid_thumbs[c] = thumb;
        grid_icons[c] = ico;
        grid_dur_badges[c] = badge;
        grid_dates[c] = dt;
    }

    // Empty / Offline State Card
    empty_card = lv_obj_create(grid_cont);
    lv_obj_set_size(empty_card, 240, 84);
    lv_obj_center(empty_card);
    lv_obj_set_style_bg_color(empty_card, lv_color_hex(0xF8FAFC), LV_PART_MAIN);
    lv_obj_set_style_radius(empty_card, 10, LV_PART_MAIN);
    lv_obj_set_style_border_width(empty_card, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(empty_card, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_clear_flag(empty_card, LV_OBJ_FLAG_SCROLLABLE);

    lbl_empty_title = lv_label_create(empty_card);
    lv_obj_set_style_text_font(lbl_empty_title, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_empty_title, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_align(lbl_empty_title, LV_ALIGN_TOP_MID, 0, 14);

    lbl_empty_sub = lv_label_create(empty_card);
    lv_obj_set_style_text_font(lbl_empty_sub, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_empty_sub, lv_color_hex(0x64748B), LV_PART_MAIN);
    lv_obj_align(lbl_empty_sub, LV_ALIGN_BOTTOM_MID, 0, -14);

    // 4. Bottom Navigation Row (y=199, 3 x 96x26 matching Rover & Camera)
    const struct { const char *name; const lv_img_dsc_t *ico; ScreenId scr; } k_nav[3] = {
        {"CAMERA", &camera_icon, SCREEN_CAMERA},
        {"ROVER",  &rover_icon,  SCREEN_ROVER},
        {"ARM",    &arm_icon,    SCREEN_ARM}
    };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *nb = lv_btn_create(glass_root);
        lv_obj_set_pos(nb, 4 + i * 104, 199);
        lv_obj_set_size(nb, 96, 26);
        style_standard_btn(nb, 0xEFF6FF, 0x1D4ED8, 0xBFDBFE, 8, 3);
        lv_obj_add_event_cb(nb, nav_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)k_nav[i].scr);

        lv_obj_t *nimg = lv_img_create(nb);
        lv_img_set_src(nimg, k_nav[i].ico);
        lv_img_set_zoom(nimg, 180);
        lv_obj_align(nimg, LV_ALIGN_LEFT_MID, 4, 0);
        lv_obj_clear_flag(nimg, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *nlbl = lv_label_create(nb);
        lv_label_set_text(nlbl, k_nav[i].name);
        lv_obj_set_style_text_font(nlbl, &lv_font_montserrat_10, LV_PART_MAIN);
        lv_obj_set_style_text_color(nlbl, lv_color_hex(0x0F172A), LV_PART_MAIN);
        lv_obj_set_style_text_color(nlbl, lv_color_white(), LV_STATE_PRESSED);
        lv_obj_align(nlbl, LV_ALIGN_LEFT_MID, 34, 0);
        nav_btns[i] = nb;
    }

    // 5. Preview Overlay (GAL-1C)
    preview_backdrop = lv_obj_create(scr_gallery);
    lv_obj_set_pos(preview_backdrop, 0, 0);
    lv_obj_set_size(preview_backdrop, 320, 240);
    lv_obj_set_style_bg_color(preview_backdrop, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(preview_backdrop, LV_OPA_50, LV_PART_MAIN);
    lv_obj_set_style_border_width(preview_backdrop, 0, LV_PART_MAIN);
    lv_obj_clear_flag(preview_backdrop, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(preview_backdrop, LV_OBJ_FLAG_HIDDEN);

    preview_card = lv_obj_create(preview_backdrop);
    lv_obj_set_size(preview_card, 294, 198);
    lv_obj_center(preview_card);
    lv_obj_set_style_bg_color(preview_card, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_radius(preview_card, 12, LV_PART_MAIN);
    lv_obj_set_style_border_width(preview_card, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(preview_card, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(preview_card, 8, LV_PART_MAIN);
    lv_obj_set_style_pad_all(preview_card, 0, LV_PART_MAIN);
    lv_obj_clear_flag(preview_card, LV_OBJ_FLAG_SCROLLABLE);

    pv_lbl_index = lv_label_create(preview_card);
    lv_obj_set_pos(pv_lbl_index, 12, 9);
    lv_obj_set_style_text_font(pv_lbl_index, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(pv_lbl_index, lv_color_hex(0x475569), LV_PART_MAIN);

    pv_btn_fs = lv_btn_create(preview_card);
    lv_obj_set_pos(pv_btn_fs, 232, 6);
    lv_obj_set_size(pv_btn_fs, 26, 24);
    style_standard_btn(pv_btn_fs, 0xEFF6FF, 0x2563EB, 0xBFDBFE, 6, 2);
    lv_obj_add_event_cb(pv_btn_fs, pv_fullscreen_cb, LV_EVENT_CLICKED, NULL);
    pv_img_fs = lv_img_create(pv_btn_fs);
    lv_img_set_src(pv_img_fs, &fullscreen_icon);
    setup_icon_for_btn(pv_img_fs, 0x2563EB, 0xFFFFFF);
    lv_obj_center(pv_img_fs);

    pv_btn_close = lv_btn_create(preview_card);
    lv_obj_set_pos(pv_btn_close, 262, 6);
    lv_obj_set_size(pv_btn_close, 26, 24);
    style_standard_btn(pv_btn_close, 0xF8FAFC, 0xE2E8F0, 0xCBD5E1, 6, 2);
    lv_obj_add_event_cb(pv_btn_close, pv_close_cb, LV_EVENT_CLICKED, NULL);
    pv_img_close = lv_img_create(pv_btn_close);
    lv_img_set_src(pv_img_close, &keyboard_close_icon);
    setup_icon_for_btn(pv_img_close, 0x0F172A, 0x0F172A);
    lv_obj_center(pv_img_close);

    pv_thumb_box = lv_obj_create(preview_card);
    lv_obj_set_pos(pv_thumb_box, 42, 34);
    lv_obj_set_size(pv_thumb_box, 210, 82);
    lv_obj_set_style_radius(pv_thumb_box, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(pv_thumb_box, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(pv_thumb_box, lv_color_hex(0xCBD5E1), LV_PART_MAIN);
    lv_obj_clear_flag(pv_thumb_box, LV_OBJ_FLAG_SCROLLABLE);

    pv_thumb_icon = lv_img_create(pv_thumb_box);
    lv_obj_center(pv_thumb_icon);

    pv_thumb_badge = lv_label_create(pv_thumb_box);
    lv_obj_set_style_bg_color(pv_thumb_badge, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pv_thumb_badge, LV_OPA_80, LV_PART_MAIN);
    lv_obj_set_style_text_color(pv_thumb_badge, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_text_font(pv_thumb_badge, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_radius(pv_thumb_badge, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_hor(pv_thumb_badge, 4, LV_PART_MAIN);
    lv_obj_align(pv_thumb_badge, LV_ALIGN_BOTTOM_RIGHT, -4, -4);

    // Circular Prev/Next (Camera/Rover style)
    pv_btn_prev = lv_btn_create(preview_card);
    lv_obj_set_pos(pv_btn_prev, 8, 62);
    lv_obj_set_size(pv_btn_prev, 26, 26);
    style_standard_btn(pv_btn_prev, 0xFFFFFF, 0x1D4ED8, 0xBFDBFE, LV_RADIUS_CIRCLE, 3);
    lv_obj_add_event_cb(pv_btn_prev, prev_btn_cb, LV_EVENT_CLICKED, NULL);
    pv_img_prev = lv_img_create(pv_btn_prev);
    lv_img_set_src(pv_img_prev, &camera_left_icon);
    setup_icon_for_btn(pv_img_prev, 0x2563EB, 0xFFFFFF);
    lv_obj_center(pv_img_prev);

    pv_btn_next = lv_btn_create(preview_card);
    lv_obj_set_pos(pv_btn_next, 260, 62);
    lv_obj_set_size(pv_btn_next, 26, 26);
    style_standard_btn(pv_btn_next, 0xFFFFFF, 0x1D4ED8, 0xBFDBFE, LV_RADIUS_CIRCLE, 3);
    lv_obj_add_event_cb(pv_btn_next, next_btn_cb, LV_EVENT_CLICKED, NULL);
    pv_img_next = lv_img_create(pv_btn_next);
    lv_img_set_src(pv_img_next, &camera_right_icon);
    setup_icon_for_btn(pv_img_next, 0x2563EB, 0xFFFFFF);
    lv_obj_center(pv_img_next);

    // Metadata rows
    pv_lbl_filename = lv_label_create(preview_card);
    lv_obj_set_pos(pv_lbl_filename, 12, 120);
    lv_obj_set_size(pv_lbl_filename, 270, 14);
    lv_obj_set_style_text_font(pv_lbl_filename, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(pv_lbl_filename, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_label_set_long_mode(pv_lbl_filename, LV_LABEL_LONG_CLIP);

    lv_obj_t *pv_ico_cal = lv_img_create(preview_card);
    lv_img_set_src(pv_ico_cal, &calendar_icon);
    apply_img_recolor(pv_ico_cal, 0x64748B);
    lv_obj_set_pos(pv_ico_cal, 12, 136);
    pv_lbl_datetime = lv_label_create(preview_card);
    lv_obj_set_pos(pv_lbl_datetime, 30, 137);
    lv_obj_set_style_text_font(pv_lbl_datetime, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(pv_lbl_datetime, lv_color_hex(0x475569), LV_PART_MAIN);

    lv_obj_t *pv_ico_res = lv_img_create(preview_card);
    lv_img_set_src(pv_ico_res, &resolution_icon);
    apply_img_recolor(pv_ico_res, 0x64748B);
    lv_obj_set_pos(pv_ico_res, 120, 136);
    pv_lbl_res_size = lv_label_create(preview_card);
    lv_obj_set_pos(pv_lbl_res_size, 138, 137);
    lv_obj_set_style_text_font(pv_lbl_res_size, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(pv_lbl_res_size, lv_color_hex(0x475569), LV_PART_MAIN);

    // Preview Action Buttons: DELETE | DOWNLOAD | INFO
    pv_btn_delete = lv_btn_create(preview_card);
    lv_obj_set_pos(pv_btn_delete, 12, 158);
    lv_obj_set_size(pv_btn_delete, 76, 28);
    style_standard_btn(pv_btn_delete, 0xFEE2E2, 0xDC2626, 0xFCA5A5, 7, 2);
    lv_obj_add_event_cb(pv_btn_delete, delete_btn_cb, LV_EVENT_CLICKED, NULL);
    pv_img_delete = lv_img_create(pv_btn_delete);
    lv_img_set_src(pv_img_delete, &trash_icon);
    setup_icon_for_btn(pv_img_delete, 0xDC2626, 0xFFFFFF);
    lv_obj_align(pv_img_delete, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_t *lbl_del = lv_label_create(pv_btn_delete);
    lv_label_set_text(lbl_del, "DEL");
    lv_obj_set_style_text_font(lbl_del, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_del, lv_color_hex(0xDC2626), LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_del, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_align(lbl_del, LV_ALIGN_RIGHT_MID, -8, 0);

    pv_btn_download = lv_btn_create(preview_card);
    lv_obj_set_pos(pv_btn_download, 96, 158);
    lv_obj_set_size(pv_btn_download, 98, 28);
    style_standard_btn(pv_btn_download, 0xEFF6FF, 0x2563EB, 0xBFDBFE, 7, 2);
    lv_obj_add_event_cb(pv_btn_download, download_btn_cb, LV_EVENT_CLICKED, NULL);
    pv_img_download = lv_img_create(pv_btn_download);
    lv_img_set_src(pv_img_download, &download_icon);
    setup_icon_for_btn(pv_img_download, 0x2563EB, 0xFFFFFF);
    lv_obj_align(pv_img_download, LV_ALIGN_LEFT_MID, 8, 0);
    pv_lbl_download = lv_label_create(pv_btn_download);
    lv_label_set_text(pv_lbl_download, "SAVE");
    lv_obj_set_style_text_font(pv_lbl_download, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(pv_lbl_download, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_set_style_text_color(pv_lbl_download, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_align(pv_lbl_download, LV_ALIGN_RIGHT_MID, -10, 0);

    pv_dl_bar = lv_bar_create(preview_card);
    lv_obj_set_pos(pv_dl_bar, 96, 188);
    lv_obj_set_size(pv_dl_bar, 98, 4);
    lv_bar_set_range(pv_dl_bar, 0, 100);
    lv_obj_add_flag(pv_dl_bar, LV_OBJ_FLAG_HIDDEN);

    pv_btn_info = lv_btn_create(preview_card);
    lv_obj_set_pos(pv_btn_info, 202, 158);
    lv_obj_set_size(pv_btn_info, 80, 28);
    style_standard_btn(pv_btn_info, 0xFFFFFF, 0x2563EB, 0xCBD5E1, 7, 2);
    lv_obj_add_event_cb(pv_btn_info, info_btn_cb, LV_EVENT_CLICKED, NULL);
    pv_img_info = lv_img_create(pv_btn_info);
    lv_img_set_src(pv_img_info, &info_icon);
    setup_icon_for_btn(pv_img_info, 0x2563EB, 0xFFFFFF);
    lv_obj_align(pv_img_info, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_t *lbl_inf = lv_label_create(pv_btn_info);
    lv_label_set_text(lbl_inf, "INFO");
    lv_obj_set_style_text_font(lbl_inf, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_inf, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl_inf, lv_color_white(), LV_STATE_PRESSED);
    lv_obj_align(lbl_inf, LV_ALIGN_RIGHT_MID, -10, 0);

    // 6. Fullscreen Photo & Video Viewer (GAL-1D / GAL-1E)
    fs_viewer = lv_obj_create(scr_gallery);
    lv_obj_set_pos(fs_viewer, 0, 0);
    lv_obj_set_size(fs_viewer, 320, 240);
    lv_obj_set_style_bg_color(fs_viewer, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(fs_viewer, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_viewer, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(fs_viewer, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_viewer, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_viewer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(fs_viewer, LV_OBJ_FLAG_HIDDEN);

    // Top-left Close (returns to Preview)
    fs_btn_close = lv_btn_create(fs_viewer);
    lv_obj_set_pos(fs_btn_close, 8, 6);
    lv_obj_set_size(fs_btn_close, 28, 26);
    style_standard_btn(fs_btn_close, 0x1E293B, 0x334155, 0x475569, 6, 2);
    lv_obj_add_event_cb(fs_btn_close, fs_close_to_preview_cb, LV_EVENT_CLICKED, NULL);
    fs_img_close = lv_img_create(fs_btn_close);
    lv_img_set_src(fs_img_close, &keyboard_close_icon);
    setup_icon_for_btn(fs_img_close, 0xFFFFFF, 0xFFFFFF);
    lv_obj_center(fs_img_close);

    // Top-right Index + Exit Fullscreen (Video)
    fs_lbl_index = lv_label_create(fs_viewer);
    lv_obj_set_pos(fs_lbl_index, 224, 11);
    lv_obj_set_size(fs_lbl_index, 54, 14);
    lv_obj_set_style_text_align(fs_lbl_index, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_style_text_font(fs_lbl_index, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_lbl_index, lv_color_white(), LV_PART_MAIN);

    fs_btn_exit = lv_btn_create(fs_viewer);
    lv_obj_set_pos(fs_btn_exit, 284, 6);
    lv_obj_set_size(fs_btn_exit, 28, 26);
    style_standard_btn(fs_btn_exit, 0x1E293B, 0x2563EB, 0x475569, 6, 2);
    lv_obj_add_event_cb(fs_btn_exit, fs_close_to_preview_cb, LV_EVENT_CLICKED, NULL);
    fs_img_exit = lv_img_create(fs_btn_exit);
    lv_img_set_src(fs_img_exit, &exit_fullscreen_icon);
    setup_icon_for_btn(fs_img_exit, 0xFFFFFF, 0xFFFFFF);
    lv_obj_center(fs_img_exit);

    // Aspect-preserving Center Media Box
    fs_media_box = lv_obj_create(fs_viewer);
    lv_obj_set_pos(fs_media_box, 48, 38);
    lv_obj_set_size(fs_media_box, 224, 142);
    lv_obj_set_style_radius(fs_media_box, 8, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_media_box, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(fs_media_box, lv_color_hex(0x334155), LV_PART_MAIN);
    lv_obj_clear_flag(fs_media_box, LV_OBJ_FLAG_SCROLLABLE);

    fs_media_icon = lv_img_create(fs_media_box);
    lv_obj_align(fs_media_icon, LV_ALIGN_CENTER, 0, -10);

    fs_lbl_media_name = lv_label_create(fs_media_box);
    lv_obj_set_style_text_font(fs_lbl_media_name, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_lbl_media_name, lv_color_hex(0xE2E8F0), LV_PART_MAIN);
    lv_obj_align(fs_lbl_media_name, LV_ALIGN_BOTTOM_MID, 0, -8);

    fs_lbl_play_state = lv_label_create(fs_media_box);
    lv_obj_set_style_text_font(fs_lbl_play_state, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_lbl_play_state, lv_color_hex(0x93C5FD), LV_PART_MAIN);
    lv_obj_align(fs_lbl_play_state, LV_ALIGN_TOP_MID, 0, 6);

    // Circular Prev / Next in Fullscreen
    fs_btn_prev = lv_btn_create(fs_viewer);
    lv_obj_set_pos(fs_btn_prev, 8, 96);
    lv_obj_set_size(fs_btn_prev, 30, 30);
    style_standard_btn(fs_btn_prev, 0xFFFFFF, 0x1D4ED8, 0xBFDBFE, LV_RADIUS_CIRCLE, 3);
    lv_obj_add_event_cb(fs_btn_prev, prev_btn_cb, LV_EVENT_CLICKED, NULL);
    fs_img_prev = lv_img_create(fs_btn_prev);
    lv_img_set_src(fs_img_prev, &camera_left_icon);
    setup_icon_for_btn(fs_img_prev, 0x2563EB, 0xFFFFFF);
    lv_obj_center(fs_img_prev);

    fs_btn_next = lv_btn_create(fs_viewer);
    lv_obj_set_pos(fs_btn_next, 282, 96);
    lv_obj_set_size(fs_btn_next, 30, 30);
    style_standard_btn(fs_btn_next, 0xFFFFFF, 0x1D4ED8, 0xBFDBFE, LV_RADIUS_CIRCLE, 3);
    lv_obj_add_event_cb(fs_btn_next, next_btn_cb, LV_EVENT_CLICKED, NULL);
    fs_img_next = lv_img_create(fs_btn_next);
    lv_img_set_src(fs_img_next, &camera_right_icon);
    setup_icon_for_btn(fs_img_next, 0x2563EB, 0xFFFFFF);
    lv_obj_center(fs_img_next);

    // Fullscreen Photo Bottom Bar
    fs_photo_bar = lv_obj_create(fs_viewer);
    lv_obj_set_pos(fs_photo_bar, 0, 192);
    lv_obj_set_size(fs_photo_bar, 320, 48);
    lv_obj_set_style_bg_color(fs_photo_bar, lv_color_hex(0x020617), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(fs_photo_bar, LV_OPA_80, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_photo_bar, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_photo_bar, LV_OBJ_FLAG_SCROLLABLE);

    fs_p_btn_del = lv_btn_create(fs_photo_bar);
    lv_obj_set_pos(fs_p_btn_del, 68, 8);
    lv_obj_set_size(fs_p_btn_del, 84, 30);
    style_standard_btn(fs_p_btn_del, 0xFEE2E2, 0xDC2626, 0xFCA5A5, 8, 2);
    lv_obj_add_event_cb(fs_p_btn_del, delete_btn_cb, LV_EVENT_CLICKED, NULL);
    fs_p_img_del = lv_img_create(fs_p_btn_del);
    lv_img_set_src(fs_p_img_del, &trash_icon);
    setup_icon_for_btn(fs_p_img_del, 0xDC2626, 0xFFFFFF);
    lv_obj_align(fs_p_img_del, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_t *fpl_d = lv_label_create(fs_p_btn_del);
    lv_label_set_text(fpl_d, "DELETE");
    lv_obj_set_style_text_font(fpl_d, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(fpl_d, lv_color_hex(0xDC2626), LV_PART_MAIN);
    lv_obj_align(fpl_d, LV_ALIGN_RIGHT_MID, -8, 0);

    fs_p_btn_info = lv_btn_create(fs_photo_bar);
    lv_obj_set_pos(fs_p_btn_info, 168, 8);
    lv_obj_set_size(fs_p_btn_info, 84, 30);
    style_standard_btn(fs_p_btn_info, 0x1E293B, 0x2563EB, 0x475569, 8, 2);
    lv_obj_add_event_cb(fs_p_btn_info, info_btn_cb, LV_EVENT_CLICKED, NULL);
    fs_p_img_info = lv_img_create(fs_p_btn_info);
    lv_img_set_src(fs_p_img_info, &info_icon);
    setup_icon_for_btn(fs_p_img_info, 0xFFFFFF, 0xFFFFFF);
    lv_obj_align(fs_p_img_info, LV_ALIGN_LEFT_MID, 8, 0);
    lv_obj_t *fpl_i = lv_label_create(fs_p_btn_info);
    lv_label_set_text(fpl_i, "INFO");
    lv_obj_set_style_text_font(fpl_i, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(fpl_i, lv_color_white(), LV_PART_MAIN);
    lv_obj_align(fpl_i, LV_ALIGN_RIGHT_MID, -10, 0);

    // Fullscreen Video Bottom Bar
    fs_video_bar = lv_obj_create(fs_viewer);
    lv_obj_set_pos(fs_video_bar, 0, 184);
    lv_obj_set_size(fs_video_bar, 320, 56);
    lv_obj_set_style_bg_color(fs_video_bar, lv_color_hex(0x020617), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(fs_video_bar, LV_OPA_80, LV_PART_MAIN);
    lv_obj_set_style_border_width(fs_video_bar, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(fs_video_bar, 0, LV_PART_MAIN);
    lv_obj_clear_flag(fs_video_bar, LV_OBJ_FLAG_SCROLLABLE);

    fs_v_btn_play = lv_btn_create(fs_video_bar);
    lv_obj_set_pos(fs_v_btn_play, 6, 4);
    lv_obj_set_size(fs_v_btn_play, 28, 24);
    style_standard_btn(fs_v_btn_play, 0x2563EB, 0x1D4ED8, 0x60A5FA, 6, 2);
    lv_obj_add_event_cb(fs_v_btn_play, video_play_pause_cb, LV_EVENT_CLICKED, NULL);
    fs_v_img_play = lv_img_create(fs_v_btn_play);
    lv_img_set_src(fs_v_img_play, &play_icon);
    setup_icon_for_btn(fs_v_img_play, 0xFFFFFF, 0xFFFFFF);
    lv_obj_center(fs_v_img_play);

    fs_v_lbl_time = lv_label_create(fs_video_bar);
    lv_obj_set_pos(fs_v_lbl_time, 38, 10);
    lv_obj_set_style_text_font(fs_v_lbl_time, &lv_font_montserrat_8, LV_PART_MAIN);
    lv_obj_set_style_text_color(fs_v_lbl_time, lv_color_white(), LV_PART_MAIN);

    fs_v_slider_seek = lv_slider_create(fs_video_bar);
    lv_obj_set_pos(fs_v_slider_seek, 98, 11);
    lv_obj_set_size(fs_v_slider_seek, 212, 10);
    lv_obj_add_event_cb(fs_v_slider_seek, video_seek_cb, LV_EVENT_ALL, NULL);

    fs_v_btn_mute = lv_btn_create(fs_video_bar);
    lv_obj_set_pos(fs_v_btn_mute, 6, 30);
    lv_obj_set_size(fs_v_btn_mute, 26, 22);
    style_standard_btn(fs_v_btn_mute, 0x1E293B, 0x334155, 0x475569, 6, 1);
    lv_obj_add_event_cb(fs_v_btn_mute, video_mute_cb, LV_EVENT_CLICKED, NULL);
    fs_v_img_mute = lv_img_create(fs_v_btn_mute);
    lv_img_set_src(fs_v_img_mute, &speaker_icon);
    setup_icon_for_btn(fs_v_img_mute, 0xFFFFFF, 0xFFFFFF);
    lv_obj_center(fs_v_img_mute);

    fs_v_slider_vol = lv_slider_create(fs_video_bar);
    lv_obj_set_pos(fs_v_slider_vol, 38, 36);
    lv_obj_set_size(fs_v_slider_vol, 110, 10);
    lv_slider_set_range(fs_v_slider_vol, 0, 100);
    lv_obj_add_event_cb(fs_v_slider_vol, video_vol_cb, LV_EVENT_VALUE_CHANGED, NULL);

    fs_v_btn_del = lv_btn_create(fs_video_bar);
    lv_obj_set_pos(fs_v_btn_del, 246, 30);
    lv_obj_set_size(fs_v_btn_del, 30, 22);
    style_standard_btn(fs_v_btn_del, 0xFEE2E2, 0xDC2626, 0xFCA5A5, 6, 1);
    lv_obj_add_event_cb(fs_v_btn_del, delete_btn_cb, LV_EVENT_CLICKED, NULL);
    fs_v_img_del = lv_img_create(fs_v_btn_del);
    lv_img_set_src(fs_v_img_del, &trash_icon);
    setup_icon_for_btn(fs_v_img_del, 0xDC2626, 0xFFFFFF);
    lv_obj_center(fs_v_img_del);

    fs_v_btn_info = lv_btn_create(fs_video_bar);
    lv_obj_set_pos(fs_v_btn_info, 282, 30);
    lv_obj_set_size(fs_v_btn_info, 30, 22);
    style_standard_btn(fs_v_btn_info, 0x1E293B, 0x2563EB, 0x475569, 6, 1);
    lv_obj_add_event_cb(fs_v_btn_info, info_btn_cb, LV_EVENT_CLICKED, NULL);
    fs_v_img_info = lv_img_create(fs_v_btn_info);
    lv_img_set_src(fs_v_img_info, &info_icon);
    setup_icon_for_btn(fs_v_img_info, 0xFFFFFF, 0xFFFFFF);
    lv_obj_center(fs_v_img_info);

    // 7. Shared Delete Confirmation & Info Panels
    confirm_panel = lv_obj_create(scr_gallery);
    lv_obj_set_size(confirm_panel, 228, 92);
    lv_obj_center(confirm_panel);
    lv_obj_set_style_bg_color(confirm_panel, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_radius(confirm_panel, 10, LV_PART_MAIN);
    lv_obj_set_style_border_width(confirm_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(confirm_panel, lv_color_hex(0xDC2626), LV_PART_MAIN);
    lv_obj_clear_flag(confirm_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(confirm_panel, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *c_lbl = lv_label_create(confirm_panel);
    lv_label_set_text(c_lbl, "Delete selected media?");
    lv_obj_set_style_text_font(c_lbl, &lv_font_montserrat_12, LV_PART_MAIN);
    lv_obj_set_style_text_color(c_lbl, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_align(c_lbl, LV_ALIGN_TOP_MID, 0, 8);

    confirm_btn_no = lv_btn_create(confirm_panel);
    lv_obj_set_pos(confirm_btn_no, 16, 44);
    lv_obj_set_size(confirm_btn_no, 84, 28);
    style_standard_btn(confirm_btn_no, 0xF1F5F9, 0xCBD5E1, 0xCBD5E1, 6, 2);
    lv_obj_add_event_cb(confirm_btn_no, confirm_no_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cn_lbl = lv_label_create(confirm_btn_no);
    lv_label_set_text(cn_lbl, "CANCEL");
    lv_obj_set_style_text_font(cn_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_center(cn_lbl);

    confirm_btn_yes = lv_btn_create(confirm_panel);
    lv_obj_set_pos(confirm_btn_yes, 114, 44);
    lv_obj_set_size(confirm_btn_yes, 84, 28);
    style_standard_btn(confirm_btn_yes, 0xDC2626, 0xB91C1C, 0xDC2626, 6, 2);
    lv_obj_add_event_cb(confirm_btn_yes, confirm_yes_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cy_lbl = lv_label_create(confirm_btn_yes);
    lv_label_set_text(cy_lbl, "DELETE");
    lv_obj_set_style_text_font(cy_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(cy_lbl, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(cy_lbl);

    info_panel = lv_obj_create(scr_gallery);
    lv_obj_set_size(info_panel, 240, 108);
    lv_obj_center(info_panel);
    lv_obj_set_style_bg_color(info_panel, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_radius(info_panel, 10, LV_PART_MAIN);
    lv_obj_set_style_border_width(info_panel, 2, LV_PART_MAIN);
    lv_obj_set_style_border_color(info_panel, lv_color_hex(0x2563EB), LV_PART_MAIN);
    lv_obj_clear_flag(info_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(info_panel, LV_OBJ_FLAG_HIDDEN);

    info_lbl_body = lv_label_create(info_panel);
    lv_obj_set_pos(info_lbl_body, 8, 6);
    lv_obj_set_size(info_lbl_body, 200, 48);
    lv_obj_set_style_text_font(info_lbl_body, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(info_lbl_body, lv_color_hex(0x0F172A), LV_PART_MAIN);

    info_btn_close = lv_btn_create(info_panel);
    lv_obj_set_pos(info_btn_close, 72, 60);
    lv_obj_set_size(info_btn_close, 80, 26);
    style_standard_btn(info_btn_close, 0x2563EB, 0x1D4ED8, 0x2563EB, 6, 2);
    lv_obj_add_event_cb(info_btn_close, info_close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ic_lbl = lv_label_create(info_btn_close);
    lv_label_set_text(ic_lbl, "CLOSE");
    lv_obj_set_style_text_font(ic_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(ic_lbl, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(ic_lbl);

    // 8. Toast Pill
    toast_pill = lv_obj_create(scr_gallery);
    lv_obj_set_size(toast_pill, 180, 24);
    lv_obj_align(toast_pill, LV_ALIGN_TOP_MID, 0, 28);
    lv_obj_set_style_bg_color(toast_pill, lv_color_hex(0x0F172A), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(toast_pill, LV_OPA_90, LV_PART_MAIN);
    lv_obj_set_style_radius(toast_pill, 12, LV_PART_MAIN);
    lv_obj_set_style_border_width(toast_pill, 0, LV_PART_MAIN);
    lv_obj_clear_flag(toast_pill, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(toast_pill, LV_OBJ_FLAG_HIDDEN);

    toast_lbl = lv_label_create(toast_pill);
    lv_obj_set_style_text_font(toast_lbl, &lv_font_montserrat_10, LV_PART_MAIN);
    lv_obj_set_style_text_color(toast_lbl, lv_color_white(), LV_PART_MAIN);
    lv_obj_center(toast_lbl);

    sync_all_ui();
    return scr_gallery;
}

void ui_gallery_destroy() {
    stop_sim_timers();
    if (toast_timer) {
        lv_timer_del(toast_timer);
        toast_timer = NULL;
    }
    g_seeking_drag = false;

    scr_gallery = NULL;
    glass_root = NULL;
    btn_apps_back = NULL;
    lbl_wifi_sym = NULL;
    dot_wifi = NULL;
    dot_gal = NULL;
    lbl_conn = NULL;
    btn_filter_all = NULL;
    lbl_filter_all = NULL;
    btn_filter_photos = NULL;
    lbl_filter_photos = NULL;
    btn_filter_videos = NULL;
    lbl_filter_videos = NULL;
    btn_sync = NULL;
    img_sync = NULL;
    lbl_sync = NULL;
    lbl_count = NULL;
    grid_cont = NULL;
    for (uint16_t i = 0; i < GALLERY_MAX_ITEMS; i++) {
        grid_cards[i] = NULL;
        grid_thumbs[i] = NULL;
        grid_icons[i] = NULL;
        grid_dur_badges[i] = NULL;
        grid_dates[i] = NULL;
    }
    empty_card = NULL;
    lbl_empty_title = NULL;
    lbl_empty_sub = NULL;
    for (int i = 0; i < 3; i++) nav_btns[i] = NULL;

    preview_backdrop = NULL;
    preview_card = NULL;
    pv_lbl_index = NULL;
    pv_btn_fs = NULL;
    pv_img_fs = NULL;
    pv_btn_close = NULL;
    pv_img_close = NULL;
    pv_thumb_box = NULL;
    pv_thumb_icon = NULL;
    pv_thumb_badge = NULL;
    pv_btn_prev = NULL;
    pv_img_prev = NULL;
    pv_btn_next = NULL;
    pv_img_next = NULL;
    pv_lbl_filename = NULL;
    pv_lbl_datetime = NULL;
    pv_lbl_res_size = NULL;
    pv_btn_delete = NULL;
    pv_img_delete = NULL;
    pv_btn_download = NULL;
    pv_img_download = NULL;
    pv_lbl_download = NULL;
    pv_btn_info = NULL;
    pv_img_info = NULL;
    pv_dl_bar = NULL;

    confirm_panel = NULL;
    confirm_btn_yes = NULL;
    confirm_btn_no = NULL;
    info_panel = NULL;
    info_lbl_body = NULL;
    info_btn_close = NULL;

    fs_viewer = NULL;
    fs_btn_close = NULL;
    fs_img_close = NULL;
    fs_lbl_index = NULL;
    fs_btn_exit = NULL;
    fs_img_exit = NULL;
    fs_media_box = NULL;
    fs_media_icon = NULL;
    fs_lbl_media_name = NULL;
    fs_lbl_play_state = NULL;
    fs_btn_prev = NULL;
    fs_img_prev = NULL;
    fs_btn_next = NULL;
    fs_img_next = NULL;
    fs_photo_bar = NULL;
    fs_p_btn_del = NULL;
    fs_p_img_del = NULL;
    fs_p_btn_info = NULL;
    fs_p_img_info = NULL;
    fs_video_bar = NULL;
    fs_v_btn_play = NULL;
    fs_v_img_play = NULL;
    fs_v_lbl_time = NULL;
    fs_v_slider_seek = NULL;
    fs_v_btn_mute = NULL;
    fs_v_img_mute = NULL;
    fs_v_slider_vol = NULL;
    fs_v_btn_del = NULL;
    fs_v_img_del = NULL;
    fs_v_btn_info = NULL;
    fs_v_img_info = NULL;

    toast_pill = NULL;
    toast_lbl = NULL;
}

void ui_gallery_set_connection(bool wifi_connected, GalleryConnState conn_state) {
    g_gal.wifi_connected = wifi_connected;
    g_gal.conn_state = conn_state;
    if (scr_gallery && lv_obj_is_valid(scr_gallery)) {
        sync_header_ui();
        sync_grid_ui();
    }
}

const GalleryUiState &ui_gallery_get_state() {
    return g_gal;
}

