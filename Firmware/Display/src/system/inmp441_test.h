#ifndef INMP441_TEST_H
#define INMP441_TEST_H

#include <Arduino.h>
#include <cstddef>
#include <cstdint>

#define INMP441_PCM_SAMPLE_RATE       16000
#define INMP441_PCM_BITS              16
#define INMP441_PCM_CHANNELS          1
#define INMP441_CAPTURE_FRAME_SAMPLES 320
#ifndef INMP441_CAPTURE_RING_FRAMES
#define INMP441_CAPTURE_RING_FRAMES   50
#endif

enum class Inmp441VadState : uint8_t {
    CALIBRATING = 0,
    IDLE,
    SPEECH,
    HANGOVER
};

struct Inmp441CaptureStats {
    uint32_t frames_captured;
    uint32_t frames_queued;
    uint32_t overflow_count;
    uint32_t underflow_count;
    uint32_t frames_transmitted;
    uint32_t frames_dropped;
    bool     speech_active;
    bool     stt_connected;
};

void inmp441_test_setup();
void inmp441_test_loop();

// Phase VA-2 Global Microphone Control API (non-blocking, authoritative state)
void inmp441_set_enabled(bool enabled);
bool inmp441_is_enabled();
void inmp441_set_playback_mute(bool muted);
bool inmp441_is_playback_muted();
bool inmp441_is_capture_active();
bool inmp441_is_backend_connected();
bool inmp441_is_processing();

// Phase 3 VAD interface
Inmp441VadState inmp441_vad_get_state();
bool inmp441_vad_is_speech();

// Phase 4 Audio Capture interface (16 kHz, 16-bit signed mono PCM, 20 ms frames)
uint32_t inmp441_capture_available_frames();
bool     inmp441_capture_read_frame(int16_t *out_pcm, size_t max_samples);
void     inmp441_capture_reset();
void     inmp441_capture_get_stats(Inmp441CaptureStats *out_stats);

#endif // INMP441_TEST_H
