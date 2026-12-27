# WCS Dance Master Sensors — Dancer's Guide: Partner Dashboard

> This guide covers the Partner Dashboard (`/`) — the view designed for a coach or dance partner watching from the side.  
> For the solo training view with level-gated feedback, see [dancer_guide_solo.md](dancer_guide_solo.md).  
> **Grounding metrics (SDR, SETTLE, ROLL, GND Score) are available exclusively in the Solo Dashboard** (`/solo`, ADV level). The Partner Dashboard does not include a Grounding Card.

---

## 1. Getting Started

1. Connect a second phone or tablet to the Master's Wi-Fi (`M5-Dance-Master`, password `12345678`; switch on the Master first, then the sensors) and open `http://192.168.4.1/` (root URL — no `/solo`) while the dancer uses the Solo Dashboard on their own device.
2. **Tap `START CAM`** to activate the camera overlay. Position the device so the dancer is in frame.
3. **Tap `ZERO`** once while the dancer is standing in a neutral stance. This tares the foot angle offsets and resets the hardware zero on the force scale simultaneously.
4. The dashboard updates in real time — no further setup needed.

> The Partner Dashboard runs from the same M5 controller as the Solo Dashboard. Both views receive the same live sensor data.

---

## 2. Screen Layout

```
┌──────────────────────────────────────────────────────────────┐
│  ← g  START CAM  FLIP CAM  FULL  FREEZE  ZERO  AUDIO  REC   │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│   CONNECTION FORCE  (−10.0 kg to +10.0 kg)                  │
│   ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━   │
│                                                              │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│   COMBINED ANALYSIS  (Roll-off quality · Jerk · Errors)      │
│   ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━   │
│   ■ Sound/Error Left   ■ Sound/Error Right   ■ Hand Jerk     │
├──────────────────────────────────────────────────────────────┤
│  STEP:  ⬅ BACK R  −7°   TOE-FIRST ✓                         │
│  PELVIS: 🌀 ACTIVE  STABLE  HIP LEADS  GROUNDED  ANCHORED  HIP SETTLE ✓ │
└──────────────────────────────────────────────────────────────┘
```

**Top-left number** (`114 g`, `−39 g`, `— g`): live connection force reading from the hand sensor. Green (positive) = push/compression, red (negative) = pull/tension, grey dash = sensor offline.

> 📷 **Screenshot placeholder — full dashboard overview**  
> *(Replace with: full-screen photo of the partner dashboard with all sensors active, camera overlay visible in background, status bar showing step + pelvis badges)*

---

## 3. Connection Force Graph (Top Graph)

Shows the force measured by the strain gauge held between the two dancers, scaled to ±10.0 kg. Because partner connection force in All-Star-level dancing peaks above 6 kg during compression (Whip catches, redirects), the graph range was widened from the original ±5 kg to prevent clipping.

| Line colour | Meaning |
| :--- | :--- |
| **Green** (above centre) | Leader pushing — compression in the connection |
| **Red** (below centre) | Leader pulling — tension in the connection |
| **Flat line at centre** | Neutral — no measurable connection force |

**What to watch for:**

- **Calm, low-amplitude line near zero** → light, responsive connection. Ideal.
- **Sustained red elevation** → leader holding tension throughout — check whether the follow has room to move freely.
- **Sharp spikes** → sudden force changes — jerky leading or abrupt stopping. Compare with the yellow Jerk line in the lower graph to confirm.
- **Alternating green/red** → leader is not holding a directional intention — oscillating between push and pull within the same phrase.

> 📷 **Screenshot placeholder — connection force graph: calm lead**  
> *(Replace with: screenshot showing a smooth, low-amplitude green line near centre — good connection quality)*

> 📷 **Screenshot placeholder — connection force graph: jerky lead**  
> *(Replace with: screenshot showing repeated red/green spikes — compare with yellow jerk peaks visible in the lower graph at the same timestamps)*

---

## 4. Combined Analysis Graph (Bottom Graph)

Three overlaid data streams in a single canvas:

### Cyan line — Left foot roll-off quality

A higher value means the foot rolled off smoothly with low impact. The line rises when the left foot steps with good technique and drops during heavy, flat impacts.

### Magenta line — Right foot roll-off quality

Same measure as cyan, for the right foot.

**Reading both lines together:**
- Both lines tracking similarly at mid-height → symmetric, consistent technique.
- One line consistently lower → that foot is impacting harder or rolling off less cleanly than the other.
- Both lines near zero → foot sensors offline or dancer standing still.

### Yellow line — Hand Jerk index

