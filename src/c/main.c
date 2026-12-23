#include <pebble.h>

#include "persist_keys.h"
#include "sleep_format.h"
#include "sleep_logic.h"
#include "sleep_source.h"

// Ring length of the native alarm (alarm_popup.c, VIBE_DURATION).
#define RING_DURATION_MS (10 * 60 * 1000)

// Reveille, the default alarm vibe (resources/normal/snowy/vibes/reveille.json):
// strength-0 notes are off, other notes are on followed by their brake as off,
// adjacent off segments merged; strength is not reproduced. 15600 ms in total.
static const uint32_t s_reveille[] = {
  111, 129, 105, 135, 102, 18, 105, 15, 111, 129, 102, 138,
  105, 135, 102, 18, 105, 15, 111, 129, 102, 138, 105, 135,
  102, 18, 105, 15, 111, 129, 105, 135, 222, 258, 105, 135,
  111, 129, 105, 135, 102, 18, 105, 15, 111, 129, 102, 138,
  105, 135, 102, 18, 105, 15, 111, 129, 102, 138, 105, 135,
  102, 18, 105, 15, 111, 129, 111, 129, 465, 255, 102, 138,
  102, 138, 102, 138, 102, 138, 102, 138, 220, 260, 102, 138,
  102, 138, 102, 138, 105, 135, 102, 138, 105, 135, 462, 258,
  102, 138, 102, 138, 102, 138, 102, 138, 102, 138, 220, 260,
  102, 138, 102, 138, 105, 135, 102, 18, 105, 15, 111, 129,
  111, 129, 465, 495,
};
#define REVEILLE_REPEAT_DELAY_MS 1500

// After the ring is stopped, how long to wait for the phone to report that the
// webhook POST finished (the phone-side JS dies when the app exits).
#define DONE_FALLBACK_MS 30000
// Retry period for a WAKE that could not be delivered.
#define WAKE_RETRY_MS 2000

// The hours setting: 0.5 h steps, from 1 h (a sleep session shows up only after
// 60 minutes of sleep) to below the sessions' lookback.
#define MINUTES_STEP 30
#define MINUTES_MIN 60
#define MINUTES_MAX (SLEEP_LOOKBACK_SEC / SECONDS_PER_MINUTE - MINUTES_STEP)
// Up and Down repeat while held.
#define REPEAT_MS 150

#define COLOR_SECONDARY PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite)
#define COLOR_DIVIDER PBL_IF_COLOR_ELSE(GColorDarkGray, GColorWhite)
#define COLOR_BAR PBL_IF_COLOR_ELSE(GColorDarkGray, GColorWhite)
#define COLOR_PLAQUE PBL_IF_COLOR_ELSE(GColorDarkCandyAppleRed, GColorWhite)
#define COLOR_PLAQUE_TEXT PBL_IF_COLOR_ELSE(GColorWhite, GColorBlack)

// Every line is one line of text; the frame is tall enough for any font used.
#define TEXT_H 60

// A text line: its font and the y of its TextLayer frame. Lines are centred
// in the content frame, the part of the screen left of the action bar.
typedef struct {
  const char *font;
  int16_t y;
} Line;

typedef struct {
  int16_t x;
  int16_t w;
  Line status_top;     // emery: the main line; others: the small label
  Line status_bottom;  // emery: the secondary line; others: the bold figure
  int16_t divider_y;
  int16_t divider_x0;  // also the "Alarm off" plaque's left and right edges
  int16_t divider_x1;
  Line alarm;
  int16_t plaque_top;  // "Alarm off" plaque rows, from alarm.y
  int16_t plaque_h;
  Line hours;
  Line after;
  Line ring_time;
  Line ring_text;
  GPoint back_cross;  // ring screen: top left of the cross at the Back button
} Layout;

