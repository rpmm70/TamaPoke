// SD pin finder for the NiceMCU board. Not part of the game: it is its own PlatformIO env (sdscan).
// Bit-bangs "CMD0" (go idle) of the SD SPI protocol on every combination of the free GPIOs.
// A card answers 0x01 only on the right SCK/MOSI/MISO/CS wiring, so a FOUND line gives the pins.
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>

// pins that are free on this board (the display, touch, backlight and speaker pins are left alone)
static const int PINS[] = {0, 4, 5, 16, 17, 18, 19, 21, 22, 23, 27, 34, 35, 39};
static const int NP = sizeof(PINS) / sizeof(PINS[0]);

static bool canOutput(int p) { return p != 34 && p != 35 && p != 39; }  // input-only GPIOs

static uint8_t xfer(int sck, int mosi, int miso, uint8_t b) {
  uint8_t r = 0;
  for (int i = 7; i >= 0; i--) {
    digitalWrite(mosi, (b >> i) & 1);
    delayMicroseconds(3);
    digitalWrite(sck, HIGH);
    delayMicroseconds(3);
    r = (r << 1) | digitalRead(miso);
    digitalWrite(sck, LOW);
  }
  return r;
}

// returns the first non-0xFF byte after CMD0, or 0xFF when nothing answers
static uint8_t tryCombo(int sck, int mosi, int miso, int cs) {
  pinMode(sck, OUTPUT);
  digitalWrite(sck, LOW);
  pinMode(mosi, OUTPUT);
  digitalWrite(mosi, HIGH);
  pinMode(cs, OUTPUT);
  digitalWrite(cs, HIGH);
  pinMode(miso, canOutput(miso) ? INPUT_PULLUP : INPUT);  // GPIO34/35/39 have no internal pull-up
  for (int i = 0; i < 10; i++) xfer(sck, mosi, miso, 0xFF);  // 80 clocks with CS high
  digitalWrite(cs, LOW);
  xfer(sck, mosi, miso, 0xFF);
  const uint8_t cmd0[6] = {0x40, 0, 0, 0, 0, 0x95};
  for (int i = 0; i < 6; i++) xfer(sck, mosi, miso, cmd0[i]);
  uint8_t resp = 0xFF;
  for (int i = 0; i < 16; i++) {
    uint8_t r = xfer(sck, mosi, miso, 0xFF);
    if (r != 0xFF) { resp = r; break; }
  }
  digitalWrite(cs, HIGH);
  xfer(sck, mosi, miso, 0xFF);
  // release the pins so the next combination starts clean
  pinMode(sck, INPUT);
  pinMode(mosi, INPUT);
  pinMode(cs, INPUT);
  pinMode(miso, INPUT);
  return resp;
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.println("\n=== SD pin scan ===");
  Serial.println("known CYD wiring SCK18 MOSI23 MISO19 CS5:");
  for (int k = 0; k < 3; k++) Serial.printf("  CMD0 answer: 0x%02X (0x01 = card is alive)\n", tryCombo(18, 23, 19, 5));

  // Second test: the real SD library on those pins, at several bus speeds. If this works here but
  // not inside the game, something in the game setup disturbs the bus.
  static const uint32_t FREQ[] = {400000, 1000000, 4000000, 10000000, 20000000};
  for (uint32_t f : FREQ) {
    SD.end();
    SPI.end();
    SPI.begin(18, 19, 23, 5);
    bool ok = SD.begin(5, SPI, f);
    Serial.printf("SD.begin @%u Hz: %s", (unsigned)f, ok ? "OK" : "FAIL");
    if (ok) {
      static const char *T[] = {"NONE", "MMC", "SD", "SDHC", "UNKNOWN"};
      uint8_t t = SD.cardType();
      Serial.printf("  type=%s  size=%llu MB", t < 5 ? T[t] : "?", SD.cardSize() / (1024ULL * 1024ULL));
      File root = SD.open("/");
      int n = 0;
      while (root && n < 8) {
        File e = root.openNextFile();
        if (!e) break;
        Serial.printf("\n    %s%s  %u", e.name(), e.isDirectory() ? "/" : "", (unsigned)e.size());
        n++;
      }
    }
    Serial.println();
  }
}

void loop() {
  uint32_t found = 0, tried = 0;
  Serial.println("scanning all combinations of free pins, ~30 s ...");
  for (int a = 0; a < NP; a++) {
    if (!canOutput(PINS[a])) continue;
    for (int b = 0; b < NP; b++) {
      if (b == a || !canOutput(PINS[b])) continue;
      for (int c = 0; c < NP; c++) {
        if (c == a || c == b || !canOutput(PINS[c])) continue;
        for (int d = 0; d < NP; d++) {
          if (d == a || d == b || d == c) continue;
          tried++;
          uint8_t r = tryCombo(PINS[a], PINS[b], PINS[d], PINS[c]);
          if (r == 0x01) {  // a floating input can fake one answer: it must repeat 3 times
            for (int k = 0; k < 3 && r == 0x01; k++) r = tryCombo(PINS[a], PINS[b], PINS[d], PINS[c]);
          }
          if (r == 0x01) {
            found++;
            Serial.printf("FOUND  SCK=%d MOSI=%d MISO=%d CS=%d  (answer 0x01)\n", PINS[a], PINS[b], PINS[d], PINS[c]);
          } else if (r != 0xFF && r != 0x00) {
            Serial.printf("odd    SCK=%d MOSI=%d MISO=%d CS=%d  answer 0x%02X\n", PINS[a], PINS[b], PINS[d], PINS[c], r);
          }
        }
      }
    }
  }
  Serial.printf("scan done: %u combinations, %u found. Next scan in 10 s.\n", (unsigned)tried, (unsigned)found);
  delay(10000);
}
