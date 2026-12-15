// Bounded JSONL client. Regular work runs as codexmini. Device requests
// use the separate, foreground-only approval flow in device.h.
#include <json-c/json.h>
#include <sys/syscall.h>
typedef struct json_object J;
#include "codex-children.h"
enum {
  NEW_CHAT = 1100,
  PREVIEW,
  SHOW_RECENT,
  SHOW_ACCOUNT,
  SHOW_CHAT,
  WRITE_CHAT,
  SEND_CHAT,
  RECORD_INFO,
  RECORD,
  UPLOAD,
  DISCARD,
  STOP_CHAT,
  RESULT_UP,
  RESULT_DOWN,
  START_BUILD,
  START_LEARN,
  START_MAP,
  DEVICE_URL,
  OLDER,
  NEWER,
  LIVE_START,
  MIC_TOGGLE,
  ALLOW_DEVICE,
  DENY_DEVICE,
  SHOW_MY_APPS,
  SHOW_SETUP,
  TEST_SHELL,
  PICK_CHAT = 1140
};
enum {
  IDLE,
  ASK,
  HISTORY,
  REOPEN,
  CAPTURE,
  TRANSCRIBE,
  LIVE_VOICE,
  SELF_CHECK,
  MODEL_LIST,
  MODEL_CATALOG
};
static int shell_check;
static bool confirm_direct;
static struct {
  int view, task, in, out, offset;
  pid_t pid;
  bool temporary_voice, waiting_for_exit;
  char voice_note[512];
  int64_t since, deadline, redraw, last_paint, memory_check;
  bool quit, initialized, follow, repair_history, direct;
  int max_offset, history_page;
  char history_cursor[16][512];
  char thread[120], pending_thread[120], turn[120], question[4097],
      reply[24577], state[115];
  char names[5][181], ids[5][120];
  int count;
  GString *rx, *tx, *wav;
} chat = {.in = -1, .out = -1};
static J *field(J *o, const char *key) {
  return o ? json_object_object_get(o, key) : NULL;
}
static const char *str(J *o, const char *key) {
  J *p = field(o, key);
  return p && json_object_is_type(p, json_type_string)
             ? json_object_get_string(p)
             : "";
}
static void safe_text(char *dest, size_t size, const char *value) {
  g_strlcpy(dest, value, size);
  const char *end;
  if (!g_utf8_validate(dest, -1, &end))
    dest[end - dest] = 0;
}
static void status_line(const char *s) {
  bool changed = strcmp(chat.state, s) != 0;
  safe_text(chat.state, sizeof chat.state, s);
  if (changed && page == CODEX && !panel)
    dirty = true;
}
static void stream_paint(bool final) {
  if (page != CODEX || panel || locked || covered)
    return;
  int64_t now = ms();
  if (final || now - chat.last_paint >= 75) {
    chat.last_paint = now;
    chat.redraw = 0;
    dirty = true;
  } else
    chat.redraw = chat.last_paint + 75;
}
static void clear_sound(void) {
  if (chat.wav) {
    explicit_bzero(chat.wav->str, chat.wav->len);
    g_string_free(chat.wav, TRUE);
    chat.wav = NULL;
  }
}
static void device_clear(void);
static void device_cancel(void);
static void end_voice(void);
static bool needs_server(int task) {
  return task && task != TRANSCRIBE && task != CAPTURE && task != MODEL_CATALOG;
}
static void disconnect_chat(const char *s) {
  device_clear();
  end_voice();
  if (chat.temporary_voice) {
    // A server-ephemeral id cannot be resumed by a subsequent text turn.
    *chat.thread = 0;
    // The current handoff reply belongs to this temporary session too.
    explicit_bzero(chat.reply, sizeof chat.reply);
    chat.temporary_voice = false;
  }
  if (chat.in >= 0)
    close(chat.in);
  if (chat.out >= 0)
    close(chat.out);
  chat.in = chat.out = -1;
  // A normal text response may still be finishing durable history. Give
  // the server EOF and a bounded grace period. Voice is strictly foreground.
  bool drain = !chat.quit && chat.task != CAPTURE && chat.task != TRANSCRIBE &&
               chat.task != LIVE_VOICE && ms() < chat.deadline;
  retire_helper(chat.pid, drain);
  // The window can return to Home while the journal commits a previous
  // turn. Do not race another server against that same account directory.
  if (chat.pid > 1 && needs_server(chat.task))
    for (int i = 0; i < closing_count; i++)
      if (closing_helpers[i].pid == chat.pid)
        draining_server = chat.pid;
  chat.pid = 0;
  chat.waiting_for_exit = false;
  if (chat.tx && chat.task == TRANSCRIBE)
    explicit_bzero(chat.tx->str, chat.tx->len);
  if (chat.rx && (chat.task == CAPTURE || chat.task == MODEL_CATALOG))
    explicit_bzero(chat.rx->str, chat.rx->len);
  if (chat.tx)
    g_string_free(chat.tx, TRUE);
  if (chat.rx)
    g_string_free(chat.rx, TRUE);
  chat.rx = chat.tx = NULL;
  if (chat.task == ASK && s && *s && !*chat.reply && !*draft && !chat.quit)
    safe_text(draft, sizeof draft, chat.question);
  *chat.pending_thread = 0;
  chat.redraw = 0;
  chat.task = IDLE;
  chat.quit = false;
  chat.initialized = false;
  *chat.turn = 0;
  if (s)
    status_line(s);
}
static void interrupt_audio(void) {
  device_cancel();
  explicit_bzero(chat.voice_note, sizeof chat.voice_note);
  if (chat.task == LIVE_VOICE)
    disconnect_chat("Live voice ended.");
  if (chat.task == CAPTURE || chat.task == TRANSCRIBE)
    disconnect_chat("Voice cancelled.");
  clear_sound();
  if (chat.view == RECORD_INFO)
    chat.view = 0;
}
static J *obj(void) { return json_object_new_object(); }
static void put_s(J *o, const char *key, const char *s) {
  json_object_object_add(o, key, json_object_new_string(s));
}
static void emit_json(J *o) {
  g_string_append(chat.tx,
                  json_object_to_json_string_ext(o, JSON_C_TO_STRING_PLAIN));
  g_string_append_c(chat.tx, '\n');
  json_object_put(o);
}
static void request(int id, const char *method, J *params) {
  J *o = obj();
  if (id)
    json_object_object_add(o, "id", json_object_new_int(id));
  put_s(o, "method", method);
  json_object_object_add(o, "params", params);
  emit_json(o);
}
#include "device.h"
#include "models.h"
#include "realtime.h"

