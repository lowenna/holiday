# ESP32 Holiday & Formula 1 Countdown Display

A dual-mode smart desk display built for the **AZ-Delivery ESP32 DevKit V4** and **2.8" AZ-Touch MOD** (`320×240` ILI9341 TFT + XPT2046 resistive touchscreen)—or any raw **ESP32 DevKitC** wired directly to a standard `2.8"` ILI9341 SPI TFT touch module. Designed for zero-flicker sprite rendering, dual-core background networking, custom LittleFS photo backgrounds, and over-the-air (OTA) firmware updates.

---

## End-User Features

### 1. Holiday Countdown Mode
* **Live Countdown & World Clocks**: High-contrast 7-segment display that cycles on tap between **Departure Countdown** (`DAYS.HH:MM:SS`), **Destination Local Time**, and **UK Home Time** (`Europe/London`).
* **Custom Background Photos & Countdown Colors**: Choose from the built-in Maldives beach scene, GitHub-hosted preset scenes, or upload/paste any custom photo or web URL from your phone or PC (automatically center-cropped and compressed in-browser to `320×240` JPEG and persisted in LittleFS). Customize the countdown digit color with live contrast preview.
* **Arrival Mode**: Automatically transitions to a `"Day N"` arrival counter with a celebratory chime once departure time is reached.
* **Live Destination Weather & Marine Forecast**:
  * Top status bar displaying current temperature, weather condition icon, and optional resort `+1h` island offset.
  * Interactive 8-slot forecast bar cycling on tap through **Next 8h**, **+8–16h**, **+16–24h**, **Days 1–8**, and **Days 9–16** (with rainfall in `mm` or `%`).
  * Two-page Weather Detail popup showing **Feels Like, Humidity, Wind, UV Index, Sunrise/Sunset** and **Sea Surface Temperature, Wave Height, Gusts, Cloud Cover, Pressure, Daylight Length**.

### 2. Formula 1 Mode
* **Procedural Carbon-Fiber UI**: Real-time 3D diagonal `2×2` twill carbon-fiber weave background with radial vignette and translucent alpha-blended dark-glass cards.
* **Animated Boot Splash & Progress Bar**: Displays the F1 badge and real-time sync progress while downloading schedules, standings, and race results.
* **Session Countdown**: Yellow-gold (`0xFEA0`) 7-segment LED timer (`DD:HH:MM:SS` under 100 days; full-size `DDD:HH:MM` at 100+ days) counting down to the next track session.
* **Interactive Round Browser & Cached Results**: Step backward and forward across every round of the current and upcoming seasons via `<` / `>` chevrons. Completed rounds display **P1–P5 podium cards** (with team color bars and points) instantaneously from an in-memory multi-round cache; upcoming rounds display localized session cards (`FP1`, `FP2`/`SQ`, `FP3`/`SPRINT`, `QUALI`, `RACE`).
* **4-Tab F1 Hub**: Tapping the session strip opens **Weekend / Results** (full 22-car classification with gaps/points), **Drivers** (Top 10 WDC), **Teams** (Top 10 WCC), and **Calendar** (full season schedule).

### 3. On-Device Status Tools & Astronomy
* **Live ISS Tracker (`NORAD 25544`)**: Real-time SGP4-lite orbital propagation over a world map, ground track, distance to Home and Destination, azimuth/elevation look angles, naked-eye visibility alerts, and 72-hour next visible pass predictions.
* **Planets & Moon**: Real-time 180° sky horizon radar for Mercury, Venus, Mars, Jupiter, and Saturn, rise/set times, and accurate lunar phase/illumination graphics.
* **System Monitor**: Live sparkline graphs for Core 0/Core 1 CPU load, free heap RAM, and Wi-Fi RSSI.
* **Smart Display & Audio**: 5 kHz PWM auto-dimming backlight, night clock-only mode, 4-corner bilinear touchscreen calibration (tap screen during boot), and non-blocking piezo chimes/melodies.

### 4. Web Portal & Dynamic Settings (`http://holiday-XXXX.local`)
* **Settings**: Configure Home City, Destination, Departure Date/Time, Resort `+1h` offset, Background Photo/URL, and Countdown Color—applied **dynamically in RAM with instant screen redraw** (no reboot required).
* **Screen**: Live `320×240` 24-bit BMP framebuffer capture straight from the ILI9341 display.
* **Update**: One-click Cloud OTA firmware updates from GitHub (`firmware/version.json`) or manual `.bin` upload.
* **Info**: Real-time dual-core CPU, Heap RAM, **OTA Firmware Slot**, **LittleFS Storage**, and Wi-Fi RSSI sparklines, plus a categorized NVS flash key inspector and per-namespace reset controls.

