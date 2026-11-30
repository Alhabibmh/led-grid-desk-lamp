// LED Grid firmware - ESP32-C3 mini + 8x8 zigzag WS2812B on GPIO 2
//
// First start (no WiFi saved): the board opens its own WiFi "LED-Grid-Setup".
//   Join it on your phone, pick your home WiFi and type the password.
// After that it joins your WiFi and answers at http://ledgrid.local (or its IP).
//
// API (CORS open, so the HTML app can run from any HTML runner):
//   GET /api/state                 -> JSON settings, effect + palette lists, device info
//   GET /api/set?effect=2&palette=1&brightness=50&speed=40&on=1&c0=ff0080&c1=..&c2=..
//   GET /api/frame                 -> 192 bytes, RGB of each pixel, row by row from top-left
//   GET /api/wifi/forget           -> erase saved WiFi and restart into setup mode
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Adafruit_NeoPixel.h>
#include "effects.h"
#include "display_modes.h"
#include "setup_page.h"

#define LED_PIN 2
#define LED_BUDGET_MA 400   // LED current cap: the grid runs from the board's 5V pin
#define HOSTNAME "ledgrid"
#define SETUP_AP "LED-Grid-Setup"

Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);
WebServer server(80);
DNSServer dns;
Preferences prefs;

static bool apMode = false, hasCreds = false, saveDirty = false, picDirty = false;
static uint32_t apSince = 0, lastChange = 0, lastFrame = 0, restartAt = 0, lastLog = 0;
static String scanJson = "[]";

// ---------- LED output with current limiting ----------
static void showOut(float pct) {
  float b = pct / 100.0f;
  uint32_t sum = 0;
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) sum += out[y][x].r + out[y][x].g + out[y][x].b;
  const float idle = NUM_LEDS * 0.8f;                 // ~0.8 mA per LED when dark
  float ma = sum * b * 20.0f / 255.0f + idle;         // ~20 mA per channel at full
  if (ma > LED_BUDGET_MA) b *= (LED_BUDGET_MA - idle) / (ma - idle);
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) {
      const RGB &c = out[y][x];
      strip.setPixelColor(xy(x, y), (uint8_t)(c.r * b + 0.5f), (uint8_t)(c.g * b + 0.5f), (uint8_t)(c.b * b + 0.5f));
    }
  strip.show();
}

// Spinner around the edge while joining WiFi
static void connectingAnim() {
  static const uint8_t ring[28][2] = {
    {0,0},{1,0},{2,0},{3,0},{4,0},{5,0},{6,0},{7,0},{7,1},{7,2},{7,3},{7,4},{7,5},{7,6},
    {7,7},{6,7},{5,7},{4,7},{3,7},{2,7},{1,7},{0,7},{0,6},{0,5},{0,4},{0,3},{0,2},{0,1}};
  memset(out, 0, sizeof out);
  int head = (millis() / 45) % 28;
  for (int k = 0; k < 6; k++) {
    int i = (head - k + 28) % 28;
    uint8_t v = 255 - k * 42;
    out[ring[i][1]][ring[i][0]] = {0, (uint8_t)(v / 2), v};
  }
  showOut(30);
}

// Slow blue breathing while in setup mode
static void portalAnim() {
  float v = 0.15f + 0.85f * (0.5f + 0.5f * sinf(millis() / 600.0f));
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) out[y][x] = {0, (uint8_t)(60 * v), (uint8_t)(255 * v)};
  showOut(20);
}

// ---------- settings ----------
static void loadSettings() {
  Settings tmp;
  prefs.begin("led", true);
  if (prefs.getBytes("s", &tmp, sizeof tmp) == sizeof tmp && tmp.version == SETTINGS_VERSION) S = tmp;
  prefs.end();
  if (S.effect >= NUM_EFFECTS) S.effect = 0;
  if (S.palette >= NUM_PALETTES) S.palette = 0;
  S.brightness = constrain(S.brightness, 0, 100);
  S.speed = constrain(S.speed, 1, 100);
  if (S.mode >= NUM_MODES) S.mode = MODE_EFFECTS;
  S.tz[sizeof S.tz - 1] = 0;

  defaultPicture();
  prefs.begin("led", true);
  if (prefs.getBytesLength("pic") == sizeof picture) prefs.getBytes("pic", picture, sizeof picture);
  prefs.end();
}
static void saveSettings() {
  prefs.begin("led", false);
  prefs.putBytes("s", &S, sizeof S);
  if (picDirty) prefs.putBytes("pic", picture, sizeof picture);
  prefs.end();
  picDirty = false;
}

