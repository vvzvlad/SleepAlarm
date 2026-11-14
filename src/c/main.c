#include <pebble.h>

#include "persist_keys.h"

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

static Window *s_window;
static TextLayer *s_top_layer;
static TextLayer *s_bottom_layer;
static GFont s_font_20;
static GFont s_font_28;
static char s_top_text[48];
static char s_bottom_text[48];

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

static int32_t prv_sleep_minutes(void) {
  return persist_exists(PERSIST_KEY_SLEEP_MINUTES) ? persist_read_int(PERSIST_KEY_SLEEP_MINUTES)
                                                   : DEFAULT_SLEEP_MINUTES;
}

static void prv_update_status(void) {
  // The window is unloaded (exiting, or being rebuilt as the ring screen).
  if (!s_top_layer) {
    return;
  }
  const int32_t minutes = prv_sleep_minutes();
  if (minutes % 60) {
    snprintf(s_top_text, sizeof(s_top_text), "%d,%d ч после засыпания", (int)(minutes / 60),
             (int)(minutes % 60 * 10 / 60));
  } else {
    snprintf(s_top_text, sizeof(s_top_text), "%d ч после засыпания", (int)(minutes / 60));
  }
  const time_t alarm_at = persist_read_int(PERSIST_KEY_ALARM_AT);
  if (alarm_at > time(NULL)) {
    char hhmm[8];
    strftime(hhmm, sizeof(hhmm), "%H:%M", localtime(&alarm_at));
    snprintf(s_bottom_text, sizeof(s_bottom_text), "разбужу в %s", hhmm);
  } else {
    snprintf(s_bottom_text, sizeof(s_bottom_text), "жду сна");
  }
  text_layer_set_text(s_top_layer, s_top_text);
  text_layer_set_text(s_bottom_layer, s_bottom_text);
}

static void prv_update_clock(void) {
  const time_t now = time(NULL);
  strftime(s_top_text, sizeof(s_top_text), "%H:%M", localtime(&now));
  text_layer_set_text(s_top_layer, s_top_text);
}

static void prv_tick(struct tm *tick_time, TimeUnits units_changed) {
  // The window is unloaded (exiting, or being rebuilt as the ring screen).
  if (!s_top_layer) {
    return;
  }
  if (s_ringing) {
    prv_update_clock();
  } else {
    prv_update_status();
  }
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
  Tuple *minutes = dict_find(iter, MESSAGE_KEY_sleep_minutes);
  if (minutes && minutes->value->int32 > 0) {
    persist_write_int(PERSIST_KEY_SLEEP_MINUTES, minutes->value->int32);
    if (!s_ringing) {
      prv_update_status();
    }
  }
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
  window_set_click_config_provider(s_window, prv_ring_click_config);
  window_stack_push(s_window, false);
  prv_start_ring();
}

static TextLayer *prv_text_layer(Layer *root, GRect frame, GFont font, GColor fg, GColor bg) {
  TextLayer *layer = text_layer_create(frame);
  text_layer_set_font(layer, font);
  text_layer_set_text_color(layer, fg);
  text_layer_set_background_color(layer, bg);
  text_layer_set_text_alignment(layer, GTextAlignmentCenter);
  layer_add_child(root, text_layer_get_layer(layer));
  return layer;
}

static void prv_window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  const GRect bounds = layer_get_bounds(root);
  if (s_ringing) {
    window_set_background_color(window, GColorBlack);
    s_top_layer = prv_text_layer(root, GRect(0, 56, bounds.size.w, 50),
                                 fonts_get_system_font(FONT_KEY_BITHAM_42_BOLD), GColorWhite,
                                 GColorClear);
    s_bottom_layer = prv_text_layer(root, GRect(0, 116, bounds.size.w, 40), s_font_28,
                                    GColorWhite, GColorClear);
    text_layer_set_text(s_bottom_layer, "Подъём");
    prv_update_clock();
  } else {
    s_top_layer = prv_text_layer(root, GRect(8, 50, bounds.size.w - 16, 56), s_font_20,
                                 GColorBlack, GColorClear);
    s_bottom_layer = prv_text_layer(root, GRect(8, 122, bounds.size.w - 16, 56), s_font_20,
                                    GColorBlack, GColorClear);
    prv_update_status();
  }
}

static void prv_window_unload(Window *window) {
  text_layer_destroy(s_top_layer);
  text_layer_destroy(s_bottom_layer);
  s_top_layer = NULL;
  s_bottom_layer = NULL;
}

static void prv_init(void) {
  s_ringing = launch_reason() == APP_LAUNCH_WORKER;
  s_font_20 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TEXT_20));
  s_font_28 = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TEXT_28));

  app_message_register_inbox_received(prv_inbox);
  app_message_register_outbox_sent(prv_outbox_sent);
  app_message_register_outbox_failed(prv_outbox_failed);
  app_message_open(64, 64);
  app_worker_message_subscribe(prv_worker_message);

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers){
                                           .load = prv_window_load,
                                           .unload = prv_window_unload,
                                       });
  if (s_ringing) {
    window_set_click_config_provider(s_window, prv_ring_click_config);
  }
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
  fonts_unload_custom_font(s_font_20);
  fonts_unload_custom_font(s_font_28);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
