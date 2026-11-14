#include "sleep_logic.h"

bool sleep_current_block(const SleepSession *sessions, int count, SleepBlock *out) {
  if (count <= 0) {
    return false;
  }
  out->onset = sessions[0].start;
  out->last_end = sessions[0].end;
  for (int i = 1; i < count; i++) {
    if (out->onset - sessions[i].end > SLEEP_MERGE_GAP_SEC) {
      break;
    }
    if (sessions[i].start < out->onset) {
      out->onset = sessions[i].start;
    }
  }
  return true;
}

bool sleep_block_handled(const SleepBlock *block, time_t fired_onset, time_t fired_end) {
  return block->onset <= fired_end && block->last_end >= fired_onset;
}

SleepDecision sleep_decide(const SleepBlock *block, time_t now, int sleep_minutes,
                           time_t fired_onset, time_t fired_end) {
  if (sleep_block_handled(block, fired_onset, fired_end)) {
    return SLEEP_WAIT;
  }
  if (now < block->onset + (time_t)sleep_minutes * 60) {
    return SLEEP_WAIT;
  }
  if (now - block->last_end <= SLEEP_STALE_SEC) {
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
