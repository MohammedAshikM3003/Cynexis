#ifndef ASSISTANT_CONVERSATION_H
#define ASSISTANT_CONVERSATION_H

#include <cstdint>
#include <cstddef>

#define ASSISTANT_CONV_MAX_MESSAGES 10
#define ASSISTANT_CONV_TEXT_MAX     512

enum ConvRole : uint8_t {
    CONV_ROLE_USER = 0,
    CONV_ROLE_ASSISTANT = 1,
    CONV_ROLE_SYSTEM = 2
};

enum ConvMsgStatus : uint8_t {
    CONV_STATUS_COMPLETE = 0,
    CONV_STATUS_CANCELLED = 1,
    CONV_STATUS_ERROR = 2
};

enum AssistantUiState : uint8_t {
    AST_STATE_MIC_OFF = 0,
    AST_STATE_CONNECTING = 1,
    AST_STATE_LISTENING = 2,
    AST_STATE_RECORDING = 3,
    AST_STATE_TRANSCRIBING = 4,
    AST_STATE_THINKING = 5,
    AST_STATE_ERROR = 6,
    AST_STATE_SPEAKING = 7 // Reserved for future VA-4/VA-5 TTS
};

struct ConversationMessage {
    uint32_t      session_id;
    uint32_t      request_id;
    ConvRole      role;
    ConvMsgStatus status;
    char          time_str[8];
    char          text[ASSISTANT_CONV_TEXT_MAX];
};

void assistant_conv_setup();
void assistant_conv_loop();

// Thread-safe model access (all LVGL updates happen on UI loop via version counter)
uint32_t assistant_conv_get_version();
size_t assistant_conv_get_count();
bool assistant_conv_get_message(size_t index, ConversationMessage *out_msg);
void assistant_conv_clear();

// State & event helpers
AssistantUiState assistant_conv_get_effective_state();
const char *assistant_conv_state_label(AssistantUiState state);
bool assistant_conv_is_event_connected();
void assistant_conv_notify_local_cancel();
void assistant_conv_notify_error(const char *msg);
void assistant_conv_notify_turn_complete();

#endif // ASSISTANT_CONVERSATION_H