#if defined(PBL_PLATFORM_EMERY)
// The status as a main line over a secondary line; the other platforms stack
// a small label over a bold figure.
#define STATUS_TWO_LINE
static const Layout s_layout = {
    .x = 0, .w = 166,
    .status_top = {FONT_KEY_GOTHIC_28_BOLD, 22},
    .status_bottom = {FONT_KEY_GOTHIC_24, 54},
    .divider_y = 100, .divider_x0 = 10, .divider_x1 = 156,
    .alarm = {FONT_KEY_GOTHIC_24_BOLD, 104}, .plaque_top = 7, .plaque_h = 21,
    .hours = {FONT_KEY_BITHAM_42_BOLD, 130},
    .after = {FONT_KEY_GOTHIC_18, 176},
    .ring_time = {FONT_KEY_LECO_42_NUMBERS, 64},
    .ring_text = {FONT_KEY_GOTHIC_28_BOLD, 116},
    .back_cross = {3, 49},
};
#elif defined(PBL_PLATFORM_GABBRO)
static const Layout s_layout = {
    .x = 4, .w = 216,
    .status_top = {FONT_KEY_GOTHIC_24, 24},
    .status_bottom = {FONT_KEY_GOTHIC_28_BOLD, 48},
    .divider_y = 96, .divider_x0 = 52, .divider_x1 = 172,
    .alarm = {FONT_KEY_GOTHIC_24_BOLD, 100}, .plaque_top = 7, .plaque_h = 21,
    .hours = {FONT_KEY_BITHAM_42_BOLD, 124},
    .after = {FONT_KEY_GOTHIC_18, 170},
    .ring_time = {FONT_KEY_LECO_42_NUMBERS, 82},
    .ring_text = {FONT_KEY_GOTHIC_28_BOLD, 134},
    .back_cross = {15, 84},
};
#elif defined(PBL_PLATFORM_CHALK)
static const Layout s_layout = {
    .x = 4, .w = 136,
    .status_top = {FONT_KEY_GOTHIC_14, 22},
    .status_bottom = {FONT_KEY_GOTHIC_24_BOLD, 34},
    .divider_y = 72, .divider_x0 = 36, .divider_x1 = 108,
    .alarm = {FONT_KEY_GOTHIC_18_BOLD, 74}, .plaque_top = 4, .plaque_h = 18,
    .hours = {FONT_KEY_GOTHIC_28_BOLD, 92},
    .after = {FONT_KEY_GOTHIC_14, 128},
    .ring_time = {FONT_KEY_LECO_32_BOLD_NUMBERS, 68},
    .ring_text = {FONT_KEY_GOTHIC_24_BOLD, 106},
    .back_cross = {13, 57},
};
#else  // basalt, diorite, flint
static const Layout s_layout = {
    .x = 0, .w = 114,
    .status_top = {FONT_KEY_GOTHIC_18, 4},
    .status_bottom = {FONT_KEY_GOTHIC_24_BOLD, 20},
    .divider_y = 58, .divider_x0 = 6, .divider_x1 = 108,
    .alarm = {FONT_KEY_GOTHIC_18_BOLD, 62}, .plaque_top = 4, .plaque_h = 18,
    .hours = {FONT_KEY_GOTHIC_28_BOLD, 80},
    .after = {FONT_KEY_GOTHIC_14, 118},
    .ring_time = {FONT_KEY_LECO_32_BOLD_NUMBERS, 44},
    .ring_text = {FONT_KEY_GOTHIC_24_BOLD, 86},
    .back_cross = {3, 28},
};
#endif

static Window *s_window;
static Layer *s_canvas;  // divider and plaque, or the Back cross; under the text
static ActionBarLayer *s_action_bar;
static TextLayer *s_texts[5];  // every text layer of the window, for unload
static int s_text_count;
static TextLayer *s_status_top;
static TextLayer *s_status_bottom;
static TextLayer *s_alarm_layer;
static TextLayer *s_hours_layer;
static TextLayer *s_time_layer;
static char s_status_top_text[32];
static char s_status_bottom_text[32];
static char s_hours_text[8];
static char s_time_text[8];

