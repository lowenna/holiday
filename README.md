# Dual-Board ESP32 Holiday & Formula 1 Countdown (`lowenna/holiday`)

Multi-target PlatformIO firmware supporting both:
1. **AZ-Touch MOD (`az-delivery-devkit-v4`)**: ESP32-D0WDQ6, 4 MB Flash, `320x240` ILI9341 SPI TFT + XPT2046 resistive touch + PWM piezo audio.
2. **Waveshare ESP32-S3-Touch-LCD-4.3C / ESP32-S3-DevKitC-1 N16R8 (`waveshare-43c`)**: ESP32-S3-WROOM-1-N16R8 (16 MB Flash, 8 MB OPI PSRAM), `800x480` ST7262 RGB IPS + GT911 capacitive touch + CH422G I2C expander + ES8311 I2S DAC.

---

## Current Architecture & Recent Updates
* **Waveshare 4.3C (`800x480`) Clean Touchscreen UI (`#ifdef BOARD_WAVESHARE_43C`)**:
  * **Matching Top & Bottom Pull Bars**: Clean top-center grab bar opens the slide-down menu (**Holiday / Formula 1** mode toggle, **Brightness** slider, **Volume** slider, **Settings & QR**, **Dim Screen**, and **Lights Game**).
  * **macOS-Style Auto-Hiding Icon Dock**: 6-icon bottom dock (`Holiday`, `ISS`, `Sky`, `Rain`, `Formula 1`, `Settings`) that auto-hides into the bottom grab bar after 5.5 seconds of inactivity.
  * **Flowing Startup Screen**: Smooth ocean-wave startup animation in `src/boot_wifi.cpp`.
  * **Full-Screen `800x480` Scaling**: All screens (`Holiday`, `Formula 1` + 4-tab F1 Hub, `Weather` + `Rain` chart, `ISS Tracker`, `Planets & Moon`, and `Settings QR`) scale dynamically via `DISP_W` / `DISP_H` (`include/display_config.h`), with automatic `800x480` JPEG block upscaling for `320x240` images.
* **Headless ESP32-S3-DevKitC-1 N16R8 Safe Boot (`include/waveshare_43c_hal.h` & `src/audio.cpp`)**:
  * Probes I2C (`SDA=8, SCL=9`) once on boot for CH422G (`0x24`), GT911 (`0x5D`/`0x14`), and ES8311 (`0x18`), skipping I2C bus calls cleanly when running on a bare DevKitC-1 without an LCD attached.
* **Dynamic Web Portal & Remote Screen (`src/web_portal.cpp` & `include/otawebpage.h`)**:
  * Device mDNS hostname: `countdown-xxxx.local` (4-hex-digit MAC suffix).
  * `/screen.bmp` streams `DISP_W x DISP_H` (`800x480` on S3, `320x240` on AZ-Touch) in 32-row PSRAM bursts and accepts remote `/tap?x=...&y=...` clicks from the browser.
  * `/sysinfo` exposes full silicon, OPI PSRAM (`psramTotal` / `psramFree`), flash mode, coordinates, timezone, and weather sync telemetry.
* **AZ-Touch Calibration & Touch Zone Fixes (`src/touch_backlight.cpp` & `src/main.cpp`)**:
  * Fixed signed negative denominators for inverted XPT2046 axes in `getTouchPixel()` and restored the top-right Settings gear hitbox.

---

## Build, Upload & Release Scripts
* **`build.cmd`**: Compiles both `az-delivery-devkit-v4-ota` and `waveshare-43c-ota` without committing or pushing.
* **`upload.cmd`**:
  * `upload az com3` / `upload az ota` — flashes AZ-Touch via USB or Wi-Fi OTA (`http://countdown-3811.local/update`).
  * `upload ws comX` / `upload ws ota` — flashes Waveshare / ESP32-S3 via USB (`UART` port) or Wi-Fi OTA.
* **`publish.cmd`**: Builds both targets, stamps `FW_VERSION`, writes `firmware/firmware-aztouch.bin`, `firmware/firmware-waveshare-43c.bin`, and `firmware/version.json`, regenerates `ai_context.txt`, and commits/pushes to GitHub.

---

## AI Context Bundle (`ai_context.txt`)
* `bundle_ai.ps1` packs the repository headers, source files, and configuration into `ai_context.txt` (automatically regenerated on every `publish.cmd` run).
* Attach both `ai_context.txt` and `README.md` at the start of any new AI session for full project context.

https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/ai_context.txt