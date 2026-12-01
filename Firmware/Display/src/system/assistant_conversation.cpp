#include "assistant_conversation.h"
#include "inmp441_test.h"
#include <Arduino.h>
#include <WiFi.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <time.h>

#define EVT_SERVER_HOST        "192.168.137.1"
#define EVT_SERVER_PORT        8766
#define EVT_CONNECT_TIMEOUT_MS 180
#define EVT_RECONNECT_MS       2000
#define EVT_LINE_MAX           2048
#define EVT_PROTOCOL_VERSION   1

static WiFiClient g_evt_client;
static bool       g_evt_connected     = false;
static uint32_t   g_evt_last_conn_ms  = 0;
static char       g_evt_line[EVT_LINE_MAX];
static uint16_t   g_evt_line_len      = 0;
static bool       g_evt_line_overflow = false;

static ConversationMessage g_messages[ASSISTANT_CONV_MAX_MESSAGES];
static size_t   g_msg_count     = 0;
static uint32_t g_conv_version  = 1;

static AssistantUiState g_backend_state    = AST_STATE_LISTENING;
static uint32_t         g_error_until_ms   = 0;
static uint32_t         g_last_sid         = 0;
static uint32_t         g_last_user_rid    = 0;
static uint32_t         g_last_ai_rid      = 0;
static uint32_t         g_last_cancel_rid  = 0;
static bool             g_local_cancelled  = false;

static void format_current_hhmm(char *out, size_t out_sz) {
    struct tm tm_info;
    if (getLocalTime(&tm_info, 0)) {
        std::snprintf(out, out_sz, "%02d:%02d", tm_info.tm_hour, tm_info.tm_min);
    } else {
        out[0] = '\0';
    }
}

static void bump_version() {
    g_conv_version++;
}

static void append_message(uint32_t sid, uint32_t rid, ConvRole role, ConvMsgStatus status, const char *text) {
    if (!text || text[0] == '\0') {
        return;
    }
    if (g_msg_count >= ASSISTANT_CONV_MAX_MESSAGES) {
        // Shift oldest out (bounded ring/FIFO)
        for (size_t i = 1; i < ASSISTANT_CONV_MAX_MESSAGES; i++) {
            g_messages[i - 1] = g_messages[i];
        }
        g_msg_count = ASSISTANT_CONV_MAX_MESSAGES - 1;
    }
    ConversationMessage &m = g_messages[g_msg_count++];
    m.session_id = sid;
    m.request_id = rid;
    m.role       = role;
    m.status     = status;
    format_current_hhmm(m.time_str, sizeof(m.time_str));
    std::strncpy(m.text, text, ASSISTANT_CONV_TEXT_MAX - 1);
    m.text[ASSISTANT_CONV_TEXT_MAX - 1] = '\0';
    bump_version();
}

static void mark_user_cancelled(uint32_t sid, uint32_t rid) {
    for (size_t i = g_msg_count; i > 0; i--) {
        ConversationMessage &m = g_messages[i - 1];
        if (m.role == CONV_ROLE_USER && m.session_id == sid && (rid == 0 || m.request_id == rid)) {
            if (m.status != CONV_STATUS_CANCELLED) {
                m.status = CONV_STATUS_CANCELLED;
                bump_version();
            }
            break;
        }
    }
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

static bool extract_json_int(const char *json, const char *key, int32_t *out_val) {
    char pat[32];
    std::snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = std::strstr(json, pat);
    if (!p) return false;
    p += std::strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':') p++;
    if (*p != '-' && (*p < '0' || *p > '9')) return false;
    *out_val = (int32_t)std::strtol(p, nullptr, 10);
    return true;
}

