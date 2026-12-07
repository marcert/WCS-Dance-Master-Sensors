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
