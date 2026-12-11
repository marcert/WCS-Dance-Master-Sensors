// Shared by both dashboards (partner "/" and solo "/solo"). Each page loads this file right before
// its own <script>, so everything here is global and the page's elements already exist.
// Served gzipped by the master like the pages (see embed_web.py).

// --- FULLSCREEN (button id "fullBtn"; its own label is restored when leaving fullscreen) ---
function toggleFullscreen() {
    const btn = document.getElementById('fullBtn');
    if (btn && btn.dataset.label === undefined) btn.dataset.label = btn.innerText;
    if (!document.fullscreenElement && !document.webkitFullscreenElement) {
        if (document.documentElement.requestFullscreen) document.documentElement.requestFullscreen();
        else if (document.documentElement.webkitRequestFullscreen) document.documentElement.webkitRequestFullscreen();
        if (btn) btn.innerText = "EXIT";
    } else {
        if (document.exitFullscreen) document.exitFullscreen();
        else if (document.webkitExitFullscreen) document.webkitExitFullscreen();
        if (btn) btn.innerText = btn.dataset.label;
    }
}

// --- CAMERA (video "camera-feed", buttons "camBtn" / "flipBtn") ---
const videoElement = document.getElementById('camera-feed');
let currentFacingMode = "environment";
let activeStream = null;

async function startCamera() {
    if (!(navigator.mediaDevices && navigator.mediaDevices.getUserMedia)) return;
    try {
        if (activeStream) activeStream.getTracks().forEach(track => track.stop());
        activeStream = await navigator.mediaDevices.getUserMedia({ video: { facingMode: currentFacingMode } });
        videoElement.srcObject = activeStream;
        document.body.classList.add('cam-active');
        const camBtn = document.getElementById('camBtn'), flipBtn = document.getElementById('flipBtn');
        if (camBtn && flipBtn && camBtn.style.display !== 'none') {
            flipBtn.style.display = getComputedStyle(camBtn).display;  // FLIP takes CAM's place
            camBtn.style.display = 'none';
        }
    } catch (error) {
        alert("Camera access failed: " + error.message);
    }
}

async function flipCamera() {
    currentFacingMode = (currentFacingMode === "environment") ? "user" : "environment";
    await startCamera();
}

// --- 100 Hz FRAMES ---
// Each push from the master (50/s) carries every IMU sample since the previous push as 100 Hz
// frames: "f0" = master time of the first frame, "f" = one array of 20 values per frame, 10 ms
// apart, in FRAME_KEYS order. The pages' DSP runs once per frame; the push's other fields (online
// flags, battery, hand unit, alerts) apply to all of its frames.
// The DSP constants were tuned when it ran once per 50 Hz snapshot (TUNED_MS = 20 ms per step).
// Per-step constants are converted so they keep their behaviour in TIME: window lengths via
// nFrames(ms), IIR weights via emaAlpha(), and sample-to-sample differences are still taken over
// 20 ms (LAG frames) so jerk and gyro-change thresholds keep their scale.
const FRAME_MS   = 10;
const FRAME_S    = FRAME_MS / 1000;
const TUNED_MS   = 20;
const LAG        = TUNED_MS / FRAME_MS;  // frames per tuned step (2)
const FRAME_KEYS = ['lG','lA','lAy','lGr','lAx', 'rG','rA','rAy','rGr','rAx',
                    'pG','pA','pAy','pYaw','pAx', 'tG','tA','tAy','tYaw','tAx'];
function nFrames(ms) { return Math.max(1, Math.round(ms / FRAME_MS)); }
// IIR weight per frame with the same time constant as weight `a` per 20 ms step
function emaAlpha(a) { return 1 - Math.pow(1 - a, FRAME_MS / TUNED_MS); }

// Calls fn(data, frameMs) once per frame, with the frame's 20 values written into `data` (so the
// DSP reads them like the old snapshot fields). Without "f" (not a push) the snapshot is one frame.
function forEachFrame(data, fn) {
    if (!Array.isArray(data.f)) { fn(data, data.ms); return; }
    for (let i = 0; i < data.f.length; i++) {
        const fr = data.f[i];
        for (let j = 0; j < FRAME_KEYS.length; j++) data[FRAME_KEYS[j]] = fr[j];
        fn(data, data.f0 + i * FRAME_MS);
    }
}

