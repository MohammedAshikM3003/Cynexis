#ifndef UI_GALLERY_H
#define UI_GALLERY_H

#include <lvgl.h>
#include <stdint.h>
#include <stdbool.h>

#ifndef GALLERY_UI_SIMULATION
#define GALLERY_UI_SIMULATION 0
#endif

#define GALLERY_MAX_ITEMS 12

enum GalleryFilterMode {
    GAL_FILTER_ALL = 0,
    GAL_FILTER_PHOTOS = 1,
    GAL_FILTER_VIDEOS = 2
};

enum GalleryViewMode {
    GAL_VIEW_GRID = 0,
    GAL_VIEW_PREVIEW = 1,
    GAL_VIEW_FULLSCREEN_PHOTO = 2,
    GAL_VIEW_FULLSCREEN_VIDEO = 3
};

enum GalleryConnState {
    GAL_CONN_OFFLINE = 0,
    GAL_CONN_LOADING = 1,
    GAL_CONN_ONLINE = 2,
    GAL_CONN_ERROR = 3
};

enum GallerySyncState {
    GAL_SYNC_IDLE = 0,
    GAL_SYNC_SYNCING = 1,
    GAL_SYNC_DONE = 2,
    GAL_SYNC_UNAVAILABLE = 3,
    GAL_SYNC_FAILED = 4
};

enum GalleryPlaybackState {
    GAL_PLAY_IDLE = 0,
    GAL_PLAY_LOADING = 1,
    GAL_PLAY_READY = 2,
    GAL_PLAY_PLAYING = 3,
    GAL_PLAY_PAUSED = 4,
    GAL_PLAY_SEEKING = 5,
    GAL_PLAY_BUFFERING = 6,
    GAL_PLAY_ENDED = 7,
    GAL_PLAY_ERROR = 8,
    GAL_PLAY_UNAVAILABLE = 9
};

enum GalleryActionState {
    GAL_ACT_NONE = 0,
    GAL_ACT_UNAVAILABLE = 1,
    GAL_ACT_PENDING = 2,
    GAL_ACT_PROGRESS = 3,
    GAL_ACT_SUCCESS = 4,
    GAL_ACT_FAILED = 5
};

struct GalleryMediaItem {
    uint32_t id;
    bool is_video;
    char filename[32];
    char datetime[20];
    char resolution[16];
    char size_str[12];
    uint16_t duration_s;
    uint32_t thumb_color;
    bool deleted;
};

struct GalleryUiState {
    GalleryFilterMode filter;
    GalleryViewMode view;
    uint32_t selected_id;
    int16_t selected_index;
    uint16_t visible_count;
    uint16_t total_count;
    bool wifi_connected;
    GalleryConnState conn_state;
    GallerySyncState sync_state;
    GalleryPlaybackState playback_state;
    uint16_t playback_pos_s;
    uint16_t playback_dur_s;
    uint8_t volume_pct;
    bool muted;
    GalleryActionState download_state;
    uint8_t download_pct;
    bool delete_confirm_open;
    bool info_open;
};

lv_obj_t *ui_gallery_create();
void ui_gallery_destroy();

void ui_gallery_set_connection(bool wifi_connected, GalleryConnState conn_state);
const GalleryUiState &ui_gallery_get_state();

#endif // UI_GALLERY_H

