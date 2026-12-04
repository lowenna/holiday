<h1>ESP32 Holiday Countdown &amp; Smart Desk Display</h1>

<p>A feature-rich, touch-enabled holiday countdown timer, live weather/marine monitor, orbital ISS tracker, and astronomical display built for the <b>ESP32 AZ-Delivery DevKit V4</b> and <b>2.8" AZ-Touch MOD</b> wall/desk enclosure.</p>

<hr>

<h2>Overview &amp; Features</h2>

<ul>
  <li><b>Precision Holiday Countdown:</b> Displays a 7-segment LED-style countdown (<code>DD.HH:MM:SS</code>) over a tropical Maldives backdrop, with tap-to-cycle modes for <b>Countdown</b>, <b>Resort Local Time</b>, and <b>UK Local Time (GMT/BST)</b>. Automatically switches to a celebratory <b>"Day N"</b> mode upon arrival.</li>
  <li><b>Live Destination Weather &amp; Marine Forecast:</b> Powered by <b>Open-Meteo</b> (no API key required). Shows current temperature and conditions in the top bar, an interactive 8-slot forecast bar cycling through <b>24-hour hourly</b> and <b>16-day daily</b> forecasts (rainfall in <code>mm</code> or <code>%</code>), and a two-page detail popup featuring feels-like temperature, humidity, wind direction, max UV, sunrise/sunset, daylight duration, sea surface temperature, and wave height.</li>
  <li><b>Live ISS Orbital Tracker:</b> Fetches real-time telemetry (<code>NORAD 25544</code>) from <code>api.wheretheiss.at</code> on a dedicated background task, plots the station's ground track and breadcrumb trail on a vector world map, calculates live azimuth/elevation from either your Home City or Holiday Destination, alerts when visible overhead, and predicts the next naked-eye visible pass over a 72-hour window.</li>
  <li><b>Planets &amp; Moon Viewer:</b> Built-in astronomical view accessible from the on-device menu and web dashboard.</li>
  <li><b>Interactive Hermit Crab Screensaver &amp; Auto-Dimmer:</b> Smooth PWM backlight fading (5 kHz flicker-free) into a clock-only dim mode, plus an animated 8-bit beach screensaver featuring a walking, hiding, and peeking hermit crab under a drifting night sky.</li>
  <li><b>Birthday Celebrations:</b> Configurable birthday reminder with a festive cake-and-balloons popup, top-bar banner, and synthesized piezo melody.</li>
  <li><b>5-Slot Wi-Fi Roaming &amp; Captive Portal:</b> Remembers up to 5 Wi-Fi networks (<code>WiFiMulti</code>) with automatic fallback to a <code>WiFiManager</code> setup hotspot complete with an on-screen QR code. Includes an HTTPS <code>Date</code>-header time sync fallback when UDP NTP is blocked by hotel or resort firewalls.</li>
  <li><b>Web Control Panel, Live Screen Mirror &amp; Cloud OTA:</b>
    <ul>
      <li>Hosted locally at <code>http://holiday-xxxx.local</code> (mDNS) or the device's IP address.</li>
      <li>Configure destination, departure date/time, home city, birthday, and display options.</li>
      <li><b>Live Screen Tab:</b> Streams a 1:1 (<code>320&times;240</code>) live capture directly from the ILI9341 display GRAM with manual or 5-second auto-refresh.</li>
      <li><b>Device Info Tab:</b> Live dual-core CPU load sparklines, heap memory diagnostics, NVS flash key inspector, and Wi-Fi signal telemetry.</li>
      <li><b>Over-The-Air (OTA) Updates:</b> Automatic GitHub release checks at boot (<code>firmware/version.json</code>) and one-click cloud or manual <code>.bin</code> firmware flashing.</li>
    </ul>
  </li>
</ul>
<hr>

<h2>Hardware &amp; Pinout</h2>

