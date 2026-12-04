# Sente

Date, time, weather. A clean Pebble watchface that shows nothing else until something needs
your attention.

Named for *sente*, the initiative in the game of Go: the move that keeps you a step ahead.

- **Alerts:** no status bar. A line of icons appears along the bottom only while it applies:
  battery under 25% or charging, phone disconnected, Quiet Time on. The other rows close up to
  make room. Each alert can be switched off.
- **Weather:** from [Open-Meteo](https://open-meteo.com) using the phone's location, refreshed
  every 30 minutes, with retries when a refresh fails. Sunrise and sunset times are sent to the
  watch so the sun/moon icon flips on time.
- **Settings:** show or hide the weather, temperature units, and which alerts appear, via the settings page in the Pebble phone app.

## Build and install

    pebble build
    pebble install --emulator emery        # Time 2 emulator
    pebble install --adb <device-serial>   # watch, through a USB-connected Android phone

## Fonts

- Time and temperature: Fjalla One, SIL Open Font License (`resources/fonts/FjallaOne-OFL.txt`).
- Date (Time 2 and Round 2): Barlow Condensed SemiBold, SIL Open Font License
  (`resources/fonts/BarlowCondensed-OFL.txt`).

## Licence

MIT; see `LICENSE`. The bundled fonts keep their own licences, noted above.
