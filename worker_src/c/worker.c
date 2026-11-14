#include <pebble_worker.h>

#include "persist_keys.h"
#include "sleep_logic.h"

// Same size as the firmware's session cache (HEALTH_SERVICE_MAX_ACTIVITY_SESSIONS).
#define MAX_SESSIONS 16

typedef struct {
  SleepSession sessions[MAX_SESSIONS];
  int count;
} Sessions;

#ifdef SLEEPALARM_FAKE_SESSION
// Emulator test build: one ongoing session that started N h - 1 min before the
// worker, so the alarm is due a minute after the worker starts.
static time_t s_fake_onset;
#endif

static int32_t prv_sleep_minutes(void) {
  return persist_exists(PERSIST_KEY_SLEEP_MINUTES) ? persist_read_int(PERSIST_KEY_SLEEP_MINUTES)
                                                   : DEFAULT_SLEEP_MINUTES;
}

#ifndef SLEEPALARM_FAKE_SESSION
static bool prv_collect(HealthActivity activity, time_t start, time_t end, void *context) {
  Sessions *s = context;
  s->sessions[s->count].start = start;
  s->sessions[s->count].end = end;
  s->count++;
  return s->count < MAX_SESSIONS;
}
#endif

static void prv_check(time_t now) {
  Sessions s = {.count = 0};
#ifdef SLEEPALARM_FAKE_SESSION
  s.sessions[0].start = s_fake_onset;
  s.sessions[0].end = now;
  s.count = 1;
#else
  health_service_activities_iterate(HealthActivitySleep, now - SECONDS_PER_DAY, now,
                                    HealthIterationDirectionPast, prv_collect, &s);
#endif

  const int32_t minutes = prv_sleep_minutes();
  time_t fired_onset = persist_read_int(PERSIST_KEY_FIRED_ONSET);
  time_t fired_end = persist_read_int(PERSIST_KEY_FIRED_END);
  time_t alarm_at = 0;
  SleepDecision decision = SLEEP_WAIT;
  SleepBlock block;
  if (sleep_current_block(s.sessions, s.count, &block)) {
    decision = sleep_decide(&block, now, minutes, fired_onset, fired_end);
    if (sleep_record(decision, &block, now, &fired_onset, &fired_end)) {
      persist_write_int(PERSIST_KEY_FIRED_ONSET, fired_onset);
      persist_write_int(PERSIST_KEY_FIRED_END, fired_end);
      APP_LOG(APP_LOG_LEVEL_INFO, "RING onset=%ld", (long)block.onset);
    }
    if (!sleep_block_handled(&block, fired_onset, fired_end)) {
      alarm_at = block.onset + minutes * SECONDS_PER_MINUTE;
    }
  }
  if (alarm_at != persist_read_int(PERSIST_KEY_ALARM_AT)) {
    persist_write_int(PERSIST_KEY_ALARM_AT, alarm_at);
  }
  if (decision == SLEEP_RING) {
    // The launch is ignored when the app is already open; the message reaches it then.
    worker_launch_app();
    app_worker_send_message(WORKER_MSG_RING, &(AppWorkerMessage){0});
  }
}

static void prv_tick(struct tm *tick_time, TimeUnits units_changed) {
  prv_check(time(NULL));
}

int main(void) {
#ifdef SLEEPALARM_FAKE_SESSION
  s_fake_onset = time(NULL) - prv_sleep_minutes() * SECONDS_PER_MINUTE + SECONDS_PER_MINUTE;
#endif
  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick);
  worker_event_loop();
}
