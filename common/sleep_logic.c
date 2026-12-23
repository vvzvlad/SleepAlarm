#include "sleep_logic.h"

bool sleep_current_block(const SleepSession *sessions, int count, SleepBlock *out) {
  if (count <= 0) {
    return false;
  }
  out->onset = sessions[0].start;
  out->last_end = sessions[0].end;
  out->slept = sessions[0].end - sessions[0].start;
  for (int i = 1; i < count; i++) {
    if (out->onset - sessions[i].end > SLEEP_MERGE_GAP_SEC) {
      break;
    }
    if (sessions[i].start < out->onset) {
      out->onset = sessions[i].start;
    }
    out->slept += sessions[i].end - sessions[i].start;
  }
  return true;
}

// True when the block overlaps the one that already rang. Overlap rather than
// equality: the firmware may move a session's start when it recomputes sleep.
static bool prv_handled(const SleepBlock *block, time_t fired_onset, time_t fired_end) {
  return block->onset <= fired_end && block->last_end >= fired_onset;
}

static bool prv_asleep(const SleepBlock *block, time_t now) {
  return now - block->last_end <= SLEEP_STALE_SEC;
}

static time_t prv_wake_at(const SleepBlock *block, int sleep_minutes) {
  return block->onset + (time_t)sleep_minutes * 60;
}

// The wake time was already past when the settings were last changed.
static bool prv_closed_by_settings(const SleepBlock *block, int sleep_minutes,
                                   time_t settings_at) {
  return prv_wake_at(block, sleep_minutes) <= settings_at;
}

SleepDecision sleep_decide(const SleepBlock *block, time_t now, int sleep_minutes, bool alarm_on,
                           time_t settings_at, time_t fired_onset, time_t fired_end) {
  if (!alarm_on || prv_handled(block, fired_onset, fired_end)) {
    return SLEEP_WAIT;
  }
  if (now < prv_wake_at(block, sleep_minutes)) {
    return SLEEP_WAIT;
  }
  if (prv_asleep(block, now) && !prv_closed_by_settings(block, sleep_minutes, settings_at)) {
    return SLEEP_RING;
  }
  return SLEEP_SKIP;
}

bool sleep_record(SleepDecision decision, const SleepBlock *block, time_t now,
                  time_t *fired_onset, time_t *fired_end) {
  if (decision != SLEEP_RING) {
    return false;
  }
  *fired_onset = block->onset;
  *fired_end = now;
  return true;
}

void sleep_status(const SleepSession *sessions, int count, time_t now, int sleep_minutes,
                  bool alarm_on, time_t settings_at, time_t fired_onset, time_t fired_end,
                  SleepStatus *out) {
  if (!sleep_current_block(sessions, count, &out->block)) {
    out->kind = SLEEP_STATUS_NONE;
  } else if (prv_handled(&out->block, fired_onset, fired_end) || !prv_asleep(&out->block, now)) {
    out->kind = SLEEP_STATUS_SLEPT;
  } else if (alarm_on && prv_closed_by_settings(&out->block, sleep_minutes, settings_at)) {
    out->kind = SLEEP_STATUS_SLEPT;
  } else if (alarm_on) {
    out->kind = SLEEP_STATUS_WAKE_AT;
    out->wake_at = prv_wake_at(&out->block, sleep_minutes);
  } else {
    out->kind = SLEEP_STATUS_ASLEEP;
  }
}
