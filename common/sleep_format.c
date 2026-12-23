#include "sleep_format.h"

#include <stdio.h>

void sleep_format_duration(char *buf, size_t size, time_t seconds) {
  const int minutes = (int)(seconds / 60);
  if (minutes < 60) {
    snprintf(buf, size, "%d min", minutes);
  } else if (minutes % 60 == 0) {
    snprintf(buf, size, "%d h", minutes / 60);
  } else {
    snprintf(buf, size, "%d h %d min", minutes / 60, minutes % 60);
  }
}

void sleep_format_hours(char *buf, size_t size, int sleep_minutes) {
  if (sleep_minutes % 60) {
    snprintf(buf, size, "%d.%d h", sleep_minutes / 60, sleep_minutes % 60 * 10 / 60);
  } else {
    snprintf(buf, size, "%d h", sleep_minutes / 60);
  }
}
