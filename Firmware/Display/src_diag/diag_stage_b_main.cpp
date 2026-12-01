// VA-3.4.9 Stage B — Event Channel Isolation Firmware
// Reuses production assistant_conversation.cpp (:8766) + stt_tx_sm.cpp (:8765)
// No I2S, no mic, no VAD, no LVGL, no TFT, no Touch, no AI, no robot control.

#include <Arduino.h>
#include <WiFi.h>
#include <lwip/sockets.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <errno.h>
#include <cstring>
#include "wifi_config.h"
#include "system/stt_tx_sm.h"
#include "system/inmp441_test.h"
#include "system/assistant_conversation.h"

#define DIAG_SERVER_HOST            "192.168.137.1"
#define DIAG_AUDIO_PORT             8765
#define DIAG_CONNECT_TIMEOUT_MS     200
#define DIAG_RECONNECT_INTERVAL_MS  1500
#define DIAG_REPLY_TIMEOUT_MS       30000
#define DIAG_REPLY_MAX_BYTES_LOOP   128

#define DIAG_PKT_AUDIO              0x01
#define DIAG_PKT_END                0x02

#define DIAG_FRAME_SAMPLES          320
#define DIAG_FRAME_BYTES            (DIAG_FRAME_SAMPLES * 2) // 640 bytes
#define DIAG_FRAME_INTERVAL_US      20000ULL                 // 20 ms -> 32,000 B/s
#define DIAG_RING_FRAMES            50

// Deterministic synthetic 50-frame ring buffer
static int16_t  g_ring[DIAG_RING_FRAMES][DIAG_FRAME_SAMPLES];
static uint32_t g_ring_head = 0;
static uint32_t g_ring_tail = 0;
static uint32_t g_ring_count = 0;
static uint32_t g_ring_hwm = 0;
static bool     g_ring_overflow = false;
static int16_t  g_batch_tmp[STT_TX_BATCH_FRAMES][DIAG_FRAME_SAMPLES];

// Audio socket & TX state machine (port 8766 is owned by production assistant_conversation.cpp)
static WiFiClient g_audio_client;
static SttTxSm    g_tx_sm;
static SttTxStats g_tx_stats = {};
static uint32_t   g_last_conn_attempt_ms = 0;
static bool       g_awaiting_reply = false;
static uint32_t   g_reply_start_ms = 0;
static char       g_reply_buf[64];
static uint8_t    g_reply_len = 0;

// Diagnostic counters
static uint64_t g_gen_frames = 0;
static uint64_t g_gen_bytes = 0;
static uint64_t g_tx_lwip_bytes = 0;
static uint64_t g_discarded_bytes = 0;
static uint32_t g_ack_ok_count = 0;
static uint32_t g_ack_err_count = 0;
static uint32_t g_tx_stall_count = 0;
static uint32_t g_tx_fatal_count = 0;
static uint32_t g_ovf_abort_count = 0;
static uint32_t g_reconn_count = 0;
static uint32_t g_reconn_fail_count = 0;
static uint32_t g_reconn_max_ms = 0;
static uint32_t g_max_loop_ms = 0;
static uint32_t g_wifi_disc_count = 0;
static int      g_last_sock_errno = 0;
static uint32_t g_last_diag_print_ms = 0;
static uint32_t g_last_conv_ver = 0;

enum DiagTestId : uint8_t {
    TEST_NONE = 0,
    TEST_D1_IDLE_60S = 1,
    TEST_D2_5X2S = 2,
    TEST_D3_5X5S = 3,
    TEST_D4_5X10S = 4,
    TEST_D5_CONT_60S = 5,
    TEST_D6_5MIN = 6,
    TEST_D7_5X_RECONN = 7
};

