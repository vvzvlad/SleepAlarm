#pragma once

// What the app and the worker read from the watch: the sleep sessions (Health,
// or the emulator fake), the settings and the fired range. Compiled into both;
// free of Pebble headers so that the app and the worker include it next to
// their own pebble.h / pebble_worker.h.

#include "sleep_logic.h"

// Same size as the firmware's session cache (HEALTH_SERVICE_MAX_ACTIVITY_SESSIONS).
#define SLEEP_MAX_SESSIONS 16
// How far back sessions are looked up; the hours setting stays below it.
#define SLEEP_LOOKBACK_SEC (24 * 60 * 60)

typedef struct {
  SleepSession sessions[SLEEP_MAX_SESSIONS];  // newest first
  int count;
  int sleep_minutes;
  bool alarm_on;
  time_t settings_at;  // last change of the hours or the switch; 0 when never
  time_t fired_onset;  // the block that already rang; both 0 when nothing rang
  time_t fired_end;
} SleepInputs;

void sleep_inputs_read(time_t now, SleepInputs *in);
