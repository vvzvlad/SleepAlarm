#include "utest.h"
#include "sleep_format.h"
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

// An Up/Down press: at `at` the hours become `minutes`.
typedef struct {
  time_t at;
  int minutes;
} Press;

typedef struct {
  time_t off_until;  // the alarm is off before this time (0: on all along)
  const Press *presses;  // in time order; several may share a tick
  int n_presses;
  int rings;
  int skips;
  time_t first_ring;
  time_t settings_at;
  time_t fired_onset;
  time_t fired_end;
} Sim;

// Runs the worker's minute tick from `from` to `to`; N switches from
// `minutes` to `minutes_after` at `change_at`.
static void prv_run(const Truth *truth, int n, time_t from, time_t to, int minutes,
                    time_t change_at, int minutes_after, Sim *sim) {
  bool prev_on = from >= sim->off_until;
  int n_now = minutes;
  int press = 0;
  for (time_t now = from; now <= to; now += 60) {
    SleepSession sessions[8];
    const int count = prv_visible(truth, n, now, sessions);
    SleepBlock block;
    const bool has_block = sleep_current_block(sessions, count, &block);
    const bool alarm_on = now >= sim->off_until;
    // The app records the time of every settings change, as main.c does.
    if (alarm_on != prev_on) {
      sim->settings_at = now;
      prev_on = alarm_on;
    }
    if (change_at == now) {
      n_now = minutes_after;
      sim->settings_at = now;
    }
    for (; press < sim->n_presses && sim->presses[press].at <= now; press++) {
      n_now = sim->presses[press].minutes;
      sim->settings_at = now;
    }
    if (!has_block) {
      continue;
    }
    const SleepDecision decision =
        sleep_decide(&block, now, n_now, alarm_on, sim->settings_at, sim->fired_onset,
                     sim->fired_end);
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

UTEST(awake, woke_30_min_before_wake_time_does_not_ring) {
  const Truth truth[] = {{H(23, 0), H(30, 30), 0}};
  Sim sim = {0};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 0);
}

UTEST(awake, asleep_means_last_session_ended_at_most_25_min_ago) {
  const Truth ended_25[] = {{H(23, 0), H(30, 35), 0}};
  Sim sim = {0};
  prv_run(ended_25, 1, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 0));

  const Truth ended_26[] = {{H(23, 0), H(30, 34), 0}};
  Sim late = {0};
  prv_run(ended_26, 1, H(20, 0), H(36, 0), 8 * 60, 0, 0, &late);
  ASSERT_EQ(late.rings, 0);
}

UTEST(alarm, off_never_rings) {
  const Truth truth[] = {{H(23, 0), H(33, 0), 0}};
  Sim sim = {.off_until = H(99, 0)};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 0);
}

UTEST(alarm, turned_on_after_waking_does_not_ring) {
  // Woke at 07:05, the alarm was due at 07:00 while off, turned on at 07:15:
  // the watch still counts the sleep as ongoing for 25 minutes.
  const Truth truth[] = {{H(23, 0), H(31, 5), 0}};
  Sim sim = {.off_until = H(31, 15)};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 0);
}

UTEST(alarm, hours_cut_below_the_sleep_so_far_does_not_ring) {
  // Awake at 05:00 after 6 h, before the firmware ends the session; hours cut to 5.
  const Truth truth[] = {{H(23, 0), H(29, 5), 0}};
  Sim sim = {0};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, H(29, 0), 5 * 60, &sim);
  ASSERT_EQ(sim.rings, 0);
}

UTEST(alarm, hours_passing_below_the_sleep_and_back_still_ring) {
  // 05:30, awake for a moment: Down one step too far (6.5 h, already past),
  // back up to 7 h, asleep again; the alarm is due at 06:00.
  const Truth truth[] = {{H(23, 0), H(32, 0), 0}};
  const Press presses[] = {{H(29, 30), 7 * 60 + 30}, {H(29, 30), 7 * 60},
                           {H(29, 30), 6 * 60 + 30}, {H(29, 30), 7 * 60}};
  Sim sim = {.presses = presses, .n_presses = 4};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(30, 0));
}

UTEST(alarm, change_in_the_evening_keeps_tonight_alarm) {
  // Last night is over and did not ring (woke early). At 23:30 the hours are
  // changed; tonight's sleep, which the firmware later dates from 23:10, rings.
  const Truth truth[] = {{H(-1, 0), H(6, 30), 0}, {H(23, 10), H(32, 0), 0}};
  Sim sim = {0};
  prv_run(truth, 2, H(20, 0), H(36, 0), 8 * 60, H(23, 30), 8 * 60 + 30, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 40));
}