Combines how fast the connection force changes with how sharply the hand accelerates. Rises on sudden leading impulses, drops during smooth movement.

- **Yellow near zero** → smooth leading.
- **Yellow spikes** → abrupt force or acceleration changes in the hand connection.

### Vertical marker lines

| Colour | Meaning |
| :--- | :--- |
| **Cyan vertical bar** | Left foot error: heavy impact without roll-off |
| **Magenta vertical bar** | Right foot error: heavy impact without roll-off |
| **Red vertical bar** | Both feet error simultaneously |
| **Yellow dashed line** | Jerk peak detected by the firmware |

Error markers fire when a foot lands hard (sharp impact) without rolling through — a stomping pattern. Multiple markers in a row on the same side indicate a recurring technique issue on that foot.

> 📷 **Screenshot placeholder — combined analysis graph: asymmetric foot quality**  
> *(Replace with: screenshot where cyan line is clearly higher than magenta across a full phrase — weaker right foot visible)*

> 📷 **Screenshot placeholder — combined analysis graph: jerk + error correlation**  
> *(Replace with: screenshot showing a yellow spike and a magenta/red vertical error marker appearing together at the same timestamp)*

---

## 5. Step Badges (Status Bar)

Updates on each detected foot landing (same landing detector as the solo view; the badges appear about 100 ms after the landing). There is no level selection on the partner view. **Note:** a landing counts as hard above 100 g/s and as moderate above 55 g/s. The solo view allows more for toes-first and flat landings (hard above 140 g/s). The direction zone is wider than on the solo view: ±8° instead of ±6°.

| Element | Meaning |
| :--- | :--- |
| **➡ FWD L / R** | Forward step (foot angle +8° or more, or a step onto the ball after pushing off), left or right foot |
| **⬅ BACK L / R** | Backward step (foot angle below −8°), left or right foot |
| **— L / R** | Ambiguous zone (−8° to +7°) — direction not clear from the angle alone |
| **Foot angle** | Foot tilt just before landing (positive = toes up / heel first, negative = toes down / ball first) |
| **Strike badge** | Classification of the landing — see table below |
| **Delay badge** | Tempo-normalised weight transfer timing — see table below |
| **Frame badge** (`LINK`) | Whether a lead-force impulse actually moves the body — see below |

### Strike badge reference

| Badge | Zone | Jerk | Assessment |
| :--- | :--- | :--- | :--- |
| `HEEL STRIKE ✓` | HEEL (+8° or more) | ≤ 100 g/s | Correct heel-first contact |
| `HEEL SLAM ⚠` | HEEL (+8° or more) | > 100 g/s | Hard heel impact — too much landing force |
| `TOE-FIRST ✓` | TOE (below −8°) | ≤ 100 g/s | Correct toe-ball contact |
| `TOE JAM ⚠` | TOE (below −8°) | > 100 g/s | Hard toe impact — over-extended or forced contact |
| `SOFT ✓` | Ambiguous (−8° to +7°) | ≤ 55 g/s | Light, controlled landing — use camera to check direction |
| `MODERATE` | Ambiguous (−8° to +7°) | 55–100 g/s | Moderate impact in flat zone |
| `HARD IMPACT ⚠` | Ambiguous (−8° to +7°) | > 100 g/s | Hard flat-foot landing — stomping pattern |

> **No connection-force gate on these limits (for now):** Earlier versions raised the limit while the connection force was above ±2 kg, because force from the hands reaches the foot sensor as a jolt. With the higher 100 g/s limit this gate is switched off. It can come back if tests show false alarms while you lead or follow with a lot of force.

![Step row: ⬅ BACK L, −14°, TOE-FIRST ✓, DELAYED ✓](/Attachments/screenshots/partner_step_row.jpg)

### Delay badge reference

The delay badge measures how quickly weight was committed after foot contact, expressed as a fraction of the step interval — so it is **automatically scaled to the music tempo**. A slow song and a fast song will show the same badge for the same quality of movement.

Thresholds differ by direction because a backward (toe-first) landing naturally requires more settling time than a forward (heel-first) one.

| Badge | Forward step | Backward step | Assessment |
| :--- | :--- | :--- | :--- |
| `DELAYED ✓` ✅ | 12–38% of beat | 18–50% of beat | Characteristic WCS "hover" — weight arrives after the foot |
| `QUICK` ⚠️ | < 12% | < 18% | Weight committed immediately at impact — mechanical, not musical |
| `LATE` ⚠️ | > 38% | > 50% | Weight never fully arrived — floating or incomplete transfer |

