#ifndef STT_TX_SM_H
#define STT_TX_SM_H

#include <cstdint>
#include <cstddef>

#define STT_TX_HDR_BYTES              5
#define STT_TX_BATCH_FRAMES           8
#define STT_TX_FRAME_SAMPLES          320
#define STT_TX_MAX_PAYLOAD_BYTES      (STT_TX_BATCH_FRAMES * STT_TX_FRAME_SAMPLES * 2) // 5120 bytes
#define STT_TX_PKT_BUF_MAX            (STT_TX_HDR_BYTES + STT_TX_MAX_PAYLOAD_BYTES)   // 5125 bytes
#ifndef STT_TX_NO_PROGRESS_TIMEOUT_MS
#define STT_TX_NO_PROGRESS_TIMEOUT_MS 1500
#endif
#ifndef STT_TX_POST_SPEECH_TIMEOUT_MS
#define STT_TX_POST_SPEECH_TIMEOUT_MS STT_TX_NO_PROGRESS_TIMEOUT_MS
#endif
#define STT_TX_PACKET_DEADLINE_MS     5000
#ifndef STT_TX_FINALIZATION_DEADLINE_MS
#define STT_TX_FINALIZATION_DEADLINE_MS 5000
#endif

enum SttTxState : uint8_t {
    TX_IDLE = 0,
    TX_AUDIO_PENDING = 1,
    TX_END_PENDING = 2,
    TX_FAILED = 3
};

enum SttTxStepResult : uint8_t {
    TX_STEP_IDLE = 0,
    TX_STEP_PENDING = 1,
    TX_STEP_COMPLETED = 2,
    TX_STEP_STALLED = 3,
    TX_STEP_FATAL = 4,
    TX_STEP_PKT_DEADLINE = 5
};

struct SttTxStats {
    uint32_t eagain_count;
    uint32_t partial_writes;
    uint32_t max_send_ms;
    uint32_t max_no_progress_ms;
};

struct SttTxSm {
    SttTxState state;
    uint8_t    pkt_buf[STT_TX_PKT_BUF_MAX];
    uint16_t   pkt_len;
    uint16_t   pkt_sent;
    uint8_t    pkt_type;
    uint16_t   pkt_frames;
    uint32_t   last_progress_ms;
    uint32_t   packet_start_ms;
};

// Non-blocking send callback: returns bytes sent (>0), or -1 with *out_errno set.
typedef int (*SttTxSendFn)(void *ctx, const uint8_t *buf, size_t len, int *out_errno);
typedef uint32_t (*SttTxMillisFn)(void *ctx);

void stt_tx_sm_reset(SttTxSm *sm);
bool stt_tx_sm_queue_audio(SttTxSm *sm, uint8_t pkt_type, const int16_t *pcm, uint16_t frame_count, uint32_t now_ms);
bool stt_tx_sm_queue_end(SttTxSm *sm, uint8_t pkt_type, uint32_t now_ms);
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
);
SttTxStepResult stt_tx_sm_step(
    SttTxSm *sm,
    uint32_t now_ms,
    SttTxSendFn send_fn,
    SttTxMillisFn millis_fn,
    void *ctx,
    SttTxStats *stats,
    uint8_t *out_completed_type,
    uint16_t *out_completed_frames
);

#endif // STT_TX_SM_H

