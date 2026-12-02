#ifdef CYNEXIS_TCP_DIAG

#include "tcp_diag.h"
#include "../ui/ui.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <lwip/sockets.h>
#include <errno.h>
#include <stdio.h>

#define TCP_DIAG_SNAP_CAP 16
#define TCP_DIAG_LINE_MAX 256

struct TcpDiagSnapshot {
    uint32_t ts_ms;
    uint32_t conn_gen;
    uint32_t req_id;
    int32_t  sock_fd;
    uint8_t  scr;
    uint8_t  cap_active;
    uint8_t  pkt_type;
    uint8_t  vad_state;
    uint16_t ring_occ;
    uint16_t pending_b;
    uint16_t eagain_delta;
    uint32_t last_ok_send_ms;
    uint32_t no_prog_ms;
    uint32_t timeout_ms;
    uint32_t pkt_age_ms;
    uint32_t fin_age_ms;
    uint32_t free_heap;
    uint32_t dma_free;
    int32_t  so_error;
    int32_t  rssi;
    char     trigger[28];
};

static TcpDiagSnapshot g_snaps[TCP_DIAG_SNAP_CAP];
static uint8_t  g_snap_head = 0;
static uint8_t  g_snap_count = 0;

// M1: Non-blocking incremental line transmitter + snapshot lock
static bool     g_dump_active = false;
static bool     g_dump_end_pending = false;
static uint8_t  g_dump_start = 0;
static uint8_t  g_dump_total = 0;
static uint8_t  g_dump_idx = 0;
static char     g_tx_line[TCP_DIAG_LINE_MAX];
static uint16_t g_tx_off = 0;
static uint16_t g_tx_len = 0;

static uint32_t g_conn_gen = 0;
static int32_t  g_sock_fd = -1;
static bool     g_conn_active = false;
static uint32_t g_conn_start_ms = 0;
static uint32_t g_req_id = 0;

static uint32_t g_last_ok_send_ms = 0;
static uint32_t g_last_ok_send_bytes = 0;
static uint32_t g_conn_eagain = 0;
static uint32_t g_req_eagain = 0;
static uint32_t g_consec_eagain = 0;
static uint32_t g_conn_partial = 0;
static uint32_t g_conn_ok_sends = 0;
static uint32_t g_conn_bytes_accepted = 0;
static uint32_t g_snap_base_eagain = 0;

static bool     g_in_stall_episode = false;
static uint32_t g_stall_start_ms = 0;
static bool     g_no_prog_snapped = false;
static bool     g_near_full_snapped = false;

// A3: Cross-task synchronization for WiFi.onEvent callback
static portMUX_TYPE g_wifi_diag_mux = portMUX_INITIALIZER_UNLOCKED;
static uint32_t g_wifi_conn_cnt = 0;
static uint32_t g_wifi_disc_cnt = 0;
static int32_t  g_wifi_last_disc_reason = 0;
static bool     g_wifi_disc_pending_snap = false;

// Phase F I2S integrity counters
static uint32_t g_i2s_rx_ovf = 0;
static uint32_t g_i2s_dma_fail = 0;
static uint32_t g_i2s_samples_read = 0;
static uint32_t g_pcm_samples_gen = 0;
static uint32_t g_frames_gen = 0;
static uint32_t g_frames_queued = 0;
static uint32_t g_frames_discarded = 0;
static uint32_t g_frames_accepted_tcp = 0;
static uint32_t g_cap_pauses = 0;
static uint32_t g_max_cap_active_gap_ms = 0;
static uint32_t g_last_log_ms = 0;
static uint8_t  g_log_phase = 0;