<ul>
  <li><b>Microcontroller:</b> AZ-Delivery ESP32 DevKit V4</li>
  <li><b>Display &amp; Enclosure:</b> AZ-Touch MOD (2.8" 320&times;240 ILI9341 TFT + XPT2046 Resistive Touch + Piezo Buzzer)</li>
</ul>

<table>
  <thead>
    <tr>
      <th>Function</th>
      <th>GPIO</th>
      <th>Notes</th>
    </tr>
  </thead>
  <tbody>
    <tr><td>TFT MISO</td><td><code>19</code></td><td>Shared VSPI bus (used for screen capture readback)</td></tr>
    <tr><td>TFT MOSI</td><td><code>23</code></td><td>Shared VSPI bus</td></tr>
    <tr><td>TFT SCLK</td><td><code>18</code></td><td>Shared VSPI bus</td></tr>
    <tr><td>TFT CS</td><td><code>5</code></td><td>ILI9341 Chip Select</td></tr>
    <tr><td>TFT DC</td><td><code>4</code></td><td>Data / Command</td></tr>
    <tr><td>TFT RST</td><td><code>22</code></td><td>Hardware Reset</td></tr>
    <tr><td>TFT Backlight</td><td><code>15</code></td><td>Active-LOW PWM (Channel 6, 5 kHz)</td></tr>
    <tr><td>Touch CS</td><td><code>14</code></td><td>XPT2046 Chip Select</td></tr>
    <tr><td>Touch IRQ</td><td><code>27</code></td><td>PENIRQ (polled directly over SPI)</td></tr>
    <tr><td>Piezo Buzzer</td><td><code>21</code></td><td>Tone &amp; LCARS UI audio feedback</td></tr>
  </tbody>
</table>

<h3>Enclosure &amp; Setup Notes</h3>

<ol>
  <li>Seat the <b>ESP32 DevKit V4</b> onto the AZ-Touch MOD PCB headers (ensure USB port orientation matches the enclosure cutout).</li>
  <li>On first boot, connect to the <code>holiday-xxxx</code> Wi-Fi hotspot (or scan the on-screen QR code) to enter your local Wi-Fi credentials.</li>
  <li>Touch and hold the screen during startup&mdash;or tap the top-right gear icon at any time&mdash;to open the on-device Status &amp; Settings menu.</li>
</ol>
<hr>

<h2>Building &amp; Publishing Firmware</h2>

<p>This project uses <b>PlatformIO</b> (<code>platformio.ini</code>):</p>

<ol>
  <li>Open the project folder in VS Code with the PlatformIO extension installed.</li>
  <li>Build and upload via USB (<code>pio run -t upload</code>), or build to automatically generate version-stamped OTA artifacts via <code>scripts/publish_firmware.py</code>:
    <ul>
      <li>Updates <code>include/fw_version.h</code> with a timestamp (<code>YYYY.MM.DD.HHMM</code>).</li>
      <li>Copies the compiled binary to <code>firmware/firmware.bin</code> and updates <code>firmware/version.json</code>.</li>
    </ul>
  </li>
  <li>Run <code>publish.cmd</code> to commit and push the release to GitHub so devices can update wirelessly over Wi-Fi.</li>
</ol>

<hr>

<h2>Acknowledgements &amp; Credits</h2>

<ul>
  <li><b>Development &amp; AI Collaboration:</b> The project began as a simple, limited holiday countdown timer written by the repository author. The vast majority of the current codebase&mdash;including the weather/marine integration, ISS orbital tracker, hermit crab screensaver, web dashboard, live screen mirror, multi-Wi-Fi roaming, and cloud OTA updater&mdash;was written in collaboration with <b>Google AI</b>.</li>
  <li><b>LCARS Audio Aesthetic:</b> UI sound effects and piezo chirp sequences (<code>audio.h</code> / <code>audio.cpp</code>) are inspired by the <i>Star Trek: The Next Generation</i> LCARS computer interface.</li>
  <li><b>Data Providers &amp; Libraries:</b>
    <ul>
      <li><a href="https://open-meteo.com">Open-Meteo</a> for geocoding, weather forecasts, and marine telemetry.</li>
      <li><a href="https://wheretheiss.at">Where The ISS At?</a> for live satellite coordinates.</li>
      <li><a href="https://github.com">TFT_eSPI</a> &amp; <a href="https://github.com">TJpg_Decoder</a> by Bodmer.</li>
      <li><a href="https://github.com">XPT2046_Touchscreen</a> by Paul Stoffregen.</li>
      <li><a href="https://github.com">WiFiManager</a> by tzapu.</li>
      <li><a href="https://github.com">QRCode</a> by Richard Moore.</li>
    </ul>
  </li>
</ul>
