# Pebble SDK toolchain for SleepAlarm. `just build` builds the `build` stage
# and copies the .pbw out of it.
FROM python:3.13-slim AS sdk
RUN apt-get update \
 && apt-get install -y --no-install-recommends nodejs npm \
 && rm -rf /var/lib/apt/lists/*
RUN pip install --no-cache-dir pebble-tool==5.2.0 uv
RUN pebble sdk install 4.44

FROM sdk AS build
WORKDIR /SleepAlarm
COPY . .
RUN pebble build

# Emulator runs: QEMU runtime libraries.
FROM sdk AS emulator
RUN apt-get update \
 && apt-get install -y --no-install-recommends libpixman-1-0 libpng16-16t64 libsdl2-2.0-0 \
      libglib2.0-0t64 libasound2t64 libpulse0 \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /SleepAlarm
COPY . .

# End-to-end test (`just e2e`): the asleep fake-session build, with the test's
# stub webhook as the default URL.
FROM emulator AS e2e
RUN sed -i "s|^var DEFAULT_URL = '';$|var DEFAULT_URL = 'http://webhook.test:1991/pebble/alarm';|" \
      src/js/app.js \
 && grep -q "^var DEFAULT_URL = 'http://webhook.test" src/js/app.js \
 && SLEEPALARM_FAKE_SESSION=1 pebble build
CMD ["tests/e2e/e2e.sh"]

# Screenshots (`just screens`): both fake-session builds.
FROM emulator AS screens
RUN mkdir /pbw \
 && SLEEPALARM_FAKE_SESSION=1 pebble build && cp build/SleepAlarm.pbw /pbw/asleep.pbw \
 && pebble clean \
 && SLEEPALARM_FAKE_SESSION=2 pebble build && cp build/SleepAlarm.pbw /pbw/slept.pbw
CMD ["tests/e2e/screens.sh"]
