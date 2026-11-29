# Sente

Time, date, weather. A clean Pebble watchface with status icons on top.

Named for *sente*, the initiative in the game of Go: the move that keeps you a step ahead.

- **Top row:** Bluetooth link (red and struck through when disconnected), Quiet Time sign,
  charging bolt, battery.
- **Weather:** from [Open-Meteo](https://open-meteo.com) using the phone's location, refreshed
  every 30 minutes, with retries when a refresh fails. Sunrise and sunset times are sent to the
  watch so the sun/moon icon flips on time.
- **Settings:** temperature units, via the settings page in the Pebble phone app.

## Build and install

    pebble build
    pebble install --emulator emery        # Time 2 emulator
    pebble install --adb <device-serial>   # watch, through a USB-connected Android phone

## Fonts

- Time and temperature: Fjalla One, SIL Open Font License (`resources/fonts/FjallaOne-OFL.txt`).
- Date (Time 2 and Round 2): Barlow Condensed SemiBold, SIL Open Font License
  (`resources/fonts/BarlowCondensed-OFL.txt`).
