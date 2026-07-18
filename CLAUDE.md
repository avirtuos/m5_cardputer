# CLAUDE.md

This repo is an **app launcher firmware** for the **M5Stack Cardputer ADV**, an ESP32-S3
handheld with a keyboard, LCD, and a Grove port that currently has an **AT6668 + MAX2659 GNSS
module** attached. The device boots into a menu of apps; the user picks one with the keyboard
and presses Enter to launch it, and ESC returns to the menu from inside any app. This file is
the onboarding reference for any agent working in this repo — read it before writing or
modifying an app.

Facts below were verified directly against the connected hardware and the installed
`M5Unified`/`M5Cardputer`/`esp32` Arduino core sources (not just marketing docs), so trust
this file over general/remembered knowledge about M5Stack boards.

## Repo layout — launcher + apps

**Key constraint:** an ESP32/Arduino sketch always compiles to one firmware binary — there is
no runtime loading of separate per-folder sketches. "Each subfolder is an app" is realized as:
one buildable sketch (the launcher, `cardputer/`) that compiles every app in as a C++ class,
and switches between them in memory. This is the only way to support "ESC returns to the menu."

```
cardputer/                        # the one buildable sketch
  cardputer.ino                   # menu, app registry, main loop, ESC handling
  src/
    App.h                         # interface every app implements
    apps/
      wave_detector/              # each subfolder here == one app
        WaveDetector.h / .cpp
        README.md
      music/
        Music.h / .cpp
        README.md
```
- Arduino/arduino-cli compiles everything under a sketch's `src/` recursively, but **only the
  sketch's own root directory is on the include search path** — not `src/` or its
  subdirectories. So headers inside `src/apps/<name>/` must reach `App.h` (or each other) with
  an explicit relative path, e.g. `#include "../../App.h"` from `src/apps/<name>/Foo.h`. The
  top-level `cardputer.ino` *can* reach it as `#include "src/App.h"` since that path is relative
  to the sketch root, which is on the include path.
- The sketch's `.ino` basename must equal its folder name — `cardputer/cardputer.ino` (Arduino
  requirement).
- When adding a new app, create a new folder under `cardputer/src/apps/` — see "How to add a
  new app" near the end of this file for the full recipe.

---

## Board: M5Stack Cardputer ADV

- **MCU:** ESP32-S3FN8 (Stamp-S3A core module), 8 MB flash, native USB (no separate USB-UART
  chip). VID:PID `303a:1001`. Plugging it in creates `/dev/ttyACM0` (Linux) — no CH340/CP210x
  driver needed.
- **Display:** ST7789V2, 1.14" IPS, **240×135px**. Pins: BL=G38, RST=G33, RS=G34, DAT=G35,
  SCK=G36, CS=G37. Access it via `M5.Display` (M5GFX) — don't hand-roll pin config.
