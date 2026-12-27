# WCS Solo-Training Dashboard: Biomechanical & Technical Documentation

This document provides a comprehensive breakdown of the biomechanical metrics, sensor fusion algorithms, threshold configurations, state machine lockout logic, and acoustic biofeedback mechanisms implemented in the **WCS Solo-Training Dashboard** (`/solo`).

<p align="center">
<img src="../Attachments/screenshots/solo_portrait_adv.jpg" width="300">
</p>

---

## 1. System Architecture & High-Speed Acquisition

The Solo Training System operates as a high-frequency biomechanical feedback loop designed for West Coast Swing footwork analysis:

```text
 +--------------------------+           +--------------------------+
 |  Left Foot Sensor (ID 1) |           | Right Foot Sensor (ID 2) |
 |  M5Stick S3 @ 100 Hz     |           | M5Stick S3 @ 100 Hz      |
 |  On the laces, btn→toes  |           | On the laces, btn→toes   |
 +------------+-------------+           +------------+-------------+
              |                                      |
              +-----------------+  +-----------------+
                                |  |  ESP-NOW (2 samples / 20 ms)
                                v  v
 +------------------------+   +-+------------------------------+
 | Pelvis Sensor (opt.)   |-->|  Central Master Unit (Gateway) |
 | ID: 4 | M5Stick @ 100Hz|   |  M5Stick S3 Web Server         |
 +------------------------+   +----------------+---------------+
                                               |
                                               | WebSocket JSON push (`/ws`) @ 50 Hz, 100 Hz frames
                                               v
                              +--------------------------------+
                              | Web Browser Dashboard (`/solo`)|
                              | Transparent WebRTC Overlay     |
                              | Web Audio API Biofeedback      |
                              +--------------------------------+
```

* **Foot Nodes (IDs 1 & 2):** M5Stick S3 units equipped with 6-axis IMUs (BMI270 / MPU6886). Firmware samples on a fixed **100 Hz (10 ms) schedule** — the output data rate of the BMI270 accelerometer as M5Unified configures it — and sends 2 samples per ESP-NOW packet (protocol v2, `shared/wcs_protocol.h`). The master forwards every sample to the dashboard (100 Hz frames, see Central Master Unit) and checks every sample for the impact alert.
  **Mounting:** both feet the same way round — clipped onto the laces, display up, button toward the toes (no mirrored side). The firmware turns the IMU axes into a foot frame: `lG`/`rG` = pitch rate (+ = toes up), `lGr`/`rGr` = roll rate, `lAy`/`rAy` = acceleration toward the toes, `lA`/`rA` = acceleration out of the instep. Because the instep slopes, a sensor at rest is tilted by about 30–40°; `📐 ZERO` takes this tilt out (see §2B).
* **Pelvis Node (ID 4, optional):** Same hardware worn on a belt at the sacrum. Streams 3-axis accelerometer (`pA`, `pAy`, `pAx`) and yaw gyroscope (`pYaw`, `pG`) at 100 Hz. Enables hip activation, lateral stability, hip–foot coupling, vertical bounce, pelvic tilt, Anchor Settle, and Hip Settle analysis. When absent, the dashboard operates normally without pelvis cards.
* **Thorax Node (ID 5, optional):** Same hardware worn high on the upper back (C7–T1), mounted and axis-mapped identically to the pelvis node. Streams `tA`/`tAy`/`tAx` accelerometer and `tYaw`/`tG` gyro at 100 Hz. Enables the upper-body poise metrics (§7). **Provisional — not yet WCS-validated.** When absent, the torso rows are hidden.
* **Central Master Unit:** Aggregates ESP-NOW streams and delivers JSON data packets (`lG`, `lA`, `lAy`, `lGr`, `rG`, `rA`, `rAy`, `rGr`; optionally `pA`, `pAy`, `pAx`, `pYaw`, `pG`, `pOk`) to the browser: a snapshot every 20 ms over the `/ws` WebSocket, each stamped with the master clock (`ms`) and a counter (`seq`). Every sample is stamped with the time it was taken (sensor clock mapped onto the master clock) and all sensors are lined up on a common 10 ms grid: each snapshot carries the **100 Hz frames** since the previous one (`f0` = master time of the first frame, `f` = 20 values per frame). Frames are built 40 ms after their time so late packets still make it in; the counters `hdL`… (frames that had to hold the previous value) and `dpL`… (dropped samples) show how often that fails. The dashboard runs one processing step per frame. Its constants were tuned at the earlier 50 Hz step (20 ms) and are converted so they keep their behaviour in time (window lengths in ms, IIR weights per 20 ms, sample differences over 20 ms). The `/data` endpoint returns the newest values on request.
* **Web Dashboard (`/solo`):** Client-side JavaScript executes state machine filtering, direction mapping, pitch integration, stance timeline calculations, and Web Audio API feedback. Source: `M5ControllerServer/web/solo.html`; the code it shares with the partner page (camera, fullscreen, WebSocket stream, frame timing) is in `web/common.js` (`/common.js`). The build gzips both into the firmware and the Master serves them compressed.

![Solo dashboard at ADV level with all four sensors streaming](/Attachments/screenshots/solo_dashboard_adv.jpg)

*ADV level, landscape, camera off: the empty space top left is where the camera image appears.*

---

## 2. Mathematical & Biomechanical Definitions

### A. Kinematic Roll-off Phases (Rocker Model)
West Coast Swing foot mechanics follow a 4-phase biomechanical roll-off model (*Rocker Model*) during forward and backward weight transfers:

```text
Forward Step (Heel-Strike / Heel-Ball-Toe):
  [Initial Contact]  -->  [Loading Response]  -->  [Midstance]  -->  [Push-off (Windlass)]
    (Heel Strike)          (Eccentric Control)     (Foot Flat)        (Toe Propulsion)
      θ > 10°                  Plantarflexion       θ ≈ 0°            -ω_pitch > 120°/s

Backward Step (Toe-Landing / Toe-Ball-Heel):
  [Toe Contact]      -->  [Lowering Phase]    -->  [Full Weight Investment (Anchor Settle)]
    (Ball / Scouts)        (Eccentric Ankle)       (Heel Kisses Floor & COM Shift)
      -20° ≤ θ ≤ 5°           θ → 0°                  θ ≈ -2° to 5°, aZ > 0.85g
```

**The three rockers (Perry & Burnfield model):**

| Rocker | Stance Phase | Pivot | Muscular Control |
| :--- | :--- | :--- | :--- |
| **Heel Rocker** (1st) | Initial Contact → Loading Response | Heel | Eccentric tibialis anterior — lowers foot to floor |
| **Ankle Rocker** (2nd) | Loading Response → Midstance | Ankle joint | Eccentric gastrocnemius/soleus — controls tibial advance |
| **Forefoot Rocker** (3rd) | Terminal Stance → Push-off | Metatarsal heads | Windlass mechanism + concentric plantarflexors |

In WCS **forward steps** all three rockers are present: heel strike → ankle advance → forefoot roll-off. **Backward steps** engage only the forefoot and ankle rockers in reverse (toe-first contact → heel settle). The θ angle at T-1 captures the foot's position at the transition between rocker phases; jerk quantifies how abruptly each transition is executed.

