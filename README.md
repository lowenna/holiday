# Dual-Board ESP32 Holiday & Formula 1 Countdown (`lowenna/holiday`)

Multi-target PlatformIO firmware for a live Holiday & Formula 1 countdown clock with automatic weather/marine forecasts, ISS orbital pass tracking, Solar System planet visibility, web configuration portal, and dual-channel OTA updates.

---

## Supported Hardware Targets

| PlatformIO Environment | Board / SoC | Display & Touch | Audio | Flash / RAM |
| :--- | :--- | :--- | :--- | :--- |
| **`az-delivery-devkit-v4-com3`**<br>**`az-delivery-devkit-v4-ota`** | **AZ-Touch MOD** (`esp32dev`, ESP32-D0WDQ6) | `320x240` ILI9341 SPI TFT + XPT2046 resistive touch (PWM backlight on GPIO 15) | Passive piezo beeper (LEDC PWM on GPIO 21) | 4 MB Flash, 520 KB SRAM (no PSRAM) |
| **`waveshare-43c-usb`**<br>**`waveshare-43c-ota`** | **Waveshare ESP32-S3-Touch-LCD-4.3C** & **ESP32-S3-DevKitC-1 N16R8** (`BOARD_WAVESHARE_43C`) | `800x480` ST7262 16-bit RGB IPS + GT911 capacitive touch + CH422G I2C expander | ES8311 I2S DAC + speaker amp | 16 MB Flash (QIO), 8 MB OPI PSRAM |

---

## Architecture & Directory Layout

```text
├── platformio.ini              # Dual-board build & OTA upload environments
├── build.cmd                   # Compiles both AZ-Touch and Waveshare S3 OTA binaries
├── upload.cmd                  # Flashes AZ-Touch or Waveshare S3 via COM port or Wi-Fi OTA
├── publish.cmd                 # Builds both targets, stamps FW_VERSION, updates firmware/, bundles ai_context.txt, pushes to GitHub
├── serial.cmd                  # Opens PlatformIO serial monitor (115200 baud)
├── ota_push.py                 # Standalone HTTP multipart OTA pusher
├── make_clock_font.py          # Custom font generator for large countdown digits
├── backgrounds/
│   ├── manifest.json           # Preset background catalog ({ "id": "<slug>", "name": "<Label>" })
│   ├── <slug>_320x240.jpg      # 4:3 preset image for AZ-Touch (< 64 KB)
│   └── <slug>_800x480.jpg      # 5:3 widescreen preset image for Waveshare S3 (< 256 KB)
├── firmware/
│   ├── firmware-aztouch.bin    # Published AZ-Touch OTA binary (chip_id 0x0000)
│   ├── firmware-waveshare-43c.bin # Published Waveshare S3 OTA binary (chip_id 0x0009)
│   └── version.json            # Cloud OTA manifest ("version", "url", "urls": { "aztouch", "waveshare-43c" })
├── scripts/
│   ├── publish_firmware.py     # PlatformIO pre/post build hook: stamps FW_VERSION & writes firmware/ artifacts
│   └── make_commit_msg.py      # Generates commit message stamped with FW_VERSION
├── include/
│   ├── display_config.h        # DISP_W, DISP_H, MAX_BG_BYTES (64 KB vs 256 KB), UI scaling constants
│   ├── waveshare_43c_hal.h     # LovyanGFX Panel_RGB + Bus_RGB, CH422G I2C expander, GT911 touch, safe headless I2C probe
│   ├── gpiopins.h              # Pin assignments for AZ-Touch SPI TFT, touch, backlight, and piezo
│   ├── otawebpage.h            # Embedded 4-tab responsive Web Portal (Settings, Screen, Update, Info)
│   ├── fw_version.h            # Auto-stamped build version (YYYY.MM.DD.HHMM)
│   └── ...                     # Module headers (f1.h, holiday_ui.h, iss.h, nvs_config.h, planets.h, weather.h, web_portal.h)
└── src/
    ├── main.cpp                # Setup, FreeRTOS task orchestration, main loop, touch routing, dim clock mode
    ├── boot_wifi.cpp           # 5-slot NVS Wi-Fi manager, captive setup AP + QR code, NTP + HTTPS Date fallback time sync
    ├── holiday_ui.cpp          # Countdown rendering, Maldives/custom JPEG rendering, Waveshare pull-down menu & auto-hiding dock
    ├── f1.cpp                  # Formula 1 mode, 4-tab F1 Hub (Weekend, Drivers, Teams, Calendar), background Jolpi/Sportstimes sync
    ├── weather.cpp             # Open-Meteo geocoding, 16-day + 25-hour weather & marine sea/wave forecast, full-width forecast strip
    ├── iss.cpp                 # Live ISS orbital telemetry (wheretheiss.at) + 72-hour visible pass predictor
    ├── planets.cpp             # Solar System planet horizon positions, visibility windows, and lunar phase illumination
    ├── touch_backlight.cpp     # XPT2046 resistive calibration & auto-dimming backlight controller
    ├── audio.cpp               # Dual-target audio engine (LEDC PWM piezo on ESP32; ES8311 I2S synth on ESP32-S3)
    ├── nvs_config.cpp          # NVS Preferences load/save/migration across namespaces
    ├── ota_updater.cpp         # Boot-time GitHub cloud OTA check/prompt + manual/cloud flasher with chip-ID guard
    └── web_portal.cpp          # WebServer endpoints (/sysinfo, /screen.bmp, /tap, /save, /uploadbg, /checkota, /cloudota, /reboot, /update)
```

