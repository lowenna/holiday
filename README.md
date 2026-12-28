# ESP32 Holiday & Formula 1 Countdown Display

Dual-mode smart display firmware built with **PlatformIO (Arduino-ESP32)** for the **2.8" AZ-Touch MOD (`320x240` ILI9341 + XPT2046)** and in active porting for the **Waveshare ESP32-S3-Touch-LCD-4.3C-BOX (`800x480` ST7262 RGB + GT911)**.

---

## Part 1: First-Time User & Setup Guide

### 1. Supported Hardware
* **Primary Target (Production)**: **AZ-Delivery ESP32 DevKit V4** in an **AZ-Touch MOD V01-03** enclosure (`320x240` ILI9341 SPI TFT on CS=5, DC=4, RST=22, SCLK=18, MOSI=23, MISO=19; XPT2046 touch on CS=14, IRQ=27; active-LOW PWM backlight on GPIO 15; passive buzzer on GPIO 21).
* **Secondary Target (Headless OTA Port Ready)**: **Waveshare ESP32-S3-Touch-LCD-4.3C-BOX** (`N16R8`: 16 MB QIO Flash, 8 MB OPI PSRAM, ST7262 16-bit RGB panel, GT911 I2C touch). Currently runs headless with Wi-Fi, Web Portal, and multi-board Cloud OTA enabled.

### 2. First Boot & Wi-Fi Provisioning
1. Power on the device. On first boot (or if no saved Wi-Fi connects within 15s), it displays a QR code and starts a SoftAP hotspot named **`countdown-xxxx`** (derived from the ESP32 eFuse MAC).
2. Scan the QR code (or join **`countdown-xxxx`**) and open **`http://192.168.4.1`** to enter your Wi-Fi credentials (stores up to **5 MRU networks** in NVS `wifi_networks`).
3. UK time (`GMT0BST,M3.5.0/1,M10.5.0`) syncs via NTP (`pool.ntp.org` / `time.nist.gov`) with automatic **HTTPS `Date` header** fallback (`https://google.com`) if UDP 123 is blocked.
4. **Touch Calibration**: Tap anywhere on the boot screen during Wi-Fi/time sync to queue the **4-corner crosshair calibration** (`runTouchCalibration()`).

### 3. On-Device Touch Controls
* **Top-Left (`x <= 45, y <= 40`)**: Opens the on-device Wi-Fi Setup portal.
* **Top-Middle (`x = 46..225, y <= 28`, Holiday Mode)**: Opens the **2-page Weather Detail Popup** (Page 1: Feels Like, Humidity, Wind/Compass, Max UV, Sunrise/Sunset; Page 2: Sea Temp, Wave Height, Gusts, Cloud Cover, Pressure, Daylight Duration).
* **Top-Right Gear (`x >= 230, y <= 40`)**: Opens the **Status & Apps Menu** (**Rain** `mm`/`%`/Off, **ISS** live tracker, **Planets & Moon**, **Settings** QR & System Monitor, **Audio**, **Dim**, **Mode** Holiday/F1, **Play**).
* **Holiday Clock (`y = 169..217`)**: Tap to cycle **Countdown (`DD.HH:MM:SS`)**, **Destination Local Time**, and **UK Home Time**.
* **Holiday Weather Strip (`y = 86..147`)**: Tap to cycle **5 forecast pages** (`Next 8h`, `+8-16h`, `+16-24h`, `Days 1-8`, `Days 9-16`).
* **F1 Round Card (`y = 110..162`)**: Tap `<` (`x <= 46`) or `>` (`x >= 274`) to browse past and upcoming Grand Prix rounds.
* **F1 Session/Results Strip (`y = 166..236`)**: Tap to open the **4-tab F1 Hub** (`Weekend`/`Results`, `Drivers`, `Teams`, `Calendar` with 5-row pagination).

### 4. Web Portal (`http://countdown-xxxx.local`)
* **Settings**: Destination, Departure Date & Time (UK), Resort `+1h` offset, Home City, Countdown clock color, and Background Image (Built-in Maldives beach, GitHub presets, or custom photo/URL cropped to `320x240` JPEG in LittleFS).
* **Screen**: Live `320x240` 24-bit BMP capture (`/screen.bmp`) with remote click-to-tap (`/tap`).
* **Update**: Board-aware **Check GitHub for Update** or manual `.bin` upload with chip-ID header validation.
* **Info**: Live sparklines (Core 0/1 CPU, Heap, RSSI), partition/LittleFS usage, and categorized NVS key inspector/reset.

