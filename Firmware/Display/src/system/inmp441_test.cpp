#include "inmp441_test.h"
#include <WiFi.h>
#include <driver/i2s.h>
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
#define VAD_HANGOVER_MS    400     // 400 ms hangover before declaring SPEECH_END

// Phase 5 PC STT TCP Streaming configuration
#define STT_SERVER_HOST       "192.168.137.1"
#define STT_SERVER_PORT       8765
#define STT_PKT_AUDIO         0x01
#define STT_PKT_END           0x02
#define STT_CONNECT_TIMEOUT_MS 150
#define STT_REPLY_TIMEOUT_MS  5000
#define STT_TX_BATCH_FRAMES   8    // Up to 8 x 20 ms = 160 ms per loop pass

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

// Phase 4 Audio Capture state (static ring buffer, zero dynamic allocation)
static int16_t  g_cap_ring[INMP441_CAPTURE_RING_FRAMES][INMP441_CAPTURE_FRAME_SAMPLES];
static int16_t  g_cap_preroll[VAD_ONSET_FRAMES][INMP441_CAPTURE_FRAME_SAMPLES];
static int16_t  g_cap_cur_frame[INMP441_CAPTURE_FRAME_SAMPLES];
static uint8_t  g_cap_preroll_idx      = 0;
static uint8_t  g_cap_preroll_count    = 0;
static uint16_t g_cap_head             = 0;
static uint16_t g_cap_tail             = 0;
static uint32_t g_cap_queued           = 0;
static uint32_t g_cap_frames_captured  = 0;
static uint32_t g_cap_overflows        = 0;
static uint32_t g_cap_underflows       = 0;

// Phase 5 STT TCP streaming state
static WiFiClient g_stt_client;
static int16_t    g_stt_tx_batch[STT_TX_BATCH_FRAMES][INMP441_CAPTURE_FRAME_SAMPLES];
static bool       g_stt_utt_active       = false;
static bool       g_stt_pending_end      = false;
static bool       g_stt_awaiting_reply   = false;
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

