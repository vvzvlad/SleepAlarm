// Host test of the phone side (src/js/app.js): runs it in a fresh VM context
// with stub Pebble/localStorage/setTimeout. Usage: node tests/test_app_js.js
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const src = fs.readFileSync(path.join(__dirname, '..', 'src', 'js', 'app.js'), 'utf8');

// One launch of the JS; `store` survives across launches like localStorage.
function launch(store, nack) {
  const handlers = {};
  const sent = [];
  const timers = [];
  vm.runInNewContext(src, {
    console: { log() {} },
    localStorage: {
      getItem: (k) => (k in store ? store[k] : null),
      setItem: (k, v) => { store[k] = v; },
    },
    setTimeout: (fn) => timers.push(fn),
    Pebble: {
      addEventListener: (name, fn) => { handlers[name] = fn; },
      sendAppMessage: (payload, ok, fail) => {
        // JSON round-trip: objects from the VM realm fail deepStrictEqual on prototype.
        sent.push(JSON.parse(JSON.stringify(payload)));
        if (nack()) { if (fail) fail({}); } else if (ok) { ok({}); }
      },
      openURL() {},
    },
  });
  const drain = () => { while (timers.length) timers.shift()(); };
  return { handlers, sent, drain };
}

function save(app, hours) {
  app.handlers.webviewclosed({ response: JSON.stringify({ hours: hours, url: 'http://x/y' }) });
  app.drain();
}

// Settings saved while the watch rejects everything: retried, then give up.
const store = {};
const closed = launch(store, () => true);
save(closed, 6.5);
assert.strictEqual(closed.sent.length, 5);
assert.deepStrictEqual(closed.sent[0], { sleep_minutes: 390 });

// Next launch: READY carries the saved hours, repairing the lost message.
const next = launch(store, () => false);
next.handlers.ready();
assert.deepStrictEqual(next.sent, [{ ready: 1, sleep_minutes: 390 }]);

// Below 1 h and unparsable values are neither stored nor sent.
for (const bad of [0.5, null]) {
  const app = launch(store, () => false);
  save(app, bad);
  assert.strictEqual(app.sent.length, 0);
  assert.strictEqual(store.hours, '6.5');
}

console.log('app.js: all checks passed');
