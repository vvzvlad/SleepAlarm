// Phone side of SleepAlarm: the webhook URL setting and the wake-up webhook.

var DEFAULT_URL = '';

// A saved empty URL means no webhook, so only a missing one falls back to the default.
function loadUrl() {
  var url = localStorage.getItem('url');
  return url === null ? DEFAULT_URL : url;
}

function escapeHtml(text) {
  return String(text).replace(/&/g, '&amp;').replace(/"/g, '&quot;')
    .replace(/</g, '&lt;').replace(/>/g, '&gt;');
}

// Self-contained page: on save it goes to `return_to` (the emulator passes it
// as a query parameter) or, on a phone, to pebblejs://close#.
function configPage(url) {
  var script =
    'function qp(n,d){var m=(location.href||"").match(new RegExp("[?&]"+n+"=([^&#]*)"));' +
    'return m?decodeURIComponent(m[1]):d;}' +
    'var RET=qp("return_to","pebblejs://close#");' +
    'document.getElementById("save").onclick=function(){' +
    'var o={url:document.getElementById("url").value};' +
    'document.location=RET+encodeURIComponent(JSON.stringify(o));};';
  return '<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">' +
    '<meta name="viewport" content="width=device-width,initial-scale=1">' +
    '<title>Sleep Alarm</title><style>' +
    'body{font-family:-apple-system,sans-serif;margin:16px}' +
    'label{display:block;margin:16px 0 4px}' +
    'p{color:#666;margin:4px 0}' +
    'input,button{width:100%;box-sizing:border-box;font-size:18px;padding:8px}' +
    'button{margin-top:24px}' +
    '</style></head><body><h1>Sleep Alarm</h1>' +
    '<label for="url">Webhook URL</label>' +
    '<input id="url" type="url" value="' + escapeHtml(url) + '">' +
    '<p>Gets a POST when the alarm rings. Leave empty for none.</p>' +
    '<button id="save" type="button">Save</button>' +
    '<script>' + script + '<\/script></body></html>';
}

var SEND_RETRY_MS = 2000;
var SEND_RETRIES = 5;

// Messages to the watch get lost; retry each one a few times.
function sendWithRetry(payload, attempt) {
  Pebble.sendAppMessage(payload, null, function () {
    if (attempt < SEND_RETRIES) {
      setTimeout(function () {
        sendWithRetry(payload, attempt + 1);
      }, SEND_RETRY_MS);
    }
  });
}

// The watch sends WAKE only after READY reaches it.
Pebble.addEventListener('ready', function () {
  sendWithRetry({ ready: 1 }, 1);
});

// One webhook per run, even if the watch repeats WAKE.
var woke = false;

Pebble.addEventListener('appmessage', function (e) {
  if (e.payload.wake === undefined || woke) {
    return;
  }
  woke = true;
  var url = loadUrl();
  // The watch waits for this before exiting, since exiting stops this script.
  function finish(result) {
    console.log('webhook ' + result);
    Pebble.sendAppMessage({ done: 1 });
  }
  if (!url) {
    finish('not set');
    return;
  }
  var xhr = new XMLHttpRequest();
  xhr.onload = function () {
    finish('POST ' + url + ' -> ' + xhr.status);
  };
  xhr.onerror = function () {
    finish('POST ' + url + ' -> error');
  };
  xhr.ontimeout = function () {
    finish('POST ' + url + ' -> timeout');
  };
  xhr.open('POST', url);
  // Below the watch's 30 s wait for DONE.
  xhr.timeout = 20000;
  xhr.send();
});

Pebble.addEventListener('showConfiguration', function () {
  Pebble.openURL('data:text/html;charset=utf-8,' + encodeURIComponent(configPage(loadUrl())));
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) {
    return;
  }
  // The phone app may hand back the response already decoded.
  var raw = e.response;
  var settings = JSON.parse(/^\{/.test(raw) ? raw : decodeURIComponent(raw));
  localStorage.setItem('url', settings.url);
});
