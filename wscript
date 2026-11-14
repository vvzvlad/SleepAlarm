#
# Build rules for SleepAlarm (Pebble SDK). common/ holds the Pebble-free alarm
# logic, compiled into the worker and into the host tests.
#
# SLEEPALARM_FAKE_SESSION=1 in the environment builds the emulator test
# variant: the worker feeds itself one ongoing sleep session instead of Health.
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
        if os.environ.get('SLEEPALARM_FAKE_SESSION'):
            ctx.env.append_value('DEFINES', 'SLEEPALARM_FAKE_SESSION')
        app_elf = '{}/pebble-app.elf'.format(ctx.env.BUILD_DIR)
        ctx.pbl_build(source=ctx.path.ant_glob('src/c/**/*.c'),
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
