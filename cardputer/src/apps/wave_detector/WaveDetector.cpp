#include "WaveDetector.h"

void WaveDetector::resetTracking() {
  velocity = 0.0f;
  heave = 0.0f;
  maxWaveM = 0.0f;
  maxWaveG = 0.0f;
  lastIntervalWaveM = 0.0f;
  lastIntervalWaveG = 0.0f;
  memset(graphHistory, 0, sizeof(graphHistory));
  graphCount = 0;
  intervalStartMs = millis();
  intervalHeaveMin = intervalHeaveMax = heave;
  intervalAccelGMin = intervalAccelGMax = 0.0f;
  gGravityInit = false;
  imuTimeInit = false;
  bpLp1 = bpLp2 = 0.0f;
  bpHpPrevIn = bpHpPrevOut = 0.0f;
  cmdBuffer = "";

  mapCount = 0;
  lastMapCaptureMs = millis();
  speedRangeInit = false;
  sessionMinSpeedKn = sessionMaxSpeedKn = 0.0f;
  mapZoom = 1.0f;
  zoomMsgUntilMs = 0;
}

bool WaveDetector::hasGpsFix() const {
  return gps.location.isValid() && gps.location.age() < GPS_FIX_STALE_MS;
}

void WaveDetector::pumpGps() {
  while (GPSSerial.available()) {
    gps.encode(GPSSerial.read());
  }
}

// Reads any newly-typed characters/commands from the physical keyboard.
void WaveDetector::handleKeyboard() {
  if (!M5Cardputer.Keyboard.isChange()) return;
  if (!M5Cardputer.Keyboard.isPressed()) return;

  auto st = M5Cardputer.Keyboard.keysState();

  // '+'/'-' are immediate map-zoom actions, not part of the typed command
  // line -- intercept them here instead of appending to cmdBuffer.
  for (char c : st.word) {
    if (c == '+') {
      mapZoom = min(mapZoom * MAP_ZOOM_STEP, MAP_ZOOM_MAX);
      zoomMsgIn = true;
      zoomMsgUntilMs = millis() + ZOOM_MSG_MS;
    } else if (c == '-') {
      mapZoom = max(mapZoom / MAP_ZOOM_STEP, MAP_ZOOM_MIN);
      zoomMsgIn = false;
      zoomMsgUntilMs = millis() + ZOOM_MSG_MS;
    } else if (cmdBuffer.length() < CMD_MAX_LEN) {
      cmdBuffer += c;
    }
  }
  if (st.del && cmdBuffer.length() > 0) {
    cmdBuffer.remove(cmdBuffer.length() - 1);
  }
  if (st.enter) {
    String cmd = cmdBuffer;
    cmd.trim();
    cmd.toLowerCase();
    if (cmd == "clear" || cmd == "reset") {
      resetTracking();
    }
    cmdBuffer = "";
  }
}