- **Keyboard:** 56-key (4×14) matrix, TCA8418RTWR I2C controller. I2C: SDA=G8, SCL=G9, INT=G11.
  This is the **same I2C bus as the IMU**. Reading it requires the **M5Cardputer** library (not
  part of `M5Unified`) — see the quickstart below. There's no dedicated ESC key/flag: the
  physical top-left key reports as `` ` `` (backtick); the launcher uses it as ESC (see below).
- **IMU:** **BMI270** 6-axis accel+gyro, on the shared I2C bus (G8/G9). Read via
  `M5.Imu` (see snippet below) — `M5Unified` auto-detects the BMI270 on this board, you do not
  address it manually.
- **Grove port (HY2.0-4P):** **G2 = yellow, G1 = white, 5V = red, GND = black.**
  These are bare GPIOs — not a dedicated peripheral. `M5Unified`'s internal board table lists
  them as the board's "external I2C" pins (SDA=G1, SCL=G2), but that mapping is only activated
  in software if you set `cfg.external_imu = true` or `cfg.external_rtc = true` in `M5.config()`
  before `M5.begin()`. **Leave both false** (the default) if you want to use the Grove pins for
  something else, e.g. plain `HardwareSerial` for a UART Grove device like the GPS unit below —
  otherwise `M5.begin()` will claim the pins for I2C and your UART won't work.
- **Audio:** ES8311 codec + NS4150B amp, 1W/8Ω speaker, MEMS mic, headphone jack. I2S pins:
  SCLK=G41, ASDOUT=G46, LRCK=G43, DSDIN=G42. Use `M5.Speaker` / `M5.Mic`.
- **microSD:** CS=G12, MOSI=G14, CLK=G40, MISO=G39.
- **IR emitter:** TX on G44.
- **Battery:** 1750 mAh, ADC on G10 (`M5.Power.getBatteryLevel()` etc. via M5Unified — prefer
  the library call over reading the ADC pin directly).
- **EXT bus:** 2.54mm 14-pin expansion header (UART/I2C/SPI/misc GPIO) — most examples in this
  repo won't need it; the Grove port is preferred for simple sensor add-ons.

---

## Attached peripheral: AT6668 + MAX2659 GNSS module (M5 GPS/BDS Unit v1.1)

- **AT6668**: CASIC multi-GNSS chip — receives GPS, BeiDou (BD2/BD3), GLONASS, Galileo, QZSS,
  combined or standalone.
- **MAX2659**: RF LNA in front of the AT6668, improves weak-signal sensitivity.
- **Interface:** UART, **default 115200 baud, 8N1**. Outputs standard **NMEA-0183 4.1**
  sentences (GGA, RMC, etc.).
- **Wiring (Grove HY2.0-4P, unit-side pin meaning):** Yellow = unit **RX**, White = unit **TX**,
  Red = 5V, Black = GND.
- **On the Cardputer ADV** this means, from the MCU's point of view:
  - **G2 (yellow) → GPS RX** — MCU transmits to the GPS on this pin.
  - **G1 (white) ← GPS TX** — MCU receives GPS data on this pin.
- **Firmware pattern:**
  ```cpp
  HardwareSerial GPSSerial(2);           // pick any free UART unit, e.g. UART2
  GPSSerial.begin(115200, SERIAL_8N1, /*RX=*/1, /*TX=*/2);
  // then feed bytes to TinyGPSPlus:
  //   while (GPSSerial.available()) gps.encode(GPSSerial.read());
  ```
  Parse with the **TinyGPSPlus** library (`arduino-cli lib install TinyGPSPlus`) — this is the
  same library M5 ships for their GPS units.
- **Do not** set `cfg.external_imu` / `cfg.external_rtc` in `M5.config()` (see Grove note
  above) or `M5.begin()` will silently take over G1/G2 for I2C and the GPS UART will go dark.
- Cold start / no-fix behavior: `TinyGPSPlus`'s `.location.isValid()` / `.satellites.isValid()`
  stay false until a fix is acquired (can take 30s–a few minutes outdoors on first fix) — always
  guard reads and show a "no fix" state in the UI rather than stale/zero values.

---

## Toolchain: how to build and flash

Installed and verified working in this environment:

- `arduino-cli` (core `esp32:esp32` installed, currently 3.3.7)
- Libraries already installed: `M5Unified`, `M5GFX`, `M5Cardputer`, `TinyGPSPlus`. Install once
  more if missing: `arduino-cli lib install TinyGPSPlus M5Cardputer`
- Device shows up at `/dev/ttyACM0`.

**Use the specific board FQBN `esp32:esp32:m5stack_cardputer`**, not the generic
`esp32:esp32:esp32_family` that `arduino-cli board list` auto-suggests — the specific FQBN
exposes the real config-option menu (`CDCOnBoot`, `FlashSize`, `PartitionScheme`, etc.) needed
for a clean build. `M5Unified` detects the exact board variant (base Cardputer vs. ADV) itself
at runtime via `M5.begin()`, so compiling against the `m5stack_cardputer` board definition is
correct even though this hardware is the ADV revision.

```bash
FQBN="esp32:esp32:m5stack_cardputer:CDCOnBoot=cdc,USBMode=hwcdc,FlashSize=8M,PartitionScheme=default_8MB"

# compile (always the launcher sketch -- there's only one buildable target)
arduino-cli compile --fqbn "$FQBN" cardputer

# upload (native USB — no bootloader button combo needed under normal conditions)
arduino-cli upload -p /dev/ttyACM0 --fqbn "$FQBN" cardputer