void inmp441_test_setup() {
    Serial.println("[INMP441] Phase 1 & 2 Setup");
    Serial.printf("[INMP441] Pins: WS=%d, SCK=%d, SD=%d, L/R=GND (Left)\n", I2S_WS, I2S_SCK, I2S_SD);
    Serial.printf("[INMP441] Format: %d Hz, 32-bit, RIGHT_LEFT, DMA=%dx%d\n", SAMPLE_RATE, 8, BUFFER_SAMPLES);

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

    esp_err_t err_install = i2s_driver_install(I2S_PORT, &i2s_config, 0, NULL);
    Serial.printf("[INMP441 DIAG] driver_install = %d (%s)\n", err_install, esp_err_to_name(err_install));

    esp_err_t err_pin = i2s_set_pin(I2S_PORT, &pin_config);
    Serial.printf("[INMP441 DIAG] set_pin = %d (%s)\n", err_pin, esp_err_to_name(err_pin));

    esp_err_t err_start = i2s_start(I2S_PORT);
    Serial.printf("[INMP441 DIAG] start = %d (%s)\n", err_start, esp_err_to_name(err_start));

    if (err_install == ESP_OK && err_pin == ESP_OK && err_start == ESP_OK) {
        Serial.println("[INMP441] I2S Driver Initialized & Started Successfully");
    } else {
        Serial.println("[INMP441] ERROR: I2S Initialization Failed!");
    }

    uint32_t now = millis();
    g_setup_ms       = now;
    g_last_valid_ms  = now;
    g_last_report_ms = now;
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
    if (g_cap_queued >= INMP441_CAPTURE_RING_FRAMES) {
        g_cap_overflows++;
        return;
    }
    for (int i = 0; i < INMP441_CAPTURE_FRAME_SAMPLES; i++) {
        g_cap_ring[g_cap_head][i] = frame[i];
    }
    g_cap_head = (uint16_t)((g_cap_head + 1) % INMP441_CAPTURE_RING_FRAMES);
    g_cap_queued++;
    g_cap_frames_captured++;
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

static bool stt_send_packet(uint8_t pkt_type, const uint8_t *payload, uint32_t payload_len) {
    if (!g_stt_client.connected()) {
        return false;
    }
    uint8_t hdr[5];
    hdr[0] = pkt_type;
    std::memcpy(&hdr[1], &payload_len, sizeof(payload_len));

    if (g_stt_client.write(hdr, sizeof(hdr)) != sizeof(hdr)) {
        return false;
    }
    if (payload_len > 0 && payload != nullptr) {
        size_t sent = 0;
        while (sent < payload_len) {
            size_t n = g_stt_client.write(payload + sent, payload_len - sent);
            if (n == 0) {
                return false;
            }
            sent += n;
        }
    }
    return true;
}

static void stt_on_speech_start() {
    if (WiFi.status() != WL_CONNECTED) {
        g_stt_utt_active = false;
        return;
    }
    if (!g_stt_client.connected()) {
        g_stt_client.stop();
        if (!g_stt_client.connect(STT_SERVER_HOST, STT_SERVER_PORT, STT_CONNECT_TIMEOUT_MS)) {
            Serial.printf("[INMP441 STT] TCP connect failed (%s:%d)\n", STT_SERVER_HOST, STT_SERVER_PORT);
            g_stt_utt_active = false;
            return;
        }
        g_stt_client.setNoDelay(true);
        Serial.printf("[INMP441 STT] Connected to %s:%d\n", STT_SERVER_HOST, STT_SERVER_PORT);
    }
    g_stt_utt_active = true;
}

static void stt_drain_and_stream(uint32_t now) {
    // 1. Drain available capture frames in bounded batches so LVGL & I2S stay responsive
    uint32_t avail = inmp441_capture_available_frames();
    if (avail > 0 && (inmp441_vad_is_speech() || g_stt_pending_end || g_stt_utt_active)) {
        uint32_t batch_frames = (avail > STT_TX_BATCH_FRAMES) ? STT_TX_BATCH_FRAMES : avail;
        uint32_t read_count = 0;
        for (uint32_t f = 0; f < batch_frames; f++) {
            if (inmp441_capture_read_frame(g_stt_tx_batch[read_count], INMP441_CAPTURE_FRAME_SAMPLES)) {
                read_count++;
            } else {
                break;
            }
        }
        if (read_count > 0) {
            if (g_stt_utt_active && g_stt_client.connected()) {
                uint32_t bytes_to_send = read_count * INMP441_CAPTURE_FRAME_SAMPLES * sizeof(int16_t);
                if (stt_send_packet(STT_PKT_AUDIO, (const uint8_t *)g_stt_tx_batch[0], bytes_to_send)) {
                    g_stt_tx_frames += read_count;
                } else {
                    g_stt_client.stop();
                    g_stt_utt_active = false;
                    g_stt_dropped_frames += read_count;
                }
            } else {
                g_stt_dropped_frames += read_count;
            }
        }
    }

    // 2. Once all queued frames for an ended utterance are drained, send explicit END packet
    if (g_stt_pending_end && inmp441_capture_available_frames() == 0) {
        g_stt_pending_end = false;
        if (g_stt_utt_active && g_stt_client.connected()) {
            if (stt_send_packet(STT_PKT_END, nullptr, 0)) {
                g_stt_awaiting_reply = true;
                g_stt_reply_start_ms = now;
                g_stt_reply_len = 0;
            } else {
                g_stt_client.stop();
            }
        }
        g_stt_utt_active = false;
    }

    // 3. Non-blocking poll for transcription reply from PC
    if (g_stt_awaiting_reply) {
        while (g_stt_client.available() > 0) {
            int c = g_stt_client.read();
            if (c < 0) break;
            if (c == '\n') {
                g_stt_reply_buf[g_stt_reply_len] = '\0';
                if (g_stt_reply_len > 0 && g_stt_reply_buf[g_stt_reply_len - 1] == '\r') {
                    g_stt_reply_buf[g_stt_reply_len - 1] = '\0';
                }
                Serial.printf("[INMP441 STT] \"%s\" (tx=%lu drop=%lu)\n",
                              g_stt_reply_buf,
                              (unsigned long)g_stt_tx_frames,
                              (unsigned long)g_stt_dropped_frames);
                g_stt_awaiting_reply = false;
                g_stt_reply_len = 0;
                break;
            }
            if (g_stt_reply_len < sizeof(g_stt_reply_buf) - 1) {
                g_stt_reply_buf[g_stt_reply_len++] = (char)c;
            }
        }
        if (g_stt_awaiting_reply && ((now - g_stt_reply_start_ms) >= STT_REPLY_TIMEOUT_MS || !g_stt_client.connected())) {
            Serial.println("[INMP441 STT] Reply timeout or disconnected");
            g_stt_awaiting_reply = false;
            g_stt_reply_len = 0;
        }
    }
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
            if (frame_rms >= enter_thresh) {
                g_vad_onset_count++;
                if (frame_peak > g_vad_speech_peak) {
                    g_vad_speech_peak = frame_peak;
                }
                if (g_vad_onset_count >= VAD_ONSET_FRAMES) {
                    g_vad_state = Inmp441VadState::SPEECH;
                    g_vad_onset_count = 0;
                    g_vad_speech_start_ms = now;
                    stt_on_speech_start();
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
                g_stt_pending_end = true;
                g_vad_state = Inmp441VadState::IDLE;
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

void inmp441_test_loop() {
    static int32_t samples_buffer[BUFFER_SAMPLES];
    uint32_t now = millis();

    // Non-blocking drain (up to MAX_READS_PER_LOOP) so LVGL & touch are never blocked
    for (int r = 0; r < MAX_READS_PER_LOOP; r++) {
        size_t bytes_read = 0;
        esp_err_t err = i2s_read(I2S_PORT, samples_buffer, sizeof(samples_buffer), &bytes_read, 0);

        if (err != ESP_OK) {
            g_diag_read_err++;
            g_diag_last_err = err;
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
            g_vad_frame_sum_sq += (uint64_t)((int64_t)ac * (int64_t)ac);
            if (abs_ac > g_vad_frame_peak) {
                g_vad_frame_peak = abs_ac;
            }
            g_vad_frame_count++;
            if (g_vad_frame_count >= VAD_FRAME_SAMPLES) {
                process_vad_frame(now);
            }
        }

        if (left_nonzero == 0) {
            g_diag_zero_bufs++;
        }
    }

    // Phase 5: Continuously drain capture ring buffer & stream to PC STT receiver
    stt_drain_and_stream(now);

    // Report approximately every 500 ms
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

    reset_window_stats();
}
