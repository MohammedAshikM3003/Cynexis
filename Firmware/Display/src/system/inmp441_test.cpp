#include "inmp441_test.h"
#include "assistant_conversation.h"
#include "stt_tx_sm.h"
#include "tcp_diag.h"
#ifdef CYNEXIS_HEAP_RING
#include <esp_heap_caps.h>
#endif
#include <WiFi.h>
#include <driver/i2s.h>
#include <lwip/sockets.h>
#include <errno.h>
#include <cmath>
#include <cstdint>
#include <cstring>

#define I2S_WS   17
#define I2S_SCK  16
#define I2S_SD   27
#define I2S_PORT I2S_NUM_0

#define SAMPLE_RATE       16000
#define BUFFER_SAMPLES    512
#define REPORT_INTERVAL_MS 500
#define WARMUP_MS         200
#define STALL_TIMEOUT_MS  250
#define MAX_READS_PER_LOOP 8
#define NOISE_INIT_WINDOWS 4
// 1st-order high-pass filter R = 0.965 -> fc ~ 92 Hz at 16 kHz (rejects DC + ~1 Hz drift/rumble, preserves speech)
#define HP_FILTER_R        0.965f

// Phase 3 VAD configuration (grounded in validated hardware measurements:
// quiet NOISE_FLOOR ~ 4,000, quiet spike <= 11,300, normal speech RMS ~ 37,000-70,000)
#define VAD_FRAME_SAMPLES  INMP441_CAPTURE_FRAME_SAMPLES // 20 ms frame at 16,000 Hz
#define VAD_START_MULT     3.0f    // Speech onset SNR multiplier above noise floor
#define VAD_CONT_MULT      2.0f    // Hysteresis continuation multiplier (exit below 2.0x)
#define VAD_MIN_START_RMS  10000.0f // Minimum RMS floor for speech onset
#define VAD_MIN_EXIT_RMS   7500.0f  // Minimum RMS floor for speech exit (prevents stuck SPEECH if noise floor seeds ~3k)
#define VAD_ONSET_FRAMES   3       // 3 x 20 ms = 60 ms sustained speech to reject isolated spikes
#define VAD_HANGOVER_MS    250     // 250 ms hangover before declaring SPEECH_END

// Phase 5 PC STT TCP Streaming configuration
#define STT_SERVER_HOST       "192.168.137.1"
#define STT_SERVER_PORT       8765
#define STT_PKT_AUDIO         0x01
#define STT_PKT_END           0x02
#define STT_PKT_CANCEL        0x03
#define STT_CONNECT_TIMEOUT_MS       200
#define STT_RECONNECT_INTERVAL_MS    1500
#define STT_WAIT_LOG_INTERVAL_MS     3000
#define STT_REPLY_TIMEOUT_MS         30000
#define STT_REPLY_MAX_BYTES_PER_LOOP 128

// 24-bit signed audio range after arithmetic right-shift by 8
#define SAMPLE_24BIT_MAX  8388607
#define SAMPLE_24BIT_MIN -8388608
#define CLIP_THRESHOLD    8388500

// Phase 1 & Phase 2 state
static float    g_dc_offset      = 0.0f;
static bool     g_dc_initialized = false;
static float    g_hp_prev_x      = 0.0f;
static float    g_hp_prev_y      = 0.0f;
static bool     g_hp_initialized = false;
static float    g_smoothed_rms   = 0.0f;
static float    g_noise_floor      = 0.0f;
static float    g_noise_init_min   = 0.0f;
static uint8_t  g_noise_init_count = 0;
static bool     g_noise_init       = false;
static bool     g_sound_active   = false;
static uint32_t g_setup_ms       = 0;
static uint32_t g_last_valid_ms  = 0;
static uint32_t g_last_report_ms = 0;

// Phase 3 VAD state (20 ms frame-based)
static Inmp441VadState g_vad_state     = Inmp441VadState::CALIBRATING;
static uint64_t g_vad_frame_sum_sq     = 0;
static int32_t  g_vad_frame_peak       = 0;
static uint16_t g_vad_frame_count      = 0;
static uint8_t  g_vad_onset_count      = 0;
static uint32_t g_vad_speech_start_ms  = 0;
static uint32_t g_vad_hangover_start_ms = 0;
static int32_t  g_vad_speech_peak      = 0;

// Phase 4 Audio Capture state (static ring by default; boot-heap ring under CYNEXIS_HEAP_RING)
#ifdef CYNEXIS_HEAP_RING
static int16_t  (*g_cap_ring)[INMP441_CAPTURE_FRAME_SAMPLES] = nullptr;
static uint32_t *g_cap_frame_ts = nullptr;
static bool     g_cap_ring_ready = false;
static bool     g_cap_alloc_attempted = false;
#else
static int16_t  g_cap_ring[INMP441_CAPTURE_RING_FRAMES][INMP441_CAPTURE_FRAME_SAMPLES];
static uint32_t g_cap_frame_ts[INMP441_CAPTURE_RING_FRAMES];
#endif
static int16_t  g_cap_preroll[VAD_ONSET_FRAMES][INMP441_CAPTURE_FRAME_SAMPLES];
static int16_t  g_cap_cur_frame[INMP441_CAPTURE_FRAME_SAMPLES];
static uint8_t  g_cap_preroll_idx      = 0;
static uint8_t  g_cap_preroll_count    = 0;
static uint16_t g_cap_head             = 0;
static uint16_t g_cap_tail             = 0;
static uint32_t g_cap_queued           = 0;
static uint32_t g_cap_high_water       = 0;
static bool     g_cap_overflow_abort   = false;
static uint32_t g_cap_frames_captured  = 0;
static uint32_t g_cap_overflows        = 0;
static uint32_t g_cap_underflows       = 0;

// Phase VA-2 Global Microphone Control state (authoritative source of truth)
static bool     g_i2s_ready            = false; // True only if I2S driver_install + set_pin + start succeeded
static bool     g_user_mic_enabled     = false; // Default OFF at startup
static bool     g_playback_muted       = false; // Temporary TTS playback mute (VA-5 ready)
static bool     g_backend_available    = false; // TCP backend connection status
static bool     g_capture_active       = false; // Effective capture: i2s && user_mic && wifi && backend && !muted && !awaiting_reply
static uint32_t g_stt_session_id       = 0;     // Incremented on cancel/OFF/reset
static uint32_t g_stt_reply_session_id = 0;
static uint32_t g_stt_last_connect_ms  = 0;
static uint32_t g_stt_last_wait_log_ms = 0;

// Phase 5 + VA-3.3 Non-Blocking Incremental STT TCP streaming state
static WiFiClient g_stt_client;
static SttTxSm    g_tx_sm;
#ifdef CYNEXIS_TCP_DIAG
static uint32_t   g_diag_req_seq         = 0;
#if defined(CYNEXIS_I2S_OVF_DIAG) && (CYNEXIS_I2S_OVF_DIAG == 1)
static QueueHandle_t g_i2s_evt_q         = nullptr;
#endif
#endif
static SttTxStats g_tx_stats             = {0, 0, 0, 0};
static int16_t    g_stt_batch_tmp[STT_TX_BATCH_FRAMES][INMP441_CAPTURE_FRAME_SAMPLES];
static bool       g_stt_utt_active          = false;
static bool       g_stt_pending_end         = false;
static bool       g_stt_fin_deadline_active = false;
static uint32_t   g_stt_fin_start_ms        = 0;
static bool       g_stt_awaiting_reply      = false;
static bool       g_prev_loop_valid         = false;
static uint32_t   g_stt_reply_start_ms   = 0;
static uint32_t   g_stt_tx_frames        = 0;
static uint32_t   g_stt_dropped_frames   = 0;
static char       g_stt_reply_buf[256];
static uint16_t   g_stt_reply_len        = 0;