static DiagTestId g_active_test = TEST_NONE;
static uint32_t   g_test_start_ms = 0;
static uint32_t   g_utt_target_count = 0;
static uint32_t   g_utt_done_count = 0;
static uint32_t   g_utt_frames_target = 0;
static uint32_t   g_utt_frames_generated = 0;
static uint32_t   g_utt_pause_ms = 1000;
static uint32_t   g_pause_start_ms = 0;
static bool       g_in_utterance = false;
static bool       g_pending_end = false;
static bool       g_in_pause = false;
static uint64_t   g_next_frame_us = 0;

// Minimal inmp441_* stubs required by production assistant_conversation.cpp
bool inmp441_is_enabled() { return (g_active_test != TEST_NONE && g_active_test != TEST_D1_IDLE_60S); }
bool inmp441_is_backend_connected() { return g_audio_client.connected(); }
bool inmp441_is_processing() { return g_pending_end || g_awaiting_reply || (g_tx_sm.state == TX_END_PENDING); }
bool inmp441_vad_is_speech() { return g_in_utterance; }
bool inmp441_is_capture_active() { return g_in_utterance; }

static void print_mem_snapshot(const char *label) {
    Serial.printf(
        "[MEM %s] free=%u min=%u internal=%u largest_int=%u dma=%u stack_hwm=%u core=%d prio=%u\n",
        label,
        (unsigned)ESP.getFreeHeap(),
        (unsigned)ESP.getMinFreeHeap(),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA),
        (unsigned)uxTaskGetStackHighWaterMark(NULL),
        (int)xPortGetCoreID(),
        (unsigned)uxTaskPriorityGet(NULL)
    );
}

static void on_wifi_event(WiFiEvent_t event, WiFiEventInfo_t info) {
    switch (event) {
        case ARDUINO_EVENT_WIFI_STA_CONNECTED:
            Serial.printf("[WIFI EVT] STA_CONNECTED ch=%u\n", info.wifi_sta_connected.channel);
            break;
        case ARDUINO_EVENT_WIFI_STA_GOT_IP:
            Serial.printf("[WIFI EVT] GOT_IP ip=%s gw=%s rssi=%d\n",
                          WiFi.localIP().toString().c_str(),
                          WiFi.gatewayIP().toString().c_str(),
                          WiFi.RSSI());
            break;
        case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
            g_wifi_disc_count++;
            Serial.printf("[WIFI EVT] STA_DISCONNECTED reason=%u count=%lu\n",
                          (unsigned)info.wifi_sta_disconnected.reason,
                          (unsigned long)g_wifi_disc_count);
            break;
        default:
            break;
    }
}

static uint32_t diag_millis_cb(void *) { return millis(); }

static int diag_lwip_send_cb(void *, const uint8_t *buf, size_t len, int *out_errno) {
    int fd = g_audio_client.fd();
    if (fd < 0) {
        if (out_errno) *out_errno = ENOTCONN;
        g_last_sock_errno = ENOTCONN;
        return -1;
    }
    int r = lwip_send(fd, buf, len, MSG_DONTWAIT);
    if (r < 0) {
        g_last_sock_errno = errno;
        if (out_errno) *out_errno = g_last_sock_errno;
    }
    return r;
}

static void ring_reset() {
    g_ring_head = 0;
    g_ring_tail = 0;
    g_ring_count = 0;
    g_ring_overflow = false;
}

static bool ring_push_synthetic_frame(uint64_t frame_seq) {
    if (g_ring_count >= DIAG_RING_FRAMES) {
        g_ring_overflow = true;
        return false;
    }
    int16_t *dst = g_ring[g_ring_head];
    uint8_t seq_tag = (uint8_t)(frame_seq & 0xFF);
    for (uint16_t i = 0; i < DIAG_FRAME_SAMPLES; i++) {
        dst[i] = (int16_t)(((uint16_t)seq_tag << 8) | (uint8_t)(i & 0xFF));
    }
    g_ring_head = (g_ring_head + 1) % DIAG_RING_FRAMES;
    g_ring_count++;
    if (g_ring_count > g_ring_hwm) g_ring_hwm = g_ring_count;
    return true;
}

