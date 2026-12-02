#ifndef TCP_DIAG_H
#define TCP_DIAG_H

#include <stdint.h>
#include <stddef.h>

#ifdef CYNEXIS_TCP_DIAG

void tcp_diag_init();
void tcp_diag_on_connect(int sock_fd, uint32_t conn_ms);
void tcp_diag_on_close(
    int sock_fd,
    const char *reason,
    uint32_t ring_occ,
    uint32_t pending_b,
    uint32_t no_prog_ms = 0,
    uint32_t timeout_ms = 0,
    uint32_t pkt_age_ms = 0,
    uint8_t pkt_type = 0,
    bool cap_active = false,
    uint32_t fin_age_ms = 0,
    uint8_t vad_state = 0
);
void tcp_diag_on_req_start(uint32_t req_id);
void tcp_diag_on_tx_state(uint8_t prev_state, uint8_t new_state);
void tcp_diag_on_send_result(int n, int err, uint32_t now_ms, uint32_t ring_occ, uint32_t pending_b, uint32_t pending_age_ms);
void tcp_diag_on_frame_accepted(uint16_t frames);
void tcp_diag_on_tick(
    uint32_t now_ms,
    uint32_t ring_occ,
    uint32_t ring_hwm,
    uint32_t pending_b,
    uint32_t pending_age_ms,
    uint32_t no_prog_ms,
    bool cap_active,
    uint32_t timeout_ms = 0,
    uint8_t pkt_type = 0,
    uint32_t fin_age_ms = 0,
    uint8_t vad_state = 0
);
bool tcp_diag_is_tx_busy();

// Phase F I2S capture integrity counters (A/B/C/D separation)
void tcp_diag_i2s_rx_ovf(uint32_t count);
void tcp_diag_i2s_dma_fail();
void tcp_diag_i2s_samples_read(uint32_t stereo_samples);
void tcp_diag_i2s_pcm_gen(uint32_t samples);
void tcp_diag_i2s_frame_gen();
void tcp_diag_i2s_frame_queued();
void tcp_diag_i2s_frames_discarded(uint32_t count);
void tcp_diag_i2s_cap_pause();
void tcp_diag_i2s_cap_gap(uint32_t gap_ms);

void tcp_diag_record_snapshot(
    const char *trigger,
    uint32_t ring_occ,
    uint32_t pending_b,
    uint32_t no_prog_ms,
    bool cap_active,
    uint32_t timeout_ms = 0,
    uint32_t pkt_age_ms = 0,
    uint8_t pkt_type = 0,
    uint32_t fin_age_ms = 0,
    uint8_t vad_state = 0
);
void tcp_diag_dump_snapshots();

#endif // CYNEXIS_TCP_DIAG
#endif // TCP_DIAG_H

