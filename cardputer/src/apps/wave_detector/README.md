# wave_detector

Tracks boat wave activity using the Cardputer ADV's built-in **BMI270 accelerometer**, and
shows the current **GPS position/speed/heading** from a Grove-attached **AT6668 + MAX2659**
GNSS module.

Launch it from the device's app menu (see the [root README](../../../README.md) for how the
launcher works). Press **ESC** (the top-left `` ` `` key) at any time to return to the menu.

## What it shows

```
WAVE DETECTOR              FIX
MAX  70.9in (0.42g)    ┌────────┐
4s   47.2in (0.28g)    │   map  │
┌─────────────────┐    │  path  │
│ ▂▃▅▇▆▄▃▂▂▃▅▆▇█▆ │    │  here  │
└─────────────────┘    └────────┘
37.77490,-122.41940 8sat
5.2kn  hdg 210
> clear=reset  ESC=menu
```

- **MAX** — the largest wave (peak-to-peak estimated heave) seen since tracking started (or
  since the last reset), in inches, with the raw peak-to-peak vertical acceleration in g shown
  smaller alongside as a sanity reference.
- **4s** — the wave seen during the previous 4-second interval, same units.
- **Graph** — a bar per 4-second interval (last ~96s), auto-scaled to the running max, so you
  can see activity trending up or down over the last minute and a half.
- **GPS lines** — decimal lat/lon + satellite count, then speed (knots) and heading (degrees).
  Shows `--` placeholders until a fix is acquired.
- **Mini-map** (right ~30% of the screen) — plots your GPS track, one point captured per
  minute (up to ~2 hours of history). **Your current position is always centered** in the map
  (marked with a bright white dot) — the view auto-scales around it based on how far the
  farthest buffered point is, rather than a plain bounding-box fit, so "here" never ends up
  stuck at an edge or corner as the track grows. Each segment is colored by the speed recorded
  at the point being added, scaled between the slowest (blue) and fastest (red) speed seen so
  far this session — so the color always shows relative pace, not an absolute knots value.
  Shows "no track yet" before the first point is captured (needs a GPS fix). The map doesn't
  preserve true north-up scale/aspect — it's meant for a rough sense of shape and direction
  relative to where you are now, not navigation.
  - **Zoom:** `+` zooms in, `-` zooms out (immediately, no Enter needed — these never affect
    the typed command line below). Zoom is a multiplier on top of the auto-fit view, so the map
    still auto-widens as your track grows at any zoom level — `+`/`-` just bias the same view
    tighter or looser. A small `1.5x`-style indicator appears in the map's top-left corner
    whenever zoom isn't at its 1.0x default, and a brief "ZOOM IN/OUT" banner pops up in the
    middle of the screen for about a second after each press. Zooming in enough that part of
    the track falls outside the map's box just clips it cleanly rather than drawing over the
    rest of the screen.
- **FIX / NO FIX** indicator, top-right.
- **Command prompt** (bottom line) — type on the physical keyboard and press **Enter**:
  - `clear` or `reset` — zero out the running max, the last-interval reading, the graph, and
    the map (track, speed-color range, and zoom back to 1.0x).
  - Backspace works while typing; unrecognized input is just discarded on Enter.
- The physical **G0 button** (`M5.BtnA`) is a one-press shortcut for the same reset.
- **ESC** exits back to the app menu — tracking state resets the next time you launch the app
  (re-entering calls `onEnter()`, which starts a fresh baseline, a fresh map, and re-opens the
  GPS UART).

## How wave height is estimated (read this before trusting the numbers)

There's no direct "wave height" sensor here — it's derived from the accelerometer:

1. A slow low-pass filter tracks the gravity vector, so the "vertical" axis is found
   automatically regardless of how the device is mounted/oriented on the boat.
2. Instantaneous acceleration is projected onto that axis and the static 1g baseline
   subtracted, leaving the dynamic vertical acceleration.
3. That vertical acceleration is **band-pass filtered** before anything else: a low-pass
   (~0.5 Hz cutoff) rejects fast bumps, taps, and vibration — anything faster than a couple of
   seconds isn't a wave — and a high-pass (~0.05 Hz cutoff) rejects slow sensor bias/drift. The
   surviving band (~0.05–0.5 Hz, i.e. ~2–20s periods) is real swell-scale motion.
4. The band-passed signal is **double-integrated** (accel → velocity → heave), with a light
   extra leak at each integration stage as a safety net against any residual drift the
   band-pass doesn't fully remove.
5. Each 4-second interval, the peak-to-peak swing of that estimated heave is the "wave height"
   for that interval. The underlying physics is computed in meters (SI units); the on-screen
   reading is converted to inches purely for display.

**Important:** because of the band-pass, a fast few-inch hand bump or tap should read close to
**0 in** — that's correct, a sub-second jolt isn't a wave. Only slow, seconds-long rocking (the
kind actual swell produces) should move the numbers.

This is good for **relative/trend** readings ("waves are picking up") — it is **not**
survey-grade wave-height measurement, and will still drift a little over very long sessions;
use `clear` to start a fresh baseline whenever you want.

## Wiring

GNSS module (M5 GPS/BDS Unit v1.1, AT6668 + MAX2659) into the Cardputer ADV's Grove port:

| Grove wire | Cardputer ADV pin | GPS unit side |
|---|---|---|
| Black | GND | GND |
| Red | 5V | 5V |
| Yellow | **G2** | GPS RX (module receives) |
| White | **G1** | GPS TX (module transmits) |

UART: 115200 baud, 8N1, NMEA-0183 output, parsed with **TinyGPSPlus**.

Full board pinout, launcher architecture, and general build/flash instructions: see
[`/CLAUDE.md`](../../../../CLAUDE.md).

## Build & flash

This app is compiled as part of the `cardputer` launcher firmware, not standalone — see the
[root README](../../../README.md) for the full build/flash commands. In short:

```bash
arduino-cli lib install TinyGPSPlus M5Cardputer   # if not already installed

FQBN="esp32:esp32:m5stack_cardputer:CDCOnBoot=cdc,USBMode=hwcdc,FlashSize=8M,PartitionScheme=default_8MB"
arduino-cli compile --fqbn "$FQBN" cardputer
arduino-cli upload -p /dev/ttyACM0 --fqbn "$FQBN" cardputer
```

## Troubleshooting

- **Screen says "No IMU detected!"** — the BMI270 wasn't found on the shared I2C bus (G8/G9);
  check nothing else is holding that bus, and that you're running on real Cardputer ADV
  hardware (not a plain Cardputer, which has a different IMU/none). Press ESC to return to the
  menu; other apps that don't need the IMU are unaffected.
- **Always shows "NO FIX"** — GPS needs a clear sky view and can take 30s to a few minutes to
  get a first fix; indoors is often impossible. Confirm wiring (yellow→G2, white→G1) matches the
  table above; a swapped TX/RX pair is the most common wiring mistake.
- **Wave numbers look wrong / drifting** — this is expected behavior of an accelerometer-based
  estimate over long sessions; type `clear` + Enter (or press G0) to start a fresh baseline.
- **Typed letters don't show up on the prompt** — make sure the launcher was built with the
  `M5Cardputer` library installed (not just `M5Unified`); without it the keyboard read path
  isn't compiled in correctly.
