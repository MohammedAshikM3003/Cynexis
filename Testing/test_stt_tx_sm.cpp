// Portable C++11/17 test harness directly exercising Firmware/Display/src/system/stt_tx_sm.cpp
// Build & run on any host with g++ or clang++:
//   g++ -std=c++11 -Wall -Wextra -I Firmware/Display/src/system Testing/test_stt_tx_sm.cpp -o test_stt_tx_sm && ./test_stt_tx_sm

#include "stt_tx_sm.h"
#include "../Firmware/Display/src/system/stt_tx_sm.cpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <errno.h>
#include <vector>

struct MockNetCtx {
    uint32_t now_ms;
    int      next_ret;
    int      next_err;
    size_t   max_chunk;
    uint32_t stall_until_ms;
    bool     use_stall_window;
    uint32_t stall_start_ms;
    int      send_calls;
    std::vector<uint8_t> wire;
};

static uint32_t mock_millis(void *ctx) {
    return static_cast<MockNetCtx *>(ctx)->now_ms;
}

static int mock_send(void *ctx, const uint8_t *buf, size_t len, int *out_errno) {
    MockNetCtx *c = static_cast<MockNetCtx *>(ctx);
    c->send_calls++;
    if (c->use_stall_window && c->now_ms >= c->stall_start_ms && c->now_ms < c->stall_until_ms) {
        if (out_errno) *out_errno = EAGAIN;
        return -1;
    }
    if (c->next_ret < 0) {
        if (out_errno) *out_errno = c->next_err;
        return -1;
    }
    size_t n = len;
    if (c->max_chunk > 0 && n > c->max_chunk) {
        n = c->max_chunk;
    }
    c->wire.insert(c->wire.end(), buf, buf + n);
    return static_cast<int>(n);
}

static void make_frame(int16_t *out, uint16_t tag) {
    for (int i = 0; i < STT_TX_FRAME_SAMPLES; i++) {
        out[i] = static_cast<int16_t>(tag * 10 + (i % 7));
    }
}