> **Connection-force gate:** When the connection force exceeds ±1.5 kg (either direction) at the moment of the step, the delay badge is forced to `DELAYED ✓` regardless of the measured ratio. High connection force loads the foot sensor and distorts the weight-transfer signal in both directions, producing false `QUICK` and `LATE` readings that do not reflect the dancer's actual timing. The gate keys on force magnitude and is disabled below 1.5 kg, where the ratio is trustworthy.

> **Coaching tip:** `QUICK` on every anchor step is the most common finding at Newcomer/Intermediate level. The dancer steps back but immediately drops their weight, losing the stretch in the connection. Watch for `QUICK` in the status bar and cue: *"Step back and breathe before you land."*

![Anchor step with DELAYED ✓](/Attachments/screenshots/partner_step_row.jpg)

### Frame badge (`LINK`) — force-to-motion coupling

This badge uses **no extra sensor** — it compares the lead-force impulse (how fast the connection force changes) against how much the **pelvis actually accelerates** in response. It answers one question: *when force is applied through the connection, does the body move, or does the force get absorbed somewhere?*

| Badge | What it means |
| :--- | :--- |
| `— LINK` | No active lead impulse right now (connection quiet, or a sensor offline) |
| `TRANSMITTED ✓` | A force impulse was met with body movement — the connection carried through to the centre |
| `SOFT LINK ⚠` | A clear force impulse produced little body movement — the force was absorbed elastically instead of moving the dancer |

> **Important limitation — read this before coaching from it.** A `SOFT LINK` does **not** always mean a fault. In WCS, holding ground against the connection (a good counterbalance at the anchor) *also* shows up as "force applied, body doesn't move" — which is exactly right, not a collapse. This badge cannot tell a correct counterbalance apart from a genuine frame collapse; only an upper-body/torso sensor (chest posture under load) can. Treat `SOFT LINK` as a **flag to look at the pair**, not a verdict. Requires both the hand sensor and the pelvis sensor to be online.

> **Holding the frame — mental cues:** Keep the shoulder in its home position rather than letting it roll forward under load, and keep the upper back engaged, as if lightly holding a point between the shoulder blades. Move your centre and the connection as one unit — not the arm alone — and keep your axis. A frame held this way turns a lead impulse into `TRANSMITTED ✓`; when it gives, it should give as a *controlled release* with the centre still engaged — not a collapse into the arm.
>
> **Thresholds note:** Provisional starting points — calibrate against your own recordings.

## 5b. Pelvis Badges (Status Bar — appears when sensor is online)

All six pelvis metrics are shown simultaneously when the pelvis sensor is active — there is no level selector on the partner view.

