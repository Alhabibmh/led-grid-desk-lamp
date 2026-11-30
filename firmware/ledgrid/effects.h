// LED effects for an 8x8 zigzag WS2812 grid.
// Every effect draws into frame[y][x] using the current palette (LUT).
#pragma once
#include <Arduino.h>
#include <math.h>

#define GW 8
#define GH 8
#define NUM_LEDS (GW * GH)

struct RGB { uint8_t r, g, b; };

// Zigzag wiring: LED 0 is top-left, row 0 runs left->right, row 1 right->left, ...
static inline uint16_t xy(int x, int y) { return y * GW + ((y & 1) ? (GW - 1 - x) : x); }

// ---------- saved settings ----------
enum Mode : uint8_t { MODE_EFFECTS = 0, MODE_PICTURE = 1, MODE_CLOCK = 2, NUM_MODES = 3 };

struct Settings {
  uint8_t version;
  uint8_t on;
  uint8_t effect;
  uint8_t palette;
  uint8_t brightness;  // 0-100 %
  uint8_t speed;       // 1-100
  RGB custom[3];       // colours of the "Custom" palette
  uint8_t mode;        // Mode
  uint8_t clockStyle;  // 0 = scrolling text, 1 = big digits
  uint8_t clock24;     // 1 = 24-hour
  uint8_t clockDate;   // 1 = show the date when scrolling
  uint8_t clockBg;     // 1 = dim effect behind the clock
  char tz[48];         // POSIX time zone, e.g. "EST5EDT,M3.2.0,M11.1.0"
};
#define SETTINGS_VERSION 3
static Settings S = {SETTINGS_VERSION, 1, 0, 0, 40, 45, {{255, 0, 140}, {0, 190, 255}, {255, 170, 0}},
                     MODE_EFFECTS, 0, 1, 1, 1, ""};

static void renderContent(float dt);  // effects / picture / clock, in display_modes.h

// ---------- palettes (cyclic colour stops) ----------
struct PaletteDef { const char *name; uint8_t n; RGB c[5]; };

static const PaletteDef PALETTES[] = {
  {"Rainbow", 0, {}},  // n = 0 -> full HSV rainbow
  {"Ocean",   5, {{0, 10, 40}, {0, 60, 170}, {0, 170, 170}, {90, 220, 255}, {0, 90, 210}}},
  {"Sunset",  5, {{50, 0, 70}, {210, 20, 90}, {255, 90, 0}, {255, 190, 40}, {130, 10, 100}}},
  {"Forest",  5, {{0, 35, 5}, {10, 130, 25}, {130, 210, 0}, {0, 100, 45}, {40, 70, 0}}},
  {"Lava",    5, {{25, 0, 0}, {170, 0, 0}, {255, 60, 0}, {255, 175, 0}, {120, 10, 0}}},
  {"Aurora",  5, {{0, 25, 50}, {0, 210, 120}, {0, 120, 255}, {150, 0, 255}, {0, 255, 180}}},
  {"Neon",    5, {{255, 0, 150}, {120, 0, 255}, {0, 200, 255}, {0, 255, 120}, {255, 0, 60}}},
  {"Ice",     5, {{0, 20, 70}, {80, 160, 255}, {225, 240, 255}, {60, 120, 225}, {0, 60, 150}}},
  {"Custom",  3, {}},  // uses S.custom
};
static const uint8_t NUM_PALETTES = sizeof(PALETTES) / sizeof(PALETTES[0]);
#define PAL_CUSTOM (NUM_PALETTES - 1)

static RGB hsv(float h, float s, float v) {
  h -= floorf(h);
  float i = floorf(h * 6), f = h * 6 - i;
  float p = v * (1 - s), q = v * (1 - f * s), t = v * (1 - (1 - f) * s), r, g, b;
  switch ((int)i % 6) {
    case 0: r = v; g = t; b = p; break;
    case 1: r = q; g = v; b = p; break;
    case 2: r = p; g = v; b = t; break;
    case 3: r = p; g = q; b = v; break;
    case 4: r = t; g = p; b = v; break;
    default: r = v; g = p; b = q;
  }
  return {(uint8_t)(r * 255), (uint8_t)(g * 255), (uint8_t)(b * 255)};
}