int main() {
    int16_t pcm[STT_TX_BATCH_FRAMES * STT_TX_FRAME_SAMPLES];
    for (uint16_t f = 0; f < STT_TX_BATCH_FRAMES; f++) {
        make_frame(pcm + f * STT_TX_FRAME_SAMPLES, f + 1);
    }

    // 1. Successful full packet transmission
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {100, 0, 0, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, ctx.now_ms));
        uint8_t ct = 0; uint16_t cf = 0;
        assert(stt_tx_sm_step(&sm, ctx.now_ms, mock_send, mock_millis, &ctx, &st, &ct, &cf) == TX_STEP_COMPLETED);
        assert(ct == 0x01 && cf == 1 && ctx.wire.size() == 5 + 640);
    }

    // 2. Multiple partial writes
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 128, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, ctx.now_ms));
        uint8_t ct = 0; uint16_t cf = 0;
        SttTxStepResult r = TX_STEP_PENDING;
        while (r == TX_STEP_PENDING) {
            ctx.now_ms += 10;
            r = stt_tx_sm_step(&sm, ctx.now_ms, mock_send, mock_millis, &ctx, &st, &ct, &cf);
        }
        assert(r == TX_STEP_COMPLETED && st.partial_writes == 5 && ctx.wire.size() == 645);
    }

    // 3. EAGAIN recovery
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 0, 100, true, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, ctx.now_ms));
        assert(stt_tx_sm_step(&sm, 20, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.now_ms = 100;
        assert(stt_tx_sm_step(&sm, 100, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_COMPLETED);
        assert(st.eagain_count == 1);
    }

    // 4. EINTR handling (does not increment eagain_count, retries next step)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, -1, EINTR, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, ctx.now_ms));
        assert(stt_tx_sm_step(&sm, 10, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        assert(st.eagain_count == 0);
        ctx.next_ret = 0;
        ctx.now_ms = 20;
        assert(stt_tx_sm_step(&sm, 20, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_COMPLETED);
    }

    // 5, 6, 7. 150ms, 400ms, 800ms backpressure recovery
    const uint32_t bp_cases[3] = {150, 400, 800};
    for (int i = 0; i < 3; i++) {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 0, bp_cases[i], true, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 2, 0));
        SttTxStepResult r = TX_STEP_PENDING;
        while (r == TX_STEP_PENDING) {
            ctx.now_ms += 20;
            r = stt_tx_sm_step(&sm, ctx.now_ms, mock_send, mock_millis, &ctx, &st, nullptr, nullptr);
        }
        assert(r == TX_STEP_COMPLETED && ctx.wire.size() == 5 + 2 * 640);
    }

    // 8. Exact 1500 ms no-progress boundary (1499 -> PENDING, 1500 -> STALLED before send)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, -1, EAGAIN, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, 0));
        ctx.now_ms = 1499;
        assert(stt_tx_sm_step(&sm, 1499, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.now_ms = 1500;
        int calls_before = ctx.send_calls;
        assert(stt_tx_sm_step(&sm, 1500, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_STALLED);
        assert(ctx.send_calls == calls_before); // Did not call send_fn after expiry
    }

    // 9. Expired no-progress timeout with a writable socket (1501 ms without progress -> STALLED, 0 sends)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, 0));
        ctx.now_ms = 1501; // Writable socket, no-progress expired
        assert(stt_tx_sm_step(&sm, 1501, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_STALLED);
        assert(ctx.send_calls == 0);
    }

    // 10. Expired absolute packet deadline despite intermediate positive progress (no_prog=1001 < 1500)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 100, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 2, 0));
        for (uint32_t t = 1000; t <= 4000; t += 1000) {
            ctx.now_ms = t;
            assert(stt_tx_sm_step(&sm, t, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        }
        ctx.now_ms = 5001;
        int calls_before = ctx.send_calls;
        assert(stt_tx_sm_step(&sm, 5001, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PKT_DEADLINE);
        assert(ctx.send_calls == calls_before);
    }

    // 10b. Simultaneous-deadline precedence: no-progress (5001 >= 1500) is checked before packet deadline (5001 >= 5000)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, 0));
        ctx.now_ms = 5001;
        assert(stt_tx_sm_step(&sm, 5001, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_STALLED);
        assert(ctx.send_calls == 0);
    }

    // 11. uint32_t timer rollover (0xFFFFFFF0 -> 0x000005DC)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0xFFFFFFF0u, -1, EAGAIN, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, ctx.now_ms));
        ctx.now_ms = 0x00000100u; // +272 ms across rollover
        assert(stt_tx_sm_step(&sm, ctx.now_ms, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.now_ms = 0x000005E0u; // +1520 ms across rollover -> STALLED
        assert(stt_tx_sm_step(&sm, ctx.now_ms, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_STALLED);
    }

    // 12. Fatal socket error
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, -1, ECONNRESET, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, 0));
        assert(stt_tx_sm_step(&sm, 10, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_FATAL);
        assert(sm.state == TX_FAILED);
    }

    // 13. Packet reset during partial transmission
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 100, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, 0));
        assert(stt_tx_sm_step(&sm, 10, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        stt_tx_sm_reset(&sm);
        assert(sm.state == TX_IDLE && sm.pkt_len == 0 && sm.pkt_sent == 0);
    }

    // 14 & 15. AUDIO and END framing + no duplicate transmitted bytes
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 200, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 2, 0));
        while (stt_tx_sm_step(&sm, ctx.now_ms, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING) {
            ctx.now_ms += 5;
        }
        assert(stt_tx_sm_queue_end(&sm, 0x02, ctx.now_ms));
        uint8_t ct = 0; uint16_t cf = 0;
        assert(stt_tx_sm_step(&sm, ctx.now_ms, mock_send, mock_millis, &ctx, &st, &ct, &cf) == TX_STEP_COMPLETED);
        assert(ct == 0x02 && cf == 0);
        assert(ctx.wire.size() == (5 + 2 * 640) + 5);
        assert(ctx.wire[0] == 0x01);
        uint32_t plen = 0;
        std::memcpy(&plen, &ctx.wire[1], 4);
        assert(plen == 1280);
        assert(std::memcmp(&ctx.wire[5], pcm, 1280) == 0);
        assert(ctx.wire[5 + 1280] == 0x02);
    }

    // 16. Independent exact 5000 ms absolute deadline despite partial progress (< 1500 ms no-progress)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 100, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 2, 0)); // 1285 bytes total
        for (uint32_t t = 1000; t <= 4000; t += 1000) {
            ctx.now_ms = t;
            assert(stt_tx_sm_step(&sm, t, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        }
        ctx.now_ms = 5000;
        int calls_before = ctx.send_calls;
        assert(stt_tx_sm_step(&sm, 5000, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PKT_DEADLINE);
        assert(ctx.send_calls == calls_before);
    }

    // 17. Candidate C active-capture 1800 ms boundary (1799 -> PENDING, 1800 -> STALLED)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, -1, EAGAIN, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, 0));
        ctx.now_ms = 1799;
        assert(stt_tx_sm_step_with_timeout(&sm, 1799, 1800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.now_ms = 1800;
        int calls_before = ctx.send_calls;
        assert(stt_tx_sm_step_with_timeout(&sm, 1800, 1800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_STALLED);
        assert(ctx.send_calls == calls_before);
    }

    // 18. Candidate C post-speech / END 2800 ms boundary + 2500 ms stall recovery
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, -1, EAGAIN, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 2, 0));
        ctx.now_ms = 2500;
        assert(stt_tx_sm_step_with_timeout(&sm, 2500, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.next_ret = 0; // socket writable again at 2510 ms
        ctx.now_ms = 2510;
        assert(stt_tx_sm_step_with_timeout(&sm, 2510, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_COMPLETED);

        // Exact 2799 -> PENDING, 2800 -> STALLED
        stt_tx_sm_reset(&sm);
        ctx.next_ret = -1;
        ctx.now_ms = 0;
        assert(stt_tx_sm_queue_end(&sm, 0x02, 0));
        ctx.now_ms = 2799;
        assert(stt_tx_sm_step_with_timeout(&sm, 2799, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.now_ms = 2800;
        assert(stt_tx_sm_step_with_timeout(&sm, 2800, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_STALLED);
    }

    // 19. Candidate C 2800 ms rollover across uint32_t wraparound (0xFFFFFE00 -> 0x000008EF)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0xFFFFFE00u, -1, EAGAIN, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, ctx.now_ms));
        ctx.now_ms = 0x000008EFu; // +2799 ms
        assert(stt_tx_sm_step_with_timeout(&sm, ctx.now_ms, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.now_ms = 0x000008F0u; // +2800 ms
        assert(stt_tx_sm_step_with_timeout(&sm, ctx.now_ms, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_STALLED);
    }

    // 20. Exact zero timestamp (0x00000000) during uint32_t rollover
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0xFFFFFFFFu, -1, EAGAIN, 0, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 1, ctx.now_ms));
        ctx.now_ms = 0x00000000u; // Exact zero rollover tick (+1 ms)
        assert(stt_tx_sm_step_with_timeout(&sm, ctx.now_ms, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.now_ms = 0x00000AEFu; // +2800 ms from 0xFFFFFFFF -> STALLED
        assert(stt_tx_sm_step_with_timeout(&sm, ctx.now_ms, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_STALLED);
    }

    // 21. Exact 4999 ms vs 5000 ms absolute packet deadline boundary (with positive progress)
    {
        SttTxSm sm;
        SttTxStats st = {0, 0, 0, 0};
        MockNetCtx ctx = {0, 0, 0, 100, 0, false, 0, 0, {}};
        stt_tx_sm_reset(&sm);
        assert(stt_tx_sm_queue_audio(&sm, 0x01, pcm, 2, 0));
        for (uint32_t t = 1000; t <= 4000; t += 1000) {
            ctx.now_ms = t;
            assert(stt_tx_sm_step_with_timeout(&sm, t, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        }
        ctx.now_ms = 4999;
        assert(stt_tx_sm_step_with_timeout(&sm, 4999, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PENDING);
        ctx.now_ms = 5000;
        int calls_before = ctx.send_calls;
        assert(stt_tx_sm_step_with_timeout(&sm, 5000, 2800, mock_send, mock_millis, &ctx, &st, nullptr, nullptr) == TX_STEP_PKT_DEADLINE);
        assert(ctx.send_calls == calls_before);
    }

    std::printf("ALL_21_CPP_STT_TX_SM_TESTS_PASSED=1\n");
    return 0;
}