# serial monitor
arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200
```

Notes:
- There is only ever one thing to compile: `cardputer/`. Adding a new app does not add a new
  build target — it adds a class the launcher registers (see "How to add a new app" below).
- Sketch file must be named exactly like its parent folder (`cardputer/cardputer.ino`), or
  `arduino-cli compile` will fail to find it.
- If upload hangs waiting for the port: the ESP32-S3 native-USB CDC port can briefly disappear
  and re-enumerate during reset. Re-run the upload command; add `--wait-for-upload-port` if it's
  consistently flaky in a given shell/USB setup.
- `FlashSize=8M` matches this board's actual 8 MB flash — don't leave it at the 4M default.

---

## The App interface and launcher (`cardputer/src/App.h`, `cardputer/cardputer.ino`)

```cpp
class App {
public:
  virtual ~App() {}
  virtual const char* name() const = 0;
  virtual void onEnter(M5Canvas& canvas) {}   // setup when launched from the menu
  virtual void onExit() {}                     // cleanup when ESC'd back to the menu
  virtual void loop(M5Canvas& canvas) = 0;     // one frame while this app is active
};
```
- The launcher owns a **single shared `M5Canvas`** (there's no PSRAM on this board, so one
  ~65 KB full-screen sprite is much cheaper than allocating one per app) and passes it to
  whichever app is active.
- The launcher calls `M5Cardputer.update()` **exactly once per loop, before dispatching to the
  active app** — apps must NOT call it again (calling it twice is harmless but redundant; the
  convention is the launcher owns it).
- **ESC is fully handled by the launcher**, not by apps: it edge-detects the top-left `` ` ``
  key (``M5Cardputer.Keyboard.isKeyPressed('`')``, debounced against the previous frame since
  `isKeyPressed` is level-based, not an edge event) and, on press, calls the active app's
  `onExit()` and switches back to the menu. **Apps never need to check for ESC themselves.**
- Menu navigation is `;` (up) / `.` (down) / Enter (launch) — there are no arrow keys on this
  keyboard's map.
- `onEnter`/`onExit` exist so re-launching an app after leaving it starts clean (e.g.
  `wave_detector` re-opens its GPS `HardwareSerial` and resets its tracking state each time;
  `music` resets to the default octave and stops any playing tones on exit).

## M5Unified/M5Cardputer quickstart (patterns used across apps)

```cpp
#include <M5Cardputer.h> // pulls in M5Unified + M5GFX; adds the ADV keyboard

// setup() (in cardputer.ino only -- apps don't call begin()):
auto cfg = M5.config();
// cfg.external_imu / cfg.external_rtc: leave FALSE so Grove pins (G1/G2) stay free for UART.
M5Cardputer.begin(cfg, true); // second arg enables the physical keyboard
M5.Display.setRotation(1);    // landscape, 240x135

// loop() (in cardputer.ino only):
M5Cardputer.update(); // updates M5 (buttons/etc) AND the keyboard state

// Inside an app's loop(canvas), reading the IMU:
if (M5.Imu.update()) {          // only truthy when the BMI270 has a fresh sample ready
  auto d = M5.Imu.getImuData(); // d.accel.x/y/z in g
}

// Inside an app's loop(canvas), reading typed keys:
if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
  auto st = M5Cardputer.Keyboard.keysState();
  for (char c : st.word) { /* typed character */ }
  if (st.del)   { /* backspace */ }
  if (st.enter) { /* submit line */ }
}
```

- **Keyboard:** use the **M5Cardputer** library (`arduino-cli lib install M5Cardputer`), not
  plain `M5Unified` — it wraps M5Unified and auto-detects the right keyboard driver for this
  board (TCA8418 on ADV vs. the GPIO matrix on the original Cardputer), so the same code works
  on both. `M5.Imu`/`M5.Display` stay accessible via the global `M5` exactly as before.
  `M5Cardputer.Keyboard.keysState().word` gives you the printable characters typed since the
  last check; `.del`/`.enter` are separate flags for backspace/Enter. The physical `G0` button
  is still `M5.BtnA` (`wasClicked()`).
