// 8x8 zigzag (serpentine) WS2812B test - Arduino / Adafruit NeoPixel
// Brightness is kept LOW so it can run from USB power.
#include <Adafruit_NeoPixel.h>

#ifndef LED_PIN
#define LED_PIN 2           // GPIO wired to the grid's DIN (ESP32-C3 mini)
#endif
#define W 8
#define H 8
#define NUM (W * H)
#define B 20                // brightness 0-255

Adafruit_NeoPixel strip(NUM, LED_PIN, NEO_GRB + NEO_KHZ800);

// Zigzag: even rows run left->right, odd rows run right->left
uint16_t xy(uint8_t x, uint8_t y) {
  return y * W + ((y % 2 == 0) ? x : (W - 1 - x));
}

void clearAll() { strip.clear(); strip.show(); }

void phase(const char *name) {
  Serial.print("PHASE: "); Serial.println(name);
  clearAll(); delay(500);
}

void corners() {
  strip.setPixelColor(xy(0, 0),         strip.Color(B, 0, 0));  // top-left red
  strip.setPixelColor(xy(W - 1, 0),     strip.Color(0, B, 0));  // top-right green
  strip.setPixelColor(xy(0, H - 1),     strip.Color(0, 0, B));  // bottom-left blue
  strip.setPixelColor(xy(W - 1, H - 1), strip.Color(B, B, B));  // bottom-right white
  strip.show();
}

void runTest() {
  phase("1 chase raw index 0-63 (red)");
  for (int i = 0; i < NUM; i++) { strip.setPixelColor(i, strip.Color(B, 0, 0)); strip.show(); delay(60); }
  delay(800);

  phase("2 rows via xy() (green, each row left->right)");
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++) { strip.setPixelColor(xy(x, y), strip.Color(0, B, 0)); strip.show(); delay(40); }
  delay(800);

  phase("3 columns via xy() (blue)");
  for (int x = 0; x < W; x++) {
    strip.clear();
    for (int y = 0; y < H; y++) strip.setPixelColor(xy(x, y), strip.Color(0, 0, B));
    strip.show(); delay(300);
  }

  phase("4 corners");
  corners(); delay(3000);

  const char *names[] = {"5 all red", "5 all green", "5 all blue"};
  uint32_t cols[] = {strip.Color(B, 0, 0), strip.Color(0, B, 0), strip.Color(0, 0, B)};
  for (int c = 0; c < 3; c++) { phase(names[c]); strip.fill(cols[c]); strip.show(); delay(1200); }

  phase("6 corners (left on)");
  corners();
  Serial.println("DONE");
}

void setup() {
  // Blank the LEDs immediately so random power-on colours don't draw current
  strip.begin();
  strip.clear();
  strip.show();
  Serial.begin(115200);
  delay(2000);  // time for the USB serial monitor to attach
  Serial.print("LED test on GPIO "); Serial.println(LED_PIN);
  runTest();
}

void loop() {}