// Processes one fresh accelerometer sample (called only when M5.Imu.update()
// reports new data, so dt reflects the sensor's real ~100Hz output rate instead
// of the loop's free-running speed).
void WaveDetector::processImuSample(float ax, float ay, float az) {
  uint32_t nowUs = micros();
  if (!imuTimeInit) {
    lastImuMicros = nowUs;
    imuTimeInit = true;
    return;
  }
  float dt = (nowUs - lastImuMicros) * 1e-6f;
  lastImuMicros = nowUs;
  if (dt <= 0.0f || dt > 0.5f) return; // guard against boot / stalls

  // Track gravity direction with a slow low-pass so mounting orientation doesn't matter.
  if (!gGravityInit) {
    gLpX = ax; gLpY = ay; gLpZ = az;
    gGravityInit = true;
  }
  float aG = dt / (GRAVITY_LP_TAU_S + dt);
  gLpX += aG * (ax - gLpX);
  gLpY += aG * (ay - gLpY);
  gLpZ += aG * (az - gLpZ);

  float gMag = sqrtf(gLpX * gLpX + gLpY * gLpY + gLpZ * gLpZ);
  if (gMag < 0.1f) return; // avoid divide-by-zero right at boot

  float dirX = gLpX / gMag, dirY = gLpY / gMag, dirZ = gLpZ / gMag;

  // Instantaneous accel projected onto the gravity axis, minus the static 1g
  // baseline, leaves just the dynamic ("vertical") component, in g.
  float alongG    = ax * dirX + ay * dirY + az * dirZ;
  float verticalG = alongG - gMag;
  float verticalMps2 = verticalG * G_TO_MPS2;

  // --- Band-pass the vertical acceleration ---
  // Two cascaded 1-pole low-pass stages (steeper rolloff than a single pole)
  // reject fast bumps/vibration above ACCEL_LOWPASS_HZ.
  float rcLp = 1.0f / (2.0f * PI * ACCEL_LOWPASS_HZ);
  float alphaLp = dt / (rcLp + dt);
  bpLp1 += alphaLp * (verticalMps2 - bpLp1);
  bpLp2 += alphaLp * (bpLp1 - bpLp2);

  // Single-pole high-pass rejects slow bias/drift below ACCEL_HIGHPASS_HZ.
  float rcHp = 1.0f / (2.0f * PI * ACCEL_HIGHPASS_HZ);
  float alphaHp = rcHp / (rcHp + dt);
  float bpOut = alphaHp * (bpHpPrevOut + bpLp2 - bpHpPrevIn);
  bpHpPrevIn = bpLp2;
  bpHpPrevOut = bpOut;

  float bpAccelMps2 = bpOut;
  float bpAccelG = bpAccelMps2 / G_TO_MPS2;

  // Leaky double-integration of the band-passed accel: accel -> velocity -> heave.
  // The leak terms are a safety net against any residual drift the band-pass
  // doesn't fully remove, with a time constant below the lowest wave frequency
  // we care about.
  float leakTauS = 1.0f / (2.0f * PI * INTEGRATOR_LEAK_HZ);
  velocity += bpAccelMps2 * dt;
  velocity -= velocity * (dt / leakTauS);
  heave += velocity * dt;
  heave -= heave * (dt / leakTauS);

  if (heave < intervalHeaveMin) intervalHeaveMin = heave;
  if (heave > intervalHeaveMax) intervalHeaveMax = heave;
  if (bpAccelG < intervalAccelGMin) intervalAccelGMin = bpAccelG;
  if (bpAccelG > intervalAccelGMax) intervalAccelGMax = bpAccelG;
}

void WaveDetector::rollIntervalIfDue() {
  uint32_t now = millis();
  if (now - intervalStartMs < INTERVAL_MS) return;

  lastIntervalWaveM = intervalHeaveMax - intervalHeaveMin;
  lastIntervalWaveG = intervalAccelGMax - intervalAccelGMin;

  if (lastIntervalWaveM > maxWaveM) {
    maxWaveM = lastIntervalWaveM;
    maxWaveG = lastIntervalWaveG;
  }

  if (graphCount < GRAPH_POINTS) {
    graphHistory[graphCount++] = lastIntervalWaveM;
  } else {
    memmove(graphHistory, graphHistory + 1, sizeof(float) * (GRAPH_POINTS - 1));
    graphHistory[GRAPH_POINTS - 1] = lastIntervalWaveM;
  }

  intervalStartMs = now;
  intervalHeaveMin = intervalHeaveMax = heave;
  intervalAccelGMin = intervalAccelGMax = 0.0f;
}