static bool ring_pop_frame(int16_t *out_pcm) {
    if (g_ring_count == 0) return false;
    memcpy(out_pcm, g_ring[g_ring_tail], DIAG_FRAME_BYTES);
    g_ring_tail = (g_ring_tail + 1) % DIAG_RING_FRAMES;
    g_ring_count--;
    return true;
}

static void reset_audio_socket(const char *reason) {
    g_audio_client.stop();
    if (g_tx_sm.state == TX_AUDIO_PENDING || g_tx_sm.state == TX_END_PENDING || g_tx_sm.state == TX_FAILED) {
        g_discarded_bytes += (uint64_t)g_tx_sm.pkt_frames * DIAG_FRAME_BYTES;
    }
    g_discarded_bytes += (uint64_t)g_ring_count * DIAG_FRAME_BYTES;
    stt_tx_sm_reset(&g_tx_sm);
    ring_reset();
    g_awaiting_reply = false;
    g_pending_end = false;
    g_in_utterance = false;
    g_reply_len = 0;
    Serial.printf("[DIAG SOCK] Reset audio socket (%s)\n", reason);
}

static void print_stats(const char *tag) {
    Serial.printf(
        "[%s] wifi=%d rssi=%d audio=%d evt=%d evt_ver=%lu evt_cnt=%u reconn=%lu(fail=%lu,max_ms=%lu) "
        "gen_B=%llu tx_lwip_B=%llu disc_B=%llu ack_ok=%lu ack_err=%lu "
        "eagain=%lu partial=%lu max_send_ms=%lu max_stall_ms=%lu max_loop_ms=%lu "
        "ring_hwm=%lu tx_stall=%lu tx_fatal=%lu ovf=%lu errno=%d "
        "heap=%u min_heap=%u int=%u largest=%u dma=%u\n",
        tag,
        (int)WiFi.status(),
        (int)WiFi.RSSI(),
        g_audio_client.connected() ? 1 : 0,
        assistant_conv_is_event_connected() ? 1 : 0,
        (unsigned long)assistant_conv_get_version(),
        (unsigned)assistant_conv_get_count(),
        (unsigned long)g_reconn_count,
        (unsigned long)g_reconn_fail_count,
        (unsigned long)g_reconn_max_ms,
        (unsigned long long)g_gen_bytes,
        (unsigned long long)g_tx_lwip_bytes,
        (unsigned long long)g_discarded_bytes,
        (unsigned long)g_ack_ok_count,
        (unsigned long)g_ack_err_count,
        (unsigned long)g_tx_stats.eagain_count,
        (unsigned long)g_tx_stats.partial_writes,
        (unsigned long)g_tx_stats.max_send_ms,
        (unsigned long)g_tx_stats.max_no_progress_ms,
        (unsigned long)g_max_loop_ms,
        (unsigned long)g_ring_hwm,
        (unsigned long)g_tx_stall_count,
        (unsigned long)g_tx_fatal_count,
        (unsigned long)g_ovf_abort_count,
        g_last_sock_errno,
        (unsigned)ESP.getFreeHeap(),
        (unsigned)ESP.getMinFreeHeap(),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA)
    );
}

static void ensure_audio_connected(uint32_t now_ms) {
    if (WiFi.status() != WL_CONNECTED) return;
    if (!g_audio_client.connected() && (now_ms - g_last_conn_attempt_ms >= DIAG_RECONNECT_INTERVAL_MS)) {
        g_last_conn_attempt_ms = now_ms;
        uint32_t t0 = millis();
        g_audio_client.stop();
        if (g_audio_client.connect(DIAG_SERVER_HOST, DIAG_AUDIO_PORT, DIAG_CONNECT_TIMEOUT_MS)) {
            uint32_t dt = millis() - t0;
            g_reconn_count++;
            if (dt > g_reconn_max_ms) g_reconn_max_ms = dt;
            Serial.printf("[DIAG AUDIO] Connected %s:%d (%lums, reconn=%lu)\n",
                          DIAG_SERVER_HOST, DIAG_AUDIO_PORT, (unsigned long)dt, (unsigned long)g_reconn_count);
        } else {
            g_reconn_fail_count++;
            Serial.printf("[DIAG AUDIO] Connect failed (fails=%lu)\n", (unsigned long)g_reconn_fail_count);
        }
    }
}