// Colour stops of a palette (used by the app for swatches)
static uint8_t paletteStops(uint8_t p, RGB *out) {
  if (PALETTES[p].n == 0) { for (int i = 0; i < 6; i++) out[i] = hsv(i / 6.0f, 1, 1); return 6; }
  const RGB *c = (p == PAL_CUSTOM) ? S.custom : PALETTES[p].c;
  for (int i = 0; i < PALETTES[p].n; i++) out[i] = c[i];
  return PALETTES[p].n;
}

static RGB LUT[256];
static void buildLUT() {
  RGB c[6];
  uint8_t n = paletteStops(S.palette, c);
  for (int i = 0; i < 256; i++) {
    if (PALETTES[S.palette].n == 0) { LUT[i] = hsv(i / 256.0f, 1, 1); continue; }
    float pos = i * n / 256.0f;
    int a = (int)pos;
    float f = pos - a;
    const RGB &A = c[a % n], &B = c[(a + 1) % n];
    LUT[i] = {(uint8_t)(A.r + (B.r - A.r) * f), (uint8_t)(A.g + (B.g - A.g) * f), (uint8_t)(A.b + (B.b - A.b) * f)};
  }
}

// ---------- drawing helpers ----------
static RGB frame[GH][GW];  // effect output
static RGB out[GH][GW];    // what is shown (after fades), also sent to the app

static inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
static inline void put(int x, int y, float idx, float val) {
  RGB c = LUT[((int)floorf(idx)) & 255];
  val = clamp01(val);
  frame[y][x] = {(uint8_t)(c.r * val), (uint8_t)(c.g * val), (uint8_t)(c.b * val)};
}
static inline float frand() { return (esp_random() & 0xFFFFFF) / 16777216.0f; }

// smooth 3D value noise, 0..1
static inline float hash3(int x, int y, int z) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)z * 2147483647u;
  h = (h ^ (h >> 13)) * 1274126177u;
  h ^= h >> 16;
  return (h & 0xFFFF) / 65535.0f;
}
static inline float sm(float t) { return t * t * (3 - 2 * t); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float noise3(float x, float y, float z) {
  int xi = (int)floorf(x), yi = (int)floorf(y), zi = (int)floorf(z);
  float u = sm(x - xi), v = sm(y - yi), w = sm(z - zi);
  float a = lerpf(lerpf(hash3(xi, yi, zi), hash3(xi + 1, yi, zi), u), lerpf(hash3(xi, yi + 1, zi), hash3(xi + 1, yi + 1, zi), u), v);
  float b = lerpf(lerpf(hash3(xi, yi, zi + 1), hash3(xi + 1, yi, zi + 1), u), lerpf(hash3(xi, yi + 1, zi + 1), hash3(xi + 1, yi + 1, zi + 1), u), v);
  return lerpf(a, b, w);
}

// ---------- effect state ----------
static float T = 0;  // effect time (seconds x speed)
static uint8_t heat[GW][GH];
static float rainY[GW], rainV[GW], trail[GH][GW];
static float star[GH][GW], starDir[GH][GW];
static uint8_t starIdx[GH][GW];
struct Drop { float x, y, t0; uint8_t idx; bool live; };
static Drop drops[4];
static float nextDrop = 0, fireAcc = 0;

static void fxReset() {
  memset(heat, 0, sizeof heat);
  memset(trail, 0, sizeof trail);
  memset(star, 0, sizeof star);
  memset(starDir, 0, sizeof starDir);
  for (auto &d : drops) d.live = false;
  for (int x = 0; x < GW; x++) { rainY[x] = -frand() * 8; rainV[x] = 4 + frand() * 5; }
  nextDrop = 0;
}

// ---------- effects ----------
static void fxPlasma(float) {
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      float cx = x - 3.5f + 2.0f * sinf(T * 0.4f), cy = y - 3.5f + 2.0f * cosf(T * 0.53f);
      float v = sinf(x * 0.55f + T) + sinf(y * 0.45f - T * 1.3f) + sinf((x + y) * 0.35f + T * 0.7f) +
                sinf(sqrtf(cx * cx + cy * cy) * 0.9f - T);
      put(x, y, (v + 4) * 32 + T * 12, 1);
    }
}

