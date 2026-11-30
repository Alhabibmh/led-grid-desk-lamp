# LED Grid Desk Lamp

![LED Grid Desk Lamp](images/cover.jpg)

An 8 × 8 panel of colour LEDs behind 64 white caps, controlled from your phone over WiFi. It runs moving light effects, shows pictures you draw square by square, and works as a clock that sets itself from the internet.

![The three modes: effects, pictures and the internet clock](images/modes.gif)

## What's in this repo

| Folder | Contents |
| --- | --- |
| `firmware/ledgrid/` | The lamp's firmware (Arduino sketch for ESP32-C3) |
| `firmware/led_test/` | A short test that checks every LED and the wiring order |
| `app/` | The phone app: one HTML file, nothing to install |
| `stl/` | The 3D print files |
| `images/` | Diagrams used below |

## Supplies

**Electronics**

- ESP32-C3 mini board
- WS2812B 5 V LED strip, 64 LEDs (cut into 8 pieces of 8)
- Thin enamelled copper wire, for the joints between strips
- 3 hookup wires, from the board to the strip
- USB-C cable that carries data, and a 5 V USB charger

**3D printed parts**

| Part | File | Qty | Colour |
| --- | --- | --- | --- |
| Case | `stl/case.stl` | 1 | Any |
| LED holder | `stl/led-holder.stl` | 1 | Any |
| Grid | `stl/grid.stl` | 1 | Black, so light stays in each square |
| Cap | `stl/cap.stl` | 64 | White, so it glows |

Print all 64 caps at once. With that many on the bed, each layer cools while the printer works on the others. A single cap printed alone stays too hot and its thin walls melt out of shape.

## Build

### 1. Weave the strips through the LED holder

The grid's squares are 17.14 mm apart, but the LEDs on the strip are spaced wider. After each LED the strip goes down through a slot in the holder, runs under the plate and comes back up, so every LED lands in the middle of its square.

![Weaving the strip through the holder](images/weaving.png)

### 2. Wire the zigzag

The 64 LEDs form one chain that snakes back and forth. At each strip end, solder three wires to the next strip: **DO → Din**, **+5V → +5V**, **GND → GND**. Neighbouring strips face opposite ways, so check the printed arrows. Scrape the enamel off the wire ends before soldering.

![How the 8 strips are joined](images/wiring-layout.png)

### 3. Connect the ESP32-C3

Three wires, nothing else: **5V → +5V**, **GND → GND**, **GPIO 2 → Din** of the first LED. The firmware keeps the LEDs under 400 mA, so the board's USB power runs the whole grid.

![ESP32-C3 wired to the strip](images/esp32-to-strip.png)

### 4. Flash the firmware

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. In Settings, add this to **Additional boards manager URLs**:
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
3. Install **esp32 by Espressif Systems** (Boards Manager) and **Adafruit NeoPixel** (Library Manager).
4. Tools menu: Board **ESP32C3 Dev Module**, **USB CDC On Boot: Enabled**, and the board's port.
5. Upload `firmware/led_test/led_test.ino` first. You should see one red LED at a time snaking through all 64, then rows, columns, corners (red top-left) and solid colours.
6. Then open `firmware/ledgrid/ledgrid.ino` and upload it.

No port? Try another cable (some only charge), or hold **BOOT** while plugging the board in.

### 5. Connect it to WiFi

1. The grid breathes blue the first time it starts.
2. On your phone, join the **LED-Grid-Setup** WiFi network. A setup page opens (or go to `192.168.4.1`).
3. Pick your home WiFi and type its password. The grid saves it and restarts.

The ESP32-C3 only works with 2.4 GHz WiFi.

### 6. Open the app

Open `app/led-grid-app.html` on your phone, in Safari or an HTML viewer app, while on the same WiFi. It finds the lamp at `ledgrid.local`, or you can type its IP address.

- **Effects:** 9 effects (Plasma, Aurora, Fire, Ripples, Vortex, Rain, Twinkle, Lava Lamp, Prism) and 9 colour palettes, with brightness and speed sliders.
- **Picture:** draw square by square, or turn a photo into 8 × 8. Save your favourites.
- **Clock:** internet time, scrolling with the date or as big digits, 12 or 24 hour.
- **Settings:** six app themes and device info.

## Troubleshooting

| What you see | Fix |
| --- | --- |
| The board keeps restarting ("Brownout detector was triggered") | The LEDs are pulling too much power. Check for a short or a strip with +5V and GND swapped. |
| Only the first rows light up | A joint is broken where the light stops. Resolder DO → Din there and check the strip's arrows. |
| LEDs get dimmer along the chain | Voltage drops through thin wires. Make the +5V and GND joints solid. |
| Red and green are swapped | In `ledgrid.ino`, change `NEO_GRB` to `NEO_RGB`. |
| The app can't reach the lamp | Use the same WiFi, or type the lamp's IP address instead of `ledgrid.local`. |