// Non-blocking partial-line UART drain (never blocks waiting for buffer space)
static void pump_tx_line() {
    if (g_tx_off >= g_tx_len) {
        return;
    }
    int avail = Serial.availableForWrite();
    if (avail <= 0) {
        return;
    }
    uint16_t rem = (uint16_t)(g_tx_len - g_tx_off);
    uint16_t chunk = ((uint16_t)avail < rem) ? (uint16_t)avail : rem;
    size_t wrote = Serial.write((const uint8_t *)(g_tx_line + g_tx_off), chunk);
    g_tx_off += (uint16_t)wrote;
    if (g_tx_off >= g_tx_len) {
        g_tx_off = 0;
        g_tx_len = 0;
    }
}

// A1: Only called during terminal close, preserving errno and validating fd/generation
static int32_t query_so_error_terminal(int fd) {
    if (fd < 0 || fd != g_sock_fd || g_conn_gen == 0) {
        return -1;
    }
    int saved_errno = errno;
    int err = 0;
    socklen_t len = sizeof(err);
    int rc = lwip_getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
    errno = saved_errno;
    return (rc == 0) ? (int32_t)err : -1;
}

static void on_wifi_diag_event(WiFiEvent_t event, WiFiEventInfo_t info) {
    if (event == ARDUINO_EVENT_WIFI_STA_CONNECTED || event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
        taskENTER_CRITICAL(&g_wifi_diag_mux);
        g_wifi_conn_cnt++;
        taskEXIT_CRITICAL(&g_wifi_diag_mux);
    } else if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
        taskENTER_CRITICAL(&g_wifi_diag_mux);
        g_wifi_disc_cnt++;
        g_wifi_last_disc_reason = (int32_t)info.wifi_sta_disconnected.reason;
        g_wifi_disc_pending_snap = true;
        taskEXIT_CRITICAL(&g_wifi_diag_mux);
    }
}

void tcp_diag_init() {
    WiFi.onEvent(on_wifi_diag_event);
    Serial.printf("[TCP DIAG] Initialized (snap_cap=%u static_snap_bytes=%u tx_avail=%d)\n",
                  (unsigned)TCP_DIAG_SNAP_CAP,
                  (unsigned)sizeof(g_snaps),
                  Serial.availableForWrite());
}

void tcp_diag_on_connect(int sock_fd, uint32_t conn_ms) {
    g_conn_gen++;
    g_sock_fd = sock_fd;
    g_conn_active = true;
    g_conn_start_ms = millis();
    g_last_ok_send_ms = g_conn_start_ms;
    g_last_ok_send_bytes = 0;
    g_conn_eagain = 0;
    g_req_eagain = 0;
    g_consec_eagain = 0;
    g_conn_partial = 0;
    g_conn_ok_sends = 0;
    g_conn_bytes_accepted = 0;
    g_snap_base_eagain = 0;
    g_in_stall_episode = false;
    g_no_prog_snapped = false;
    g_near_full_snapped = false;

    int saved_errno = errno;
    int sndbuf = -1, rcvbuf = -1, nodelay = -1;
    socklen_t optlen = sizeof(int);
    if (sock_fd >= 0) {
        if (lwip_getsockopt(sock_fd, SOL_SOCKET, SO_SNDBUF, &sndbuf, &optlen) != 0) sndbuf = -1;
        optlen = sizeof(int);
        if (lwip_getsockopt(sock_fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, &optlen) != 0) rcvbuf = -1;
        optlen = sizeof(int);
        if (lwip_getsockopt(sock_fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, &optlen) != 0) nodelay = -1;
    }
    errno = saved_errno;

    Serial.printf("[TCP DIAG CONN] gen=%lu fd=%d conn_ms=%lu sndbuf=%d rcvbuf=%d nodelay=%d rssi=%d\n",
                  (unsigned long)g_conn_gen,
                  sock_fd,
                  (unsigned long)conn_ms,
                  sndbuf,
                  rcvbuf,
                  nodelay,
                  (int)WiFi.RSSI());
}

