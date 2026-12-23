#pragma once

// Persistent storage shared by the app and the worker (same UUID, same store).

#define PERSIST_KEY_SLEEP_MINUTES 1  // N, set with the app's Up and Down buttons
#define PERSIST_KEY_FIRED_ONSET 2    // onset of the block that already rang
#define PERSIST_KEY_FIRED_END 4      // time it rang
#define PERSIST_KEY_ALARM_OFF 5      // bool, set with the app's Select button; absent = on
#define PERSIST_KEY_FAKE_ONSET 6     // emulator builds: onset of the made-up session
#define PERSIST_KEY_SETTINGS_AT 7    // last change of the hours or the switch

#define DEFAULT_SLEEP_MINUTES (8 * 60)

// Worker -> app message: ring now (the app may already be open).
#define WORKER_MSG_RING 1