static void applyTimeZone() {
  setenv("TZ", S.tz[0] ? S.tz : "UTC0", 1);
  tzset();
}

// ---------- JSON helpers ----------
static String jsonStr(const String &s) {
  String o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if ((uint8_t)c < 0x20) o += ' ';
    else o += c;
  }
  return o + "\"";
}
static String hexColor(RGB c) { char b[10]; snprintf(b, sizeof b, "\"#%02x%02x%02x\"", c.r, c.g, c.b); return b; }
static bool parseHex(String s, RGB &c) {
  s.replace("#", "");
  if (s.length() != 6) return false;
  uint32_t v = strtoul(s.c_str(), nullptr, 16);
  c = {(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
  return true;
}

static String stateJson() {
  String j;
  j.reserve(1600);
  j += "{\"on\":"; j += S.on ? "true" : "false";
  j += ",\"effect\":"; j += S.effect;
  j += ",\"palette\":"; j += S.palette;
  j += ",\"brightness\":"; j += S.brightness;
  j += ",\"speed\":"; j += S.speed;
  j += ",\"custom\":[";
  for (int i = 0; i < 3; i++) { if (i) j += ','; j += hexColor(S.custom[i]); }
  j += "],\"effects\":[";
  for (int i = 0; i < NUM_EFFECTS; i++) { if (i) j += ','; j += jsonStr(EFFECTS[i].name); }
  j += "],\"palettes\":[";
  for (int p = 0; p < NUM_PALETTES; p++) {
    RGB c[6];
    uint8_t n = paletteStops(p, c);
    if (p) j += ',';
    j += "{\"name\":"; j += jsonStr(PALETTES[p].name); j += ",\"colors\":[";
    for (int i = 0; i < n; i++) { if (i) j += ','; j += hexColor(c[i]); }
    j += "]}";
  }
  j += "],\"mode\":"; j += S.mode;
  j += ",\"clock\":{\"style\":"; j += S.clockStyle;
  j += ",\"h24\":"; j += S.clock24 ? "true" : "false";
  j += ",\"date\":"; j += S.clockDate ? "true" : "false";
  j += ",\"bg\":"; j += S.clockBg ? "true" : "false";
  j += ",\"tz\":"; j += jsonStr(S.tz);
  j += ",\"synced\":"; j += timeValid() ? "true" : "false";
  tm t;
  if (timeValid() && getLocalTime(&t, 0)) {
    char b[24];
    strftime(b, sizeof b, "%Y-%m-%d %H:%M:%S", &t);
    j += ",\"now\":"; j += jsonStr(b);
  }
  j += "},\"picture\":\"";
  for (int y = 0; y < GH; y++)
    for (int x = 0; x < GW; x++) { char b[7]; snprintf(b, sizeof b, "%02x%02x%02x", picture[y][x].r, picture[y][x].g, picture[y][x].b); j += b; }
  j += "\",\"device\":{\"ip\":"; j += jsonStr(WiFi.localIP().toString());
  j += ",\"ssid\":"; j += jsonStr(WiFi.SSID());
  j += ",\"rssi\":"; j += WiFi.RSSI();
  j += ",\"host\":\"" HOSTNAME ".local\",\"budget_ma\":"; j += LED_BUDGET_MA;
  j += ",\"uptime\":"; j += millis() / 1000;
  j += "}}";
  return j;
}

// ---------- HTTP handlers ----------
static void cors() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "*");
  server.sendHeader("Access-Control-Allow-Private-Network", "true");
  server.sendHeader("Cache-Control", "no-store");
}
static void sendState() { cors(); server.send(200, "application/json", stateJson()); }