// Captures one GPS track point per MAP_CAPTURE_MS, for the mini-map. If there's
// no fix at the moment the capture is due, that minute's point is just skipped
// (rather than retried every loop) -- the next attempt is a full interval later.
void WaveDetector::captureMapPointIfDue() {
  uint32_t now = millis();
  if (now - lastMapCaptureMs < MAP_CAPTURE_MS) return;
  lastMapCaptureMs = now;

  if (!hasGpsFix()) return;

  float speedKn = gps.speed.isValid() ? gps.speed.knots() : 0.0f;

  if (mapCount < MAP_POINTS) {
    mapLat[mapCount] = gps.location.lat();
    mapLon[mapCount] = gps.location.lng();
    mapSpeedKn[mapCount] = speedKn;
    ++mapCount;
  } else {
    memmove(mapLat, mapLat + 1, sizeof(double) * (MAP_POINTS - 1));
    memmove(mapLon, mapLon + 1, sizeof(double) * (MAP_POINTS - 1));
    memmove(mapSpeedKn, mapSpeedKn + 1, sizeof(float) * (MAP_POINTS - 1));
    mapLat[MAP_POINTS - 1] = gps.location.lat();
    mapLon[MAP_POINTS - 1] = gps.location.lng();
    mapSpeedKn[MAP_POINTS - 1] = speedKn;
  }

  // Track this session's speed range (persists across ring-buffer evictions
  // above) so the map's color scale doesn't jump around as old points age out.
  if (!speedRangeInit) {
    sessionMinSpeedKn = sessionMaxSpeedKn = speedKn;
    speedRangeInit = true;
  } else {
    if (speedKn < sessionMinSpeedKn) sessionMinSpeedKn = speedKn;
    if (speedKn > sessionMaxSpeedKn) sessionMaxSpeedKn = speedKn;
  }
}

void WaveDetector::drawScreen(M5Canvas& canvas) {
  const int W = canvas.width();
  const int H = canvas.height();
  canvas.fillScreen(TFT_BLACK);

  // Right 30% of the screen is the GPS track mini-map; everything else below
  // the title bar is confined to the remaining left column.
  const int mapW = W * 3 / 10;
  const int mapX = W - mapW;
  const int leftW = mapX - 2;

  // Title bar + fix indicator (full width -- sits above the map).
  canvas.setTextSize(1);
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(2, 1);
  canvas.print("WAVE DETECTOR");

  bool hasFix = hasGpsFix();
  const char* fixLabel = hasFix ? "FIX" : "NO FIX";
  canvas.setTextColor(hasFix ? TFT_GREEN : TFT_RED);
  canvas.setCursor(W - canvas.textWidth(fixLabel) - 2, 1);
  canvas.print(fixLabel);

  // Headline: max wave since tracking started. Only the number itself is at
  // textSize(2) -- the label/unit/g-suffix stay at size(1) -- so the whole
  // line fits comfortably in leftW instead of the old full screen width.
  canvas.setTextSize(1);
  canvas.setTextColor(TFT_CYAN);
  canvas.setCursor(2, 12);
  canvas.print("MAX ");
  canvas.setTextSize(2);
  canvas.printf("%4.1f", maxWaveM * M_TO_IN);
  canvas.setTextSize(1);
  canvas.print("in");
  canvas.setTextColor(TFT_DARKGREY);
  canvas.printf(" (%.2fg)", maxWaveG);

  // Secondary: wave seen in the previous interval.
  canvas.setTextColor(TFT_YELLOW);
  canvas.setCursor(2, 30);
  canvas.printf("%lus ", (unsigned long)(INTERVAL_MS / 1000));
  canvas.setTextSize(2);
  canvas.printf("%4.1f", lastIntervalWaveM * M_TO_IN);
  canvas.setTextSize(1);
  canvas.print("in");
  canvas.setTextColor(TFT_DARKGREY);
  canvas.printf(" (%.2fg)", lastIntervalWaveG);

  // Bar graph of recent per-interval wave heights, auto-scaled to the running max.
  const int graphX = 2, graphY = 46;
  const int graphW = leftW - 4, graphH = 40;
  canvas.drawRect(graphX, graphY, graphW, graphH, TFT_NAVY);

  float scaleMax = maxWaveM > 0.1f ? maxWaveM : 0.1f;
  int barW = graphW / GRAPH_POINTS;
  for (int i = 0; i < graphCount; ++i) {
    int barH = (int)((graphHistory[i] / scaleMax) * (graphH - 2));
    barH = constrain(barH, 1, graphH - 2);
    int x = graphX + 1 + i * barW;
    int y = graphY + graphH - 1 - barH;
    canvas.fillRect(x, y, max(1, barW - 1), barH, TFT_CYAN);
  }

  // GPS: position, then speed/heading/satellite count.
  int gpsY = graphY + graphH + 3;
  canvas.setTextColor(TFT_WHITE);
  canvas.setCursor(2, gpsY);
  if (hasFix) {
    canvas.printf("%.5f,%.5f  %dsat", gps.location.lat(), gps.location.lng(),
                  (int)gps.satellites.value());
  } else {
    canvas.print("--.-----,--.-----  --sat");
  }

  canvas.setCursor(2, gpsY + 9);
  if (hasFix && gps.speed.isValid() && gps.course.isValid()) {
    canvas.printf("%.1fkn  hdg %03d", gps.speed.knots(), (int)gps.course.deg());
  } else {
    canvas.print("--.-kn  hdg ---");
  }

  // Command prompt, anchored to the bottom of the left column.
  int promptY = H - 9;
  canvas.setCursor(2, promptY);
  if (cmdBuffer.length() > 0) {
    canvas.setTextColor(TFT_GREEN);
    canvas.printf("> %s_", cmdBuffer.c_str());
  } else {
    canvas.setTextColor(TFT_DARKGREY);
    canvas.print("> clear=reset  ESC=menu");
  }

  drawMap(canvas, mapX, 12, mapW, H - 12);

  // Transient "just zoomed" banner: overlays on top of everything else for a
  // moment after each +/- press, then stops drawing itself once the timer
  // lapses (drawScreen() redraws from scratch every frame, so no separate
  // clear/undo logic is needed).
  if (millis() < zoomMsgUntilMs) {
    char buf[24];
    snprintf(buf, sizeof(buf), "ZOOM %s %.1fx", zoomMsgIn ? "IN" : "OUT", mapZoom);
    canvas.setTextSize(1);
    int tw = canvas.textWidth(buf);
    int bx = (W - tw) / 2 - 3, by = H / 2 - 6;
    canvas.fillRect(bx, by, tw + 6, 12, TFT_BLACK);
    canvas.drawRect(bx, by, tw + 6, 12, TFT_NAVY);
    canvas.setTextColor(TFT_WHITE);
    canvas.setCursor(bx + 3, by + 2);
    canvas.print(buf);
  }

  canvas.pushSprite(0, 0);
}

