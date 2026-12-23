// Host test of the phone side (src/js/app.js): runs it in a fresh VM context
// with stub Pebble/localStorage/setTimeout/XMLHttpRequest. Usage: node tests/test_app_js.js
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const src = fs.readFileSync(path.join(__dirname, '..', 'src', 'js', 'app.js'), 'utf8');

// One launch of the JS; `store` survives across launches like localStorage.
function launch(store, nack, code = src) {
  const handlers = {};
  const sent = [];
  const timers = [];
  const requests = [];
  class XMLHttpRequest {
    open(method, url) {
      this.method = method;
      this.url = url;
    }
    send() {
      requests.push(this);
    }
  }
  vm.runInNewContext(code, {
    console: { log() {} },
    localStorage: {
      getItem: (k) => (k in store ? store[k] : null),
      setItem: (k, v) => { store[k] = v; },
    },
    setTimeout: (fn) => timers.push(fn),
    XMLHttpRequest,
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
  const wake = () => handlers.appmessage({ payload: { wake: 1 } });
  return { handlers, sent, requests, drain, wake };
}

function save(store, url) {
  const app = launch(store, () => false);
  app.handlers.webviewclosed({ response: JSON.stringify({ url: url }) });
  assert.deepStrictEqual(app.sent, []);
}

// READY carries nothing else and is retried while the watch rejects it.
const ready = launch({}, () => true);
ready.handlers.ready();
ready.drain();
assert.strictEqual(ready.sent.length, 5);
ready.sent.forEach((m) => assert.deepStrictEqual(m, { ready: 1 }));

// No URL by default: WAKE gets DONE at once, without a request.
const fresh = launch({}, () => false);
fresh.wake();
assert.strictEqual(fresh.requests.length, 0);
assert.deepStrictEqual(fresh.sent, [{ done: 1 }]);

// A saved URL gets one POST per run; DONE follows its answer.
const store = {};
save(store, 'http://hook.test/alarm');
assert.strictEqual(store.url, 'http://hook.test/alarm');
const hooked = launch(store, () => false);
hooked.wake();
hooked.wake();
assert.strictEqual(hooked.requests.length, 1);
assert.strictEqual(hooked.requests[0].method, 'POST');
assert.strictEqual(hooked.requests[0].url, 'http://hook.test/alarm');
assert.deepStrictEqual(hooked.sent, []);
hooked.requests[0].status = 200;
hooked.requests[0].onload();
assert.deepStrictEqual(hooked.sent, [{ done: 1 }]);

// Saving an empty URL turns the webhook off.
save(store, '');
assert.strictEqual(store.url, '');
const cleared = launch(store, () => false);
cleared.wake();
assert.strictEqual(cleared.requests.length, 0);
assert.deepStrictEqual(cleared.sent, [{ done: 1 }]);

// With a default URL (the e2e build puts its stub there) a saved empty URL still means none.
const stubDefault = src.replace("var DEFAULT_URL = '';", "var DEFAULT_URL = 'http://stub.test/';");
assert.notStrictEqual(stubDefault, src);
const stubbed = launch({ url: '' }, () => false, stubDefault);
stubbed.wake();
assert.strictEqual(stubbed.requests.length, 0);

console.log('app.js: all checks passed');