> **Deeper reading:** Perry, J. & Burnfield, J.M. (2010). *Gait Analysis: Normal and Pathological Function* (2nd ed.). SLACK Inc. — the standard clinical reference for all gait phase terminology used here. Freely accessible overview: [Wikipedia — Gait analysis](https://en.wikipedia.org/wiki/Gait_analysis).

---

### B. Foot Pitch Angle ($\theta$) & Landing Articulation

> **Measurement note:** θ measures the sagittal inclination of the *foot segment* relative to gravity (Foot Inclination Angle), not the anatomical ankle (talocrural) joint angle. The anatomical ankle angle would require a second sensor on the tibia. Statements like "dorsiflexion" below refer to the foot-segment interpretation.

1. **Complementary Filter Pitch Angle ($\theta_{\text{raw}}$):**
   Gyro and accelerometer are fused at α = 0.94 per 20 ms (≈ 0.97 per 10 ms frame). The T-1 snapshot (taken 20 ms *before* the landing) already protects the θ estimate from impact corruption — higher α values were tested but caused dθ compression and gyro spike artifacts. Both feet use the same formula (same mounting, no mirrored side; `FootSensor` in `common.js`):

   $$\theta_{\text{accel}} = \text{atan2}(aY,\ aZ)$$

   $$\theta_{\text{raw}}(t) = \alpha \cdot \bigl(\theta_{\text{raw}}(t-\Delta t) + \omega_{\text{pitch}} \cdot \Delta t\bigr) + (1-\alpha) \cdot \theta_{\text{accel}}, \quad \alpha = 0.94$$

   $\omega_{\text{pitch}}$ is the pitch rate `lG`/`rG`, positive = toes up. Before December 2026 the dashboard read the wrong gyro axis for the lace mounting and mirrored the left foot; both are fixed (firmware axis mapping, see §1).

   **T-1 Snapshot for step classification:** For a step, the angle 20 ms *before the landing* is used — not the value at the moment the step is reported. The landing detector (§4) reports a landing about 100 ms after it happened; the step windows then start at the landing time and are filled back from a short buffer of recent frames.

2. **Zero-Tare Compensation ($\theta_{\text{calibrated}}$):**
   On the laces, the sensor sits on the sloping instep, so a flat foot reads about 30–40° (shoe-dependent). The `📐 ZERO` button stores the current accelerometer angle of each foot as its offset:
   $$\theta = \theta_{\text{raw}} - \text{offset}$$
   Until ZERO is pressed, the first half second standing still (|ω| < 12 °/s, |a| within 0.06 g of 1 g) sets the offset once; before that a typical −33° is assumed. The accelerations are also turned back by the offset into a foot-flat frame ($aZ \approx \cos\theta$, $aY \approx \sin\theta$, 1 g / 0 g standing flat), which the stance, loading and push thresholds below use.

3. **Direction Display & Landing Quality Badge:**

   **Measured (December 2026, landing detector, 10 heel-first steps forward and 10 steps back):** forward steps landed at θ = +11° to +23°, backward steps at θ = −27° to −41°, so FWD/BWD was clear for every detected step. An earlier test had found backward flat-walk steps at θ = +2° to +9°; that measurement used the wrong gyro axis and a trigger that fired at the push-off, and no longer applies. Very flat steps still land between −6° and +6°, where θ says nothing about direction. The direction badge is therefore shown only where θ gives clear physical evidence:

   | θ at T-1 | Direction badge |
   | :---: | :--- |
   | θ ≥ +6° | ➡ FWD (blue) — reliable heel-first contact |
   | θ < −6° | ⬅ BWD (purple) — reliable toe-first contact |
   | −6° ≤ θ < +6° | — (grey) — ambiguous; direction not shown |
   | step began with a toe-off (`toeOff`, §4) | ➡ FWD (blue) at any θ — a forward step onto the ball |

   **Forward onto the ball (measured 2026-12-12, 5 forward steps onto the ball):** the heel rises to θ −50° to −72°, the foot pushes off, swings forward and lands on the ball at θ −28° to −34°. By θ alone that is a backward step; all of them were shown as ⬅ BWD. The landing detector now marks a landing that follows a toe-off (`toeOff`), and both pages take it as forward. The strike badge still follows θ (`TOE-FIRST ✓` / `TOE JAM ⚠`), the HEEL→BALL badge measures the roll from the ball down onto the heel (`TOE→HEEL ✓`).

   **Internal direction classification (Anchor Settle trigger):** Distinct from the badge display, the internal `activeDir` logic uses a narrower ambiguous zone: only `0° < θ < +10°` requires a pitch-angle trend check. For `θ ≤ 0°` (any plantarflexion / toe-first contact), `activeDir` is set to BACKWARD directly without trend analysis — except after a toe-off (`toeOff`): that step is FORWARD, without a trend check. This ensures backward steps landing at θ = -2° to -5° correctly trigger the Anchor Settle evaluation window even though the direction badge still shows "—" (because |θ| < 6°).

   **Landing quality badge — direction-agnostic, based on θ zone + jerk:**

   The strike badge evaluates *how* the foot landed, independent of direction. This is useful for both forward and backward steps: `SOFT ✓` at θ ≈ 0° indicates a controlled backward flat step; `HARD IMPACT ⚠` at θ ≈ 0° means the dancer fell onto the foot.

   Jerk thresholds (same scaling as the Impact Jerk display value ÷ 4):
   - **HARD:** J > 100 g/s (internal > 400)
   - **MODERATE:** 55 g/s < J ≤ 100 g/s (internal 220–400)
   - **SOFT:** J ≤ 55 g/s (internal ≤ 220)

   The constants are `IMPACT_HARD_GS` and `IMPACT_MODERATE_GS` in `common.js`. Normal landings measured in December 2026: heel first 10–30 g/s, toes first 10–40 g/s. **100 g/s is a first estimate** for a deliberate slam and still has to be checked with a recording of real slams.

   | θ zone | Jerk | Badge | Meaning |
   | :---: | :---: | :--- | :--- |
   | ≥ +6° (heel) | ≤ 100 g/s | `HEEL STRIKE ✓` (Green) | Clean heel-first landing — correct forward technique |
   | ≥ +6° (heel) | > 100 g/s | `HEEL SLAM ⚠` (Red) | Heel contact but impact too abrupt — absorb with knee/ankle |
   | < −6° (toe) | ≤ 100 g/s | `TOE-FIRST ✓` (Green) | Controlled toe-first landing — correct for deep backward steps or ball-steps |
   | < −6° (toe) | > 100 g/s | `TOE JAM ⚠` (Red) | Toe contact too hard |
   | −6° to +5° (ambiguous) | ≤ 55 g/s | `SOFT ✓` (Green) | Controlled landing — good quality regardless of direction |
   | −6° to +5° (ambiguous) | 55–100 g/s | `MODERATE` (Yellow) | Acceptable; reduce impact |
   | −6° to +5° (ambiguous) | > 100 g/s | `HARD IMPACT ⚠` (Red) | Fell onto foot — triggers 500 Hz click |

   * **BRUSH+HEEL reclassification (200 ms window):** if a landing in the ambiguous zone is followed within 200 ms by a second aZ > 1.05 g peak with accelAngle > 8° on the same foot, the badge upgrades to `BRUSH+HEEL` (green) and the direction badge shows ➡ FWD.
   * **Late hard contact (400 ms window):** a soft first contact can be followed by a hard second one — the forefoot slapping down after the heel, or the heel dropping after the toes. That jolt often comes after the step was confirmed. If the landed foot's jerk exceeds 100 g/s within 400 ms after the contact, the badge upgrades to `HEEL SLAM ⚠` / `TOE JAM ⚠` / `HARD IMPACT ⚠` (by the step's θ zone), the jerk value shows the late jolt and the 500 Hz click plays once. Measured 2026-12-12: the first of five slammed heel steps touched down at 7 g/s and slapped the forefoot down at 138 g/s 140 ms later. In a second recording the five slammed heel steps were detected at the end of the heel swing and the hard jolt came 120–360 ms later (85–347 g/s): with 250 ms two of them got the click, with 400 ms four (the fifth peaked at 85 g/s).

---

### C. Terminal Stance & Power Push Propulsion
West Coast Swing propulsion requires an active toe push-off (*Windlass Mechanism*) from the trailing leg at the end of the stance phase. The optimal plantarflexion angular velocity depends on movement direction — forward propulsion demands more drive than the subtler redistribution at an anchor or backward walk.