---

## Part 2: Senior Developer Architecture & Handover

### 1. Repository & Module Map
* `platformio.ini` — Multi-board build environments (`az-delivery-devkit-v4-com3`, `az-delivery-devkit-v4-ota`, `waveshare-43c-usb`, `waveshare-43c-ota`).
* `upload.cmd` / `publish.cmd` / `ota_push.py` / `scripts/publish_firmware.py` — CLI upload switcher (`upload.cmd [az|ws] <com|ota>`), dual-board GitHub publisher, and auto-version stamper (`YYYY.MM.DD.HHMM`).
* `src/main.cpp` — Concise entry point coordinating `setup()`, `loop()`, mode switching, and main screen touch routing.
* `include/ui_widgets.h` & `src/ui_widgets.cpp` — Shared dark-slate UI headers, buttons, QR code cards, sparklines, and error screens.
* `include/holiday_ui.h` & `src/holiday_ui.cpp` — Holiday screen sprites, top status bar, 7-segment clock, 2x2 Status menu, and QR Settings screen.
* `include/boot_wifi.h` & `src/boot_wifi.cpp` — Dual-core idle CPU telemetry, boot progress cards, SoftAP Wi-Fi portal, and HTTPS `Date` header fallback clock sync.
* `include/nvs_config.h` & `src/nvs_config.cpp` — NVS `Preferences` read/write (strictly `<=15`-char keys), 5-slot MRU Wi-Fi list, and legacy namespace cleanup.
* `include/touch_backlight.h` & `src/touch_backlight.cpp` — XPT2046 4-corner bilinear touch calibration/mapping and active-LOW PWM backlight dimming (`GPIO 15`).
* `include/web_portal.h` & `src/web_portal.cpp` — Port 80 `WebServer` endpoints (`/sysinfo`, `/save`, `/screen.bmp`, `/tap`, `/uploadbg`, `/bg.jpg`, `/update`).
* `include/ota_updater.h` & `src/ota_updater.cpp` — Local HTTP `.bin` upload, progress bar UI, GitHub version check, and chip-ID (`0x0000` ESP32 vs `0x0009` ESP32-S3) binary header validation.
* `include/f1.h` & `src/f1.cpp` — Sportstimes/Jolpica API parsers, procedural 3D carbon-fiber renderer, gold LED countdown, and 4-tab F1 Hub.
* `src/weather.cpp` — Open-Meteo geocoding, 24h/16d forecast, and marine sea temp/wave height fetcher.
* `include/iss.h` & `src/iss.cpp` — Raw `WiFiClientSecure` socket client for `api.wheretheiss.at`, `PROGMEM` world map, and 72h visible pass predictor.
* `include/planets.h` & `src/planets.cpp` — Offline JPL heliocentric orbital mechanics (Mercury–Saturn) and lunar phase renderer.
* `include/audio.h` & `src/audio.cpp` — Non-blocking PWM tone sequencer (`GPIO 21`).
* `include/waveshare_43c_hal.h` — Headless HAL stubs for `TFT_eSPI`, `TJpg_Decoder`, and `XPT2046_Touchscreen` on ESP32-S3.

