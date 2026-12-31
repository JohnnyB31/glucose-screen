#pragma once
// Draws a View. Everything is drawn in memory first, so the screen doesn't flicker.
#include <math.h>
#include "reading.h"
#include "bigdigits.h"

enum { C_BLACK, C_WHITE, C_GREY, C_YELLOW, C_DARK, C_BLUE, C_RED, C_ORANGE };  // the colours in use

inline bool prepareCanvas(LGFX_Sprite &c) {
  c.setColorDepth(4);
  if (!c.createSprite(320, 240)) return false;
  c.createPalette();
  c.setPaletteColor(C_BLACK, 0, 0, 0);
  c.setPaletteColor(C_WHITE, 255, 255, 255);
  c.setPaletteColor(C_GREY, 150, 150, 150);
  c.setPaletteColor(C_YELLOW, 255, 210, 0);
  c.setPaletteColor(C_DARK, 55, 58, 70);
  c.setPaletteColor(C_BLUE, 0, 95, 200);
  c.setPaletteColor(C_RED, 255, 65, 65);
  c.setPaletteColor(C_ORANGE, 255, 145, 0);
  return true;
}

// One arrow centred on x, y. dx, dy is the direction, about 1 long.
inline void drawArrow(LGFX_Sprite &c, float x, float y, float dx, float dy) {
  const float L = 24, HEAD = 22, HALF = 17, SHAFT = 5;
  float px = -dy, py = dx;  // sideways
  float tx = x + dx * L, ty = y + dy * L;
  float bx = tx - dx * HEAD, by = ty - dy * HEAD;
  float sx = x - dx * L, sy = y - dy * L;
  c.fillTriangle(tx, ty, bx + px * HALF, by + py * HALF, bx - px * HALF, by - py * HALF, C_WHITE);
  c.fillTriangle(sx + px * SHAFT, sy + py * SHAFT, sx - px * SHAFT, sy - py * SHAFT,
                 bx + px * SHAFT, by + py * SHAFT, C_WHITE);
  c.fillTriangle(sx - px * SHAFT, sy - py * SHAFT, bx + px * SHAFT, by + py * SHAFT,
                 bx - px * SHAFT, by - py * SHAFT, C_WHITE);
}

inline void drawTrend(LGFX_Sprite &c, Trend t, int x, int y) {
  const float D = 0.7071f;
  switch (t) {
    case UP_FAST:   drawArrow(c, x - 19, y, 0, -1); drawArrow(c, x + 19, y, 0, -1); break;
    case UP:        drawArrow(c, x, y, 0, -1); break;
    case UP_SLOW:   drawArrow(c, x, y, D, -D); break;
    case FLAT:      drawArrow(c, x, y, 1, 0); break;
    case DOWN_SLOW: drawArrow(c, x, y, D, D); break;
    case DOWN:      drawArrow(c, x, y, 0, 1); break;
    case DOWN_FAST: drawArrow(c, x - 19, y, 0, 1); drawArrow(c, x + 19, y, 0, 1); break;
    case TREND_NONE: break;
  }
}

// The setup button. A tap anywhere in the top right corner counts.
inline bool onGear(int x, int y) { return x >= 262 && y < 52; }

inline void drawGear(LGFX_Sprite &c, int x, int y) {
  for (int i = 0; i < 8; i++) {
    float a = i * 0.7854f;
    c.fillCircle(x + lroundf(cosf(a) * 9), y + lroundf(sinf(a) * 9), 2, C_GREY);
  }
  c.fillCircle(x, y, 8, C_GREY);
  c.fillCircle(x, y, 3, C_BLACK);
}

// On the gear when an update is available: a round badge with an arrow down.
inline void drawUpdateBadge(LGFX_Sprite &c, int x, int y) {
  c.fillCircle(x, y, 9, C_BLACK);  // keeps it apart from the gear
  c.fillCircle(x, y, 8, C_YELLOW);
  c.fillRect(x - 1, y - 5, 3, 6, C_BLACK);
  c.fillTriangle(x - 4, y, x + 4, y, x, y + 5, C_BLACK);
}

inline void drawView(LGFX_Sprite &c, const View &v, bool demo) {
  c.fillScreen(C_BLACK);
  c.setTextSize(1);
  c.setFont(&fonts::DejaVu18);
  c.setTextDatum(textdatum_t::top_left);
  c.setTextColor(C_GREY);
  c.drawString("mg/dL", 8, 8);
  c.setTextDatum(textdatum_t::top_center);
  c.setTextColor(C_WHITE);
  c.drawString(v.clock, 160, 8);
  drawGear(c, 302, 17);
  if (v.update) drawUpdateBadge(c, 311, 8);

  // The notes have their own line, because the long ones don't fit next to the clock.
  c.setTextDatum(textdatum_t::middle_center);
  c.setTextColor(C_YELLOW);
  c.drawString(demo ? "DEMO - not real" : v.problem, 160, 41);

  c.setTextColor(!v.current ? C_GREY : v.level == UNDER_LIMIT ? C_RED : v.level == OVER_LIMIT ? C_ORANGE : C_WHITE);
  c.setTextDatum(textdatum_t::baseline_center);
  if (isdigit((unsigned char)v.big[0])) {
    c.setFont(&BigDigits);
    c.drawString(v.big, 160, 160);
  } else {
    c.setFont(&BigWords);
    c.drawString(v.big, 160, 135);
  }

  c.setFont(&fonts::DejaVu24);
  c.setTextColor(v.current ? C_WHITE : C_YELLOW);
  if (*v.delta) {  // the arrow, the change, and the age smaller on the right
    drawTrend(c, v.trend, 60, 202);
    c.setTextDatum(textdatum_t::middle_left);
    c.setFont(&fonts::DejaVu40);
    if (c.textWidth(v.delta) > 88) c.setFont(&fonts::DejaVu24);  // a change of 100 or more
    c.drawString(v.delta, 108, 202);
    c.setFont(&fonts::DejaVu18);
    c.setTextColor(C_GREY);
    c.setTextDatum(textdatum_t::middle_right);
    c.drawString(v.line, 312, 202);
  } else if (v.trend == TREND_NONE) {
    c.setTextDatum(textdatum_t::middle_center);
    c.drawString(v.line, 160, 202);
  } else {
    drawTrend(c, v.trend, 60, 202);
    c.setTextDatum(textdatum_t::middle_left);
    c.drawString(v.line, 122, 202);
  }
}
