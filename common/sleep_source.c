#include <pebble_worker.h>

#include "persist_keys.h"
#include "sleep_source.h"

#if defined(SLEEPALARM_FAKE_SESSION)
// Emulator builds read one made-up session instead of Health. Its onset is
// kept in persist, so the app and the worker see the same session; the first
// reader picks it.
//   SLEEPALARM_FAKE_SESSION=1: asleep since the onset, the alarm due a minute
//   after the first read.
//   SLEEPALARM_FAKE_SESSION=2: a finished night of 7 h 10 min that ended
//   30 minutes before the first read.
#define FAKE_NIGHT_SEC (7 * SECONDS_PER_HOUR + 10 * SECONDS_PER_MINUTE)

static void prv_read_sessions(time_t now, SleepInputs *in) {
  if (!persist_exists(PERSIST_KEY_FAKE_ONSET)) {
#if SLEEPALARM_FAKE_SESSION == 2
    const time_t onset = now - 30 * SECONDS_PER_MINUTE - FAKE_NIGHT_SEC;
#else
    const time_t onset = now - in->sleep_minutes * SECONDS_PER_MINUTE + SECONDS_PER_MINUTE;
#endif
    persist_write_int(PERSIST_KEY_FAKE_ONSET, onset);
  }
  in->sessions[0].start = persist_read_int(PERSIST_KEY_FAKE_ONSET);
#if SLEEPALARM_FAKE_SESSION == 2
  in->sessions[0].end = in->sessions[0].start + FAKE_NIGHT_SEC;
#else
  in->sessions[0].end = now;
#endif
  in->count = 1;
}
#else
static bool prv_collect(HealthActivity activity, time_t start, time_t end, void *context) {
  SleepInputs *in = context;
  in->sessions[in->count].start = start;
  in->sessions[in->count].end = end;
  in->count++;
  return in->count < SLEEP_MAX_SESSIONS;
}

static void prv_read_sessions(time_t now, SleepInputs *in) {
  in->count = 0;
  health_service_activities_iterate(HealthActivitySleep, now - SLEEP_LOOKBACK_SEC, now,
                                    HealthIterationDirectionPast, prv_collect, in);
}
#endif

void sleep_inputs_read(time_t now, SleepInputs *in) {
  in->sleep_minutes = persist_exists(PERSIST_KEY_SLEEP_MINUTES)
                          ? persist_read_int(PERSIST_KEY_SLEEP_MINUTES)
                          : DEFAULT_SLEEP_MINUTES;
  in->alarm_on = !persist_read_bool(PERSIST_KEY_ALARM_OFF);
  in->settings_at = persist_read_int(PERSIST_KEY_SETTINGS_AT);
  in->fired_onset = persist_read_int(PERSIST_KEY_FIRED_ONSET);
  in->fired_end = persist_read_int(PERSIST_KEY_FIRED_END);
  prv_read_sessions(now, in);
}