void tcp_diag_on_close(
    int sock_fd,
    const char *reason,
    uint32_t ring_occ,
    uint32_t pending_b,
    uint32_t no_prog_ms,
    uint32_t timeout_ms,
    uint32_t pkt_age_ms,
    uint8_t pkt_type,
    bool cap_active,
    uint32_t fin_age_ms,
    uint8_t vad_state
) {
    uint32_t age_ms = g_conn_active ? (uint32_t)(millis() - g_conn_start_ms) : 0;
    int32_t so_err = query_so_error_terminal(sock_fd);
    Serial.printf("[TCP DIAG CLOSE] gen=%lu fd=%d age_ms=%lu reason=%s so_err=%ld eagain=%lu ok_sends=%lu bytes=%lu\n",
                  (unsigned long)g_conn_gen,
                  sock_fd,
                  (unsigned long)age_ms,
                  reason ? reason : "unknown",
                  (long)so_err,
                  (unsigned long)g_conn_eagain,
                  (unsigned long)g_conn_ok_sends,
                  (unsigned long)g_conn_bytes_accepted);
    if (reason && strcmp(reason, "mic disabled") != 0) {
        const char *trig = "UNEXPECTED_CLOSE";
        if (strcmp(reason, "ring buffer full") == 0) {
            trig = "RING_OVERFLOW";
        } else if (strcmp(reason, "tx no progress timeout") == 0 || strcmp(reason, "tx stall timeout") == 0) {
            trig = "TX_NO_PROGRESS_TIMEOUT";
        } else if (strcmp(reason, "tx packet deadline") == 0) {
            trig = "TX_PACKET_DEADLINE";
        } else if (strcmp(reason, "tx finalization deadline") == 0) {
            trig = "TX_FINALIZATION_DEADLINE";
        } else if (strcmp(reason, "tx fatal socket error") == 0) {
            trig = "TX_FATAL_SOCKET_ERROR";
        }
        tcp_diag_record_snapshot(trig, ring_occ, pending_b, no_prog_ms, cap_active, timeout_ms, pkt_age_ms, pkt_type, fin_age_ms, vad_state);
        tcp_diag_dump_snapshots();
    }
    g_conn_active = false;
    g_sock_fd = -1;
}

void tcp_diag_on_req_start(uint32_t req_id) {
    g_req_id = req_id;
    g_req_eagain = 0;
}

void tcp_diag_on_tx_state(uint8_t prev_state, uint8_t new_state) {
    if (prev_state != new_state) {
        Serial.printf("[TCP DIAG TX_STATE] gen=%lu req=%lu %u->%u\n",
                      (unsigned long)g_conn_gen,
                      (unsigned long)g_req_id,
                      (unsigned)prev_state,
                      (unsigned)new_state);
    }
}

void tcp_diag_on_send_result(int n, int err, uint32_t now_ms, uint32_t ring_occ, uint32_t pending_b, uint32_t pending_age_ms) {
    if (n > 0) {
        g_conn_ok_sends++;
        g_conn_bytes_accepted += (uint32_t)n;
        g_last_ok_send_ms = now_ms;
        g_last_ok_send_bytes = (uint32_t)n;
        if ((uint32_t)n < pending_b) {
            g_conn_partial++;
        }
        if (g_in_stall_episode) {
            Serial.printf("[TCP DIAG STALL_END] gen=%lu req=%lu dur_ms=%lu consec_eagain=%lu bytes=%d\n",
                          (unsigned long)g_conn_gen,
                          (unsigned long)g_req_id,
                          (unsigned long)(now_ms - g_stall_start_ms),
                          (unsigned long)g_consec_eagain,
                          n);
            g_in_stall_episode = false;
            g_no_prog_snapped = false;
        }
        g_consec_eagain = 0;
    } else if (n < 0 && (err == EAGAIN || err == EWOULDBLOCK)) {
        g_conn_eagain++;
        g_req_eagain++;
        g_consec_eagain++;
        if (!g_in_stall_episode) {
            g_in_stall_episode = true;
            g_stall_start_ms = now_ms;
            Serial.printf("[TCP DIAG STALL_START] gen=%lu req=%lu fd=%ld ring=%lu pending_b=%lu age_ms=%lu rssi=%d\n",
                          (unsigned long)g_conn_gen,
                          (unsigned long)g_req_id,
                          (long)g_sock_fd,
                          (unsigned long)ring_occ,
                          (unsigned long)pending_b,
                          (unsigned long)pending_age_ms,
                          (int)WiFi.RSSI());
        }
    }
}

