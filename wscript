#
# Build rules for SleepAlarm (Pebble SDK). common/ holds the code shared by the
# app and the worker; its Pebble-free part is also built into the host tests.
#
# SLEEPALARM_FAKE_SESSION=1 or 2 in the environment builds an emulator variant
# that reads a made-up sleep session instead of Health (common/sleep_source.c).
#
import os

top = '.'
out = 'build'


def options(ctx):
    ctx.load('pebble_sdk')


def configure(ctx):
    ctx.load('pebble_sdk')


def build(ctx):
    ctx.load('pebble_sdk')

    binaries = []
    cached_env = ctx.env
    for platform in ctx.env.TARGET_PLATFORMS:
        ctx.env = ctx.all_envs[platform]
        ctx.set_group(ctx.env.PLATFORM_NAME)
        fake_session = os.environ.get('SLEEPALARM_FAKE_SESSION')
        if fake_session:
            ctx.env.append_value('DEFINES', 'SLEEPALARM_FAKE_SESSION=' + fake_session)
        app_elf = '{}/pebble-app.elf'.format(ctx.env.BUILD_DIR)
        ctx.pbl_build(source=ctx.path.ant_glob(['src/c/**/*.c', 'common/**/*.c']),
                      target=app_elf, bin_type='app', includes=['common'])
        worker_elf = '{}/pebble-worker.elf'.format(ctx.env.BUILD_DIR)
        ctx.pbl_build(source=ctx.path.ant_glob(['worker_src/c/**/*.c', 'common/**/*.c']),
                      target=worker_elf, bin_type='worker', includes=['common'])
        binaries.append({'platform': platform, 'app_elf': app_elf, 'worker_elf': worker_elf})
    ctx.env = cached_env

    ctx.set_group('bundle')
    ctx.pbl_bundle(binaries=binaries,
                   js=ctx.path.ant_glob(['src/js/**/*.js']),
                   js_entry_file='src/js/app.js')