### 2. AZ-Touch Hardware & DRAM Optimizations
Classic ESP32 has **no PSRAM** and ~320 KB DRAM, requiring strict memory discipline alongside mbedTLS (`~45–50 KB` contiguous heap per SSL handshake):
1. **Half-Height Banded Sprites**: `topTimeSprite` (`320x24` = `15.4 KB`) and `countdownFgSprite` (`320x32`–`48` = `20.5–30.7 KB`) render overlays in two horizontal strips instead of allocating a `153.6 KB` full-screen sprite.
2. **Pre-TLS Sprite Eviction**: `topTimeSprite.deleteSprite()` and `countdownFgSprite.deleteSprite()` free `~46 KB` contiguous DRAM before spawning Core 0 HTTPS tasks (`f1Fetch`, `issFetch`) or OTA transfers, then reallocate via `initSprites()`.
3. **LittleFS Streaming JPEG Backgrounds**: Custom `320x240` JPEGs (`<=64 KB`) decode directly from `/bg.jpg` into strip sprites via `TJpgDec.drawFsJpg()`.
4. **Procedural Carbon-Fiber Weave**: F1 Mode synthesizes its `16x16` diagonal weave from a `256-byte` luminance LUT (`tileLum[16][16]`) with zero `PROGMEM` image overhead.
5. **ILI9341 Shimmer Fix & SPI Re-Sync**: Custom `0xB1`/`0xC5`/`0xC7` register init eliminates dark-slate LCD flicker; `/screen.bmp` resets `TFT_CS`, `AZTOUCH_TOUCH_CS`, and `SPI` after `tft.readRectRGB()` to prevent touch lockups.
6. **Raw TLS Socket for ISS**: `iss.cpp` uses raw `WiFiClientSecure` HTTP/1.0 + `Host: api.wheretheiss.at` because `HTTPClient::begin(client, url)` in `espressif32@6.7.0` mishandles virtual-host routing on `wheretheiss.at`.

### 3. Strict Technical Constraints & AI Patch Workflow
* **NVS Key Length (`<= 15` chars)**: All `Preferences` keys must be `<=15` chars inside active namespaces (`holiday`, `location`, `display`, `touch`, `geocode`, `wifi_networks`).
* **Dual-Core FreeRTOS Rules**: Network tasks run on **Core 0**; all TFT/SPI/touch calls run on **Core 1** (`16 KB` loop stack). Guard shared state with `portMUX_TYPE`, heap-allocate large arrays (`new`/`delete[]`), and serialize TLS fetches.
* **AI Context & Windows `.cmd` Patch Workflow**:
  * `publish.cmd` bundles active `.c`, `.cpp`, `.h`, `.ini`, `.py`, `.cmd`, `.md`, and `.txt` files (excluding binary font/image arrays `maldives.h`, `NotoSansBold36.h`, `NotoSansBold48Digits.h`, `FreeSans7pt7b.h`) into `ai_context.txt` for full-codebase AI handoffs.
  * When requesting AI code updates, ask for **self-contained Windows `.cmd` scripts** that decode Base64-encoded PowerShell payloads (`[Text.Encoding]::UTF8.GetString([Convert]::FromBase64String(...))`) and write files with UTF-8 no-BOM (`System.Text.UTF8Encoding $false`), keeping each `.cmd` under ~6 KB to stay safely below `cmd.exe`'s 8,191-character command-line limit and avoid CRLF/quoting corruption.

### 4. Known Limitations & Planned Features
* **Waveshare 4.3C Display/Touch/Audio**: Currently headless (`include/waveshare_43c_hal.h`). Next hardware step: wire `ESP32_Display_Panel` or `LovyanGFX` (`800x480` ST7262 RGB), `GT911` I2C touch (`SDA=8, SCL=9`), `CH422G` backlight control, and `ES8311` I2S audio.
* **Planned Feature — Holiday End / Return Date & Time (UK)**: Add `end_year`, `end_month`, `end_day`, `end_hour`, and `end_minute` to `"holiday"` NVS and the Web Portal Settings tab so `isCurrentlyOnHoliday()` automatically reverts F1 session times, top-bar clock/weather, and banners back to UK Home mode after the return timestamp.

## ESP32-S3 / Waveshare 4.3C Port Status & Architecture

### Supported Hardware Targets
1. **AZ-Touch MOD (`az-delivery-devkit-v4-com3` / `az-delivery-devkit-v4-ota`)**
   * **MCU**: ESP32-D0WDQ6 (4 MB Flash, 520 KB SRAM, no PSRAM)
   * **Display & Touch**: 320x240 ILI9341 SPI + XPT2046 resistive touch (`TFT_eSPI`), GPIO 21 passive piezo beeper, LEDC PWM backlight
   * **OTA Binary**: `firmware/firmware-aztouch.bin` (chip ID `0x0000`)
