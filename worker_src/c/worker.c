#include <pebble_worker.h>

#include "persist_keys.h"
#include "sleep_logic.h"
#include "sleep_source.h"

static void prv_check(time_t now) {
  SleepInputs in;
  sleep_inputs_read(now, &in);
  SleepBlock block;
  if (!sleep_current_block(in.sessions, in.count, &block)) {
    return;
  }
  const SleepDecision decision = sleep_decide(&block, now, in.sleep_minutes, in.alarm_on,
                                              in.settings_at, in.fired_onset, in.fired_end);
  if (!sleep_record(decision, &block, now, &in.fired_onset, &in.fired_end)) {
    return;
  }
  persist_write_int(PERSIST_KEY_FIRED_ONSET, in.fired_onset);
  persist_write_int(PERSIST_KEY_FIRED_END, in.fired_end);
  APP_LOG(APP_LOG_LEVEL_INFO, "RING onset=%ld", (long)block.onset);
  // The launch is ignored when the app is already open; the message reaches it then.
  worker_launch_app();
  app_worker_send_message(WORKER_MSG_RING, &(AppWorkerMessage){0});
}

static void prv_tick(struct tm *tick_time, TimeUnits units_changed) {
  prv_check(time(NULL));
}

int main(void) {
  tick_timer_service_subscribe(MINUTE_UNIT, prv_tick);
  worker_event_loop();
}
