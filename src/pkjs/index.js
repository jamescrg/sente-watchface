// Weather for Sente, from Open-Meteo (no API key needed).
var Clay = require('@rebble/clay');
var clayConfig = require('./config');
var clay = new Clay(clayConfig, null, { autoHandleEvents: false });

// Choices saved by the settings page.
function settings() {
  try {
    return JSON.parse(localStorage.getItem('clay-settings')) || {};
  } catch (e) {
    return {};
  }
}

// Fahrenheit until Celsius is chosen.
function units() {
  return settings().UNITS === 'celsius' ? 'celsius' : 'fahrenheit';
}

// Weather is shown unless it has been switched off.
function weatherEnabled() {
  var show = settings().SHOW_WEATHER;
  return !(show === false || show === 0);
}

// An alert is shown unless it has been switched off.
function alertEnabled(key) {
  var on = settings()[key];
  return !(on === false || on === 0) ? 1 : 0;
}

// WMO weather code -> icon index understood by the watch.
// 0 clear, 1 partly cloudy, 2 cloudy, 3 fog, 4 rain, 5 snow, 6 thunder
function iconFor(code) {
  if (code === 0) return 0;
  if (code === 1 || code === 2) return 1;
  if (code === 3) return 2;
  if (code === 45 || code === 48) return 3;
  if ((code >= 71 && code <= 77) || code === 85 || code === 86) return 5;
  if (code >= 95) return 6;
  if (code >= 51 && code <= 82) return 4;
  return 2;
}

var REQUEST_TIMEOUT_MS = 15000;
var RETRY_DELAY_MS = 60000;
var MAX_ATTEMPTS = 3;

function fetchWeather(lat, lon, attempt) {
  attempt = attempt || 1;
  // Two decimal places (~1 km) is plenty for weather and keeps the location coarse.
  var url = 'https://api.open-meteo.com/v1/forecast?latitude=' + lat.toFixed(2) +
    '&longitude=' + lon.toFixed(2) +
    '&current=temperature_2m,weather_code,is_day' +
    '&daily=sunrise,sunset&forecast_days=2&timeformat=unixtime&timezone=auto' +
    '&temperature_unit=' + units();

  function failed(why) {
    console.log('Weather ' + why + ' (attempt ' + attempt + ')');
    if (attempt < MAX_ATTEMPTS) {
      setTimeout(function () { fetchWeather(lat, lon, attempt + 1); }, RETRY_DELAY_MS);
    }
  }

  var xhr = new XMLHttpRequest();
  xhr.timeout = REQUEST_TIMEOUT_MS;
  xhr.onload = function () {
    var msg;
    try {
      if (xhr.status !== 200) return failed('returned HTTP ' + xhr.status);
      var data = JSON.parse(xhr.responseText);
      var cur = data.current;
      msg = {
        TEMPERATURE: Math.round(cur.temperature_2m),
        CONDITION: iconFor(cur.weather_code),
        IS_DAY: cur.is_day ? 1 : 0
      };
      // Sunrise/sunset for today and tomorrow let the watch flip sun and moon on its own.
      var daily = data.daily;
      if (daily && daily.sunrise && daily.sunrise.length >= 2 && daily.sunset.length >= 2) {
        msg.SUNRISE = daily.sunrise[0];
        msg.SUNSET = daily.sunset[0];
        msg.SUNRISE_NEXT = daily.sunrise[1];
        msg.SUNSET_NEXT = daily.sunset[1];
      }
    } catch (e) {
      return failed('parse failed: ' + e);
    }
    Pebble.sendAppMessage(msg, null, function () { console.log('Weather could not be sent to the watch'); });
  };
  xhr.onerror = function () { failed('request failed'); };
  xhr.ontimeout = function () { failed('request timed out'); };
  xhr.open('GET', url);
  xhr.send();
}

// Last successful location, used when the phone cannot get a fix.
function savedLocation() {
  try {
    var loc = JSON.parse(localStorage.getItem('last-location'));
    return loc && typeof loc.lat === 'number' && typeof loc.lon === 'number' ? loc : null;
  } catch (e) {
    return null;
  }
}

function updateWeather() {
  if (!weatherEnabled()) return;   // no location lookup or request when weather is off
  navigator.geolocation.getCurrentPosition(
    function (pos) {
      var loc = { lat: pos.coords.latitude, lon: pos.coords.longitude };
      localStorage.setItem('last-location', JSON.stringify(loc));
      fetchWeather(loc.lat, loc.lon);
    },
    function (err) {
      var loc = savedLocation();
      console.log('Location failed: ' + err.message + (loc ? '; using last known location' : ''));
      if (loc) fetchWeather(loc.lat, loc.lon);
    },
    { timeout: 15000, maximumAge: 30 * 60 * 1000 }
  );
}

Pebble.addEventListener('ready', updateWeather);
Pebble.addEventListener('appmessage', updateWeather);

Pebble.addEventListener('showConfiguration', function () {
  Pebble.openURL(clay.generateUrl());
});

Pebble.addEventListener('webviewclosed', function (e) {
  if (!e || !e.response) return;
  clay.getSettings(e.response);   // saves the choices on the phone
  Pebble.sendAppMessage({
    SHOW_WEATHER: weatherEnabled() ? 1 : 0,
    ALERT_PHONE: alertEnabled('ALERT_PHONE'),
    ALERT_QUIET: alertEnabled('ALERT_QUIET'),
    ALERT_BATTERY: alertEnabled('ALERT_BATTERY')
  }, updateWeather, function () {
    console.log('Settings could not be sent to the watch');
  });
});
