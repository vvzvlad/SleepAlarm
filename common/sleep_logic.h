#pragma once

// Alarm decision logic, free of Pebble headers: compiled into the worker and
// into the host tests.

#include <stdbool.h>
#include <time.h>

// Sessions closer than this belong to the same night: a night awakening does
// not restart the count.
#define SLEEP_MERGE_GAP_SEC (60 * 60)
// A block whose last session ended longer ago than this is over: no ring.
#define SLEEP_STALE_SEC (90 * 60)

typedef struct {
  time_t start;
  time_t end;
} SleepSession;

typedef struct {
  time_t onset;     // earliest start in the block
  time_t last_end;  // end of the newest session
} SleepBlock;

typedef enum {
  SLEEP_WAIT,
  SLEEP_RING,
  SLEEP_SKIP,
} SleepDecision;

// Builds the current block from sessions ordered newest first (by end time,
// as HealthIterationDirectionPast yields them). Returns false when count is 0.
bool sleep_current_block(const SleepSession *sessions, int count, SleepBlock *out);

// True when the block overlaps the one that already rang (fired_onset..
// fired_end; both 0 when nothing rang). Overlap rather than equality: the
// firmware may move a session's start when it recomputes sleep.
bool sleep_block_handled(const SleepBlock *block, time_t fired_onset, time_t fired_end);

// SKIP means only "do not ring on this tick".
SleepDecision sleep_decide(const SleepBlock *block, time_t now, int sleep_minutes,
                           time_t fired_onset, time_t fired_end);

// Updates the fired range after a decision: only RING records the block
// (fired_onset = block->onset, fired_end = now). SKIP records nothing and is
// re-evaluated on the next tick, so a session registered late can still turn
// the block into RING. Returns true when the range changed and must be persisted.
bool sleep_record(SleepDecision decision, const SleepBlock *block, time_t now,
                  time_t *fired_onset, time_t *fired_end);