static void fxAurora(float) {
  for (int x = 0; x < GW; x++) {
    float curtain = clamp01(noise3(x * 0.35f + T * 0.3f, 7.3f, T * 0.2f) * 1.9f - 0.45f);
    for (int y = 0; y < GH; y++) {
      float n = noise3(x * 0.22f, y * 0.12f + T * 0.15f, T * 0.25f);
      float shimmer = 0.4f + 0.6f * noise3(x * 0.3f, y * 0.3f - T * 0.5f, 3.1f);
      put(x, y, n * 300 + T * 8, curtain * shimmer);
    }
  }
}

static void fxFire(float dt) {
  fireAcc += dt * 25;
  while (fireAcc >= 1) {
    fireAcc -= 1;
    for (int x = 0; x < GW; x++) {
      for (int i = 0; i < GH; i++) heat[x][i] = max(0, heat[x][i] - (int)random(0, 40));
      for (int k = GH - 1; k >= 2; k--) heat[x][k] = (heat[x][k - 1] + 2 * heat[x][k - 2]) / 3;
      if (random(255) < 130) { int y = random(2); heat[x][y] = min(255, heat[x][y] + (int)random(160, 255)); }
    }
  }
  for (int x = 0; x < GW; x++)
    for (int i = 0; i < GH; i++) put(x, GH - 1 - i, heat[x][i] * 0.72f, heat[x][i] / 150.0f);
}

static void fxRipples(float dt) {
  nextDrop -= dt;
  if (nextDrop <= 0) {
    int slot = 0;
    for (int i = 0; i < 4; i++) if (!drops[i].live || drops[i].t0 < drops[slot].t0) { slot = i; if (!drops[i].live) break; }
    drops[slot] = {frand() * 7, frand() * 7, T, (uint8_t)(esp_random() & 255), true};
    nextDrop = 0.6f + frand() * 1.2f;
  }
  for (auto &d : drops) if (d.live && T - d.t0 > 3.5f) d.live = false;
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      float best = 0, bidx = 0;
      for (auto &d : drops) {
        if (!d.live) continue;
        float age = T - d.t0, dist = hypotf(x - d.x, y - d.y), w = dist - age * 2.6f;
        float a = expf(-w * w * 1.8f) * (1 - age / 3.5f);
        if (a > best) { best = a; bidx = d.idx + dist * 14; }
      }
      float base = 0.06f + 0.04f * sinf(T + x * 0.5f);
      if (best < base) put(x, y, T * 10 + (x + y) * 8, base);
      else put(x, y, bidx, best);
    }
}

static void fxVortex(float) {
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      float dx = x - 3.5f, dy = y - 3.5f, a = atan2f(dy, dx), r = sqrtf(dx * dx + dy * dy);
      put(x, y, a * 81.5f + r * 28 - T * 70, 0.55f + 0.45f * sinf(r * 1.3f - T * 3.0f + a * 2));
    }
}

