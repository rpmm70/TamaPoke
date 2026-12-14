#pragma once
// Shared touch engine of the rectangular boards (NiceMCU capacitive, CYD resistive).
// The including .cpp must define, BEFORE including this file:
//   static bool touchReadRaw(uint16_t &rx, uint16_t &ry);   // true while a finger is down
//   static void touchDefaultMap(uint16_t rx, uint16_t ry, float &fx, float &fy);  // factory mapping
// and call touchCoreStart() once the hardware is initialised.
//
// Why a task: the main loop spends 50-70 ms at a time in render() (draw + SPI flush), and
// handleTouch() only runs between frames. A quick tap (50-100 ms) could start and end inside one
// frame and never be seen. So the panel is polled by its own task (core 0, every 8 ms) that keeps
// the latest state, and a tap that happens entirely between two handleTouch() calls is latched and
// reported as one press (the next call then sees the lift).
//
// Calibration (settings > TOUCH): 3x3 grid of presses. Each axis gets a piecewise-linear map with
// 3 knots (edge, middle, edge), because the panels are not linear near the glass edges. Stored in NVS.
#include <Arduino.h>
#include <Preferences.h>
#include <math.h>

static portMUX_TYPE gMux = portMUX_INITIALIZER_UNLOCKED;
static volatile bool gDown = false;     // finger on the glass right now
static volatile bool gPending = false;  // a press happened that handleTouch() has not seen yet
static volatile int16_t gX = 0, gY = 0;
static volatile uint16_t gRx = 0, gRy = 0;        // last raw point
static volatile uint16_t gAvgRx = 0, gAvgRy = 0;  // raw average of the last finished press
static volatile uint32_t gSeq = 0;                // +1 per finished press (calibration screen waits on it)

struct TouchCal { uint8_t magic; uint8_t xFromRy; float rawX[3], scrX[3], rawY[3], scrY[3]; };
static TouchCal gCal;
static volatile bool gCalOn = false;

// piecewise-linear through 3 knots (raw may rise or fall); outside the knots the end segment continues
static float interp3(float u, const float *r, const float *s) {
  bool asc = r[2] > r[0];
  int seg = asc ? (u <= r[1] ? 0 : 1) : (u >= r[1] ? 0 : 1);
  float dr = r[seg + 1] - r[seg];
  return s[seg] + (u - r[seg]) * (s[seg + 1] - s[seg]) / (dr != 0 ? dr : 1);
}

static void touchMapPoint(uint16_t rx, uint16_t ry, int16_t &x, int16_t &y) {
  float fx, fy;
  if (gCalOn) {
    float u = gCal.xFromRy ? ry : rx, v = gCal.xFromRy ? rx : ry;
    fx = interp3(u, gCal.rawX, gCal.scrX);
    fy = interp3(v, gCal.rawY, gCal.scrY);
  } else {
    touchDefaultMap(rx, ry, fx, fy);
  }
  x = (int16_t)constrain((int)(fx + 0.5f), 0, LCD_WIDTH - 1);
  y = (int16_t)constrain((int)(fy + 0.5f), 0, LCD_HEIGHT - 1);
}

static void touchTask(void *) {
  uint8_t fails = 0;
  static uint16_t bx[64], by[64];  // raw samples of the current press (first 64)
  uint32_t n = 0;
  for (;;) {
    uint16_t rx, ry;
    // touchReadRaw() false = no finger OR a failed read (the chip sleeps/is busy between scans).
    // One failed read in the middle of a press must not look like a lift: only the 3rd in a row counts.
    if (touchReadRaw(rx, ry)) {
      fails = 0;
      int16_t x, y;
      touchMapPoint(rx, ry, x, y);
      portENTER_CRITICAL(&gMux);
      if (!gDown) { gPending = true; n = 0; }
      gDown = true;
      gX = x;
      gY = y;
      gRx = rx;
      gRy = ry;
      portEXIT_CRITICAL(&gMux);
      if (n < 64) { bx[n] = rx; by[n] = ry; }
      n++;
#ifdef TOUCH_DEBUG
      Serial.printf("touch raw %u,%u -> screen %d,%d\n", rx, ry, (int)x, (int)y);
#endif
    } else if (gDown && ++fails >= 3) {
      uint32_t m = n < 64 ? n : 64;
      if (m >= 3) {  // publish the finished press BEFORE clearing gDown (the UI reads both)
        // the first and last samples of a press are the noisy ones (resistive panels especially): drop 3 each
        uint32_t from = m >= 9 ? 3 : 0, to = m >= 9 ? m - 3 : m;
        uint32_t sx = 0, sy = 0;
        for (uint32_t i = from; i < to; i++) { sx += bx[i]; sy += by[i]; }
        gAvgRx = sx / (to - from);
        gAvgRy = sy / (to - from);
        gSeq = gSeq + 1;
      }
      gDown = false;
      fails = 0;
    }
    vTaskDelay(pdMS_TO_TICKS(8));
  }
}

