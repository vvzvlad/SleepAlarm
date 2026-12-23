# Agent Instructions — SleepAlarm

Pebble watchapp for every Pebble with sleep tracking (SDK platforms basalt, chalk, diorite,
emery, flint, gabbro; the owner wears a Pebble Time 2, `emery`): wakes you N hours after you
fall asleep and POSTs a webhook when it rings. Requirements, decisions and verified facts:
`docs/SPEC.md` — read it before writing code.

Published: source https://github.com/vvzvlad/SleepAlarm (MIT), appstore
https://apps.repebble.com/604ee384f44245aca85c59c2 (developer account vvzvlad, GitHub
sign-in).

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
- new appstore release — from the laptop: bump `version` in `package.json` (the store wants
  a new one), `just build`, `pebble login` if logged out, then
  `uvx --python 3.13 --from 'pebble-tool==5.2.0' pebble publish --pbw build/out/SleepAlarm.pbw --non-interactive --is-published --release-notes '…'`.
  Listing text, screenshots and how they were made: `docs/appstore.md`.

## Conventions

- Code comments, UI strings, logs and commit messages in English; reports to the owner in
  Russian.
- No Pebble SDK and no QEMU on the laptop — Docker on cirunner.
- New logic gets a host test that fails without the change.
