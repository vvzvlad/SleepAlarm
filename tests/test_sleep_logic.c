#include "utest.h"
#include "sleep_logic.h"

// Clock of the tests: hours from an arbitrary midnight; H(31, 0) is 07:00 next day.
#define T0 ((time_t)1700000000)
#define H(h, m) (T0 + (time_t)(h) * 3600 + (time_t)(m) * 60)

// A sleep session as it really happened; `registered` is when the firmware
// first reports it (0: after 60 minutes of sleep).
typedef struct {
  time_t start;
  time_t end;
  time_t registered;
} Truth;

// What the firmware reports at `now`, newest first: a session shows up once
// registered and, while ongoing, ends at `now`.
static int prv_visible(const Truth *truth, int n, time_t now, SleepSession *out) {
  int count = 0;
  for (int i = n - 1; i >= 0; i--) {
    const time_t registered = truth[i].registered ? truth[i].registered : truth[i].start + 60 * 60;
    if (now < registered) {
      continue;
    }
    out[count].start = truth[i].start;
    out[count].end = now < truth[i].end ? now : truth[i].end;
    count++;
  }
  return count;
}

typedef struct {
  int rings;
  int skips;
  time_t first_ring;
  time_t fired_onset;
  time_t fired_end;
} Sim;

// Runs the worker's minute tick from `from` to `to`; N switches from
// `minutes` to `minutes_after` at `change_at`.
static void prv_run(const Truth *truth, int n, time_t from, time_t to, int minutes,
                    time_t change_at, int minutes_after, Sim *sim) {
  for (time_t now = from; now <= to; now += 60) {
    SleepSession sessions[8];
    const int count = prv_visible(truth, n, now, sessions);
    SleepBlock block;
    if (!sleep_current_block(sessions, count, &block)) {
      continue;
    }
    const int n_now = (change_at && now >= change_at) ? minutes_after : minutes;
    const SleepDecision decision =
        sleep_decide(&block, now, n_now, sim->fired_onset, sim->fired_end);
    sleep_record(decision, &block, now, &sim->fired_onset, &sim->fired_end);
    if (decision == SLEEP_RING) {
      if (sim->rings == 0) {
        sim->first_ring = now;
      }
      sim->rings++;
    }
    if (decision == SLEEP_SKIP) {
      sim->skips++;
    }
  }
}

UTEST(block, empty_has_no_block) {
  SleepBlock block;
  ASSERT_FALSE(sleep_current_block(NULL, 0, &block));
}

UTEST(block, merges_gap_up_to_60_min_only) {
  const SleepSession merged[] = {{H(2, 0), H(6, 0)}, {H(0, 0), H(1, 0)}};
  SleepBlock block;
  ASSERT_TRUE(sleep_current_block(merged, 2, &block));
  ASSERT_EQ(block.onset, H(0, 0));
  ASSERT_EQ(block.last_end, H(6, 0));

  const SleepSession split[] = {{H(2, 1), H(6, 0)}, {H(0, 0), H(1, 0)}};
  ASSERT_TRUE(sleep_current_block(split, 2, &block));
  ASSERT_EQ(block.onset, H(2, 1));
}

UTEST(night, normal_night_rings_once_at_onset_plus_n) {
  const Truth truth[] = {{H(23, 0), H(31, 0), 0}};
  Sim sim = {0};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 0));
  ASSERT_EQ(sim.skips, 0);
}

UTEST(night, awakening_of_20_min_keeps_first_onset) {
  const Truth truth[] = {{H(23, 0), H(26, 0), 0}, {H(26, 20), H(31, 0), 0}};
  Sim sim = {0};
  prv_run(truth, 2, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 0));
  ASSERT_EQ(sim.fired_onset, H(23, 0));
}

UTEST(night, resleep_10_min_after_dismiss_does_not_ring_again) {
  const Truth truth[] = {{H(23, 0), H(31, 0), 0}, {H(31, 10), H(33, 30), 0}};
  Sim sim = {0};
  prv_run(truth, 2, H(20, 0), H(40, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 0));
  ASSERT_EQ(sim.skips, 0);
}

UTEST(nap, day_nap_is_skipped_in_the_evening_and_night_still_rings) {
  const Truth nap[] = {{H(15, 0), H(16, 30), 0}};
  Sim sim = {0};
  prv_run(nap, 1, H(12, 0), H(23, 30), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 0);
  ASSERT_EQ(sim.skips, 31);  // every tick from 23:00 to 23:30
  // A SKIP leaves nothing persisted.
  ASSERT_EQ(sim.fired_onset, 0);
  ASSERT_EQ(sim.fired_end, 0);

  const Truth day[] = {{H(15, 0), H(16, 30), 0}, {H(23, 30), H(32, 0), 0}};
  prv_run(day, 2, H(23, 31), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 30));
}

UTEST(night, first_detection_past_onset_plus_n_rings_now) {
  const Truth truth[] = {{H(21, 0), H(32, 0), 0}};
  Sim sim = {0};
  prv_run(truth, 1, H(29, 30), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(29, 30));
}

UTEST(night, n_shortened_mid_night_rings_earlier) {
  const Truth truth[] = {{H(23, 0), H(31, 0), 0}};
  Sim sim = {0};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, H(27, 0), 6 * 60, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(29, 0));
}

UTEST(night, n_lengthened_mid_night_rings_later) {
  const Truth truth[] = {{H(23, 0), H(33, 0), 0}};
  Sim sim = {0};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, H(27, 0), 9 * 60, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(32, 0));
}

UTEST(night, onset_moved_earlier_after_ring_does_not_ring_again) {
  const Truth before[] = {{H(23, 0), H(31, 30), 0}};
  Sim sim = {0};
  prv_run(before, 1, H(20, 0), H(31, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 0));

  // A sleep recompute moves the start of the night 5 minutes earlier.
  const Truth after[] = {{H(22, 55), H(31, 30), 0}};
  prv_run(after, 1, H(31, 1), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.skips, 0);
}

UTEST(nap, skipped_nap_leaves_night_registered_late_armed) {
  // The night starts at 22:00 but is reported only at 23:10, after the nap's SKIP at 23:00.
  const Truth day[] = {{H(15, 0), H(16, 30), 0}, {H(22, 0), H(30, 30), H(23, 10)}};
  Sim sim = {0};
  prv_run(day, 2, H(12, 0), H(32, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.skips, 10);  // 23:00 to 23:09
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(30, 0));
}

UTEST(night, resleep_registered_after_skip_still_rings) {
  // Awake 05:20-06:10. At 07:00 the 06:10 session is not reported yet, so the
  // block looks over (SKIP); reported at 07:10, it joins the night (gap 50 min).
  const Truth truth[] = {{H(23, 0), H(29, 20), 0}, {H(30, 10), H(32, 30), H(31, 10)}};
  Sim sim = {0};
  prv_run(truth, 2, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 10));
  ASSERT_EQ(sim.skips, 10);  // 07:00 to 07:09
}

UTEST_MAIN();