static void touchCoreStart() {
  Preferences p;
  p.begin("tpcal", true);
  TouchCal c;
  if (p.getBytes("c", &c, sizeof(c)) == sizeof(c) && c.magic == 0xCB) {
    gCal = c;
    gCalOn = true;
    Serial.println("touch: saved calibration loaded");
  }
  p.end();
  xTaskCreatePinnedToCore(touchTask, "touch", 3072, nullptr, 2, nullptr, 0);
}

bool touchHalHasEvent() { return true; }  // state is local RAM now, reading it is free

bool touchHalGetPoint(int16_t *x, int16_t *y) {
  bool r;
  portENTER_CRITICAL(&gMux);
  r = gDown || gPending;
  gPending = false;
  *x = gX;
  *y = gY;
  portEXIT_CRITICAL(&gMux);
  return r;
}

// ---- calibration support (used by the TOUCH screen in settings) ----
bool touchHalPeek(uint16_t *rx, uint16_t *ry, int16_t *x, int16_t *y) {
  portENTER_CRITICAL(&gMux);
  bool d = gDown;
  *rx = gRx; *ry = gRy; *x = gX; *y = gY;
  portEXIT_CRITICAL(&gMux);
  return d;
}

uint32_t touchHalPressSeq(uint16_t *rx, uint16_t *ry) {
  portENTER_CRITICAL(&gMux);
  uint32_t s = gSeq;
  if (rx) *rx = gAvgRx;
  if (ry) *ry = gAvgRy;
  portEXIT_CRITICAL(&gMux);
  return s;
}

bool touchCalActive() { return gCalOn; }

void touchCalClear() {
  gCalOn = false;
  Preferences p;
  p.begin("tpcal", false);
  p.remove("c");
  p.end();
}

// Fit of the 9 presses (order: row by row, left to right: TL TC TR / ML C MR / BL BC BR) to their
// screen targets. Picks which raw axis drives screen X (fixes swapped/mirrored axes) and checks
// that the knots are in order. false = the presses made no sense.
bool touchCalFit(const uint16_t raw[9][2], const int16_t scr[9][2]) {
  float cv[2] = {0, 0};
  for (int a = 0; a < 2; a++) {
    float mr = 0, ms = 0;
    for (int i = 0; i < 9; i++) { mr += raw[i][a]; ms += scr[i][0]; }
    mr /= 9; ms /= 9;
    for (int i = 0; i < 9; i++) cv[a] += (raw[i][a] - mr) * (scr[i][0] - ms);
  }
  TouchCal c;
  c.magic = 0xCB;
  c.xFromRy = fabsf(cv[1]) > fabsf(cv[0]);
  int ax = c.xFromRy ? 1 : 0, ay = c.xFromRy ? 0 : 1;
  for (int j = 0; j < 3; j++) {  // column j (screen X) and row j (screen Y): average the 3 presses of each
    float sx = 0, sy = 0;
    for (int k = 0; k < 3; k++) { sx += raw[k * 3 + j][ax]; sy += raw[j * 3 + k][ay]; }
    c.rawX[j] = sx / 3;
    c.rawY[j] = sy / 3;
    c.scrX[j] = scr[j][0];
    c.scrY[j] = scr[j * 3][1];
  }
  // knots must be strictly monotonic with a sane spread, in either direction
  // (raw units: the CST816D reports 0..319, the XPT2046 0..4095, so the spread is relative to the span)
  auto ok = [](const float *r) {
    float d1 = r[1] - r[0], d2 = r[2] - r[1];
    float lim = 0.02f * fabsf(r[2] - r[0]);
    return fabsf(d1) > lim && fabsf(d2) > lim && (d1 > 0) == (d2 > 0) && fabsf(r[2] - r[0]) > 15;
  };
  if (!ok(c.rawX) || !ok(c.rawY)) return false;
  portENTER_CRITICAL(&gMux);
  gCal = c;
  gCalOn = true;
  portEXIT_CRITICAL(&gMux);
  Preferences p;
  p.begin("tpcal", false);
  p.putBytes("c", &c, sizeof(c));
  p.end();
  return true;
}
