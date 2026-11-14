// Phone side of SleepAlarm: the settings page and the wake-up webhook.

var DEFAULT_HOURS = 8;
var DEFAULT_URL = 'http://borneo.lc:1991/pebble/alarm';

function loadSettings() {
  var hours = parseFloat(localStorage.getItem('hours'));
  return {
    hours: isNaN(hours) ? DEFAULT_HOURS : hours,
    url: localStorage.getItem('url') || DEFAULT_URL
  };
}

function escapeHtml(text) {
  return String(text).replace(/&/g, '&amp;').replace(/"/g, '&quot;')
    .replace(/</g, '&lt;').replace(/>/g, '&gt;');
}

// Self-contained page: on save it goes to `return_to` (the emulator passes it
// as a query parameter) or, on a phone, to pebblejs://close#.
function configPage(settings) {
  var script =
    'function qp(n,d){var m=(location.href||"").match(new RegExp("[?&]"+n+"=([^&#]*)"));' +
    'return m?decodeURIComponent(m[1]):d;}' +
    'var RET=qp("return_to","pebblejs://close#");' +
    'document.getElementById("save").onclick=function(){' +
    'var o={hours:parseFloat(document.getElementById("hours").value),' +
    'url:document.getElementById("url").value};' +
    'document.location=RET+encodeURIComponent(JSON.stringify(o));};';
  return '<!DOCTYPE html><html lang="ru"><head><meta charset="utf-8">' +
    '<meta name="viewport" content="width=device-width,initial-scale=1">' +
    '<title>Sleep Alarm</title><style>' +
    'body{font-family:-apple-system,sans-serif;margin:16px}' +
    'label{display:block;margin:16px 0 4px}' +
    'input,button{width:100%;box-sizing:border-box;font-size:18px;padding:8px}' +
    'button{margin-top:24px}' +
    '</style></head><body><h1>Sleep Alarm</h1>' +
    '<label for="hours">Часов после засыпания</label>' +
    '<input id="hours" type="number" step="0.5" min="1" value="' + settings.hours + '">' +
    '<label for="url">Вебхук (POST)</label>' +
    '<input id="url" type="url" value="' + escapeHtml(settings.url) + '">' +
    '<button id="save" type="button">Сохранить</button>' +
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

function sleepMinutes() {
  return Math.round(loadSettings().hours * 60);
}

// The watch sends WAKE only after READY reaches it. The hours ride along so a
// settings message lost earlier is repaired on every launch.
Pebble.addEventListener('ready', function () {
  sendWithRetry({ ready: 1, sleep_minutes: sleepMinutes() }, 1);
});

// One webhook per run, even if the watch repeats WAKE.
var woke = false;

Pebble.addEventListener('appmessage', function (e) {
  if (e.payload.wake === undefined || woke) {
    return;
  }
  woke = true;
  var url = loadSettings().url;
  var xhr = new XMLHttpRequest();
  // The watch waits for this before exiting, since exiting stops this script.
  function finish(result) {
    console.log('webhook POST ' + url + ' -> ' + result);
    Pebble.sendAppMessage({ done: 1 });
  }
  xhr.onload = function () {
    finish(xhr.status);
  };
  xhr.onerror = function () {
    finish('error');
  };
  xhr.ontimeout = function () {
    finish('timeout');
  };
  xhr.open('POST', url);
  // Below the watch's 30 s wait for DONE.
  xhr.timeout = 20000;
  xhr.send();
});

Pebble.addEventListener('showConfiguration', function () {
  Pebble.openURL('data:text/html;charset=utf-8,' + encodeURIComponent(configPage(loadSettings())));
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) {
    return;
  }
  // The phone app may hand back the response already decoded.
  var raw = e.response;
  var settings = JSON.parse(/^\{/.test(raw) ? raw : decodeURIComponent(raw));
  localStorage.setItem('url', settings.url);
  // An empty or unparsable field (e.g. "7,5") arrives as null: keep the old hours.
  // Below 1 h is unreachable: the firmware shows a sleep session only after 60 min.
  if (settings.hours >= 1) {
    localStorage.setItem('hours', String(settings.hours));
    sendWithRetry({ sleep_minutes: sleepMinutes() }, 1);
  }
});
