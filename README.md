# m5_cardputer

An app launcher firmware for the **M5Stack Cardputer ADV** (ESP32-S3 handheld with keyboard +
LCD). The device boots into a menu of apps; pick one and press **Enter** to launch it, press
**ESC** (the top-left `` ` `` key) at any time to return to the menu.

For full hardware pinouts, the launcher/app architecture, and build/flash instructions, see
**[CLAUDE.md](CLAUDE.md)** — this README just summarizes.

## Hardware

- **M5Stack Cardputer ADV** — ESP32-S3, 240×135 LCD, 56-key keyboard, BMI270 IMU, speaker,
  microSD, Grove port, 1750 mAh battery.
- **AT6668 + MAX2659 GNSS unit** (M5 GPS/BDS Unit v1.1) — plugged into the Grove port, used by
  `wave_detector`; UART 115200 8N1, multi-constellation NMEA output.

## Repo layout

There's exactly **one buildable firmware**, `cardputer/` — it's the launcher, and every app is
compiled into it (an ESP32 sketch is always a single binary; there's no runtime loading of
separate per-folder sketches). Each subfolder under `src/apps/` is one app:

```
cardputer/
  cardputer.ino              # the launcher: menu, app registry, ESC handling
  src/
    App.h                    # interface every app implements
    apps/
      wave_detector/
        WaveDetector.h/.cpp
        README.md
      music/
        Music.h/.cpp
        README.md
```

## Quick start

```bash
# one-time
arduino-cli lib install TinyGPSPlus M5Cardputer     # M5Unified + M5GFX are already installed

FQBN="esp32:esp32:m5stack_cardputer:CDCOnBoot=cdc,USBMode=hwcdc,FlashSize=8M,PartitionScheme=default_8MB"
arduino-cli compile --fqbn "$FQBN" cardputer
arduino-cli upload -p /dev/ttyACM0 --fqbn "$FQBN" cardputer
arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200
```

## Using the device

- **Menu:** `;` moves up, `.` moves down, **Enter** launches the highlighted app. Battery
  percentage is shown bottom-right (green with a `+` prefix while charging).
- **Inside an app:** press **ESC** (the top-left `` ` `` key) to exit back to the menu at any
  time — each app's own controls are documented in its README below.

## Apps

| App | Description |
|---|---|
| [`wave_detector`](cardputer/src/apps/wave_detector) | Uses the built-in accelerometer to estimate wave height on a boat: shows the largest wave since tracking started, the wave seen in the last 4-second interval, a rolling graph of recent wave activity, the current GPS position/speed/heading, and a mini-map of your GPS track colored by speed. |
| [`music`](cardputer/src/apps/music) | Turns the keyboard into a small piano — pressing keys plays tones through the speaker, piano-style two-row layout, `-`/`=` to shift octave. |

## Adding a new app

See the "How to add a new app" recipe in [CLAUDE.md](CLAUDE.md).
