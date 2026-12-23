# Agent Instructions — SleepAlarm

<!-- ======================================================================
     BOOTSTRAP — delete this section once its items are closed.
     ====================================================================== -->

## Project just moved here, work in progress

Moved out of `~/Data/Projects/pebble/` together with the chat that built it. Requirements,
decisions and verified facts are in `docs/SPEC.md` — read it before writing code; the
history of the decisions is in this project's hqc session.

Open work:

- [ ] watch UI redesigned per the `uix` skill (variants shown to the owner, one chosen)
- [ ] hours and the on/off switch set on the watch; the phone page keeps only the webhook
      URL (empty = no webhook)
- [ ] at alarm time: asleep → ring, awake → no ring; the app shows how long you slept
- [ ] English-only UI
- [ ] README, MIT LICENSE, appstore listing (text, screenshots, icons)
- [ ] public repo on GitHub, appstore submission

<!-- ======================= end of BOOTSTRAP ============================== -->

Pebble watchapp for Pebble Time 2 (SDK platform `emery`): wakes you N hours after you fall
asleep and POSTs a webhook when it rings.

## Layout

- `common/` — pure sleep logic (`sleep_logic.c`), persist keys; built into the worker and
  the host tests
- `worker_src/c/worker.c` — background worker: polls sleep sessions every minute, decides
  ring / skip, launches the app
- `src/c/main.c` — the app: status screen and the ring screen
- `src/js/app.js` — phone side (PebbleKit JS): webhook POST
- `tests/` — host tests (C logic, JS), `tests/e2e/` — emulator end-to-end run
- `docs/SPEC.md` — requirements, decisions, verified facts

## Commands

- `just test` — host tests (cc + node), run on the laptop
- `just build` — `.pbw` built in Docker; the Docker daemon is remote (cirunner), so the
  result is copied out with `docker cp`, never bind-mounted → `build/out/SleepAlarm.pbw`
- `just e2e` — emery emulator, headless, in Docker on cirunner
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
