// Picture and clock modes, plus the dispatcher that picks what to draw.
#pragma once
#include <time.h>
#include "effects.h"

// ---------- custom picture ----------
static RGB picture[GH][GW];

static void defaultPicture() {  // a heart, until the app sends a picture
  static const char *rows[GH] = {".XX..XX.", "XXXXXXXX", "XXXXXXXX", "XXXXXXXX",
                                 ".XXXXXX.", "..XXXX..", "...XX...", "........"};
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) picture[y][x] = rows[y][x] == 'X' ? RGB{255, 20, 60} : RGB{0, 0, 0};
}

// ---------- fonts ----------
// 5x7 font, one byte per column, bit 0 = top row
static const char FONT_CHARS[] = " 0123456789:-/.ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const uint8_t FONT5x7[][5] = {
  {0x00,0x00,0x00,0x00,0x00},                                                         // space
  {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},  // 0 1 2
  {0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},  // 3 4 5
  {0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},{0x36,0x49,0x49,0x49,0x36},  // 6 7 8
  {0x06,0x49,0x49,0x29,0x1E},                                                         // 9
  {0x00,0x36,0x36,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x20,0x10,0x08,0x04,0x02},  // : - /
  {0x00,0x60,0x60,0x00,0x00},                                                         // .
  {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},  // A B C
  {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},  // D E F
  {0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},  // G H I
  {0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},  // J K L
  {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},  // M N O
  {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},  // P Q R
  {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},  // S T U
  {0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},  // V W X
  {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},                              // Y Z
};
static const uint8_t *glyph(char c) {
  c = toupper(c);
  const char *p = c ? strchr(FONT_CHARS, c) : nullptr;
  return FONT5x7[p ? p - FONT_CHARS : 0];
}

// 3x5 digits, one byte per row, bits 2..0 = left..right
static const uint8_t DIG3x5[10][5] = {
  {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
  {7,4,7,1,7},{7,4,7,5,7},{7,1,2,2,2},{7,5,7,5,7},{7,5,7,1,7},
};

static inline void textPixel(int x, int y, float idx) {
  if (x >= 0 && x < GW && y >= 0 && y < GH) put(x, y, idx, 1);
}

// ---------- clock ----------
static float scrollX = 0;
static int lastDigitPhase = -1;

static bool timeValid() { return time(nullptr) > 1700000000; }  // set once NTP has synced

static String clockText(const tm &t, bool withDate) {
  static const char *DAYS[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
  static const char *MONTHS[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
  char b[40];
  int h = S.clock24 ? t.tm_hour : (t.tm_hour % 12 == 0 ? 12 : t.tm_hour % 12);
  int n = snprintf(b, sizeof b, S.clock24 ? "%02d:%02d" : "%d:%02d", h, t.tm_min);
  if (!S.clock24) n += snprintf(b + n, sizeof b - n, " %s", t.tm_hour < 12 ? "AM" : "PM");
  if (withDate) snprintf(b + n, sizeof b - n, "  %s %d %s", DAYS[t.tm_wday], t.tm_mday, MONTHS[t.tm_mon]);
  return b;
}

static void drawClock(float dt) {
  // background: either black or the current effect, dimmed
  if (S.clockBg) {
    EFFECTS[S.effect].fn(dt);
    for (int y = 0; y < GH; y++)
      for (int x = 0; x < GW; x++) { RGB &c = frame[y][x]; c = {(uint8_t)(c.r / 6), (uint8_t)(c.g / 6), (uint8_t)(c.b / 6)}; }
  } else {
    memset(frame, 0, sizeof frame);
  }

  tm t;
  bool ok = timeValid() && getLocalTime(&t, 0);

  if (S.clockStyle == 1 && ok) {
    // big digits: hours, then minutes, every 2.5 s, with a crossfade
    int phase = (millis() / 2500) % 2;
    if (phase != lastDigitPhase) { if (lastDigitPhase >= 0) startFade(); lastDigitPhase = phase; }
    int h = S.clock24 ? t.tm_hour : (t.tm_hour % 12 == 0 ? 12 : t.tm_hour % 12);
    int v = phase == 0 ? h : t.tm_min;
    float base = phase == 0 ? T * 20 : T * 20 + 128;
    for (int d = 0; d < 2; d++) {
      int digit = d == 0 ? v / 10 : v % 10, x0 = d * 4;
      if (d == 0 && phase == 0 && !S.clock24 && digit == 0) continue;  // no leading zero for 12-hour
      for (int row = 0; row < 5; row++)
        for (int col = 0; col < 3; col++)
          if (DIG3x5[digit][row] & (4 >> col)) textPixel(x0 + col, row + 1, base + (x0 + col) * 10);
    }
  } else {
    // scrolling text
    String s = ok ? clockText(t, S.clockDate) : String("--:--");
    int width = s.length() * 6, period = width + 6;
    scrollX += dt * 14;
    scrollX = fmodf(scrollX, period);
    for (int k = -1; k <= 1; k++) {  // repeating marquee, copies 6 px apart
      int x0 = GW - (int)scrollX + k * period;
      for (unsigned i = 0; i < s.length(); i++) {
        const uint8_t *g = glyph(s[i]);
        for (int col = 0; col < 5; col++) {
          int x = x0 + i * 6 + col;
          if (x < 0 || x >= GW) continue;
          for (int row = 0; row < 7; row++)
            if (g[col] & (1 << row)) textPixel(x, row, x * 10 + T * 25);
        }
      }
    }
  }

  // seconds: a dot that walks along the bottom row once a minute
  if (ok) {
    int sx = t.tm_sec * GW / 60;
    for (int x = 0; x < GW; x++) if (x <= sx) put(x, GH - 1, x * 16 + T * 25, x == sx ? 1.0f : 0.12f);
  }
}

static void renderContent(float dt) {
  switch (S.mode) {
    case MODE_PICTURE: memcpy(frame, picture, sizeof frame); break;
    case MODE_CLOCK: drawClock(dt); break;
    default: EFFECTS[S.effect].fn(dt);
  }
}