---

## Hardware Wiring

### Option A: AZ-Touch MOD Carrier Board (Plug-and-Play)
When plugging an **ESP32 DevKit V4 / DevKitC** directly into the **AZ-Touch MOD** PCB, all connections are routed automatically:

| Function | ESP32 GPIO | Notes |
| :--- | :--- | :--- |
| TFT & Touch SPI (`SCK / MISO / MOSI`) | `18 / 19 / 23` | Shared hardware VSPI bus (`27 MHz` TFT / `2.5 MHz` Touch) |
| TFT Control (`CS / DC / RST`) | `5 / 4 / 22` | ILI9341 `320×240` landscape (`rotation = 1`) |
| Touch Controller (`XPT2046 CS / IRQ`) | `14 / 27` | 4-corner bilinear calibrated resistive touch |
| Backlight PWM | `15` | Active-LOW (`0` = 100% brightness, `255` = off) at `5 kHz` |
| Piezo Buzzer | `21` | On-board AZ-Touch MOD piezo transducer |
### Option B: Direct Wiring (Raw ESP32 DevKitC + Bare 2.8" ILI9341 SPI Touch Module)
If you are wiring a **raw ESP32 DevKitC** directly to a standard red-PCB `2.8"` ILI9341 SPI TFT + XPT2046 touch display using DuPont jumper wires (without the AZ-Touch MOD carrier board), connect the **11 required pins** below. Notice that `SCK`, `MOSI`, and `MISO` are **shared (Y-spliced)** between the TFT header and the Touch header on the display PCB:

| Display Pin | Connects To (ESP32 DevKitC) | Required? | Notes |
| :--- | :--- | :--- | :--- |
| `VCC` | `3V3` (or `5V` if on-board 3.3V regulator is present) | **Yes** | ESP32 logic is `3.3V`; most red ILI9341 boards have an `XC6206` 3.3V LDO on `VCC` |
| `GND` | `GND` | **Yes** | Common ground |
| `CS` (TFT) | `GPIO 5` | **Yes** | ILI9341 SPI Chip Select |
| `RESET` | `GPIO 22` | **Yes** | ILI9341 Hardware Reset |
| `DC / RS` | `GPIO 4` | **Yes** | ILI9341 Data / Command select |
| `SDI (MOSI)` + `T_DIN` | `GPIO 23` *(shared)* | **Yes** | Wire both TFT `SDI` and Touch `T_DIN` to `GPIO 23` |
| `SCK` + `T_CLK` | `GPIO 18` *(shared)* | **Yes** | Wire both TFT `SCK` and Touch `T_CLK` to `GPIO 18` |
| `SDO (MISO)` + `T_DO` | `GPIO 19` *(shared)* | **Yes** | Wire both TFT `SDO` (needed for `/screen.bmp` capture) and Touch `T_DO` to `GPIO 19` |
| `T_CS` | `GPIO 14` | **Yes** | XPT2046 Touch Chip Select |
| `LED` (Backlight) | `GPIO 15` *(see polarity note)* | **Yes** | **Important**: Bare ILI9341 modules use **Active-HIGH** backlight (`HIGH` = ON), whereas AZ-Touch MOD uses an inverting transistor (**Active-LOW**). Change `-DTFT_BACKLIGHT_ON=HIGH` in `platformio.ini` and invert the `ledcWrite` duty cycle in `google-ai-main.cpp` (or tie `LED` directly to `3V3` for constant 100% brightness). |
| `T_IRQ` | `GPIO 27` *(or leave unconnected)* | Optional | Firmware polls XPT2046 over SPI (`getTouchPixel`), so `T_IRQ` is optional |
| Passive Piezo Buzzer | `GPIO 21` (+) & `GND` (-) | Optional | Firmware runs identically without a buzzer; `GPIO 21` simply toggles silently if nothing is wired |

