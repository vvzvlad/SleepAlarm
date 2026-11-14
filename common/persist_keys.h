#pragma once

// Persistent storage shared by the app and the worker (same UUID, same store).

#define PERSIST_KEY_SLEEP_MINUTES 1  // N, written by the app from the phone settings
#define PERSIST_KEY_FIRED_ONSET 2    // onset of the block that already rang
#define PERSIST_KEY_ALARM_AT 3       // onset + N of the pending block, or 0
#define PERSIST_KEY_FIRED_END 4      // time it rang

#define DEFAULT_SLEEP_MINUTES (8 * 60)

// Worker -> app message: ring now (the app may already be open).
#define WORKER_MSG_RING 1