// GPS track mini-map: draws the captured points as a connected path, with each
// segment colored by the speed recorded at the point being added (blue = the
// slowest speed seen this session, red = the fastest).
void WaveDetector::drawMap(M5Canvas& canvas, int x, int y, int w, int h) {
  canvas.drawRect(x, y, w, h, TFT_NAVY);

  const int px0 = x + 1, py0 = y + 1;
  const int pw = w - 2, ph = h - 2;
  if (pw <= 0 || ph <= 0) return;

  if (mapCount == 0) {
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_DARKGREY);
    canvas.setCursor(px0 + 2, py0 + 2);
    canvas.print("no");
    canvas.setCursor(px0 + 2, py0 + 11);
    canvas.print("track");
    canvas.setCursor(px0 + 2, py0 + 20);
    canvas.print("yet");
    return;
  }

  // Center the view on the most recent point: find how far the farthest
  // buffered point is from it on each axis, then use that as a symmetric
  // half-span. This guarantees the current point always lands exactly in the
  // middle of the map, regardless of the track's shape -- a plain
  // bounding-box fit would place it wherever it happens to fall (often at an
  // edge/corner, since it's usually the newest/most extreme point).
  double curLat = mapLat[mapCount - 1];
  double curLon = mapLon[mapCount - 1];
  double maxAbsLatDelta = 0.0, maxAbsLonDelta = 0.0;
  for (int i = 0; i < mapCount; ++i) {
    double dLat = fabs(mapLat[i] - curLat);
    double dLon = fabs(mapLon[i] - curLon);
    if (dLat > maxAbsLatDelta) maxAbsLatDelta = dLat;
    if (dLon > maxAbsLonDelta) maxAbsLonDelta = dLon;
  }
  // Manual zoom multiplies on top of that auto-fit span (mapZoom==1.0 is a
  // no-op), so the view still auto-widens as the track grows at any zoom
  // level -- +/- just bias the same view tighter or looser.
  maxAbsLatDelta /= mapZoom;
  maxAbsLonDelta /= mapZoom;

  // Floor so a stationary boat (or a single point, or extreme zoom-in) doesn't
  // divide by ~zero -- applied AFTER the zoom division.
  if (maxAbsLatDelta < 0.00025) maxAbsLatDelta = 0.00025;
  if (maxAbsLonDelta < 0.00025) maxAbsLonDelta = 0.00025;

  const double halfW = (pw - 1) / 2.0;
  const double halfH = (ph - 1) / 2.0;

  // Independent-axis projection, centered on the current point -- deliberately
  // not aspect-correct (no cos-latitude correction): for a 70-ish px wide
  // strip showing rough shape/direction, this is simpler and any correction
  // would be neutralized by the per-axis rescale anyway.
  auto toPx = [&](int i, int& outX, int& outY) {
    outX = px0 + (int)(halfW + ((mapLon[i] - curLon) / maxAbsLonDelta) * halfW);
    outY = py0 + (int)(halfH - ((mapLat[i] - curLat) / maxAbsLatDelta) * halfH);
  };

  float speedSpan = sessionMaxSpeedKn - sessionMinSpeedKn;
  if (speedSpan < 0.1f) speedSpan = 0.1f;

  // Zooming in can push older points/segments outside the map's box -- clip
  // drawing to the box so they're cut off cleanly instead of bleeding into
  // the left column or over the map's own border.
  canvas.setClipRect(px0, py0, pw, ph);

  int prevX, prevY;
  toPx(0, prevX, prevY);

  for (int i = 1; i < mapCount; ++i) {
    int curX, curY;
    toPx(i, curX, curY);

    float t = (mapSpeedKn[i] - sessionMinSpeedKn) / speedSpan;
    t = constrain(t, 0.0f, 1.0f);
    uint16_t color = canvas.color565((uint8_t)(t * 255), 0, (uint8_t)((1.0f - t) * 255));

    canvas.drawLine(prevX, prevY, curX, curY, color);
    canvas.fillCircle(prevX, prevY, 1, color);

    prevX = curX;
    prevY = curY;
  }

  // Most recent point: a brighter "you are here" marker.
  canvas.fillCircle(prevX, prevY, 2, TFT_WHITE);

  canvas.clearClipRect();

  // Persistent small zoom indicator -- only shown away from the 1.0x default,
  // to avoid clutter during normal auto-zoom operation.
  if (fabsf(mapZoom - 1.0f) > 0.01f) {
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_DARKGREY);
    canvas.setCursor(px0 + 1, py0 + 1);
    canvas.printf("%.1fx", mapZoom);
  }
}

