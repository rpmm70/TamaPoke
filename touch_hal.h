#pragma once
#include <Arduino.h>

// Abstracts the touch panel: capacitive CST9217 over I2C (Waveshare, interrupt
// driven) versus resistive XPT2046 over SPI (CYD, polled). handleTouch() only
// uses these three functions.

void touchHalBegin();

// true if there is something worth reading now. Waveshare: gates the I2C bus
// with the INT pin (see the comment about the CST9217 hang). CYD: cheap filter
// using the XPT2046 IRQ pin (low while touched).
bool touchHalHasEvent();

// Reads the current point in screen coordinates. true if a finger is down.
bool touchHalGetPoint(int16_t *x, int16_t *y);

// Rectangular boards (CYD, NiceMCU): the touch task and the calibration screen in settings.
#include "boards/board_select.h"
#if BOARD_CYD_RECT
// true while a finger is down; raw chip coordinates plus the mapped screen point
bool touchHalPeek(uint16_t *rx, uint16_t *ry, int16_t *x, int16_t *y);
// counter that goes up by one per finished press; rx/ry get the raw average of that press
uint32_t touchHalPressSeq(uint16_t *rx, uint16_t *ry);
bool touchCalActive();
void touchCalClear();
// raw[i] = {rx, ry} of the 9 grid presses (3x3), scr[i] = {x, y} of their targets; saves to NVS
bool touchCalFit(const uint16_t raw[9][2], const int16_t scr[9][2]);
#endif
