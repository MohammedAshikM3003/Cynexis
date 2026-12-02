#include "stt_tx_sm.h"
#include <cstring>
#include <errno.h>

void stt_tx_sm_reset(SttTxSm *sm) {
    if (!sm) return;
    sm->state            = TX_IDLE;
    sm->pkt_len          = 0;
    sm->pkt_sent         = 0;
    sm->pkt_type         = 0;
    sm->pkt_frames       = 0;
    sm->last_progress_ms = 0;
    sm->packet_start_ms  = 0;
}

bool stt_tx_sm_queue_audio(SttTxSm *sm, uint8_t pkt_type, const int16_t *pcm, uint16_t frame_count, uint32_t now_ms) {
    if (!sm || sm->state != TX_IDLE || !pcm || frame_count == 0 || frame_count > STT_TX_BATCH_FRAMES) {
        return false;
    }
    uint32_t payload_len = (uint32_t)frame_count * STT_TX_FRAME_SAMPLES * sizeof(int16_t);
    if (STT_TX_HDR_BYTES + payload_len > STT_TX_PKT_BUF_MAX) {
        return false;
    }
    sm->pkt_buf[0] = pkt_type;
    std::memcpy(&sm->pkt_buf[1], &payload_len, sizeof(payload_len));
    std::memcpy(&sm->pkt_buf[STT_TX_HDR_BYTES], pcm, payload_len);

    sm->state            = TX_AUDIO_PENDING;
    sm->pkt_len          = (uint16_t)(STT_TX_HDR_BYTES + payload_len);
    sm->pkt_sent         = 0;
    sm->pkt_type         = pkt_type;
    sm->pkt_frames       = frame_count;
    sm->last_progress_ms = now_ms;
    sm->packet_start_ms  = now_ms;
    return true;
}

bool stt_tx_sm_queue_end(SttTxSm *sm, uint8_t pkt_type, uint32_t now_ms) {
    if (!sm || sm->state != TX_IDLE) {
        return false;
    }
    uint32_t payload_len = 0;
    sm->pkt_buf[0] = pkt_type;
    std::memcpy(&sm->pkt_buf[1], &payload_len, sizeof(payload_len));

    sm->state            = TX_END_PENDING;
    sm->pkt_len          = STT_TX_HDR_BYTES;
    sm->pkt_sent         = 0;
    sm->pkt_type         = pkt_type;
    sm->pkt_frames       = 0;
    sm->last_progress_ms = now_ms;
    sm->packet_start_ms  = now_ms;
    return true;
}

SttTxStepResult stt_tx_sm_step_with_timeout(
    SttTxSm *sm,
    uint32_t now_ms,
    uint32_t no_progress_timeout_ms,
    SttTxSendFn send_fn,
    SttTxMillisFn millis_fn,
    void *ctx,
    SttTxStats *stats,
    uint8_t *out_completed_type,
    uint16_t *out_completed_frames
) {
    if (!sm || (sm->state != TX_AUDIO_PENDING && sm->state != TX_END_PENDING)) {
        return TX_STEP_IDLE;
    }
    if (!send_fn || sm->pkt_sent >= sm->pkt_len) {
        sm->state = TX_FAILED;
        return TX_STEP_FATAL;
    }
    if (no_progress_timeout_ms == 0) {
        no_progress_timeout_ms = STT_TX_NO_PROGRESS_TIMEOUT_MS;
    }

    uint32_t t0 = millis_fn ? millis_fn(ctx) : now_ms;
    // Enforce no-progress and absolute packet deadlines BEFORE calling send_fn
    uint32_t pre_no_prog = (uint32_t)(t0 - sm->last_progress_ms);
    if (stats && pre_no_prog > stats->max_no_progress_ms) {
        stats->max_no_progress_ms = pre_no_prog;
    }
    if (pre_no_prog >= no_progress_timeout_ms) {
        sm->state = TX_FAILED;
        return TX_STEP_STALLED;
    }
    if ((uint32_t)(t0 - sm->packet_start_ms) >= STT_TX_PACKET_DEADLINE_MS) {
        sm->state = TX_FAILED;
        return TX_STEP_PKT_DEADLINE;
    }

    int err = 0;
    size_t rem = (size_t)(sm->pkt_len - sm->pkt_sent);
    int n = send_fn(ctx, sm->pkt_buf + sm->pkt_sent, rem, &err);
    uint32_t t1 = millis_fn ? millis_fn(ctx) : now_ms;
    if (stats) {
        uint32_t dt = (uint32_t)(t1 - t0);
        if (dt > stats->max_send_ms) {
            stats->max_send_ms = dt;
        }
    }

    if (n > 0) {
        sm->pkt_sent += (uint16_t)n;
        sm->last_progress_ms = t1;
        if (sm->pkt_sent >= sm->pkt_len) {
            if (out_completed_type)   *out_completed_type   = sm->pkt_type;
            if (out_completed_frames) *out_completed_frames = sm->pkt_frames;
            stt_tx_sm_reset(sm);
            return TX_STEP_COMPLETED;
        }
        if (stats) {
            stats->partial_writes++;
        }
        if ((uint32_t)(t1 - sm->packet_start_ms) >= STT_TX_PACKET_DEADLINE_MS) {
            sm->state = TX_FAILED;
            return TX_STEP_PKT_DEADLINE;
        }
        return TX_STEP_PENDING;
    }

    if (n < 0 && (err == EAGAIN || err == EWOULDBLOCK || err == EINTR)) {
        if (stats && err != EINTR) {
            stats->eagain_count++;
        }
        uint32_t no_prog = (uint32_t)(t1 - sm->last_progress_ms);
        if (stats && no_prog > stats->max_no_progress_ms) {
            stats->max_no_progress_ms = no_prog;
        }
        if (no_prog >= no_progress_timeout_ms) {
            sm->state = TX_FAILED;
            return TX_STEP_STALLED;
        }
        if ((uint32_t)(t1 - sm->packet_start_ms) >= STT_TX_PACKET_DEADLINE_MS) {
            sm->state = TX_FAILED;
            return TX_STEP_PKT_DEADLINE;
        }
        return TX_STEP_PENDING;
    }

    sm->state = TX_FAILED;
    return TX_STEP_FATAL;
}

SttTxStepResult stt_tx_sm_step(
    SttTxSm *sm,
    uint32_t now_ms,
    SttTxSendFn send_fn,
    SttTxMillisFn millis_fn,
    void *ctx,
    SttTxStats *stats,
    uint8_t *out_completed_type,
    uint16_t *out_completed_frames
) {
    return stt_tx_sm_step_with_timeout(
        sm,
        now_ms,
        STT_TX_NO_PROGRESS_TIMEOUT_MS,
        send_fn,
        millis_fn,
        ctx,
        stats,
        out_completed_type,
        out_completed_frames
    );
}