UTEST(alarm, turned_on_while_asleep_rings_at_wake_time) {
  const Truth truth[] = {{H(23, 0), H(31, 30), 0}};
  Sim sim = {.off_until = H(27, 0)};
  prv_run(truth, 1, H(20, 0), H(36, 0), 8 * 60, 0, 0, &sim);
  ASSERT_EQ(sim.rings, 1);
  ASSERT_EQ(sim.first_ring, H(31, 0));
}

UTEST(status, no_sessions_is_none) {
  SleepStatus st;
  sleep_status(NULL, 0, H(23, 0), 8 * 60, true, 0, 0, 0, &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_NONE);
}

UTEST(status, asleep_with_alarm_on_shows_wake_time) {
  const SleepSession sessions[] = {{H(23, 0), H(26, 0)}};
  SleepStatus st;
  sleep_status(sessions, 1, H(26, 0), 8 * 60, true, 0, 0, 0, &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_WAKE_AT);
  ASSERT_EQ(st.block.onset, H(23, 0));
  ASSERT_EQ(st.wake_at, H(31, 0));
}

UTEST(status, asleep_with_alarm_off_is_asleep) {
  const SleepSession sessions[] = {{H(23, 0), H(26, 0)}};
  SleepStatus st;
  sleep_status(sessions, 1, H(26, 0), 8 * 60, false, 0, 0, 0, &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_ASLEEP);
  ASSERT_EQ(st.block.onset, H(23, 0));
}

UTEST(status, awake_shows_the_sleep_of_the_block) {
  // A night with a 20-minute awakening; the afternoon nap is another block.
  const SleepSession sessions[] = {
      {H(26, 20), H(30, 50)}, {H(23, 0), H(26, 0)}, {H(15, 0), H(16, 30)}};
  SleepStatus st;
  sleep_status(sessions, 3, H(31, 30), 8 * 60, true, 0, 0, 0, &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_SLEPT);
  ASSERT_EQ(st.block.onset, H(23, 0));
  ASSERT_EQ(st.block.last_end, H(30, 50));
  ASSERT_EQ(st.block.slept, (time_t)(7 * 3600 + 30 * 60));
}

UTEST(status, asleep_until_25_min_after_last_end) {
  const SleepSession sessions[] = {{H(23, 0), H(30, 50)}};
  SleepStatus st;
  sleep_status(sessions, 1, H(31, 15), 9 * 60, true, 0, 0, 0, &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_WAKE_AT);
  sleep_status(sessions, 1, H(31, 16), 9 * 60, true, 0, 0, 0, &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_SLEPT);
}

UTEST(status, asleep_after_it_rang_is_slept) {
  const SleepSession sessions[] = {{H(23, 0), H(31, 5)}};
  SleepStatus st;
  sleep_status(sessions, 1, H(31, 5), 8 * 60, true, 0, H(23, 0), H(31, 0), &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_SLEPT);
  ASSERT_EQ(st.block.slept, (time_t)(8 * 3600 + 5 * 60));
}

UTEST(status, asleep_after_a_change_past_the_wake_time_is_slept) {
  // Up at 07:10, the session still open; the alarm turned on at 07:10 for 07:00.
  const SleepSession sessions[] = {{H(23, 0), H(31, 10)}};
  SleepStatus st;
  sleep_status(sessions, 1, H(31, 10), 8 * 60, true, H(31, 10), 0, 0, &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_SLEPT);
  // Hours raised again so the wake time is ahead: the alarm is back.
  sleep_status(sessions, 1, H(31, 11), 9 * 60, true, H(31, 11), 0, 0, &st);
  ASSERT_EQ((int)st.kind, SLEEP_STATUS_WAKE_AT);
  ASSERT_EQ(st.wake_at, H(32, 0));
}

UTEST(format, duration) {
  char buf[16];
  sleep_format_duration(buf, sizeof(buf), 7 * 3600 + 10 * 60 + 59);
  ASSERT_STREQ(buf, "7 h 10 min");
  sleep_format_duration(buf, sizeof(buf), 8 * 3600);
  ASSERT_STREQ(buf, "8 h");
  sleep_format_duration(buf, sizeof(buf), 45 * 60);
  ASSERT_STREQ(buf, "45 min");
}

UTEST(format, hours_setting) {
  char buf[8];
  sleep_format_hours(buf, sizeof(buf), 8 * 60);
  ASSERT_STREQ(buf, "8 h");
  sleep_format_hours(buf, sizeof(buf), 8 * 60 + 30);
  ASSERT_STREQ(buf, "8.5 h");
  sleep_format_hours(buf, sizeof(buf), 23 * 60 + 30);
  ASSERT_STREQ(buf, "23.5 h");
}

UTEST_MAIN();
