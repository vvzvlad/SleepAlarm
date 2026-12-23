#pragma once

// Texts of the app's screen, free of Pebble headers so that the host tests
// build them too.

#include <stddef.h>
#include <time.h>

// "7 h 10 min"; "8 h" when the minutes are 0; "45 min" when the hours are 0.
void sleep_format_duration(char *buf, size_t size, time_t seconds);

// The hours setting: "8 h", "8.5 h".
void sleep_format_hours(char *buf, size_t size, int sleep_minutes);