#include "clipboard-read.h"
#include "clipboard-write.h"
static void server_hello(void) {
  J *p = obj(), *client = obj();
  put_s(client, "name", "vela");
  put_s(client, "title", "Vela");
  put_s(client, "version", VELA_VERSION);
  J *caps = obj();
  json_object_object_add(caps, "experimentalApi",
                         json_object_new_boolean(true));
  const char *skip[] = {
      "item/commandExecution/outputDelta", "item/fileChange/outputDelta",
      "item/fileChange/patchUpdated",      "turn/diff/updated",
      "item/reasoning/textDelta",          "item/reasoning/summaryTextDelta",
      "item/reasoning/summaryPartAdded"};
  J *opt = json_object_new_array();
  for (int i = 0; i < COUNT(skip); i++)
    json_object_array_add(opt, json_object_new_string(skip[i]));
  json_object_object_add(caps, "optOutNotificationMethods", opt);
  json_object_object_add(p, "capabilities", caps);
  json_object_object_add(p, "clientInfo", client);
  request(1, "initialize", p);
}
#ifndef VELA_CHAT_WORKSPACE
#define VELA_CHAT_WORKSPACE "/home/mini/Projects"
#endif
static void start_request(void) {
  if (chat.task == MODEL_LIST ||
      (chat.task == ASK && *models.id && !models.confirmed)) {
    reset_models();
    request_models("");
    return;
  }
  J *p = obj();
  if (chat.task == HISTORY) {
    json_object_object_add(p, "limit", json_object_new_int(5));
    put_s(p, "cwd", VELA_CHAT_WORKSPACE);
    if (chat.history_page)
      put_s(p, "cursor", chat.history_cursor[chat.history_page]);
    if (!chat.repair_history)
      json_object_object_add(p, "useStateDbOnly",
                             json_object_new_boolean(true));
    request(2, "thread/list", p);
  } else {
    put_s(p, "cwd", VELA_CHAT_WORKSPACE);
    put_s(p, "approvalPolicy", "on-request");
    put_s(p, "sandbox", chat.direct ? "danger-full-access" : "workspace-write");
    if (chat.task == ASK && models.confirmed && *models.id)
      put_s(p, "model", models.id);
    const char *thread = chat.task == REOPEN && *chat.pending_thread
                             ? chat.pending_thread
                             : chat.thread;
    if (*thread) {
      put_s(p, "threadId", thread);
      json_object_object_add(p, "excludeTurns", json_object_new_boolean(true));
      if (chat.task == REOPEN) {
        J *first = obj();
        put_s(first, "sortDirection", "desc");
        put_s(first, "itemsView", "summary");
        json_object_object_add(first, "limit", json_object_new_int(8));
        json_object_object_add(p, "initialTurnsPage", first);
      }
    } else {
      if (chat.temporary_voice)
        json_object_object_add(p, "ephemeral", json_object_new_boolean(true));
      json_object_object_add(p, "dynamicTools", device_tools());
      put_s(p, "developerInstructions",
            "This is Vela on iPad mini. Use vela-device for device operations, "
            "vela-app-builder and vela-icon for creating and installing apps, "
            "and vela-voice for audio. Use vela_device for device requests. "
            "Never request secrets or disable the lock. Use vela_app example "
            "with id components for reusable scrolling, text or lists, then "
            "create to build, test and install. Then use vela_device open "
            "my/ID.");
    }
    if (chat.direct)
      put_s(p, "developerInstructions",
            "This is Vela on a real P105. Shell runs as codexmini with direct "
            "file and network access. "
            "Work in Projects. Keep builds single-worker. Never access "
            "credentials, private keys or unrelated files. "
            "Use vela_device for status and app launches, and only explicitly "
            "authorized system changes. "
            "Use vela_app example and create or update to make, test and "
            "install touch apps. "
            "Use device.status() for tablet data and net.get or net.post with "
            "a response callback for services. "
            "Use the vela-app-builder, vela-icon, vela-device and vela-voice "
            "skills. Never bypass the screen lock.");
    request(3, *thread ? "thread/resume" : "thread/start", p);
  }
}
static void ask_server(void) {
  J *p = obj(), *a = json_object_new_array(), *m = obj();
  put_s(p, "threadId", chat.thread);
  put_s(m, "type", "text");
  put_s(m, "text", chat.question);
  json_object_array_add(a, m);
  json_object_object_add(p, "input", a);
  if (models.confirmed && *models.id) {
    put_s(p, "model", models.id);
    if (*models.effort)
      put_s(p, "effort", models.effort);
  }
  // A resumed conversation may have been created under the opposite setting.
  J *policy = obj();
  put_s(policy, "type", chat.direct ? "dangerFullAccess" : "workspaceWrite");
  json_object_object_add(p, "sandboxPolicy", policy);
  put_s(p, "approvalPolicy", "on-request");
  request(4, "turn/start", p);
  status_line("Working in Projects…");
}
static void stop_turn(void) {
  device_cancel();
  chat.quit = true;
  if (chat.task == LIVE_VOICE) {
    disconnect_chat("Live voice ended.");
    return;
  }
  if (!*chat.turn) {
    disconnect_chat("Stopped.");
    return;
  }
  J *p = obj();
  put_s(p, "threadId", chat.thread);
  put_s(p, "turnId", chat.turn);
  request(5, "turn/interrupt", p);
  status_line("Stopping…");
  chat.deadline = ms() + 12000;
}
static int arrlen(J *o) {
  return o && json_object_is_type(o, json_type_array)
             ? (int)json_object_array_length(o)
             : 0;
}
// Retain recent text only while the shell is alive. Use the server's
// bounded history pages on resume, never persist local copies of chat.
struct exchange {
  char *question, *reply;
};
static struct exchange exchanges[15];
static int exchange_count;
static void clear_exchanges(void) {
  while (exchange_count) {
    struct exchange *e = exchanges + --exchange_count;
    g_free(e->question);
    g_free(e->reply);
    *e = (struct exchange){0};
  }
  chat.follow = true;
}
static void archive_exchange(void) {
  if (!*chat.question && !*chat.reply)
    return;
  if (exchange_count == COUNT(exchanges)) {
    g_free(exchanges[0].question);
    g_free(exchanges[0].reply);
    memmove(exchanges, exchanges + 1, (--exchange_count) * sizeof *exchanges);
  }
  exchanges[exchange_count++] =
      (struct exchange){g_strdup(chat.question), g_strdup(chat.reply)};
}
static void restore_conversation(J *thread) {
  J *turns = field(thread, "data");
  bool reverse = turns != NULL;
  if (!turns)
    turns = field(thread, "turns");
  clear_exchanges();
  *chat.question = *chat.reply = 0;
  int n = MIN(16, arrlen(turns));
  for (int i = 0; i < n; i++) {
    J *turn = json_object_array_get_idx(turns, reverse ? n - i - 1
                                                       : arrlen(turns) - n + i);
    J *items = field(turn, "items");
    bool started = false;
    for (int j = 0; j < arrlen(items); j++) {
      J *m = json_object_array_get_idx(items, j);
      bool agent = !strcmp(str(m, "type"), "agentMessage"),
           user = !strcmp(str(m, "type"), "userMessage");
      if (!agent && !user)
        continue;
      if (!started) {
        archive_exchange();
        *chat.question = *chat.reply = 0;
        started = true;
      }
      if (agent)
        safe_text(chat.reply, sizeof chat.reply, str(m, "text"));
      if (user) {
        J *content = field(m, "content");
        for (int k = 0; k < arrlen(content); k++) {
          const char *q = str(json_object_array_get_idx(content, k), "text");
          if (*q) {
            safe_text(chat.question, sizeof chat.question, q);
            break;
          }
        }
      }
    }
  }
}
static void completed_history(J *t) {
  if (!json_object_is_type(field(t, "turns") ?: field(t, "data"),
                           json_type_array)) {
    disconnect_chat("Could not load messages. Try again.");
    return;
  }
  if (*chat.pending_thread)
    safe_text(chat.thread, sizeof chat.thread, chat.pending_thread);
  restore_conversation(t);
  chat.view = 0;
  disconnect_chat(
      *chat.reply || *chat.question ? "" : "No messages in this conversation.");
}
static void handle_json(J *o) {
  J *params = field(o, "params"), *res = field(o, "result"),
    *key = field(o, "id");
  const char *method = str(o, "method");
  if (*method && key) {
    if (!strcmp(method, "item/tool/call")) {
      device_call(key, params);
      return;
    }
    J *answer = obj(), *body = obj();
    json_object_object_add(answer, "id", json_object_get(key));
    if (!strcmp(method, "item/commandExecution/requestApproval") ||
        !strcmp(method, "item/fileChange/requestApproval")) {
      put_s(body, "decision", "decline");
      json_object_object_add(answer, "result", body);
    } else {
      json_object_object_add(body, "code", json_object_new_int(-32601));
      put_s(body, "message",
            "Use the interactive terminal for this operation.");
      json_object_object_add(answer, "error", body);
    }
    emit_json(answer);
    message("Additional permission declined. Review in Terminal.");
    return;
  }
  if (field(o, "error")) {
    if (chat.task == ASK && !*chat.reply && !*draft)
      safe_text(draft, sizeof draft, chat.question);
    if (chat.task == MODEL_LIST) {
      disconnect_chat("Cannot list models. Check sign-in and try again.");
      return;
    }
    disconnect_chat(
        chat.task == LIVE_VOICE
            ? "Live voice unavailable. Try dictation or check your account."
            : "Request failed. Check sign-in or open Terminal.");
    return;
  }
  if (key && res) {
    switch (json_object_get_int(key)) {
    case 1:
      chat.initialized = true;
      request(0, "initialized", obj());
      start_request();
      break;
    case 2: {
      J *a = field(res, "data");
      chat.count = MIN(5, arrlen(a));
      if (!chat.count && !chat.history_page && !chat.repair_history) {
        chat.repair_history = true;
        start_request();
        break;
      }
      for (int i = 0; i < chat.count; i++) {
        J *m = json_object_array_get_idx(a, i);
        safe_text(chat.ids[i], 120, str(m, "id"));
        const char *s = *str(m, "name") ? str(m, "name") : str(m, "preview");
        safe_text(chat.names[i], 181, *s ? s : "Untitled session");
        g_strdelimit(chat.names[i], "\n\r\t", ' ');
      }
      if (chat.history_page + 1 < COUNT(chat.history_cursor))
        safe_text(chat.history_cursor[chat.history_page + 1],
                  sizeof chat.history_cursor[0], str(res, "nextCursor"));
      disconnect_chat(chat.count ? "Choose a session."
                                 : "No saved conversations yet.");
      break;
    }
    case 3: {
      J *t = field(res, "thread");
      const char *received = str(t, "id");
      if (!*received || strlen(received) >= sizeof chat.thread ||
          (chat.task == REOPEN && *chat.pending_thread &&
           strcmp(chat.pending_thread, received))) {
        disconnect_chat("Could not open this conversation.");
        return;
      }
      if (chat.task == REOPEN) {
        safe_text(chat.pending_thread, sizeof chat.pending_thread, received);
        J *first = field(res, "initialTurnsPage");
        bool messages = false;
        J *turns = field(first, "data");
        for (int i = 0; i < arrlen(turns) && !messages; i++) {
          J *items = field(json_object_array_get_idx(turns, i), "items");
          for (int j = 0; j < arrlen(items); j++) {
            J *item = json_object_array_get_idx(items, j);
            if (!strcmp(str(item, "type"), "agentMessage") &&
                *str(item, "text"))
              messages = true;
          }
        }
        if (messages)
          completed_history(first);
        else if (arrlen(field(t, "turns")))
          completed_history(t);
        else {
          J *q = obj();
          put_s(q, "threadId", chat.pending_thread);
          put_s(q, "itemsView", "full");
          put_s(q, "sortDirection", "desc");
          json_object_object_add(q, "limit", json_object_new_int(4));
          request(7, "thread/turns/list", q);
        }
      } else {
        safe_text(chat.thread, sizeof chat.thread, received);
        if (chat.task == LIVE_VOICE)
          voice_route();
        else
          ask_server();
      }
      break;
    }
    case 9:
      voice_account(res);
      break;
    case 8:
      if (!parse_models(res))
        break;
      if (chat.task == ASK) {
        if (!models.confirmed) {
          safe_text(draft, sizeof draft, chat.question);
          chat.view = MODEL_MENU;
          disconnect_chat("Choose an available model and reasoning level.");
        } else
          start_request();
      } else
        disconnect_chat(
            models.loaded ? "" : "No models available. Check your account.");
      break;
    case 7:
      completed_history(res);
      break;
    case 4:
      safe_text(chat.turn, sizeof chat.turn, str(field(res, "turn"), "id"));
      break;
    }
    return;
  }
  if (strcmp(str(params, "threadId"), chat.thread))
    return;
  if (!chat.quit && *chat.thread &&
      (chat.task == ASK || chat.task == LIVE_VOICE) &&
      (g_str_has_prefix(method, "turn/") || g_str_has_prefix(method, "item/") ||
       g_str_has_prefix(method, "thread/realtime/"))) {
    if (chat.task == ASK)
      chat.deadline = ms() + 600000;
    else if (voice.active)
      chat.deadline = ms() + 120000;
  }
  if (chat.task == LIVE_VOICE && g_str_has_prefix(method, "thread/realtime/")) {
    realtime_event(method, params);
    return;
  }
  if (!strcmp(method, "turn/started")) {
    safe_text(chat.turn, sizeof chat.turn, str(field(params, "turn"), "id"));
  } else if (!strcmp(method, "item/agentMessage/delta")) {
    size_t n = strlen(chat.reply);
    safe_text(chat.reply + n, sizeof chat.reply - n, str(params, "delta"));
    stream_paint(false);
  } else if (!strcmp(method, "item/completed") ||
             !strcmp(method, "item/started")) {
    J *item = field(params, "item");
    const char *type = str(item, "type");
    if (!strcmp(type, "agentMessage") && *str(item, "text")) {
      safe_text(chat.reply, sizeof chat.reply, str(item, "text"));
      stream_paint(true);
    }
    if (!strcmp(type, "reasoning") && !strcmp(method, "item/started"))
      status_line("Thinking…");
    if (!strcmp(type, "commandExecution"))
      status_line("Running a workspace command…");
    if (!strcmp(type, "fileChange"))
      status_line("Editing project files…");
  } else if (!strcmp(method, "turn/completed")) {
    if (chat.task == LIVE_VOICE) {
      *chat.turn = 0;
      return;
    }
    const char *s = str(field(params, "turn"), "status");
    disconnect_chat(!strcmp(s, "completed") ? ""
                    : !strcmp(s, "interrupted")
                        ? "Stopped."
                        : "Task failed. Check the account and connection.");
  }
}
static void consume_line(const char *line) {
  J *o = json_tokener_parse(line);
  if (o) {
    handle_json(o);
    json_object_put(o);
  }
}
static void begin_chat(int task);
static void chat_io(short read_flags, short write_flags) {
  // POLLERR can be returned without POLLOUT after the last reader exits.
  // Consume a final response if available, but never spin on a dead pipe.
  bool lost_input = chat.in >= 0 && chat.tx && chat.tx->len &&
                    (write_flags & (POLLHUP | POLLERR | POLLNVAL));
  if ((read_flags & POLLNVAL) ||
      (lost_input && !(read_flags & (POLLIN | POLLHUP | POLLERR)))) {
    disconnect_chat(chat.task == TRANSCRIBE
                        ? "Transcription failed. Check login and network."
                        : "Service stopped.");
    return;
  }
  if (lost_input) {
    close(chat.in);
    chat.in = -1;
  }
  if (chat.in >= 0 && (write_flags & POLLOUT) && chat.tx->len) {
    ssize_t n = write(chat.in, chat.tx->str, chat.tx->len);
    if (n > 0)
      g_string_erase(chat.tx, 0, n);
    else if (n < 0 && errno != EAGAIN && errno != EINTR) {
      disconnect_chat("Service stopped.");
      return;
    }
    if (chat.task == TRANSCRIBE && !chat.tx->len) {
      close(chat.in);
      chat.in = -1;
    }
  }
  if (chat.out < 0 || !(read_flags & (POLLIN | POLLHUP | POLLERR)))
    return;
  for (int i = 0; i < 16 && chat.out >= 0; i++) {
    char buf[8192];
    ssize_t n = read(chat.out, buf, sizeof buf);
    if (n < 0 && (errno == EINTR || errno == EAGAIN))
      break;
    if (n <= 0) {
      if (chat.task == MODEL_CATALOG) {
        J *data = json_tokener_parse(chat.rx->str);
        bool use = logged_in && data && read_model_catalog(data);
        if (data)
          json_object_put(data);
        disconnect_chat("");
        dirty = true;
        if (!use && !locked && !covered && page == CODEX &&
            chat.view == MODEL_MENU)
          begin_chat(MODEL_LIST);
      } else if (chat.task == SELF_CHECK) {
        shell_check =
            strstr(chat.rx->str,
                   chat.direct ? "Direct project shell check passed."
                               : "Codex workspace and read-only checks passed.")
                ? 1
                : -1;
        disconnect_chat(shell_check > 0
                            ? "Workspace check passed."
                            : "Shell unavailable. See Account → Setup.");
      } else if (chat.task == CAPTURE) {
        if (chat.rx->len > 1000 && !memcmp(chat.rx->str, "RIFF", 4)) {
          chat.wav = chat.rx;
          chat.rx = NULL;
          disconnect_chat("Recording ready. Transcribe or discard.");
        } else
          disconnect_chat("No recording. Check the microphone driver.");
      } else if (chat.task == TRANSCRIBE) {
        J *response = json_tokener_parse(chat.rx->str);
        const char *words = str(response, "text");
        if (*words) {
          if (*draft) {
            size_t n = strlen(draft);
            if (n + 1 + strlen(words) < sizeof draft) {
              draft[n] = ' ';
              safe_text(draft + n + 1, sizeof draft - n - 1, words);
            } else {
              disconnect_chat("Draft is full. Dictation was not added.");
              json_object_put(response);
              return;
            }
          } else
            safe_text(draft, sizeof draft, words);
          chat.view = 0;
          disconnect_chat("Review the transcript before sending.");
        } else
          disconnect_chat("Transcription failed. Check login and network.");
        if (response)
          json_object_put(response);
      } else
        disconnect_chat("Codex stopped. Check sign-in or open Terminal.");
      return;
    }
    gsize scan = chat.rx->len, consumed = 0;
    g_string_append_len(chat.rx, buf, n);
    if (chat.rx->len > 2 * 1024 * 1024) {
      disconnect_chat("Response too large. Open Terminal.");
      return;
    }
    if (chat.task == CAPTURE || chat.task == TRANSCRIBE ||
        chat.task == SELF_CHECK || chat.task == MODEL_CATALOG)
      continue;
    // The prefix was already examined for a newline. Scan the new bytes
    // once, then retire all complete records in a single move.
    while (chat.rx && scan < chat.rx->len) {
      char *nl = memchr(chat.rx->str + scan, '\n', chat.rx->len - scan);
      if (!nl)
        break;
      scan = (gsize)(nl - chat.rx->str) + 1;
      *nl = 0;
      consume_line(chat.rx->str + consumed);
      consumed = scan;
    }
    if (chat.rx && consumed)
      g_string_erase(chat.rx, 0, consumed);
  }
  if (lost_input && chat.task)
    disconnect_chat(chat.task == TRANSCRIBE
                        ? "Transcription failed. Check login and network."
                        : "Service stopped.");
}
static void begin_chat(int task) {
  if ((task == CAPTURE || task == LIVE_VOICE) && mic_disabled) {
    message("Enable voice input in Privacy & Security.");
    return;
  }
  if (chat.task)
    return;
  if (offline) {
    message("Interactive requests require a running session.");
    return;
  }
  if ((task == LIVE_VOICE || task == CAPTURE) &&
      (locked || covered || page != CODEX || panel || session_lock())) {
    status_line("Open Codex on the unlocked iPad to use the microphone.");
    return;
  }
  if (needs_server(task)) {
    reap_helpers(ms());
    if (draining_server) {
      chat.task = task;
      chat.waiting_for_exit = true;
      chat.since = ms();
      chat.deadline = chat.since + 25000;
      status_line("Finishing the previous Codex request…");
      return;
    }
    bool saving = codex_media_busy();
    if (!service_fits(available_memory_kib(), saving)) {
      status_line(
          saving ? "Media is still saving. Try Codex again after it finishes."
                 : "Low memory. Close an unused app and try again.");
      return;
    }
  }
  chat.direct = direct_access;
#ifdef VELA_SU
  char *server[] = {VELA_SU, NULL};
#else
  if (task != CAPTURE) {
    codex_device_init();
    if (!codex_device.uid || !codex_device.gid) {
      status_line("Codex user unavailable. Check the installation.");
      return;
    }
  }
  char *server[] = {task == SELF_CHECK ? "/usr/local/bin/mini-check"
                                       : "/usr/local/libexec/mini-session",
                    task == SELF_CHECK      ? (chat.direct ? "--direct" : NULL)
                    : task == TRANSCRIBE    ? "dictate"
                    : task == MODEL_CATALOG ? "catalog"
                    : task == MODEL_LIST    ? "models"
                    : task == LIVE_VOICE && !*chat.thread ? "voice"
                                                          : "serve",
                    NULL};
#endif
  char *record[] = {VELA_MIC, "-q",     "-D", "plughw:iPadMiniMic,0",
                    "-f",     "S16_LE", "-r", "16000",
                    "-c",     "1",      "-d", "8",
                    "-t",     "wav",    NULL};
  bool capture = task == CAPTURE;
  bool read_only = capture || task == MODEL_CATALOG;
  if (!launch_helper(capture ? record : server, read_only ? NULL : &chat.in,
                     &chat.out, &chat.pid, !capture, capture)) {
    status_line("Cannot start the local service. Try again shortly.");
    return;
  }
  chat.temporary_voice = task == LIVE_VOICE && !*chat.thread;
  if (task == LIVE_VOICE || task == CAPTURE)
    explicit_bzero(chat.voice_note, sizeof chat.voice_note);
  chat.rx = g_string_new(NULL);
  chat.tx = g_string_new(NULL);
  chat.redraw = chat.last_paint = 0;
  chat.task = task;
  chat.since = ms();
  chat.memory_check = chat.since + 250;
  chat.deadline = chat.since + (task == CAPTURE      ? 15000
                                : task == ASK        ? 600000
                                : task == LIVE_VOICE ? 45000
                                                     : 60000);
  if (task == HISTORY && !chat.history_page)
    chat.repair_history = false;
  if (task == MODEL_CATALOG) {
    status_line("Reading saved models…");
    return;
  }
  if (task == SELF_CHECK) {
    // A local probe as codexmini. No account or chat data is passed to it.
    shell_check = 0;
    status_line("Checking workspace permissions…");
    return;
  }
  if (task == CAPTURE) {
    status_line("Recording for eight seconds…");
    return;
  }
  if (task == TRANSCRIBE) {
    g_string_append_len(chat.tx, chat.wav->str, chat.wav->len);
    clear_sound();
    status_line("Transcribing with OpenAI…");
    return;
  }
  status_line("Opening Codex…");
  server_hello();
}

