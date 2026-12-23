# Project Context & Handoff Prompt: ESP32 Holiday & Formula 1 Countdown Display

## 1. Full Codebase (Read This Single URL First)
Please fetch and read the complete project source bundle at this URL before answering:
https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/ai_context.txt

*(This file contains every active `.cpp`, `.h`, `.ini`, `.py`, and `.cmd` file in the repository, separated by `===== FILE: <path> =====` headers.)*

## 2. Project & Hardware Overview
- **Target Hardware**: AZ-Delivery ESP32 DevKit V4 with a **2.8" AZ-Touch MOD display** (`320x240` ILI9341 SPI TFT + XPT2046 resistive touchscreen), PWM audio buzzer (`GPIO 21`), and active-LOW PWM backlight (`GPIO 15`).
- **Two Primary Operating Modes**:
  1. **Holiday Countdown Mode**:
     - Full-screen `320x240` Maldives background image with zero-flicker `TFT_eSprite` overlays.
     - Top bar (`24px`): Wi-Fi signal bars, live destination weather (Open-Meteo + marine sea temp/wave height), `"Day N"` arrival counter, and Settings gear icon.
     - Main 7-segment LED clock (`drawCountdownLeft`): Toggles on tap between Countdown (`DAYS.HH:MM:SS`—hiding the bottom unit subtitle when `days >= 100` so 3-digit day counts never overlap), Destination Local Time, and UK Home Time (`Europe/London`).
     - Interactive weather forecast strip/popup, on-device Status screen (ISS live tracker, Planets & Moon phase/visibility, Wi-Fi setup, System Monitor), auto-dimming backlight, and dim clock-only night mode.
  2. **Formula 1 Mode**:
     - Procedural 3D `16x16` diagonal `2x2` twill carbon-fiber background (`fillCarbonFiberSlice`, zero PROGMEM/heap overhead) with translucent alpha-blended dark-glass UI cards.
     - Top bar: Wi-Fi signal bars, active local time (`HH:MM`—switches to Holiday local time when on holiday, UK home time otherwise), and Settings gear icon.
     - Vivid yellow-gold (`0xFEA0`) 7-segment LED countdown rendered directly over the carbon-fiber weave (`DD:HH:MM:SS` when `<100` days; full-size `DDD:HH:MM` without seconds when `>=100` days; `00:00:00:00` on completed rounds).
     - Middle Grand Prix info card: Title-case GP name (no `"FORMULA 1"` prefix), `City | R<round> | Day DD Mon YY`, and flicker-free `<` / `>` chevrons to browse across both completed `curYear` races and upcoming `curYear + 1` races (persisting the selected round when entering/exiting the F1 Hub).
     - Bottom 5-card strip: Shows upcoming weekend sessions (`FP1`, `FP2`/`SQ`, `FP3`/`SPRINT`, `QUALI`, `RACE`) with green highlight (`F1_SUCCESS`) for the next session, or **P1–P5 race result cards** (team color bar, driver code, points) for completed races. Tapping the strip opens the 4-tab **F1 Hub** (`Weekend`/`Results`, `Drivers`, `Teams`, `Calendar` with 5-row full-width pagination `<` / `Back` / `>`).

## 3. Strict Technical Constraints & Coding Rules
1. **ESP32 NVS Key Length Limit**: Every `Preferences` key name **MUST be 15 characters or fewer** (e.g., `dest_name`, `dest_latitude`, `dest_longitude`, `island_plus_one`). Active namespaces are strictly `"holiday"`, `"location"`, `"display"`, `"touch"`, `"geocode"`, and `"wifi_networks"` (legacy namespaces are auto-purged on boot).
2. **Thread Safety & TLS Heap Management (Dual-Core FreeRTOS)**: Network HTTP/HTTPS fetches run on **Core 0** background tasks; all TFT/SPI display drawing and touch handling run strictly on **Core 1** (`loopTask`, `SET_LOOP_TASK_STACK_SIZE(16384)`). Protect shared cross-core state with `portMUX_TYPE` critical sections, keep large arrays (`F1RaceCalendarItem[48]`, `F1RaceResultItem[24]`) off the task stack (heap-allocate temporary copies with `new`/`delete[]`), serialize TLS tasks so two SSL handshakes never overlap, and temporarily free `topTimeSprite`/`countdownFgSprite` (~46 KB) during initial calendar or race-result TLS fetches.
3. **Code Delivery Format**: Whenever providing code updates, always output **complete, self-contained, copy-pasteable functions** (split into smaller chunks one function at a time if large) rather than partial snippets with `...` placeholders.

## 4. Next Planned Feature
- Add **Holiday End / Return Date & Time (UK)** (`end_year`, `end_month`, `end_day`, `end_hour`, `end_minute` in `"holiday"` NVS and the web portal Settings tab) so the device knows when a holiday ends and automatically switches F1 session times, top-bar clock/weather, and banners back to Home (`UK`) mode.
- Ignore this part 4 for now, placeholder only.

In all case when replying with code changes, make sure you give whole functions, in chunks if necessary for clean copy/paste.

Once you have read `ai_context.txt`, please confirm what the files do and wait for my next instruction.
