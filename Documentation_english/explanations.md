# WCS Connection Dashboard — Technical Reference

This document covers the mathematical and biomechanical foundations of the **Connection Dashboard** (`/`) — connection force measurement, jerk/lead quality, and foot roll-off visualization in the partner graph.

> **Audience:** Developers and technically curious coaches. For the dancer-facing guide see [dancer_guide_partner.md](dancer_guide_partner.md).

> For system architecture, sensor fusion, ESP-NOW protocol, and the full step-detection pipeline see [Solo Dashboard — Technical Reference](solo_explanations.md).

---

## 1. Foot Roll-off Quality (Partner Graph)

The cyan (left) and magenta (right) lines in the combined analysis graph represent a continuous quality score derived from impact acceleration and rotational articulation:

$$\text{FootQuality} = \frac{\lvert \omega_\text{pitch} \rvert}{1.0 + \max(0,\  \lvert a_z \rvert - 1.0) \times 2.0}$$

> The denominator only penalises impacts above 1 g — foot-lifting (values below 1 g) does not degrade the quality score.

A **stomping error** (vertical cyan/magenta marker) fires when both conditions hold simultaneously:

`|accel_z| > ACCEL_MAX`  and  `|gyro_x| < GYRO_MIN`

For the full biomechanical derivation (Rocker Model, plantarflexion phases, empirical analysis) see [solo_explanations.md](solo_explanations.md).

---

## 2. Connection Force & Weight Distribution

*   **Measured value:** `weight` — push/pull force in grams (g) from the strain gauge held between the two dancers.
*   **Biomechanical meaning:** Represents the physical tension and compression transmitted through the connection frame between partners.
    *   **Positive values (> 0 g):** Compression (pushing / moving together).
    *   **Negative values (< 0 g):** Tension (pulling / stretching away).

---

## 3. Hand Jerk & Lead Smoothness

Jerk is the rate of change of acceleration — abrupt spikes correlate directly with harsh, unannounced redirections or yanks in the partner connection.

*   **Calculations:**
    1.  **Weight rate of change (force rate)** in g/s, from the smoothed hand force $W$ (in g):

        $$\text{forceRate} = \frac{\lvert W_{\text{current}} - W_{\text{previous}} \rvert}{\Delta t}$$

    2.  **Spatial acceleration rate (motion rate)** in g/s, with $\Delta a_x = a_{x,\text{current}} - a_{x,\text{previous}}$ (likewise $\Delta a_y$, $\Delta a_z$):

        $$\text{motionRate} = \frac{\sqrt{(\Delta a_x)^2 + (\Delta a_y)^2 + (\Delta a_z)^2}}{\Delta t}$$

    3.  **Normalised hand-jerk index** (0 to 1):

        $$\text{jerkIndex} = \min\left(1,\ 0.5 \cdot \frac{\text{forceRate}}{2000\ \text{g/s}} + 0.5 \cdot \frac{\text{motionRate}}{10\ \text{g/s}}\right)$$

        $\Delta t$ is the dashboard frame interval (10 ms); force and acceleration are smoothed before the difference is taken.

    > Both terms are converted to per-second rates *before* combining, so the units are coherent (the earlier `ΔW/50 + accelJerk×15` form mixed grams with g and is no longer used). Full scale is defined as 2000 g/s force rate and 10 g/s motion rate, each weighted equally.

*   **Biomechanical meaning:** High values indicate abrupt shocks, sudden yanks, or micro-stutters in the lead/follow frame rather than continuous, fluid momentum transfer.

---

## 4. Thresholds

| Parameter | Value | Origin / Rationale |
| :--- | :--- | :--- |
| **`GYRO_MIN`** | $80.0\ \text{deg/s}$ | Derived from empirical testing of clean dancing foot articulation; values below this threshold lack the necessary rolling motion. |
| **`ACCEL_MAX`** | $1.5\ g$ | Typical acceleration boundary separating cushioned steps from harsh impact shocks. |
| **Jerk alarm (`jerk` → `serverJerk`)** | $\dfrac{\text{forceRate}}{6000\ \text{g/s}} + \dfrac{\text{motionRate}}{8\ \text{g/s}} > 1$ | Computed by the Master for every hand packet with the rates from §3. $\Delta t$ is the time between two hand packets from the Hand Unit's own clock, limited to 10–100 ms (the HX711 delivers a new value every 100 ms). The alarm is held for the alert hold time and drives the vertical yellow marker; the browser does not re-derive it. The yellow graph line uses the normalised `jerkIndex` from §3. Earlier firmware compared the raw per-packet differences, so the alarm depended on how often the Hand Unit sent. |
| **Step-jerk (SLAM/JAM/HARD)** | $400$ internal (= $100\ \text{g/s}$ displayed); `MODERATE` above $220$ (= $55\ \text{g/s}$) | Same values as the solo dashboard. History: originally $88$ (= $22\ \text{g/s}$), later $136$ (= $34\ \text{g/s}$) with a connection-force gate. Aligned with solo in December 2026 (then $130\ \text{g/s}$), lowered to $100\ \text{g/s}$ the same month when the step jerk became the jerk of the whole acceleration vector around the landing — a first estimate, still to be checked with real slams. The force gate is off for now. See §7. |
| **Graph scaling** | $-10000\ \text{g}$ to $+10000\ \text{g}$ | Widened from ±5000 g after All-Star-level force peaks above 6 kg clipped against the old range. |