static bool extract_json_string(const char *json, const char *key, char *out, size_t out_sz) {
    if (out_sz == 0) return false;
    out[0] = '\0';
    char pat[32];
    std::snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = std::strstr(json, pat);
    if (!p) return false;
    p += std::strlen(pat);
    while (*p == ' ' || *p == '\t') p++;
    if (*p != ':') return false;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if (*p != '"') return false;
    p++;

    size_t w = 0;
    while (*p && *p != '"' && w + 4 < out_sz) {
        if (*p == '\\' && *(p + 1) != '\0') {
            p++;
            switch (*p) {
                case 'n':  out[w++] = '\n'; break;
                case 'r':  break;
                case 't':  out[w++] = ' ';  break;
                case '"':  out[w++] = '"';  break;
                case '\\': out[w++] = '\\'; break;
                case '/':  out[w++] = '/';  break;
                case 'u': {
                    int h0 = hex_val(p[1]), h1 = hex_val(p[2]), h2 = hex_val(p[3]), h3 = hex_val(p[4]);
                    if (h0 >= 0 && h1 >= 0 && h2 >= 0 && h3 >= 0) {
                        uint16_t cp = (uint16_t)((h0 << 12) | (h1 << 8) | (h2 << 4) | h3);
                        if (cp < 0x80) {
                            out[w++] = (char)cp;
                        } else if (cp < 0x800) {
                            out[w++] = (char)(0xC0 | (cp >> 6));
                            out[w++] = (char)(0x80 | (cp & 0x3F));
                        } else {
                            out[w++] = (char)(0xE0 | (cp >> 12));
                            out[w++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                            out[w++] = (char)(0x80 | (cp & 0x3F));
                        }
                        p += 4;
                    }
                    break;
                }
                default:
                    out[w++] = *p;
                    break;
            }
            p++;
        } else {
            out[w++] = *p++;
        }
    }
    out[w] = '\0';
    return true;
}

static void handle_event_line(const char *line) {
    if (!line || line[0] != '{') {
        return;
    }
    int32_t ver = 0;
    if (!extract_json_int(line, "v", &ver) || ver != EVT_PROTOCOL_VERSION) {
        return;
    }
    char type[32];
    if (!extract_json_string(line, "type", type, sizeof(type))) {
        return;
    }
    int32_t sid_i = 0, rid_i = 0;
    extract_json_int(line, "sid", &sid_i);
    extract_json_int(line, "rid", &rid_i);
    uint32_t sid = (sid_i > 0) ? (uint32_t)sid_i : 0;
    uint32_t rid = (rid_i > 0) ? (uint32_t)rid_i : 0;

    if (sid != g_last_sid && std::strcmp(type, "BACKEND_CONNECTED") == 0) {
        g_last_sid        = sid;
        g_last_user_rid   = 0;
        g_last_ai_rid     = 0;
        g_last_cancel_rid = 0;
        g_local_cancelled = false;
    }

    char state_str[24] = {0};
    extract_json_string(line, "state", state_str, sizeof(state_str));

    char text_buf[ASSISTANT_CONV_TEXT_MAX] = {0};
    extract_json_string(line, "text", text_buf, sizeof(text_buf));

    if (std::strcmp(type, "BACKEND_CONNECTED") == 0) {
        g_backend_state = AST_STATE_LISTENING;
        g_error_until_ms = 0;
        bump_version();
        return;
    }

    if (std::strcmp(type, "STATE") == 0) {
        if (std::strcmp(state_str, "TRANSCRIBING") == 0) {
            g_local_cancelled = false;
            g_backend_state = AST_STATE_TRANSCRIBING;
        } else if (std::strcmp(state_str, "THINKING") == 0) {
            if (!g_local_cancelled) {
                g_backend_state = AST_STATE_THINKING;
            }
        } else if (std::strcmp(state_str, "LISTENING") == 0) {
            g_backend_state = AST_STATE_LISTENING;
        }
        bump_version();
        return;
    }

    if (std::strcmp(type, "USER_TRANSCRIPT") == 0) {
        if (rid == 0 || (sid == g_last_sid && rid <= g_last_user_rid)) {
            return; // Duplicate or stale
        }
        if (!inmp441_is_enabled() || g_local_cancelled || (sid == g_last_sid && rid == g_last_cancel_rid)) {
            return;
        }
        g_last_user_rid = rid;
        append_message(sid, rid, CONV_ROLE_USER, CONV_STATUS_COMPLETE, text_buf);
        Serial.printf("[VA3 UI] User #%lu: %s\n", (unsigned long)rid, text_buf);
        return;
    }

    if (std::strcmp(type, "ASSISTANT_RESPONSE") == 0) {
        if (rid == 0 || (sid == g_last_sid && rid <= g_last_ai_rid)) {
            return; // Duplicate or stale
        }
        if (!inmp441_is_enabled() || g_local_cancelled || (sid == g_last_sid && rid == g_last_cancel_rid)) {
            Serial.printf("[VA3 UI] Discarded cancelled response #%lu\n", (unsigned long)rid);
            return;
        }
        g_last_ai_rid = rid;
        g_backend_state = AST_STATE_LISTENING;
        append_message(sid, rid, CONV_ROLE_ASSISTANT, CONV_STATUS_COMPLETE, text_buf);
        Serial.printf("[VA3 UI] Assistant #%lu (%u bytes)\n", (unsigned long)rid, (unsigned)std::strlen(text_buf));
        return;
    }

    if (std::strcmp(type, "REQUEST_CANCELLED") == 0) {
        if (rid > 0) {
            g_last_cancel_rid = rid;
            mark_user_cancelled(sid, rid);
        }
        g_backend_state = AST_STATE_LISTENING;
        bump_version();
        return;
    }

    if (std::strcmp(type, "NO_SPEECH") == 0) {
        g_backend_state = AST_STATE_LISTENING;
        bump_version();
        return;
    }

    if (std::strcmp(type, "ERROR") == 0) {
        g_backend_state = AST_STATE_ERROR;
        g_error_until_ms = millis() + 4000;
        if (text_buf[0] != '\0') {
            append_message(sid, rid, CONV_ROLE_SYSTEM, CONV_STATUS_ERROR, text_buf);
        } else {
            bump_version();
        }
        return;
    }
}

void assistant_conv_setup() {
    g_msg_count = 0;
    g_conv_version = 1;
    g_evt_line_len = 0;
    g_evt_line_overflow = false;
}

void assistant_conv_loop() {
    uint32_t now = millis();

    if (g_error_until_ms != 0 && (int32_t)(now - g_error_until_ms) >= 0) {
        g_error_until_ms = 0;
        if (g_backend_state == AST_STATE_ERROR) {
            g_backend_state = AST_STATE_LISTENING;
            bump_version();
        }
    }

    if (WiFi.status() != WL_CONNECTED) {
        if (g_evt_connected) {
            g_evt_connected = false;
            g_evt_client.stop();
            g_backend_state = AST_STATE_LISTENING;
            bump_version();
        }
        return;
    }

    if (g_evt_connected && !g_evt_client.connected()) {
        g_evt_connected = false;
        g_evt_client.stop();
        g_evt_line_len = 0;
        g_evt_line_overflow = false;
        g_backend_state = AST_STATE_LISTENING;
        bump_version();
        Serial.println("[VA3 EVT] Event channel disconnected");
    }

    if (!g_evt_connected && (now - g_evt_last_conn_ms) >= EVT_RECONNECT_MS) {
        g_evt_last_conn_ms = now;
        g_evt_client.stop();
        if (g_evt_client.connect(EVT_SERVER_HOST, EVT_SERVER_PORT, EVT_CONNECT_TIMEOUT_MS)) {
            g_evt_client.setNoDelay(true);
            g_evt_connected = true;
            g_evt_line_len = 0;
            g_evt_line_overflow = false;
            bump_version();
            Serial.printf("[VA3 EVT] Connected to %s:%d\n", EVT_SERVER_HOST, EVT_SERVER_PORT);
        }
    }

    if (g_evt_connected) {
        int budget = 512;
        while (g_evt_client.available() > 0 && budget-- > 0) {
            int c = g_evt_client.read();
            if (c < 0) break;
            if (c == '\n') {
                if (!g_evt_line_overflow && g_evt_line_len > 0) {
                    g_evt_line[g_evt_line_len] = '\0';
                    handle_event_line(g_evt_line);
                }
                g_evt_line_len = 0;
                g_evt_line_overflow = false;
            } else if (c != '\r') {
                if (!g_evt_line_overflow) {
                    if (g_evt_line_len < EVT_LINE_MAX - 1) {
                        g_evt_line[g_evt_line_len++] = (char)c;
                    } else {
                        g_evt_line_overflow = true; // Drop oversized line safely
                    }
                }
            }
        }
    }
}

uint32_t assistant_conv_get_version() {
    return g_conv_version;
}

size_t assistant_conv_get_count() {
    return g_msg_count;
}

bool assistant_conv_get_message(size_t index, ConversationMessage *out_msg) {
    if (!out_msg || index >= g_msg_count) {
        return false;
    }
    *out_msg = g_messages[index];
    return true;
}

void assistant_conv_clear() {
    g_msg_count = 0;
    bump_version();
    Serial.println("[VA3 UI] Local conversation cleared");
}

bool assistant_conv_is_event_connected() {
    return g_evt_connected;
}

void assistant_conv_notify_local_cancel() {
    g_local_cancelled = true;
    g_backend_state = AST_STATE_LISTENING;
    mark_user_cancelled(g_last_sid, 0);
    bump_version();
}

void assistant_conv_notify_error(const char *msg) {
    g_backend_state = AST_STATE_ERROR;
    g_error_until_ms = millis() + 4000;
    if (msg && msg[0] != '\0') {
        append_message(g_last_sid, 0, CONV_ROLE_SYSTEM, CONV_STATUS_ERROR, msg);
    } else {
        bump_version();
    }
}

void assistant_conv_notify_turn_complete() {
    g_local_cancelled = false;
    if (g_backend_state == AST_STATE_TRANSCRIBING || g_backend_state == AST_STATE_THINKING) {
        g_backend_state = AST_STATE_LISTENING;
        bump_version();
    }
}

AssistantUiState assistant_conv_get_effective_state() {
    if (!inmp441_is_enabled()) {
        return AST_STATE_MIC_OFF;
    }
    if (WiFi.status() != WL_CONNECTED || (!inmp441_is_backend_connected() && !g_evt_connected)) {
        return AST_STATE_CONNECTING;
    }
    if (g_backend_state == AST_STATE_ERROR && g_error_until_ms != 0) {
        return AST_STATE_ERROR;
    }
    if (inmp441_is_processing()) {
        return (g_backend_state == AST_STATE_THINKING) ? AST_STATE_THINKING : AST_STATE_TRANSCRIBING;
    }
    if (inmp441_vad_is_speech()) {
        return AST_STATE_RECORDING;
    }
    if (inmp441_is_capture_active()) {
        return AST_STATE_LISTENING;
    }
    return AST_STATE_CONNECTING;
}

const char *assistant_conv_state_label(AssistantUiState state) {
    switch (state) {
        case AST_STATE_MIC_OFF:      return "MIC OFF";
        case AST_STATE_CONNECTING:   return "CONNECTING";
        case AST_STATE_LISTENING:    return "LISTENING";
        case AST_STATE_RECORDING:    return "RECORDING";
        case AST_STATE_TRANSCRIBING: return "TRANSCRIBING";
        case AST_STATE_THINKING:     return "THINKING";
        case AST_STATE_ERROR:        return "ERROR";
        case AST_STATE_SPEAKING:     return "SPEAKING";
        default:                     return "MIC OFF";
    }
}