static void start_next_utterance() {
    ring_reset();
    stt_tx_sm_reset(&g_tx_sm);
    g_utt_frames_generated = 0;
    g_in_utterance = true;
    g_pending_end = false;
    g_in_pause = false;
    g_next_frame_us = esp_timer_get_time();
}

static void stop_test(const char *status) {
    print_stats(status);
    g_active_test = TEST_NONE;
    g_in_utterance = false;
    g_pending_end = false;
    g_in_pause = false;
}

static void begin_test(DiagTestId id, uint32_t utts, uint32_t frames_per_utt, uint32_t pause_ms, const char *label) {
    g_active_test = id;
    g_test_start_ms = millis();
    g_utt_target_count = utts;
    g_utt_done_count = 0;
    g_utt_frames_target = frames_per_utt;
    g_utt_pause_ms = pause_ms;
    g_in_utterance = false;
    g_pending_end = false;
    g_in_pause = false;
    Serial.printf("\n=== START %s ===\n", label);
    if (id != TEST_D1_IDLE_60S) start_next_utterance();
}

static void poll_audio_reply(uint32_t now_ms) {
    if (!g_awaiting_reply) return;
    int budget = DIAG_REPLY_MAX_BYTES_LOOP;
    while (g_audio_client.available() > 0 && budget-- > 0) {
        int c = g_audio_client.read();
        if (c < 0) break;
        if (c == '\n') {
            g_reply_buf[g_reply_len] = '\0';
            if (g_reply_len > 0 && g_reply_buf[g_reply_len - 1] == '\r') {
                g_reply_buf[g_reply_len - 1] = '\0';
            }
            if (strcmp(g_reply_buf, "OK") == 0) g_ack_ok_count++; else g_ack_err_count++;
            g_awaiting_reply = false;
            g_reply_len = 0;
            g_utt_done_count++;
            assistant_conv_notify_turn_complete();
            Serial.printf("[DIAG UTT] %lu/%lu reply=\"%s\"\n",
                          (unsigned long)g_utt_done_count, (unsigned long)g_utt_target_count, g_reply_buf);

            if (g_active_test == TEST_D7_5X_RECONN) {
                reset_audio_socket("D7 controlled disconnect");
            }
            if (g_utt_done_count >= g_utt_target_count) {
                stop_test("TEST_PASS");
            } else {
                g_in_pause = true;
                g_pause_start_ms = millis();
            }
            return;
        }
        if (g_reply_len < sizeof(g_reply_buf) - 1) g_reply_buf[g_reply_len++] = (char)c;
    }
    if ((uint32_t)(now_ms - g_reply_start_ms) >= DIAG_REPLY_TIMEOUT_MS || !g_audio_client.connected()) {
        g_ack_err_count++;
        const char *why = !g_audio_client.connected() ? "backend disconnected" : "reply timeout";
        reset_audio_socket(why);
        assistant_conv_notify_error(why);
        stop_test("TEST_FAIL");
    }
}