---

## 5. Visualization Architecture

The frontend receives a sensor snapshot every 20 ms from the master's WebSocket push (`/ws`, 50 Hz), each carrying the 100 Hz frames since the previous one (every sensor sample), runs one processing step per frame, and renders the results on HTML5 Canvas elements via `requestAnimationFrame`:

1.  **Connection Force Graph (`graph_kraft`):**
    *   Displays real-time weight curves across a 10-second sliding window.
    *   Dynamically shifts line colour between **Green** (compression / positive load) and **Red** (tension / negative load) based on zero-crossing logic.
2.  **Combined Analysis Graph (`graph_kombi`):**
    *   **Foot quality curves:** Left foot (Cyan), right foot (Magenta) — continuous score from the formula in §1. The curve spans the full canvas height: `Q = 0` renders at the bottom, `Q = 150` at the horizontal centre reference line, `Q = 300` at the top. The midline is therefore a useful threshold: curves in the upper half indicate above-average rolling quality; curves in the lower half indicate passive or impact-dominated movement.
    *   **Jerk tracking curve:** Yellow line — computed lead hardness/jerk profile, scaled to canvas coordinates.
    *   **Error markers:** Vertical full-height lines rendered whenever errors or jerk peaks breach thresholds:
        *   **Cyan / Blue:** Left foot impact/articulation error.
        *   **Magenta / Purple:** Right foot impact/articulation error.
        *   **Yellow / Orange:** Hand jerk / lead hardness spike.

> 📸 **[Screenshot: Combined Analysis graph showing cyan and magenta foot-quality lines with a yellow jerk curve and vertical error markers]**

---

## 6. Pelvis Metrics (Partner Dashboard)

When the pelvis sensor (`foot_id = 4`) is online, six badge metrics appear in the status bar. All six are always active — no level gating.

| Badge | Signal | Thresholds |
| :--- | :--- | :--- |
| **Hip Activation** | Peak `gYaw` over 500 ms, IIR-smoothed | ≥ 45°/s → ACTIVE ✅ \| 25–45°/s → MODERATE ⚠ \| < 25°/s → STIFF HIPS ❌ |
| **Lateral Stability** | Variance of lateral pelvic acceleration over 1 s | < 0.004 → STABLE ✅ \| 0.004–0.015 → SLIGHT SWAY ⚠ \| ≥ 0.015 → LATERAL SWAY ❌ (force-gated → SLIGHT SWAY when \|force\| > 1500 g) |
| **Hip-Foot Coupling** | Lead time: peak hip rotation → foot contact | > 100 ms → HIP LEADS ✅ \| 40–100 ms → IN SYNC ⚠ \| ≤ 40 ms (or hip after foot) → HIP LAGS ❌ |
| **Vertical Bounce** | Variance of vertical pelvic acceleration (gravity removed) over 1 s | < 0.006 → GROUNDED ✅ \| 0.006–0.038 → SLIGHT BOUNCE ⚠ \| ≥ 0.038 → BOUNCY ❌ |
| **Anchor Settle** | Weighted score (0–100) over a tempo-adaptive window after each backward step | ≥ 42 → ANCHORED ✅ \| 30–41 → SETTLING ⚠ (score shown) \| < 30 → UNSTABLE ❌ |
| **Hip Settle** | Peak lateral pelvic acceleration (`earlyLatPeak`) in first half of Anchor Settle window | `earlyLatPeak` > 0.30 g → OVERSWING ⚠ \| 0.10–0.30 g + late variance < 0.015 → HIP SETTLE ✓ ✅ \| 0.05–0.10 g → SLIGHT SETTLE ⚠ \| ≤ 0.05 g → NO HIP SETTLE ❌ |

![Partner status bar: step row and all six pelvis badges active](/Attachments/screenshots/partner_status_bar.jpg)

> **Hip Activation — tempo-adaptive thresholds:** The 45 °/s / 25 °/s values shown above are reference values at 500 ms/step. At runtime the thresholds scale with the current step interval: `scaleFactor = 500 / max(400, stepDurationMs)`. Effective thresholds: ACTIVE ≥ `round(45 × scaleFactor)` °/s, MODERATE ≥ `round(25 × scaleFactor)` °/s. At slow tempo (700 ms/step, scaleFactor ≈ 0.71): ACTIVE ≥ 32 °/s, MODERATE ≥ 18 °/s. At fast tempo (400 ms/step, scaleFactor = 1.25): ACTIVE ≥ 56 °/s, MODERATE ≥ 31 °/s. The ACTIVE base was lowered from 60 to 45 °/s for the partner context — the slot damps rotational velocity even when the hips are genuinely active.

### Anchor Settle — detail

**Sample window:** pelvis samples are collected from the first backward step until the evaluation deadline below.

