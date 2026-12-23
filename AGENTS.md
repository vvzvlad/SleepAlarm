# Agent Instructions — SleepAlarm

<!-- ======================================================================
     BOOTSTRAP — delete this section once its items are closed.
     ====================================================================== -->

## Project just moved here, work in progress

Moved out of `~/Data/Projects/pebble/` together with the chat that built it. Requirements,
decisions and verified facts are in `docs/SPEC.md` — read it before writing code; the
history of the decisions is in this project's hqc session.

Open work:

- [ ] README, MIT LICENSE, appstore listing (`docs/appstore.md`, screenshots from
      `just screens`)
- [ ] public repo on GitHub, appstore submission

<!-- ======================= end of BOOTSTRAP ============================== -->

Pebble watchapp for every Pebble with sleep tracking (SDK platforms basalt, chalk, diorite,
emery, flint, gabbro; the owner wears a Pebble Time 2, `emery`): wakes you N hours after you
fall asleep and POSTs a webhook when it rings.

## Layout

- `common/` — shared by the app and the worker: pure sleep logic and screen texts
  (`sleep_logic.c`, `sleep_format.c`, also built into the host tests), sessions and settings
  read from the watch with the emulator fake (`sleep_source.c`), persist keys
- `worker_src/c/worker.c` — background worker: polls sleep sessions every minute, decides
  ring / skip, launches the app
- `src/c/main.c` — the app: status screen with the hours and on/off settings, the ring screen
- `src/js/app.js` — phone side (PebbleKit JS): webhook URL setting, webhook POST
- `tests/` — host tests (C logic, JS), `tests/e2e/` — emulator end-to-end run and screenshots
- `docs/SPEC.md` — requirements, decisions, verified facts

## Commands

- `just test` — host tests (cc + node), run on the laptop
- `just build` — `.pbw` built in Docker; the Docker daemon is remote (cirunner), so the
  result is copied out with `docker cp`, never bind-mounted → `build/out/SleepAlarm.pbw`
- `just e2e` — emery emulator, headless, in Docker on cirunner
- `just screens` — emulator screenshots of every platform → `build/screens/<platform>/`
- install on the watch — from the laptop, not from cirunner (cirunner cannot reach the
  phone): enable Developer Connection in the Pebble phone app, then
  `uvx --python 3.13 --from 'pebble-tool==5.2.0' pebble install --phone <phone-ip> build/out/SleepAlarm.pbw`
  (the phone's address is in Netmap). After an update open the app once on the watch:
  firmware does not restart the worker after an app update.

## Conventions

- Code comments, UI strings, logs and commit messages in English; reports to the owner in
  Russian.
- No Pebble SDK and no QEMU on the laptop — Docker on cirunner.
- New logic gets a host test that fails without the change.