static void fxRain(float dt) {
  float decay = expf(-dt * 3.0f);
  for (int y = 0; y < GH; y++) for (int x = 0; x < GW; x++) trail[y][x] *= decay;
  for (int x = 0; x < GW; x++) {
    rainY[x] += rainV[x] * dt;
    if (rainY[x] > GH + 3) { rainY[x] = -frand() * 6; rainV[x] = 4 + frand() * 5; }
    int hy = (int)floorf(rainY[x]);
    if (hy >= 0 && hy < GH) trail[hy][x] = 1;
  }
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      bool head = (int)floorf(rainY[x]) == y;
      put(x, y, x * 12 + T * 5, trail[y][x]);
      if (head) {  // whiten the falling head
        RGB &c = frame[y][x];
        c = {(uint8_t)((c.r + 255) / 2), (uint8_t)((c.g + 255) / 2), (uint8_t)((c.b + 255) / 2)};
      }
    }
}

static void fxTwinkle(float dt) {
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      float &s = star[y][x], &d = starDir[y][x];
      if (d > 0) { s += dt * d; if (s >= 1) { s = 1; d = -(0.6f + frand() * 1.2f); } }
      else if (d < 0) { s += dt * d; if (s <= 0) { s = 0; d = 0; } }
      else if (frand() < dt * 0.25f) { d = 1.5f + frand() * 2.5f; starIdx[y][x] = esp_random() & 255; }
      put(x, y, starIdx[y][x], max(0.03f, s * s));
    }
}

static void fxLava(float) {
  float bx[3], by[3];
  for (int i = 0; i < 3; i++) {
    bx[i] = 3.5f + 3.0f * sinf(T * (0.31f + i * 0.17f) + i * 2.1f);
    by[i] = 3.5f + 3.2f * sinf(T * (0.23f + i * 0.13f) + i * 1.3f);
  }
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      float f = 0;
      for (int i = 0; i < 3; i++) { float dx = x - bx[i], dy = y - by[i]; f += 2.6f / (dx * dx + dy * dy + 0.6f); }
      put(x, y, f * 55 + T * 6, 0.07f + 0.93f * clamp01((f - 0.55f) * 1.4f));
    }
}

static void fxPrism(float) {
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++)
      put(x, y, (x + y) * 14 + T * 55 + 20 * sinf(T * 0.7f + y * 0.6f), 0.75f + 0.25f * sinf(T * 2 + x * 0.8f));
}

typedef void (*FxFn)(float);
struct FxDef { const char *name; FxFn fn; };
static const FxDef EFFECTS[] = {
  {"Plasma", fxPlasma}, {"Aurora", fxAurora}, {"Fire", fxFire},
  {"Ripples", fxRipples}, {"Vortex", fxVortex}, {"Rain", fxRain},
  {"Twinkle", fxTwinkle}, {"Lava Lamp", fxLava}, {"Prism", fxPrism},
};
static const uint8_t NUM_EFFECTS = sizeof(EFFECTS) / sizeof(EFFECTS[0]);

// ---------- frame pipeline ----------
static RGB fadeFrom[GH][GW];
static float fadeT = 0, onLevel = 0;

static void startFade() { memcpy(fadeFrom, out, sizeof out); fadeT = 1; }

static float speedFactor() { return 0.12f * powf(25.0f, S.speed / 100.0f); }  // 0.12x .. 3x

static void renderFrame(float dtReal) {
  float dt = dtReal * speedFactor();
  T += dt;
  if (T > 10000) { startFade(); T = 0; }
  renderContent(dt);

  onLevel += ((S.on ? 1.0f : 0.0f) - onLevel) * min(1.0f, dtReal * 5);
  if (fadeT > 0) fadeT = max(0.0f, fadeT - dtReal / 0.7f);
  float f = sm(fadeT);
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      RGB a = frame[y][x], b = fadeFrom[y][x];
      out[y][x] = {(uint8_t)((a.r + (b.r - a.r) * f) * onLevel),
                   (uint8_t)((a.g + (b.g - a.g) * f) * onLevel),
                   (uint8_t)((a.b + (b.b - a.b) * f) * onLevel)};
    }
}
