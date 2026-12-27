# 🕺 WCS Movement and Connection Analysis System

A real-time wireless sensor network and video-overlay feedback system built for **West Coast Swing (WCS)** dancers and coaches. Sensors stream live biomechanical data to a web dashboard that overlays directly on the phone camera — giving instant physical telemetry while you dance.

**Two complementary views for every situation:**
- 🧍 **[Solo Training](Documentation_english/dancer_guide_solo.md)** — detailed step-by-step badge feedback for drills and self-coaching. Open at `/solo` on the dancer's own phone.
- 🤝 **[Partner / Coaching](Documentation_english/dancer_guide_partner.md)** — connection-force graph and combined foot + pelvis analysis. Open at `/` on a second device while the dancer trains.

> ⚡ **First time on the floor?** The **[Solo Quickstart](Documentation_english/quickstart_solo.md)** gets you dancing in 60 seconds — no manual required.
> 🇩🇪 **Deutsche Dokumentation:** [Documentation_german/README.md](Documentation_german/README.md)



---

## What It Measures

| Sensor | Measures |
| :--- | :--- |
| **Left & Right Foot** | Foot roll-off quality (gyro angular rate), heel/toe strike angle, impact force (Z-axis g-force), push-off power |
| **Hand / Scale Unit** | Push and pull in the connection, in grams (shown up to ±10 kg; strain gauge + HX711), connection jerk index |
| **Pelvis Sensor** *(optional)* | Hip activation (yaw), side-to-side sway, vertical bounce, pelvic tilt (solo view), settling after the anchor (Anchor Settle; on the partner view also Hip Settle and hip–foot coupling timing) |
| **Thorax Sensor** *(optional)* | Upper-body poise: torso pitch (upright vs. slouch), lateral tilt, top-line quiet, and torso–pelvis stack (when the pelvis sensor is also worn) |

Alerts fire immediately as audio beeps and coloured badge overlays — faster than you can read a graph.

---

## Two Dashboards

### Main Dashboard — Connection & Footwork Overview
Real-time canvas graphs for both feet and the hand sensor. Designed for coaches observing from the side. Open in any browser at the Master's IP address root (`/`).

<p align="center">
  <kbd><img src="Attachments/screenshots/partner_dashboard.jpg" width="600"></kbd>
</p>

<p align="center"><i>Recorded session without the hand unit, so the connection force graph is empty.</i></p>

### Solo Training Dashboard — Foot Articulation Deep-Dive
Detailed step-by-step badge feedback for solo drills. Designed for the dancer to glance at between steps. Open at `/solo`.

Three training levels hide or reveal cards depending on what is relevant:

| Level | What is shown | Who it is for |
| :--- | :--- | :--- |
| `👤 BEG` | Heel/toe badge (+ Hip Activation with the pelvis sensor) | Learning basic foot contact |
| `🏃 INT` | + Impact jerk bar, Push-Off, Delay and roll-through badge, Double Stance card, more pelvis rows | Technique refinement |
| `⭐ ADV` | All cards — + Symmetry card, Grounding Card, Anchor Settle | Detailed analysis |

<p align="center">
  <kbd><img src="Attachments/screenshots/solo_dashboard_adv.jpg" width="600"></kbd>
</p>

When the optional **Pelvis Sensor** is attached, both dashboards add hip metrics: hip activation, lateral stability, vertical bounce and Anchor Settle (the partner view also hip–foot coupling and Hip Settle, the solo view also pelvic tilt). The optional **Thorax Sensor** adds upper-body poise metrics to the solo view.

---

## Documentation