// --- SENSOR STREAM: 50 Hz WebSocket push from the master (/ws) ---
// Replaces polling /data, which reached only ~4 Hz in the home WiFi (plus ~5 s stalls). Each push
// carries "ms" (master clock), "seq" (counter) and the 100 Hz frames ("f0", "f").
// Reconnects on its own; a connection that stays silent for 2 s is abandoned and reopened.
// onData(data, arrivalMs) per push; onDown() when a connection is lost.
function openSensorStream(onData, onDown) {
    let ws = null, lastMsgT = 0, retryTimer = null;
    function drop() {
        if (ws) {
            ws.onmessage = ws.onclose = ws.onerror = null;
            try { ws.close(); } catch (e) {}
            ws = null;
            streamReset();
            if (onDown) onDown();
        }
        if (!retryTimer) retryTimer = setTimeout(() => { retryTimer = null; connect(); }, 500);
    }
    function connect() {
        lastMsgT = performance.now();
        ws = new WebSocket('ws://' + location.host + '/ws');
        ws.onmessage = ev => {
            lastMsgT = performance.now();
            let data;
            try { data = JSON.parse(ev.data); } catch (e) { return; }
            onData(data, lastMsgT);
        };
        ws.onclose = drop;
        ws.onerror = drop;
    }
    connect();
    setInterval(() => { if (ws && performance.now() - lastMsgT > 2000) drop(); }, 500);
}

// Master clock → Date.now() time base, synced once per push from its "ms" stamp. Pushes often
// arrive in bunches (phone WiFi power save), so stamping samples on arrival would squash several
// of them onto one instant. offset = arrival − master time; the smallest offset seen belongs to
// the least-delayed push. It creeps up 1 ms/s to follow clock drift and is reset when the
// connection drops (e.g. master reboot) or the offset jumps by more than 5 s.
let streamClockOffset = null;
function streamSync(ms) {
    if (typeof ms !== 'number') return;
    const off = Date.now() - ms;
    if (streamClockOffset === null || off < streamClockOffset || off - streamClockOffset > 5000) streamClockOffset = off;
    else streamClockOffset += 0.02;
}
// Sample time of a frame (master ms) in the Date.now() time base
function streamTime(ms) {
    return (typeof ms === 'number' && streamClockOffset !== null) ? ms + streamClockOffset : Date.now();
}

// Time step from the frames' master time stamps: normally exactly 10 ms. Clamped to 5–100 ms;
// after a long gap (reconnect, master reboot) one frame period is assumed.
let lastFrameMs = null;
function frameDt(ms) {
    let dt = FRAME_S;
    if (typeof ms === 'number') {
        if (lastFrameMs !== null) {
            const d = ms - lastFrameMs;
            if (d > 0 && d <= 250) dt = Math.min(0.1, Math.max(0.005, d / 1000));
        }
        lastFrameMs = ms;
    }
    return dt;
}
function streamReset() { streamClockOffset = null; lastFrameMs = null; }