> **The Windlass Mechanism** (Hicks, 1954): As the toes dorsiflex at push-off, the plantar fascia — which wraps under the metatarsal heads — tightens like a rope on a windlass drum. This elevates the medial arch and stiffens the foot into a rigid lever, converting it from a flexible shock absorber into an efficient propulsive structure. In WCS, a `🚀 POWER PUSH` badge confirms the mechanism has loaded: sufficient $-\omega_\text{pitch}$ angular velocity indicates the forefoot rocker has completed and toe-off has generated real propulsive force.
>
> **Reference:** Hicks, J.H. (1954). The mechanics of the foot. *Journal of Anatomy*, 87(4), 345–357. Free overview: [Wikipedia — Windlass mechanism of the foot](https://en.wikipedia.org/wiki/Windlass_mechanism_of_the_foot).

* **Detection — two complementary signals:**
  * **Instantaneous peak:** $-\omega_{\text{pitch}} \ge 120^\circ/\text{s}$ AND $aY < -0.15g$ — catches short explosive pushes.
  * **Energy integral:** $\Phi_{\text{push}} = \int -\omega_{\text{pitch}}\ dt$ while $aY < -0.15g$, accumulated since last landing, reset at each step trigger — catches sustained lower-amplitude drives that the peak detector alone would miss.
  
  $aY$ is in the foot-flat frame (§2B, + = toward the toes). $aY < -0.15g$ means the foot is pitched about 9° or more toes-down, i.e. the heel is raised: the gate counts rotation only while the heel is up (heel rise and push-off), not while the foot is flat. The final push level is the maximum of both signals — either a high peak *or* a sufficient integral qualifies as POWER PUSH.

* **Graded Feedback (holds 400 ms) — direction-dependent optimal thresholds:**

| Trailing foot last step | Peak $-\omega_{\text{pitch}}$ | Integral $\Phi_{\text{push}}$ | Badge | Meaning |
| :---: | :---: | :---: | :---: | :--- |
| BACKWARD (→ forward walk) | $\ge 200^\circ/\text{s}$ | $\ge 20°$ | `🚀 POWER PUSH` (Green) | Strong forward propulsion — target for walks and passes |
| FORWARD (→ anchor / backward walk) | $\ge 160^\circ/\text{s}$ | $\ge 16°$ | `🚀 POWER PUSH` (Green) | Sufficient redistribution — lower drive expected at anchor |
| Either direction | peak $120\text{–}199^\circ/\text{s}$ OR integral $\ge 12°$ | | `↗ PUSH` (Yellow) | Push-off detected but below directional optimum |
| Either direction | peak $< 120^\circ/\text{s}$ AND integral $< 12°$ | | `— PUSH-OFF` (Grey) | No significant push-off detected |

> **Tempo-adaptive scaling:** All peak thresholds (120/160/200 °/s at reference tempo) scale with step interval: `scaleFactor = 500 / max(400, stepDurationMs)`. At slow tempo (700 ms/step, scaleFactor ≈ 0.71) the thresholds drop to ≈86/114/142 °/s; at fast tempo (400 ms/step, scaleFactor = 1.25) they rise to ≈150/200/250 °/s. The integral thresholds (12°/16°/20°) represent total angular displacement and are tempo-independent.

> **Note:** The $-\omega_{\text{pitch}}$ values are foot-segment angular velocities, not anatomical ankle-joint velocities. Literature values (~250°/s) are for barefoot/athletic gait; 200°/s and 160°/s are performance thresholds calibrated for dance shoes on studio floors. The integral thresholds (12°/16°/20°) approximate 100 ms of sustained push at the corresponding peak velocities.

---

### D. Impact Jerk ($J_{\text{impact}}$) & Shock Absorption
Impact Jerk quantifies how fast the foot's acceleration changes at step landing — a proxy for how abruptly the kinetic chain receives load. It uses the whole acceleration vector, so it does not depend on how the foot is tilted:

$$J(t) = \frac{\lVert \vec a(t) - \vec a(t - 20\ \text{ms}) \rVert}{20\ \text{ms}} \quad [\text{g/s}]$$

$J_{\text{impact}}$ is the largest $J$ from 50 ms before the landing to its confirmation 100 ms after it (so a toe contact followed by the heel dropping counts as one landing). Until December 2026 the jerk was only the change of $aZ$ at the moment of the old trigger.

> **Unit note:** This $J$ is in $g/\text{s}$, not in $N/\text{s}$ or $\text{BW/s}$ as used in ground-reaction-force literature. The thresholds below are device- and algorithm-specific heuristics, not direct equivalents of GRF loading rate studies.

* **Soft Cushioning ($\le 55\text{ g/s}$):** Good joint absorption (`SOFT ✓`).
* **Moderate Impact ($55\text{ to }100\text{ g/s}$):** Elevated but normal step impact (`MODERATE`).
* **Harsh Stomping ($> 100\text{ g/s}$):** Excessive shock transmitted to joints (`HARD IMPACT ⚠`); triggers a 500 Hz low-frequency impact click. (Internal scale: badge boundaries are 220 and 400 raw units = 55 and 100 g/s displayed after the ÷4 scaling.)

---

### E. Double Stance Overlap ($\Delta t_{\text{double-stance}}$) & Grounding Ratio
West Coast Swing emphasizes a continuous, grounded "rolling" weight transfer rather than abrupt hopping or lifting off the floor prematurely. Ground contact is detected via a **hysteresis algorithm**: a foot transitions to "on ground" (●) when $|aZ| > 0.65\ g$ and back to "airborne" (○) when $|aZ| <$ exitAZ **OR** $|\omega_{\text{pitch}}| > 80\ °/\text{s}$ **OR** $|\omega_{\text{roll}}| > 80\ °/\text{s}$, after a minimum contact time has elapsed.

> **Signal note:** The $|aZ|$ threshold is a sensor heuristic for ground reaction force — not a direct force measurement. Dynamic foot rotations can shift $aZ$ independently of actual floor contact. The gyro-exit guard (80 °/s) prevents premature ○ during normal push-off roll, which typically reaches 60–75 °/s. The thresholds are calibrated empirically.

> **Implementation detail — hysteresis parameters:**
> * **Entry:** $|aZ| > 0.65\ g$ → foot marked ● (landed); `landedAt` timer starts
> * **Exit threshold (exitAZ):** $0.48\ g$ when opposing foot $|aZ| > 0.75\ g$ (bearing load), else $0.45\ g$
> * **Minimum contact time (minGnd):** $\text{clamp}(t_{\text{step}} \times 0.40,\ 150\ \text{ms},\ 300\ \text{ms})$ — exit condition is gated until this time elapses after landing
> * **Maximum contact time (Timed-Exit):** $\text{clamp}(t_{\text{step}} \times 0.75,\ 350\ \text{ms},\ 600\ \text{ms})$ — foot forced to ○ after this duration regardless of $aZ$
> * **Step interval smoothing (EMA):** $t_{\text{step}} = 0.45 \times t_{\text{step,prev}} + 0.55 \times t_{\text{step,current}}$ — fast-converging EMA (α = 0.55) prevents a single anomalous interval from distorting the DS% denominator

$$\text{Stance Ratio in percent} = \left( \frac{\Delta t_{\text{double-stance}}}{t_{\text{step}}} \right) \times 100$$

> **Stance bar (below the numbers):** the bar is not drawn from the hysteresis above. It shows a 2 s window that ends 0.6 s ago: cyan = only the left foot on the floor, yellow = both, pink = only the right foot. A foot counts as in the air from its lift-off — the start of its swing lobe (`liftMs` of the landing from `FootLandingDetector`) — to its landing, and on the floor otherwise. A swing only becomes known when its landing is confirmed (~100 ms after the contact), hence the 0.6 s lag (swings last about 0.2–0.65 s). Flat steps and "swings" longer than 1 s carry no air phase; an offline foot never counts as grounded; both feet in the air leaves the rest of the bar empty. Measured on recordings (December 2026): slow test walk with one step every ~1.7 s → about 80 % yellow (the foot is in the air for only ~0.45 s per step); dance recording → left 19 %, both 64 %, right 15 %. The hysteresis version stayed yellow for 94–96 % of the time, because with the sensor on the laces $|aZ|$ stays above 0.65 g for most of a swing. The ms / % values and the badge still come from the hysteresis.

#### Why Overlap Matters in WCS Mechanics:
* **Grounded Rolling Action:** In West Coast Swing, weight transfer is gradual. As one foot leaves the floor, the other receives weight, creating a natural bilateral overlap phase where both soles register ground contact ($|aZ| > 0.65\ g$ entry threshold).
* **Elastic Extension & Timing:** A healthy overlap ratio (15% to 60%) creates the characteristic "elastic" stretch and smooth momentum transfer in WCS. Too little overlap indicates rushing or bouncing, while too much overlap results in heavy, sluggish transitions.
* **Note on scientific literature:** Classic gait analysis (Perry & Burnfield, 2010 — cited in §2A; Winter, D.A., 1990: *Biomechanics and Motor Control of Human Gait*, University of Waterloo Press) establishes stance phase at ~60% and swing phase at ~40% of the gait cycle at comfortable walking speed. This is a different measurement — it describes how long *one* foot stays on the ground during a single gait cycle. The metric here measures the *simultaneous bilateral contact* ratio (both feet on the floor at the same time within one step interval), which is a subset of and distinctly different from the single-foot stance phase. Free overview of gait cycle phases: [Wikipedia — Gait#Phases of gait](https://en.wikipedia.org/wiki/Gait#Phases_of_gait).

| Ratio Range (%) | Badge Rating | Biomechanical Meaning |
| :---: | :---: | :--- |
| **15% to sluggishThr** | `OPTIMAL ROLL` | Ideal grounded roll-off phase for walks and extensions. |
| **< 15%** | `HECTIC` | Rushed weight transfer; lack of rolling articulation through the foot. |
| **> sluggishThr (tempo-adaptive)** | `SLUGGISH` | Over-invested ground contact; sluggish tempo transition. Threshold: 60 % at ≥ 120 BPM, 67 % at 90 BPM, 70 % at 80 BPM, 72 % at 75 BPM, 80 % at 60 BPM and slower. Formula: `min(80, 60 + max(0, stepDurationMs − 500) × 0.04)` |

---

### F. Roll-off Symmetry Index (ASI)

1. **Asymmetry Index (ASI):**
   Compares total angular work integrated across Left and Right foot roll-off cycles while feet are actively moving ($|\omega_{\text{pitch}}| > 15^\circ/\text{s}$):
   $$\text{ASI in percent} = \frac{2 \cdot \left|\int|\omega_{\text{left}}|\ dt - \int|\omega_{\text{right}}|\ dt\right|}{\int|\omega_{\text{left}}|\ dt + \int|\omega_{\text{right}}|\ dt} \times 100$$
   * **Target:** < 15% (`SYMMETRIC`), 16–35% (`MINOR ASYM`), > 35% (`ASYMMETRIC`).

---

### Role Mode: Leader / Follower

The **👤 LEADER / 💃 FOLLOWER** toggle (persisted in localStorage) adjusts threshold groups for three metrics to reflect the biomechanical differences between leader and follower roles in WCS.

**Why different thresholds:**
- **Timing:** Followers react to the lead — their weight transfer is inherently faster. The same quick timing that signals "early" for a leader is correct and intentional for a follower.
- **Push-off:** Follower push-offs are structurally more compact (less preparatory stance-phase extension, shorter lever arm).
- **Asymmetry:** Followers have a structural connection-side bias that creates persistent asymmetry independent of skill level.

**Threshold comparison:**

| Metric | Leader | Follower |
|---|---|---|
| DELAY RAMP forward — DELAYED ✓ | 12–38 % | 6–30 % |
| DELAY RAMP backward — DELAYED ✓ | 18–50 % | 10–40 % |
| Push-Off forward (POWER PUSH) | ≥ 200 °/s peak OR ≥ 20° integral | ≥ 160 °/s peak OR ≥ 16° integral |
| Push-Off backward (POWER PUSH) | ≥ 160 °/s peak OR ≥ 16° integral | ≥ 130 °/s peak OR ≥ 13° integral |
| ASI — SYMMETRIC | ≤ 15 % | ≤ 25 % |
| ASI — MINOR ASYM | ≤ 35 % | ≤ 40 % |

**Calibration display (Follower mode only):**
In Follower mode, two additional raw values become visible to support algorithm validation:
- **Direction badge:** appends the measured foot angle θ at impact (e.g. `⬅ BWD −4°`, `— +2°`). This enables validation of whether the ±6° zone boundary needs adjustment for follower backward steps.
- **Push-Off badge:** appends the peak angular velocity of the pushing foot (e.g. `↗ PUSH 148 °/s`). This enables validation of the 160 °/s / 130 °/s follower push thresholds.
Both values are hidden in Leader mode to keep the UI clean during normal training use.

**Status:** DELAY RAMP and ASI thresholds validated (Gemini video analysis, Sep 2026). Push-Off °/s thresholds and θ zone boundaries for follower backward steps are pending validation with dedicated follower video material.

---

### G. Weight Transfer Gradient & Ankle Shock Absorption

Both metrics are computed from a post-impact monitoring window that opens immediately after each step trigger.

**Weight Transfer Gradient** (240 ms window):
$$\text{loadRise} = \mathop{\overline{aZ}}\nolimits_{[160\text{–}240\ \text{ms}]} - \mathop{\overline{aZ}}\nolimits_{[0\text{–}80\ \text{ms}]}$$

| loadRise | Badge | Biomechanical Meaning |
| :---: | :---: | :--- |
| $> 0.12\ g$ | `SMOOTH LOAD` (Green) | Progressive weight transfer — COM moves gradually over foot |
| $-0.10\text{ to }+0.12\ g$ | `INSTANT LOAD` (Yellow) | Weight transferred immediately at impact — less joint protection |
| $< -0.10\ g$ | `EARLY UNLOAD` (Yellow) | Weight already shifting to next foot before settling — rushed transfer |

**Ankle Shock Absorption + Roll Reversal** (200 ms window of `gRoll`):

> **Measurement note:** `gRoll` measures rotation of the *shoe segment* around the sensor's roll axis, not directly the subtalar joint eversion angle. `rollIntegral` is a foot-rotation proxy for pronatory shock absorption; the reversal check is a proxy for the pronation→supination cycle that pre-loads the Windlass Mechanism. Both serve as training indicators, not anatomical joint measurements.

Foot roll integral over the first 100 ms:
$$\text{rollIntegral} = \left|\int_{0}^{100\ \text{ms}} \omega_{\text{roll}}\ dt\right| \quad [\text{degrees}]$$

Roll reversal check — sign change between the early phase (first 80 ms) and the late phase (last 80 ms of the window) with sufficient roll magnitude:
$$\text{rollReversal} = |\overline\omega_{\text{early}}| > 8°/\text{s} \quad \text{AND}\quad  \overline\omega_{\text{early}} \cdot \overline\omega_{\text{late}} < 0$$

| Condition | Badge | Biomechanical Interpretation |
| :---: | :---: | :--- |
| rollReversal = true | `RIGID LEVER` (Green) | Roll reversal detected — proxy for pronation→supination pre-loading (Windlass Mechanism) |
| rollIntegral $> 4°$ | `ANKLE FLEX` (Green) | Foot roll impulse detected — proxy for shock-absorbing pronation |
| rollIntegral $1°\text{–}4°$ | `MODERATE ROLL` (Yellow) | Some foot mobility, could be increased |
| rollIntegral $< 1°$ | `STIFF ANKLE` (Yellow) | Minimal roll — impact likely transmitted up the kinetic chain |

---

### H. Tempo-Normalised Weight Transfer Timing (Delay Ramp)

The delay ramp measures how quickly weight was committed after foot contact, expressed as a fraction of the current step interval — so it adapts to the music tempo automatically.

**Calculation:** After each step trigger a 500 ms monitoring window opens. The ramp ends as soon as $|aZ - 1.0| < 0.15\ g$ AND $|\omega_{\text{pitch}}| < 40°/\text{s}$ hold for about 20 ms (3 consecutive 10 ms frames); if that never happens, the ramp counts as 500 ms.

$$\text{ratio} = \frac{t_{\text{ramp}}}{t_{\text{step}}}$$

| Condition | Direction | Badge | Meaning |
| :---: | :---: | :---: | :--- |
| ratio 0.12–0.38 | FORWARD | `DELAYED ✓` (Green) | WCS-characteristic hover — weight arrives after the foot |
| ratio < 0.12 | FORWARD | `QUICK` (Yellow) | Weight committed at impact — mechanical, no musical breath |
| ratio > 0.38 | FORWARD | `LATE` (Yellow) | Weight never fully arrived — over-hovering (ADV only) |
| ratio 0.18–0.50 | BACKWARD | `DELAYED ✓` (Green) | WCS-characteristic controlled settle |
| ratio < 0.18 | BACKWARD | `QUICK` (Yellow) | Weight taken too fast on the backward step |
| ratio > 0.50 | BACKWARD | `LATE` (Yellow) | Over-hovering on the backward step (ADV only) |

These are the Leader values; Follower mode uses earlier windows (see *Role Mode* above).

---

## 3. Complete Threshold & Badge Reference

| Metric / Parameter | Value / Range | Visual Badge / State | Audio Biofeedback |
| :--- | :--- | :--- | :--- |
| **Heel zone — clean** | θ ≥ +6°, Jerk ≤ 100 g/s | `HEEL STRIKE ✓` (Green) | None |
| **Heel zone — slam** | θ ≥ +6°, Jerk > 100 g/s | `HEEL SLAM ⚠` (Red) | 500 Hz Click |
| **Toe zone — clean** | θ < −6°, Jerk ≤ 100 g/s | `TOE-FIRST ✓` (Green) | None |
| **Toe zone — jam** | θ < −6°, Jerk > 100 g/s | `TOE JAM ⚠` (Red) | 500 Hz Click |
| **Ambiguous zone — soft** | −6° ≤ θ < +6°, Jerk ≤ 55 g/s | `SOFT ✓` (Green) | None |
| **Ambiguous zone — moderate** | −6° ≤ θ < +6°, 55 < Jerk ≤ 100 g/s | `MODERATE` (Yellow) | None |
| **Ambiguous zone — hard** | −6° ≤ θ < +6°, Jerk > 100 g/s | `HARD IMPACT ⚠` (Red) | 500 Hz Click |
| **Brush+Heel reclassification** | Ambiguous landing + second aZ > 1.05g, accelAngle > 8° within 200 ms | `BRUSH+HEEL` (Green) — upgrades from any ambiguous badge | None |
| **Trailing Foot Push-off (forward, optimal)**| BACKWARD last step + $-\omega_{\text{pitch}} \ge 200^\circ/\text{s}$ AND $aY < -0.15g$ | `🚀 POWER PUSH` (Green) — real-time, holds 400 ms | None |
| **Trailing Foot Push-off (backward/anchor, optimal)**| FORWARD last step + $-\omega_{\text{pitch}} \ge 160^\circ/\text{s}$ AND $aY < -0.15g$ | `🚀 POWER PUSH` (Green) — real-time, holds 400 ms | None |
| **Trailing Foot Push-off (weak)** | Either direction, $120\text{–}159/199^\circ/\text{s}$ AND $aY < -0.15g$ | `↗ PUSH` (Yellow) — real-time, holds 400 ms | None |
| **Impact Jerk ($J_{\text{impact}}$)** | $> 100\text{ g/s}$ | Flash Card Boundary | 500 Hz Low Impact Click (80 ms) |
| **Double Stance Ratio** | 15 % to sluggishThr | `OPTIMAL ROLL` (Green) | None |
| **Double Stance Hectic** | < 15% | `HECTIC` (Yellow) | None |
| **Double Stance Sluggish**| $> \text{sluggishThr}$ (60–80 %, tempo-adaptive) | `SLUGGISH` (Yellow) | None |
| **Weight Transfer — Progressive** | loadRise $> 0.12\ g$ | `SMOOTH LOAD` (Green) | None |
| **Weight Transfer — Instant** | $-0.10 \le$ loadRise $\le 0.12$ | `INSTANT LOAD` (Yellow) | None |
| **Weight Transfer — Early Unload** | loadRise $< -0.10\ g$ | `EARLY UNLOAD` (Yellow) | None |
| **Delay Ramp — FWD delayed** | ratio 0.12–0.38 (FWD) | `DELAYED ✓` (Green) | None |
| **Delay Ramp — FWD quick** | ratio $< 0.12$ (FWD) | `QUICK` (Yellow) | None |
| **Delay Ramp — FWD late** | ratio $> 0.38$ (FWD) | `LATE` (Yellow) — ADV only | None |
| **Delay Ramp — BWD delayed** | ratio 0.18–0.50 (BWD) | `DELAYED ✓` (Green) | None |
| **Delay Ramp — BWD quick** | ratio $< 0.18$ (BWD) | `QUICK` (Yellow) | None |
| **Delay Ramp — BWD late** | ratio $> 0.50$ (BWD) | `LATE` (Yellow) — ADV only | None |
| **Rigid Lever** | pronation $> 8°/\text{s}$ AND sign reversal in 200 ms | `RIGID LEVER` (Green) | None |
| **Ankle Shock Absorption** | rollIntegral $> 4°$ (no reversal) | `ANKLE FLEX` (Green) | None |
| **Ankle Roll — moderate** | rollIntegral $1°\text{–}4°$ | `MODERATE ROLL` (Yellow) | None |
| **Ankle Stiffness** | rollIntegral $< 1°$ | `STIFF ANKLE` (Yellow) | None |
| **Roll Smoothness — clean** | rollVar < 130 | `CLEAN ROLL ✓` (Green) | None |
| **Roll Smoothness — moderate** | rollVar 130–300 | `MODERATE ROLL` (Yellow) | None |
| **Roll Smoothness — slapping** | rollVar > 300 | `SLAPPING` (Red) | None |
| **Ball→Heel — optimal** | $\theta_c < -2°$, back $\ge \max(3°, \lvert\theta_c\rvert/2)$ | `BALL→HEEL ✓` (Green) | None |
| **Ball→Heel — partial** | back $\ge \max(1°, \lvert\theta_c\rvert/5)$ | `PARTIAL ROLL` (Yellow) | None |
| **Ball→Heel — heel-first** | $\theta_{T-1} \ge 0°$ | `HEEL-FIRST` (Yellow) | None |
| **Ball→Heel — ball only** | none of the rows above | `BALL ONLY ⚠` (Red) | None |
| **Heel→Ball — optimal** | $\theta_{hi} > 2°$, drop $\ge \max(3°, \theta_{hi}/2)$ | `HEEL→BALL ✓` (Green) | None |
| **Heel→Ball — partial** | $\theta_{hi} > 2°$, drop $\ge \max(1°, \theta_{hi}/5)$ | `PARTIAL ROLL` (Yellow) | None |
| **Heel→Ball — stuck** | $\theta_{hi} > 2°$, less drop | `HEEL STUCK ⚠` (Red) | None |
| **Toe→Heel — optimal (ball-lead)** | $\theta_{lo} < -2°$, rise $\ge \max(3°, \lvert\theta_{lo}\rvert/2)$ | `TOE→HEEL ✓` (Green) | None |
| **Toe→Heel — partial (ball-lead)** | $\theta_{lo} < -2°$, rise $\ge \max(1°, \lvert\theta_{lo}\rvert/5)$ | `PARTIAL ROLL` (Yellow) | None |
| **Heel→Ball — flat-foot** | none of the rows above | `FLAT-FOOT` (Yellow) | None |
| **SDR — Shock Damping Ratio — absorbing** | SDR > 0.65 | `ABSORBING ✓` (Green) | None |
| **SDR — Shock Damping Ratio — partial** | SDR 0.35–0.65 | `PARTIAL SDR` (Yellow) | None |
| **SDR — Shock Damping Ratio — stiff** | SDR < 0.35 | `STIFF` (Red) | None |
| **SETTLE — Pelvis Settle Delay — healthy** | 10–32 % of step interval (at least 40 ms; upper limit kept within 120–180 ms) | `SETTLING ✓ Xms` (Green) | None |
| **SETTLE — Pelvis Settle Delay — quick** | < 10 % of step interval (at least 40 ms) | `QUICK Xms` (Yellow) | None |
| **SETTLE — Pelvis Settle Delay — slow** | above the upper limit (dip found later in the 160–220 ms search window) | `SLOW Xms` (Yellow) | None |
| **GND Score — grounded** | GND ≥ 65 | Score + progress bar (Green) | None |
| **GND Score — partial** | 35 ≤ GND < 65 | Score + progress bar (Yellow) | None |
| **GND Score — stiff** | GND < 35 | Score + progress bar (Red) | None |
| **Per-Foot Lockout Window**| $180\text{–}320\text{ ms}$ (cadence-adaptive) + Alternation Guard | Suppresses same-foot re-trigger | None |

---

### I. Ball-to-Heel Anchor Progression

During a well-executed backward anchor, the foot initially contacts on the ball (negative θ — plantarflexion) and then lowers to the heel as bodyweight settles. The sensor quantifies this progression by tracking foot pitch angle θ through a tempo-adaptive window after every backward step.

**Window:** `anchorWindowMs = clamp(stepDurationMs × 1.05, 280 ms, 900 ms)` — tempo-adaptive, independent of the pelvis Anchor Settle metric (which uses a tempo-adaptive 280–400 ms window after the last backward step).

**Calculation:**

θ is relative to `📐 ZERO` (0° = foot flat). The window starts at the landing. The contact angle $\theta_c$ is the most toe-down value of the T-1 snapshot and the first half of the window; $\theta_{\text{late}}$ is the mean of the last quarter (at least 60 ms), where the foot settled. The badge asks how much of the contact angle the heel took back:

$$\theta_c = \min\bigl(\theta_{T-1},\ \min \theta_{[0,\ \lfloor n/2 \rfloor]}\bigr) \qquad \theta_{\text{late}} = \overline\theta_{[n-q,\ n]}, \quad q = \max(\lfloor n/4 \rfloor,\ 60\ \text{ms})$$

$$\text{back} = \theta_{\text{late}} - \theta_c \quad \text{(positive = the heel came down)}$$

| Condition | Badge | Biomechanical Meaning |
| :---: | :---: | :--- |
| $\theta_{T-1} \ge 0°$ | `HEEL-FIRST` (Yellow) | Foot arrived flat or heel-first — no initial ball contact |
| $\theta_c < -2°$ AND back $\ge \max(3°, \lvert\theta_c\rvert/2)$ | `BALL→HEEL ✓` (Green) | Classic WCS landing: ball-first, then at least half of the angle came back as the heel lowered — controlled eccentric loading |
| back $\ge \max(1°, \lvert\theta_c\rvert/5)$ | `PARTIAL ROLL` (Yellow) | Ball contact present, the heel lowered only part of the way within the window |
| Otherwise | `BALL ONLY ⚠` (Red) | The foot stayed on the ball with hardly any heel lowering; typical of rushing or incomplete weight transfer |

> **December 2026:** the old rule asked for $\theta_{\text{late}} > 3°$, assuming the angle was reset to 0° at the landing. The code never did that, so a foot that settled flat stayed at about 0° and every backward step showed `BALL ONLY ⚠`. Measured backward steps land at −27° to −41° and come back to −14° to −2° within 900 ms; with the new rule all ten were `BALL→HEEL ✓`.

**Minimum data:** The evaluation requires at least 120 ms of samples in the window. If a new step fires before the window closes, `anchorThetaActive` is reset and no badge is issued.

---

### J. Heel-to-Ball / Toe-to-Heel Forward Progression

The forward-step roll metric detects the sagittal ankle articulation pattern after every forward step. Two valid patterns exist in WCS — heel-lead (dorsiflexion at contact, θ > 0°) and ball-lead (plantarflexion at contact, θ < 0°) — and the badge identifies which occurred and whether the roll-through completed correctly.

**Window:** `heelBallWindowMs = clamp(stepDurationMs, 280 ms, 900 ms)`, starting at the landing. (Until December 2026 the cap was 500 ms. Slow heel steps stay at +12° to +28° for about 500 ms and are back near 0° only after 600–900 ms, so they all showed `HEEL STUCK ⚠`.)

**Calculation:** the contact angle is the highest ($\theta_{hi}$, heel lead) or lowest ($\theta_{lo}$, ball lead) value in the first half of the window; $\theta_{\text{late}}$ is the mean of the last quarter (at least 60 ms). The badge asks how much of the contact angle is gone by the end of the window:

$$\theta_{hi} = \max \theta_{[0,\ \lfloor n/2 \rfloor]} \qquad \theta_{lo} = \min \theta_{[0,\ \lfloor n/2 \rfloor]} \qquad \theta_{\text{late}} = \overline\theta_{[n-q,\ n]}, \quad q = \max(\lfloor n/4 \rfloor,\ 60\ \text{ms})$$

$$\text{drop} = \theta_{hi} - \theta_{\text{late}} \quad \text{(positive = θ fell = heel rolling to ball)}$$
$$\text{rise} = \theta_{\text{late}} - \theta_{lo} \quad \text{(positive = θ rose = ball rolling to heel)}$$

| Condition | Badge | Biomechanical Meaning |
| :---: | :---: | :--- |
| **Heel-lead:** $\theta_{hi} > 2°$ AND drop $\ge \max(3°, \theta_{hi}/2)$ | `HEEL→BALL ✓` (Green) | Heel contacts first, ankle rolls forward as weight transfers — correct heel-lead WCS walk |
| **Heel-lead:** $\theta_{hi} > 2°$ AND drop $\ge \max(1°, \theta_{hi}/5)$ | `PARTIAL ROLL` (Yellow) | Some forward roll but incomplete — weight transferred before ankle fully unrolled |
| **Heel-lead:** $\theta_{hi} > 2°$, less drop | `HEEL STUCK ⚠` (Red) | Heel contacted but foot stayed dorsiflexed — ankle blocked, no roll-through |
| **Ball-lead:** $\theta_{lo} < -2°$ AND rise $\ge \max(3°, \lvert\theta_{lo}\rvert/2)$ | `TOE→HEEL ✓` (Green) | Ball/toe contacts first, heel lowers as weight settles — correct ball-lead (triple step, coaster, tap variation) |
| **Ball-lead:** $\theta_{lo} < -2°$ AND rise $\ge \max(1°, \lvert\theta_{lo}\rvert/5)$ | `PARTIAL ROLL` (Yellow) | Ball contact present but heel lowering incomplete |
| Otherwise | `FLAT-FOOT` (Yellow) | No clear contact pattern or roll — flat/ambiguous landing |

**Minimum data:** At least 120 ms of samples required. A new step resets `heelBallActive`.

---

### K. Roll Smoothness — `rollSmoothBadge`

Measures forefoot landing quality by quantifying how smoothly the foot pitch angular velocity changes during the first 350 ms of stance phase after each step. It detects *uncontrolled forefoot drop* — the characteristic sensor signature of a slap-step.

**Window:** 350 ms post-impact; samples `gPitch` (foot pitch angular velocity) continuously through the stance phase.

**Calculation:**
$$\text{rollVar} = \frac{\sum (\Delta g_{\text{pitch}})^2}{n}$$
where $\Delta g_\text{pitch}$ is the change in pitch angular velocity over 20 ms, taken at every frame of the 350 ms window (the 20 ms spacing keeps the thresholds of the original 50 Hz tuning).

| Condition | Badge | Biomechanical Meaning |
| :---: | :---: | :--- |
| rollVar < 130 | `CLEAN ROLL ✓` (Green) | Smooth, controlled forefoot lowering — tibialis anterior braking active |
| 130 ≤ rollVar ≤ 300 | `MODERATE ROLL` (Yellow) | Some abrupt pitch changes — partial eccentric control |
| rollVar > 300 | `SLAPPING` (Red) | Steep spike in pitch angular velocity — unbraked forefoot drop |
| No step yet | `— ROLL` (Grey) | Awaiting first step |

**Biomechanical mechanism of SLAPPING:**

A slap does not originate primarily from the force of heel contact. It is caused by the **M. tibialis anterior failing to eccentrically brake the forefoot** after initial heel contact. During normal gait, the tibialis anterior fires eccentrically in the Heel Rocker phase (1st Rocker — see §2A, Perry & Burnfield) to lower the forefoot smoothly to the floor. When this braking force is absent or insufficient, the forefoot drops uncontrolled under gravity, producing a steep angular velocity spike in `gPitch` that the rollVar formula captures as a large sum of squared differences.

**WCS context:**
- **Count 1+2 (heel-first forward steps):** The Heel Rocker is engaged and tibialis anterior braking is required. Slapping is common here when the dancer is fatigued or weight is not actively transferred.
- **Count 3&4 (ball-first backward steps / triple step):** The forefoot contacts first, bypassing the Heel Rocker — `CLEAN ROLL ✓` is the typical result.

**Correction:** Practice conscious eccentric ankle control: at heel contact, actively resist the forefoot drop — heel → lateral edge → ball with maintained ankle tension throughout. Even light muscular resistance dramatically reduces the angular velocity spike.

**Level visibility:** The ROLL badge appears in the Step Card at all training levels (not ADV-only). It also contributes 30% of the Grounding Card GND Score (see §6 — Grounding Card).

---

## 4. Signal Filtering & Lockout Concept

To prevent false secondary step triggers caused by micro-taps, foot unweighting, or floor vibrations, the DSP pipeline runs a **two-stage detection & lockout concept**:

1. **Landing detection per foot (`FootLandingDetector` in `common.js`, shared by solo and partner view):**
   A step is the moment a foot **lands**. The pitch rate $\omega$ runs in *lobes* — stretches of one sign beyond ±25 °/s. A lobe ends at the other sign, or when $|\omega|$ stays below 25 °/s for more than 150 ms: the next movement of the same sign is a new lobe.
   * **Swing:** a lobe with a peak of at least 80 °/s that turns the foot by at least 25°, and that starts at a lift-off: it reverses the previous lobe (heel rise → swing forward, rocking onto the heel → swing back) or starts with a jolt of at least 10 g/s (250 ms before to 100 ms after its start). A lobe that starts within 300 ms after a landing is the settling roll (e.g. heel to flat), not a swing.
   * **Landing candidate:** the end of a swing — a jolt of at least 8 g/s once the rate has dropped to 40 % of the lobe's peak, or the rotation dying out (|ω| < 25 °/s) or reversing.
   * **Flat step** (little pitch rotation, e.g. side step): a jolt of at least 20 g/s while |ω| stayed below 60 °/s for 300 ms.
   * **Confirmation:** a candidate becomes a landing 100 ms later, unless a fast rotation starts in that time (|ω| above max(100 °/s, rate at the candidate + 40 °/s); 40 °/s for a flat step). That rotation means the jolt was a push-off into a swing, not a landing — for a flat step: the jolt of the lift-off, followed by the swing's rotation.
   * **Exception — the second contact of a slammed foot:** after a hard contact (≥ 100 g/s at the candidate; on the heel side, θ ≥ +6°, also within the 100 ms) a fast rotation back toward flat is the forefoot slapping down or the heel dropping, not a push-off. The landing is kept. A push-off turns the same way but its jolt at the candidate is at most about 60 g/s.
   * If a candidate is dropped because its swing speeds up again in the same direction, the swing stays open and can still give the real landing. A swing gives no landing more than 1 s after its start.
   * **Toe-off from the ball:** a heel rise that reverses at θ ≤ −40° is not a landing but the toe-off before a step. The next lobe decides:
     * **Fast** (≥ 175 °/s within 200 ms; measured 195–558 °/s, reached after at most 160 ms): the foot swings in the air. The landing is the end of this swing — or, if the foot turns faster than 40 °/s again within 250 ms (it points its toes down), the end of that pointing movement: a **forward step onto the ball**. A jolt of at least 50 g/s within the 250 ms is taken as the contact. If the swing ends with the toes up (θ ≥ +6°) and the foot then points its toes down fast without a hard contact (the confirmation fails), that pointing movement lands as well. These landings carry `toeOff` (§2B: shown as forward).
     * **Slow** (below 175 °/s; measured at most 160 °/s when walking): the foot never left the ground. It landed on the ball at the reversal — a back step reaching far down — and the heel is lowering. The landing is the strongest jolt since the reversal, reported 200 ms after the start of the lobe.
   * **Lowered onto the ball:** if the foot was lowered onto the floor at the end of a heel rise — the total acceleration dipped below 0.92 g between 160 and 20 ms before the candidate — the end of the heel rise is a landing on the ball, also at θ ≤ −40° (no toe-off). Pushing off the ground keeps the acceleration at 1 g or above (at least 0.96 g in all 66 push-offs measured); lowered onto the floor it dipped to 0.3–0.91 g. The landing is the moment the downward rotation stops (at most 250 ms after the candidate). The fast heel drop that follows — while dancing up to about 220 °/s — does not discard it once a jolt of at least 20 g/s came; without such a jolt the toe-off rule above decides.

   The landing is reported with its own time, θ 20 ms before it, the θ trend before it and the jerk (§2D). All step windows (grounding, roll, settle, delay ramp, heel→ball, …) start at the landing time and are filled back from a 160 ms buffer of recent frames. If both feet report a landing in the same frame, the earlier one is processed first and the other one in the next frame.

   > **Why (December 2026):** the earlier trigger ($|aZ| > 0.92$–$0.95\ g$ with a jerk gate, or $|\omega| > 80$ °/s with a jerk gate) fired at the jolt that ends the heel rise before a forward step. That moment has the foot pointing down, so forward steps were shown as backward, and the real landing about half a second later was thrown out by the alternation guard. In a test recording (10 heel-first steps forward, 10 back) the detector found every forward step and 9 of 10 backward steps; the missed one was a very small first step (peak 67 °/s, 20° rotation).
   >
   >
   > **Slam recording (2026-12-12, 5 calm heel steps forward, 5 slammed forward, slammed steps back):** before the changes above, one slammed forward step was dropped (its forefoot slap came exactly at the confirmation), the first one got no `HEEL SLAM` (late slap), and the slammed back steps were found only at the heel drop after the toe contact, so they showed as forward. Now all ten forward steps and all slammed back steps are found; every slammed step gets the click, the back steps as `TOE JAM` (133–346 g/s).
   >
   > **Ball-step recording (2026-12-12, 5 careful heel steps forward, 5 slammed, 5 forward onto the ball):** the steps onto the ball were taken at the push-off or at the end of the swing and shown as backward. Now four of the five land at the contact itself (56–204 g/s) and show ➡ FWD; the first one, with a shallow push-off of only −22°, is still missed. In a dance recording the toe-off rule alone turned 13 back steps onto the ball (θ −40° to −50°) into "swings in the air" and lost them; the speed test brings them back, now timed at the contact jolt (up to 166 g/s) instead of the reversal.
   >
   > **Sugar-push recording (2026-12-12, leader, metronome 70 bpm, after 5 heel steps and 5 ball steps forward):** in place and back the leader steps on the ball, and after the contact the heel dropped at up to 220 °/s — faster than the 175 °/s that marks a swing in the air. So some of these steps were reported only when the heel was down (about half a second late, shown as forward or without a direction), and four were lost: the late landing came after the other foot's next step, or the next movement began before it was confirmed; the alternation guard then also threw out the following step of the other foot. With the "lowered onto the ball" rule every one of the six full patterns gives its eight alternating steps (before: 5–8), timed where the ball touches.
   >
   > **Cost:** feedback for a step comes about 100 ms after the landing; after a reversal at θ ≤ −40° it comes up to 250 ms after the landing.

2. **Per-Foot Cadence-Adaptive Lockout & Alternation Guard:**
   * **The Lockout Concept:** The system maintains independent last-step timestamps for each leg (`lastStepTimeLeft` and `lastStepTimeRight`). Whenever a landing is reported for a leg, the state machine checks if the time elapsed since the previous step *on that specific leg* is less than the dynamic lockout window. All these times are landing times, not the times the landings were reported.
   * **Cadence-Adaptive Window:** The lockout scales with the current step period: $t_{\text{lockout}} = \text{clamp}(t_{\text{step}} \times 0.55,\ 180\text{ ms},\ 320\text{ ms})$. At 120 BPM ($t_{\text{step}} = 500\text{ ms}$) this yields 275 ms; at 160 BPM (375 ms) → 206 ms; at 200 BPM (300 ms) → 180 ms (floor). This prevents both ghost triggers at slow tempos and missed steps at high tempos.
   * **Alternation Guard:** Steps must alternate (`Left -> Right -> Left`). If the same foot fires twice without the opposite foot making contact in between, it is discarded as a liftoff re-detection or vibration ghost. This applies only while **both** feet send data: with one foot offline, every landing of the other foot would count as "same foot twice" and the badges would freeze after the first step. After a pause of at least 1.5 s since the last step the same foot may step again: the other foot only shifted its weight without a step that could be detected (e.g. standing, then stepping back with the foot that closed last). The page then counts each landing of the foot that is still connected and shows `⚠ NO DATA: LEFT FOOT — steps from one foot only` (or `RIGHT`) at the bottom once a foot has sent nothing for 1 s.
   * **Global 130 ms Cross-Foot Lockout:** Any step trigger — regardless of which foot — is rejected if it arrives within 130 ms of the last confirmed step. This cross-foot guard catches a false landing on the other foot right after a real step (e.g. the jolt of the real landing felt by the standing foot): the per-foot lockout on the opposite foot is stale (its last-step time is old) and would not block it. `lastStepTimestamp` is updated on every confirmed step and shared across both feet.

---

## 5. UI Architecture & Camera HUD Overlay

The Solo Training Dashboard is optimized for mobile browser use (tablets/smartphones mounted on a tripod facing the dancer):

* **Transparent WebRTC Camera HUD:** The HTML video element is fixed in the background (`z-index: -1`). Dashboard cards use a **15 % background** (`rgba(20, 20, 30, 0.15)`), so the dancer sees their body alignment directly behind the live telemetry curves. Card titles and row labels (e.g. `Hip Activation`) get their own half see-through dark backing (`rgba(13, 17, 23, 0.5)`) so they stay readable over bright camera images; the camera stays visible around them.
* **Stable card heights:** Badges have a fixed line height, so a colour emoji (e.g. `➡ FWD` on Android) does not make a badge — and its card — taller. In landscape, a card whose content does not fit is scaled down (to at most 60 %) instead of overlapping its neighbours.
* **Responsive Portrait & Landscape Split:**
  * **Portrait:** Vertical layout for tripod viewing.
  * **Landscape:** 2-column split view without vertical scrolling: camera (top) and Live Pitch Graph (bottom) on the left — at ADV with the Grounding Card beside the graph — and the metric cards on the right in a 2×2 grid. At ADV with a pelvis or torso sensor online the right side switches to three rows: Pelvis & Torso card on the left over two rows, Double Stance and Symmetry stacked on the right, Last Step full width at the bottom.
* **Controls Header:** 
  * `📷 CAM`: Activates WebRTC user media video stream.
  * `🔄 FLIP`: Toggles between front (`user`) and rear (`environment`) cameras.
  * `⛶ FULL`: Triggers Native Fullscreen API to maximize screen real estate.
  * `📐 ZERO`: Recalibrates the neutral angles of all sensors in one press — foot pitch of both feet, pelvic tilt and torso poise.
  * `🔊 Audio`: Toggles Web Audio API synthesized biofeedback tones ON/OFF.

> 📸 **[Screenshot: Solo Dashboard with camera HUD active showing semi-transparent data cards overlaying the live body view in landscape mode]**

---

## 6. Pelvis Metrics (Solo Dashboard)

When the pelvis sensor (ID 4) is connected, the Solo Dashboard shows the pelvis badge rows in the Pelvis & Torso card: Hip Activation from BEG; Lateral Stability, Hip-Foot Coupling, Vertical Bounce and Pelvic Tilt from INT; Anchor Settle and Hip Settle at ADV. The sensor is worn on a belt at the sacrum and streams 3-axis accelerometer (`pAx`, `pAy`, `pAz`) and yaw gyroscope (`pYaw`) data at 100 Hz.

### gYaw Curve in the Live Roll-off Dynamics Graph

A **dashed yellow line** in the Live Roll-off Dynamics graph shows the measured hip yaw rate (`pYaw` from the pelvis sensor), scaled to the same display range as the foot pitch curves. This curve is visible whenever the pelvis sensor is connected and provides a real-time reference for how hip rotation timing aligns with foot roll-off events.

![Roll-off Dynamics graph: left foot cyan, right foot magenta, pelvis yaw rate dashed yellow](/Attachments/screenshots/solo_rolloff_graph.jpg)

### Hip Activation

Measures the peak rotational speed of the pelvis around the vertical axis — a proxy for active hip engagement during each step.

**Signal processing:**
- Sliding buffer: `gYawAbsHistory` — the last 0.5 s of absolute `pYaw` values
- Peak extraction: `gYawPeak = max(gYawAbsHistory)`
- Exponential smoothing: `hipActSmoothed = hipActSmoothed × 0.9 + gYawPeak × 0.1` per 20 ms (τ ≈ 0.2 s)

**Thresholds (tempo-adaptive):**

$$\text{scaleFactor} = \frac{500}{\max(400,\  \text{stepDurationMs})}$$

| State | Threshold | Colour |
| :--- | :--- | :--- |
| ACTIVE | `hipActSmoothed ≥ round(60 × scaleFactor)` °/s | Green |
| MODERATE | `hipActSmoothed ≥ round(25 × scaleFactor)` °/s | Yellow |
| STIFF HIPS | below MODERATE threshold | Red |

Reference values at 500 ms/step (scaleFactor = 1.0): ACTIVE ≥ 60 °/s, MODERATE ≥ 25 °/s. At slow tempo (700 ms/step, scaleFactor ≈ 0.71): ACTIVE ≥ 43 °/s, MODERATE ≥ 18 °/s. At fast tempo (400 ms/step, scaleFactor = 1.25): ACTIVE ≥ 75 °/s, MODERATE ≥ 31 °/s.

### Lateral Stability

Monitors pelvis sway in the mediolateral (side-to-side) direction.

- Buffer: `aXPHistory` — the last 1 s of lateral acceleration `pAx`
- Metric: `aXVar = variance(aXPHistory)`

| State | Condition | Colour |
| :--- | :--- | :--- |
| STABLE | `aXVar < 0.004` | Green |
| SLIGHT SWAY | `aXVar < 0.015` | Yellow |
| LATERAL SWAY | `aXVar ≥ 0.015` | Red |

### Hip-Foot Coupling

Assesses whether the pelvis rotation initiates before foot contact (the WCS ideal) or lags behind.

- Buffer: `gYawTimedBuf` — ring buffer of `{value, timestamp}` pairs for the last 600 ms
- Trigger: at each confirmed step, find the timestamp of peak `pYaw` magnitude in the buffer
- Lead time: `leadMs = stepTimestamp − peakTimestamp`

| State | Condition | Colour |
| :--- | :--- | :--- |
| HIP LEADS | `leadMs > 100 ms` | Green |
| IN SYNC | `leadMs > 40 ms` | Yellow |
| HIP LAGS | `leadMs ≤ 40 ms` | Red |

### Vertical Bounce

Detects excessive vertical oscillation of the pelvis — a sign of bouncy or heel-heavy movement rather than the grounded, level carriage characteristic of good WCS.

- Buffer: `aZPDynHistory` — the last 1 s of `(pAz − 1.0)` (gravity-subtracted vertical acceleration)
- Metric: `aZVar = variance(aZPDynHistory)`

| State | Condition | Colour |
| :--- | :--- | :--- |
| GROUNDED | `aZVar < 0.006` | Green |
| SLIGHT BOUNCE | `aZVar < 0.030` | Yellow |
| BOUNCY | `aZVar ≥ 0.030` | Red |

### Pelvic Tilt

Detects anterior pelvic tilt (Hohlkreuz / lordosis) as a continuous postural metric. The sagittal tilt angle is derived from the pelvis accelerometer axes `pAy` (sagittal) and `pA` (vertical) — the same approach used for foot pitch, but for the pelvis:

$$\theta_{\text{pelvis}} = \arctan2(aY_P,\  aZ_P) \cdot \frac{180°}{\pi} - \theta_{\text{offset}}$$

The offset is captured at `📐 ZERO` press (dancer stands in neutral dance position). The raw angle is IIR-smoothed (α = 0.08, τ ≈ 250 ms) to suppress step-impact vibration.

| State | Condition | Colour | Biomechanical Meaning |
| :--- | :--- | :--- | :--- |
| ALIGNED | $\lvert\theta_{\text{pelvis}}\rvert \le 6°$ | Green | Neutral pelvis — lumbar spine protected, core engaged |
| SLIGHT ARCH | $6° < \theta_{\text{pelvis}} \le 12°$ | Yellow | Mild anterior tilt — connection still functional but core tension reduced |
| LORDOSIS ⚠ | $\theta_{\text{pelvis}} > 12°$ | Red | Significant hyperextension — partner connection disrupted, injury risk |
| TUCKED | $\theta_{\text{pelvis}} < -6°$ | Yellow | Excessive posterior tilt — over-correction reduces hip mobility and swing |

**Calibration note:** `📐 ZERO` must be pressed in neutral dance stance (upright, weight balanced). The pelvis offset is zeroed simultaneously with the foot offsets.

### Anchor Settle

Evaluates the quality of deceleration and pelvis settling at the end of each anchor backward step — the defining moment where WCS stretch converts into grounded, controlled weight transfer.

**Trigger:** Any confirmed BACKWARD step (not gated by pelvis sensor availability) opens a fresh evaluation window. The window stays open while AMBIGUOUS steps follow within 2 seconds and bwd < 2. The timer fires after a tempo-adaptive window following the last relevant backward step:

$$t_{\text{eval}} = t_{\text{last BACKWARD step}} + t_{\text{settle window}}$$

$$t_{\text{settle window}} = \text{clamp}(\text{stepDurationMs} \times 0.55,\ 280\ \text{ms},\ 400\ \text{ms})$$

Typical values: 367 ms at 90 BPM · 400 ms at 80 BPM · 400 ms at 75 BPM (capped). The window closes earlier if the first FORWARD step is detected (force-triggers evaluation immediately). A 3-second hold keeps the score visible until the next anchor.

**Rationale for shorter window:** At standard WCS tempos (80–100 BPM), a fixed 700 ms window extended into the next beat, capturing the transition motion of the next pattern rather than the anchor settle. The tempo-adaptive window closes before Count 1 of the following phrase, ensuring only the genuine deceleration phase is measured.

**Minimum data:** at least 60 ms of pelvis samples (6 frames). The pelvis sensor delivers 100 frames/s, so the 280–400 ms window normally holds 28–40 frames; the minimum only matters after a sensor dropout.

Samples collected: sagittal pelvis acceleration (`aSagP`) and hip yaw rate (`gYawP`), and lateral pelvis acceleration (`aLatP`) for Hip Settle.

**Score composition (scaled 0–100):**

$$\text{score} = \text{decelScore} \times 0.35 + \text{yawDampScore} \times 0.35 + \text{stabilScore} \times 0.30$$

| Component | Formula | What it captures |
| :--- | :--- | :--- |
| **decelScore** | `clamp((earlyRMS / (lateRMS + 0.01) − 1.0) / 1.5, 0, 1)` | Sagittal braking: early-phase RMS higher than late-phase |
| **yawDampScore** | `clamp((earlyYawRMS / (lateYawRMS + 0.5) − 1.0) / 1.5, 0, 1)` | Yaw damping: hip rotation ceases after landing |
| **stabilScore** | `max(0, 1 − lateYawVariance / 400)` | Late stability: low yaw variance in second half of window |

| State | Condition | Colour |
| :--- | :--- | :--- |
| ANCHORED | score ≥ 50 | Green |
| SETTLING | score 30–49 | Yellow |
| UNSTABLE | score < 30 | Red |

![Pelvis card showing ANCHORED (81) after a backward anchor step](/Attachments/screenshots/solo_pelvis_anchored.jpg)

### Hip Settle

Evaluated at the end of the Anchor Settle window. Uses lateral pelvis acceleration (`pAx`) samples from the first half of the window to detect the characteristic lateral weight-shift of a well-executed anchor.

- `earlyLatPeak` = max absolute `pAx` in the first half of the window
- `lateLatVar` = variance of `pAx` in the second half

| State | Condition | Colour |
| :--- | :--- | :--- |
| OVERSWING ⚠ | `earlyLatPeak > 0.30 g` | Yellow |
| HIP SETTLE ✓ | `earlyLatPeak > 0.10 g` AND `lateLatVar < 0.015` | Green |
| SLIGHT SETTLE | `earlyLatPeak > 0.05 g` | Yellow |
| NO HIP SETTLE | `earlyLatPeak ≤ 0.05 g` | Red |

Rows are checked top to bottom; the first matching row wins. A swing above 0.30 g is OVERSWING even if the hold after it is calm, because the settle should be subtle. The partner dashboard uses the same order.

### Grounding Card

The **Grounding Card** is displayed at Advanced (ADV) level only, appearing next to the Live Roll-off Dynamics graph in landscape mode. It aggregates three shock-absorption quality metrics into a composite **GND Score** that gives the dancer a single, at-a-glance reading of how efficiently the kinetic chain absorbs and dissipates impact energy. The SDR and SETTLE components require the pelvis sensor (ID 4); the ROLL component is read from the Step Card (`rollSmoothBadge`, §2K) and is always available from the foot sensors alone.

![Grounding card: ABSORBING ✓, QUICK 50ms, 55 GND with progress bar](/Attachments/screenshots/solo_grounding_card.jpg)

#### SDR — Shock Damping Ratio (`sdrBadge`)

Quantifies how much of the foot-impact shock is attenuated by the leg chain before reaching the pelvis. Measured in the 100 ms window immediately post-impact.

$$\text{SDR} = 1 - \frac{\text{peak pelvis jerk}}{\text{foot jerk}} \quad \text{(100 ms post-impact)}$$

where *foot jerk* is $J_\text{impact}$ (§2D) and *pelvis jerk* is the peak rate of change of `pAz` over the same 100 ms window. An SDR of 1.0 means all shock is absorbed; 0.0 means none.

| State | Condition | Colour | Biomechanical Meaning |
| :--- | :---: | :--- | :--- |
| `ABSORBING ✓` | SDR > 0.65 | Green | Leg chain attenuates > 65% of shock — effective eccentric loading |
| `PARTIAL SDR` | 0.35 ≤ SDR ≤ 0.65 | Yellow | Moderate attenuation — room for improvement |
| `STIFF` | SDR < 0.35 | Red | Shock passes through largely unattenuated — stiff kinetic chain |
| `— SDR` | No pelvis sensor | Grey | Pelvis sensor required |

#### SETTLE — Pelvis Impact Response (`phaseDelayBadge`)

Measures the time from foot impact to the **first** pelvis vertical acceleration (`pAz`) minimum — the initial downward response of the leg chain to the landing impulse (Loading Response phase, Dip 1). This is distinct from the full WCS delayed settle (Dip 2), which occurs at 60–90 % of the step interval after complete weight transfer and is captured separately by the Anchor Settle badge. A healthy impact response (10–32 % of the current step interval, at least 40 ms, with the upper limit kept within 120–180 ms) confirms that the knee and hip joints actively decelerate the descending body mass in the loading phase rather than transmitting the impulse rigidly upward. The search window is `clamp(stepDuration × 0.35, 160 ms, 220 ms)` — capped at 220 ms so that only Dip 1 is detected.

$$\Delta t_{\text{settle}} = t(\text{pAz minimum}) - t_{\text{impact}} \quad [\text{ms}]$$

| State | Condition | Colour | Biomechanical Meaning |
| :--- | :---: | :--- | :--- |
| `SETTLING ✓ Xms` | `pdLo`–`pdHi` (10–32 % of step interval; `pdHi` kept within 120–180 ms) | Green | Healthy deceleration phase — compliant leg chain |
| `QUICK Xms` | < `pdLo` (< 10 % of step interval, min 40 ms) | Yellow | Stiff absorption — no measurable deceleration phase |
| `SLOW Xms` | > `pdHi` (dip found later, within the search window) | Yellow | Very delayed response — sluggish weight transfer |
| `— SETTLE` | No pelvis sensor (yet) | Grey | Pelvis sensor required. If a step shows no dip in `pAz`, the badge keeps its previous value |

#### GND Score — Composite Grounding Quality

A weighted composite score (0–100) summarising overall shock-absorption quality for each step. A **progress bar** within the card shows the score visually.

$$\text{GND} = \text{SDR score} \times 0.40 + \text{SETTLE score} \times 0.30 + \text{ROLL score} \times 0.30$$

where each component counts 100 for a green badge, 50 for yellow and 0 for red, and ROLL is derived from the `rollSmoothBadge` in the Step Card (§2K).

| Component | Weight | Source |
| :--- | :---: | :--- |
| SDR (Shock Damping Ratio) | 40% | Pelvis sensor — `sdrBadge` |
| SETTLE (Pelvis Settle Delay) | 30% | Pelvis sensor — `phaseDelayBadge` |
| ROLL (Roll Smoothness) | 30% | Foot sensor — `rollSmoothBadge` (Step Card) |

**Score colour thresholds:**

| Score | Colour | Interpretation |
| :---: | :--- | :--- |
| ≥ 65 | Green | Good shock absorption overall |
| 35–64 | Yellow | Partial absorption — one or more components suboptimal |
| < 35 | Red | Poor shock dissipation — stiff kinetic chain or uncontrolled forefoot |

**Note:** The Grounding Card is shown at ADV level whenever the layout permits, regardless of the pelvis sensor. If the pelvis sensor is absent, the SDR and SETTLE components stay grey (unmeasured) and are dropped from the weighted average — the GND Score is then computed from the ROLL component alone (foot sensors). The score reflects only the components that are currently live.

---

## 7. Torso / Poise Metrics (Solo Dashboard)

> **⚠ Provisional.** The thorax sensor (ID 5) and every threshold below are new and **not yet WCS-validated**. Treat all numbers as calibration starting points, to be tuned against your own recordings (CSV log plus video). Only the qualitative behaviour is settled; the exact bands will move.

When the thorax sensor is online, four rows appear in the top-left card (shared with the pelvis rows; the card shows whenever the pelvis **or** thorax sensor is online). Worn high on the upper back (C7–T1), mounted like the pelvis node, streaming vertical `tA`, sagittal `tAy`, lateral `tAx` accel and `tYaw`/`tG` gyro at 100 Hz.

**Design principle — drift-free only.** Poise uses **gravity-referenced pitch/roll** (from the accelerometer) and **acceleration variance**; it deliberately uses **no integrated yaw** (which drifts without a magnetometer). Torso–pelvis axial separation / counter-body-movement is therefore *not* implemented here — see §7.5.

### Poise (sagittal chest lean)

- Zeroed at `📐 ZERO`, pressed in the **natural dance-ready stance** (one ZERO serves feet, pelvis & thorax): `thoraxPitchOffset = atan2(tAy, tA)·180/π`.
- Per frame: `raw = atan2(tAy, tA)·180/π − thoraxPitchOffset`; IIR `s = s·0.92 + raw·0.08` per 20 ms (τ ≈ 0.24 s; applied per 10 ms frame with the equivalent weight).

| State | Condition (° from your neutral) | Colour |
| :--- | :--- | :--- |
| `UPRIGHT ✓` | `|s| ≤ 7` | Green |
| `SLIGHT LEAN` | `+7 < s ≤ +13` | Yellow |
| `SLOUCHING ⚠` | `s > +13` | Red |
| `LEANING BACK` | `−13 ≤ s < −7` | Yellow |
| `LEANING BACK ⚠` | `s < −13` | Red |

> **Symmetric, and why the ZERO stance matters:** the band is symmetric because `0` is your **dance-ready working posture**, not true vertical — you press `ZERO` in the same natural stance used to calibrate the feet and pelvis (one button zeroes all three). Deviations either way (collapsing further forward, or leaning back) are then real faults. Do **not** ZERO bolt-upright and then lean into dance posture — that would push both the thorax Poise and the (symmetric) pelvic-tilt baselines off, since both measure segment pitch in space relative to the ZERO stance.

> **Sign convention:** confirmed on hardware for **USB/connector-down** mounting — forward lean → positive `s` (the sagittal input `tAy` is negated in code). Re-check and flip if you change the mounting orientation. The green ±zone and all magnitude/variance badges are sign-robust regardless.

### Level (lateral tilt)

`roll = atan2(tAx, tA)·180/π − thoraxRollOffset`, IIR 0.92/0.08.

| State | Condition | Colour |
| :--- | :--- | :--- |
| `LEVEL ✓` | `|roll| ≤ 6°` | Green |
| `SLIGHT TILT` | `6° < |roll| ≤ 11°` | Yellow |
| `TILTED ⚠` | `|roll| > 11°` | Red |

### Top-Line Quiet

Horizontal magnitude `h = √(tAy² + tAx²)`, variance over `aHorizTHistory` (last 1 s). **Tempo-adaptive**: `tlScale = 500 / max(400, stepDurationMs)` (1.0 @120 BPM, up to 1.25 at fast tempo, < 1 when slow) — faster dancing tolerates more foot-impact micro-motion.

| State | Condition | Colour |
| :--- | :--- | :--- |
| `QUIET ✓` | `var(h) < 0.010 × tlScale` | Green |
| `SOME MOTION` | `0.010 × tlScale ≤ var(h) < 0.035 × tlScale` | Yellow |
| `RESTLESS ⚠` | `var(h) ≥ 0.035 × tlScale` | Red |

### Torso–Pelvis Stack (requires pelvis sensor)

`flex = thoraxPitchSmoothed − pelvicPitchSmoothed` (both are deviations from their own ZERO neutral, so `flex` is the relative sagittal fold). Asymmetric: pike (forward fold) is caught slightly earlier than opening (extension).

| State | Condition | Meaning | Colour |
| :--- | :--- | :--- | :--- |
| `STACKED ✓` | `−5 ≤ flex ≤ +7` | Torso and pelvis move as one column | Green |
| `PIKING` | `+7 < flex ≤ +12` | Chest starting to fold forward vs. the pelvis | Yellow |
| `PIKING ⚠` | `flex > +12` | Clear break at the waist (chest folds forward) | Red |
| `OPENING` | `−10 ≤ flex < −5` | Chest opening back relative to the pelvis | Yellow |
| `OPENING ⚠` | `flex < −10` | Excessive extension / arching back | Red |
| `— needs pelvis` | pelvis offline | Not computable without both sensors | Grey |

### Level & sensor gating

Rows appear only when the thorax sensor is online (`tOk`) **and** the level permits: `Poise` from **INT**; `Level`, `Top-Line Quiet`, `Torso–Pelvis Stack` from **ADV** — the same `.pelvis-int` / `.pelvis-adv` CSS gating used by the pelvis rows.

### §7.5 Design note — why no yaw / CBM here

Torso–pelvis axial separation (counter-body movement) was evaluated and deliberately **excluded** from this drift-free build: an absolute separation angle requires integrating yaw, which drifts ≈ 5–20° in 20–40 s on a magnetometer-free 6-axis IMU. A rate-based dissociation metric (Δω peak, proximal-distal phase lead) is the validated-in-principle path and can be added later; it is not part of this poise release.

