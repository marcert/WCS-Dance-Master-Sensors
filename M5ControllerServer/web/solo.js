// Script of /solo (solo.html). Loaded at the end of the page, right after common.js, whose globals it uses.

    // Camera, fullscreen, 100 Hz frame helpers and the sensor stream: see common.js
    // --- WEB AUDIO API (BIOFEEDBACK) ---
    let audioCtx = null;
    let audioEnabled = false;

        function toggleAudio() {
        if (!audioCtx) {
            audioCtx = new (window.AudioContext || window.webkitAudioContext)();
        }
        if (audioCtx.state === 'suspended') audioCtx.resume();
        audioEnabled = !audioEnabled;
        document.getElementById('audioBtn').innerText = audioEnabled ? "🔊 Biofeedback: ON" : "🔇 Biofeedback: OFF";
    }

    function playImpactClick(freq = 800) {
        if (!audioEnabled || !audioCtx) return;
        if (audioCtx.state === 'suspended') audioCtx.resume();  // mobile browsers suspend it (screen lock, tab switch)
        let osc = audioCtx.createOscillator();
        let gain = audioCtx.createGain();
        osc.type = 'sine';
        osc.frequency.setValueAtTime(freq, audioCtx.currentTime);
        gain.gain.setValueAtTime(0.3, audioCtx.currentTime);
        gain.gain.exponentialRampToValueAtTime(0.01, audioCtx.currentTime + 0.08);
        osc.connect(gain);
        gain.connect(audioCtx.destination);
        osc.start();
        osc.stop(audioCtx.currentTime + 0.08);
    }

    function playLostAlert() {
        if (!audioCtx) return;
        // Two descending tones: 880 Hz → 440 Hz, 150 ms each — clearly distinct from impact click.
        [880, 440].forEach((freq, i) => {
            let osc = audioCtx.createOscillator();
            let gain = audioCtx.createGain();
            let t = audioCtx.currentTime + i * 0.18;
            osc.type = 'square';
            osc.frequency.setValueAtTime(freq, t);
            gain.gain.setValueAtTime(0.25, t);
            gain.gain.exponentialRampToValueAtTime(0.01, t + 0.15);
            osc.connect(gain);
            gain.connect(audioCtx.destination);
            osc.start(t);
            osc.stop(t + 0.15);
        });
    }

    // --- STREAM & DSP PROCESSING ---
    const canvas = document.getElementById('chartPitch');
    const ctx = canvas.getContext('2d');

    // Sync canvas pixel buffer to its CSS display size whenever the layout changes
    // (orientation switch, fullscreen toggle, window resize).
    const canvasRO = new ResizeObserver(() => {
        const w = canvas.clientWidth;
        const h = canvas.clientHeight;
        if (w > 0 && h > 0 && (canvas.width !== w || canvas.height !== h)) {
            canvas.width  = w;
            canvas.height = h;
            drawPitchChart();
        }
    });
    canvasRO.observe(canvas);

    const maxHistory = nFrames(2000);  // chart: last 2 s
    let pitchLeftHistory  = new Array(maxHistory).fill(0);
    let pitchRightHistory = new Array(maxHistory).fill(0);
    let gYawHistory       = new Array(maxHistory).fill(0);

        // Values of the previous frame (…1) and of the frame before (…2 = 20 ms ago, see LAG)
        let prevGyroPitchLeft = 0.0,  prevGyroPitchLeft2 = 0.0;
        let prevGyroPitchRight = 0.0, prevGyroPitchRight2 = 0.0;
        // Foot angle (θ, + = toes up), ZERO offset, foot-flat accel and landing detection: FootSensor in common.js.
        // Both feet are mounted the same way (on the laces, button toward the toes) — no left/right sign flip.
        const footL = new FootSensor(), footR = new FootSensor();
        // The last few frames, so the windows that start at a landing also get the 100 ms the landing
        // detector needs to confirm it (see footRingSince)
        let footRing = [];
        const FOOT_RING_LEN = nFrames(160);
        function footRingSince(ms) { return footRing.filter(f => f.t >= ms); }

                let lastStepTimeLeft = 0;
                let lastStepTimeRight = 0;
                let lastActiveFoot = "";
                let leftWasOnGround = false, rightWasOnGround = false;
                let leftLandedAt = 0, rightLandedAt = 0;
                let lastPushTime = 0;

                let doubleStanceMs = 0;
        let currentStepOverlap = 0;
        let dsEpisodeStart = 0, dsEpisodeActive = false;
        let lastCompletedDsMs = 0, dsEpisodeEndTime = 0;
        let dsEpisodeGated = false; // true after timeout fires — blocks restart until next step clears it
        let peakDsThisStep = 0;    // max DS episode ms since last step event
        let lastStepTimestamp = Date.now();
        let stepDurationMs = 500; // Standard 500ms ~= 120 BPM
        let prevLeftOk = true, prevRightOk = true; // for sensor-lost alert
        // Foot without data: since when (0 = sending). footWarnDiv after 1 s, so a short gap does not flash.
        let leftOffSince = 0, rightOffSince = 0;
        const FOOT_OFF_WARN_MS = 1000;
        // -- delay ramp monitor (tempo-normalised weight transfer timing) --
        let delayMonActive = false, delayMonFoot = null, delayMonDir = null;
        let delayMonStartTime = 0, delayMonConsec = 0;
        // Tuned: 2 consecutive quiet samples 20 ms apart → 3 frames spanning the same 20 ms
        const DELAY_QUIET_FRAMES = LAG + 1;
        // One frame of the delay ramp monitor (t = frame time; also replayed over footRing from the contact)
        function delayMonFrame(t, monAz, monGy) {
            if (!delayMonActive) return;
            if (Math.abs(monAz - 1.0) < 0.15 && Math.abs(monGy) < 40) {
                delayMonConsec++;
            } else {
                delayMonConsec = 0;
            }
            let elapsed = t - delayMonStartTime;
            if (delayMonConsec >= DELAY_QUIET_FRAMES || elapsed >= 500) {
                delayMonActive = false;
                let rampMs   = delayMonConsec >= DELAY_QUIET_FRAMES ? elapsed : 500;
                let ratio    = rampMs / stepDurationMs;
                let isFwd    = (delayMonDir === "FORWARD");
                // Follower reacts to the lead — weight transfer is faster by design.
                // fwd: 6–30 % (was 12–38 %) | bwd: 10–40 % (was 18–50 %)
                let quickThr = isFwd ? (followerMode ? 0.06 : 0.12) : (followerMode ? 0.10 : 0.18);
                let lateThr  = isFwd ? (followerMode ? 0.30 : 0.38) : (followerMode ? 0.40 : 0.50);
                let dBadge = document.getElementById('delayBadge');
                if (dBadge) {
                    if (ratio < quickThr) {
                        dBadge.className = "badge badge-yellow"; dBadge.style.cssText = ""; dBadge.innerText = "QUICK";
                    } else if (currentLevel === 'intermediate' || ratio <= lateThr) {
                        dBadge.className = "badge badge-green";  dBadge.style.cssText = ""; dBadge.innerText = "DELAYED ✓";
                    } else {
                        dBadge.className = "badge badge-yellow"; dBadge.style.cssText = ""; dBadge.innerText = "LATE";
                    }
                }
            }
        }

                function tareFootAngles() {
                    // Feet: the live accel angle (not the CF angle, immune to gyro drift) becomes the
                    // flat-foot offset, and the CF restarts from it
                    footL.zero();
                    footR.zero();
                    // Also zero the pelvis sagittal tilt
                    pelvicPitchOffset   = tiltPitchDeg(lastPelvicVertP, lastPelvicSagP, lastPelvicLatP);
                    pelvicPitchSmoothed = 0;
                    // Zero the thorax poise (sagittal lean + lateral tilt) — one ZERO serves feet,
                    // pelvis & thorax, pressed in the natural dance-ready stance (NOT bolt-upright),
                    // consistent with the foot/pelvis baseline. Same sign convention as the poise formula below.
                    thoraxPitchOffset   = tiltPitchDeg(lastThoraxVertT, lastThoraxSagT, lastThoraxLatT);
                    thoraxRollOffset    = tiltRollDeg(lastThoraxVertT, lastThoraxSagT, lastThoraxLatT);
                    thoraxPitchSmoothed = 0;
                    thoraxRollSmoothed  = 0;
                    stackAvg            = 0;
        
            let btn = document.getElementById('tareBtn');
            btn.innerText = "📐 ZEROED! ✓";
            btn.style.background = "rgba(46, 160, 67, 0.8)";
            setTimeout(() => {
                btn.innerText = "📐 ZERO";
                btn.style.background = "rgba(0, 122, 255, 0.4)";
            }, 1500);
        }

                let smoothnessBuffer = [];
        let smoothnessAvg = 0;
        let airL = [], airR = [];  // per foot [lift-off, landing] of its recent swings (stance bar)
        // Hip rotation and left/right symmetry are rated per stride: from a landing to the next landing of the same
        // foot. A stride holds one swing of each foot; a fixed time window would often hold two of one foot and one of
        // the other and call that asymmetric.
        const STRIDE_MAX_MS = 2600, STRIDE_PAUSE_MS = 3000;  // longer = a pause, no stride / forget the old strides
        const STRIDE_KEEP = 8;       // one stride ends at every step, so 8 = the last 4 full strides
        const STRIDE_MIN_ASI = 4;    // symmetry needs at least this many
        const HIP_MIN_DEG = 4;       // hip rotation per stride; walking turns the pelvis about 8° (4° to each side)
        let strideRing = [], strideSum = { yaw: 0, n: 0, l: 0, r: 0 };  // running sums per frame
        let strideSteps = [], strideHip = [], strideAsi = [];
        function strideFrame(t, yawRate, pelvisOk, gL, gR) {
            if (pelvisOk) { strideSum.yaw += yawRate * FRAME_S; strideSum.n++; }
            strideSum.l += Math.abs(gL); strideSum.r += Math.abs(gR);
            strideRing.push({ t, ...strideSum });
            while (strideRing.length && t - strideRing[0].t > STRIDE_MAX_MS + 500) strideRing.shift();
            // standing: no hip rating
            const last = strideSteps[strideSteps.length - 1];
            if (strideHip.length && (!last || t - last.t > STRIDE_PAUSE_MS)) { strideHip = []; showHips(); }
        }
        function strideStep(foot, t, feetOk) {
            const prev = strideSteps[strideSteps.length - 1];
            if (prev && t - prev.t > STRIDE_PAUSE_MS) { strideSteps = []; strideHip = []; strideAsi = []; }
            strideSteps.push({ foot, t });
            if (strideSteps.length > 3) strideSteps.shift();
            const [a, b, c] = strideSteps;
            if (!c || a.foot === b.foot || b.foot === c.foot || c.t - a.t > STRIDE_MAX_MS) return;
            const w = strideRing.filter(f => f.t >= a.t && f.t <= c.t);
            if (w.length < 10) return;
            const f0 = w[0], f1 = w[w.length - 1], n = w.length - 1;
            const keep = (list, v) => { list.push(v); if (list.length > STRIDE_KEEP) list.shift(); };
            if (f1.n - f0.n >= 0.95 * n) {
                // yaw angle without its drift over the stride (gyro bias, turning with the figure): highest − lowest
                const slope = (f1.yaw - f0.yaw) / n, d = w.map((f, i) => f.yaw - slope * i);
                keep(strideHip, Math.max(...d) - Math.min(...d));
                showHips();
            }
            const l = f1.l - f0.l, r = f1.r - f0.r;
            if (feetOk && l + r > 0) { keep(strideAsi, 200 * (l - r) / (l + r)); showAsi(); }
        }
        const mean = list => list.reduce((x, y) => x + y, 0) / list.length;
        function showHips() {
            const el = document.getElementById('hipActBadge');
            if (!strideHip.length) { el.className = 'badge'; el.style.cssText = 'background:#1e272e;color:#8b949e;'; el.innerText = '— HIP'; return; }
            const deg = Math.round(mean(strideHip));  // rate what is shown
            el.style.cssText = '';
            el.className = 'badge ' + (deg >= HIP_MIN_DEG ? 'badge-green' : 'badge-yellow');
            el.innerText = (deg >= HIP_MIN_DEG ? '🌀 ACTIVE ' : 'STIFF HIPS ') + deg + '°';
        }
        function showAsi() {
            if (strideAsi.length < STRIDE_MIN_ASI) return;
            // signed mean: a side that alternates cancels out, a lasting difference stays
            const asi = Math.min(100, Math.round(Math.abs(mean(strideAsi)))), el = document.getElementById('asiBadge');
            document.getElementById('asiVal').innerText = asi + ' %';
            // Follower pattern is structurally more asymmetric (connection side, reactive timing).
            // Leader: ≤15 % SYMMETRIC, ≤35 % MINOR | Follower: ≤25 % SYMMETRIC, ≤40 % MINOR
            const sym = followerMode ? 25 : 15, minor = followerMode ? 40 : 35;
            el.style.cssText = '';
            el.className = 'badge ' + (asi <= sym ? 'badge-green' : 'badge-yellow');
            el.innerText = asi <= sym ? 'SYMMETRIC' : asi <= minor ? 'MINOR ASYM' : 'ASYMMETRIC';
        }
        let loadingSamples = []; let loadingActive = false; let loadingFoot = "";
        let rollSamples    = []; let rollActive    = false; let rollFoot    = "";
        let brushPending = false; let brushPendingTime = 0; let brushPendingFoot = "";
        // A soft first contact followed by a hard second one (the forefoot slapping down after the heel,
        // the heel dropping after the toes) is still a slammed foot. That jolt often comes AFTER the step
        // was confirmed: watch the landed foot until LATE_HARD_MS after the contact.
        const LATE_HARD_MS = 700;  // the hard jolt came 120–360 ms after the contact in slammed heel steps,
                                   // 530–620 ms when the forefoot slapped down after a soft heel
        let lateHard = null;  // { foot, until, theta } of the last soft step
        let heldLanding = null;  // { foot, landing }: the later of two landings confirmed in the same frame
        // After a pause the same foot may step again: the other foot just shifted without a detectable step.
        const ALT_PAUSE_MS = 1500;
        // A clear contact (impact, foot tilted) of the same foot is a real step: the step of the other foot in
        // between was missed (a short swing, e.g. the "&" of a triple step). Settling jolts are flat.
        const ALT_REAL_DEG = 15, ALT_REAL_MS = 600;

        // CF filter warmup — suppress step detection for 2 s after page load
        // while the complementary filter converges to the physical mount angle.
        const cfWarmupUntil = Date.now() + 2000;

        // Debug mode state
        let lastDirVal  = null;   // most recent direction decision value shown in debug row
        let lastDirSrc  = "θ";
        let debugMode   = false;

        // Push-off energy integrals — accumulated each frame while the heel is up (aYf < −0.15 g), reset
        // when that foot lands. Captures total angular impulse during push-off (°), complementing
        // instantaneous peak detection.
        let pushIntegralL = 0;
        let pushIntegralR = 0;

        // --- PELVIS METRICS STATE ---
        let aXPHistory     = new Array(nFrames(1000)).fill(0);  // rolling aXP — 1 s, for slot adherence
        let aZPDynHistory  = new Array(nFrames(1000)).fill(0);  // rolling (aZP−1) — 1 s, for vertical bounce
        let aHorizTHistory = new Array(nFrames(1000)).fill(0);  // rolling thorax horizontal accel magnitude — 1 s, for top-line quiet
        let gYawTimedBuf   = [];                      // {t, v} pairs — last 600ms, for hip-foot coupling
        let pelvicPitchOffset   = 0;                  // zeroed at ZERO press, sagittal tilt reference
        let pelvicPitchSmoothed = 0;                  // IIR-smoothed pelvis pitch deviation
        let lastPelvicSagP  = 0, lastPelvicVertP = 1.0, lastPelvicLatP = 0; // last known accel values for tare
        let thoraxPitchOffset = 0, thoraxRollOffset = 0;      // zeroed at ZERO press (standing tall/upright)
        let stackAvg = 0;                             // chest − pelvis pitch, averaged over about 3 s
        let thoraxPitchSmoothed = 0, thoraxRollSmoothed = 0;  // IIR-smoothed thorax pitch/roll deviation
        let lastThoraxSagT = 0, lastThoraxVertT = 1.0, lastThoraxLatT = 0; // last accel values for tare

        // Gravity-referenced tilt angles that do not leak into each other: pitch depends only on the
        // sagittal component and roll only on the lateral one. The naive atan2(sag, vert) grows when
        // the sensor also rolls (roll shrinks vert): with the thorax resting ~35° inclined, a pure side
        // bend read as ~8° forward lean (POISE + PIKING false alarms), and a deep hip hinge (vert < 0)
        // made atan2(lat, vert) jump to ~170° roll. Measured on hardware 2026-12-07.
        function tiltPitchDeg(vert, sag, lat) { return Math.atan2(sag, Math.hypot(vert, lat)) * (180 / Math.PI); }
        function tiltRollDeg(vert, sag, lat)  { return Math.atan2(lat, Math.hypot(vert, sag)) * (180 / Math.PI); }

        // --- Grounding metrics state ---
        let prevAVertP_g = 1.0, prevAVertP_g2 = 1.0;  // pelvis vertical accel 1 and 2 frames ago
        let sdrActive = false, sdrStartTime = 0, sdrFootJerk = 0, sdrPelvisJerkPeak = 0;
        let pdActive = false, pdStartTime = 0, pdMinAz = 2.0, pdMinTime = 0;
        // rsmPrevGPitch = the active foot's gPitch over the last LAG frames (oldest first), since impact
        let rsmActive = false, rsmStartTime = 0, rsmActiveFoot = "L", rsmSum = 0, rsmCount = 0, rsmPrevGPitch = [];

        let anchorSettleActive       = false;            // true while collecting post-anchor pelvis window
        let anchorSettleStartTime    = 0;
        let anchorSettleLastTrigger  = 0;              // updated on each backward step; evaluates 500ms after the LAST backward step
        let anchorSettleHoldUntil    = 0;              // score stays visible until this time; no new MEASURING triggers during hold
        let anchorSettleBwdCount     = 0;              // consecutive backward steps in current window; evaluation only if >= 3 (anchor triple)
        let anchorWindowMs          = 500;            // Ball→Heel window: tempo-adaptive, capped 280–900 ms (1.05× step)
        let anchorSettleWindowMs    = 400;            // tempo-adaptive, updated on each BWD trigger — see below
        let anchorSettleEvalCount   = 0;              // debug: increments each time the evaluation block is entered
        let anchorSettleLastScore   = -1;             // debug: last computed score (-1 = no score yet)
        let anchorSettleSamples   = { aSagP: [], gYawP: [], aLatP: [] };

        // Hitch & Go detection — brief foot lift on recently-placed foot
        // Ball-to-Heel anchor progression — foot θ during anchor window
        let anchorThetaActive = false, anchorThetaFoot = '', anchorThetaStart = 0;
        let anchorThetaSamples = [];
        let anchorThetaAtTrigger = 0;  // T-1 snapshot: actual foot angle at impact, pre-reset
        // Heel-to-Ball forward progression — foot θ during forward step window
        let heelBallActive = false, heelBallFoot = '', heelBallStart = 0, heelBallWindowMs = 500;
        let heelBallSamples = [];

        // --- DIAGNOSTICS: real stream rate + raw snapshot recording ---
        // Developer tool (shown via /solo?dev=1). Measures the ACTUAL interval between arriving pushes
        // and records every sample as CSV, so thresholds can later be re-tuned offline against the same
        // recordings. ONE ROW PER 100 Hz FRAME. Columns: t_ms (arrival of the push), poll_dt_ms (interval
        // to the previous push; 0 on the push's 2nd… frame), stream_err (reconnects + processing
        // exceptions since start), proc_ms (time the dashboard spent on the whole push), fi (frame index
        // within the push), f_ms (master time of the frame), then all push fields — the IMU fields with
        // the frame's values — incl. the master's rx*/ls*/hd*/dp* rates and its "ms"/"seq" stamps.
        // Last column "events": what the page did on that frame, entries separated by " | ":
        //   STEP R θ=12° 45g/s (impact)  an accepted step: foot, angle, jerk, landing kind
        //   TONE / TONE(audio off)       the hard-landing tone (SLAM / JAM / HARD IMPACT) was triggered
        //   strike=HEEL STRIKE ✓ …       every change of a step-card badge (dir, strike, jerk, push, load,
        //                                roll, delay, rsmooth, ballheel, heelball); the first row lists all
        // So a recording shows which badges a step really got, without writing them down while dancing.
        let pollLastT = 0, pollWinStart = 0, pollCount = 0, pollHz = 0, fetchErrCount = 0;
        let logActive = false, logRows = [], logKeys = null, logStartT = 0;
        let logEvt = '', logFrameEvts = [], logBadgePrev = {};
        const LOG_BADGES = { dir: 'dirBadge', strike: 'strikeBadge', jerk: 'jerkVal', push: 'powerBadge', load: 'loadBadge',
                             roll: 'rollBadge', delay: 'delayBadge', rsmooth: 'rollSmoothBadge', ballheel: 'ballHeelBadge',
                             heelball: 'heelBallBadge' };
        function logNote(s) { if (logActive) logEvt += (logEvt ? ' | ' : '') + s; }
        // After each frame: the badge changes (textContent: no layout pass) and the notes → logFrameEvts[i]
        function logFrameDone() {
            for (const [k, id] of Object.entries(LOG_BADGES)) {
                const el = document.getElementById(id);
                const txt = el ? el.textContent.trim() : '';
                if (txt !== logBadgePrev[k]) { logBadgePrev[k] = txt; logNote(k + '=' + txt); }
            }
            logFrameEvts.push(logEvt.replace(/[,"\r\n]/g, ' '));
            logEvt = '';
        }
        const LOG_MAX_ROWS = 60000; // ≈ 10 min at 100 frames/s — auto-stop to bound phone memory
        const FRAME_KEY_INDEX = Object.fromEntries(FRAME_KEYS.map((k, i) => [k, i]));

        function notePoll(data, t, procMs) {
            const dtMs = pollLastT ? t - pollLastT : 0;
            pollLastT = t;
            if (!pollWinStart) pollWinStart = t;
            pollCount++;
            if (t - pollWinStart >= 1000) {
                pollHz = pollCount * 1000 / (t - pollWinStart);
                pollCount = 0; pollWinStart = t;
                updateLogBtn();
            }
            if (logActive) {
                if (!logKeys) logKeys = Object.keys(data).filter(k => k !== 'f' && k !== 'f0');
                const cell = v => v === true ? 1 : v === false ? 0 : (v ?? '');
                const frames = Array.isArray(data.f) ? data.f : null;
                const n = frames ? frames.length : 1;
                for (let i = 0; i < n; i++) {
                    const vals = logKeys.map(k => {
                        const j = FRAME_KEY_INDEX[k];
                        return cell(frames && j !== undefined ? frames[i][j] : data[k]);
                    });
                    const fMs = frames ? data.f0 + i * FRAME_MS : data.ms;
                    logRows.push((t - logStartT).toFixed(1) + ',' + (i ? 0 : dtMs).toFixed(1) + ',' + fetchErrCount + ',' +
                                 procMs.toFixed(1) + ',' + i + ',' + (fMs ?? '') + ',' + vals.join(',') + ',' + (logFrameEvts[i] ?? ''));
                }
                if (logRows.length >= LOG_MAX_ROWS) toggleLog();
            }
        }

        function updateLogBtn() {
            const btn = document.getElementById('logBtn');
            if (!btn || btn.style.display === 'none') return;
            const hz = pollHz.toFixed(1) + ' Hz';
            btn.innerText = logActive ? '⏹ ' + hz + ' · ' + logRows.length : '⏺ LOG · ' + hz;
        }

        function toggleLog() {
            const btn = document.getElementById('logBtn');
            if (!logActive) {
                logActive = true; logRows = []; logKeys = null; logStartT = performance.now(); fetchErrCount = 0;
                logEvt = ''; logBadgePrev = {};
                if (btn) btn.style.background = 'rgba(220,20,60,0.75)';
                updateLogBtn();
                return;
            }
            logActive = false;
            if (btn) btn.style.background = 'rgba(80,80,80,0.5)';
            updateLogBtn();
            if (!logRows.length || !logKeys) return;
            const csv = 't_ms,poll_dt_ms,stream_err,proc_ms,fi,f_ms,' + logKeys.join(',') + ',events\n' + logRows.join('\n') + '\n';
            logRows = [];
            const url = URL.createObjectURL(new Blob([csv], { type: 'text/csv' }));
            const a = document.createElement('a');
            a.href = url;
            a.download = 'wcs-data-' + new Date().toISOString().replace(/[:.]/g, '-') + '.csv';
            document.body.appendChild(a);
            a.click();
            setTimeout(() => { document.body.removeChild(a); URL.revokeObjectURL(url); }, 100);
        }

        // One DSP step per 100 Hz frame (see forEachFrame); frameMs = master time of the frame
        function onSensorData(data, frameMs) {
                    let dt = frameDt(frameMs);     // real time since the previous frame (s)
                    let now = streamTime(frameMs); // sample time: master clock mapped onto Date.now()

                    // Feet: gPitch + = toes up. aZL/aYL are set to the foot-flat frame below (FootSensor).
                    let gPitchL = data.lG   ?? 0;
                    let gRollL  = data.lGr  ?? 0;
                    let gPitchR = data.rG   ?? 0;
                    let gRollR  = data.rGr  ?? 0;
                    let leftOk   = data.lOk === true;
                    let rightOk  = data.rOk === true;
                    let pelvicOk = data.pOk === true;
                    let thoraxOk = data.tOk === true;

                    // Battery warning: show blinking overlay if any active sensor ≤ 20%
                    { const BATT_WARN = 20;
                      let warns = [];
                      if ((data.mBatt??0) > 0 && data.mBatt <= BATT_WARN) warns.push('Master ' + data.mBatt + '%');
                      if (leftOk  && (data.lBatt??0) > 0 && data.lBatt <= BATT_WARN) warns.push('L ' + data.lBatt + '%');
                      if (rightOk && (data.rBatt??0) > 0 && data.rBatt <= BATT_WARN) warns.push('R ' + data.rBatt + '%');
                      if (pelvicOk&& (data.pBatt??0) > 0 && data.pBatt <= BATT_WARN) warns.push('Pelvis ' + data.pBatt + '%');
                      if (thoraxOk&& (data.tBatt??0) > 0 && data.tBatt <= BATT_WARN) warns.push('Thorax ' + data.tBatt + '%');
                      if (data.hOk && (data.hBatt??0) > 0 && data.hBatt <= BATT_WARN) warns.push('Hand ' + data.hBatt + '%');
                      let wDiv = document.getElementById('battWarnDiv');
                      if (wDiv) { if (warns.length) { wDiv.innerText = '⚡ LOW BATTERY: ' + warns.join(' · '); wDiv.style.display = 'block'; } else { wDiv.style.display = 'none'; } }
                    }

                    // Sensor-lost alert: play descending tone on offline transition
                    if (!leftOk  && prevLeftOk)  playLostAlert();
                    if (!rightOk && prevRightOk) playLostAlert();
                    prevLeftOk  = leftOk;
                    prevRightOk = rightOk;

                    // Foot without data (offline, or never connected — the lost tone above only fires on a
                    // drop): steady note. Steps then come from the other foot alone (no alternation guard).
                    if (leftOk)  leftOffSince  = 0; else if (!leftOffSince)  leftOffSince  = now;
                    if (rightOk) rightOffSince = 0; else if (!rightOffSince) rightOffSince = now;
                    { const off = [];
                      if (leftOffSince  && now - leftOffSince  >= FOOT_OFF_WARN_MS) off.push('LEFT');
                      if (rightOffSince && now - rightOffSince >= FOOT_OFF_WARN_MS) off.push('RIGHT');
                      const fDiv = document.getElementById('footWarnDiv');
                      if (fDiv) {
                          if (off.length) {
                              fDiv.innerText = '⚠ NO DATA: ' + off.join(' + ') + ' FOOT' + (off.length === 1 ? ' — steps from one foot only' : '');
                              fDiv.style.display = 'block';
                          } else fDiv.style.display = 'none';
                      } }
                    let gPitchP  = data.pG   ?? 0;
                    let aVertP   = data.pA   ?? 1.0;   // accel_z = vertical  (+1.0g at rest)
                    let aSagP    = data.pAy  ?? 0.0;   // accel_y = sagittal  (anterior-posterior)
                    let gYawP    = data.pYaw ?? 0;
                    let aLatP    = data.pAx  ?? 0.0;   // accel_x = lateral
                    let aVertT   = data.tA   ?? 1.0;   // thorax vertical (+1.0g at rest)
                    let aSagT    = data.tAy  ?? 0.0;   // thorax sagittal (anterior-posterior lean)
                    let aLatT    = data.tAx  ?? 0.0;   // thorax lateral (side tilt)

                                        // 1. Live Pitch Curve Buffer — low-pass filtered (α=0.25 per 20 ms) to suppress vibration noise
                    const LP_ALPHA = emaAlpha(0.25);
                    let filtL = pitchLeftHistory[pitchLeftHistory.length  - 1] * (1 - LP_ALPHA) + gPitchL * LP_ALPHA;
                    let filtR = pitchRightHistory[pitchRightHistory.length - 1] * (1 - LP_ALPHA) + gPitchR * LP_ALPHA;
                    pitchLeftHistory.shift();  pitchLeftHistory.push(filtL);
                    pitchRightHistory.shift(); pitchRightHistory.push(filtR);
                    gYawHistory.shift(); gYawHistory.push(pelvicOk ? gYawP : 0);

                    // Foot angle (complementary filter), foot-flat accel, jerk and landing detection (common.js).
                    // A landing comes back ~100 ms after the contact, once it is confirmed (FootLandingDetector).
                    let landL = footL.update(leftOk,  now, dt, gPitchL, data.lAx ?? 0, data.lAy ?? 0, data.lA ?? 1);
                    let landR = footR.update(rightOk, now, dt, gPitchR, data.rAx ?? 0, data.rAy ?? 0, data.rA ?? 1);
                    // Air phase of every confirmed landing (also ones the step guards below drop) for the stance bar
                    if (landL && landL.liftMs != null) airL.push([landL.liftMs, landL.ms]);
                    if (landR && landR.liftMs != null) airR.push([landR.liftMs, landR.ms]);
                    // From here on the feet's aZ/aY are in the foot-flat frame (aZ ≈ 1 g standing flat,
                    // aY + = toes up), as the stance and loading thresholds below were tuned
                    let aZL = footL.aZf, aYL = footL.aYf;
                    let aZR = footR.aZf, aYR = footR.aYf;

                    // Push-off energy integrals — plantarflexion while the heel is up (aY < −0.15 g ≈ 9°);
                    // reset when the foot lands (see step trigger block)
                    if (aYL < -0.15) pushIntegralL += Math.max(0, -gPitchL) * dt;
                    if (aYR < -0.15) pushIntegralR += Math.max(0, -gPitchR) * dt;

                    // --- CORE CARD VISIBILITY (shown if pelvis and/or thorax is online) ---
                    if (pelvicOk || thoraxOk) {
                        document.getElementById('pelvicCard').style.display = 'block';
                        document.getElementById('pelvicSpacer').style.display = 'none';
                        document.getElementById('main-layout').classList.add('core-online');
                    } else {
                        document.getElementById('pelvicCard').style.display = 'none';
                        document.getElementById('pelvicSpacer').style.display = '';
                        document.getElementById('main-layout').classList.remove('core-online');
                    }
                    { let pr = document.getElementById('pelvisRows'); if (pr) pr.style.display = pelvicOk ? '' : 'none';
                      let tr = document.getElementById('torsoRows');  if (tr) tr.style.display = thoraxOk ? '' : 'none'; }

                    // --- PELVIS METRICS (per frame) ---
                    if (pelvicOk) {

                        // Lateral Stability — variance of aXP over 1s
                        aXPHistory.shift(); aXPHistory.push(aLatP);
                        let aXMean = aXPHistory.reduce((a,b)=>a+b,0) / aXPHistory.length;
                        let aXVar  = aXPHistory.reduce((a,b)=>a+(b-aXMean)**2,0) / aXPHistory.length;
                        let slotBadge = document.getElementById('slotBadge');
                        if (slotBadge) {
                            if      (aXVar < 0.004)  { slotBadge.className = 'badge badge-green';  slotBadge.style.cssText = ''; slotBadge.innerText = 'STABLE'; }
                            else if (aXVar < 0.015)  { slotBadge.className = 'badge badge-yellow'; slotBadge.style.cssText = ''; slotBadge.innerText = 'SLIGHT SWAY'; }
                            else                     { slotBadge.className = 'badge badge-yellow';    slotBadge.style.cssText = ''; slotBadge.innerText = 'LATERAL SWAY'; }
                        }

                        // Vertical Bounce — variance of dynamic aZP (gravity removed) over 1s
                        aZPDynHistory.shift(); aZPDynHistory.push(aVertP - 1.0);
                        let aZMean = aZPDynHistory.reduce((a,b)=>a+b,0) / aZPDynHistory.length;
                        let aZVar  = aZPDynHistory.reduce((a,b)=>a+(b-aZMean)**2,0) / aZPDynHistory.length;
                        let bounceBadge = document.getElementById('bounceBadge');
                        if (bounceBadge) {
                            if      (aZVar < 0.006)  { bounceBadge.className = 'badge badge-green';  bounceBadge.style.cssText = ''; bounceBadge.innerText = 'GROUNDED'; }
                            else if (aZVar < 0.030)  { bounceBadge.className = 'badge badge-yellow'; bounceBadge.style.cssText = ''; bounceBadge.innerText = 'SLIGHT BOUNCE'; }
                            else                     { bounceBadge.className = 'badge badge-yellow';    bounceBadge.style.cssText = ''; bounceBadge.innerText = 'BOUNCY'; }
                        }

                        // Pelvic Tilt — sagittal angle from accel, IIR-smoothed, zeroed at ZERO press
                        lastPelvicSagP  = aSagP;
                        lastPelvicVertP = aVertP;
                        lastPelvicLatP  = aLatP;
                        let pelvicPitchRaw = tiltPitchDeg(aVertP, aSagP, aLatP) - pelvicPitchOffset;
                        pelvicPitchSmoothed += (pelvicPitchRaw - pelvicPitchSmoothed) * emaAlpha(0.08);
                        let tiltBadge = document.getElementById('pelvicTiltBadge');
                        if (tiltBadge) {
                            let t = pelvicPitchSmoothed;
                            if      (Math.abs(t) <= 6) { tiltBadge.className = 'badge badge-green';  tiltBadge.style.cssText = ''; tiltBadge.innerText = 'ALIGNED'; }
                            else if (t >  6 && t <= 12){ tiltBadge.className = 'badge badge-yellow'; tiltBadge.style.cssText = ''; tiltBadge.innerText = 'SLIGHT ARCH'; }
                            else if (t > 12)           { tiltBadge.className = 'badge badge-yellow';    tiltBadge.style.cssText = ''; tiltBadge.innerText = 'LORDOSIS ⚠'; }
                            else                       { tiltBadge.className = 'badge badge-yellow'; tiltBadge.style.cssText = ''; tiltBadge.innerText = 'TUCKED'; }
                        }

                        // Hip-Foot Coupling timed ring — {t, v} pairs, 600ms window
                        gYawTimedBuf.push({ t: now, v: Math.abs(gYawP) });
                        while (gYawTimedBuf.length > 0 && now - gYawTimedBuf[0].t > 600) gYawTimedBuf.shift();

                        // Anchor Settle — collect samples only (timer evaluation is outside pelvicOk to survive brief sensor dropouts)
                        if (anchorSettleActive) {
                            anchorSettleSamples.aSagP.push(aSagP);
                            anchorSettleSamples.gYawP.push(Math.abs(gYawP));
                            anchorSettleSamples.aLatP.push(aLatP);
                        }
                    }

                    // --- THORAX / POISE METRICS (per frame) ---
                    // Pitch & roll are gravity-referenced (drift-free); no yaw used here.
                    // Thresholds are PROVISIONAL — video-derived priors from advanced/all-star
                    // dancers, loosened slightly for non-expert users; to be sensor-validated later.
                    // ZERO is pressed in the natural dance-ready stance (same as feet/pelvis), so
                    // Poise is SYMMETRIC (0 = your working posture; forward/back are both deviations).
                    // Stack stays asymmetric (more room forward: normal dancing already reads up to 9°).
                    // Sign: the thorax firmware sends body-frame axes (tAy + = forward lean), so no negation.
                    if (thoraxOk) {
                        lastThoraxSagT = aSagT; lastThoraxVertT = aVertT; lastThoraxLatT = aLatT;

                        // Poise — sagittal chest lean, zeroed at ZERO press (dance-ready neutral)
                        // Forward lean → positive (body-frame tAy from the thorax firmware)
                        let thoraxPitchRaw = tiltPitchDeg(aVertT, aSagT, aLatT) - thoraxPitchOffset;
                        thoraxPitchSmoothed += (thoraxPitchRaw - thoraxPitchSmoothed) * emaAlpha(0.08);
                        let poiseBadge = document.getElementById('thoraxPoiseBadge');
                        if (poiseBadge) {
                            let t = thoraxPitchSmoothed; // deviation from dance-ready neutral (+ forward)
                            if      (Math.abs(t) <= 7)   { poiseBadge.className = 'badge badge-green';  poiseBadge.style.cssText = ''; poiseBadge.innerText = 'UPRIGHT ✓'; }
                            else if (t > 7 && t <= 13)   { poiseBadge.className = 'badge badge-yellow'; poiseBadge.style.cssText = ''; poiseBadge.innerText = 'SLIGHT LEAN'; }
                            else if (t > 13)             { poiseBadge.className = 'badge badge-yellow';    poiseBadge.style.cssText = ''; poiseBadge.innerText = 'SLOUCHING ⚠'; }
                            else if (t >= -13)           { poiseBadge.className = 'badge badge-yellow'; poiseBadge.style.cssText = ''; poiseBadge.innerText = 'LEANING BACK'; }
                            else                         { poiseBadge.className = 'badge badge-yellow';    poiseBadge.style.cssText = ''; poiseBadge.innerText = 'LEANING BACK ⚠'; }
                        }

                        // Level — lateral tilt of the torso, zeroed at ZERO press
                        let thoraxRollRaw = tiltRollDeg(aVertT, aSagT, aLatT) - thoraxRollOffset;
                        thoraxRollSmoothed += (thoraxRollRaw - thoraxRollSmoothed) * emaAlpha(0.08);
                        let rollBadge = document.getElementById('thoraxRollBadge');
                        if (rollBadge) {
                            let r = Math.abs(thoraxRollSmoothed);
                            if      (r <= 6)  { rollBadge.className = 'badge badge-green';  rollBadge.style.cssText = ''; rollBadge.innerText = 'LEVEL ✓'; }
                            else if (r <= 11) { rollBadge.className = 'badge badge-yellow'; rollBadge.style.cssText = ''; rollBadge.innerText = 'SLIGHT TILT'; }
                            else              { rollBadge.className = 'badge badge-yellow';    rollBadge.style.cssText = ''; rollBadge.innerText = 'TILTED ⚠'; }
                        }

                        // Top-Line Quiet — variance of horizontal (dynamic) accel over 1s, tempo-adaptive
                        // (faster tempo → more foot-impact micro-motion tolerated, so the ceiling scales up)
                        let horizMagT = Math.sqrt(aSagT * aSagT + aLatT * aLatT);
                        aHorizTHistory.shift(); aHorizTHistory.push(horizMagT);
                        let hMeanT = aHorizTHistory.reduce((a, b) => a + b, 0) / aHorizTHistory.length;
                        let hVarT  = aHorizTHistory.reduce((a, b) => a + (b - hMeanT) ** 2, 0) / aHorizTHistory.length;
                        let quietBadge = document.getElementById('thoraxQuietBadge');
                        if (quietBadge) {
                            let tlScale = 500 / Math.max(400, stepDurationMs); // 1.0 @120BPM, up to 1.25 fast, <1 slow
                            let tlQuiet = 0.010 * tlScale;
                            let tlSome  = 0.035 * tlScale;
                            if      (hVarT < tlQuiet) { quietBadge.className = 'badge badge-green';  quietBadge.style.cssText = ''; quietBadge.innerText = 'QUIET ✓'; }
                            else if (hVarT < tlSome)  { quietBadge.className = 'badge badge-yellow'; quietBadge.style.cssText = ''; quietBadge.innerText = 'SOME MOTION'; }
                            else                      { quietBadge.className = 'badge badge-yellow';    quietBadge.style.cssText = ''; quietBadge.innerText = 'RESTLESS ⚠'; }
                        }

                        // Torso–Pelvis Stack — requires both sensors; separates whole-body lean from breaking at the waist
                        let flexBadge = document.getElementById('thoraxFlexBadge');
                        if (flexBadge) {
                            if (pelvicOk) {
                                // >0 = chest folds forward relative to pelvis (pike). A posture, not a moment: time constant 3 s.
                                // Normal dancing reads up to 9°, leaning forward on purpose 12° and more
                                stackAvg += (thoraxPitchSmoothed - pelvicPitchSmoothed - stackAvg) * emaAlpha(0.0067);
                                let flex = stackAvg;
                                if      (flex >= -5 && flex <= 10) { flexBadge.className = 'badge badge-green';  flexBadge.style.cssText = ''; flexBadge.innerText = 'STACKED ✓'; }
                                else if (flex > 10 && flex <= 15) { flexBadge.className = 'badge badge-yellow'; flexBadge.style.cssText = ''; flexBadge.innerText = 'PIKING'; }
                                else if (flex > 15)               { flexBadge.className = 'badge badge-yellow';    flexBadge.style.cssText = ''; flexBadge.innerText = 'PIKING ⚠'; }
                                else if (flex >= -10)             { flexBadge.className = 'badge badge-yellow'; flexBadge.style.cssText = ''; flexBadge.innerText = 'OPENING'; }
                                else                              { flexBadge.className = 'badge badge-yellow';    flexBadge.style.cssText = ''; flexBadge.innerText = 'OPENING ⚠'; }
                            } else {
                                flexBadge.className = 'badge'; flexBadge.style.cssText = 'background:#1e272e;color:#8b949e;'; flexBadge.innerText = '—';
                            }
                        }
                    }

                    // Timer evaluation outside pelvicOk — survives brief sensor dropouts
                    if (anchorSettleActive && now - anchorSettleLastTrigger >= anchorSettleWindowMs) {
                        anchorSettleActive = false;
                        anchorSettleEvalCount++;
                        if (anchorSettleBwdCount >= 1) {
                            let n = anchorSettleSamples.aSagP.length;
                            if (n >= nFrames(60)) {
                                let half = Math.floor(n / 2);
                                let earlyAY  = anchorSettleSamples.aSagP.slice(0, half);
                                let lateAY   = anchorSettleSamples.aSagP.slice(half);
                                let earlyYaw = anchorSettleSamples.gYawP.slice(0, half);
                                let lateYaw  = anchorSettleSamples.gYawP.slice(half);
                                let earlyRMS = Math.sqrt(earlyAY.reduce((a,b)=>a+b*b,0) / earlyAY.length);
                                let lateRMS  = Math.sqrt(lateAY.reduce((a,b)=>a+b*b,0)  / lateAY.length);
                                let settlingRatio = earlyRMS / (lateRMS + 0.01);
                                let decelScore = Math.min(1, Math.max(0, (settlingRatio - 1.0) / 1.5));
                                let earlyYawRMS = Math.sqrt(earlyYaw.reduce((a,b)=>a+b*b,0) / earlyYaw.length);
                                let lateYawRMS  = Math.sqrt(lateYaw.reduce((a,b)=>a+b*b,0)  / lateYaw.length);
                                let yawRatio     = earlyYawRMS / (lateYawRMS + 0.5);
                                let yawDampScore = Math.min(1, Math.max(0, (yawRatio - 1.0) / 1.5));
                                let lateYawM    = lateYaw.reduce((a,b)=>a+b,0) / lateYaw.length;
                                let lateYawVar  = lateYaw.reduce((a,b)=>a+(b-lateYawM)**2,0) / lateYaw.length;
                                let stabilScore = Math.max(0, 1 - lateYawVar / 400);
                                let anchorScore = Math.round((decelScore * 0.35 + yawDampScore * 0.35 + stabilScore * 0.30) * 100);
                                anchorSettleLastScore = anchorScore;
                                let ab = document.getElementById('anchorSettleBadge');
                                if (ab) {
                                    if      (anchorScore >= 50) { ab.className = 'badge badge-green';  ab.style.cssText = ''; ab.innerText = 'ANCHORED (' + anchorScore + ')'; }
                                    else if (anchorScore >= 30) { ab.className = 'badge badge-yellow'; ab.style.cssText = ''; ab.innerText = 'SETTLING (' + anchorScore + ')'; }
                                    else                        { ab.className = 'badge badge-yellow';    ab.style.cssText = ''; ab.innerText = 'UNSTABLE (' + anchorScore + ')'; }
                                }
                                let earlyLat = anchorSettleSamples.aLatP.slice(0, half);
                                let lateLat  = anchorSettleSamples.aLatP.slice(half);
                                let earlyLatPeak = Math.max(...earlyLat.map(v => Math.abs(v)));
                                let lateLatMean  = lateLat.reduce((a,b) => a+b, 0) / lateLat.length;
                                let lateLatVar   = lateLat.reduce((a,b) => a + (b - lateLatMean)**2, 0) / lateLat.length;
                                let hse = document.getElementById('hipSettleBadge');
                                if (hse) {
                                    hse.style.cssText = '';
                                    // Same order as the partner page: a swing above 0.30 g is OVERSWING even if the hold after it is calm
                                    if      (earlyLatPeak > 0.30)                              { hse.className = 'badge badge-yellow'; hse.innerText = 'OVERSWING ⚠'; }
                                    else if (earlyLatPeak > 0.10 && lateLatVar < 0.015)        { hse.className = 'badge badge-green';  hse.innerText = 'HIP SETTLE ✓'; }
                                    else if (earlyLatPeak > 0.05)                              { hse.className = 'badge badge-yellow'; hse.innerText = 'SLIGHT SETTLE'; }
                                    else                                                        { hse.className = 'badge badge-yellow';    hse.innerText = 'NO HIP SETTLE'; }
                                }
                                anchorSettleHoldUntil = now + 3000;
                            } else {
                                let ab = document.getElementById('anchorSettleBadge');
                                if (ab) { ab.className = 'badge'; ab.style.cssText = 'background:#1e272e;color:#8b949e;'; ab.innerText = '— ANCHOR'; }
                                anchorSettleHoldUntil = now + 3000; // hold to prevent immediate re-trigger
                            }
                        } else {
                            let ab = document.getElementById('anchorSettleBadge');
                            if (ab && ab.innerText === 'MEASURING...') { ab.className = 'badge'; ab.style.cssText = 'background:#1e272e;color:#8b949e;'; ab.innerText = '— ANCHOR'; }
                            anchorSettleHoldUntil = now + 3000; // hold even on walk-back cancel
                        }
                    }

                    // 2. STEP & HEEL/TOE-STRIKE DETECTION
                    // A step = a foot LANDING (FootLandingDetector in common.js), reported ~100 ms after the
                    // contact once confirmed. stepAt = time of the contact; the windows below start there and
                    // are back-filled from footRing.
                                        let triggerImpact = false;
                                        let activeFoot = "";
                                        let activeTheta = 0;
                                        let activeJerk = 0;
                                        let activeDirection = "FORWARD";
                                        let activeLanding = null;
                                        let stepAt = now;

                                                                                if (Date.now() < cfWarmupUntil) { landL = null; landR = null; heldLanding = null; }
                                                                                // A landing held back in the last frame (both feet confirmed at once) comes now
                                                                                if (heldLanding) {
                                                                                    if (heldLanding.foot === "L" && !landL) landL = heldLanding.landing;
                                                                                    else if (heldLanding.foot === "R" && !landR) landR = heldLanding.landing;
                                                                                    heldLanding = null;
                                                                                }
                                                                                let detectedFoot = null;
                                                                                // Both at once: the earlier contact now, the other one in the next frame
                                                                                if (landL && landR) {
                                                                                    detectedFoot = (landL.ms <= landR.ms) ? "L" : "R";
                                                                                    heldLanding = detectedFoot === "L" ? { foot: "R", landing: landR } : { foot: "L", landing: landL };
                                                                                }
                                                                                else if (landL) detectedFoot = "L";
                                                                                else if (landR) detectedFoot = "R";
                                                                                if (detectedFoot) { activeLanding = detectedFoot === "L" ? landL : landR; stepAt = activeLanding.ms; }

                                                                                // Global lockout: reject any step within 130 ms of the last confirmed step
                                                                                // (catches a cross-foot false landing right after a real one).
                                                                                if (detectedFoot !== null && (stepAt - lastStepTimestamp) < 130) detectedFoot = null;

                                                                                // Per-Foot cadence-aware lockout + Alternation Guard
                                                                                // Lockout = 55% of the last measured step period, clamped 180–320 ms.
                                                                                // At rest (stepDurationMs=500): 275 ms. At 160 BPM (375 ms): 206 ms. At 200 BPM (300 ms): 180 ms.
                                                                                // Feet must alternate (L→R→L or R→L→R). Same foot landing twice without
                                                                                // the other foot in between = settling jolt or vibration ghost.
                                                                                // Only while BOTH feet send: with one foot offline every step of the other
                                                                                // foot would be "same foot twice" and the badges would freeze after the first
                                                                                // step (footWarnDiv shows the missing foot).
                                                                                let clearContact = !!activeLanding && activeLanding.kind === "impact" && Math.abs(activeLanding.theta) >= ALT_REAL_DEG &&
                                                                                                   stepAt - lastStepTimestamp >= ALT_REAL_MS;
                                                                                let lockoutMs = Math.max(180, Math.min(320, stepDurationMs * 0.55));
                                                                                if (detectedFoot === "L") {
                                                                                    if (stepAt - lastStepTimeLeft < lockoutMs) {
                                                                                        detectedFoot = null; // hard lockout: too soon after last L event
                                                                                    } else {
                                                                                        lastStepTimeLeft = stepAt;
                                                                                        if (lastActiveFoot === "L" && rightOk && stepAt - lastStepTimestamp < ALT_PAUSE_MS && !clearContact) {
                                                                                            detectedFoot = null; // alternation guard: L→L without R in between
                                                                                        }
                                                                                    }
                                                                                } else if (detectedFoot === "R") {
                                                                                    if (stepAt - lastStepTimeRight < lockoutMs) {
                                                                                        detectedFoot = null; // hard lockout: too soon after last R event
                                                                                    } else {
                                                                                        lastStepTimeRight = stepAt;
                                                                                        if (lastActiveFoot === "R" && leftOk && stepAt - lastStepTimestamp < ALT_PAUSE_MS && !clearContact) {
                                                                                            detectedFoot = null; // alternation guard: R→R without L in between
                                                                                        }
                                                                                    }
                                                                                }

                                                                                // 3. Verified step: direction from the foot angle 20 ms before the contact
                                                                                // (θ + = toes up: heel first = forward, toes first = backward)
                                                                                if (detectedFoot) {
                                                                                    lastActiveFoot = detectedFoot;
                                                                                    triggerImpact = true;
                                                                                    activeFoot = detectedFoot;
                                                                                    activeTheta = Math.round(activeLanding.theta);
                                                                                    activeJerk = activeLanding.jerk * 4; // internal scale: |Δa| over 20 ms ÷ 0.005 s = 4 × g/s
                                                                                    // a forward step onto the ball points the toes down too: toeOff = it began with a toe-off
                                                                                    activeDirection = activeLanding.theta < 0 && !activeLanding.toeOff ? "BACKWARD" : "FORWARD";
                                                                                    if (detectedFoot === "L") pushIntegralL = 0;
                                                                                    else                      pushIntegralR = 0;
                                                                                }

                                        // --- Grounding: open measurement windows (from the contact, back-filled) ---
                                        if (triggerImpact) {
                                            const since = footRingSince(stepAt);
                                            if (pelvicOk) {
                                                sdrActive = true; sdrStartTime = stepAt; sdrFootJerk = activeJerk; sdrPelvisJerkPeak = 0;
                                                pdActive = true;  pdStartTime = stepAt;  pdMinAz = Infinity; pdMinTime = stepAt;
                                                for (const f of since) {
                                                    if (!f.pOk) continue;
                                                    sdrPelvisJerkPeak = Math.max(sdrPelvisJerkPeak, f.pJerk);
                                                    if (f.aVertP < pdMinAz) { pdMinAz = f.aVertP; pdMinTime = f.t; }
                                                }
                                            }
                                            rsmActive = true; rsmStartTime = stepAt; rsmActiveFoot = activeFoot;
                                            rsmSum = 0; rsmCount = 0;
                                            const gp = since.map(f => activeFoot === "L" ? f.gPitchL : f.gPitchR);
                                            rsmPrevGPitch = new Array(LAG).fill(gp.length ? gp[0] : (activeFoot === "L" ? gPitchL : gPitchR));
                                            for (const v of gp) { let d = v - rsmPrevGPitch.shift(); rsmSum += d * d; rsmCount++; rsmPrevGPitch.push(v); }
                                        }

                                        // 4. TERMINAL STANCE / PUSH-OFF DETECTION (Windlass Push-off from Trailing Foot)
                                        // Detection gate: heel up (foot-flat aY < −0.15 g, ≈ 9° toes down) while plantarflexing.
                                        // Two complementary signals: instantaneous peak (catches short explosive pushes) and the
                                        // rotation integral accumulated since the last landing (catches sustained slower drives).
                                        // One level only: the pitch rate of the foot follows the walking tempo, not the strength of the push.
                                        let   sfPush          = 500 / Math.max(400, stepDurationMs);
                                        const PUSH_DETECT     = Math.round(120 * sfPush);  // °/s
                                        const PUSH_INT_DETECT = 12;                        // °
                                        let pushPeakL = aYL < -0.15 ? -gPitchL : 0;
                                        let pushPeakR = aYR < -0.15 ? -gPitchR : 0;
                                        if (Math.max(pushPeakL, pushPeakR) >= PUSH_DETECT || Math.max(pushIntegralL, pushIntegralR) >= PUSH_INT_DETECT) lastPushTime = now;
                                        let powerBadge = document.getElementById('powerBadge');
                                        if (powerBadge) {
                                            if (now - lastPushTime < 400) {
                                                powerBadge.className = "badge badge-green";
                                                powerBadge.style.cssText = "";
                                                powerBadge.innerText = followerMode ? "↗ PUSH " + Math.round(Math.max(pushPeakL, pushPeakR)) + "°/s" : "↗ PUSH";
                                            } else {
                                                powerBadge.className = "badge";
                                                powerBadge.style.cssText = "background:#1e272e; color:#8b949e;";
                                                powerBadge.innerText = "— PUSH-OFF";
                                            }
                                        }

                                        // Wenn ein Schritt gelandet ist -> UI & Richtungsbewertung sofort aktualisieren
                    if (triggerImpact) {
                                                // Determine step duration t_step since last step; update cadence estimate for lockout
                        let currentStepDuration = Math.max(200, Math.min(1500, stepAt - lastStepTimestamp));
                        lastStepTimestamp = stepAt;
                        // EMA smooth — prevents single anomalous interval from corrupting DS% denominator.
                        // α=0.55 (new sample weight) — fast convergence on tempo changes.
                        stepDurationMs = Math.round(stepDurationMs * 0.45 + currentStepDuration * 0.55);
                        // Reset both landedAt — timed-exit clock starts fresh for both feet from the step event.
                        leftLandedAt = stepAt; rightLandedAt = stepAt;

                        let dirBadge = document.getElementById('dirBadge');
                        let badge = document.getElementById('strikeBadge');
                        
                        // Guard against accel transients during rapid direction changes (e.g. 107° spike in v4 analysis).
                        // No valid WCS step angle exceeds ±45° — values outside that range are sensor artefacts.
                        activeTheta = Math.max(-45, Math.min(45, activeTheta));

                        // Reset debug source — overwritten below if dθ window fires.
                        lastDirVal = null;  lastDirSrc = "θ";

                        // Ambiguous zone (0° < θ < +10°): resolve direction from pitch-angle trend before the contact
                        // (θ 40 ms before minus θ 180 ms before, see FootSensor).
                        // Negative θ already confirms plantarflexion → BACKWARD, no trend check needed.
                        // Forward step: foot dorsiflexes during swing → θ rises → positive trend.
                        // Backward step: foot plantarflexes during swing → θ falls → negative trend.
                        if (activeTheta > 0 && activeTheta < 10 && !activeLanding.toeOff) {
                            let thetaTrend = activeLanding.trend;
                            if (thetaTrend !== null) {
                                let trendThr = activeTheta > 5 ? 0.5 : 0.8;
                                if      (thetaTrend >  trendThr) activeDirection = "FORWARD";
                                else if (thetaTrend < -trendThr) activeDirection = "BACKWARD";
                                else                        activeDirection = "AMBIGUOUS";
                                lastDirVal = thetaTrend;  lastDirSrc = "dθ";
                            } else {
                                activeDirection = "AMBIGUOUS"; // buffer not yet warm
                                lastDirSrc = "dθ?";
                            }
                        }

                        // Update debug display (per-step values)
                        { let el = document.getElementById('dbgDirVal');
                          let sr = document.getElementById('dbgDirSrc');
                          if (el) el.innerText = lastDirVal !== null ? lastDirVal.toFixed(1) + "°" : "—";
                          if (sr) sr.innerText = "[" + lastDirSrc + "]"; }


                        document.getElementById('jerkVal').innerText = Math.round(activeJerk / 4); // ÷4: internal scale → g/s

                                                // Direction badge: reliable only at θ-zone extremes, or after a toe-off (forward onto the ball)
                                                if (activeTheta >= 6 || activeLanding.toeOff) {
                                                    dirBadge.innerText = followerMode ? "➡ FWD " + activeTheta + "°" : "➡ FWD";
                                                    dirBadge.style.background = "#1f6beb";
                                                } else if (activeTheta < -6) {
                                                    dirBadge.innerText = followerMode ? "⬅ BWD " + activeTheta + "°" : "⬅ BWD";
                                                    dirBadge.style.background = "#a371f7";
                                                } else {
                                                    dirBadge.innerText = followerMode ? "— " + activeTheta + "°" : "—";
                                                    dirBadge.style.background = "#555";
                                                }

                                                // Strike badge: landing quality, direction-agnostic
                                                // (heel first reaches less g/s than toes first / flat for the same force: own limit)
                                                const hardGs = activeTheta >= 6 ? IMPACT_HARD_GS : IMPACT_HARD_TOE_GS;
                                                badge.style.cssText = "";
                                                if (activeTheta >= 6) {
                                                    if (activeJerk > hardGs * 4) {
                                                        badge.className = "badge badge-red";    badge.innerText = "HEEL SLAM ⚠";
                                                    } else {
                                                        badge.className = "badge badge-green";  badge.innerText = "HEEL STRIKE ✓";
                                                    }
                                                } else if (activeTheta < -6) {
                                                    if (activeJerk > hardGs * 4) {
                                                        badge.className = "badge badge-red";    badge.innerText = "TOE JAM ⚠";
                                                    } else {
                                                        badge.className = "badge badge-green";  badge.innerText = "TOE-FIRST ✓";
                                                    }
                                                } else {
                                                    // Ambiguous zone: quality only (flat steps). Internal values are 4× g/s (see IMPACT_HARD_GS)
                                                    if (activeJerk > hardGs * 4) {
                                                        badge.className = "badge badge-red";    badge.innerText = "HARD IMPACT ⚠";
                                                    } else if (activeJerk > IMPACT_MODERATE_GS * 4) {
                                                        badge.className = "badge badge-yellow"; badge.innerText = "MODERATE";
                                                    } else {
                                                        badge.className = "badge badge-green";  badge.innerText = "SOFT ✓";
                                                    }
                                                    brushPending = true; brushPendingTime = stepAt; brushPendingFoot = activeFoot;
                                                    // The heel contact may already lie in the 100 ms before the step was confirmed
                                                    for (const f of footRingSince(stepAt)) {
                                                        if (brushPending && (activeFoot === "L" ? f.aZL : f.aZR) > 1.05 && (activeFoot === "L" ? f.thAccL : f.thAccR) > 8) {
                                                            brushPending = false;
                                                            badge.className = "badge badge-green"; badge.style.cssText = ""; badge.innerText = "BRUSH+HEEL";
                                                            dirBadge.innerText = "➡ FWD"; dirBadge.style.background = "#1f6beb";
                                                        }
                                                    }
                                                }

                        // Hip-Foot Coupling — compare when pelvis gYaw peaked vs foot impact time
                        // leadMs = ms since peak: large = hips moved well before foot landed (leads)
                        if (pelvicOk && gYawTimedBuf.length >= 3) {
                            let peak = gYawTimedBuf.reduce((a,b) => b.v > a.v ? b : a);
                            let leadMs = stepAt - peak.t;
                            let hfBadge = document.getElementById('hipFootBadge');
                            if (hfBadge) {
                                if      (leadMs > 100) { hfBadge.className = 'badge badge-green';  hfBadge.style.cssText = ''; hfBadge.innerText = 'HIP LEADS'; }
                                else if (leadMs > 40)  { hfBadge.className = 'badge badge-yellow'; hfBadge.style.cssText = ''; hfBadge.innerText = 'IN SYNC'; }
                                else                   { hfBadge.className = 'badge badge-yellow';    hfBadge.style.cssText = ''; hfBadge.innerText = 'HIP LAGS'; }
                            }
                        }

                        // Anchor Settle — AMBIGUOUS steps extend the window only within the first 2000ms (anchor triple duration at 60BPM)
                        // After 2000ms the timer fires naturally; this prevents walk-steps classified as AMBIGUOUS from locking the window open indefinitely
                        if (anchorSettleActive && pelvicOk && activeDirection === "AMBIGUOUS") {
                            if (stepAt - anchorSettleStartTime < 2000 && anchorSettleBwdCount < 2) {
                                anchorSettleLastTrigger = stepAt; // extend deadline for beat& arriving within anchor triple (bwd<2 only)
                            }
                            // after bwd>=2 (beat6 done) or after 2000ms: ignore, let timer evaluate
                        }
                        // Only a clear FORWARD step force-evaluates (≥1 bwd) or cancels (no bwd yet)
                        if (anchorSettleActive && pelvicOk && activeDirection === "FORWARD") {
                            if (anchorSettleBwdCount >= 1) {
                                anchorSettleLastTrigger = 0; // forces evaluation on next setInterval tick
                            } else {
                                anchorSettleActive    = false;
                                anchorSettleBwdCount  = 0;
                                let ab = document.getElementById('anchorSettleBadge');
                                if (ab && ab.innerText === 'MEASURING...') { ab.className = 'badge'; ab.style.cssText = 'background:#1e272e;color:#8b949e;'; ab.innerText = '— ANCHOR'; }
                            }
                        }

                        // Anchor Settle — start on first backward step, extend deadline on each subsequent one
                        if (activeDirection === "BACKWARD" && now >= anchorSettleHoldUntil) {
                            if (!anchorSettleActive) {
                                anchorSettleActive    = true;
                                anchorSettleStartTime = stepAt;
                                anchorSettleSamples   = { aSagP: [], gYawP: [], aLatP: [] };
                                anchorSettleBwdCount  = 0;
                                // Pelvis samples from the contact on (this frame's were not collected yet)
                                for (const f of footRingSince(stepAt)) if (f.pOk) {
                                    anchorSettleSamples.aSagP.push(f.aSagP); anchorSettleSamples.gYawP.push(Math.abs(f.gYawP)); anchorSettleSamples.aLatP.push(f.aLatP);
                                }
                                if (pelvicOk) { anchorSettleSamples.aSagP.push(aSagP); anchorSettleSamples.gYawP.push(Math.abs(gYawP)); anchorSettleSamples.aLatP.push(aLatP); }
                            }
                            anchorSettleBwdCount++;
                            if (anchorSettleBwdCount <= 2) {
                                anchorSettleLastTrigger = stepAt;  // extend deadline only for triple (beat5 + beat6); subsequent backward steps don't reopen window
                            }
                            anchorWindowMs = Math.min(900, Math.max(280, Math.round(stepDurationMs * 1.05)));
                            // Close settle window before next FWD step: at 90 BPM → 367ms, at 80 BPM → 400ms (cap)
                            anchorSettleWindowMs = Math.min(400, Math.max(280, Math.round(stepDurationMs * 0.55)));
                            let ab = document.getElementById('anchorSettleBadge');
                            if (ab) { ab.className = 'badge'; ab.style.cssText = 'background:#1e272e;color:#8b949e;'; ab.innerText = 'MEASURING...'; }
                            let hse = document.getElementById('hipSettleBadge');
                            if (hse) { hse.className = 'badge'; hse.style.cssText = 'background:#1e272e;color:#8b949e;'; hse.innerText = 'MEASURING...'; }
                        }

                        // The heel/ball badge that fits this step (CSS hides the other one)
                        document.getElementById('stepLowerBadges').classList.toggle('back', activeDirection === "BACKWARD");

                        // Ball-to-Heel anchor progression — always triggered on backward step (no pelvis required)
                        if (activeDirection === "BACKWARD") {
                            anchorThetaActive      = true;
                            anchorThetaFoot        = activeFoot;
                            anchorThetaStart       = stepAt;
                            anchorThetaSamples     = footRingSince(stepAt).map(f => activeFoot === "L" ? f.thL : f.thR);
                            anchorThetaAtTrigger   = activeTheta;  // capture pre-reset T-1 angle
                            anchorWindowMs         = Math.min(900, Math.max(280, Math.round(stepDurationMs * 1.05)));
                            let bh = document.getElementById('ballHeelBadge');
                            if (bh) { bh.className = 'badge'; bh.style.cssText = 'background:#1e272e;color:#8b949e;'; bh.innerText = 'MEASURING...'; }
                            // Cancel any running forward progression — its result would be stale on a backward step
                            heelBallActive = false;
                            let hb2 = document.getElementById('heelBallBadge');
                            if (hb2) { hb2.className = 'badge'; hb2.style.cssText = 'background:#1e272e;color:#8b949e;'; hb2.innerText = '— HEEL→BALL'; }
                        }

                        // Heel-to-Ball progression — always triggered on forward step
                        if (activeDirection === "FORWARD") {
                            heelBallActive   = true;
                            heelBallFoot     = activeFoot;
                            heelBallStart    = stepAt;
                            heelBallWindowMs = Math.min(900, Math.max(280, stepDurationMs));  // slow steps roll for up to ~900 ms
                            heelBallSamples  = footRingSince(stepAt).map(f => activeFoot === "L" ? f.thL : f.thR);
                            let hb = document.getElementById('heelBallBadge');
                            if (hb) { hb.className = 'badge'; hb.style.cssText = 'background:#1e272e;color:#8b949e;'; hb.innerText = 'MEASURING...'; }
                            // Cancel any running backward progression — prevents BALL ONLY from a previous step overwriting this badge
                            anchorThetaActive = false;
                            let bh2 = document.getElementById('ballHeelBadge');
                            if (bh2) { bh2.className = 'badge'; bh2.style.cssText = 'background:#1e272e;color:#8b949e;'; bh2.innerText = '— BALL→HEEL'; }
                        }

                        // Ambiguous step — clear both progression badges (neither branch is meaningful)
                        if (activeDirection === "AMBIGUOUS") {
                            anchorThetaActive = false;
                            heelBallActive    = false;
                            let bh = document.getElementById('ballHeelBadge');
                            if (bh) { bh.className = 'badge'; bh.style.cssText = 'background:#1e272e;color:#8b949e;'; bh.innerText = '— BALL→HEEL'; }
                            let hb = document.getElementById('heelBallBadge');
                            if (hb) { hb.className = 'badge'; hb.style.cssText = 'background:#1e272e;color:#8b949e;'; hb.innerText = '— HEEL→BALL'; }
                        }

                        // Visuelles Aufblinken der Kachel bei jedem erkannten Schritt
                        let stepCard = document.getElementById('stepCard');
                        stepCard.classList.remove('card-flash');
                        void stepCard.offsetWidth; // Trigger Reflow
                        stepCard.classList.add('card-flash');


                        logNote('STEP ' + activeFoot + ' θ=' + activeTheta + '° ' + Math.round(activeJerk / 4) + 'g/s (' + activeLanding.kind + ')');
                        if (activeJerk > hardGs * 4) {  // the one hard-landing tone (SLAM / JAM / HARD IMPACT)
                            playImpactClick(500);
                            logNote(audioEnabled && audioCtx ? 'TONE' : 'TONE(audio off)');
                            lateHard = null;
                        } else lateHard = { foot: activeFoot, until: stepAt + LATE_HARD_MS, theta: activeTheta };

                        // Start post-impact monitoring windows from the contact (back-filled) — reset badges to pending
                        const sinceStep = footRingSince(stepAt);
                        loadingSamples = sinceStep.map(f => Math.abs(activeFoot === "L" ? f.aZL : f.aZR)); loadingActive = true; loadingFoot = activeFoot;
                        rollSamples    = sinceStep.map(f => activeFoot === "L" ? f.gRollL : f.gRollR);    rollActive    = true; rollFoot    = activeFoot;
                        let lBadge = document.getElementById('loadBadge');
                        let rBadge = document.getElementById('rollBadge');
                        if (lBadge) { lBadge.className = "badge"; lBadge.style.cssText = "background:#1e272e;color:#8b949e;"; lBadge.innerText = "— LOADING"; }
                        if (rBadge) { rBadge.className = "badge"; rBadge.style.cssText = "background:#1e272e;color:#8b949e;"; rBadge.innerText = "— ANKLE ROLL"; }
                        // Start delay ramp monitor
                        delayMonActive = true; delayMonFoot = activeFoot; delayMonDir = activeDirection;
                        delayMonStartTime = stepAt; delayMonConsec = 0;
                        let dBadge = document.getElementById('delayBadge');
                        if (dBadge) { dBadge.className = "badge"; dBadge.style.cssText = "background:#1e272e;color:#8b949e;"; dBadge.innerText = "— DELAY"; }
                        for (const f of sinceStep) delayMonFrame(f.t, activeFoot === "L" ? f.aZL : f.aZR, activeFoot === "L" ? f.gPitchL : f.gPitchR);
                    
                        // Force-close any running DS episode so it is not unboundedly accumulated
                        // across multiple steps (v12 fix for bimodal 0%/800%+ failure from v11).
                        if (dsEpisodeActive) {
                            lastCompletedDsMs = Math.min(now - dsEpisodeStart, stepDurationMs);
                            peakDsThisStep = Math.max(peakDsThisStep, lastCompletedDsMs);
                            dsEpisodeEndTime = now;
                            dsEpisodeActive = false;
                        }
                        dsEpisodeGated = false; // clear timeout gate — episode may start fresh after this step

                        strideStep(activeFoot, stepAt, leftOk && rightOk);

                        // Max-hold: use peak DS reached in this step interval (prevents overwrite by later short episode).
                        let stanceRatio = Math.round((peakDsThisStep / stepDurationMs) * 100);
                        document.getElementById('doubleStanceVal').innerText = Math.round(peakDsThisStep) + " ms";
                        document.getElementById('stanceRatioVal').innerText = "(" + stanceRatio + "%)";
                        peakDsThisStep = 0; // reset for next interval

                                                let stanceBadge = document.getElementById('stanceBadge');
                        // At slow tempo, WCS naturally has longer double stance — raise SLUGGISH cap up to 80% at ≤75 BPM.
                        let sluggishThreshold = Math.min(80, 60 + Math.max(0, (stepDurationMs - 500)) * 0.04);
                        if (stanceRatio >= 15 && stanceRatio <= sluggishThreshold) {
                            stanceBadge.className = "badge badge-green"; stanceBadge.innerText = "OPTIMAL ROLL";
                        } else if (stanceRatio < 15) {
                            stanceBadge.className = "badge badge-yellow"; stanceBadge.innerText = "HECTIC";
                        } else {
                            stanceBadge.className = "badge badge-yellow"; stanceBadge.innerText = "SLUGGISH";
                        }

                        currentStepOverlap = 0; // Reset für neuen Schritt
                    }

                    // 3. Stance-Phasen & Überlappung — offline sensors never count as grounded
                    // Hysteresis: entry >0.65g, exit <exitAZ OR |gPitch|>80 OR |gRoll|>80.
                    // Gyro exit at 80°/s — normal push-off roll hits 60–75°/s,
                    // so 60°/s was still causing premature ○ at Count 4 / Count 1 (H1 confirmed in v22 analysis).
                    // v26 tested 90°/s but reverted: exits in practice happen via aZ path (heel unload), not gyro.
                    let minGnd = Math.max(150, Math.min(300, stepDurationMs * 0.4));
                    let exitAZL = (Math.abs(aZR) > 0.75) ? 0.48 : 0.45;
                    let exitAZR = (Math.abs(aZL) > 0.75) ? 0.48 : 0.45;
                    if (leftOk)  { if (Math.abs(aZL) > 0.65) { if (!leftWasOnGround)  leftLandedAt  = now; leftWasOnGround  = true; } else if ((Math.abs(aZL) < exitAZL || Math.abs(gPitchL) > 80 || Math.abs(gRollL) > 80) && (now - leftLandedAt)  > minGnd) leftWasOnGround  = false; } else { leftWasOnGround  = false; leftLandedAt  = 0; }
                    if (rightOk) { if (Math.abs(aZR) > 0.65) { if (!rightWasOnGround) rightLandedAt = now; rightWasOnGround = true; } else if ((Math.abs(aZR) < exitAZR || Math.abs(gPitchR) > 80 || Math.abs(gRollR) > 80) && (now - rightLandedAt) > minGnd) rightWasOnGround = false; } else { rightWasOnGround = false; rightLandedAt = 0; }
                    // Timed exit: if a foot has been ● for >75% of step interval since last step event, force ○.
                    // Handles aZR 0.50–0.85g "stuck ●" that bypasses both the aZ-exit (< 0.40g) and gyro-exit thresholds.
                    let maxGndMs = Math.max(350, Math.min(600, stepDurationMs * 0.75));
                    if (leftWasOnGround  && (now - leftLandedAt)  > maxGndMs) leftWasOnGround  = false;
                    if (rightWasOnGround && (now - rightLandedAt) > maxGndMs) rightWasOnGround = false;
                    let leftOnGround  = leftWasOnGround;
                    let rightOnGround = rightWasOnGround;

                    // A. Weight Transfer Gradient — 240 ms after impact
                    // earlyMean (first 80 ms) vs lateMean (last 80 ms): positive rise = progressive loading (smooth weight transfer)
                    if (loadingActive) {
                        let footAZ = Math.abs(loadingFoot === "L" ? aZL : aZR);
                        loadingSamples.push(footAZ);
                        const LOAD_N = nFrames(240), LOAD_Q = nFrames(80);
                        if (loadingSamples.length >= LOAD_N) {
                            loadingActive = false;
                            let earlyMean = loadingSamples.slice(0, LOAD_Q).reduce((a, b) => a + b, 0) / LOAD_Q;
                            let lateMean  = loadingSamples.slice(LOAD_N - LOAD_Q, LOAD_N).reduce((a, b) => a + b, 0) / LOAD_Q;
                            let loadRise  = lateMean - earlyMean;
                            let lBadge = document.getElementById('loadBadge');
                            if (lBadge) {
                                if (loadRise > 0.12) {
                                    lBadge.className = "badge badge-green";  lBadge.style.cssText = ""; lBadge.innerText = "SMOOTH LOAD";
                                } else if (loadRise < -0.10) {
                                    lBadge.className = "badge badge-yellow"; lBadge.style.cssText = ""; lBadge.innerText = "EARLY UNLOAD";
                                } else {
                                    lBadge.className = "badge badge-yellow"; lBadge.style.cssText = ""; lBadge.innerText = "INSTANT LOAD";
                                }
                            }
                        }
                    }

                    // B. Ankle Shock Absorption + Rigid Lever — 200 ms after impact
                    // First 100 ms: pronation integral for shock absorption
                    // First 80 ms vs last 80 ms: sign reversal = supination lock (Rigid Lever for push-off)
                    if (rollActive) {
                        let footGRoll = rollFoot === "L" ? gRollL : gRollR;
                        rollSamples.push(footGRoll);
                        const ROLL_N = nFrames(200), ROLL_Q = nFrames(80);
                        if (rollSamples.length >= ROLL_N) {
                            rollActive = false;
                            let rollIntegral = Math.abs(rollSamples.slice(0, nFrames(100)).reduce((a, b) => a + b, 0) * FRAME_S);
                            let earlyRoll = rollSamples.slice(0, ROLL_Q).reduce((a, b) => a + b, 0) / ROLL_Q;
                            let lateRoll  = rollSamples.slice(ROLL_N - ROLL_Q, ROLL_N).reduce((a, b) => a + b, 0) / ROLL_Q;
                            let rigidLever = Math.abs(earlyRoll) > 8 && (earlyRoll * lateRoll < 0);
                            let rBadge = document.getElementById('rollBadge');
                            if (rBadge) {
                                if (rigidLever) {
                                    rBadge.className = "badge badge-green";  rBadge.style.cssText = ""; rBadge.innerText = "RIGID LEVER";
                                } else if (rollIntegral > 4) {
                                    rBadge.className = "badge badge-green";  rBadge.style.cssText = ""; rBadge.innerText = "ANKLE FLEX";
                                } else if (rollIntegral > 1) {
                                    rBadge.className = "badge badge-yellow"; rBadge.style.cssText = ""; rBadge.innerText = "MODERATE ROLL";
                                } else {
                                    rBadge.className = "badge badge-yellow"; rBadge.style.cssText = ""; rBadge.innerText = "STIFF ANKLE";
                                }
                            }
                        }
                    }

                    // C. Delay Ramp — tempo-normalised weight transfer timing (see delayMonFrame)
                    if (delayMonActive) delayMonFrame(now, delayMonFoot === "L" ? aZL : aZR, delayMonFoot === "L" ? gPitchL : gPitchR);

                    // D. Brush+Heel reclassification — 200 ms window after flat/ambiguous forward contact
                    // If a second aZ peak (>1.05g) with positive accel angle (>8°) is detected on the
                    // same foot, the initial flat contact was the brush phase → reclassify to BRUSH+HEEL.
                    if (brushPending) {
                        if (now - brushPendingTime < 200) {
                            let footAZ    = Math.abs(brushPendingFoot === "L" ? aZL : aZR);
                            let footAngle = brushPendingFoot === "L" ? footL.accelTheta : footR.accelTheta;
                            if (footAZ > 1.05 && footAngle > 8) {
                                brushPending = false;
                                let badge  = document.getElementById('strikeBadge');
                                let dirBdg = document.getElementById('dirBadge');
                                if (badge)  { badge.className = "badge badge-green"; badge.style.cssText = ""; badge.innerText = "BRUSH+HEEL"; }
                                if (dirBdg) { dirBdg.innerText = "➡ FWD"; dirBdg.style.background = "#1f6beb"; }
                            }
                        } else {
                            brushPending = false; // window expired — keep current quality badge
                        }
                    }

                    // E. Late hard contact after a soft step → upgrade the strike badge and play the tone once
                    if (lateHard) {
                        const jLate = lateHard.foot === "L" ? footL.jerk : footR.jerk;  // g/s
                        if (now > lateHard.until) lateHard = null;
                        else if (jLate > (lateHard.theta >= 6 ? IMPACT_HARD_GS : IMPACT_HARD_TOE_GS)) {
                            const badge = document.getElementById('strikeBadge');
                            if (badge) {
                                badge.className = "badge badge-red"; badge.style.cssText = "";
                                badge.innerText = lateHard.theta >= 6 || badge.innerText === "BRUSH+HEEL" ? "HEEL SLAM ⚠"
                                                : lateHard.theta < -6 ? "TOE JAM ⚠" : "HARD IMPACT ⚠";
                            }
                            const jv = document.getElementById('jerkVal');
                            if (jv) jv.innerText = Math.round(jLate);
                            brushPending = false;
                            playImpactClick(500);
                            logNote((audioEnabled && audioCtx ? 'TONE' : 'TONE(audio off)') + ' late ' + lateHard.foot + ' ' + Math.round(jLate) + 'g/s');
                            lateHard = null;
                        }
                    }

                    // F. Ball-to-Heel anchor progression — sample foot θ during anchor window
                    if (anchorThetaActive) {
                        let thetaAnch = anchorThetaFoot === 'L' ? footL.theta : footR.theta;
                        anchorThetaSamples.push(thetaAnch);
                        if (now - anchorThetaStart >= anchorWindowMs) {
                            anchorThetaActive = false;
                            let n = anchorThetaSamples.length;
                            if (n >= nFrames(120)) {
                                // θ is relative to ZERO (0 = foot flat). The badge asks how much of the toe-down
                                // contact angle the heel took back by the end of the window (measured 2026-12-11:
                                // backward steps land at −27…−41° and come back to −14…−2° within 900 ms).
                                let half     = Math.floor(n / 2);
                                let contact  = Math.min(anchorThetaAtTrigger, ...anchorThetaSamples.slice(0, half));
                                let qStart   = Math.max(0, n - Math.max(nFrames(60), Math.floor(n / 4)));
                                let lateMean = anchorThetaSamples.slice(qStart).reduce((a, b) => a + b, 0) / (n - qStart);
                                let back     = lateMean - contact;  // + = heel came down
                                let bh = document.getElementById('ballHeelBadge');
                                if (bh) {
                                    if      (anchorThetaAtTrigger >= 0)                       { bh.className = 'badge badge-yellow'; bh.style.cssText = ''; bh.innerText = 'HEEL-FIRST'; }
                                    else if (contact < -2 && back >= Math.max(3, -contact / 2)) { bh.className = 'badge badge-green';  bh.style.cssText = ''; bh.innerText = 'BALL→HEEL ✓'; }
                                    else if (back >= Math.max(1, -contact / 5))               { bh.className = 'badge badge-yellow'; bh.style.cssText = ''; bh.innerText = 'PARTIAL ROLL'; }
                                    else                                                      { bh.className = 'badge badge-yellow';    bh.style.cssText = ''; bh.innerText = 'BALL ONLY ⚠'; }
                                }
                            }
                        }
                    }

                    // G. Heel-to-Ball forward progression — sample foot θ during forward step window
                    if (heelBallActive) {
                        let thetaFwd = heelBallFoot === 'L' ? footL.theta : footR.theta;
                        heelBallSamples.push(thetaFwd);
                        if (now - heelBallStart >= heelBallWindowMs) {
                            heelBallActive = false;
                            let n = heelBallSamples.length;
                            if (n >= nFrames(120)) {
                                // Contact angle = highest (heel lead) / lowest (ball lead) θ in the first half; the
                                // badge asks how much of it is gone by the end of the window (last quarter, ≥ 60 ms).
                                // Measured 2026-12-11, slow heel steps: θ stays at +12…+28° for ~500 ms and is
                                // back near 0° after 600–900 ms.
                                let half     = Math.floor(n / 2);
                                let first    = heelBallSamples.slice(0, half);
                                let hi       = Math.max(...first), lo = Math.min(...first);
                                let qStart   = Math.max(0, n - Math.max(nFrames(60), Math.floor(n / 4)));
                                let lateMean = heelBallSamples.slice(qStart).reduce((a, b) => a + b, 0) / (n - qStart);
                                let drop = hi - lateMean;   // positive = θ dropped (heel → ball)
                                let rise = lateMean - lo;   // positive = θ rose   (ball → heel)
                                let hb = document.getElementById('heelBallBadge');
                                if (hb) {
                                    // Heel-lead forward step
                                    if      (hi >  2 && drop >= Math.max(3,  hi / 2)) { hb.className = 'badge badge-green';  hb.style.cssText = ''; hb.innerText = 'HEEL→BALL ✓'; }
                                    else if (hi >  2 && drop >= Math.max(1,  hi / 5)) { hb.className = 'badge badge-yellow'; hb.style.cssText = ''; hb.innerText = 'PARTIAL ROLL'; }
                                    else if (hi >  2)                                 { hb.className = 'badge badge-yellow';    hb.style.cssText = ''; hb.innerText = 'HEEL STUCK ⚠'; }
                                    // Ball-lead forward step
                                    else if (lo < -2 && rise >= Math.max(3, -lo / 2)) { hb.className = 'badge badge-green';  hb.style.cssText = ''; hb.innerText = 'TOE→HEEL ✓'; }
                                    else if (lo < -2 && rise >= Math.max(1, -lo / 5)) { hb.className = 'badge badge-yellow'; hb.style.cssText = ''; hb.innerText = 'PARTIAL ROLL'; }
                                    else                                              { hb.className = 'badge badge-yellow'; hb.style.cssText = ''; hb.innerText = 'FLAT-FOOT'; }
                                }
                            }
                        }
                    }

                    // DS episode tracking — captures full ●● duration independent of step detection timing.
                    // This eliminates the ~100ms undercount from step detection firing late relative to first ground contact.
                    let bothGround = leftOnGround && rightOnGround;
                    if (bothGround && !dsEpisodeActive && !dsEpisodeGated) { dsEpisodeStart = now; dsEpisodeActive = true; }
                    if (!bothGround && dsEpisodeActive) { lastCompletedDsMs = now - dsEpisodeStart; peakDsThisStep = Math.max(peakDsThisStep, lastCompletedDsMs); dsEpisodeEndTime = now; dsEpisodeActive = false; dsEpisodeGated = false; }

                    // Hard timeout: if neither aZ nor gPitch/gRoll fires a natural exit (smooth glide),
                    // cap the episode at 38% of the previous step duration — the upper OPTIMAL boundary.
                    // Gate prevents episode from immediately restarting (which caused post-timeout force-close to
                    // capture only the tiny ~46ms since restart, showing 9% instead of the real value).
                    let maxDsMs = Math.max(100, stepDurationMs * 0.38);
                    if (dsEpisodeActive && (now - dsEpisodeStart) > maxDsMs) {
                        lastCompletedDsMs = maxDsMs;
                        peakDsThisStep = Math.max(peakDsThisStep, maxDsMs);
                        dsEpisodeEndTime = now;
                        dsEpisodeActive = false;
                        dsEpisodeGated = true; // block restart until next step event
                    }

                    if (leftOnGround && rightOnGround) {
                        currentStepOverlap += dt * 1000;
                    }

                    if (debugMode) {
                        let azLEl = document.getElementById('dbgAzL');
                        let azREl = document.getElementById('dbgAzR');
                        let gLEl  = document.getElementById('dbgGndL');
                        let gREl  = document.getElementById('dbgGndR');
                        let dsEl  = document.getElementById('dbgDsAcc');
                        if (azLEl) azLEl.innerText = Math.abs(aZL).toFixed(2);
                        if (azREl) azREl.innerText = Math.abs(aZR).toFixed(2);
                        if (gLEl)  { gLEl.innerText = leftOnGround  ? '●' : '○'; gLEl.style.color = leftOnGround  ? '#4fc3f7' : '#444'; }
                        if (gREl)  { gREl.innerText = rightOnGround ? '●' : '○'; gREl.style.color = rightOnGround ? '#ef5350' : '#444'; }
                        if (dsEl)  dsEl.innerText = dsEpisodeActive ? Math.round(now - dsEpisodeStart) : Math.round(lastCompletedDsMs);
                        let azL2 = document.getElementById('dbgAzL2');
                        let azR2 = document.getElementById('dbgAzR2');
                        let gL2  = document.getElementById('dbgGndL2');
                        let gR2  = document.getElementById('dbgGndR2');
                        let ds2  = document.getElementById('dbgDsAcc2');
                        if (azL2) azL2.innerText = Math.abs(aZL).toFixed(2);
                        if (azR2) azR2.innerText = Math.abs(aZR).toFixed(2);
                        if (gL2)  { gL2.innerText = leftOnGround  ? '●' : '○'; gL2.style.color = leftOnGround  ? '#4fc3f7' : '#444'; }
                        if (gR2)  { gR2.innerText = rightOnGround ? '●' : '○'; gR2.style.color = rightOnGround ? '#ef5350' : '#444'; }
                        if (ds2)  ds2.innerText = dsEpisodeActive ? Math.round(now - dsEpisodeStart) : Math.round(lastCompletedDsMs);
                    }

                    // Rolling 2-second stance share (left only / both / right only). A foot is in the air from its
                    // lift-off to its landing (FootLandingDetector: liftMs → ms) and on the ground otherwise; an
                    // offline foot never counts as grounded. A swing shows up once its landing is confirmed
                    // (~100 ms after the contact): a swing still under way would count as ground, so the 2 s
                    // window ends STANCE_LAG_MS ago (swings last ~0.2–0.65 s). Both feet in the air (a jump)
                    // leaves the rest of the bar empty.
                    const STANCE_WIN_MS = 2000, STANCE_LAG_MS = 600;
                    const winEnd = now - STANCE_LAG_MS, winStart = winEnd - STANCE_WIN_MS;
                    airL = airL.filter(iv => iv[1] > winStart); airR = airR.filter(iv => iv[1] > winStart);
                    const clipAir = list => list.map(([a, b]) => [Math.max(a, winStart), Math.min(b, winEnd)]).filter(([a, b]) => b > a);
                    const ivL = leftOk ? clipAir(airL) : [[winStart, winEnd]];
                    const ivR = rightOk ? clipAir(airR) : [[winStart, winEnd]];
                    const airMs = list => list.reduce((s, [a, b]) => s + b - a, 0);
                    let bothAirMs = 0;
                    for (const [a, b] of ivL) for (const [c, d] of ivR) bothAirMs += Math.max(0, Math.min(b, d) - Math.max(a, c));
                    const airLMs = airMs(ivL), airRMs = airMs(ivR);
                    let leftPct   = ((airRMs - bothAirMs) / STANCE_WIN_MS * 100).toFixed(1);  // only the left foot down
                    let doublePct = ((STANCE_WIN_MS - airLMs - airRMs + bothAirMs) / STANCE_WIN_MS * 100).toFixed(1);
                    let rightPct  = ((airLMs - bothAirMs) / STANCE_WIN_MS * 100).toFixed(1);  // only the right foot down

                    let leftBarEl   = document.getElementById('stanceBarLeft');
                    let doubleBarEl = document.getElementById('stanceBarDouble');
                    let rightBarEl  = document.getElementById('stanceBarRight');
                    leftBarEl.style.left    = "0%";
                    leftBarEl.style.width   = leftPct + "%";
                    doubleBarEl.style.left  = leftPct + "%";
                    doubleBarEl.style.width = doublePct + "%";
                    rightBarEl.style.left   = (parseFloat(leftPct) + parseFloat(doublePct)).toFixed(1) + "%";
                    rightBarEl.style.width  = rightPct + "%";

                    // 4. Hip rotation and symmetry per stride, roll smoothness
                    strideFrame(now, gYawP, pelvicOk, gPitchL, gPitchR);

                                        // Smoothness calculation with moving average buffer (over 0.5 s)
                    // Angular acceleration from the gyro change over 20 ms (LAG frames), as tuned at 50 Hz
                    let dOmegaL = (gPitchL - prevGyroPitchLeft2)  / (LAG * FRAME_S);
                    let dOmegaR = (gPitchR - prevGyroPitchRight2) / (LAG * FRAME_S);
                    let rawJerkiness = Math.min(100, Math.round((Math.abs(dOmegaL) + Math.abs(dOmegaR)) * 0.018));
                    let rawSmoothness = 100 - rawJerkiness; // invert: higher = smoother

                    smoothnessBuffer.push(rawSmoothness);
                    if (smoothnessBuffer.length > nFrames(500)) smoothnessBuffer.shift();

                    smoothnessAvg = Math.round(smoothnessBuffer.reduce((a, b) => a + b, 0) / smoothnessBuffer.length);
                    document.getElementById('smoothVal').innerText = smoothnessAvg;
                    let smoothBadge = document.getElementById('smoothBadge');
                    if (smoothBadge) {
                        // Recalibrated to observed range: good dancers score 10–15, max ~20 during dance.
                        // Previous thresholds (≥65/≥40) were unreachable; real dance motion always high-jerkiness.
                        if (smoothnessAvg >= 16)      { smoothBadge.className = "badge badge-green";  smoothBadge.innerText = "SMOOTH"; }
                        else if (smoothnessAvg >= 10) { smoothBadge.className = "badge badge-yellow"; smoothBadge.innerText = "MODERATE"; }
                        else                          { smoothBadge.className = "badge badge-yellow";    smoothBadge.innerText = "ROUGH"; }
                    }

                    // === GROUNDING METRICS (per-frame evaluation) ===
                    if (pelvicOk) {
                        let pelvisJerkNow = Math.abs(aVertP - prevAVertP_g2) / 0.005;  // over 20 ms, same scale as the foot jerk
                        if (sdrActive) {
                            sdrPelvisJerkPeak = Math.max(sdrPelvisJerkPeak, pelvisJerkNow);
                            if (now - sdrStartTime >= 100) {
                                sdrActive = false;
                                let sdr = sdrFootJerk > 4 ? Math.max(0, Math.min(1, 1 - sdrPelvisJerkPeak / sdrFootJerk)) : -1;
                                let el = document.getElementById('sdrBadge');
                                if (el && sdr >= 0) {
                                    el.style.cssText = 'display:block;margin-top:3px;text-align:center;';
                                    if      (sdr > 0.65) { el.className='badge badge-green';  el.innerText='ABSORBING ✓'; }
                                    else if (sdr > 0.35) { el.className='badge badge-yellow'; el.innerText='PARTIAL SDR'; }
                                    else                 { el.className='badge badge-yellow sdr-stiff'; el.innerText='STIFF'; }
                                }
                            }
                        }
                        if (pdActive) {
                            if (aVertP < pdMinAz) { pdMinAz = aVertP; pdMinTime = now; }
                            // Cap search window at 220ms — ensures only Dip 1 (impact absorption, 80–150ms) is detected,
                            // not Dip 2 (full WCS settle at 400–600ms). Previous max(200, step×0.45) allowed 300ms at 90BPM.
                            let pdWindow = Math.min(220, Math.max(160, Math.round(stepDurationMs * 0.35)));
                            if (now - pdStartTime >= pdWindow) {
                                pdActive = false;
                                if (pdMinTime > pdStartTime) {
                                    let dt = Math.round(pdMinTime - pdStartTime);  // stream times carry fractional ms
                                    let pdLo = Math.max(40, Math.round(stepDurationMs * 0.10));
                                    let pdHi = Math.min(180, Math.max(120, Math.round(stepDurationMs * 0.32)));
                                    let el = document.getElementById('phaseDelayBadge');
                                    if (el) {
                                        el.style.cssText = 'display:block;margin-top:3px;text-align:center;';
                                        if      (dt >= pdLo && dt <= pdHi) { el.className='badge badge-green';  el.innerText='SETTLING ✓ '+dt+'ms'; }
                                        else if (dt < pdLo)                { el.className='badge badge-yellow'; el.innerText='QUICK '+dt+'ms'; }
                                        else                               { el.className='badge badge-yellow'; el.innerText='SLOW '+dt+'ms'; }
                                    }
                                }
                            }
                        }
                        prevAVertP_g2 = prevAVertP_g;
                        prevAVertP_g  = aVertP;
                    }
                    if (rsmActive) {
                        // Mean squared gPitch change over 20 ms (LAG frames; thresholds tuned at 50 Hz),
                        // counting only samples since the impact
                        let curGP = rsmActiveFoot === "L" ? gPitchL : gPitchR;
                        let dOmega = curGP - rsmPrevGPitch.shift();
                        rsmSum += dOmega * dOmega;
                        rsmCount++;
                        rsmPrevGPitch.push(curGP);
                        if (now - rsmStartTime >= 350) {
                            rsmActive = false;
                            let rollVar = rsmCount > 0 ? rsmSum / rsmCount : 0;
                            let el = document.getElementById('rollSmoothBadge');
                            if (el) {
                                el.style.cssText = '';   // drop the grey placeholder style from the markup, or it hides the colour
                                if (rollVar < 130) { el.className='badge badge-green';  el.innerText='CLEAN ROLL ✓'; }
                                else if (rollVar < 300) { el.className='badge badge-yellow'; el.innerText='MODERATE ROLL'; }
                                else                    { el.className='badge badge-yellow';    el.innerText='SLAPPING'; }
                            }
                        }
                    }
                    // Composite grounding score
                    {
                        let gs = document.getElementById('groundingScore');
                        if (gs) {
                            let scores = [
                                { id:'sdrBadge',        w:0.60 },
                                { id:'phaseDelayBadge', w:0.40 }
                            ];
                            let total = 0, wSum = 0;
                            scores.forEach(s => {
                                let el = document.getElementById(s.id);
                                if (!el) return;
                                let v = el.className.includes('sdr-stiff')   ? 0.0
                                      : el.className.includes('badge-green') ? 1.0
                                      : el.className.includes('badge-yellow') ? 0.5
                                      : -1;
                                if (v >= 0) { total += v * s.w; wSum += s.w; }
                            });
                            if (wSum > 0) {
                                let score = Math.round((total / wSum) * 100);
                                gs.innerText = score + ' GND';
                                let gndColor = score >= 65 ? '#66bb6a' : '#ffa726';
                                gs.style.color = gndColor;
                                let gb = document.getElementById('groundingBar');
                                if (gb) { gb.style.width = score + '%'; gb.style.background = gndColor; }
                            }
                        }
                    }

                    // Ring of the last frames (windows that start at a landing are back-filled from it)
                    { const p2 = footRing.length >= LAG ? footRing[footRing.length - LAG] : null;
                      footRing.push({ t: now, aZL, aZR, gPitchL, gPitchR, gRollL, gRollR,
                                      thL: footL.theta, thR: footR.theta, thAccL: footL.accelTheta, thAccR: footR.accelTheta,
                                      pOk: pelvicOk, aVertP, aSagP, gYawP, aLatP,
                                      pJerk: (pelvicOk && p2 && p2.pOk) ? Math.abs(aVertP - p2.aVertP) / 0.005 : 0 });
                      if (footRing.length > FOOT_RING_LEN) footRing.shift(); }
                    prevGyroPitchLeft2  = prevGyroPitchLeft;  prevGyroPitchLeft  = gPitchL;
                    prevGyroPitchRight2 = prevGyroPitchRight; prevGyroPitchRight = gPitchR;

                    // Live debug values — update every poll when debug mode active
                    if (debugMode) {
                        let elL = document.getElementById('dbgAYL');
                        let elR = document.getElementById('dbgAYR');
                        let elP  = document.getElementById('dbgPPitch');
                        let elPY = document.getElementById('dbgPYaw');
                        if (elL) elL.innerText = aYL.toFixed(2);
                        if (elR) elR.innerText = aYR.toFixed(2);
                        if (elP)  elP.innerText  = pelvicOk ? gPitchP.toFixed(1) : '—';
                        if (elPY) elPY.innerText = pelvicOk ? gYawP.toFixed(1)   : '—';
                        // Calibration row
                        let lOff = footL.offset, lTh = footL.theta;
                        let rOff = footR.offset, rTh = footR.theta;
                        let elLO = document.getElementById('dbgLOff');   if (elLO) elLO.innerText = lOff.toFixed(1);
                        let elLT = document.getElementById('dbgLTheta'); if (elLT) elLT.innerText = lTh.toFixed(1);
                        let elRO = document.getElementById('dbgROff');   if (elRO) elRO.innerText = rOff.toFixed(1);
                        let elRT = document.getElementById('dbgRTheta'); if (elRT) elRT.innerText = rTh.toFixed(1);
                        let elAL = document.getElementById('dbgAccL');   if (elAL) elAL.innerText = footL.accelAngle.toFixed(1);
                        let elAR = document.getElementById('dbgAccR');   if (elAR) elAR.innerText = footR.accelAngle.toFixed(1);
                        // Pelvis row — show only when sensor connected
                        let pelRow = document.getElementById('dbgPelvisRow');
                        if (pelRow) {
                            pelRow.style.display = pelvicOk ? 'block' : 'none';
                            if (pelvicOk) {
                                let ep = document.getElementById('dbgPAY'); if (ep) ep.innerText = aSagP.toFixed(2);
                                let ex = document.getElementById('dbgPAX'); if (ex) ex.innerText = aLatP.toFixed(2);
                                let ez = document.getElementById('dbgPAZ'); if (ez) ez.innerText = aVertP.toFixed(2);
                            }
                        }
                    }
        }

    function drawPitchChart() {
        const midY = canvas.height / 2;
        ctx.clearRect(0, 0, canvas.width, canvas.height);

        // Nulllinie
        ctx.strokeStyle = "rgba(255,255,255,0.15)";
        ctx.beginPath(); ctx.moveTo(0, midY); ctx.lineTo(canvas.width, midY); ctx.stroke();

        let stepX = canvas.width / maxHistory;

        // Linker Fuß (Cyan)
        ctx.strokeStyle = "#00f0ff"; ctx.lineWidth = 2; ctx.beginPath();
        for(let i=0; i<maxHistory; i++) {
            let y = midY - (pitchLeftHistory[i] / 300) * midY;
            if(i===0) ctx.moveTo(0, y); else ctx.lineTo(i * stepX, y);
        }
        ctx.stroke();

        // Rechter Fuß (Magenta)
        ctx.strokeStyle = "#ff007f"; ctx.lineWidth = 2; ctx.beginPath();
        for(let i=0; i<maxHistory; i++) {
            let y = midY - (pitchRightHistory[i] / 300) * midY;
            if(i===0) ctx.moveTo(0, y); else ctx.lineTo(i * stepX, y);
        }
        ctx.stroke();
        ctx.strokeStyle = "#ffd600"; ctx.lineWidth = 2; ctx.setLineDash([4,3]); ctx.beginPath();
        for(let i=0; i<maxHistory; i++) {
            let y = midY - (gYawHistory[i] / 80) * midY;
            if(i===0) ctx.moveTo(0, y); else ctx.lineTo(i * stepX, y);
        }
        ctx.stroke(); ctx.setLineDash([]);
    }

    // Per push: sync the clock once, run the DSP once per 100 Hz frame, redraw the chart once.
    openSensorStream((data, tArrive) => {
        streamSync(data.ms);
        logFrameEvts = [];
        forEachFrame(data, (d, frameMs) => {
            try { onSensorData(d, frameMs); } catch (e) { fetchErrCount++; console.error(e); }
            if (logActive) logFrameDone();
        });
        drawPitchChart();
        notePoll(data, tArrive, performance.now() - tArrive);
    }, () => { fetchErrCount++; });

    // --- LEVEL SELECTOR ---
    const LEVELS      = ['beginner', 'intermediate', 'advanced'];
    const LEVEL_LABEL = { beginner: '👤 BEG', intermediate: '🏃 INT', advanced: '⭐ ADV' };
    const LEVEL_COLOR = { beginner: 'rgba(46,160,67,0.6)', intermediate: 'rgba(255,149,0,0.6)', advanced: 'rgba(139,92,246,0.6)' };

    let currentLevel = localStorage.getItem('soloLevel') || 'beginner';
    let followerMode = (localStorage.getItem('followerMode') === '1');

    function applyLevel(level) {
        const mainEl = document.getElementById('main-layout');
        LEVELS.forEach(l => mainEl.classList.remove('level-' + l));
        mainEl.classList.add('level-' + level);
        const btn = document.getElementById('levelBtn');
        if (btn) { btn.innerText = LEVEL_LABEL[level]; btn.style.background = LEVEL_COLOR[level]; }
        localStorage.setItem('soloLevel', level);
        currentLevel = level;
    }

    function cycleLevel() {
        const next = LEVELS[(LEVELS.indexOf(currentLevel) + 1) % LEVELS.length];
        applyLevel(next);
    }

    function toggleRole() {
        followerMode = !followerMode;
        localStorage.setItem('followerMode', followerMode ? '1' : '0');
        const btn = document.getElementById('roleBtn');
        if (followerMode) {
            btn.innerText        = '💃 FOLLOWER';
            btn.style.background = 'rgba(220,60,140,0.6)';
        } else {
            btn.innerText        = '👤 LEADER';
            btn.style.background = 'rgba(30,120,220,0.6)';
        }
    }

    // Apply persisted role state on load
    { const btn = document.getElementById('roleBtn');
      if (followerMode && btn) { btn.innerText = '💃 FOLLOWER'; btn.style.background = 'rgba(220,60,140,0.6)'; } }

    function toggleDebug() {
        debugMode = !debugMode;
        const btn = document.getElementById('dbgBtn');
        const row = document.getElementById('debugRow');
        const card = document.getElementById('dsDebugCard');
        if (debugMode) {
            btn.style.background  = 'rgba(255,140,0,0.75)';
            btn.innerText         = '🔍 DBG ON';
            if (row)  row.style.display  = 'flex';
            if (card) card.style.display = 'block';
        } else {
            btn.style.background  = 'rgba(80,80,80,0.5)';
            btn.innerText         = '🔍 DBG';
            if (row)  row.style.display  = 'none';
            if (card) card.style.display = 'none';
        }
    }

    applyLevel(currentLevel);

    // Developer tools (LOG + DBG) stay hidden for dancers — open /solo?dev=1 to show them.
    if (new URLSearchParams(location.search).get('dev') === '1') {
        ['dbgBtn', 'logBtn'].forEach(id => { const b = document.getElementById(id); if (b) b.style.display = 'inline-block'; });
        updateLogBtn();
    }

    // Landscape packs the cards into fixed grid cells. When the content of a card is taller than its cell
    // (ADV with pelvis + thorax on a short phone screen, a taller header with the dev buttons, the
    // debug rows), shrink the content of ALL cards alike, just enough that nothing is clipped: the text
    // keeps one size across the cards. Portrait cards grow with their content and stay at full size.
    function fitDashboardCards() {
        const layout = document.getElementById('main-layout');
        const cards = Array.from(layout.querySelectorAll('.dashboard-grid > .card')).filter(c => c.offsetParent !== null);
        const stepBadges = Array.from(document.getElementById('stepLowerBadges').children).filter(b => b.offsetParent !== null);
        const fits = z => {
            layout.style.setProperty('--card-zoom', z);
            return [...cards, ...stepBadges].every(e => e.scrollHeight <= e.clientHeight + 1 && e.scrollWidth <= e.clientWidth + 1);
        };
        if (fits(1)) return;
        let lo = 0.6, hi = 1;
        for (let i = 0; i < 5; i++) { const z = (lo + hi) / 2; if (fits(z)) lo = z; else hi = z; }
        fits(lo);
    }
    window.addEventListener('resize', fitDashboardCards);
    setInterval(fitDashboardCards, 500);  // also catches rows/badges appearing as sensors come online
    fitDashboardCards();