static void handleSet() {
  bool palChanged = false;
  if (server.hasArg("on")) S.on = server.arg("on").toInt() ? 1 : 0;
  if (server.hasArg("effect")) {
    int e = server.arg("effect").toInt();
    if (e >= 0 && e < NUM_EFFECTS && e != S.effect) { startFade(); S.effect = e; fxReset(); }
  }
  if (server.hasArg("palette")) {
    int p = server.arg("palette").toInt();
    if (p >= 0 && p < NUM_PALETTES && p != S.palette) { S.palette = p; palChanged = true; }
  }
  if (server.hasArg("brightness")) S.brightness = constrain(server.arg("brightness").toInt(), 0, 100);
  if (server.hasArg("speed")) S.speed = constrain(server.arg("speed").toInt(), 1, 100);
  for (int i = 0; i < 3; i++) {
    String k = "c" + String(i);
    if (server.hasArg(k) && parseHex(server.arg(k), S.custom[i]) && S.palette == PAL_CUSTOM) palChanged = true;
  }
  if (palChanged) { startFade(); buildLUT(); }
  if (server.hasArg("mode")) {
    int m = server.arg("mode").toInt();
    if (m >= 0 && m < NUM_MODES && m != S.mode) { startFade(); S.mode = m; fxReset(); }
  }
  if (server.hasArg("clockStyle")) { S.clockStyle = server.arg("clockStyle").toInt() ? 1 : 0; startFade(); }
  if (server.hasArg("clock24")) S.clock24 = server.arg("clock24").toInt() ? 1 : 0;
  if (server.hasArg("clockDate")) S.clockDate = server.arg("clockDate").toInt() ? 1 : 0;
  if (server.hasArg("clockBg")) S.clockBg = server.arg("clockBg").toInt() ? 1 : 0;
  if (server.hasArg("tz")) {
    strlcpy(S.tz, server.arg("tz").c_str(), sizeof S.tz);
    applyTimeZone();
  }
  saveDirty = true;
  lastChange = millis();
  sendState();
}

// /api/picture?d=<384 hex chars: RGB of each pixel, row by row from top-left>
static void handlePicture() {
  String d = server.arg("d");
  if (d.length() != GW * GH * 6) { cors(); server.send(400, "text/plain", "need 384 hex characters"); return; }
  char b[3] = {0, 0, 0};
  uint8_t *p = (uint8_t *)picture;
  for (int i = 0; i < GW * GH * 3; i++) { b[0] = d[i * 2]; b[1] = d[i * 2 + 1]; p[i] = strtoul(b, nullptr, 16); }
  picDirty = saveDirty = true;
  lastChange = millis();
  cors();
  server.send(200, "application/json", "{\"ok\":true}");
}

static void handleFrame() {
  cors();
  server.send_P(200, "application/octet-stream", (const char *)out, sizeof out);
}

static void startApiServer() {
  server.on("/", HTTP_GET, [] {
    cors();
    server.send(200, "text/plain", "LED Grid is running. Open the LED Grid app on your phone.\n");
  });
  server.on("/api/state", HTTP_GET, sendState);
  server.on("/api/set", HTTP_ANY, handleSet);
  server.on("/api/frame", HTTP_GET, handleFrame);
  server.on("/api/picture", HTTP_ANY, handlePicture);
  server.on("/api/wifi/forget", HTTP_ANY, [] {
    prefs.begin("wifi", false); prefs.clear(); prefs.end();
    cors();
    server.send(200, "application/json", "{\"ok\":true}");
    restartAt = millis() + 800;
  });
  server.onNotFound([] {
    cors();
    if (server.method() == HTTP_OPTIONS) server.send(204);
    else server.send(404, "text/plain", "not found");
  });
  server.begin();
}

// ---------- WiFi ----------
static bool connectWiFi() {
  prefs.begin("wifi", true);
  String ssid = prefs.getString("ssid", ""), pass = prefs.getString("pass", "");
  prefs.end();
  hasCreds = ssid.length() > 0;
  if (!hasCreds) return false;

  Serial.printf("Joining WiFi \"%s\"...\n", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.begin(ssid.c_str(), pass.c_str());
  WiFi.setTxPower(WIFI_POWER_8_5dBm);  // C3 mini boards often fail to connect at full power
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000) { connectingAnim(); delay(20); }
  if (WiFi.status() != WL_CONNECTED)
    Serial.printf("Could not join \"%s\" (status %d) - wrong password or 5 GHz-only network?\n", ssid.c_str(), WiFi.status());
  return WiFi.status() == WL_CONNECTED;
}