// Window accumulators (reset every REPORT_INTERVAL_MS)
static uint64_t g_win_sum_sq     = 0;
static uint64_t g_win_sum_abs    = 0;
static int32_t  g_win_peak       = 0;
static int32_t  g_win_raw_peak   = 0;
static uint32_t g_win_samples    = 0;

// Phase 1 diagnostic counters (reset every REPORT_INTERVAL_MS)
static uint32_t g_diag_reads_ok        = 0;
static uint32_t g_diag_read_err        = 0;
static size_t   g_diag_last_bytes      = 0;
static uint32_t g_diag_short_reads     = 0;
static uint32_t g_diag_unaligned_reads = 0;
static uint32_t g_diag_zero_bufs       = 0;
static uint32_t g_diag_clips           = 0;
static esp_err_t g_diag_last_err       = ESP_OK;

// VA-3.2 / VA-3.3.1 Bounded Network & Cumulative Failure Diagnostics
static uint32_t g_prev_loop_ms          = 0;
static uint32_t g_diag_max_loop_ms      = 0;
static uint32_t g_diag_last_conn_ms     = 0;
static uint32_t g_diag_reconn_count     = 0;
static uint32_t g_cum_overflows         = 0;
static uint32_t g_cum_ovf_cancels       = 0;
static uint32_t g_cum_tx_fail           = 0;
static uint32_t g_cum_rejected_frames   = 0;
static uint32_t g_cum_discarded_frames  = 0;
static uint32_t g_cum_cancelled_pkts    = 0;
static uint32_t g_cum_cancelled_pkt_f   = 0;
static uint32_t g_cum_cancelled_utts    = 0;
static uint32_t g_cum_disconnects       = 0;