static void step_tx_and_stream() {
    if (g_ring_overflow) {
        g_ovf_abort_count++;
        reset_audio_socket("ring buffer full");
        assistant_conv_notify_error("Audio buffer full");
        stop_test("TEST_FAIL_OVF");
        return;
    }
    if (g_tx_sm.state == TX_AUDIO_PENDING || g_tx_sm.state == TX_END_PENDING) {
        uint8_t ctype = 0;
        uint16_t cframes = 0;
        SttTxStepResult res = stt_tx_sm_step(
            &g_tx_sm, millis(), diag_lwip_send_cb, diag_millis_cb, nullptr, &g_tx_stats, &ctype, &cframes);
        if (res == TX_STEP_STALLED || res == TX_STEP_FATAL) {
            if (res == TX_STEP_STALLED) g_tx_stall_count++; else g_tx_fatal_count++;
            reset_audio_socket(res == TX_STEP_STALLED ? "tx stall timeout" : "tx fatal error");
            assistant_conv_notify_error(res == TX_STEP_STALLED ? "Audio TX stalled" : "Audio TX error");
            stop_test("TEST_FAIL_TX");
            return;
        }
        if (res == TX_STEP_COMPLETED) {
            if (ctype == DIAG_PKT_AUDIO) {
                g_tx_lwip_bytes += (uint64_t)cframes * DIAG_FRAME_BYTES;
            } else if (ctype == DIAG_PKT_END) {
                g_awaiting_reply = true;
                g_reply_start_ms = millis();
                g_reply_len = 0;
            }
        }
        return;
    }
    if (g_tx_sm.state == TX_IDLE) {
        if (g_ring_count > 0 && g_audio_client.connected()) {
            uint32_t batch = (g_ring_count > STT_TX_BATCH_FRAMES) ? STT_TX_BATCH_FRAMES : g_ring_count;
            uint32_t n = 0;
            while (n < batch && ring_pop_frame(g_batch_tmp[n])) n++;
            if (n > 0) {
                stt_tx_sm_queue_audio(&g_tx_sm, DIAG_PKT_AUDIO, g_batch_tmp[0], (uint16_t)n, millis());
                uint8_t ctype = 0;
                uint16_t cframes = 0;
                SttTxStepResult res = stt_tx_sm_step(
                    &g_tx_sm, millis(), diag_lwip_send_cb, diag_millis_cb, nullptr, &g_tx_stats, &ctype, &cframes);
                if (res == TX_STEP_STALLED || res == TX_STEP_FATAL) {
                    if (res == TX_STEP_STALLED) g_tx_stall_count++; else g_tx_fatal_count++;
                    reset_audio_socket(res == TX_STEP_STALLED ? "tx stall timeout" : "tx fatal error");
                    assistant_conv_notify_error(res == TX_STEP_STALLED ? "Audio TX stalled" : "Audio TX error");
                    stop_test("TEST_FAIL_TX");
                    return;
                }
                if (res == TX_STEP_COMPLETED && ctype == DIAG_PKT_AUDIO) {
                    g_tx_lwip_bytes += (uint64_t)cframes * DIAG_FRAME_BYTES;
                }
            }
        } else if (g_pending_end && g_ring_count == 0 && g_audio_client.connected()) {
            g_pending_end = false;
            stt_tx_sm_queue_end(&g_tx_sm, DIAG_PKT_END, millis());
            uint8_t ctype = 0;
            uint16_t cframes = 0;
            SttTxStepResult res = stt_tx_sm_step(
                &g_tx_sm, millis(), diag_lwip_send_cb, diag_millis_cb, nullptr, &g_tx_stats, &ctype, &cframes);
            if (res == TX_STEP_STALLED || res == TX_STEP_FATAL) {
                if (res == TX_STEP_STALLED) g_tx_stall_count++; else g_tx_fatal_count++;
                reset_audio_socket("end tx fail");
                stop_test("TEST_FAIL_TX");
                return;
            }
            if (res == TX_STEP_COMPLETED && ctype == DIAG_PKT_END) {
                g_awaiting_reply = true;
                g_reply_start_ms = millis();
                g_reply_len = 0;
            }
        }
    }
}

