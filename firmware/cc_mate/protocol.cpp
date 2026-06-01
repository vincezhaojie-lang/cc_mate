#include "protocol.h"
#include <string.h>
#include <stdlib.h>

static const char *json_get(const char *json, const char *key) {
    char needle[32];
    snprintf(needle, sizeof(needle), "\"%s\"", key);
    const char *p = strstr(json, needle);
    if (!p) return NULL;
    p += strlen(needle);
    while (*p == ' ' || *p == ':') p++;
    return p;
}

static void json_get_string(const char *json, const char *key, char *out, uint8_t max_len) {
    const char *val = json_get(json, key);
    if (!val || *val != '"') { out[0] = '\0'; return; }
    val++;
    uint8_t i = 0;
    while (*val && *val != '"' && i < max_len - 1) {
        if (*val == '\\' && *(val + 1)) { val++; }
        out[i++] = *val++;
    }
    out[i] = '\0';
}

static int32_t json_get_int(const char *json, const char *key, int32_t def) {
    const char *val = json_get(json, key);
    if (!val || *val == '"') return def;
    return atol(val);
}

static float json_get_float(const char *json, const char *key, float def) {
    const char *val = json_get(json, key);
    if (!val || *val == '"') return def;
    return atof(val);
}

static void add_history(AppState *state, const char *name, bool success, uint32_t duration_ms) {
    ActivityEntry *e = &state->history[state->history_head];
    strncpy(e->name, name, sizeof(e->name) - 1);
    e->name[sizeof(e->name) - 1] = '\0';
    e->success = success;
    e->duration_ms = duration_ms;
    state->history_head = (state->history_head + 1) % 8;
    if (state->history_count < 8) state->history_count++;
}

void protocol_init(AppState *state) {
    memset(state, 0, sizeof(AppState));
    state->state = STATE_IDLE;
    state->session_start_ms = millis();
}

void protocol_parse_line(const char *line, AppState *state) {
    if (line[0] != '{') return;

    char type[16];
    json_get_string(line, "type", type, sizeof(type));

    if (strcmp(type, "status") == 0) {
        char s[16];
        json_get_string(line, "state", s, sizeof(s));
        if (strcmp(s, "idle") == 0) state->state = STATE_IDLE;
        else if (strcmp(s, "working") == 0) state->state = STATE_WORKING;
        else if (strcmp(s, "executing") == 0) state->state = STATE_EXECUTING;
        else if (strcmp(s, "waiting") == 0) state->state = STATE_WAITING;

    } else if (strcmp(type, "task") == 0) {
        char action[16];
        json_get_string(line, "action", action, sizeof(action));
        if (strcmp(action, "start") == 0) {
            state->task.active = true;
            json_get_string(line, "prompt", state->task.prompt, sizeof(state->task.prompt));
            json_get_string(line, "id", state->task.id, sizeof(state->task.id));
            state->stats.tasks_completed++;
        } else if (strcmp(action, "end") == 0) {
            state->task.active = false;
            state->task.prompt[0] = '\0';
        }

    } else if (strcmp(type, "tool") == 0) {
        char action[16];
        json_get_string(line, "action", action, sizeof(action));
        if (strcmp(action, "start") == 0) {
            state->tool.active = true;
            json_get_string(line, "name", state->tool.name, sizeof(state->tool.name));
            json_get_string(line, "detail", state->tool.detail, sizeof(state->tool.detail));
            state->stats.tools_called++;
        } else if (strcmp(action, "end") == 0) {
            char result[16];
            json_get_string(line, "result", result, sizeof(result));
            state->tool.success = (strcmp(result, "success") == 0);
            state->tool.duration_ms = json_get_int(line, "duration_ms", 0);
            add_history(state, state->tool.name, state->tool.success, state->tool.duration_ms);
            if (!state->tool.success) state->stats.errors++;
            state->tool.active = false;
        }

    } else if (strcmp(type, "stats") == 0) {
        state->stats.tasks_completed = json_get_int(line, "tasks_completed", 0);
        state->stats.tools_called = json_get_int(line, "tools_called", 0);
        state->stats.errors = json_get_int(line, "errors", 0);
    } else if (strcmp(type, "theme") == 0) {
        int v = json_get_int(line, "value", -1);
        if (v == 0 || v == 1) {
            extern void ui_set_theme(uint8_t);
            ui_set_theme((uint8_t)v);
        }
    } else if (strcmp(type, "peer") == 0) {
        json_get_string(line, "name", state->ble_peer_name, sizeof(state->ble_peer_name));
    } else if (strcmp(type, "usage") == 0) {
        state->usage.context_pct = (uint8_t)json_get_int(line, "context_pct", 0);
        state->usage.tokens_m = json_get_float(line, "tokens_m", 0.0);
    }
    // "heartbeat" 类型: 仅用于刷新 BLE 心跳计时, 无需处理
}