| Document | Audience | Contents |
| :--- | :--- | :--- |
| [**Solo Quickstart**](Documentation_english/quickstart_solo.md) | Beginners | The fastest possible start — setup in 60 seconds, one card to watch, how to fix the common mistakes. Read this first if you just want to dance. |
| [**Dancer's Guide — Solo**](Documentation_english/dancer_guide_solo.md) | Dancers | How to use the Solo Dashboard: setup, level selector, all badge cards, training progressions, common problems. Start here if you want to train — no technical knowledge required. |
| [**Dancer's Guide — Partner**](Documentation_english/dancer_guide_partner.md) | Coaches / Partners | How to use the Partner Dashboard: connection force graph, combined analysis graph, pelvis badges, coaching use cases. Open on a second device while the dancer uses the solo view. |
| [**Solo Dashboard — Technical Reference**](Documentation_english/solo_explanations.md) | Coaches / Developers | Architecture, sensor math, complementary filter, step detection algorithm, all metric formulas, threshold tables, firmware notes. |
| [**Connection Dashboard — Technical Reference**](Documentation_english/explanations.md) | Developers / Nerds | Connection force, jerk formula, foot roll-off quality, threshold derivations, visualization architecture. |
| [**Parts List**](Documentation_english/parts.md) | Builders | Bill of materials, wiring, and sourcing notes for building the hardware. |

---

## Quick Start

### First-time setup
1. **Flash the firmware** — see [Firmware Flashing](#firmware-flashing) below.
2. Create `secrets.h` with your Wi-Fi credentials (optional — without it the Master runs as a standalone access point).

### Every session
1. **Power on the Master Unit** first — it locks the Wi-Fi channel.
2. **Power on the Foot Sensors** (and Hand Unit, Pelvis and Thorax Sensors if using) and clip the foot sensors onto the shoe laces: blue screen left, red screen right, display up, button toward the toes. They scan channels 1–13 and auto-pair with the Master. A sensor that loses the Master (or was switched on first) searches again every 10 s.
3. **Connect your phone or tablet** to the Master's Wi-Fi network (`M5-Dance-Master` / `12345678`, or your home Wi-Fi if configured).
4. **Open the dashboard** in your browser:
   - Main dashboard: `http://<IP>/`
   - Solo dashboard: `http://<IP>/solo`
5. **Tap `📷 CAM`** to show your live camera behind the data cards.
6. **Tap `📐 ZERO`** while standing naturally in your dance stance to calibrate the foot angle baseline.
7. **Tap `🔊 Biofeedback: OFF`** to enable audio alerts.



> The IP address is shown on the Master's display on startup. In AP-only mode it is always `192.168.4.1`.

---

## System Architecture

```text
                   +-------------------------+
                   |   Foot Sensor (Left)    |
                   | ID: 1 | M5Stack + IMU   |
                   +------------+------------+
                                |
                                | ESP-NOW unicast (protocol v2) / Channel Auto-Sync
                                v
+------------------------+  +---+--------------------+  +-------------------------+
|   Hand / Scale Unit    |->|   Central Master Unit  |<-|   Foot Sensor (Right)   |
| ID: 3 | HX711 + IMU   |  |    M5Stack Master      |  | ID: 2 | M5Stack + IMU   |
+------------------------+  +----------+-------------+  +-------------------------+
 +-------------------------+           |
 | Pelvis / Thorax (opt.)  |..........>| (ESP-NOW, same channel)
 | ID: 4 / 5 | M5Stack IMU |           |
 +-------------------------+           | Wi-Fi AP/STA + async web server (port 80)
                                       v
                           +-----------+-------------+
                           |   Web Dashboard (HTML5) |
                           |  /      Main dashboard  |
                           |  /solo  Solo dashboard  |
                           |  /ws    100 Hz frames   |
                           |  /data  JSON snapshot   |
                           |  /*.js   page scripts   |
                           +-------------------------+
```

### Data flow
- Foot, Pelvis and Thorax sensors sample their IMU at a fixed **100 Hz** and send 2 samples per **ESP-NOW** packet (50 packets/s) directly to the Master (unicast: the radio acknowledges and retries each packet itself). The Hand Unit sends whenever force or acceleration changes, at least every 500 ms — at most 10 times per second, because the HX711 load-cell amplifier delivers 10 values per second. The radio protocol is defined once in [`shared/wcs_protocol.h`](shared/wcs_protocol.h).
- Each packet carries a sequence number; the Master reports received and lost packets per sensor (`rxL`… / `lsL`… in the JSON).
- Master receives packets, stamps every sample with the time it was taken, and lines all sensors up on a common 10 ms grid (**100 Hz frames**, built 40 ms after their time so late packets still make it in). Every 20 ms it pushes a JSON snapshot over a WebSocket (`/ws`) to each open dashboard; the snapshot carries all frames since the previous push (`f0`, `f`), so every sample reaches the dashboard. `/data` returns the newest values on request.
- The Master raises the hand-jerk alarm (`jerk`) per unit of time: force change rate / 6000 g/s + acceleration change rate / 8 g/s > 1. The time between two hand packets comes from the Hand Unit's own clock, so the alarm no longer depends on how often the unit sends (details: [explanations.md](Documentation_english/explanations.md) §4).
- The dashboard runs one DSP step per frame (every 10 ms of sensor time) and renders badges, graphs, and camera overlay in the browser.

---

## Hardware Requirements

| Unit | Hardware |
| :--- | :--- |
| Master | M5StickS3 |
| Foot Sensors (×2) | M5StickS3 (internal 6-axis IMU) |
| Hand / Scale Unit | M5StickC PLUS2 + HX711 load cell amplifier + strain-gauge load cell (GPIO 33 DOUT / GPIO 32 SCK) |
| Pelvis Sensor *(optional)* | M5StickS3 (internal 6-axis IMU) — worn on a belt at the sacrum |
| Thorax Sensor *(optional)* | M5StickS3 (internal 6-axis IMU) — worn high on the upper back (C7–T1, base of the neck) |

Full bill of materials and wiring: [parts.md](Documentation_english/parts.md)

### Battery & display
- **The foot, pelvis and thorax sensor displays go dark 30 s after power-on** (backlight off, display controller asleep) to save battery. Press the **front button (A)** to show channel and battery for another 30 s. On every unit, **holding the side button (B)** powers it off.
- **Battery %** (on the sensor displays, the Master display and in the dashboards) is a smoothed estimate from the battery voltage: read once per second and averaged over about a minute. While discharging it only goes down; it jumps up only when a charger is connected. Right after power-on it settles within about 10 s.
- Sensors and Master switch off the 5 V output of the Grove/Hat port (nothing is attached there). The Hand Unit keeps it on — it powers the load cell.

---

## Software Requirements

Each unit is a **PlatformIO** project; PlatformIO installs these libraries from its `platformio.ini`. The Master needs PlatformIO — its build also packs the dashboard files (see below).

- `M5Unified`
- `WiFi.h` / `esp_wifi.h`
- `esp_now.h`
- `ESP32Async/ESPAsyncWebServer` + `ESP32Async/AsyncTCP` (master; PlatformIO installs them from `platformio.ini`)
- `HX711.h`

---

## Firmware Flashing

Each unit is its own PlatformIO project. The sensor firmwares and the Master share the radio protocol and the sensor code in [`shared/`](shared/) (included via `build_flags = -I$PROJECT_DIR/../shared`). **Flash the Master and all sensors from the same version** — a sensor with older firmware (protocol v1) is ignored by a v2 Master, and vice versa.

1. **Master Unit**
   - Optionally create `M5ControllerServer/src/secrets.h` with your Wi-Fi credentials:
     ```cpp
     #define STAMMI_SSID "YourNetworkName"
     #define STAMMI_PASS "YourPassword"
     ```
   - Without `secrets.h` the Master runs as a standalone access point (`192.168.4.1`).
   - Flash `M5ControllerServer/`.
   - The dashboards are plain web files in [`M5ControllerServer/web/`](M5ControllerServer/web/): `index.html` + `index.js` (partner, `/`), `solo.html` + `solo.js` (`/solo`) and `common.js` (code both pages share: camera, fullscreen, data stream, frame timing). On every build, `embed_web.py` gzips them into `src/web_assets.h` (generated, not in git); the Master serves them compressed (≈ 60 KB instead of ≈ 240 KB). **After changing a dashboard, build and flash the Master again.**

2. **Foot Sensors**
   - Flash `M5Left/` — sensor ID 1 (Left foot, physically mounted with aY axis inverted; the dashboards correct it).
   - Flash `M5Right/` — sensor ID 2 (Right foot, standard mounting).

3. **Hand / Scale Unit**
   - Flash `ConnectionForceMeasurement/` — sensor ID 3.
   - Default scale factor: `129.1f` — calibrate against a known weight if needed.

4. **Pelvis Sensor** *(optional)*
   - Flash `M5Pelvic/` — sensor ID 4.
   - Mount on a belt at the sacrum with the display facing outward.

5. **Thorax Sensor** *(optional)*
   - Flash `M5Thorax/` — sensor ID 5.
   - Mount high on the upper back (C7–T1, base of the neck) against a tight layer, display facing outward, top edge up — the same orientation as the pelvis sensor.

---

## Open Items

- Improve the physical grip/handle on the hand scale unit.

Suggestions and ideas welcome.

<!-- -->

