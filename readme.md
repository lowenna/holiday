\# ESP32 Holiday Countdown \& Smart Desk Display



A feature-rich, touch-enabled holiday countdown timer, live weather/marine monitor, orbital ISS tracker, and astronomical display built for the \*\*ESP32 AZ-Delivery DevKit V4\*\* and \*\*2.8" AZ-Touch MOD\*\* wall/desk enclosure.



\---



\## Overview \& Features



\* \*\*Precision Holiday Countdown:\*\* Displays a 7-segment LED-style countdown (`DD.HH:MM:SS`) over a tropical Maldives backdrop, with tap-to-cycle modes for \*\*Countdown\*\*, \*\*Resort Local Time\*\*, and \*\*UK Local Time (GMT/BST)\*\*. Automatically switches to a celebratory \*\*"Day N"\*\* mode upon arrival.

\* \*\*Live Destination Weather \& Marine Forecast:\*\* Powered by \*\*Open-Meteo\*\* (no API key required). Shows current temperature and conditions in the top bar, an interactive 8-slot forecast bar cycling through \*\*24-hour hourly\*\* and \*\*16-day daily\*\* forecasts (rainfall in `mm` or `%`), and a two-page detail popup featuring feels-like temperature, humidity, wind direction, max UV, sunrise/sunset, daylight duration, sea surface temperature, and wave height.

\* \*\*Live ISS Orbital Tracker:\*\* Fetches real-time telemetry (`NORAD 25544`) from `api.wheretheiss.at` on a dedicated background task, plots the station's ground track and breadcrumb trail on a vector world map, calculates live azimuth/elevation from either your Home City or Holiday Destination, alerts when visible overhead, and predicts the next naked-eye visible pass over a 72-hour window.

\* \*\*Planets \& Moon Viewer:\*\* Built-in astronomical view accessible from the on-device menu and web dashboard.

\* \*\*Interactive Hermit Crab Screensaver \& Auto-Dimmer:\*\* Smooth PWM backlight fading (5 kHz flicker-free) into a clock-only dim mode, plus an animated 8-bit beach screensaver featuring a walking, hiding, and peeking hermit crab under a drifting night sky.

\* \*\*Birthday Celebrations:\*\* Configurable birthday reminder with a festive cake-and-balloons popup, top-bar banner, and synthesized piezo melody.

\* \*\*5-Slot Wi-Fi Roaming \& Captive Portal:\*\* Remembers up to 5 Wi-Fi networks (`WiFiMulti`) with automatic fallback to a `WiFiManager` setup hotspot complete with an on-screen QR code. Includes an HTTPS `Date`-header time sync fallback when UDP NTP is blocked by hotel or resort firewalls.

\* \*\*Web Control Panel, Live Screen Mirror \& Cloud OTA:\*\*

&#x20; \* Hosted locally at `http://holiday-xxxx.local` (mDNS) or the device's IP address.

&#x20; \* Configure destination, departure date/time, home city, birthday, and display options.

&#x20; \* \*\*Live Screen Tab:\*\* Streams a 1:1 (`320×240`) live capture directly from the ILI9341 display GRAM with manual or 5-second auto-refresh.

&#x20; \* \*\*Device Info Tab:\*\* Live dual-core CPU load sparklines, heap memory diagnostics, NVS flash key inspector, and Wi-Fi signal telemetry.

&#x20; \* \*\*Over-The-Air (OTA) Updates:\*\* Automatic GitHub release checks at boot (`firmware/version.json`) and one-click cloud or manual `.bin` firmware flashing.

\---



\## Hardware \& Pinout



\* \*\*Microcontroller:\*\* AZ-Delivery ESP32 DevKit V4

\* \*\*Display \& Enclosure:\*\* AZ-Touch MOD (2.8" 320×240 ILI9341 TFT + XPT2046 Resistive Touch + Piezo Buzzer)



| Function | GPIO | Notes |

| :--- | :--- | :--- |

| TFT MISO | `19` | Shared VSPI bus (used for screen capture readback) |

| TFT MOSI | `23` | Shared VSPI bus |

| TFT SCLK | `18` | Shared VSPI bus |

| TFT CS | `5` | ILI9341 Chip Select |

| TFT DC | `4` | Data / Command |

| TFT RST | `22` | Hardware Reset |

| TFT Backlight | `15` | Active-LOW PWM (Channel 6, 5 kHz) |

| Touch CS | `14` | XPT2046 Chip Select |

| Touch IRQ | `27` | PENIRQ (polled directly over SPI) |

| Piezo Buzzer | `21` | Tone \& LCARS UI audio feedback |



\### Enclosure \& Setup Notes



1\. Seat the \*\*ESP32 DevKit V4\*\* onto the AZ-Touch MOD PCB headers (ensure USB port orientation matches the enclosure cutout).

2\. On first boot, connect to the `holiday-xxxx` Wi-Fi hotspot (or scan the on-screen QR code) to enter your local Wi-Fi credentials.

3\. Touch and hold the screen during startup—or tap the top-right gear icon at any time—to open the on-device Status \& Settings menu.

\---



\## Building \& Publishing Firmware



This project uses \*\*PlatformIO\*\* (`platformio.ini`):



1\. Open the project folder in VS Code with the PlatformIO extension installed.

2\. Build and upload via USB (`pio run -t upload`), or build to automatically generate version-stamped OTA artifacts via `scripts/publish\_firmware.py`:

&#x20;  \* Updates `include/fw\_version.h` with a timestamp (`YYYY.MM.DD.HHMM`).

&#x20;  \* Copies the compiled binary to `firmware/firmware.bin` and updates `firmware/version.json`.

3\. Run `publish.cmd` to commit and push the release to GitHub so devices can update wirelessly over Wi-Fi.



\---



\## Acknowledgements \& Credits



\* \*\*Development \& AI Collaboration:\*\* The project began as a simple, limited holiday countdown timer written by the repository author. The vast majority of the current codebase—including the weather/marine integration, ISS orbital tracker, hermit crab screensaver, web dashboard, live screen mirror, multi-Wi-Fi roaming, and cloud OTA updater—was written in collaboration with \*\*Google AI\*\*.

\* \*\*LCARS Audio Aesthetic:\*\* UI sound effects and piezo chirp sequences (`audio.h` / `audio.cpp`) are inspired by the \*Star Trek: The Next Generation\* LCARS computer interface.

\* \*\*Data Providers \& Libraries:\*\*

&#x20; \* \[Open-Meteo](https://open-meteo.com) for geocoding, weather forecasts, and marine telemetry.

&#x20; \* \[Where The ISS At?](https://wheretheiss.at) for live satellite coordinates.

&#x20; \* \[TFT\_eSPI](https://github.com) \& \[TJpg\_Decoder](https://github.com) by Bodmer.

&#x20; \* \[XPT2046\_Touchscreen](https://github.com) by Paul Stoffregen.

&#x20; \* \[WiFiManager](https://github.com) by tzapu.

&#x20; \* \[QRCode](https://github.com) by Richard Moore.