static GBitmap *s_icon_plus;
static GBitmap *s_icon_plus_off;
static GBitmap *s_icon_minus;
static GBitmap *s_icon_minus_off;
static GBitmap *s_icon_switch_on;
static GBitmap *s_icon_switch_off;
static GBitmap *s_icon_cross;

// The settings as last shown.
static int s_minutes;
static bool s_alarm_on;

static bool s_ringing;
static bool s_js_ready;
static bool s_wake_sent;
static bool s_wake_in_flight;
static bool s_stopped;
static bool s_done;
static AppTimer *s_vibe_timer;
static AppTimer *s_done_timer;
static AppTimer *s_wake_timer;
static uint32_t s_vibe_interval_ms;
static int s_vibe_count;
static int s_vibe_max;

// The watch's clock style: "07:40" or "7:40 AM"; am_pm false drops "AM"
// (the ring screen's font has digits only).
static void prv_format_time(char *buf, size_t size, time_t t, bool am_pm) {
  const struct tm *tm = localtime(&t);
  if (clock_is_24h_style()) {
    strftime(buf, size, "%H:%M", tm);
    return;
  }
  strftime(buf, size, am_pm ? "%I:%M %p" : "%I:%M", tm);
  if (buf[0] == '0') {
    memmove(buf, buf + 1, strlen(buf));
  }
}

static void prv_place(TextLayer *layer, const char *font, int16_t y, GColor color) {
  Layer *base = text_layer_get_layer(layer);
  GRect frame = layer_get_frame(base);
  frame.origin.y = y;
  layer_set_frame(base, frame);
  text_layer_set_font(layer, fonts_get_system_font(font));
  text_layer_set_text_color(layer, color);
}

#if defined(STATUS_TWO_LINE)
static void prv_show_status(const SleepStatus *st) {
  char a[16];
  char b[12];
  switch (st->kind) {
    case SLEEP_STATUS_NONE:
      snprintf(s_status_top_text, sizeof(s_status_top_text), "Waiting for sleep");
      s_status_bottom_text[0] = '\0';
      break;
    case SLEEP_STATUS_WAKE_AT:
      prv_format_time(a, sizeof(a), st->wake_at, true);
      prv_format_time(b, sizeof(b), st->block.onset, true);
      snprintf(s_status_top_text, sizeof(s_status_top_text), "Wake at %s", a);
      snprintf(s_status_bottom_text, sizeof(s_status_bottom_text), "asleep since %s", b);
      break;
    case SLEEP_STATUS_ASLEEP:
      prv_format_time(b, sizeof(b), st->block.onset, true);
      snprintf(s_status_top_text, sizeof(s_status_top_text), "Asleep");
      snprintf(s_status_bottom_text, sizeof(s_status_bottom_text), "since %s", b);
      break;
    case SLEEP_STATUS_SLEPT:
      sleep_format_duration(a, sizeof(a), st->block.slept);
      snprintf(s_status_top_text, sizeof(s_status_top_text), "Slept %s", a);
      prv_format_time(a, sizeof(a), st->block.onset, true);
      prv_format_time(b, sizeof(b), st->block.last_end, true);
      snprintf(s_status_bottom_text, sizeof(s_status_bottom_text), "%s \u2013 %s", a, b);
      break;
  }
  // The 12-hour clock can make the main line too wide for its font.
  const GSize size = graphics_text_layout_get_content_size(
      s_status_top_text, fonts_get_system_font(s_layout.status_top.font), GRect(0, 0, 1000, TEXT_H),
      GTextOverflowModeWordWrap, GTextAlignmentLeft);
  if (size.w > s_layout.w - 8) {
    prv_place(s_status_top, FONT_KEY_GOTHIC_24_BOLD, s_layout.status_top.y + 3, GColorWhite);
  } else {
    prv_place(s_status_top, s_layout.status_top.font, s_layout.status_top.y, GColorWhite);
  }
}
#else
static void prv_show_status(const SleepStatus *st) {
  prv_place(s_status_top, s_layout.status_top.font, s_layout.status_top.y, COLOR_SECONDARY);
  switch (st->kind) {
    case SLEEP_STATUS_NONE:
      // Both words in the figure font, on the label row and the figure row.
      snprintf(s_status_top_text, sizeof(s_status_top_text), "Waiting");
      snprintf(s_status_bottom_text, sizeof(s_status_bottom_text), "for sleep");
      prv_place(s_status_top, s_layout.status_bottom.font, s_layout.status_top.y - 4, GColorWhite);
      break;
    case SLEEP_STATUS_WAKE_AT:
      snprintf(s_status_top_text, sizeof(s_status_top_text), "Wake at");
      prv_format_time(s_status_bottom_text, sizeof(s_status_bottom_text), st->wake_at, true);
      break;
    case SLEEP_STATUS_ASLEEP:
      snprintf(s_status_top_text, sizeof(s_status_top_text), "Asleep since");
      prv_format_time(s_status_bottom_text, sizeof(s_status_bottom_text), st->block.onset, true);
      break;
    case SLEEP_STATUS_SLEPT:
      snprintf(s_status_top_text, sizeof(s_status_top_text), "Slept");
      sleep_format_duration(s_status_bottom_text, sizeof(s_status_bottom_text), st->block.slept);
      break;
  }
}
#endif

