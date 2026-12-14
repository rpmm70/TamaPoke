# NiceMCU-32S-DEV 2.8" port (ESP32 + ST7789 + CST816D)

A second rectangular board on top of the existing `BOARD_CYD_RECT` port. Build with
`pio run -e nicemcu -t upload` (`-e nicemcu-touchdebug` prints raw touch values on serial).
The default env is still `cyd-rect`; nothing changes for the ILI9341/XPT2046 board.

Tested on hardware: boots, draws, touch works, microSD sprites stream (151 + shiny + thumbnails),
battles and minigames run. Boot log: free heap 300 KB, largest block 110 KB, 135 KB free after
the banded framebuffer is allocated; flash use 28 % of the 3 MB `huge_app` partition.

## Board facts
| | NiceMCU-32S-DEV 2.8" |
|---|---|
| MCU | ESP32-D0WD-V3, 4 MB flash, no PSRAM |
| Display | ST7789 240x320 IPS, HSPI: MOSI 13, SCLK 14, CS 15, DC 12, RST 2, no MISO, inversion on |
| Backlight | GPIO25, active high (LEDC) |
| Touch | CST816D capacitive, I2C SDA 33, SCL 32, INT 36, addr 0x15 (reset line is GPIO2, shared with the display) |
| microSD | VSPI SCK 18, MISO 19, MOSI 23, CS 5 (same as the CYD) |
| Speaker | GPIO26 |

## What changed
- `boards/board_select.h`: `-D BOARD_NICEMCU` implies `BOARD_CYD_RECT` and applies the pin overrides in `pin_config_cyd.h`.
- `TamaPoke.ino`: `Arduino_ST7789` panel instead of `Arduino_ILI9341` when `BOARD_NICEMCU`.
  The LCD backlight is attached to LEDC **channel 8** (`ledcAttachChannel`): on the classic ESP32
  `ledcAttach` puts it on channel 0, which shares a timer with the speaker's channel 1, and every
  `ledcWriteTone()` made the backlight flicker.
- `touch_hal_nicemcu.cpp` (new): CST816D driver. It is polled by its own task (8 ms) and keeps
  the latest state, because `render()` blocks the main loop for 50-70 ms and short taps were
  lost between two `handleTouch()` calls. A tap that happens entirely between two calls is latched.
- Calibration screen (settings menu, small TOUCH button): shows where the controller thinks the
  finger is and runs a 9-point calibration (piecewise linear per axis, stored in NVS). The chip
  reports positions poorly in the outer ~5 mm, so the fit uses targets at the very edge.
- `touch_hal_cyd.cpp`: the XPT2046 code only builds when `!BOARD_NICEMCU`.
- `tools/sdscan/`: standalone PlatformIO env (`sdscan`) that bit-bangs CMD0 on every
  combination of free GPIOs and then tries the real SD library at several speeds. Handy for
  finding the SD pins of an unknown board. (Note: some cards, e.g. a 4 GB Xiaomi, answer CMD0 but
  never finish init in SPI mode; they work on a PC. The scan shows it as `FAIL` at every speed.)
- Small UI fixes for 320x240: header clock aligned with the name, medal labels use size 2 with
  two-line wrapping, info card rows laid out on one line (label left, value right).

## Not done / ideas
- The touch calibration screen could also serve the resistive CYD.