---

## Key Technical Subsystems

### 1. Waveshare 4.3C (`800x480`) & Headless ESP32-S3 Support
* **LovyanGFX RGB Framebuffer (`include/waveshare_43c_hal.h`):** Configures `lgfx::Panel_RGB` + `lgfx::Bus_RGB` with an `800x480x2` (`768 KB`) framebuffer allocated in **8 MB OPI PSRAM**.
* **Headless DevKitC-1 Safe Boot:** Probes I2C (`SDA=8, SCL=9`, `50 ms` timeout) once on boot for CH422G (`0x24`), GT911 (`0x5D`/`0x14`), and ES8311 (`0x18`). When running on a bare ESP32-S3-DevKitC-1 without peripherals attached, I2C and I2S calls are cleanly bypassed while `/screen.bmp` still streams the `800x480` PSRAM framebuffer to the browser.
* **Touchscreen Chrome (`src/holiday_ui.cpp`):**
  * **Top Pull-Down Panel:** Slide-down control center with **Brightness** slider, **Volume** slider, **Settings & QR**, and **Dim Screen**.
  * **Auto-Hiding 6-Icon Dock:** Bottom dock (`Holiday`, `ISS`, `Sky`, `Rain`, `Formula 1`, `Settings`) that tucks into a bottom pull bar after 5.5 seconds of inactivity.
  * **Factory-Calibrated Touch:** GT911 capacitive touch bypasses the AZ-Touch resistive calibration prompt on boot.

### 2. Web Portal & Remote Screen Mirror (`src/web_portal.cpp` & `include/otawebpage.h`)
* **mDNS Discovery:** Advertises `http://countdown-xxxx.local` (4-hex-digit MAC suffix).
* **Live Screen & Remote Touch:**
  * `GET /screen.bmp` streams a `DISP_W x DISP_H` 24-bit BMP (`320x240` on AZ-Touch, `800x480` on S3 using `ps_malloc`) in 32-row bursts.
  * `POST /tap?x=...&y=...` injects touch coordinates directly into the main UI loop for full remote control from a browser.
* **Dual-Resolution Background Pipeline:**
  * Selecting a photo or image URL in **Settings** encodes both a `320x240` (4:3) JPEG and an `800x480` (5:3) JPEG in the browser, uploads the target board's resolution to `/littlefs/bg.jpg`, and provides download links for both files to add to `backgrounds/`.