static void prv_refresh(void) {
  const time_t now = time(NULL);
  SleepInputs in;
  sleep_inputs_read(now, &in);
  SleepStatus status;
  sleep_status(in.sessions, in.count, now, in.sleep_minutes, in.alarm_on, in.settings_at,
               in.fired_onset, in.fired_end, &status);
  s_minutes = in.sleep_minutes;
  s_alarm_on = in.alarm_on;

  prv_show_status(&status);
  text_layer_set_text(s_status_top, s_status_top_text);
  text_layer_set_text(s_status_bottom, s_status_bottom_text);
  text_layer_set_text(s_alarm_layer, s_alarm_on ? "Alarm on" : "Alarm off");
  text_layer_set_text_color(s_alarm_layer, s_alarm_on ? GColorWhite : COLOR_PLAQUE_TEXT);
  sleep_format_hours(s_hours_text, sizeof(s_hours_text), s_minutes);
  text_layer_set_text(s_hours_layer, s_hours_text);
  action_bar_layer_set_icon(s_action_bar, BUTTON_ID_UP,
                            s_minutes < MINUTES_MAX ? s_icon_plus : s_icon_plus_off);
  action_bar_layer_set_icon(s_action_bar, BUTTON_ID_SELECT,
                            s_alarm_on ? s_icon_switch_on : s_icon_switch_off);
  action_bar_layer_set_icon(s_action_bar, BUTTON_ID_DOWN,
                            s_minutes > MINUTES_MIN ? s_icon_minus : s_icon_minus_off);
  layer_mark_dirty(s_canvas);
}

static void prv_update_clock(void) {
  prv_format_time(s_time_text, sizeof(s_time_text), time(NULL), false);
  text_layer_set_text(s_time_layer, s_time_text);
}

static void prv_tick(struct tm *tick_time, TimeUnits units_changed) {
  // The window is unloaded (exiting, or being rebuilt as the ring screen).
  if (!s_canvas) {
    return;
  }
  if (s_ringing) {
    prv_update_clock();
  } else {
    prv_refresh();
  }
}

// Records when a setting changes: sleep_decide does not ring a block whose
// wake time is not later than that. Written before the setting itself, so the
// worker never reads the new setting with the old time.
static void prv_write_settings_at(void) {
  persist_write_int(PERSIST_KEY_SETTINGS_AT, time(NULL));
}

static void prv_change_minutes(int delta) {
  const int minutes = s_minutes + delta;
  if (minutes < MINUTES_MIN || minutes > MINUTES_MAX) {
    return;
  }
  prv_write_settings_at();
  persist_write_int(PERSIST_KEY_SLEEP_MINUTES, minutes);
  prv_refresh();
}