For full descriptions of each badge see [dancer_guide_solo.md — Section 9](dancer_guide_solo.md#9-the-pelvis--torso-card-optional-sensors). The partner view has its own Hip Activation limits (rotation speed instead of degrees per stride) and also shows Hip-Foot Coupling and Hip Settle; for these the table below applies.

### Quick reference

| Badge | Green | Yellow | Red |
| :--- | :--- | :--- | :--- |
| **Hip Activation** | `🌀 ACTIVE` (≥45°/s) | `MODERATE` (25–45°/s) | `STIFF HIPS` (<25°/s) |
| **Lateral Stability** | `STABLE` | `SLIGHT SWAY` | `LATERAL SWAY` |
| **Hip-Foot Coupling** | `HIP LEADS` (>100 ms before foot) | `IN SYNC` (40–100 ms) | `HIP LAGS` (<40 ms) |
| **Vertical Bounce** | `GROUNDED` | `SLIGHT BOUNCE` | `BOUNCY` (≥0.038) |
| **Anchor Settle** | `ANCHORED (n)` (≥42) | `SETTLING (n)` (30–41) | `UNSTABLE (n)` (<30) |
| **Hip Settle** | `HIP SETTLE ✓` | `SLIGHT SETTLE` | `OVERSWING ⚠` / `NO HIP SETTLE` |

> **Connection-force gates on the partner view.** Three pelvis/step badges behave differently here than on the solo view, because connection force contaminates the raw signals:
> - **Lateral Stability:** `LATERAL SWAY` (red) is downgraded to `SLIGHT SWAY` (yellow) whenever connection force exceeds 1.5 kg. Redirecting the follow generates lateral pelvic acceleration that is structural, not a balance error.
> - **Vertical Bounce:** the `BOUNCY` threshold is 0.038 instead of 0.030 on the solo view. Bracing the core against partner force makes the hips register up-and-down movement even without any visible bounce.
> - **Hip Activation:** the `ACTIVE` threshold was lowered from 60°/s to 45°/s. The partner slot damps rotational velocity, so genuine active hips read slower than in solo dancing.

![Full status bar: step row and PELVIS row with all six badges](/Attachments/screenshots/partner_status_bar.jpg)

---

## 6. Audio Alerts

The partner dashboard plays synthesised tones when critical technique errors are detected — so the coach does not need to watch the screen while observing the dancer directly.

Tap **`🔇 Audio: OFF`** in the header to enable alerts. Tap again to mute.

| Event | Tone | Condition |
| :--- | :--- | :--- |
| **`HEEL SLAM ⚠`** | 500 Hz click (80 ms) | Hard heel impact in the HEEL zone (jerk > 100 g/s) |
| **`TOE JAM ⚠`** | 500 Hz click (80 ms) | Hard toe impact in the TOE zone (jerk > 100 g/s) |
| **`HARD IMPACT ⚠`** | 500 Hz click (80 ms) | Hard flat-foot landing in the ambiguous zone (jerk > 100 g/s) |
| **`LATERAL SWAY`** | 400 Hz sustained (250 ms) | Hips sway sideways past the threshold **and** connection force ≤ 1.5 kg — fires once on entry into error state |
| **`BOUNCY`** | 600 Hz double click | Up-and-down hip movement past the threshold — fires once on entry into error state |
| **`UNSTABLE` anchor** | 800 → 350 Hz descending sweep (300 ms) | Anchor settle score < 30 after each backward step |

> **Transition-based alerts:** `LATERAL SWAY` and `BOUNCY` fire only when the badge first enters the red state — not on every frame. The alert re-arms once the badge returns to yellow or green.

> **Warnings:** If a battery is at 20 % or less, a blinking bar at the bottom shows `⚡ LOW BATTERY` with the unit and its percentage. If a foot sensor drops out, the dashboard plays two falling tones (only with `🔊 Audio: ON`). If a foot sensor sends nothing for a second, an orange bar shows `⚠ NO DATA: LEFT FOOT` (or `RIGHT`) — the step badges then come from the other foot alone.

---

## 7. Buttons

| Button | Function |
| :--- | :--- |
| **START CAM** | Activates the camera overlay |
| **FLIP CAM** | Switches between front and rear camera (appears once the camera is on) |
| **FULL / EXIT** | Enters fullscreen; in fullscreen the button reads EXIT and leaves it again |
| **FREEZE** | Pauses both graphs for inspection — useful for discussing a moment after a run |
| **ZERO** | Tares foot angle offsets (resets the direction/angle baseline) AND triggers hardware tare on the force scale. Tap while the dancer stands in neutral stance. |
| **🔇 Audio: OFF / 🔊 Audio: ON** | Toggles synthesised audio alerts for technique errors — see [Section 6](#6-audio-alerts) |
| **REC START / STOP** | Records the full screen (graphs + camera overlay + audio) to a `.webm` file downloaded automatically on stop |

---

## 8. Coaching Use Cases

### Reading lead quality in real time

Watch the **Connection Force graph** while the pair is dancing. A good lead produces a calm line with brief, intentional peaks — tension rises when the leader initiates, returns to near-zero when the follow has taken over. Persistent elevation or repeated spikes indicate the leader is not releasing the follow between moves.

### Identifying the weaker foot

Compare the **cyan vs magenta lines** in the Combined Analysis graph across a full phrase. If one line tracks consistently lower, that foot is the one to drill. Use `FREEZE` after a run and compare peak heights visually.

![Partner dashboard after tapping FREEZE (button shows FROZEN)](/Attachments/screenshots/partner_freeze.jpg)

*The hand unit was not connected in this recording, so the connection force graph is empty.*

### Checking hip initiation

The **Hip-Foot Coupling** badge fires on each step. Consistent `HIP LAGS` means the dancer is walking with their legs, not their core — the single most common technical gap at Newcomer through Intermediate level.

### Anchor quality under pressure

After each anchor, the **Anchor Settle** badge shows a 0–100 score. A score below 42 consistently across a full song means the dancer's pelvis is still moving after the anchor step lands. Low scores late in a song (but not early) indicate fatigue-driven anchor collapse.

> **Partner context:** The ANCHORED threshold on the partner view (≥42) is lower than on the solo view (≥50). Sustained connection tension keeps the pelvis under slight residual load, so a true "zero-motion" anchor is physically impossible while the connection is live — the lower bar reflects this.

### Using FREEZE for discussion

Stop the music, tap **FREEZE** immediately after a notable moment. The graphs hold the last 10 seconds. Walk the dancer through what you see before releasing the freeze.