**Evaluation deadline** (when the score is computed and the badge fires): `anchorSettleWindowMs = min(400, max(280, round(stepDurationMs × 0.55)))` after the last backward step. This tempo-adaptive deadline was tightened from the original fixed 700 ms: at 90 BPM (≈667 ms/beat) the old window closed a full beat later, evaluating stability while the dancer had already begun the next pattern — producing false `UNSTABLE` readings. The 0.55 factor closes the window ≈300 ms before Count 1.

Score composition:

$$\text{score} = \text{decelScore} \times 0.35 + \text{yawDampScore} \times 0.35 + \text{stabilScore} \times 0.30$$

* **decelScore** = `clamp((mean|aSag|_early − mean|aSag|_late + 0.05) / 0.25, 0, 1)` — sagittal deceleration: the pelvis brakes its forward/backward motion
* **yawDampScore** = `clamp((mean|gYaw|_early − mean|gYaw|_late) / 25, 0, 1)` — yaw damping: rotation stops after landing
* **stabilScore** = `max(0, 1 − var(|gYaw|_late) / 400)` — late-phase stability

"Early" and "late" are the two halves of the sample window. As on the solo page, one detected backward step is enough to start and evaluate the window — flat anchor steps are often not classed as backward, so requiring two would miss many anchors. The solo page differs in the score: it uses RMS ratios for decelScore and yawDampScore (see [solo_explanations.md](solo_explanations.md) §6), and its ANCHORED threshold is 50 instead of 42.

---

## 7. Connection-Force Gates (Partner Dashboard only)

The partner dashboard reads the live connection force (`currentW`, grams) at the moment each badge is evaluated and uses it to suppress force-induced false alarms. These gates do **not** exist on the solo dashboard, where there is no connection force. All were added after validating an All-Star-level partner video where >90 % of warning badges correlated with force peaks rather than genuine technique errors.

| Badge | Gate condition | Behaviour when gated |
| :--- | :--- | :--- |
| **Step jerk** (SLAM/JAM/HARD) | — (off for now) | No gate. The partner view uses one limit of 100 g/s (400 internal) for all landings; the solo view allows 140 g/s for toes-first and flat landings. The earlier gate (threshold ×1.8 above 2 kg, base 34 g/s) can come back if hardware tests show force-induced false alarms. |
| **Lateral Stability** | `\|currentW\| > 1500 g` | `LATERAL SWAY` (red) downgraded to `SLIGHT SWAY` (yellow) |
| **Delay** (QUICK/LATE) | `\|currentW\| > 1500 g` | Forced to `DELAYED ✓` regardless of the measured ratio |

**Why the gate keys on magnitude, not direction:** In validation, both `QUICK` and `LATE` false alarms correlated with high-magnitude connection force (predominantly large-magnitude readings on one side of zero), regardless of push/pull direction. High force loads the foot sensor and distorts the weight-transfer ramp in both directions unpredictably, so the delay gate keys on `|currentW|` (magnitude) rather than force sign.

**Not gated:** `OVERSWING` needs no force gate — in validation it produced zero false alarms even at force peaks above 6 kg; the `earlyLatPeak > 0.30 g` threshold is already robust. `BOUNCY` is not force-gated but its threshold is higher than on the solo view (0.038 instead of 0.030) to absorb the vertical-variance rise caused by core bracing against partner force.

---

## 8. Frame / Connection Coupling (`p-frameBadge`)

> **⚠ Provisional.** New metric; all thresholds below are calibration starting points, not yet WCS-validated.

Uses **no extra sensor** — it compares the lead-force impulse (rate of change of connection force) against the pelvis's horizontal motion response over a short window. Purpose: detect force that is applied through the connection but does **not** translate into body movement (elasticity loss / frame collapse).

**Signals (per frame, 100 Hz):**
- `forceRate = |ΔcurrentW| / dt` (g/s) — already computed for the jerk index (§3); mirrored into `lastForceRate`.
- `pHoriz = √(pAy² + pAx²)` (g) — pelvis horizontal (sagittal+lateral) acceleration magnitude; these axes read ≈ 0 at rest, so no gravity removal is needed.
- Rolling buffers `frRateBuf`, `pHorizBuf` — 30 frames (300 ms) each.

**Classification** (requires hand **and** pelvis online):

| Badge | Condition | Meaning |
| :--- | :--- | :--- |
| `— LINK` | `|currentW| < 1500 g` **or** `peak(frRateBuf) < 800 g/s` | No active lead impulse to evaluate |
| `TRANSMITTED ✓` | impulse active **and** `peak(pHorizBuf) ≥ 0.12 g` | Force met with body movement — carried through to the centre |
| `SOFT LINK ⚠` | impulse active **and** `peak(pHorizBuf) < 0.12 g` | Strong force impulse, little body movement — absorbed elastically |

**Known limitation (documented in code and dancer guide):** the metric cannot distinguish a *correct counterbalance* (holding ground against the connection — good) from a *frame collapse* (bad). Both present as "force applied, body static." Disambiguation requires an upper-body/torso sensor (thorax pitch under load), which the solo dashboard's poise metrics provide but the partner view does not yet consume. Treat `SOFT LINK` as a prompt to look at the pair, not a verdict.