static void startPortal() {
  apMode = true;
  apSince = millis();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_AP_STA);
  int n = WiFi.scanNetworks();
  scanJson = "[";
  int added = 0;
  for (int i = 0; i < n && added < 15; i++) {
    String s = WiFi.SSID(i);
    if (!s.length() || scanJson.indexOf(jsonStr(s)) >= 0) continue;
    if (added++) scanJson += ',';
    scanJson += "{\"ssid\":" + jsonStr(s) + ",\"rssi\":" + String(WiFi.RSSI(i)) +
                ",\"lock\":" + (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "false" : "true") + "}";
  }
  scanJson += "]";
  WiFi.scanDelete();

  bool apOk = WiFi.softAP(SETUP_AP, nullptr, 6);  // open network on channel 6
  WiFi.setTxPower(WIFI_POWER_8_5dBm);             // C3 mini antennas garble the signal at full power
  Serial.printf("Setup network %s at %s (found %d networks nearby)\n", apOk ? "started" : "FAILED",
                WiFi.softAPIP().toString().c_str(), n);
  dns.start(53, "*", WiFi.softAPIP());
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t) { Serial.println("Setup: a phone joined LED-Grid-Setup"); },
               ARDUINO_EVENT_WIFI_AP_STACONNECTED);
  server.on("/", HTTP_GET, [] { Serial.println("Setup: setup page opened"); server.send(200, "text/html", SETUP_HTML); });
  server.on("/scan", HTTP_GET, [] { server.send(200, "application/json", scanJson); });
  server.on("/save", HTTP_POST, [] {
    String ssid = server.arg("ssid"), pass = server.arg("pass");
    ssid.trim();
    if (!ssid.length()) { server.send(400, "text/plain", "Network name is required"); return; }
    prefs.begin("wifi", false);
    prefs.putString("ssid", ssid);
    prefs.putString("pass", pass);
    prefs.end();
    server.send(200, "text/html", SAVED_HTML);
    Serial.printf("Setup: saved WiFi \"%s\", restarting\n", ssid.c_str());
    restartAt = millis() + 1500;
  });
  server.onNotFound([] {  // send every other request to the setup page (captive portal)
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    server.send(302, "text/plain", "");
  });
  server.begin();
  Serial.println("Setup mode: join WiFi \"" SETUP_AP "\" on your phone");
}

// ---------- main ----------
void setup() {
  strip.begin();
  strip.clear();
  strip.show();  // blank immediately so random power-on colours can't draw current
  Serial.begin(115200);
  delay(300);

  loadSettings();
  buildLUT();
  fxReset();

  if (connectWiFi()) {
    MDNS.begin(HOSTNAME);
    MDNS.addService("http", "tcp", 80);
    configTzTime(S.tz[0] ? S.tz : "UTC0", "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    startApiServer();
    Serial.printf("Connected. Open the app and use %s or http://%s.local\n",
                  WiFi.localIP().toString().c_str(), HOSTNAME);
  } else {
    startPortal();
  }
  lastFrame = millis();
}

void loop() {
  server.handleClient();
  uint32_t now = millis();

  if (apMode) {
    dns.processNextRequest();
    portalAnim();
    if (hasCreds && now - apSince > 180000) ESP.restart();  // saved WiFi was down: try it again
  } else if (now - lastFrame >= 20) {  // ~50 fps
    float dt = min(0.1f, (now - lastFrame) / 1000.0f);
    lastFrame = now;
    renderFrame(dt);
    showOut(S.brightness);
    if (saveDirty && now - lastChange > 3000) { saveSettings(); saveDirty = false; }
    if (now - lastLog > 30000) {
      lastLog = now;
      Serial.printf("IP %s  RSSI %d\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    }
  }

  if (restartAt && now > restartAt) ESP.restart();
  delay(1);
}