void inmp441_test_setup() {
    Serial.println("[INMP441] Phase 1 & 2 Setup");
    Serial.printf("[INMP441] Pins: WS=%d, SCK=%d, SD=%d, L/R=GND (Left)\n", I2S_WS, I2S_SCK, I2S_SD);
    Serial.printf("[INMP441] Format: %d Hz, 32-bit, RIGHT_LEFT, DMA=%dx%d\n", SAMPLE_RATE, 8, BUFFER_SAMPLES);

#ifdef CYNEXIS_HEAP_RING
    if (!g_cap_alloc_attempted) {
        g_cap_alloc_attempted = true;
        uint32_t pre_int = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        uint32_t pre_blk = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        size_t ring_bytes = (size_t)INMP441_CAPTURE_RING_FRAMES * INMP441_CAPTURE_FRAME_SAMPLES * sizeof(int16_t);
        size_t ts_bytes   = (size_t)INMP441_CAPTURE_RING_FRAMES * sizeof(uint32_t);
        Serial.printf("[INMP441 RING] PRE_ALLOC int=%lu largest=%lu req=%u\n",
                      (unsigned long)pre_int, (unsigned long)pre_blk, (unsigned)(ring_bytes + ts_bytes));
        g_cap_ring = (int16_t (*)[INMP441_CAPTURE_FRAME_SAMPLES])heap_caps_malloc(ring_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        g_cap_frame_ts = (uint32_t *)heap_caps_malloc(ts_bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (!g_cap_ring || !g_cap_frame_ts) {
            if (g_cap_ring) { heap_caps_free(g_cap_ring); g_cap_ring = nullptr; }
            if (g_cap_frame_ts) { heap_caps_free(g_cap_frame_ts); g_cap_frame_ts = nullptr; }
            g_cap_ring_ready = false;
            g_i2s_ready = false;
            g_capture_active = false;
            Serial.println("[INMP441 RING] ERROR: Heap allocation failed; microphone capture disabled");
            return;
        }
        g_cap_ring_ready = true;
        uint32_t post_int = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        Serial.printf("[INMP441 RING] POST_ALLOC frames=%d bytes=%u int=%lu\n",
                      INMP441_CAPTURE_RING_FRAMES, (unsigned)(ring_bytes + ts_bytes), (unsigned long)post_int);
    }
    if (!g_cap_ring_ready) {
        g_i2s_ready = false;
        g_capture_active = false;
        return;
    }
#endif

    i2s_config_t i2s_config = {
        .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
        .sample_rate = SAMPLE_RATE,
        .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
        .channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT, // Stereo format prevents ESP32 DMA channel alignment slip
        .communication_format = i2s_comm_format_t(I2S_COMM_FORMAT_STAND_I2S),
        .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
        .dma_buf_count = 8,
        .dma_buf_len = BUFFER_SAMPLES,
        .use_apll = false,
        .tx_desc_auto_clear = false,
        .fixed_mclk = 0
    };

    i2s_pin_config_t pin_config = {
        .bck_io_num = I2S_SCK,
        .ws_io_num = I2S_WS,
        .data_out_num = I2S_PIN_NO_CHANGE,
        .data_in_num = I2S_SD
    };

#ifdef CYNEXIS_TCP_DIAG
#if defined(CYNEXIS_I2S_OVF_DIAG) && (CYNEXIS_I2S_OVF_DIAG == 1)
    esp_err_t err_install = i2s_driver_install(I2S_PORT, &i2s_config, 16, &g_i2s_evt_q);
#else
    esp_err_t err_install = i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
#endif
#else
    esp_err_t err_install = i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
#endif
    Serial.printf("[INMP441 DIAG] driver_install = %d (%s)\n", err_install, esp_err_to_name(err_install));

    esp_err_t err_pin = i2s_set_pin(I2S_PORT, &pin_config);
    Serial.printf("[INMP441 DIAG] set_pin = %d (%s)\n", err_pin, esp_err_to_name(err_pin));

    esp_err_t err_start = i2s_start(I2S_PORT);
    Serial.printf("[INMP441 DIAG] start = %d (%s)\n", err_start, esp_err_to_name(err_start));

    if (err_install == ESP_OK && err_pin == ESP_OK && err_start == ESP_OK) {
        g_i2s_ready = true;
        Serial.println("[INMP441] I2S Driver Initialized & Started Successfully");
    } else {
        g_i2s_ready = false;
        Serial.println("[INMP441] ERROR: I2S Initialization Failed!");
    }

    uint32_t now = millis();
#ifdef CYNEXIS_TCP_DIAG
    tcp_diag_init();
#endif
    g_setup_ms       = now;
    g_last_valid_ms  = now;
    g_last_report_ms = now;
    stt_tx_sm_reset(&g_tx_sm);
}

static const char* vad_state_name(Inmp441VadState state) {
    switch (state) {
        case Inmp441VadState::CALIBRATING: return "CALIBRATING";
        case Inmp441VadState::IDLE:        return "IDLE";
        case Inmp441VadState::SPEECH:      return "SPEECH";
        case Inmp441VadState::HANGOVER:    return "HANGOVER";
        default:                           return "UNKNOWN";
    }
}

Inmp441VadState inmp441_vad_get_state() {
    return g_vad_state;
}

bool inmp441_vad_is_speech() {
    return g_vad_state == Inmp441VadState::SPEECH || g_vad_state == Inmp441VadState::HANGOVER;
}

static inline int16_t pcm24_to_16(int32_t sample24) {
    int32_t s16 = sample24 >> 8;
    if (s16 > 32767) return 32767;
    if (s16 < -32768) return -32768;
    return (int16_t)s16;
}

static void capture_push_frame(const int16_t *frame) {
#ifdef CYNEXIS_HEAP_RING
    if (!g_cap_ring_ready || !g_cap_ring || !g_cap_frame_ts) {
        g_cap_overflow_abort = true;
        return;
    }
#endif
    if (g_cap_queued >= INMP441_CAPTURE_RING_FRAMES) {
        g_cap_overflows++;
        g_cum_overflows++;
        g_cum_rejected_frames++;
        g_cap_overflow_abort = true;
        return;
    }
    for (int i = 0; i < INMP441_CAPTURE_FRAME_SAMPLES; i++) {
        g_cap_ring[g_cap_head][i] = frame[i];
    }
    g_cap_frame_ts[g_cap_head] = millis();
    g_cap_head = (uint16_t)((g_cap_head + 1) % INMP441_CAPTURE_RING_FRAMES);
    g_cap_queued++;
    if (g_cap_queued > g_cap_high_water) {
        g_cap_high_water = g_cap_queued;
    }
    g_cap_frames_captured++;
#ifdef CYNEXIS_TCP_DIAG
    tcp_diag_i2s_frame_queued();
#endif
}

static void capture_push_preroll(const int16_t *frame) {
    for (int i = 0; i < INMP441_CAPTURE_FRAME_SAMPLES; i++) {
        g_cap_preroll[g_cap_preroll_idx][i] = frame[i];
    }
    g_cap_preroll_idx = (uint8_t)((g_cap_preroll_idx + 1) % VAD_ONSET_FRAMES);
    if (g_cap_preroll_count < VAD_ONSET_FRAMES) {
        g_cap_preroll_count++;
    }
}

static void capture_flush_preroll() {
    if (g_cap_preroll_count == 0) {
        return;
    }
    uint8_t start = (uint8_t)((g_cap_preroll_idx + VAD_ONSET_FRAMES - g_cap_preroll_count) % VAD_ONSET_FRAMES);
    for (uint8_t k = 0; k < g_cap_preroll_count; k++) {
        uint8_t idx = (uint8_t)((start + k) % VAD_ONSET_FRAMES);
        capture_push_frame(g_cap_preroll[idx]);
    }
    g_cap_preroll_count = 0;
}

uint32_t inmp441_capture_available_frames() {
    return g_cap_queued;
}

bool inmp441_capture_read_frame(int16_t *out_pcm, size_t max_samples) {
#ifdef CYNEXIS_HEAP_RING
    if (!g_cap_ring_ready || !g_cap_ring) {
        return false;
    }
#endif
    if (out_pcm == nullptr || max_samples < INMP441_CAPTURE_FRAME_SAMPLES) {
        return false;
    }
    if (g_cap_queued == 0) {
        g_cap_underflows++;
        return false;
    }
    for (int i = 0; i < INMP441_CAPTURE_FRAME_SAMPLES; i++) {
        out_pcm[i] = g_cap_ring[g_cap_tail][i];
    }
    g_cap_tail = (uint16_t)((g_cap_tail + 1) % INMP441_CAPTURE_RING_FRAMES);
    g_cap_queued--;
    return true;
}

void inmp441_capture_reset() {
    g_cap_head            = 0;
    g_cap_tail            = 0;
    g_cap_queued          = 0;
    g_cap_overflow_abort  = false;
    g_cap_frames_captured = 0;
    g_cap_overflows       = 0;
    g_cap_underflows      = 0;
    g_cap_preroll_idx     = 0;
    g_cap_preroll_count   = 0;
}

void inmp441_capture_get_stats(Inmp441CaptureStats *out_stats) {
    if (out_stats == nullptr) {
        return;
    }
    out_stats->frames_captured    = g_cap_frames_captured;
    out_stats->frames_queued      = g_cap_queued;
    out_stats->overflow_count     = g_cap_overflows;
    out_stats->underflow_count    = g_cap_underflows;
    out_stats->frames_transmitted = g_stt_tx_frames;
    out_stats->frames_dropped     = g_stt_dropped_frames;
    out_stats->speech_active      = inmp441_vad_is_speech();
    out_stats->stt_connected      = g_stt_client.connected();
}

static int lwip_nonblock_send_cb(void *ctx, const uint8_t *buf, size_t len, int *out_errno) {
    (void)ctx;
    if (!g_stt_client.connected()) {
        if (out_errno) *out_errno = ENOTCONN;
        return -1;
    }
    int sock_fd = g_stt_client.fd();
    if (sock_fd < 0) {
        if (out_errno) *out_errno = EBADF;
        return -1;
    }
    int n = lwip_send(sock_fd, (const void *)buf, len, MSG_DONTWAIT);
    if (n < 0 && out_errno) {
        *out_errno = errno;
    }
#ifdef CYNEXIS_TCP_DIAG
    uint16_t pend_b = (g_tx_sm.pkt_len > g_tx_sm.pkt_sent) ? (uint16_t)(g_tx_sm.pkt_len - g_tx_sm.pkt_sent) : 0;
    uint32_t pend_age = (g_tx_sm.packet_start_ms > 0) ? (uint32_t)(millis() - g_tx_sm.packet_start_ms) : 0;
    tcp_diag_on_send_result(n, (n < 0 && out_errno) ? *out_errno : 0, millis(), g_cap_queued, pend_b, pend_age);
#endif
    return n;
}

static uint32_t stt_millis_cb(void *ctx) {
    (void)ctx;
    return millis();
}

static void stt_send_cancel_nonblocking() {
    // Never inject CANCEL into the middle of a partially transmitted packet
    if (g_tx_sm.state != TX_IDLE || !g_stt_client.connected()) {
        return;
    }
    int sock_fd = g_stt_client.fd();
    if (sock_fd < 0) {
        return;
    }
    uint8_t hdr[5] = {STT_PKT_CANCEL, 0, 0, 0, 0};
    lwip_send(sock_fd, hdr, sizeof(hdr), MSG_DONTWAIT);
}

static void reset_vad_and_capture() {
    g_vad_state             = g_noise_init ? Inmp441VadState::IDLE : Inmp441VadState::CALIBRATING;
    g_vad_frame_sum_sq      = 0;
    g_vad_frame_peak        = 0;
    g_vad_frame_count       = 0;
    g_vad_onset_count       = 0;
    g_vad_speech_start_ms   = 0;
    g_vad_hangover_start_ms = 0;
    g_vad_speech_peak       = 0;
    g_sound_active            = false;
    g_smoothed_rms            = 0.0f;
    g_stt_fin_deadline_active = false;
    g_stt_fin_start_ms        = 0;
    inmp441_capture_reset();
}

void inmp441_set_enabled(bool enabled) {
    if (g_user_mic_enabled == enabled) {
        return;
    }
    g_user_mic_enabled = enabled;
    if (enabled) {
        // Allow immediate reconnect attempt when user enables mic
        g_stt_last_connect_ms = millis() - STT_RECONNECT_INTERVAL_MS;
    }
    Serial.printf("[MIC] User preference: %s\n", enabled ? "ON" : "OFF");
}

bool inmp441_is_enabled() {
    return g_user_mic_enabled;
}

void inmp441_set_playback_mute(bool muted) {
    if (g_playback_muted == muted) {
        return;
    }
    g_playback_muted = muted;
    Serial.printf("[MIC] Playback mute: %s\n", muted ? "ON" : "OFF");
}

bool inmp441_is_playback_muted() {
    return g_playback_muted;
}

bool inmp441_is_capture_active() {
    return g_capture_active;
}

bool inmp441_is_backend_connected() {
    return g_backend_available;
}

bool inmp441_is_processing() {
    return g_stt_pending_end || g_stt_awaiting_reply || (g_tx_sm.state == TX_END_PENDING);
}

static uint32_t stt_effective_no_progress_timeout_ms() {
#ifdef CYNEXIS_STATE_AWARE_TIMEOUT
    // Explicit transport/VAD finalization state (never MIC ON/OFF user preference):
    // longer timeout applies only after speech capture has ended and no new PCM frames are expected.
    if (!inmp441_vad_is_speech() &&
        (g_stt_pending_end || g_tx_sm.state == TX_END_PENDING || g_stt_utt_active)) {
        return STT_TX_POST_SPEECH_TIMEOUT_MS;
    }
#endif
    return STT_TX_NO_PROGRESS_TIMEOUT_MS;
}

static void invalidate_stt_connection(const char *reason) {
#ifdef CYNEXIS_TCP_DIAG
    uint32_t close_now = millis();
    bool tx_active = (g_tx_sm.state == TX_AUDIO_PENDING || g_tx_sm.state == TX_END_PENDING || g_tx_sm.state == TX_FAILED);
    uint16_t pend_b = (g_tx_sm.pkt_len > g_tx_sm.pkt_sent) ? (uint16_t)(g_tx_sm.pkt_len - g_tx_sm.pkt_sent) : 0;
    uint32_t no_prog = (tx_active || pend_b > 0) ? (uint32_t)(close_now - g_tx_sm.last_progress_ms) : 0;
    uint32_t pkt_age = (tx_active || pend_b > 0) ? (uint32_t)(close_now - g_tx_sm.packet_start_ms) : 0;
    uint32_t fin_age = g_stt_fin_deadline_active ? (uint32_t)(close_now - g_stt_fin_start_ms) : 0;
    uint32_t to_ms = stt_effective_no_progress_timeout_ms();
    tcp_diag_on_close(
        g_stt_client.fd(),
        reason,
        g_cap_queued,
        pend_b,
        no_prog,
        to_ms,
        pkt_age,
        g_tx_sm.pkt_type,
        g_capture_active,
        fin_age,
        (uint8_t)g_vad_state
    );
    tcp_diag_i2s_frames_discarded(g_cap_queued);
#endif
    g_stt_client.stop(); // Unconditionally release socket (even if half-closed/errored)
    if (g_tx_sm.state == TX_AUDIO_PENDING || g_tx_sm.state == TX_END_PENDING || g_tx_sm.state == TX_FAILED) {
        g_cum_cancelled_pkts++;
        g_cum_cancelled_pkt_f += g_tx_sm.pkt_frames;
        g_stt_dropped_frames  += g_tx_sm.pkt_frames;
    }
    g_cum_discarded_frames += g_cap_queued;
    g_stt_dropped_frames   += g_cap_queued;
    stt_tx_sm_reset(&g_tx_sm);
    g_cap_overflow_abort      = false;
    g_backend_available       = false;
    g_capture_active          = false;
    g_stt_utt_active          = false;
    g_stt_pending_end         = false;
    g_stt_fin_deadline_active = false;
    g_stt_fin_start_ms        = 0;
    g_stt_awaiting_reply      = false;
    g_stt_reply_len      = 0;
    g_stt_session_id++;
    reset_vad_and_capture();
    Serial.printf("[MIC] TCP connection reset (%s)\n", reason);
}

static bool stt_on_speech_start() {
    if (!g_capture_active || WiFi.status() != WL_CONNECTED ||
        g_stt_utt_active || g_stt_pending_end || g_stt_awaiting_reply ||
        g_tx_sm.state != TX_IDLE) {
        return false;
    }
    if (!g_stt_client.connected()) {
        g_cum_disconnects++;
        invalidate_stt_connection("socket not connected before speech");
        assistant_conv_notify_error("Backend disconnected");
        return false;
    }
    g_stt_reply_session_id = g_stt_session_id;
    g_stt_utt_active = true;
#ifdef CYNEXIS_TCP_DIAG
    tcp_diag_on_req_start(++g_diag_req_seq);
#endif
    return true;
}

static void stt_poll_reply(uint32_t now) {
    (void)now;
    uint32_t poll_now = millis();
    if (g_stt_awaiting_reply) {
        int rx_budget = STT_REPLY_MAX_BYTES_PER_LOOP;
        while (g_stt_client.available() > 0 && rx_budget-- > 0) {
            int c = g_stt_client.read();
            if (c < 0) break;
            if (c == '\n') {
                g_stt_reply_buf[g_stt_reply_len] = '\0';
                if (g_stt_reply_len > 0 && g_stt_reply_buf[g_stt_reply_len - 1] == '\r') {
                    g_stt_reply_buf[g_stt_reply_len - 1] = '\0';
                }
                if (g_stt_reply_session_id == g_stt_session_id && g_user_mic_enabled && g_backend_available) {
                    Serial.printf("[INMP441 STT] \"%s\" (tx=%lu drop=%lu)\n",
                                  g_stt_reply_buf,
                                  (unsigned long)g_stt_tx_frames,
                                  (unsigned long)g_stt_dropped_frames);
                } else {
                    Serial.println("[MIC] Stale response discarded");
                    invalidate_stt_connection("session mismatch");
                    return;
                }
                g_stt_awaiting_reply = false;
                g_stt_reply_len = 0;
                assistant_conv_notify_turn_complete();
                break;
            }
            if (g_stt_reply_len < sizeof(g_stt_reply_buf) - 1) {
                g_stt_reply_buf[g_stt_reply_len++] = (char)c;
            }
        }
        if (g_stt_awaiting_reply && ((uint32_t)(poll_now - g_stt_reply_start_ms) >= STT_REPLY_TIMEOUT_MS || !g_stt_client.connected())) {
            bool disconnected = !g_stt_client.connected();
            if (disconnected) g_cum_disconnects++;
            const char *why = disconnected ? "backend disconnected" : "reply timeout";
            Serial.printf("[INMP441 STT] %s\n", why);
            invalidate_stt_connection(why);
            assistant_conv_notify_error(why);
        }
    } else if (g_stt_client.available() > 0) {
        // Bounded drain of unexpected bytes on idle connection, then isolate socket
        int rx_budget = STT_REPLY_MAX_BYTES_PER_LOOP;
        while (g_stt_client.available() > 0 && rx_budget-- > 0) {
            g_stt_client.read();
        }
        Serial.println("[MIC] Stale response discarded");
        invalidate_stt_connection("unexpected idle data");
    }
}

static bool stt_step_tx_and_handle(uint32_t now) {
    (void)now;
    uint8_t completed_type = 0;
    uint16_t completed_frames = 0;
#ifdef CYNEXIS_TCP_DIAG
    uint8_t prev_tx_state = (uint8_t)g_tx_sm.state;
#endif
    uint32_t no_prog_limit_ms = stt_effective_no_progress_timeout_ms();
    SttTxStepResult res = stt_tx_sm_step_with_timeout(
        &g_tx_sm,
        millis(),
        no_prog_limit_ms,
        lwip_nonblock_send_cb,
        stt_millis_cb,
        nullptr,
        &g_tx_stats,
        &completed_type,
        &completed_frames
    );
#ifdef CYNEXIS_TCP_DIAG
    tcp_diag_on_tx_state(prev_tx_state, (uint8_t)g_tx_sm.state);
#endif

    if (res == TX_STEP_PENDING) {
        return false; // Keep packet; yield immediately to I2S & LVGL
    }
    if (res == TX_STEP_STALLED || res == TX_STEP_PKT_DEADLINE || res == TX_STEP_FATAL) {
        g_cum_tx_fail++;
        g_cum_cancelled_utts++;
        const char *why = (res == TX_STEP_STALLED) ? "tx no progress timeout" :
                          (res == TX_STEP_PKT_DEADLINE) ? "tx packet deadline" : "tx fatal socket error";
        invalidate_stt_connection(why);
        assistant_conv_notify_error(res == TX_STEP_FATAL ? "Audio TX error" : "Audio TX stalled");
        assistant_conv_notify_local_cancel();
        return false;
    }
    if (res == TX_STEP_COMPLETED) {
        if (completed_type == STT_PKT_AUDIO) {
            g_stt_tx_frames += completed_frames;
#ifdef CYNEXIS_TCP_DIAG
            tcp_diag_on_frame_accepted(completed_frames);
#endif
        } else if (completed_type == STT_PKT_END) {
            g_stt_fin_deadline_active = false;
            g_stt_fin_start_ms        = 0;
            g_stt_awaiting_reply      = true;
            g_stt_reply_start_ms = millis(); // Fresh monotonic timestamp after END completes
            g_stt_reply_len = 0;
            // Pause active capture during PROCESSING only after END is fully transmitted
            g_capture_active = false;
            g_stt_utt_active = false;
            reset_vad_and_capture();
            return false;
        }
    }
    return true;
}

static void stt_drain_and_stream(uint32_t now) {
    // 0. Ring-buffer overflow safety: never silently drop frames and submit an incomplete utterance
    if (g_cap_overflow_abort && (g_stt_utt_active || g_stt_pending_end)) {
        g_cum_ovf_cancels++;
        g_cum_cancelled_utts++;
        invalidate_stt_connection("ring buffer full");
        assistant_conv_notify_error("Audio buffer full");
        assistant_conv_notify_local_cancel();
        return;
    }

    // 0b. Whole-finalization bounded deadline (from genuine SPEECH_END through END completion)
    if (g_stt_fin_deadline_active && (g_stt_utt_active || g_stt_pending_end || g_tx_sm.state != TX_IDLE) &&
        (uint32_t)(millis() - g_stt_fin_start_ms) >= STT_TX_FINALIZATION_DEADLINE_MS) {
        g_cum_tx_fail++;
        g_cum_cancelled_utts++;
        invalidate_stt_connection("tx finalization deadline");
        assistant_conv_notify_error("Audio TX stalled");
        assistant_conv_notify_local_cancel();
        return;
    }

    // 1. Advance any pending incremental packet (strictly 1 lwip_send attempt per loop iteration)
    if (g_tx_sm.state == TX_AUDIO_PENDING || g_tx_sm.state == TX_END_PENDING) {
        stt_step_tx_and_handle(now);
        stt_poll_reply(now);
        return;
    }

    // 2. Only when TX_IDLE: queue next audio batch OR END packet (strictly ordered, 1 send/loop)
    if (g_tx_sm.state == TX_IDLE) {
        uint32_t avail = inmp441_capture_available_frames();
        if (avail > 0 && (inmp441_vad_is_speech() || g_stt_pending_end || g_stt_utt_active)) {
            if (g_stt_utt_active && g_stt_client.connected()) {
                uint32_t batch_frames = (avail > STT_TX_BATCH_FRAMES) ? STT_TX_BATCH_FRAMES : avail;
                uint32_t read_count = 0;
                for (uint32_t f = 0; f < batch_frames; f++) {
                    if (inmp441_capture_read_frame(g_stt_batch_tmp[read_count], INMP441_CAPTURE_FRAME_SAMPLES)) {
                        read_count++;
                    } else {
                        break;
                    }
                }
                if (read_count > 0) {
                    stt_tx_sm_queue_audio(&g_tx_sm, STT_PKT_AUDIO, g_stt_batch_tmp[0], (uint16_t)read_count, millis());
                    stt_step_tx_and_handle(now);
                }
            }
        } else if (g_stt_pending_end && avail == 0) {
            g_stt_pending_end = false;
            if (g_stt_utt_active && g_stt_client.connected()) {
                stt_tx_sm_queue_end(&g_tx_sm, STT_PKT_END, millis());
                stt_step_tx_and_handle(now);
            } else {
                g_stt_utt_active = false;
            }
        }
    }

    // 3. Non-blocking bounded poll for transcription reply from PC
    stt_poll_reply(now);
}

static void process_vad_frame(uint32_t now) {
    if (g_vad_frame_count == 0) {
        return;
    }

    float frame_rms = sqrtf((float)((double)g_vad_frame_sum_sq / (double)g_vad_frame_count));
    int32_t frame_peak = g_vad_frame_peak;

    g_vad_frame_sum_sq = 0;
    g_vad_frame_peak   = 0;
    g_vad_frame_count  = 0;

    if (!g_noise_init) {
        g_vad_state = Inmp441VadState::CALIBRATING;
        g_vad_onset_count = 0;
        return;
    }

    if (g_vad_state == Inmp441VadState::CALIBRATING) {
        g_vad_state = Inmp441VadState::IDLE;
    }

    float enter_thresh = g_noise_floor * VAD_START_MULT;
    if (enter_thresh < VAD_MIN_START_RMS) {
        enter_thresh = VAD_MIN_START_RMS;
    }
    float exit_thresh = g_noise_floor * VAD_CONT_MULT;
    if (exit_thresh < VAD_MIN_EXIT_RMS) {
        exit_thresh = VAD_MIN_EXIT_RMS;
    }

    switch (g_vad_state) {
        case Inmp441VadState::IDLE:
            if (g_stt_utt_active || g_stt_pending_end || g_stt_awaiting_reply) {
                g_vad_onset_count = 0;
                g_vad_speech_peak = 0;
                g_cap_preroll_count = 0;
                break;
            }
            if (frame_rms >= enter_thresh) {
                g_vad_onset_count++;
                if (frame_peak > g_vad_speech_peak) {
                    g_vad_speech_peak = frame_peak;
                }
                if (g_vad_onset_count >= VAD_ONSET_FRAMES) {
                    if (!stt_on_speech_start()) {
                        g_vad_state = Inmp441VadState::IDLE;
                        g_vad_onset_count = 0;
                        g_vad_speech_peak = 0;
                        g_cap_preroll_count = 0;
                        break;
                    }
                    g_vad_state = Inmp441VadState::SPEECH;
                    g_vad_onset_count = 0;
                    g_vad_speech_start_ms = now;
                    capture_flush_preroll();
                    capture_push_frame(g_cap_cur_frame);
                    Serial.printf("[INMP441 VAD] SPEECH_START rms=%.1f noise=%.1f enter=%.1f\n",
                                  frame_rms, g_noise_floor, enter_thresh);
                } else {
                    capture_push_preroll(g_cap_cur_frame);
                }
            } else {
                g_vad_onset_count = 0;
                g_vad_speech_peak = 0;
                g_cap_preroll_count = 0;
            }
            break;

        case Inmp441VadState::SPEECH:
            capture_push_frame(g_cap_cur_frame);
            if (frame_peak > g_vad_speech_peak) {
                g_vad_speech_peak = frame_peak;
            }
            if (frame_rms < exit_thresh) {
                g_vad_state = Inmp441VadState::HANGOVER;
                g_vad_hangover_start_ms = now;
            }
            break;

        case Inmp441VadState::HANGOVER:
            capture_push_frame(g_cap_cur_frame);
            if (frame_peak > g_vad_speech_peak) {
                g_vad_speech_peak = frame_peak;
            }
            if (frame_rms >= exit_thresh) {
                g_vad_state = Inmp441VadState::SPEECH;
            } else if ((now - g_vad_hangover_start_ms) >= VAD_HANGOVER_MS) {
                uint32_t duration_ms = now - g_vad_speech_start_ms;
                Serial.printf("[INMP441 VAD] SPEECH_END duration_ms=%lu peak=%ld noise=%.1f\n",
                              (unsigned long)duration_ms,
                              (long)g_vad_speech_peak,
                              g_noise_floor);
                Serial.printf("[INMP441 CAPTURE] frames=%lu queued=%lu tx=%lu drop=%lu ovf=%lu udf=%lu\n",
                              (unsigned long)g_cap_frames_captured,
                              (unsigned long)g_cap_queued,
                              (unsigned long)g_stt_tx_frames,
                              (unsigned long)g_stt_dropped_frames,
                              (unsigned long)g_cap_overflows,
                              (unsigned long)g_cap_underflows);
                g_stt_pending_end         = true;
                g_stt_fin_deadline_active = true;
                g_stt_fin_start_ms        = now;
                g_vad_state               = Inmp441VadState::IDLE;
                g_vad_onset_count = 0;
                g_vad_speech_peak = 0;
            }
            break;

        case Inmp441VadState::CALIBRATING:
            break;
    }
}

static void reset_window_stats() {
    g_win_sum_sq           = 0;
    g_win_sum_abs          = 0;
    g_win_peak             = 0;
    g_win_raw_peak         = 0;
    g_win_samples          = 0;
    g_diag_reads_ok        = 0;
    g_diag_read_err        = 0;
    g_diag_short_reads     = 0;
    g_diag_unaligned_reads = 0;
    g_diag_zero_bufs       = 0;
    g_diag_clips           = 0;
    g_diag_last_err        = ESP_OK;
}

static void update_mic_lifecycle(uint32_t now) {
    if (!g_i2s_ready) {
        g_capture_active = false;
        return;
    }

    // 1. Track Wi-Fi and backend connection state
    bool wifi_ok  = (WiFi.status() == WL_CONNECTED);
    bool conn_now = wifi_ok && g_stt_client.connected();
    if (g_backend_available && !conn_now) {
        bool had_active = g_stt_utt_active || g_stt_pending_end || g_stt_awaiting_reply || (g_tx_sm.state != TX_IDLE);
        g_cum_disconnects++;
        invalidate_stt_connection("backend disconnected");
        if (had_active) {
            g_cum_cancelled_utts++;
            assistant_conv_notify_error("Backend disconnected");
            assistant_conv_notify_local_cancel();
        }
        reset_window_stats();
    }

    // 2. If user wants MIC ON and backend is down, attempt bounded reconnect
    if (g_user_mic_enabled && !g_backend_available) {
        if (wifi_ok) {
            if ((now - g_stt_last_connect_ms) >= STT_RECONNECT_INTERVAL_MS) {
                g_stt_last_connect_ms = now;
                g_stt_client.stop();
                uint32_t t_conn = millis();
                bool ok = g_stt_client.connect(STT_SERVER_HOST, STT_SERVER_PORT, STT_CONNECT_TIMEOUT_MS);
                g_diag_last_conn_ms = millis() - t_conn;
                if (ok) {
                    g_stt_client.setNoDelay(true);
                    g_backend_available = true;
                    g_diag_reconn_count++;
#ifdef CYNEXIS_TCP_DIAG
                    tcp_diag_on_connect(g_stt_client.fd(), g_diag_last_conn_ms);
#endif
                    Serial.printf("[MIC] Backend connected (%lums, reconn=%lu)\n",
                                  (unsigned long)g_diag_last_conn_ms,
                                  (unsigned long)g_diag_reconn_count);
                } else if ((now - g_stt_last_wait_log_ms) >= STT_WAIT_LOG_INTERVAL_MS) {
                    g_stt_last_wait_log_ms = now;
                    Serial.println("[MIC] Waiting for backend");
                }
            }
        } else if ((now - g_stt_last_wait_log_ms) >= STT_WAIT_LOG_INTERVAL_MS) {
            g_stt_last_wait_log_ms = now;
            Serial.println("[MIC] Waiting for Wi-Fi");
        }
    }

    // 3. Cancel any pending request & isolate TCP connection if user disabled mic or playback muted
    if ((!g_user_mic_enabled || g_playback_muted) &&
        (g_stt_utt_active || g_stt_pending_end || g_stt_awaiting_reply || inmp441_vad_is_speech() ||
         g_tx_sm.state != TX_IDLE)) {
        stt_send_cancel_nonblocking();
        g_cum_cancelled_utts++;
        Serial.println("[MIC] Pending utterance cancelled");
        invalidate_stt_connection(!g_user_mic_enabled ? "mic disabled" : "playback muted");
        assistant_conv_notify_local_cancel();
        reset_window_stats();
        return;
    }

    // 4. Compute effective capture state (single-request turn-based: pauses while awaiting reply)
    bool desired_capture = g_i2s_ready && g_user_mic_enabled && wifi_ok &&
                           g_backend_available && !g_playback_muted && !g_stt_awaiting_reply;

    if (desired_capture && !g_capture_active) {
        i2s_zero_dma_buffer(I2S_PORT);
        g_dc_initialized = false;
        g_hp_initialized = false;
        g_setup_ms       = now;
        g_last_valid_ms  = now;
        g_last_report_ms = now;
        reset_vad_and_capture();
        reset_window_stats();
        g_capture_active = true;
        Serial.println("[MIC] VAD reset");
        Serial.println("[MIC] Capture enabled");
    } else if (!desired_capture && g_capture_active) {
        reset_vad_and_capture();
        reset_window_stats();
        g_capture_active = false;
#ifdef CYNEXIS_TCP_DIAG
        if (g_stt_awaiting_reply) {
            tcp_diag_i2s_cap_pause();
        }
#endif
        Serial.println(g_stt_awaiting_reply ? "[MIC] Capture paused (awaiting response)" : "[MIC] Capture disabled");
        Serial.println("[MIC] VAD reset");
    }
}

static void service_tcp_diag_tick() {
#ifdef CYNEXIS_TCP_DIAG
    // Sample diag_now AFTER stt_drain_and_stream() so it never precedes last_progress_ms/packet_start_ms
    // updated inside stt_tx_sm_step() during the same loop iteration.
    uint32_t diag_now = millis();
    bool tx_active = (g_tx_sm.state == TX_AUDIO_PENDING || g_tx_sm.state == TX_END_PENDING || g_tx_sm.state == TX_FAILED);
    uint16_t pend_b = (g_tx_sm.pkt_len > g_tx_sm.pkt_sent) ? (uint16_t)(g_tx_sm.pkt_len - g_tx_sm.pkt_sent) : 0;
    uint32_t pend_age = (tx_active && pend_b > 0) ? (uint32_t)(diag_now - g_tx_sm.packet_start_ms) : 0;
    uint32_t no_prog = (tx_active && pend_b > 0) ? (uint32_t)(diag_now - g_tx_sm.last_progress_ms) : 0;
    uint32_t fin_age = g_stt_fin_deadline_active ? (uint32_t)(diag_now - g_stt_fin_start_ms) : 0;
    tcp_diag_on_tick(
        diag_now,
        g_cap_queued,
        g_cap_high_water,
        pend_b,
        pend_age,
        no_prog,
        g_capture_active,
        stt_effective_no_progress_timeout_ms(),
        g_tx_sm.pkt_type,
        fin_age,
        (uint8_t)g_vad_state
    );
#endif
}

void inmp441_test_loop() {
    static int32_t samples_buffer[BUFFER_SAMPLES];
    uint32_t now = millis();
    if (g_prev_loop_valid) {
        uint32_t loop_dt = now - g_prev_loop_ms;
        if (loop_dt > g_diag_max_loop_ms) {
            g_diag_max_loop_ms = loop_dt;
        }
#ifdef CYNEXIS_TCP_DIAG
        if (g_capture_active) {
            tcp_diag_i2s_cap_gap(loop_dt);
        }
#endif
    }
    g_prev_loop_ms = now;
    g_prev_loop_valid = true;
#if defined(CYNEXIS_TCP_DIAG) && defined(CYNEXIS_I2S_OVF_DIAG) && (CYNEXIS_I2S_OVF_DIAG == 1)
    if (g_i2s_evt_q != nullptr) {
        i2s_event_t evt;
        while (xQueueReceive(g_i2s_evt_q, &evt, 0) == pdTRUE) {
            if (evt.type == I2S_EVENT_RX_Q_OVF) {
                tcp_diag_i2s_rx_ovf(1);
            }
        }
    }
#endif

    if (!g_i2s_ready) {
        g_capture_active = false;
        service_tcp_diag_tick();
        return;
    }

    update_mic_lifecycle(now);

    if (!g_capture_active) {
        // Keep I2S DMA drained without VAD/ring-buffer/streaming, and poll for in-flight reply
        for (int r = 0; r < MAX_READS_PER_LOOP; r++) {
            size_t bytes_read = 0;
            if (i2s_read(I2S_PORT, samples_buffer, sizeof(samples_buffer), &bytes_read, 0) != ESP_OK || bytes_read == 0) {
                break;
            }
        }
        stt_poll_reply(now);
        service_tcp_diag_tick();
        return;
    }

    // Non-blocking drain (up to MAX_READS_PER_LOOP) so LVGL & touch are never blocked
    for (int r = 0; r < MAX_READS_PER_LOOP; r++) {
        size_t bytes_read = 0;
        esp_err_t err = i2s_read(I2S_PORT, samples_buffer, sizeof(samples_buffer), &bytes_read, 0);

        if (err != ESP_OK) {
            g_diag_read_err++;
            g_diag_last_err = err;
#ifdef CYNEXIS_TCP_DIAG
            tcp_diag_i2s_dma_fail();
#endif
            break;
        }

        if (bytes_read == 0) {
            // No DMA buffer ready right now; return control to LVGL
            break;
        }

        g_diag_reads_ok++;
        g_diag_last_bytes = bytes_read;
        if (bytes_read < sizeof(samples_buffer)) {
            g_diag_short_reads++;
        }
        if ((bytes_read % 8) != 0) {
            g_diag_unaligned_reads++;
        }
        g_last_valid_ms = now;

        // Process only complete stereo frames (8 bytes per L+R frame)
        int total_samples = (int)((bytes_read / 8) * 2);
#ifdef CYNEXIS_TCP_DIAG
        tcp_diag_i2s_samples_read((uint32_t)(total_samples / 2));
#endif
        int left_nonzero = 0;

        for (int i = 0; i < total_samples; i += 2) {
            // Even indices = Left channel (WS LOW, L/R = GND)
            int32_t raw = samples_buffer[i];
            if (raw != 0) {
                left_nonzero++;
            }

            // Extract signed 24-bit sample from upper 24 bits of 32-bit I2S frame
            int32_t sample = raw >> 8;

            if (sample >= CLIP_THRESHOLD || sample <= -CLIP_THRESHOLD) {
                g_diag_clips++;
            }

            // DC offset diagnostic tracking (~0.76 Hz EMA in steady state after warmup)
            if (!g_dc_initialized) {
                g_dc_offset = (float)sample;
                g_dc_initialized = true;
            } else {
                float alpha = (now - g_setup_ms < WARMUP_MS) ? 0.02f : 0.0003f;
                g_dc_offset += alpha * ((float)sample - g_dc_offset);
            }

            // 1st-order ~92 Hz high-pass filter for speech-band AC extraction
            float hp = 0.0f;
            if (!g_hp_initialized) {
                g_hp_prev_x = (float)sample;
                g_hp_prev_y = 0.0f;
                g_hp_initialized = true;
            } else {
                hp = HP_FILTER_R * (g_hp_prev_y + (float)sample - g_hp_prev_x);
                g_hp_prev_x = (float)sample;
                g_hp_prev_y = hp;
            }

            // Skip level accumulation during initial filter warmup
            if (now - g_setup_ms < WARMUP_MS) {
                continue;
            }

            int32_t abs_raw = (sample < 0) ? -sample : sample;
            if (abs_raw > g_win_raw_peak) {
                g_win_raw_peak = abs_raw;
            }

            int32_t ac = (int32_t)hp;
            int32_t abs_ac = (ac < 0) ? -ac : ac;

            g_win_sum_sq  += (uint64_t)((int64_t)ac * (int64_t)ac);
            g_win_sum_abs += (uint64_t)abs_ac;
            if (abs_ac > g_win_peak) {
                g_win_peak = abs_ac;
            }
            g_win_samples++;

            // Phase 3 & Phase 4: accumulate 20 ms VAD/PCM frame
            g_cap_cur_frame[g_vad_frame_count] = pcm24_to_16(ac);
#ifdef CYNEXIS_TCP_DIAG
            tcp_diag_i2s_pcm_gen(1);
#endif
            g_vad_frame_sum_sq += (uint64_t)((int64_t)ac * (int64_t)ac);
            if (abs_ac > g_vad_frame_peak) {
                g_vad_frame_peak = abs_ac;
            }
            g_vad_frame_count++;
            if (g_vad_frame_count >= VAD_FRAME_SAMPLES) {
#ifdef CYNEXIS_TCP_DIAG
                tcp_diag_i2s_frame_gen();
#endif
                process_vad_frame(now);
            }
        }

        if (left_nonzero == 0) {
            g_diag_zero_bufs++;
        }
    }

    // Phase 5: Continuously drain capture ring buffer & stream to PC STT receiver
    stt_drain_and_stream(now);
    service_tcp_diag_tick();

    // Report approximately every 500 ms (skip if incremental TCP_DIAG line/snapshot is mid-TX)
#ifdef CYNEXIS_TCP_DIAG
    if (tcp_diag_is_tx_busy()) {
        return;
    }
#endif
    uint32_t elapsed_ms = now - g_last_report_ms;
    if (elapsed_ms < REPORT_INTERVAL_MS) {
        return;
    }
    g_last_report_ms = now;

    // Check for I2S stall
    if (now - g_last_valid_ms >= STALL_TIMEOUT_MS) {
        Serial.printf("[INMP441 DIAG] STALL: no I2S data for %lu ms (err=%d %s)\n",
                      (unsigned long)(now - g_last_valid_ms),
                      g_diag_last_err,
                      esp_err_to_name(g_diag_last_err));
        reset_window_stats();
        return;
    }

    if (g_win_samples == 0) {
        reset_window_stats();
        return;
    }

    // Phase 2 level calculations
    float rms = sqrtf((float)((double)g_win_sum_sq / (double)g_win_samples));
    float avg = (float)((double)g_win_sum_abs / (double)g_win_samples);
    int32_t peak = g_win_peak;

    // Asymmetric RMS smoothing across 500 ms windows: preserve attack, faster release
    if (g_smoothed_rms <= 0.0f) {
        g_smoothed_rms = rms;
    } else if (rms >= g_smoothed_rms) {
        g_smoothed_rms = 0.65f * g_smoothed_rms + 0.35f * rms;
    } else {
        g_smoothed_rms = 0.25f * g_smoothed_rms + 0.75f * rms;
    }

    // Adaptive background noise floor (bounded 4-window min-RMS init, then relative tracking only when VAD is IDLE)
    if (!g_noise_init) {
        if (g_noise_init_count == 0 || rms < g_noise_init_min) {
            g_noise_init_min = rms;
        }
        g_noise_init_count++;
        g_noise_floor = g_noise_init_min;
        if (g_noise_init_count >= NOISE_INIT_WINDOWS) {
            g_noise_init = true;
        }
    } else if (g_vad_state == Inmp441VadState::IDLE) {
        if (rms < g_noise_floor) {
            g_noise_floor = 0.85f * g_noise_floor + 0.15f * rms;
        } else if (rms < g_noise_floor * 1.5f) {
            g_noise_floor = 0.97f * g_noise_floor + 0.03f * rms;
        }
    }

    // Relative SOUND / SILENCE decision with hysteresis
    float enter_thresh = g_noise_floor * 1.8f;
    float exit_thresh  = g_noise_floor * 1.4f;
    if (!g_sound_active && g_smoothed_rms > enter_thresh) {
        g_sound_active = true;
    } else if (g_sound_active && g_smoothed_rms < exit_thresh) {
        g_sound_active = false;
    }

    // Phase 1 compact health line + Phase 2 level report
    Serial.printf("[INMP441 DIAG] elapsed_ms=%lu reads=%lu err=%lu bytes=%u short=%lu unaligned=%lu samples=%lu zero_buf=%lu clips=%lu raw_peak=%ld dc=%.0f smooth_rms=%.1f\n",
                  (unsigned long)elapsed_ms,
                  (unsigned long)g_diag_reads_ok,
                  (unsigned long)g_diag_read_err,
                  (unsigned int)g_diag_last_bytes,
                  (unsigned long)g_diag_short_reads,
                  (unsigned long)g_diag_unaligned_reads,
                  (unsigned long)g_win_samples,
                  (unsigned long)g_diag_zero_bufs,
                  (unsigned long)g_diag_clips,
                  (long)g_win_raw_peak,
                  g_dc_offset,
                  g_smoothed_rms);

    Serial.println("[INMP441 LEVEL]");
    Serial.printf("RMS=%.1f\n", rms);
    Serial.printf("PEAK=%ld\n", (long)peak);
    Serial.printf("AVG=%.1f\n", avg);
    Serial.printf("NOISE_FLOOR=%.1f\n", g_noise_floor);
    Serial.printf("STATUS=%s\n", g_sound_active ? "SOUND" : "SILENCE");

    float vad_enter = fmaxf(g_noise_floor * VAD_START_MULT, VAD_MIN_START_RMS);
    float vad_exit  = fmaxf(g_noise_floor * VAD_CONT_MULT, VAD_MIN_EXIT_RMS);
    Serial.printf("[INMP441 VAD] STATE=%s enter=%.1f exit=%.1f\n",
                  vad_state_name(g_vad_state),
                  vad_enter,
                  vad_exit);
    Serial.printf("[INMP441 CAPTURE] queued=%lu/%d captured=%lu tx=%lu drop=%lu ovf=%lu udf=%lu conn=%d\n",
                  (unsigned long)g_cap_queued,
                  INMP441_CAPTURE_RING_FRAMES,
                  (unsigned long)g_cap_frames_captured,
                  (unsigned long)g_stt_tx_frames,
                  (unsigned long)g_stt_dropped_frames,
                  (unsigned long)g_cap_overflows,
                  (unsigned long)g_cap_underflows,
                  g_stt_client.connected() ? 1 : 0);
    uint32_t ts_now = millis();
#ifdef CYNEXIS_HEAP_RING
    uint32_t frame_ts = g_cap_frame_ts ? g_cap_frame_ts[g_cap_tail] : 0;
#else
    uint32_t frame_ts = g_cap_frame_ts[g_cap_tail];
#endif
    uint32_t oldest_age_ms = (g_cap_queued > 0 && (int32_t)(ts_now - frame_ts) >= 0) ? (uint32_t)(ts_now - frame_ts) : 0;
    uint16_t pending_bytes = (g_tx_sm.pkt_len > g_tx_sm.pkt_sent) ? (uint16_t)(g_tx_sm.pkt_len - g_tx_sm.pkt_sent) : 0;
    Serial.printf("[NET DIAG] max_loop_ms=%lu max_send_ms=%lu eagain=%lu partial=%lu pending_b=%u ring_hwm=%lu age_ms=%lu max_stall_ms=%lu tx_fail=%lu utt_cancel=%lu pkt_cancel=%lu pkt_cf=%lu ovf_cancel=%lu cum_ovf=%lu rej_f=%lu cum_disc=%lu disc_f=%lu drop=%lu reconn=%lu heap=%lu min_heap=%lu\n",
                  (unsigned long)g_diag_max_loop_ms,
                  (unsigned long)g_tx_stats.max_send_ms,
                  (unsigned long)g_tx_stats.eagain_count,
                  (unsigned long)g_tx_stats.partial_writes,
                  (unsigned int)pending_bytes,
                  (unsigned long)g_cap_high_water,
                  (unsigned long)oldest_age_ms,
                  (unsigned long)g_tx_stats.max_no_progress_ms,
                  (unsigned long)g_cum_tx_fail,
                  (unsigned long)g_cum_cancelled_utts,
                  (unsigned long)g_cum_cancelled_pkts,
                  (unsigned long)g_cum_cancelled_pkt_f,
                  (unsigned long)g_cum_ovf_cancels,
                  (unsigned long)g_cum_overflows,
                  (unsigned long)g_cum_rejected_frames,
                  (unsigned long)g_cum_disconnects,
                  (unsigned long)g_cum_discarded_frames,
                  (unsigned long)g_stt_dropped_frames,
                  (unsigned long)g_diag_reconn_count,
                  (unsigned long)ESP.getFreeHeap(),
                  (unsigned long)ESP.getMinFreeHeap());
    g_diag_max_loop_ms            = 0;
    g_tx_stats.max_send_ms        = 0;
    g_tx_stats.max_no_progress_ms = 0;

    reset_window_stats();
}