- **`isKeyPressed(char)` is level-based**, not an edge event — it's true every frame the key is
  physically held. For a "fire once per press" action, this codebase uses two different
  edge-detection idioms depending on the situation:
  - **Simultaneous multi-key chords** (`Music::handleKeys()`'s `prevHeld[]` array, or
    `cardputer.ino`'s `escPressedEdge()` for a single dedicated key): explicitly track the
    previous frame's held state yourself and act on the 0→1 transition. Needed when more than
    one of the keys you care about can be held at once.
  - **Single-key-at-a-time actions** (`WaveDetector::handleKeyboard()`'s typed `clear`/`reset`
    command, and its `+`/`-` map-zoom shortcuts): gate the whole handler on
    `Keyboard.isChange() && Keyboard.isPressed()` and act inside that block. For normal typing
    (one key down at a time) this already only fires once per press, so no separate per-key
    tracking array is needed — simpler, but relies on the assumption that the keys involved
    aren't typically pressed simultaneously with each other.
- **IMU sampling — always gate on `M5.Imu.update()`.** Its return value reflects the BMI270's
  actual data-ready interrupt, so it's only truthy when a genuinely new sample exists (native
  ODR ~100 Hz). **Don't** call `M5.Imu.getAccel()` directly in a free-running `loop()` with no
  gating — you'll silently re-read the same stale sample many times per real update, with
  irregular `dt`, which breaks any filtering/integration math downstream (this caused a real
  bug in `wave_detector`: ungated sampling let fast bumps read as much larger than they were).
  Compute `dt` from `micros()` **between successive `update()`-gated samples**, not between
  loop iterations.
- If you need to band-pass or otherwise filter an IMU-derived signal (e.g. estimating
  displacement from acceleration), do it **before** integrating: low-pass to reject
  high-frequency noise/bumps, high-pass to reject slow bias/drift, *then* integrate — see
  `cardputer/src/apps/wave_detector/WaveDetector.cpp` for a worked example (two cascaded
  1-pole low-pass stages + one high-pass stage, then leaky double-integration).
- **Speaker:** `M5.Speaker.tone(frequency, durationMs, channel=-1, stopCurrentSound=true)`
  plays a tone; `channel=-1` auto-picks one of 8 virtual channels. Pass
  `stopCurrentSound=false` to let notes overlap (chords) instead of cutting off what's already
  playing — this is how `music` gets polyphony. `setVolume(0-255)`, `setChannelVolume(ch, v)`,
  `stop()` / `stop(channel)` round out the basics. Enabled by default; the ADV's amp-enable
  callback is handled internally by M5Unified, no extra config needed.
- Prefer an off-screen `M5Canvas` (from `M5GFX.h`, included transitively) and
  `canvas.pushSprite(0, 0)` for anything redrawn every frame — avoids flicker vs. drawing
  straight to `M5.Display`. In this repo the canvas is owned by the launcher and passed into
  each app's `loop()`/`onEnter()` — don't create a second one inside an app.

## How to add a new app

1. `mkdir cardputer/src/apps/<name>` and create `<Name>.h` / `<Name>.cpp` there.
2. `<Name>.h`: `#include "../../App.h"` (relative path — see the include-path note above),
   `class <Name> : public App { ... };` implementing at least `name()` and `loop(canvas)`; add
   `onEnter`/`onExit` if the app needs setup/teardown (peripherals, resetting state).
3. In `cardputer.ino`: `#include "src/apps/<name>/<Name>.h"`, add a `static <Name> <name>App;`
   instance, and add `&<name>App` to the `apps[]` array — it now appears in the menu
   automatically.
4. Write `cardputer/src/apps/<name>/README.md` (what it does, controls, wiring if any).
5. Compile the one buildable target: `arduino-cli compile --fqbn "$FQBN" cardputer`.

## Gotchas

- IMU and keyboard share one I2C bus (G8/G9) — don't reconfigure that bus for anything else.
- The Grove port pins are plain GPIOs reused for different jobs (I2C vs UART) depending on what
  you initialize in software — see the GNSS wiring section above before adding another Grove
  device.
- Native USB re-enumerates on flash/reset; if a monitor or upload seems stuck, check
  `arduino-cli board list` again — the port path can (rarely) change.
- Don't leave `loop()` blocked by a long `delay()` if you're reading the keyboard — the
  TCA8418's event FIFO is only 10 deep and will silently drop keystrokes if it isn't drained
  often enough via `M5Cardputer.update()`.