void tcp_diag_on_frame_accepted(uint16_t frames) {
    g_frames_accepted_tcp += frames;
}

static void format_next_snapshot_line() {
    if (!g_dump_active || g_tx_len > 0) {
        return;
    }
    if (g_dump_idx >= g_dump_total) {
        if (g_dump_end_pending) {
            g_dump_end_pending = false;
            int n = snprintf(g_tx_line, sizeof(g_tx_line), "[TCP DIAG SNAP_END] count=%u\n", (unsigned)g_dump_total);
            if (n > 0) {
                g_tx_off = 0;
                g_tx_len = (n < (int)sizeof(g_tx_line)) ? (uint16_t)n : (uint16_t)(sizeof(g_tx_line) - 1);
            }
            return;
        }
        g_dump_active = false;
        return;
    }
    const TcpDiagSnapshot &s = g_snaps[(g_dump_start + g_dump_idx) % TCP_DIAG_SNAP_CAP];
    int n = snprintf(
        g_tx_line,
        sizeof(g_tx_line),
        "[TCP DIAG SNAP %u] ts=%lu trig=%s gen=%lu req=%lu fd=%ld scr=%u cap=%u vad=%u ptype=%u ring=%u pend=%u eag_d=%u ok_ts=%lu noprog=%lu to=%lu age=%lu fin=%lu heap=%lu dma=%lu so_err=%ld rssi=%ld\n",
        (unsigned)g_dump_idx,
        (unsigned long)s.ts_ms,
        s.trigger,
        (unsigned long)s.conn_gen,
        (unsigned long)s.req_id,
        (long)s.sock_fd,
        (unsigned)s.scr,
        (unsigned)s.cap_active,
        (unsigned)s.vad_state,
        (unsigned)s.pkt_type,
        (unsigned)s.ring_occ,
        (unsigned)s.pending_b,
        (unsigned)s.eagain_delta,
        (unsigned long)s.last_ok_send_ms,
        (unsigned long)s.no_prog_ms,
        (unsigned long)s.timeout_ms,
        (unsigned long)s.pkt_age_ms,
        (unsigned long)s.fin_age_ms,
        (unsigned long)s.free_heap,
        (unsigned long)s.dma_free,
        (long)s.so_error,
        (long)s.rssi
    );
    if (n > 0) {
        g_tx_off = 0;
        g_tx_len = (n < (int)sizeof(g_tx_line)) ? (uint16_t)n : (uint16_t)(sizeof(g_tx_line) - 1);
    }
    g_dump_idx++;
}

bool tcp_diag_is_tx_busy() {
    return g_dump_active || (g_tx_len > 0);
}