2. **Waveshare ESP32-S3-Touch-LCD-4.3C & Headless DevKitC-1 N16R8 (`waveshare-43c-usb` / `waveshare-43c-ota`)**
   * **MCU**: ESP32-S3-WROOM-1-N16R8 (16 MB QIO Flash via `default_16MB.csv`, 8 MB OPI PSRAM via `qio_opi`)
   * **Display & Touch HAL (`include/waveshare_43c_hal.h`)**: LovyanGFX `Bus_RGB` + `Panel_RGB` (800x480 ST7262 16-bit RGB565 framebuffer in OPI PSRAM) + `Touch_GT911` (I2C `SDA=8, SCL=9`, `0x5D`/`0x14`) + CH422G I2C IO expander (`0x24`/`0x38`) for backlight & speaker PA
   * **Headless S3 DevKitC-1 Safe Mode**: `waveshare_43c_hal.h` probes I2C (`0x24` CH422G, `0x5D`/`0x14` GT911) and `src/audio.cpp` probes `0x18` (ES8311) once at boot. When absent (e.g., on a bare ESP32-S3-DevKitC-1 N16R8), I2C bus writes and touch polling short-circuit cleanly without NACK stalls while the 800x480 PSRAM framebuffer remains active for remote viewing via `/screen.bmp` and `/tap`.
   * **OTA Binary**: `firmware/firmware-waveshare-43c.bin` (chip ID `0x0009`)

### Completed 800x480 UI & Audio Features (`BOARD_WAVESHARE_43C`)
* **Responsive Resolution (`include/display_config.h`)**: `DISP_W` (800 vs 320) and `DISP_H` (480 vs 240) scale all UI screens (`holiday_ui.cpp`, `weather.cpp`, `f1.cpp`, `iss.cpp`, `planets.cpp`, `ui_widgets.cpp`, `boot_wifi.cpp`) and touch hitboxes while preserving the exact 320x240 AZ-Touch layout.
* **800x480 Typography & JPEG Stretching**: Main Holiday mode stretches 320x240 JPEG blocks (`2.5x` X, `2.0x` Y) to fill 800x480 in `holiday_ui.cpp`, renders the destination banner in `FreeSansBold24pt7b` (48px), and renders the 7-segment countdown in `2x Font7` (96px).
* **Remote Web Portal Screen & Telemetry (`src/web_portal.cpp`, `include/otawebpage.h`)**: `/screen.bmp`, `/tap`, and `/sysinfo` dynamically adapt to `DISP_W x DISP_H` (`800x480` on S3, `320x240` on AZ-Touch) and expose live OPI PSRAM, Flash, CPU, NVS, and weather sync telemetry.
* **ES8311 I2S Audio (`src/audio.cpp`)**: Uses ESP-IDF `driver/i2s.h` (`MCLK=16, BCLK=9, LRCK=45, DOUT=8, DIN=10`, 16 kHz stereo PCM sine generator) + ES8311 I2C (`0x18`) register init when ES8311 is detected on I2C, falling back to `tone()`/`noTone()` on AZ-Touch.

### AI Context Bundle (`ai_context.txt`)
* `ai_context.txt` is automatically regenerated by `publish.cmd` (via `bundle_ai.ps1`) and committed to the root of the repository (`lowenna/holiday`).
* It concatenates the full project file tree, `platformio.ini`, `include/*`, `src/*`, `scripts/*`, and build/upload scripts into a single context snapshot for AI-assisted development sessions.
* When starting a new session, attach `ai_context.txt` and `README.md` so the full multi-board codebase is immediately available.
### Build, Upload & Publish Scripts
* `build.cmd`: Compiles both `az-delivery-devkit-v4-ota` and `waveshare-43c-ota` locally without modifying git or `ai_context.txt`.
* `publish.cmd`: Builds both targets, updates `firmware/version.json` and `firmware/*.bin`, regenerates `ai_context.txt`, and commits/pushes to GitHub.
* `upload.cmd`: Flashes either target over USB (`upload az com3`, `upload ws comX`) or Wi-Fi OTA (`upload az ota`, `upload ws ota` via `ota_push.py`).

### Arrival Checklist for ESP32-S3-DevKitC-1 N16R8
1. Connect USB-C cable to the **UART** port (not the native USB OTG port) and run `upload.cmd ws comX`.
2. Join the `countdown-xxxx` SoftAP (password `holiday123`) to provision Wi-Fi, then open `http://countdown-xxxx.local`.
3. Verify **Info** tab (`16.00 MB` Flash, `8 MB` OPI PSRAM, `6.25 MB` OTA slot) and **Screen** tab (`800x480` live framebuffer + click-to-tap navigation).