// ---------------- App interface ----------------

void WaveDetector::onEnter(M5Canvas& canvas) {
  imuMissing = (M5.Imu.getType() == m5::imu_none);
  if (imuMissing) return; // nothing else to set up; loop() will show an error screen

  GPSSerial.begin(GPS_BAUD, SERIAL_8N1, GPS_RX_PIN, GPS_TX_PIN);
  resetTracking();
  lastDrawMs = 0;
}

void WaveDetector::onExit() {
  if (!imuMissing) GPSSerial.end();
}

void WaveDetector::loop(M5Canvas& canvas) {
  if (imuMissing) {
    canvas.fillScreen(TFT_BLACK);
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_RED);
    canvas.setCursor(2, 2);
    canvas.print("No IMU detected!");
    canvas.setCursor(2, 14);
    canvas.setTextColor(TFT_DARKGREY);
    canvas.print("ESC: back to menu");
    canvas.pushSprite(0, 0);
    return;
  }

  pumpGps();

  // Only process a sample when the BMI270 actually has a fresh one ready, so
  // dt reflects the sensor's real ~100Hz output rate instead of however fast
  // loop() happens to spin.
  if (M5.Imu.update()) {
    auto d = M5.Imu.getImuData();
    processImuSample(d.accel.x, d.accel.y, d.accel.z);
  }

  rollIntervalIfDue();
  captureMapPointIfDue();
  handleKeyboard();

  if (M5.BtnA.wasClicked()) {
    resetTracking();
  }

  uint32_t now = millis();
  if (now - lastDrawMs >= DRAW_INTERVAL_MS) {
    lastDrawMs = now;
    drawScreen(canvas);
  }
}
