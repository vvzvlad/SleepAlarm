# Appstore listing

Fields for the Pebble appstore (Developer Dashboard at developer.repebble.com, or
`pebble publish`). Requirements: developer.repebble.com/guides/appstore-publishing/.

- **App name:** Sleep Alarm
- **Category:** Health & Fitness
- **Source code URL:** https://github.com/vvzvlad/SleepAlarm
- **Website URL:** https://github.com/vvzvlad/SleepAlarm
- **Icons:** none uploaded — the appstore generates them from the app name.
- **App page:** https://apps.repebble.com/604ee384f44245aca85c59c2
- **Screenshots:** four per platform, in this order: wake, ring, slept, off. Taken with the
  `screens` Docker stage (`just screens`) run with `-e TZ=XXX9`-style whole-hour offsets, so
  the emulator clock shows about 07:00; with `XXX7:54` the emulator did not boot. Uploaded
  as `<platform>_<n>_<name>.png`: `pebble publish` takes the platform from the file name.
- **Release notes (first release):** First release.

## Description

Plain text, at most 1600 characters, one line per paragraph: the store keeps line breaks.

```text
Wakes you a set number of hours after you fall asleep, not at a fixed time.

Sleep Alarm takes the moment you fell asleep from the watch's own sleep tracking. When that many hours have passed, it checks whether you are still asleep: if you are, it rings; if you already got up, it stays quiet, and the app shows you how long you slept.

Everything is set on the watch, on one screen:
- Up / Down: half an hour more or less (1 to 23.5 hours, 8 by default)
- Select: turn the alarm on or off
- Any button stops the alarm when it rings

It rings like the built-in alarm, with the same vibration pattern, and stops by itself after 10 minutes. The count starts from the first time you fall asleep that night: waking up for less than an hour does not restart it.

Optional webhook: enter a URL in the app's settings on the phone, and when the alarm rings the phone sends a POST request to it, for example to turn on the lights through your smart home. Leave it empty to use the alarm alone.

Good to know: the watch registers sleep only after about an hour, and notices that you woke up within about 25 minutes. If you get up less than about 25 minutes before the alarm, it still rings. Sleep tracking must be on in Pebble Health. The app keeps a background worker running, and a Pebble runs only one background worker at a time.

Open source, MIT: https://github.com/vvzvlad/SleepAlarm
```
