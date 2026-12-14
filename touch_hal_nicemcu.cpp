#include "touch_hal.h"
#include "boards/board_select.h"

#if BOARD_NICEMCU

#include <Wire.h>

// Capacitive CST816D over I2C (SDA 33, SCL 32, INT 36, address 0x15). Same read as the
// TamaFi port: register 0x02 holds the finger count, then X and Y as 12-bit values.
// The panel is portrait 240x320 and the game runs in landscape 320x240, so the
// coordinates are swapped / mirrored below. If touches come out rotated or mirrored,
// change the three flags (build with -DTOUCH_DEBUG to see raw and mapped values).
//
// The touch chip shares its reset line (GPIO2) with the display: panel->begin() has
// already pulsed it, so wait a moment before the first I2C access.
#ifndef TOUCH_SWAP_XY
#define TOUCH_SWAP_XY 1
#endif
#ifndef TOUCH_INVERT_X
#define TOUCH_INVERT_X 0
#endif
#ifndef TOUCH_INVERT_Y
#define TOUCH_INVERT_Y 1
#endif

static bool touchReadRaw(uint16_t &rx, uint16_t &ry) {
  Wire.beginTransmission(TOUCH_I2C_ADDR);
  Wire.write(0x02);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom((uint16_t)TOUCH_I2C_ADDR, (size_t)5, true) != 5) return false;
  uint8_t raw[5];
  for (int i = 0; i < 5; i++) raw[i] = Wire.read();
  if ((raw[0] & 0x0F) == 0) return false;  // no finger
  rx = ((raw[1] & 0x0F) << 8) | raw[2];
  ry = ((raw[3] & 0x0F) << 8) | raw[4];
  return true;
}

static void touchDefaultMap(uint16_t rx, uint16_t ry, float &fx, float &fy) {
  // portrait panel: rx 0..239, ry 0..319. Landscape screen: 320 wide, 240 high.
  int sx = TOUCH_SWAP_XY ? (int)ry : (int)rx;
  int sy = TOUCH_SWAP_XY ? (int)rx : (int)ry;
  if (TOUCH_INVERT_X) sx = (LCD_WIDTH - 1) - sx;
  if (TOUCH_INVERT_Y) sy = (LCD_HEIGHT - 1) - sy;
  fx = sx;
  fy = sy;
}

#include "touch_core.h"

void touchHalBegin() {
  delay(60);  // let the touch chip come out of the reset it shares with the display
  Wire.begin(TOUCH_SDA, TOUCH_SCL, 400000);
  Wire.setTimeOut(20);
  Wire.beginTransmission(TOUCH_I2C_ADDR);
  Serial.printf("touch: CST816D @0x%02X on SDA%d/SCL%d %s\n", TOUCH_I2C_ADDR, TOUCH_SDA, TOUCH_SCL,
                Wire.endTransmission() == 0 ? "ok" : "no ACK (will keep trying: the chip sleeps until touched)");
  touchCoreStart();
}

#endif  // BOARD_NICEMCU