static void prv_up_click(ClickRecognizerRef recognizer, void *context) {
  prv_change_minutes(MINUTES_STEP);
}

static void prv_down_click(ClickRecognizerRef recognizer, void *context) {
  prv_change_minutes(-MINUTES_STEP);
}

static void prv_select_click(ClickRecognizerRef recognizer, void *context) {
  prv_write_settings_at();
  persist_write_bool(PERSIST_KEY_ALARM_OFF, s_alarm_on);
  prv_refresh();
}

static void prv_main_click_config(void *context) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, REPEAT_MS, prv_up_click);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, REPEAT_MS, prv_down_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_select_click);
}

static void prv_exit(void) {
  if (s_done_timer) {
    app_timer_cancel(s_done_timer);
    s_done_timer = NULL;
  }
  window_stack_pop_all(false);
}

static void prv_done_timeout(void *data) {
  s_done_timer = NULL;
  prv_exit();
}

// Stops the vibration; the app exits once the phone has finished the webhook
// POST, right away when the phone is not connected, or after DONE_FALLBACK_MS.
static void prv_stop(void) {
  if (s_stopped) {
    return;
  }
  s_stopped = true;
  if (s_vibe_timer) {
    app_timer_cancel(s_vibe_timer);
    s_vibe_timer = NULL;
  }
  vibes_cancel();
  APP_LOG(APP_LOG_LEVEL_INFO, "ring stopped after %d/%d, done=%d", s_vibe_count, s_vibe_max,
          s_done);
  if (s_done || !connection_service_peek_pebble_app_connection()) {
    prv_exit();
  } else {
    s_done_timer = app_timer_register(DONE_FALLBACK_MS, prv_done_timeout, NULL);
  }
}

static void prv_vibe(void *data) {
  s_vibe_timer = NULL;
  if (s_vibe_count == s_vibe_max) {
    prv_stop();
    return;
  }
  s_vibe_count++;
  vibes_cancel();
  vibes_enqueue_custom_pattern((VibePattern){
      .durations = s_reveille,
      .num_segments = ARRAY_LENGTH(s_reveille),
  });
  s_vibe_timer = app_timer_register(s_vibe_interval_ms, prv_vibe, NULL);
}

static void prv_send_wake(void);

static void prv_wake_retry(void *data) {
  s_wake_timer = NULL;
  prv_send_wake();
}

static void prv_schedule_wake_retry(void) {
  if (!s_wake_timer) {
    s_wake_timer = app_timer_register(WAKE_RETRY_MS, prv_wake_retry, NULL);
  }
}

// Asks the phone to POST the webhook once both the ring and the phone-side JS
// are up. Delivery is confirmed only by prv_outbox_sent; until then it retries.
static void prv_send_wake(void) {
  if (!s_ringing || !s_js_ready || s_wake_sent || s_wake_in_flight) {
    return;
  }
  DictionaryIterator *out;
  if (app_message_outbox_begin(&out) == APP_MSG_OK) {
    dict_write_uint8(out, MESSAGE_KEY_wake, 1);
    s_wake_in_flight = app_message_outbox_send() == APP_MSG_OK;
  }
  if (!s_wake_in_flight) {
    prv_schedule_wake_retry();
  }
}

// WAKE is the only message the watch sends, so these handlers are about it.
static void prv_outbox_sent(DictionaryIterator *iter, void *context) {
  s_wake_in_flight = false;
  s_wake_sent = true;
  APP_LOG(APP_LOG_LEVEL_INFO, "WAKE delivered");
}

static void prv_outbox_failed(DictionaryIterator *iter, AppMessageResult reason, void *context) {
  s_wake_in_flight = false;
  s_wake_sent = false;
  APP_LOG(APP_LOG_LEVEL_WARNING, "WAKE failed: %d", (int)reason);
  prv_schedule_wake_retry();
}