// --- FEET: angle, ZERO and step (landing) detection, shared by both dashboards ---
// Wire fields of a foot (firmware mapAxes, sensor on the laces, button toward the toes):
// lG = pitch rate (°/s, + = toes up), lGr = roll rate, lAy = accel toward the toes, lA = accel out of
// the instep, lAx = lateral. The instep slopes, so at rest the sensor is tilted ~30–40° (shoe-dependent):
// ZERO (or, until then, the first half second standing still) stores that tilt as the offset.
//   theta      = foot pitch from the complementary filter, relative to the offset (+ = toes up / heel down)
//   aZf, aYf   = accel turned back by the offset into the foot-flat frame: aZf ≈ cos θ (1 g standing
//                flat), aYf ≈ sin θ (+ = toes up). The stance/loading thresholds were tuned on this.
//   jerk       = |Δ accel vector| over 20 ms in g/s (orientation-independent impact strength)
class FootSensor {
    constructor() {
        this.offset = FootSensor.DEFAULT_OFFSET;
        this.zeroed = false; this.quietFrames = 0;
        this.angleRaw = this.offset; this.lastAngle = this.offset; this.prevAngle = this.offset;
        this.accelAngle = this.offset;
        this.aZf = 1; this.aYf = 0; this.jerk = 0; this.accHist = [];
        this.thetaHist = [];  // θ T-1 per frame, for the pre-landing trend
        this.det = new FootLandingDetector();
    }
    get theta()      { return this.angleRaw - this.offset; }    // now
    get thetaT1()    { return this.prevAngle - this.offset; }   // 20 ms ago (before a landing jolt)
    get accelTheta() { return this.accelAngle - this.offset; }  // accel only (no gyro)
    zero() {  // ZERO button: current accel angle = flat foot
        this.offset = this.accelAngle;
        this.angleRaw = this.lastAngle = this.prevAngle = this.offset;
        this.zeroed = true;
    }
    // One 100 Hz frame. Returns a confirmed landing {ms, theta, trend, jerk (g/s), kind} or null.
    update(ok, nowMs, dt, gPitch, aX, aY, aZ) {
        if (!ok) { this.det.reset(); this.accHist = []; this.quietFrames = 0; return null; }
        const D = 180 / Math.PI;
        this.accelAngle = Math.atan2(aY, aZ) * D;
        // Until ZERO: the first 0.5 s standing still sets the offset once
        const mag = Math.hypot(aX, aY, aZ);
        if (!this.zeroed && this.quietFrames >= 0) {
            this.quietFrames = (Math.abs(gPitch) < 12 && Math.abs(mag - 1) < 0.06) ? this.quietFrames + 1 : 0;
            if (this.quietFrames >= nFrames(500)) { this.offset = this.accelAngle; this.quietFrames = -1; }
        }
        // Complementary filter (α = 0.94 per 20 ms): gyro for the dynamics, accel against drift
        const CF_ALPHA = 1 - emaAlpha(0.06);
        this.prevAngle = this.lastAngle; this.lastAngle = this.angleRaw;
        this.angleRaw = CF_ALPHA * (this.angleRaw + gPitch * dt) + (1 - CF_ALPHA) * this.accelAngle;
        const m = this.offset / D, c = Math.cos(m), s = Math.sin(m);
        this.aZf = aZ * c + aY * s;
        this.aYf = aY * c - aZ * s;
        this.accHist.push([aX, aY, aZ]);
        if (this.accHist.length > LAG + 1) this.accHist.shift();
        const a0 = this.accHist[0];
        this.jerk = this.accHist.length > LAG ? Math.hypot(aX - a0[0], aY - a0[1], aZ - a0[2]) / (LAG * FRAME_S) : 0;
        this.thetaHist.push(this.thetaT1);
        if (this.thetaHist.length > FootSensor.TREND_OLD) this.thetaHist.shift();
        const h = this.thetaHist;
        const trend = h.length >= FootSensor.TREND_OLD ? h[h.length - FootSensor.TREND_NEW] - h[0] : null;
        return this.det.update(nowMs, gPitch, this.jerk, this.thetaT1, trend, dt);
    }
}
FootSensor.DEFAULT_OFFSET = -33;          // typical instep tilt (atan2(aY, aZ) at rest) until ZERO / auto-zero
FootSensor.TREND_NEW = 2 * LAG;           // trend = θ 40 ms before the landing …
FootSensor.TREND_OLD = 9 * LAG;           // … minus θ 180 ms before (forward swing: θ rises)

