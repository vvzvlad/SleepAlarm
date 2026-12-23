#pragma once

// Alarm and status logic, free of Pebble headers: compiled into the app, the
// worker and the host tests.

#include <stdbool.h>
#include <time.h>

// Sessions closer than this belong to the same night: a night awakening does
// not restart the count.
#define SLEEP_MERGE_GAP_SEC (60 * 60)
// A block whose last session ended longer ago than this is over: you are
// awake, so no ring. The firmware ends a session after 11 minutes of movement
// and recomputes sleep every 15 minutes.
#define SLEEP_STALE_SEC (25 * 60)

typedef struct {
  time_t start;
  time_t end;
} SleepSession;

typedef struct {
  time_t onset;     // earliest start in the block
  time_t last_end;  // end of the newest session
  time_t slept;     // sum of the block's session lengths, seconds
} SleepBlock;

typedef enum {
  SLEEP_WAIT,
  SLEEP_RING,
  SLEEP_SKIP,
} SleepDecision;

typedef enum {
  SLEEP_STATUS_NONE,     // no sleep session
  SLEEP_STATUS_WAKE_AT,  // asleep, the alarm rings at wake_at
  SLEEP_STATUS_ASLEEP,   // asleep, the alarm is off
  SLEEP_STATUS_SLEPT,    // the block is over, it already rang, or a settings
                         // change came after its wake time
} SleepStatusKind;

typedef struct {
  SleepStatusKind kind;
  SleepBlock block;  // unset for SLEEP_STATUS_NONE
  time_t wake_at;    // set for SLEEP_STATUS_WAKE_AT
} SleepStatus;

// Builds the current block from sessions ordered newest first (by end time,
// as HealthIterationDirectionPast yields them). Returns false when count is 0.
bool sleep_current_block(const SleepSession *sessions, int count, SleepBlock *out);

// fired_onset..fired_end is the block that already rang (both 0 when nothing
// rang). SKIP means only "do not ring on this tick". With the alarm off it
// never rings. settings_at is the last time the hours or the switch were
// changed (0: never): a block whose wake time under the current settings is
// not later than that does not ring, since pressing buttons means you are up.
// Only the current settings count, so a value passed on the way to another
// one leaves no trace.
SleepDecision sleep_decide(const SleepBlock *block, time_t now, int sleep_minutes, bool alarm_on,
                           time_t settings_at, time_t fired_onset, time_t fired_end);

// Updates the fired range after a decision: only RING records the block
// (fired_onset = block->onset, fired_end = now). SKIP records nothing and is
// re-evaluated on the next tick, so a session registered late can still turn
// the block into RING. Returns true when the range changed and must be persisted.
bool sleep_record(SleepDecision decision, const SleepBlock *block, time_t now,
                  time_t *fired_onset, time_t *fired_end);

// What the app shows about sleep, from the same inputs as sleep_decide.
void sleep_status(const SleepSession *sessions, int count, time_t now, int sleep_minutes,
                  bool alarm_on, time_t settings_at, time_t fired_onset, time_t fired_end,
                  SleepStatus *out);
