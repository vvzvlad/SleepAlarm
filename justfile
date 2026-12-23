# SleepAlarm tasks. `test` runs on the host; `build` runs in Docker, whose
# daemon may be remote, so results are copied out of the image, not mounted.

cc    := env_var_or_default("CC", "cc")
image := "sleepalarm-build"

default:
    @just --list

# host unit tests of the alarm logic
test:
    mkdir -p build
    {{cc}} -std=c11 -Wall -Wextra -Icommon -Itests tests/test_sleep_logic.c common/sleep_logic.c common/sleep_format.c -o build/test_sleep_logic
    ./build/test_sleep_logic
    node tests/test_app_js.js

# build the .pbw in Docker and copy it to build/out/
build:
    #!/usr/bin/env bash
    set -euo pipefail
    docker build --target build -t {{image}} .
    mkdir -p build/out
    id=$(docker create {{image}})
    trap 'docker rm "$id" >/dev/null' EXIT
    docker cp "$id":/SleepAlarm/build/SleepAlarm.pbw build/out/
    ls -l build/out/SleepAlarm.pbw

# emulator end-to-end test of the fake-session build (Docker); logs and a screenshot land in build/e2e/
e2e:
    #!/usr/bin/env bash
    set -euo pipefail
    docker build --target e2e -t sleepalarm-e2e .
    rm -rf build/e2e
    mkdir -p build/e2e
    status=0
    docker run --init --name sleepalarm-e2e --add-host webhook.test:127.0.0.1 sleepalarm-e2e || status=$?
    docker cp sleepalarm-e2e:/tmp/e2e/. build/e2e/ || true
    docker rm sleepalarm-e2e >/dev/null
    exit $status

# emulator screenshots of every target platform (Docker) into build/screens/<platform>/
screens:
    #!/usr/bin/env bash
    set -euo pipefail
    docker build --target screens -t sleepalarm-screens .
    rm -rf build/screens
    mkdir -p build/screens
    status=0
    docker run --init --name sleepalarm-screens sleepalarm-screens || status=$?
    docker cp sleepalarm-screens:/tmp/screens/. build/screens/ || true
    docker rm sleepalarm-screens >/dev/null
    exit $status
