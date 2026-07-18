// WaveDetector app
//
// Uses the Cardputer ADV's built-in BMI270 accelerometer to estimate boat wave
// activity, and the Grove-attached AT6668 + MAX2659 GNSS module for position.
//
// Wave height is an ACCELEROMETER-BASED ESTIMATE: the vertical acceleration is
// band-pass filtered to wave periods (rejecting quick bumps/vibration on the high
// end and slow bias drift on the low end), then double-integrated to a heave
// (displacement) in meters. It is good for relative/trend readings ("waves are
// getting bigger"), not a survey-grade measurement.
// See README.md in this folder for the full explanation and wiring diagram.
//
// Type "clear" (or "reset") + Enter on the keyboard, or press the G0 button, to
// zero out the running max and history. Press ESC (handled by the launcher) to
// return to the app menu.
//
// Hardware reference: see /CLAUDE.md at the repo root.

#pragma once
#include "../../App.h" // src/App.h
#include <TinyGPSPlus.h>

class WaveDetector : public App {
public:
  const char* name() const override { return "wave_detector"; }
  void onEnter(M5Canvas& canvas) override;
  void onExit() override;
  void loop(M5Canvas& canvas) override;

private:
  // ---------------- Config ----------------
  static constexpr uint32_t INTERVAL_MS       = 4000;  // wave-tracking interval length
  static constexpr int      GRAPH_POINTS      = 24;    // ~96s of interval history
  static constexpr float    GRAVITY_LP_TAU_S  = 2.0f;  // gravity-direction low-pass time constant
  static constexpr float    G_TO_MPS2         = 9.80665f;
  // The physics stays in meters internally (SI units); only the on-screen
  // readout is converted to inches.
  static constexpr float    M_TO_IN           = 39.3701f;

  // Band-pass applied to vertical acceleration before integrating, so the result
  // only reflects real wave-scale motion:
  //   - low-pass cutoff rejects fast bumps/taps/vibration (anything faster than a
  //     couple of seconds isn't a wave).
  //   - high-pass cutoff rejects slow sensor bias/drift.
  // Net pass-band ~0.05-0.5 Hz => periods ~2-20s, i.e. real swell.
  static constexpr float ACCEL_LOWPASS_HZ  = 0.5f;   // reject motion faster than ~2s
  static constexpr float ACCEL_HIGHPASS_HZ = 0.05f;  // reject drift slower than ~20s

  // Extra leak applied during integration itself, as a safety net against residual
  // drift the band-pass doesn't fully remove. Cutoff below the lowest wave
  // frequency we care about.
  static constexpr float INTEGRATOR_LEAK_HZ = 0.04f; // ~25s time constant

  // Grove port on Cardputer ADV: G2=yellow, G1=white, 5V=red, GND=black.
  // GPS unit wiring is unit-perspective (yellow=unit RX, white=unit TX), so from the
  // MCU's side: G2 transmits to the GPS, G1 receives from the GPS.
  static constexpr int      GPS_RX_PIN = 1; // Cardputer RX <- GPS TX (white)
  static constexpr int      GPS_TX_PIN = 2; // Cardputer TX -> GPS RX (yellow)
  static constexpr uint32_t GPS_BAUD   = 115200;

  static constexpr uint32_t DRAW_INTERVAL_MS = 150;
  static constexpr uint32_t GPS_FIX_STALE_MS = 5000;
  static constexpr size_t   CMD_MAX_LEN      = 40;

  // GPS track mini-map: one point captured per minute, ~2 hours of history.
  static constexpr int      MAP_POINTS     = 120;
  static constexpr uint32_t MAP_CAPTURE_MS = 60000;

  // Manual zoom, layered on top of the auto-fit-to-track view (see drawMap()).
  static constexpr float    MAP_ZOOM_STEP = 1.5f;  // multiplier per +/- press
  static constexpr float    MAP_ZOOM_MIN  = 0.25f; // zoomed out 4x beyond auto-fit
  static constexpr float    MAP_ZOOM_MAX  = 16.0f; // zoomed in 16x beyond auto-fit
  static constexpr uint32_t ZOOM_MSG_MS   = 1200;  // how long the "just zoomed" banner stays up

  // ---------------- State ----------------
  HardwareSerial GPSSerial{2};
  TinyGPSPlus gps;

  // Slow low-pass estimate of the gravity vector, used to find "vertical" without
  // caring how the device is mounted/oriented.
  bool  gGravityInit = false;
  float gLpX = 0, gLpY = 0, gLpZ = -1.0f;

  // Band-pass filter state (vertical acceleration, m/s^2): two cascaded low-pass
  // stages (for a steeper rolloff) feeding one high-pass stage.
  float bpLp1 = 0.0f, bpLp2 = 0.0f;
  float bpHpPrevIn = 0.0f, bpHpPrevOut = 0.0f;

  // Integrator state: band-passed accel -> velocity -> heave (position).
  float velocity = 0.0f; // m/s
  float heave    = 0.0f; // m

  bool     imuTimeInit = false;
  uint32_t lastImuMicros = 0;

  // Per-interval bookkeeping.
  uint32_t intervalStartMs   = 0;
  float    intervalHeaveMin  = 0, intervalHeaveMax  = 0;
  float    intervalAccelGMin = 0, intervalAccelGMax = 0;

  // Results shown on screen.
  float lastIntervalWaveM = 0.0f;
  float lastIntervalWaveG = 0.0f;
  float maxWaveM = 0.0f;
  float maxWaveG = 0.0f;

  float graphHistory[GRAPH_POINTS] = {0};
  int   graphCount = 0;

  // Typed-command input (e.g. "clear" + Enter).
  String cmdBuffer = "";

  uint32_t lastDrawMs = 0;
  bool imuMissing = false;

  // GPS track mini-map state. Ring buffer with memmove-based eviction, same
  // pattern as graphHistory above.
  double   mapLat[MAP_POINTS], mapLon[MAP_POINTS];
  float    mapSpeedKn[MAP_POINTS];
  int      mapCount = 0;
  uint32_t lastMapCaptureMs = 0;

  // Speed range observed so far THIS SESSION, used to color-scale the map.
  // Persists across ring-buffer evictions (doesn't shrink back when an old
  // point falls off), so the color scale stays stable through a session.
  bool  speedRangeInit = false;
  float sessionMinSpeedKn = 0, sessionMaxSpeedKn = 0;

  // Manual map zoom: 1.0 = pure auto-fit; >1 zoomed in, <1 zoomed out.
  float mapZoom = 1.0f;

  // Transient "ZOOM IN/OUT" banner shown briefly after each +/- press.
  uint32_t zoomMsgUntilMs = 0;
  bool     zoomMsgIn = true;

  // ---------------- Internal helpers ----------------
  void resetTracking();
  void pumpGps();
  void handleKeyboard();
  void processImuSample(float ax, float ay, float az);
  void rollIntervalIfDue();
  void captureMapPointIfDue();
  bool hasGpsFix() const;
  void drawScreen(M5Canvas& canvas);
  void drawMap(M5Canvas& canvas, int x, int y, int w, int h);
};