static void prv_start_ring(void) {
  uint32_t duration_ms = 0;
  for (size_t i = 0; i < ARRAY_LENGTH(s_reveille); i++) {
    duration_ms += s_reveille[i];
  }
  s_vibe_interval_ms = duration_ms + REVEILLE_REPEAT_DELAY_MS;
  s_vibe_max = (RING_DURATION_MS + s_vibe_interval_ms - 1) / s_vibe_interval_ms;
  APP_LOG(APP_LOG_LEVEL_INFO, "ring: %d x %lu ms", s_vibe_max, (unsigned long)s_vibe_interval_ms);
  prv_vibe(NULL);
  prv_send_wake();
}

static void prv_stop_click(ClickRecognizerRef recognizer, void *context) {
  prv_stop();
}

static void prv_ring_click_config(void *context) {
  window_single_click_subscribe(BUTTON_ID_BACK, prv_stop_click);
  window_single_click_subscribe(BUTTON_ID_UP, prv_stop_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, prv_stop_click);
  window_single_click_subscribe(BUTTON_ID_DOWN, prv_stop_click);
}

static void prv_inbox(DictionaryIterator *iter, void *context) {
  if (dict_find(iter, MESSAGE_KEY_ready)) {
    s_js_ready = true;
    prv_send_wake();
  }
  if (dict_find(iter, MESSAGE_KEY_done)) {
    s_done = true;
    if (s_stopped) {
      prv_exit();
    }
  }
}

// The worker rings through this message as well, because launching an app
// that is already open is ignored: turn the open window into the ring screen.
static void prv_worker_message(uint16_t type, AppWorkerMessage *data) {
  if (type != WORKER_MSG_RING || s_ringing) {
    return;
  }
  s_ringing = true;
  window_stack_remove(s_window, false);
  window_stack_push(s_window, false);
  prv_start_ring();
}

static void prv_draw(Layer *layer, GContext *ctx) {
  if (s_ringing) {
    // A 10x10 cross of 2-px diagonals: each is a 1-px diagonal with a shorter
    // one on both sides (a stroke width of 2 draws them thicker).
    const int16_t x = s_layout.back_cross.x;
    const int16_t y = s_layout.back_cross.y;
    graphics_context_set_antialiased(ctx, false);
    graphics_context_set_stroke_color(ctx, COLOR_SECONDARY);
    graphics_draw_line(ctx, GPoint(x, y), GPoint(x + 9, y + 9));
    graphics_draw_line(ctx, GPoint(x + 1, y), GPoint(x + 9, y + 8));
    graphics_draw_line(ctx, GPoint(x, y + 1), GPoint(x + 8, y + 9));
    graphics_draw_line(ctx, GPoint(x + 9, y), GPoint(x, y + 9));
    graphics_draw_line(ctx, GPoint(x + 8, y), GPoint(x, y + 8));
    graphics_draw_line(ctx, GPoint(x + 9, y + 1), GPoint(x + 1, y + 9));
    return;
  }
  graphics_context_set_stroke_color(ctx, COLOR_DIVIDER);
  graphics_draw_line(ctx, GPoint(s_layout.divider_x0, s_layout.divider_y),
                     GPoint(s_layout.divider_x1, s_layout.divider_y));
  if (!s_alarm_on) {
    graphics_context_set_fill_color(ctx, COLOR_PLAQUE);
    graphics_fill_rect(ctx,
                       GRect(s_layout.divider_x0, s_layout.alarm.y + s_layout.plaque_top,
                             s_layout.divider_x1 - s_layout.divider_x0 + 1, s_layout.plaque_h),
                       0, GCornerNone);
  }
}

