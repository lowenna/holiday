# ESP32 Holiday & Formula 1 Countdown Display

A dual-mode smart desk display built for the **AZ-Delivery ESP32 DevKit V4** and **2.8" AZ-Touch MOD** (`320x240` ILI9341 TFT + XPT2046 resistive touchscreen).

---

## Features

### 1. Holiday Countdown Mode
* **Live Countdown & Clocks**: 7-segment display that toggles on tap between **Countdown** (`DAYS.HH:MM:SS`), **Destination Local Time**, and **UK Home Time** (`Europe/London`).
* **Arrival Mode**: Automatically switches to a `"Day N"` arrival counter with celebratory chime once departure time is reached.
* **Live Destination Weather & Marine Forecast**:
  * Top status bar displaying current temperature and conditions via Open-Meteo.
  * Interactive 8-slot forecast bar cycling through **Next 8h**, **+8–16h**, **+16–24h**, **Days 1–8**, and **Days 9–16** (with rainfall in `mm` or `%`).
  * Two-page Weather Detail popup showing **Feels Like, Humidity, Wind, UV Index, Sunrise/Sunset** and **Sea Surface Temperature, Wave Height, Gusts, Cloud Cover, Pressure, Daylight Length**.

### 2. Formula 1 Mode
* **Carbon-Fiber UI**: Procedural 3D diagonal `2x2` twill carbon-fiber background with translucent dark-glass cards.
* **Session Countdown**: High-contrast yellow-gold 7-segment LED timer (`DD:HH:MM:SS` under 100 days; full-size `DDD:HH:MM` at 100+ days) counting down to the next track session.
* **Round Browser**: Interactive Grand Prix banner with `<` / `>` chevrons to step through any round of the season.
* **Weekend Session Strip & F1 Hub**: Live schedule cards (`FP1`, `FP2`/`SQ`, `FP3`/`SPRINT`, `QUALI`, `RACE`) localized to Holiday time while away or UK time at home. Tapping the strip opens the 4-tab **F1 Hub** (**Weekend**, **Drivers**, **Teams**, **Calendar**).

### 3. On-Device Status Tools & Astronomy
* **Live ISS Tracker (`NORAD 25544`)**: Real-time orbital ground track over a world map, distance to Home and Destination, azimuth/elevation look angles, naked-eye visibility alerts, and 72-hour next visible pass predictions.
* **Planets & Moon**: Real-time 180° sky horizon radar for Mercury, Venus, Mars, Jupiter, and Saturn, rise times, and lunar phase/illumination graphics.
* **System Monitor**: Live sparkline graphs for Core 0/Core 1 CPU load, free heap RAM, and Wi-Fi RSSI.
* **Smart Display & Audio**: 5 kHz PWM auto-dimming backlight, night clock-only mode, 4-point touchscreen calibration (tap during boot), and non-blocking piezo chimes.

### 4. Web Portal & Cloud OTA Updates
* Accessible at `http://holiday-XXXX.local` or the device's IP address (QR code available under **Status -> Settings**).
* **Settings**: Configure destination, departure date/time, resort `+1h` offset, home city, and auto-dim.
* **Screen**: Live `320x240` BMP screen capture directly from the TFT framebuffer.
* **Update**: One-click cloud firmware updates from GitHub (`firmware/version.json`) or manual `.bin` upload.
* **Info**: Live telemetry sparklines and categorized NVS flash storage inspector/reset controls.

---

## Hardware Wiring (AZ-Touch MOD)

| Function | ESP32 GPIO |
| :--- | :--- |
| TFT & Touch SPI (`SCK / MISO / MOSI`) | `18 / 19 / 23` |
| TFT (`CS / DC / RST`) | `5 / 4 / 22` |
| Touch Controller (`XPT2046 CS / IRQ`) | `14 / 27` |
| Backlight PWM (Active-LOW) | `15` |
| Piezo Buzzer | `21` |

---

## Building & Publishing Firmware

1. Open the project in **PlatformIO** (`platformio.ini`).
2. Run the **Build** task—`scripts/publish_firmware.py` automatically stamps `include/fw_version.h` (`YYYY.MM.DD.HHMM`) and outputs `firmware/firmware.bin` and `firmware/version.json`.
3. Commit and push `/firmware/` to GitHub (`master`) so devices receive the update prompt automatically on boot or via the web portal.