* **Telemetry & NVS Inspector (`GET /sysinfo`):**
  * Reports dual-core CPU load (`Core 0` / `Core 1`), loop Hz, internal DRAM heap, 8 MB OPI PSRAM usage, LittleFS usage, decoded NVS keys (including 4-byte `float` geocode blobs and `int16` touch keys), and provides **Reboot Device** (`POST /reboot`) and per-namespace NVS reset controls.

### 3. NVS Namespaces
| Namespace | Contents |
| :--- | :--- |
| `holiday` | `where`, `year`, `month`, `day`, `hour`, `minute`, `isl1h`, `bg`, `clkcol`, `f1_mode` |
| `location` | `home_city` |
| `display` | `weather_enabled`, `rain_as_percent`, `sound_enabled`, `auto_dim` |
| `touch` | `min_x`, `max_x`, `min_y`, `max_y`, `tl_x..bl_y` (AZ-Touch resistive calibration only) |
| `geocode` | `home_name`, `home_latitude`, `home_longitude`, `dest_name`, `dest_latitude`, `dest_longitude` (4-byte floats) |
| `wifi_networks` | `ssid_0..ssid_4`, `password_0..password_4` (up to 5 saved Wi-Fi networks) |

### 4. Dual-Board OTA & Chip-ID Protection (`src/ota_updater.cpp`)
* Every firmware upload inspects byte `0` (`0xE9` ESP image magic) and bytes `12-13` (`esp_chip_id_t`: `0x0000` for ESP32, `0x0009` for ESP32-S3) to reject cross-board binaries before erasing flash.
* On the 4 MB AZ-Touch (which has no PSRAM), cloud OTA resolves GitHub's `302` redirect in a scoped `HEAD` request and frees display sprites + `otaServer` before opening the firmware TLS stream.

---

## Build, Upload & Release Commands

```bat
:: Compile both AZ-Touch and Waveshare S3 OTA binaries
build.cmd

:: Flash AZ-Touch via USB (COM3) or Wi-Fi OTA
upload.cmd az com3
upload.cmd az ota

:: Flash Waveshare 4.3C / ESP32-S3 via USB or Wi-Fi OTA
upload.cmd ws com5
upload.cmd ws ota

:: Build both targets, stamp FW_VERSION, update firmware/, regenerate ai_context.txt, and push
publish.cmd
```

https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/ai_context.txt


## Waveshare 4.3B / 4.3C & Dual-Target UI Progress

* **Hardware & Flashing Baseline (Waveshare 4.3B / 4.3C / S3 Headless)**:
  * Tuned ST7262 `800x480` RGB panel timings (`12.5 MHz` PCLK, `16 / 8 / 16` sync porches, `pclk_idle_high = 1`) for rock-solid display sync without PSRAM contention or BIST fallback.
  * Updated `upload.cmd` to use `esptool v5.7.0` with `--before usb-reset --after watchdog-reset` for button-free `COM8` flashing alongside Wi-Fi OTA.
  * Added runtime I2C hardware detection (`4.3C`, `4.3B`, and `S3 Headless`) shown on the startup screen (`4.3B  v...`), automatically hiding the PWM brightness slider on the 4.3B's digital on/off backlight.
* **iPhone/macOS-Style Touch & Swipe UX (Waveshare `800x480`)**:
  * **60 fps Frosted Weather Ribbon**: Combined all 24 hourly + 16 daily forecast slots into a single PSRAM-cached horizontal ribbon (`delay(0); yield();` during active drag/inertia) with smooth momentum scrolling and no pagination pills.
  * **macOS-Style Translucent Dock & Control Center**: Added a contiguous frosted glass dock (`Holiday | Formula 1 | ISS | Sky | Rain | Settings`) with a swept red/white F1 emblem, active-mode border highlight, and explicit swipe-only triggers (swipe down from top for Control Center, swipe up from bottom for Dock) while keeping the `320x240` AZ-Touch build intact.