void tcp_diag_on_tick(
    uint32_t now_ms,
    uint32_t ring_occ,
    uint32_t ring_hwm,
    uint32_t pending_b,
    uint32_t pending_age_ms,
    uint32_t no_prog_ms,
    bool cap_active,
    uint32_t timeout_ms,
    uint8_t pkt_type,
    uint32_t fin_age_ms,
    uint8_t vad_state
) {
    bool wifi_disc_snap = false;
    uint32_t wifi_disc_cnt = 0;
    int32_t wifi_disc_reason = 0;

    taskENTER_CRITICAL(&g_wifi_diag_mux);
    wifi_disc_snap = g_wifi_disc_pending_snap;
    g_wifi_disc_pending_snap = false;
    wifi_disc_cnt = g_wifi_disc_cnt;
    wifi_disc_reason = g_wifi_last_disc_reason;
    taskEXIT_CRITICAL(&g_wifi_diag_mux);

    if (wifi_disc_snap) {
        tcp_diag_record_snapshot("WIFI_DISCONNECT", ring_occ, pending_b, no_prog_ms, cap_active, timeout_ms, pending_age_ms, pkt_type, fin_age_ms, vad_state);
    }
    if (!g_no_prog_snapped && no_prog_ms >= 200) {
        g_no_prog_snapped = true;
        tcp_diag_record_snapshot("NO_PROGRESS_200MS", ring_occ, pending_b, no_prog_ms, cap_active, timeout_ms, pending_age_ms, pkt_type, fin_age_ms, vad_state);
    }
    if (ring_occ >= 40 && !g_near_full_snapped) {
        g_near_full_snapped = true;
        tcp_diag_record_snapshot("RING_NEAR_FULL", ring_occ, pending_b, no_prog_ms, cap_active, timeout_ms, pending_age_ms, pkt_type, fin_age_ms, vad_state);
    } else if (ring_occ < 20) {
        g_near_full_snapped = false;
    }

    // Prioritize draining terminal failure snapshot history incrementally
    if (g_tx_len == 0 && g_dump_active) {
        format_next_snapshot_line();
    }
    pump_tx_line();
    if (g_dump_active || g_tx_len > 0) {
        return;
    }

    if ((uint32_t)(now_ms - g_last_log_ms) < 1000) {
        return;
    }
    g_last_log_ms = now_ms;
    g_log_phase ^= 1;

    if (g_log_phase == 1) {
        uint32_t int_free = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        uint32_t int_blk  = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        uint32_t dma_free = heap_caps_get_free_size(MALLOC_CAP_DMA);
        uint32_t dma_blk  = heap_caps_get_largest_free_block(MALLOC_CAP_DMA);
        int n = snprintf(
            g_tx_line,
            sizeof(g_tx_line),
            "[TCP DIAG] gen=%lu fd=%ld req=%lu c_eagain=%lu r_eagain=%lu ok=%lu part=%lu bytes=%lu age_ms=%lu noprog=%lu hwm=%lu rssi=%d w_disc=%lu(%ld) int=%lu/%lu dma=%lu/%lu\n",
            (unsigned long)g_conn_gen,
            (long)g_sock_fd,
            (unsigned long)g_req_id,
            (unsigned long)g_conn_eagain,
            (unsigned long)g_req_eagain,
            (unsigned long)g_conn_ok_sends,
            (unsigned long)g_conn_partial,
            (unsigned long)g_conn_bytes_accepted,
            (unsigned long)pending_age_ms,
            (unsigned long)no_prog_ms,
            (unsigned long)ring_hwm,
            (int)WiFi.RSSI(),
            (unsigned long)wifi_disc_cnt,
            (long)wifi_disc_reason,
            (unsigned long)int_free,
            (unsigned long)int_blk,
            (unsigned long)dma_free,
            (unsigned long)dma_blk
        );
        if (n > 0) {
            g_tx_off = 0;
            g_tx_len = (n < (int)sizeof(g_tx_line)) ? (uint16_t)n : (uint16_t)(sizeof(g_tx_line) - 1);
        }
    } else {
        int n = snprintf(
            g_tx_line,
            sizeof(g_tx_line),
            "[I2S DIAG] rx_ovf=%lu dma_fail=%lu samp_r=%lu pcm_g=%lu frm_g=%lu frm_q=%lu frm_d=%lu frm_tcp=%lu pauses=%lu cap_gap=%lu\n",
            (unsigned long)g_i2s_rx_ovf,
            (unsigned long)g_i2s_dma_fail,
            (unsigned long)g_i2s_samples_read,
            (unsigned long)g_pcm_samples_gen,
            (unsigned long)g_frames_gen,
            (unsigned long)g_frames_queued,
            (unsigned long)g_frames_discarded,
            (unsigned long)g_frames_accepted_tcp,
            (unsigned long)g_cap_pauses,
            (unsigned long)g_max_cap_active_gap_ms
        );
        if (n > 0) {
            g_tx_off = 0;
            g_tx_len = (n < (int)sizeof(g_tx_line)) ? (uint16_t)n : (uint16_t)(sizeof(g_tx_line) - 1);
        }
    }
    pump_tx_line();
}