static TextLayer *prv_text_layer(Layer *root, Line line, GColor color) {
  TextLayer *layer = text_layer_create(GRect(s_layout.x, line.y, s_layout.w, TEXT_H));
  text_layer_set_font(layer, fonts_get_system_font(line.font));
  text_layer_set_text_color(layer, color);
  text_layer_set_background_color(layer, GColorClear);
  text_layer_set_text_alignment(layer, GTextAlignmentCenter);
  layer_add_child(root, text_layer_get_layer(layer));
  s_texts[s_text_count++] = layer;
  return layer;
}

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, prv_draw);
  layer_add_child(root, s_canvas);
  s_action_bar = action_bar_layer_create();
  action_bar_layer_set_background_color(s_action_bar, COLOR_BAR);
  if (s_ringing) {
    s_time_layer = prv_text_layer(root, s_layout.ring_time, GColorWhite);
    text_layer_set_text(prv_text_layer(root, s_layout.ring_text, GColorWhite), "Wake up");
    action_bar_layer_set_icon(s_action_bar, BUTTON_ID_UP, s_icon_cross);
    action_bar_layer_set_icon(s_action_bar, BUTTON_ID_SELECT, s_icon_cross);
    action_bar_layer_set_icon(s_action_bar, BUTTON_ID_DOWN, s_icon_cross);
    action_bar_layer_set_click_config_provider(s_action_bar, prv_ring_click_config);
    prv_update_clock();
  } else {
    // prv_show_status sets the top line's font, row and colour.
    s_status_top = prv_text_layer(root, s_layout.status_top, GColorWhite);
#if defined(STATUS_TWO_LINE)
    s_status_bottom = prv_text_layer(root, s_layout.status_bottom, COLOR_SECONDARY);
#else
    s_status_bottom = prv_text_layer(root, s_layout.status_bottom, GColorWhite);
#endif
    s_alarm_layer = prv_text_layer(root, s_layout.alarm, GColorWhite);
    s_hours_layer = prv_text_layer(root, s_layout.hours, GColorWhite);
    text_layer_set_text(prv_text_layer(root, s_layout.after, COLOR_SECONDARY),
                        "after you fall asleep");
    action_bar_layer_set_click_config_provider(s_action_bar, prv_main_click_config);
  }
  action_bar_layer_add_to_window(s_action_bar, window);
  if (!s_ringing) {
    prv_refresh();
  }
}

static void prv_window_unload(Window *window) {
  for (int i = 0; i < s_text_count; i++) {
    text_layer_destroy(s_texts[i]);
  }
  s_text_count = 0;
  action_bar_layer_destroy(s_action_bar);
  layer_destroy(s_canvas);
  s_canvas = NULL;
}

static void prv_init(void) {
  s_ringing = launch_reason() == APP_LAUNCH_WORKER;
  s_icon_plus = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ACTION_PLUS);
  s_icon_plus_off = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ACTION_PLUS_OFF);
  s_icon_minus = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ACTION_MINUS);
  s_icon_minus_off = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ACTION_MINUS_OFF);
  s_icon_switch_on = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ACTION_SWITCH_ON);
  s_icon_switch_off = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ACTION_SWITCH_OFF);
  s_icon_cross = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_ACTION_CROSS);

  app_message_register_inbox_received(prv_inbox);
  app_message_register_outbox_sent(prv_outbox_sent);
  app_message_register_outbox_failed(prv_outbox_failed);
  app_message_open(64, 64);
  app_worker_message_subscribe(prv_worker_message);

  s_window = window_create();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers){
                                           .load = prv_window_load,
                                           .unload = prv_window_unload,
                                       });
  window_stack_push(s_window, true);
  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick);

  if (s_ringing) {
    prv_start_ring();
  } else if (!app_worker_is_running()) {
    app_worker_launch();
  }
}

static void prv_deinit(void) {
  tick_timer_service_unsubscribe();
  window_destroy(s_window);
  gbitmap_destroy(s_icon_plus);
  gbitmap_destroy(s_icon_plus_off);
  gbitmap_destroy(s_icon_minus);
  gbitmap_destroy(s_icon_minus_off);
  gbitmap_destroy(s_icon_switch_on);
  gbitmap_destroy(s_icon_switch_off);
  gbitmap_destroy(s_icon_cross);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