// Called by the existing Wayland poll loop. No extra idle worker or
// SIGCHLD handler is needed. Check statuses before dispatching more audio.
static void codex_maintenance(int64_t now) {
  reap_helpers(now);
  voice_install_poll(now);
  clipboard_step(now);
  paste_step(now);
  if (chat.waiting_for_exit) {
    if (now >= chat.deadline) {
      disconnect_chat("Storage is busy. Try again after saving finishes.");
    } else if (chat.task == LIVE_VOICE &&
               (locked || covered || panel || page != CODEX || mic_disabled ||
                session_lock())) {
      interrupt_audio();
    } else if (!draining_server) {
      int task = chat.task;
      chat.waiting_for_exit = false;
      chat.task = IDLE;
      begin_chat(task);
    }
    return;
  }
  if (chat.task && chat.pid > 1 && now >= chat.memory_check) {
    chat.memory_check = now + (now - chat.since < 30000 ? 240 : 650);
    long kib = available_memory_kib();
    if (kib >= 0 && kib < 52 * 1024L) {
      chat.quit = true;
      if (chat.task == ASK && !*draft && !*chat.reply)
        safe_text(draft, sizeof draft, chat.question);
      disconnect_chat("Low memory. Close unused apps and try again.");
      return;
    }
  }
  if (chat.task != LIVE_VOICE && chat.task != CAPTURE)
    return;
  if (locked || covered || panel || page != CODEX || mic_disabled ||
      session_lock()) {
    interrupt_audio();
    return;
  }
  if (chat.task != LIVE_VOICE)
    return;
  if (voice_bridge) {
    VoiceBridge *r = voice_bridge;
    g_atomic_int_set(&r->blocked, device.key != NULL);
    int error = g_atomic_int_get(&r->error);
    if (error) {
      disconnect_chat(
          error == CALL_CAPTURE    ? "No microphone data. Check the microphone."
          : error == CALL_PLAYBACK ? "Speaker stopped responding."
          : error == CALL_LOCKED   ? "Voice ended."
          : error == CALL_LINK     ? "Audio connection stalled. Check Wi-Fi."
                                   : "Voice connection closed.");
      return;
    }
    bool talking = g_atomic_int_get(&r->speaking);
    bool recovering = g_atomic_int_get(&r->recovering);
    int level = voice.muted ? 0 : g_atomic_int_get(&r->level);
    bool repaint =
        voice.recovering != recovering || talking != !!voice.speaking_until;
    voice.recovering = recovering;
    voice.speaking_until = talking ? now + 200 : 0;
    if (talking)
      chat.deadline = now + 120000;
    if (repaint || (!reduce && (abs(voice.level - level) > 1 ||
                                (!level && voice.level)))) {
      voice.level = level;
      stream_paint(false);
    }
  }
  if (now >= chat.deadline) {
    disconnect_chat(
        voice.active ? "Voice timed out. Tap Start live voice to reconnect."
                     : "Voice could not connect. Try again or use dictation.");
    return;
  }
  if (voice.active && voice.speaking_until &&
      now >= voice.speaking_until + 180 &&
      (peer_enabled() || !voice.sound->len)) {
    voice.speaking_until = 0;
    dirty = true;
  }
  if (voice.active && !voice_bridge && !voice.muted && now >= voice.mic_due) {
    disconnect_chat("No microphone data. Check the microphone and try again.");
    return;
  }
  if (voice.active && voice.output_due && now >= voice.output_due)
    disconnect_chat("Speaker stopped responding. Try again.");
}
static int codex_poll_timeout(int timeout, int64_t now) {
  if (voice_installer)
    timeout = timeout < 0 ? 850 : MIN(timeout, 850);
  if (closing_count)
    timeout = timeout < 0 ? 120 : MIN(timeout, 120);
  if (paste_job.pid || copy_job.fd >= 0)
    timeout = timeout < 0 ? 32 : MIN(timeout, 32);
  if (!chat.task)
    return timeout;
  int64_t due = chat.deadline;
  if (voice_bridge)
    due = MIN(due, now + 80);
  if (chat.pid > 1 && chat.memory_check)
    due = MIN(due, chat.memory_check);
  if (voice.active && voice.speaking_until && !voice.sound->len)
    due = MIN(due, voice.speaking_until + 180);
  if (voice.active && !voice_bridge && !voice.muted)
    due = MIN(due, voice.mic_due);
  if (voice.active && voice.output_due)
    due = MIN(due, voice.output_due);
  int wait = (int)CLAMP(due - now, 1, 1000);
  return timeout < 0 ? wait : MIN(timeout, wait);
}
static void codex_shutdown(void) {
  clipboard_stop(false);
  paste_stop();
  interrupt_audio();
  if (chat.task) {
    chat.quit = true;
    disconnect_chat(NULL);
  }
  reap_helpers(INT64_MAX);
  if (codex_device.projects >= 0)
    close(codex_device.projects);
  codex_device.projects = -1;
}
