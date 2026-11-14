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

# Emulator end-to-end test (`just e2e`): QEMU runtime libraries and the
# SLEEPALARM_FAKE_SESSION build.
FROM sdk AS e2e
RUN apt-get update \
 && apt-get install -y --no-install-recommends libpixman-1-0 libpng16-16t64 libsdl2-2.0-0 \
      libglib2.0-0t64 libasound2t64 libpulse0 \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /SleepAlarm
COPY . .
RUN SLEEPALARM_FAKE_SESSION=1 pebble build
CMD ["tests/e2e/e2e.sh"]
