// Shared by both dashboards (partner "/" and solo "/solo"). Each page loads this file right before
// its own script (index.js, solo.js), so everything here is global and the page's elements already exist.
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
        return this.det.update(nowMs, gPitch, this.jerk, this.thetaT1, trend, dt, mag);
    }
}
FootSensor.DEFAULT_OFFSET = -33;          // typical instep tilt (atan2(aY, aZ) at rest) until ZERO / auto-zero
FootSensor.TREND_NEW = 2 * LAG;           // trend = θ 40 ms before the landing …
FootSensor.TREND_OLD = 9 * LAG;           // … minus θ 180 ms before (forward swing: θ rises)

// Landing detector of one foot. A step is the moment the foot LANDS. The push-off before a forward
// step ends the heel rise with a jolt as strong as a landing; taken for the step, it made a forward
// step look backward (foot pointing down) and the real landing ~0.5 s later was thrown out by the
// alternation guard. Measured on hardware 2026-12-11 (10 heel-first steps forward, 10 back) and
// 2026-12-12 (5 calm heel-first steps forward, 5 slammed forward, slammed steps back, 5 forward onto the ball;
// sugar pushes as leader at 70 bpm).
// The pitch rate runs in lobes (one sign at a time). A SWING lobe turns the foot ≥ 22° at ≥ 80 °/s and
// begins at a lift-off: it reverses the previous lobe (heel rise → swing forward; rocking onto the heel
// → swing back) or starts with a jolt. It is not the settling roll right after a landing (heel lowering
// to flat). The landing is the end of the swing: an impact once the rotation has slowed to 40 % of its
// peak, or the rotation dying out / reversing. A step without much pitch rotation (flat/side step) is
// taken from a clear jolt with the foot quiet for 300 ms before. Every candidate is confirmed 100 ms
// later: if a fast rotation starts instead, it was a push-off into a swing and is dropped — unless it
// turns back toward flat right after a hard contact: that is the second contact of a slammed foot
// (slapsFlat). A dropped candidate whose swing speeds up again leaves the swing open for the real
// landing. A flat candidate must stay calmer (FLAT_CONFIRM_W): the jolt of a lift-off is followed by the
// swing's rotation. The confirmation allows half a frame (the stream clock jitters by fractions of a ms).
// A heel rise reversing at θ ≤ TOEOFF_DEG is a toe-off from the ball, not a landing. If the next lobe swings fast
// (AIR_SWING_W within BALL_CHECK_MS) the foot is in the air: it lands with the jolt after that swing, or at the end
// of the lobe in which it then points down (a forward step onto the ball); these landings carry toeOff = true, the
// pages take them as forward although θ < 0. If the next lobe stays slow, the foot never left the ground: the heel
// lowers after a ball contact (a back step reaching far down), and the landing is the strongest jolt since the
// reversal (ballContact).
// Unless the foot CAME DOWN at the end of the heel rise: |a| dipped below DOWN_G between 160 and 20 ms before (the
// foot was lowered onto the floor). Pushing off the ground keeps |a| ≥ 1 g (≥ 0.96 g in all 66 push-offs measured);
// lowered onto the ball it dipped to 0.3–0.91 g (sugar pushes 2026-12-12: in-place and back steps on the ball).
// Some push-offs of forward steps onto the ball dip below it too, but at θ ≈ −60°: from TOEOFF_SURE_DEG on it is a toe-off.
// Then the end of the heel rise is the ball contact, also at θ ≤ TOEOFF_DEG: the landing is where the downward
// rotation stops, and the fast heel drop after it (up to ~220 °/s) does not drop the candidate once a contact jolt
// ≥ DOWN_JOLT came (slapsFlat). Without that jolt the candidate is dropped and the toe-off logic above decides.
// A confirmed landing also carries liftMs, the start of its swing = when the foot left the ground (null
// for a flat step, or when the swing lobe began more than SWING_MAX_MS before the landing).
class FootLandingDetector {
    constructor() { this.reset(); }
    reset() {
        this.lobe = null; this.lastSigSign = 0; this.lastLandMs = -1e9;
        this.pending = null; this.pendLobe = null; this.wHist = []; this.jHist = []; this.fHist = []; this.aHist = [];
    }
    // w = pitch rate (°/s, + = toes up), jerk in g/s, theta = foot angle 20 ms ago, trend = θ change before,
    // aMag = |accel| in g
    update(nowMs, w, jerk, theta, trend, dt, aMag = 1) {
        const C = FootLandingDetector;
        const sg = w > C.W_ON ? 1 : w < -C.W_ON ? -1 : 0;
        let out = null;
        this.wHist.push(Math.abs(w)); if (this.wHist.length > nFrames(C.FLAT_QUIET_MS)) this.wHist.shift();
        this.jHist.push(jerk);        if (this.jHist.length > nFrames(C.LIFT_BEFORE_MS)) this.jHist.shift();
        this.fHist.push([nowMs, jerk, theta, trend]); if (this.fHist.length > nFrames(C.BALL_HIST_MS)) this.fHist.shift();
        this.aHist.push(aMag);        if (this.aHist.length > nFrames(C.DOWN_MS)) this.aHist.shift();
        const p = this.pending;
        let pointFrom = null;  // dropped pending of a swing in the air: the lobe pointing down lands (set below)
        if (p) {
            p.jerk = Math.max(p.jerk, jerk);
            // lowered onto the ball: the ball touches when the downward rotation stops (an impact candidate comes while
            // the foot still sinks); confirmed CONFIRM_MS after that, or at the candidate if it does not stop in DOWN_WAIT_MS
            if (p.down && !p.stopped && w >= -C.W_ON) { p.stopped = true; Object.assign(p, { ms: nowMs, w, theta, trend }); }
            // lowered this steeply it is no ball contact but the toe-off itself (|a| also dips there now and then)
            const toeOff = p.down && p.stopped && p.theta <= C.TOEOFF_SURE_DEG;
            if (toeOff) this.pending = null;
            if (!toeOff && p.air && jerk >= C.AIR_JOLT) {  // the swing ended in the air: this jolt is the contact
                Object.assign(p, { ms: nowMs, w, theta, trend, kind: 'impact', air: false,
                                   jerk: Math.max(jerk, ...this.jHist.slice(-nFrames(C.JERK_BEFORE_MS))) });
                p.jerk0 = p.jerk;
            }
            const lim = p.air ? C.AIR_CONFIRM_W : p.kind === 'flat' ? C.FLAT_CONFIRM_W : Math.max(C.CONFIRM_FLOOR, Math.abs(p.w) + C.CONFIRM_GROW);
            if (toeOff) { /* dropped: the swing that starts here gives the landing */ }
            else if (Math.abs(w) > lim && !this.slapsFlat(p, w)) {  // a fast rotation starts: that was a push-off, not a landing
                this.pending = null;
                // after a swing that ended in the air (or just above HEEL_DEG) the foot points down for the contact:
                // that lobe lands; it may start in this very frame
                if (p.air || (p.airSwing && w < 0)) pointFrom = p;
                if (this.lobe && this.lobe.ms >= p.ms) this.lobe.settle = this.lobe.ms - this.lastLandMs < C.SETTLE_MS;
                // The swing sped up again before the contact: its lobe may still give the real landing
                else if (this.lobe && this.lobe.sign === p.sign && Math.sign(w) === p.sign) this.lobe.done = false;
            } else if (nowMs - p.ms >= (p.air ? C.AIR_CONFIRM_MS : C.CONFIRM_MS) - FRAME_MS / 2 &&  // half a frame: the stream clock jitters by fractions of a ms
                       (!p.down || p.stopped || nowMs - p.ms0 >= C.DOWN_WAIT_MS)) {
                this.pending = null; out = p;
                this.lastLandMs = p.ms;
                // landed on the ball: no toe-off, the heel drop after it is no swing in the air
                if (p.down) {
                    this.pendLobe.landed = true;
                    if (this.lobe && this.lobe !== this.pendLobe) { this.lobe.air = false; this.lobe.done = true; }
                }
            }
            else if (this.lobe && this.lobe.ms > p.ms) this.lobe.settle = true;
        }
        let L = this.lobe;
        // a new lobe starts: the other sign, or the same sign again after a pause (a new movement)
        const paused = !!L && L.quietMs != null && nowMs - L.quietMs > C.LOBE_GAP_MS;
        if (L) { if (sg === L.sign) L.quietMs = null; else if (sg === 0 && L.quietMs == null) L.quietMs = nowMs; }
        if (sg !== 0 && (!L || sg !== L.sign || paused)) {
            let air = false, toeMs = null, toeLift = null;
            if (L) {
                // a blip right after the toe-off (the rate crosses zero for a moment) is no lobe of its own: the toe-off
                // stays where it was, and there is no ball contact to look for
                const blip = L.air && !L.swung && !L.done && Math.abs(L.rot) < C.BLIP_DEG && nowMs - L.ms < C.BLIP_MS && !this.cameDown();
                if (blip) { toeMs = L.toeMs; toeLift = L.toeLift; }
                else if (L.air && !L.swung && !L.done && !out) out = this.ballContact(L);  // ended before the check
                if (this.isSwing(L, nowMs)) this.candidate(L, nowMs, w, jerk, theta, trend, 'reverse');
                if (Math.abs(L.rot) >= C.LOBE_SIG_DEG) this.lastSigSign = L.sign;
                // the heel rise reverses far plantarflexed: toe-off from the ball, the foot swings in the air
                air = sg > 0 && L.sign < 0 && !L.point && !L.landed && (L.toeOff || theta <= C.TOEOFF_DEG);
                if (air) { toeMs = L.toeMs ?? nowMs; toeLift = L.toeLift ?? L.liftAt ?? L.ms; }
            }
            L = this.lobe = { sign: sg, ms: nowMs, pk: 0, rot: 0, rev: this.lastSigSign === -sg, lift: Math.max(...this.jHist),
                              settle: !!this.pending || nowMs - this.lastLandMs < C.SETTLE_MS, done: false,
                              air, liftAt: air ? nowMs : null, toeMs, toeLift };
        }
        if (pointFrom && L && L.ms >= pointFrom.ms) { L.point = true; L.liftAt = pointFrom.liftAt; }
        if (L) {
            L.rot += w * dt;
            if (sg === L.sign) L.pk = Math.max(L.pk, Math.abs(w));
            if (nowMs - L.ms <= C.LIFT_AFTER_MS) L.lift = Math.max(L.lift, jerk);
            // after a toe-off the foot swings fast; turning slowly it is on the ground: the heel lowers after a ball contact
            if (L.air && !L.swung && !L.done) {
                if (L.pk >= C.AIR_SWING_W) L.swung = true;
                else if (nowMs - L.ms >= C.BALL_CHECK_MS && !this.pending && !out) out = this.ballContact(L);
            }
            if (this.isSwing(L, nowMs) && (sg === 0 || (jerk >= C.JERK_MIN && Math.abs(w) <= C.DECEL * L.pk &&
                                                       !(L.air && theta < C.HEEL_DEG))))  // in the air: no contact yet
                this.candidate(L, nowMs, w, jerk, theta, trend, sg === 0 ? 'end' : 'impact');
        }
        if (!this.pending && jerk >= C.FLAT_JERK && Math.max(...this.wHist) < C.FLAT_W)
            this.candidate(null, nowMs, w, jerk, theta, trend, 'flat');
        return out;
    }
    // A fast rotation right after a HARD contact, back toward flat, is the second contact: the forefoot
    // slapping down after the heel, or the heel dropping after the toes. A push-off into a swing turns the
    // same way (heel raised → swing forward) but its jolt comes later: at the candidate ≤ 60 g/s measured.
    // On the heel side (θ ≥ HEEL_DEG) there is no push-off, so the slap's own jolt counts too,
    // and from HEEL_CLEAR_DEG on (a clear heel contact) the slap needs no jolt limit: in a hard heel step the
    // forefoot turns down before the jolt reaches CONTACT_JERK.
    slapsFlat(p, w) {
        const C = FootLandingDetector;
        return p.sign !== 0 && Math.sign(w) === -p.sign &&
               (p.jerk0 >= C.CONTACT_JERK || (p.sign > 0 && p.theta >= C.HEEL_CLEAR_DEG) ||
                (p.theta >= C.HEEL_DEG && p.jerk >= C.CONTACT_JERK) ||
                (p.down && p.jerk >= C.DOWN_JOLT));  // lowered onto the ball: the heel drops after the contact
    }
    // The foot came down: |a| below DOWN_G within DOWN_MS before, leaving out the last DOWN_SKIP_MS (contact jolt)
    cameDown() {
        const C = FootLandingDetector, a = this.aHist, n = a.length - nFrames(C.DOWN_SKIP_MS);
        for (let i = 0; i < n; i++) if (a[i] < C.DOWN_G) return true;
        return false;
    }
    // The heel rise reversed at θ ≤ TOEOFF_DEG but the next lobe stayed slow: no toe-off, the foot landed on the
    // ball (a back step reaching far down). The contact is the strongest jolt since the reversal.
    ballContact(L) {
        const C = FootLandingDetector;
        let b = null;
        for (const f of this.fHist) if (f[0] >= L.toeMs && (!b || f[1] > b[1])) b = f;
        L.air = false; L.done = true;
        if (!b) return null;
        this.lastLandMs = b[0];
        return { ms: b[0], w: 0, theta: b[2], trend: b[3], kind: 'ball', jerk: b[1], sign: -1, toeOff: false,
                 liftMs: b[0] - L.toeLift <= C.SWING_MAX_MS ? L.toeLift : null };
    }
    isSwing(L, nowMs) {
        const C = FootLandingDetector;
        if (this.pending || L.done || L.settle || nowMs - L.ms > C.SWING_MAX_MS) return false;
        if (L.air && !L.swung) return false;  // not yet known whether it swings (see ballContact)
        return L.point || (L.pk >= C.SWING_PK && Math.abs(L.rot) >= C.SWING_DEG && (L.rev || L.lift >= C.LIFT_JERK));
    }
    candidate(L, nowMs, w, jerk, theta, trend, kind) {
        const C = FootLandingDetector;
        if (L) L.done = true;  // one landing per swing
        const down = !!L && L.sign < 0 && !L.point && this.cameDown();  // the heel rise ends on the ball
        if (L && L.sign < 0 && !L.point && theta <= C.TOEOFF_DEG) {
            L.toeOff = true; L.toeMs = nowMs;
            if (!down) return;  // toe-off, not a landing (came down: a landing; dropped, the toe-off logic decides)
        }
        const liftAt = L ? L.liftAt ?? L.ms : null;
        this.pending = { ms: nowMs, w, theta, trend, kind, liftMs: liftAt !== null && nowMs - liftAt <= C.SWING_MAX_MS ? liftAt : null,
                         jerk: Math.max(jerk, ...this.jHist.slice(-nFrames(C.JERK_BEFORE_MS))), sign: L ? L.sign : 0,
                         toeOff: !!L && (L.air || L.point), air: !!L && L.air && theta < C.HEEL_DEG, airSwing: !!L && L.air, liftAt, down, ms0: nowMs, stopped: w >= -C.W_ON };
        this.pending.jerk0 = this.pending.jerk;  // the jolt at the contact itself (slapsFlat)
        this.pendLobe = L;
    }
}
Object.assign(FootLandingDetector, {
    W_ON: 25,            // °/s: a lobe is the run of one sign beyond this …
    LOBE_GAP_MS: 150,    // … ended by the other sign, or by a pause longer than this
    LOBE_SIG_DEG: 10,    // a lobe turning the foot less than this does not count as "previous lobe"
    SWING_PK: 80, SWING_DEG: 22,          // swing: peak rate (°/s) and rotation (°). The small "&" steps of a sugar
    // push turn 17–26°; at 20° the push-off of a first forward step is taken for a back step
    SWING_MAX_MS: 1000,  // liftMs only for swings up to this long (measured 190–650 ms, median ~450 ms)
    LIFT_JERK: 10, LIFT_BEFORE_MS: 250, LIFT_AFTER_MS: 100,  // lift-off jolt (g/s) around the lobe start
    DECEL: 0.4, JERK_MIN: 8,              // impact candidate: rate ≤ 40 % of the peak and a jolt ≥ 8 g/s
    SETTLE_MS: 300,      // lobe starting this soon after a landing = settling roll, not a swing
    CONFIRM_MS: 100, CONFIRM_FLOOR: 100, CONFIRM_GROW: 40,   // drop if |rate| exceeds max(100, rate at candidate + 40)
    JERK_BEFORE_MS: 50,  // the landing's jerk = max from 50 ms before the candidate to the confirmation
    CONTACT_JERK: 100, HEEL_DEG: 6,       // slapsFlat: hard contact (g/s; push-off ≤ 60 at the candidate), heel side (°)
    HEEL_CLEAR_DEG: 15,  // slapsFlat: clear heel contact (°), kept whatever the jolt
    FLAT_QUIET_MS: 300, FLAT_W: 60, FLAT_JERK: 20,            // flat step: jolt ≥ 20 g/s, |rate| < 60 for 300 ms before …
    FLAT_CONFIRM_W: 40,  // … and < 40 for the 100 ms after: a jolt followed by a rotation is a lift-off
    TOEOFF_DEG: -40,     // a heel rise reversing at θ ≤ this is a toe-off from the ball … (back steps land at −5 … −50°)
    TOEOFF_SURE_DEG: -55,  // … and at θ ≤ this always, also if the foot seemed to come down (DOWN_G)
    BLIP_DEG: 3, BLIP_MS: 50,  // a lobe shorter than both right after a toe-off is a blip of the rate
    AIR_SWING_W: 175, BALL_CHECK_MS: 200, BALL_HIST_MS: 600,  // … if the next lobe reaches 175 °/s within 200 ms
    // (measured 195–558 °/s, reached after ≤ 160 ms); slower (≤ 160 °/s measured walking) it is the heel lowering after a
    // ball contact. Dancing, the heel drops faster (up to ~220 °/s): those contacts are caught by DOWN_G first.
    DOWN_G: 0.92, DOWN_MS: 160, DOWN_SKIP_MS: 20, DOWN_JOLT: 20,  // came down: |a| < 0.92 g from 160 to 20 ms before; contact jolt (g/s)
    DOWN_WAIT_MS: 250,   // … the landing moves to where the rotation stops, up to 250 ms after the candidate (measured ≤ 110 ms)
    AIR_CONFIRM_W: 40, AIR_CONFIRM_MS: 250, AIR_JOLT: 50  // a swing after a toe-off that ends below HEEL_DEG ends in
    // the air: dropped if the foot turns > 40 °/s again within 250 ms (it points down for the contact), moved to a
    // jolt ≥ 50 g/s (the contact), else confirmed after 250 ms (flat placement)
});

// Landing jerk (g/s, the landing's FootSensor jerk) for the strike badges and the one hard-landing tone.
// Normal landings measured 2026-12-11: heel first 10–30 g/s, toes first 10–40 g/s; the push-off jolt (no
// longer taken for a landing) up to 66 g/s. Highest jolt up to 400 ms after the contact, measured 2026-12-27:
// heel first normal 11–78, slammed 84–221 g/s; back steps normal 13–114, slammed 202–433 g/s; steps forward onto
// the ball 40–134 g/s. So toes-first and flat steps get their own, higher limit (solo page).
// Slams measured 2026-12-12: heel first 109–152 g/s at the contact (or 138 g/s at the forefoot slap after a soft
// heel contact), slammed back steps 133–346 g/s.
const IMPACT_HARD_GS     = 100;  // HEEL SLAM + 500 Hz tone; on the partner page also TOE JAM / HARD IMPACT
const IMPACT_HARD_TOE_GS = 140;  // solo page: TOE JAM / HARD IMPACT + 500 Hz tone
const IMPACT_MODERATE_GS = 55;   // flat step: MODERATE