> **Tip for Direct-Wired Builds**: Run the 4-corner touch calibration on first boot (tap the screen when prompted during startup) so touch coordinates match your specific panel orientation.
>
> **Future Code Note**: A compile-time `#define` flag for Active-HIGH backlight polarity can be added so switching between AZ-Touch MOD and bare ILI9341 modules requires only a single build flag toggle in `platformio.ini`.
---

## Technical Architecture

### Dual-Core FreeRTOS Concurrency Model
The firmware splits UI rendering and network I/O across both Xtensa LX6 cores (`240 MHz`) to keep the 1 Hz clock tick and touch responsiveness completely non-blocking:

* **Core 1 (`loopTask`, Priority 1)**:
  * Runs the main `loop()` at ~`35–40 Hz` (`delay(25)`), handling `WebServer::handleClient()`, XPT2046 touch polling with edge detection, PWM backlight transitions, `LcarsAudio` / `F1Audio` non-blocking tone sequencers, and `TFT_eSPI` sprite blits.
  * Synchronizes with Core 0 workers via `volatile` state flags (`weatherReadyToDraw`, `f1ReadyToDraw`, `gSettingsUpdatedRedraw`) and `portMUX_TYPE` spinlocks (`gF1Mux`) when copying shared schedule or results structs.
* **Core 0 (`PRO_CPU`, Priority 1)**:
  * **Wi-Fi & TCP/IP Stack**: Handles mDNS (`holiday-XXXX.local`), UDP NTP (`pool.ntp.org` with HTTPS `Date:` header fallback), and incoming HTTP portal requests.
  * **Background Worker Tasks**: Ephemeral pinned FreeRTOS tasks (`f1Fetch` with `10 KB` stack; weather/geocoding fetchers) execute sequential `WiFiClientSecure` (`mbedTLS`) HTTPS requests and delete themselves (`vTaskDelete(nullptr)`) upon completion.

### Memory & Contiguous Heap Engineering (`520 KB` DRAM)
Because the ESP32-D0WDQ6 lacks external PSRAM and `mbedTLS` requires a **~`48–52 KB` contiguous heap block** for TLS 1.2/1.3 handshakes, RAM allocation is tightly budgeted:

* **Pre-Allocated Shared Sprites (`46.08 KB` total)**:
  * `topTimeSprite` (`320×24×16-bit` = `15,360` bytes) and `countdownFgSprite` (`320×48×16-bit` = `30,720` bytes) are allocated once during boot to prevent heap fragmentation.
  * Taller UI regions—such as the `68px` F1 7-segment countdown (`2×34px`), `48px` F1 round banner (`2×24px`), `64px` F1 weekend strip (`2×32px`), and `124px` splash card (`24px` strips)—are rendered in horizontal slices using the existing `320×48` buffer rather than allocating full-screen sprites (`153.6 KB`).
* **Pre-TLS Sprite Yielding**:
  * Before spawning `f1FetchTask()`, `startBackgroundF1Fetch()` temporarily deletes `topTimeSprite` and `countdownFgSprite`, raising `ESP.getMaxAllocHeap()` from `~43 KB` to `~57–59 KB` so `WiFiClientSecure` handshakes never fail with `mbedTLS -32512 (SSL - Memory allocation failed)`.
* **Streaming JSON Parsers**:
  * Large payloads (such as `api.jolpi.ca/ergast/f1/2026/results.json`) are streamed in `512`-byte chunks via `http.getStreamPtr()`, parsing and freeing each race block as `"season":"` boundaries arrive rather than buffering the entire multi-kilobyte response in a single `String`.

### Flash Partition Layout (`min_spiffs.csv` — 4 MB Flash)
Configured via `board_build.partitions = min_spiffs.csv` and compiled with `-Os`:

| Partition | Subtype | Size | Purpose |
| :--- | :--- | :--- | :--- |
| `nvs` | `data/nvs` | `20 KB` | Persistent settings across 6 namespaces (`holiday`, `location`, `display`, `touch`, `geocode`, `wifi_networks`) |
| `otadata` | `data/ota` | `8 KB` | Active boot slot selector (`app0` vs. `app1`) |
| `app0` | `ota_0` | `1,920 KB` (`1.88 MB`) | Primary firmware OTA partition (`~74.5%` used / `~1.40 MB`) |
| `app1` | `ota_1` | `1,920 KB` (`1.88 MB`) | Secondary firmware OTA partition for seamless dual-bank OTA updates |
| `spiffs` | `data/spiffs` | `192 KB` (`128 KB` usable) | LittleFS mount storing active custom/preset background (`/bg.jpg`, `15–25 KB`) |

### External Data Sources & APIs

| Feature | Endpoint / Provider | Caching & Fallback Strategy |
| :--- | :--- | :--- |
| **F1 Calendars & Sessions** | `raw.githubusercontent.com/sportstimes/f1/main/_db/f1/{year}.json` | Primary source for full session timestamps (`FP1`–`GP`); falls back to `api.jolpi.ca/ergast/f1/{year}.json` and built-in 2026/2027 seed rounds. |
| **F1 Standings & Results** | `api.jolpi.ca/ergast/f1/` (`driverStandings`, `constructorStandings`, `results.json`) | Multi-round in-memory cache (`gF1ResultsCache`, up to 24 rounds) pre-populated on boot in paginated `100`-row streaming passes. |
| **Weather & Marine** | `api.open-meteo.com` & `marine-api.open-meteo.com` | Geocoded coordinates cached in NVS (`geocode` namespace); refreshed every 15 minutes (`WEATHER_INTERVAL_MS`). |
| **ISS Orbital TLE** | `celestrak.org/NORAD/elements/gp.php?CATNR=25544&FORMAT=TLE` | Propagated locally on-device in real time using analytical Keplerian/SGP4 perturbation math. |
| **Cloud OTA Manifest** | `raw.githubusercontent.com/lowenna/holiday/master/firmware/version.json` | Checked on boot and via the Web Portal **Update** tab; streams `.bin` directly into `Update.begin()`. |

### Web Portal HTTP Endpoints

| Method & Path | Description |
| :--- | :--- |
| `GET /` | Serves the single-page dark-mode portal (`OTA_PAGE_HTML` from `PROGMEM`). |
| `GET /sysinfo` | Returns JSON telemetry (dual-core CPU load, loop Hz, heap/flash/LittleFS stats, Wi-Fi RSSI, active settings, and categorized NVS entries). |
| `POST /save` | Validates and writes settings to NVS, reloads `/bg.jpg` into RAM, clears stale geocode cache, and sets `gSettingsUpdatedRedraw = true` for immediate Core 1 UI refresh without rebooting. |
| `POST /uploadbg` | Streams a browser-cropped `320×240` JPEG into LittleFS `/bg.jpg` (`MAX_CUSTOM_BG_BYTES = 65,536`). |
| `GET /bg.jpg` | Serves the active custom background from RAM (or built-in Maldives fallback) for portal preview restoration. |
| `GET /screen.bmp` | Reads back pixels from the ILI9341 (`tft.readRect`) and streams a 24-bit `320×240` Windows BMP (`230,454` bytes) in `16`-row chunks. |
| `POST /cloudota` / `POST /update` | Triggers GitHub HTTPS OTA pull or accepts direct multipart `.bin` firmware upload. |

---

## Building & Publishing Firmware

1. **First-Time USB Partitioning**:
   * Ensure `board_build.partitions = min_spiffs.csv` is set in `platformio.ini` (already configured).
   * If flashing a brand-new board or migrating from the legacy `1.25 MB` partition table, flash once over **USB (`COM3`)** so `esptool` writes the `1.90 MB` dual-OTA partition table to flash.
2. **Automated Build & Version Stamping**:
   * Run the PlatformIO **Build** task. `scripts/publish_firmware.py` automatically stamps `include/fw_version.h` with the UTC timestamp (`YYYY.MM.DD.HHMM`) and copies the compiled binary to `firmware/firmware.bin` alongside `firmware/version.json`.
3. **Deploying via OTA**:
   * **Local Push**: `ota_push.py` automatically pushes `firmware/firmware.bin` to `http://holiday-3811.local` during the **Upload** task.
   * **GitHub Cloud OTA**: Commit and push `/firmware/` to `master`; devices automatically detect the newer `FW_VERSION` on boot or when checking for updates in the web portal.