// Landing detector of one foot. A step is the moment the foot LANDS. The push-off before a forward
// step ends the heel rise with a jolt as strong as a landing; taken for the step, it made a forward
// step look backward (foot pointing down) and the real landing ~0.5 s later was thrown out by the
// alternation guard. Measured on hardware 2026-12-11 (10 heel-first steps forward, 10 back).
// The pitch rate runs in lobes (one sign at a time). A SWING lobe turns the foot ≥ 25° at ≥ 80 °/s and
// begins at a lift-off: it reverses the previous lobe (heel rise → swing forward; rocking onto the heel
// → swing back) or starts with a jolt. It is not the settling roll right after a landing (heel lowering
// to flat). The landing is the end of the swing: an impact once the rotation has slowed to 40 % of its
// peak, or the rotation dying out / reversing. A step without much pitch rotation (flat/side step) is
// taken from a clear jolt with the foot quiet for 300 ms before. Every candidate is confirmed 100 ms
// later: if a fast rotation starts instead, it was a push-off into a swing and is dropped.
class FootLandingDetector {
    constructor() { this.reset(); }
    reset() {
        this.lobe = null; this.lastSigSign = 0; this.lastLandMs = -1e9;
        this.pending = null; this.wHist = []; this.jHist = [];
    }
    // w = pitch rate (°/s, + = toes up), jerk in g/s, theta = foot angle 20 ms ago, trend = θ change before
    update(nowMs, w, jerk, theta, trend, dt) {
        const C = FootLandingDetector;
        const sg = w > C.W_ON ? 1 : w < -C.W_ON ? -1 : 0;
        let out = null;
        this.wHist.push(Math.abs(w)); if (this.wHist.length > nFrames(C.FLAT_QUIET_MS)) this.wHist.shift();
        this.jHist.push(jerk);        if (this.jHist.length > nFrames(C.LIFT_BEFORE_MS)) this.jHist.shift();
        const p = this.pending;
        if (p) {
            const lim = p.kind === 'flat' ? C.FLAT_W : Math.max(C.CONFIRM_FLOOR, Math.abs(p.w) + C.CONFIRM_GROW);
            if (Math.abs(w) > lim) {  // a fast rotation starts: that was a push-off, not a landing
                this.pending = null;
                if (this.lobe && this.lobe.ms >= p.ms) this.lobe.settle = this.lobe.ms - this.lastLandMs < C.SETTLE_MS;
            } else {
                p.jerk = Math.max(p.jerk, jerk);
                if (nowMs - p.ms >= C.CONFIRM_MS) { this.pending = null; this.lastLandMs = p.ms; out = p; }
                else if (this.lobe && this.lobe.ms > p.ms) this.lobe.settle = true;
            }
        }
        let L = this.lobe;
        if (sg !== 0 && (!L || sg !== L.sign)) {  // a new lobe starts
            if (L) {
                if (this.isSwing(L)) this.candidate(L, nowMs, w, jerk, theta, trend, 'reverse');
                if (Math.abs(L.rot) >= C.LOBE_SIG_DEG) this.lastSigSign = L.sign;
            }
            L = this.lobe = { sign: sg, ms: nowMs, pk: 0, rot: 0, rev: this.lastSigSign === -sg, lift: Math.max(...this.jHist),
                              settle: !!this.pending || nowMs - this.lastLandMs < C.SETTLE_MS, done: false };
        }
        if (L) {
            L.rot += w * dt;
            if (sg === L.sign) L.pk = Math.max(L.pk, Math.abs(w));
            if (nowMs - L.ms <= C.LIFT_AFTER_MS) L.lift = Math.max(L.lift, jerk);
            if (this.isSwing(L) && ((jerk >= C.JERK_MIN && Math.abs(w) <= C.DECEL * L.pk) || sg === 0))
                this.candidate(L, nowMs, w, jerk, theta, trend, sg === 0 ? 'end' : 'impact');
        }
        if (!this.pending && jerk >= C.FLAT_JERK && Math.max(...this.wHist) < C.FLAT_W)
            this.candidate(null, nowMs, w, jerk, theta, trend, 'flat');
        return out;
    }
    isSwing(L) {
        const C = FootLandingDetector;
        return !this.pending && !L.done && !L.settle && L.pk >= C.SWING_PK && Math.abs(L.rot) >= C.SWING_DEG &&
               (L.rev || L.lift >= C.LIFT_JERK);
    }
    candidate(L, nowMs, w, jerk, theta, trend, kind) {
        const C = FootLandingDetector;
        if (L) L.done = true;  // one landing per swing
        this.pending = { ms: nowMs, w, theta, trend, kind,
                         jerk: Math.max(jerk, ...this.jHist.slice(-nFrames(C.JERK_BEFORE_MS))) };
    }
}
Object.assign(FootLandingDetector, {
    W_ON: 25,            // °/s: a lobe is the run of one sign beyond this
    LOBE_SIG_DEG: 10,    // a lobe turning the foot less than this does not count as "previous lobe"
    SWING_PK: 80, SWING_DEG: 25,          // swing: peak rate (°/s) and rotation (°)
    LIFT_JERK: 10, LIFT_BEFORE_MS: 250, LIFT_AFTER_MS: 100,  // lift-off jolt (g/s) around the lobe start
    DECEL: 0.4, JERK_MIN: 8,              // impact candidate: rate ≤ 40 % of the peak and a jolt ≥ 8 g/s
    SETTLE_MS: 300,      // lobe starting this soon after a landing = settling roll, not a swing
    CONFIRM_MS: 100, CONFIRM_FLOOR: 100, CONFIRM_GROW: 40,   // drop if |rate| exceeds max(100, rate at candidate + 40)
    JERK_BEFORE_MS: 50,  // the landing's jerk = max from 50 ms before the candidate to the confirmation
    FLAT_QUIET_MS: 300, FLAT_W: 60, FLAT_JERK: 20             // flat step: jolt ≥ 20 g/s, |rate| < 60 before/after
});

// Landing jerk (g/s, the landing's FootSensor jerk) for the strike badges and the one hard-landing tone.
// Normal landings measured 2026-12-11: heel first 10–30 g/s, toes first 10–40 g/s; the push-off jolt (no
// longer taken for a landing) up to 66 g/s. HARD is a first estimate for a deliberate slam — calibrate
// with the g/s value the solo page shows after a slam.
const IMPACT_HARD_GS     = 100;  // HEEL SLAM / TOE JAM / HARD IMPACT + 500 Hz tone
const IMPACT_MODERATE_GS = 55;   // flat step: MODERATE