void tcp_diag_i2s_rx_ovf(uint32_t count) { g_i2s_rx_ovf += count; }
void tcp_diag_i2s_dma_fail() { g_i2s_dma_fail++; }
void tcp_diag_i2s_samples_read(uint32_t stereo_samples) { g_i2s_samples_read += stereo_samples; }
void tcp_diag_i2s_pcm_gen(uint32_t samples) { g_pcm_samples_gen += samples; }
void tcp_diag_i2s_frame_gen() { g_frames_gen++; }
void tcp_diag_i2s_frame_queued() { g_frames_queued++; }
void tcp_diag_i2s_frames_discarded(uint32_t count) { g_frames_discarded += count; }
void tcp_diag_i2s_cap_pause() { g_cap_pauses++; }
void tcp_diag_i2s_cap_gap(uint32_t gap_ms) {
    if (gap_ms > g_max_cap_active_gap_ms) g_max_cap_active_gap_ms = gap_ms;
}

void tcp_diag_record_snapshot(
    const char *trigger,
    uint32_t ring_occ,
    uint32_t pending_b,
    uint32_t no_prog_ms,
    bool cap_active,
    uint32_t timeout_ms,
    uint32_t pkt_age_ms,
    uint8_t pkt_type,
    uint32_t fin_age_ms,
    uint8_t vad_state
) {
    // Prevent overwriting undrained failure evidence
    if (g_dump_active) {
        return;
    }
    TcpDiagSnapshot &s = g_snaps[g_snap_head];
    s.ts_ms = millis();
    s.conn_gen = g_conn_gen;
    s.req_id = g_req_id;
    s.sock_fd = g_sock_fd;
    s.scr = (uint8_t)ui_get_active_screen();
    s.cap_active = cap_active ? 1 : 0;
    s.vad_state = vad_state;
    s.pkt_type = pkt_type;
    s.ring_occ = (uint16_t)ring_occ;
    s.pending_b = (uint16_t)pending_b;
    s.eagain_delta = (uint16_t)(g_conn_eagain - g_snap_base_eagain);
    g_snap_base_eagain = g_conn_eagain;
    s.last_ok_send_ms = g_last_ok_send_ms;
    s.no_prog_ms = no_prog_ms;
    s.timeout_ms = timeout_ms;
    s.pkt_age_ms = pkt_age_ms;
    s.fin_age_ms = fin_age_ms;
    s.free_heap = ESP.getFreeHeap();
    s.dma_free = heap_caps_get_free_size(MALLOC_CAP_DMA);
    s.so_error = -1;
    s.rssi = (int32_t)WiFi.RSSI();
    strncpy(s.trigger, trigger ? trigger : "UNKNOWN", sizeof(s.trigger) - 1);
    s.trigger[sizeof(s.trigger) - 1] = '\0';

    g_snap_head = (uint8_t)((g_snap_head + 1) % TCP_DIAG_SNAP_CAP);
    if (g_snap_count < TCP_DIAG_SNAP_CAP) g_snap_count++;
}

void tcp_diag_dump_snapshots() {
    if (g_dump_active) {
        return;
    }
    g_dump_start = (g_snap_count == TCP_DIAG_SNAP_CAP) ? g_snap_head : 0;
    g_dump_total = g_snap_count;
    g_dump_idx = 0;
    g_dump_active = (g_dump_total > 0);
    g_dump_end_pending = g_dump_active;
}

#endif // CYNEXIS_TCP_DIAG
