# Sleep Alarm

A Pebble watchapp that wakes you a set number of hours after you fall asleep, not at a
fixed time. It takes the moment you fell asleep from the watch's own sleep tracking, and
when that many hours have passed it checks whether you are still asleep: if you are, it
rings; if you already got up, it stays quiet and shows you how long you slept.

When it rings, it can also send a webhook — for example to turn on the lights through
your smart home.

## On the watch

The app has one screen. The top part says what is going on with your sleep: waiting for
sleep, when it will wake you, or how long you slept last night. The bottom part is the
alarm itself: on or off, and how many hours after you fall asleep it rings.

- **Up / Down** — half an hour more or less (from 1 to 23.5 hours, 8 by default).
- **Select** — turn the alarm on or off.
- **Any button** stops the alarm when it rings. It rings like the built-in alarm, with the
  same vibration pattern, and stops by itself after 10 minutes.

The alarm counts from the first time you fall asleep that night: waking up for less than
an hour in the middle of the night does not restart the count.

## Webhook

In the Pebble phone app, open the app's settings and enter a URL. When the alarm rings,
the phone sends an empty `POST` request to it. Leave the field empty to use the alarm
without a webhook.

## How "still asleep" is decided

The watch firmware registers a sleep session only after about an hour of sleep and
recomputes sleep every 15 minutes, ending a session after about 11 minutes of movement.
So at alarm time the app treats you as awake if your last sleep session ended more than
25 minutes ago. If you woke up less than about 25 minutes before the alarm, the watch
does not know yet, and the alarm rings.

Pressing buttons also means you are up: if you change the hours or turn the alarm on and
the alarm time for this night is already past, the alarm stays quiet, unless you then set
an alarm time that is still ahead.

Sleep tracking must be enabled in Pebble Health. The app only reads sleep sessions; it
keeps a small background worker running to check them once a minute. Only one
background worker can run on a Pebble at a time.

## Watches

All Pebbles with sleep tracking: Pebble Time and Time Steel (`basalt`), Pebble Time Round
(`chalk`), Pebble 2 (`diorite`), Pebble Time 2 (`emery`), Pebble 2 Duo (`flint`) and
Pebble Round 2 (`gabbro`).

## Building

The Pebble SDK and the emulator run in Docker; you need Docker and
[just](https://github.com/casey/just).

```sh
just test     # host tests: the alarm logic (C) and the phone part (JS)
just build    # build/out/SleepAlarm.pbw
just e2e      # emulator run: the alarm rings and the webhook is called
just screens  # emulator screenshots for every watch into build/screens/
```

Install on a watch with the Pebble tool, with Developer Connection enabled in the phone
app:

```sh
pebble install --phone <phone-ip> build/out/SleepAlarm.pbw
```

After installing an update, open the app once: the firmware does not restart the
background worker after an update.

## License

MIT, see [LICENSE](LICENSE).