static void handle_serial_cmd() {
    while (Serial.available() > 0) {
        char c = (char)Serial.read();
        if (c == '\r' || c == '\n' || c == ' ') continue;
        switch (c) {
            case '1': begin_test(TEST_D1_IDLE_60S, 0, 0, 0, "STAGE-B D1: Idle 60s"); break;
            case '2': begin_test(TEST_D2_5X2S, 5, 100, 1000, "STAGE-B D2: 5 x 2s"); break;
            case '3': begin_test(TEST_D3_5X5S, 5, 250, 1000, "STAGE-B D3: 5 x 5s"); break;
            case '4': begin_test(TEST_D4_5X10S, 5, 500, 1000, "STAGE-B D4: 5 x 10s"); break;
            case '5': begin_test(TEST_D5_CONT_60S, 6, 500, 100, "STAGE-B D5: Continuous 60s"); break;
            case '6': begin_test(TEST_D6_5MIN, 46, 250, 1500, "STAGE-B D6: 5-min repeated"); break;
            case '7': begin_test(TEST_D7_5X_RECONN, 5, 50, 1600, "STAGE-B D7: 5 x reconnect"); break;
            case 's': print_stats("STAGE-B STATS"); break;
            case 'x': if (g_active_test != TEST_NONE) { reset_audio_socket("aborted"); stop_test("ABORTED"); } break;
            default: break;
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(800);
    Serial.println("===================================================");
    Serial.println(" CYNEXIS VA-3.4.9 STAGE B: EVENT CHANNEL ISOLATION ");
    Serial.println(" Commands: 1=D1 2=D2 3=D3 4=D4 5=D5 6=D6 7=D7 s=Stats x=Stop");
    Serial.println("===================================================");

    print_mem_snapshot("PRE_EVENT_INIT");
    stt_tx_sm_reset(&g_tx_sm);
    assistant_conv_setup();
    print_mem_snapshot("POST_EVENT_INIT");

    WiFi.onEvent(on_wifi_event);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.begin(WIFI_SSID, WIFI_PASS);
    print_mem_snapshot("POST_WIFI_INIT");
}

void loop() {
    uint32_t loop_t0 = millis();
    handle_serial_cmd();
    ensure_audio_connected(loop_t0);
    assistant_conv_loop();

    // Sink production conversation updates without LVGL
    uint32_t ver = assistant_conv_get_version();
    if (ver != g_last_conv_ver) {
        g_last_conv_ver = ver;
        (void)assistant_conv_get_effective_state();
    }

    if (g_active_test == TEST_D1_IDLE_60S) {
        if (!g_audio_client.connected() || WiFi.status() != WL_CONNECTED) {
            stop_test("D1_FAIL_DISC");
        } else if ((uint32_t)(loop_t0 - g_test_start_ms) >= 60000) {
            stop_test("D1_PASS");
        }
    } else if (g_active_test != TEST_NONE) {
        if (g_in_pause) {
            if (g_audio_client.connected() && (uint32_t)(loop_t0 - g_pause_start_ms) >= g_utt_pause_ms) {
                start_next_utterance();
            }
        } else if (g_in_utterance) {
            uint64_t now_us = esp_timer_get_time();
            while (g_utt_frames_generated < g_utt_frames_target && (int64_t)(now_us - g_next_frame_us) >= 0) {
                g_next_frame_us += DIAG_FRAME_INTERVAL_US;
                g_gen_frames++;
                g_gen_bytes += DIAG_FRAME_BYTES;
                g_utt_frames_generated++;
                if (!ring_push_synthetic_frame(g_gen_frames)) break;
            }
            if (g_utt_frames_generated >= g_utt_frames_target) {
                g_in_utterance = false;
                g_pending_end = true;
            }
        }
        step_tx_and_stream();
        poll_audio_reply(millis());
    }

    if ((uint32_t)(millis() - g_last_diag_print_ms) >= 2000) {
        g_last_diag_print_ms = millis();
        if (g_active_test != TEST_NONE) print_stats("STAGE-B TICK");
    }

    uint32_t loop_dt = millis() - loop_t0;
    if (loop_dt > g_max_loop_ms) g_max_loop_ms = loop_dt;
    delay(2);
}

