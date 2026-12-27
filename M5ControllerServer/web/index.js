// Script of the partner page / (index.html). Loaded at the end of the page, right after common.js, whose globals it uses.

    // Camera, fullscreen, 100 Hz frame helpers and the sensor stream: see common.js
    // --- RECORDING LOGIC (CANVAS CAPTURE + MIC AUDIO) ---
    let mediaRecorder;
    let recordedChunks = [];
    let audioStream = null;
    const recBtn = document.getElementById('rec-btn');

    async function toggleRecording() {
        if (mediaRecorder && mediaRecorder.state === "recording") {
            mediaRecorder.stop();
            return;
        }

        try {
            const recordCanvas = document.createElement('canvas');
            recordCanvas.width = 1000;
            recordCanvas.height = 1000;
            const recCtx = recordCanvas.getContext('2d');

            const canvasStream = recordCanvas.captureStream(30);

            try {
                if (navigator.mediaDevices && navigator.mediaDevices.getUserMedia) {
                    audioStream = await navigator.mediaDevices.getUserMedia({ audio: true, video: false });
                    if (audioStream && audioStream.getAudioTracks().length > 0) {
                        canvasStream.addTrack(audioStream.getAudioTracks()[0]);
                    }
                }
            } catch (audioErr) {
                console.warn("Mikrofon-Zugriff nicht möglich, nehme nur Video auf:", audioErr);
                audioStream = null;
            }

            let options = { mimeType: 'video/webm; codecs=vp9,opus' };
            if (!MediaRecorder.isTypeSupported(options.mimeType)) {
                options = { mimeType: 'video/webm' };
            }

            mediaRecorder = new MediaRecorder(canvasStream, options);

            recordedChunks = [];
            mediaRecorder.ondataavailable = function(event) {
                if (event.data && event.data.size > 0) {
                    recordedChunks.push(event.data);
                }
            };

            mediaRecorder.onstop = function() {
                if (audioStream) {
                    audioStream.getTracks().forEach(track => track.stop());
                }

                const blob = new Blob(recordedChunks, { type: 'video/webm' });
                const url = URL.createObjectURL(blob);
                
                const a = document.createElement('a');
                a.style.display = 'none';
                a.href = url;
                a.download = `WCS-Dashboard-${Date.now()}.webm`;
                document.body.appendChild(a);
                a.click();
                
                setTimeout(() => {
                    document.body.removeChild(a);
                    window.URL.revokeObjectURL(url);
                }, 100);

                recBtn.innerText = "REC START";
                recBtn.style.backgroundColor = "rgba(220, 20, 60, 0.6)";
                
                clearInterval(recInterval);
            };

            mediaRecorder.start();
            recBtn.innerText = "REC STOP";
            recBtn.style.backgroundColor = "rgba(0, 255, 0, 0.6)";

            const recInterval = setInterval(() => {
                if (mediaRecorder.state !== "recording") {
                    clearInterval(recInterval);
                    return;
                }
                
                recCtx.clearRect(0, 0, recordCanvas.width, recordCanvas.height);
                
                if (videoElement.readyState === videoElement.HAVE_ENOUGH_DATA) {
                    recCtx.drawImage(videoElement, 0, 0, recordCanvas.width, recordCanvas.height);
                } else {
                    recCtx.fillStyle = "#111";
                    recCtx.fillRect(0, 0, recordCanvas.width, recordCanvas.height);
                }

                recCtx.drawImage(canvasKraft, 0, 500, 1000, 250);
                recCtx.drawImage(canvasKombi, 0, 750, 1000, 250);

                recCtx.font = "bold 90px Arial";
                if (targetHOk) {
                    recCtx.fillStyle = targetW >= 0 ? "#00ff00" : "#ff0000";
                    recCtx.fillText(Math.round(targetW) + " g", 40, 120);
                } else {
                    recCtx.fillStyle = "#888888";
                    recCtx.fillText("- g", 40, 120);
                }

            }, 1000 / 30);

        } catch (error) {
            console.error("Recording error:", error);
            alert("Aufnahme-Fehler: " + error.message);
        }
    }

    // --- FETCH & GRAPH LOGIC ---
    const canvasKraft = document.getElementById('graph_kraft');
    const ctxKraft = canvasKraft.getContext('2d');
    const canvasKombi = document.getElementById('graph_kombi');
    const ctxKombi = canvasKombi.getContext('2d');
    const wertAnzeige = document.getElementById('wert');
    const freezeBtn = document.getElementById('freeze-btn');
    
    // 100 Hz frames (forEachFrame, nFrames, emaAlpha, LAG): see common.js
    const SMOOTH_ALPHA = emaAlpha(0.4);  // display smoothing of hand + feet values

    const totalDurationSec = 10;
    const maxPoints = nFrames(totalDurationSec * 1000);  // one graph point per frame
    const xStep = canvasKraft.width / maxPoints;

    // Arrays mit null initialisieren (keine gefälschten Linien beim Start)
    let kraftPoints     = new Array(maxPoints).fill(null);
    let leftFootPoints  = new Array(maxPoints).fill().map(() => ({ y: null, isError: false }));
    let rightFootPoints = new Array(maxPoints).fill().map(() => ({ y: null, isError: false }));
    let jerkPoints      = new Array(maxPoints).fill().map(() => ({ y: null, isJerkPeak: false }));

    let targetW = 0, targetLG = 0, targetLA = 1, targetRG = 0, targetRA = 1;
    let targetAx = 0, targetAy = 0, targetAz = 1;
    let targetHOk = false, targetLOk = false, targetROk = false;
    let serverError = 0;
    let serverJerk = false;

    let currentW = 0, currentLG = 0, currentLA = 1, currentRG = 0, currentRA = 1;
    let currentAx = 0.0, currentAy = 0.0, currentAz = 1.0;
    
    let prevAx = 0, prevAy = 0, prevAz = 1;
    let prevWeight = 0;

    // -- Frame/connection coupling (force impulse vs. pelvis motion response) --
    let lastForceRate = 0;
    let frRateBuf = new Array(nFrames(300)).fill(0);   // ~300ms of force-change rate (g/s)
    let pHorizBuf = new Array(nFrames(300)).fill(0);   // ~300ms of pelvis horizontal accel magnitude (g)

    let isFrozen = false;

    // -- new fields from /data --
    let targetLAy = 0, targetRAy = 0, targetLGr = 0, targetRGr = 0, targetLAx = 0, targetRAx = 0;
    let targetPOk = false, targetPG = 0, targetPA = 1.0, targetPAy = 0, targetPYaw = 0, targetPAx = 0;

    // -- Feet: angle, ZERO offset, foot-flat accel and landing detection (FootSensor in common.js, as solo.html) --
    const footL = new FootSensor(), footR = new FootSensor();
    let footRing = [];                       // last frames: the delay monitor starts at the contact (back-filled)
    const FOOT_RING_LEN = nFrames(160);

    // -- step detection state --
    let lastStepTimeLeft = 0, lastStepTimeRight = 0;
    let lastActiveFoot = "", stepDurationMs = 500, lastStepTimestamp = 0;
    let heldLanding = null;  // { foot, landing }: the later of two landings confirmed in the same frame
    // After a pause the same foot may step again: the other foot just shifted without a detectable step.
    const ALT_PAUSE_MS = 1500;
    // Foot without data: since when (0 = sending). footWarnDiv after 1 s, so a short gap does not flash.
    let leftOffSince = 0, rightOffSince = 0, prevLeftOk = true, prevRightOk = true, footWarnText = '';
    const FOOT_OFF_WARN_MS = 1000;
    const cfWarmupUntil = Date.now() + 2000;
    // -- delay ramp monitor (tempo-normalised weight transfer timing) --
    let delayMonActive = false, delayMonFoot = null, delayMonDir = null;
    let delayMonStartTime = 0, delayMonConsec = 0;
    const DELAY_QUIET_FRAMES = LAG + 1;  // tuned: 2 quiet samples 20 ms apart → 3 frames over the same 20 ms
    // One frame of the delay ramp monitor (t = frame time; also replayed over footRing from the contact)
    function delayMonFrame(t, monAz, monGy) {
        if (delayMonActive) {
            if (Math.abs(monAz - 1.0) < 0.08 && Math.abs(monGy) < 15) {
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
                let quickThr = isFwd ? 0.12 : 0.18;
                let lateThr  = isFwd ? 0.38 : 0.50;
                let dlEl = document.getElementById('p-loadBadge');
                if (dlEl) {
                    if (Math.abs(currentW) > 1500) {
                        dlEl.className='p-badge p-green'; dlEl.innerText='DELAYED ✓';
                    } else if (ratio < quickThr) { dlEl.className='p-badge p-yellow'; dlEl.innerText='QUICK'; }
                    else if (ratio <= lateThr)   { dlEl.className='p-badge p-green';  dlEl.innerText='DELAYED ✓'; }
                    else                          { dlEl.className='p-badge p-yellow'; dlEl.innerText='LATE'; }
                }
            }
        }
    }

    // -- pelvis state (identical to solo.html) --
    let gYawAbsHistory = new Array(nFrames(500)).fill(0);
    let aXPHistory     = new Array(nFrames(1000)).fill(0);
    let aZPDynHistory  = new Array(nFrames(1000)).fill(0);
    let gYawTimedBuf   = [];
    let hipActSmoothed = 0;
    let anchorSettleActive = false, anchorSettleStartTime = 0, anchorSettleLastTrigger = 0, anchorSettleHoldUntil = 0, anchorSettleBwdCount = 0, anchorSettleWindowMs = 700;
    let anchorSettleSamples = { aYP: [], gYawP: [], aLatP: [] };

    // -- audio --
    let audioCtxP = null, audioEnabledP = false;
    let prevLatBadge = '', prevBncBadge = '';

    function togglePartnerAudio() {
        if (!audioCtxP) audioCtxP = new (window.AudioContext || window.webkitAudioContext)();
        audioEnabledP = !audioEnabledP;
        document.getElementById('p-audioBtn').innerText = audioEnabledP ? '🔊 Audio: ON' : '🔇 Audio: OFF';
    }

    function playPartnerBeep(freq, dur = 0.08) {
        if (!audioEnabledP || !audioCtxP) return;
        let osc = audioCtxP.createOscillator();
        let gain = audioCtxP.createGain();
        osc.type = 'sine';
        osc.frequency.setValueAtTime(freq, audioCtxP.currentTime);
        gain.gain.setValueAtTime(0.3, audioCtxP.currentTime);
        gain.gain.exponentialRampToValueAtTime(0.01, audioCtxP.currentTime + dur);
        osc.connect(gain); gain.connect(audioCtxP.destination);
        osc.start(); osc.stop(audioCtxP.currentTime + dur);
    }

    // Foot sensor lost: two falling tones, 880 Hz → 440 Hz (same as solo.html), only with Audio ON
    function playLostAlert() {
        if (!audioEnabledP || !audioCtxP) return;
        [880, 440].forEach((freq, i) => {
            let osc = audioCtxP.createOscillator();
            let gain = audioCtxP.createGain();
            let t = audioCtxP.currentTime + i * 0.18;
            osc.type = 'square';
            osc.frequency.setValueAtTime(freq, t);
            gain.gain.setValueAtTime(0.25, t);
            gain.gain.exponentialRampToValueAtTime(0.01, t + 0.15);
            osc.connect(gain); gain.connect(audioCtxP.destination);
            osc.start(t); osc.stop(t + 0.15);
        });
    }

    // Tone when a foot sensor drops out, steady note while one sends nothing (offline or never connected)
    function checkFeetOnline(now) {
        if ((!targetLOk && prevLeftOk) || (!targetROk && prevRightOk)) playLostAlert();
        prevLeftOk  = targetLOk;
        prevRightOk = targetROk;
        if (targetLOk) leftOffSince  = 0; else if (!leftOffSince)  leftOffSince  = now;
        if (targetROk) rightOffSince = 0; else if (!rightOffSince) rightOffSince = now;
        const off = [];
        if (leftOffSince  && now - leftOffSince  >= FOOT_OFF_WARN_MS) off.push('LEFT');
        if (rightOffSince && now - rightOffSince >= FOOT_OFF_WARN_MS) off.push('RIGHT');
        const text = off.length ? '⚠ NO DATA: ' + off.join(' + ') + ' FOOT' + (off.length === 1 ? ' — steps from one foot only' : '') : '';
        if (text === footWarnText) return;
        footWarnText = text;
        const fDiv = document.getElementById('footWarnDiv');
        fDiv.innerText = text;
        fDiv.style.display = text ? 'block' : 'none';
    }

    function playDescendingSweep() {
        if (!audioEnabledP || !audioCtxP) return;
        let osc = audioCtxP.createOscillator();
        let gain = audioCtxP.createGain();
        osc.type = 'sine';
        osc.frequency.setValueAtTime(800, audioCtxP.currentTime);
        osc.frequency.linearRampToValueAtTime(350, audioCtxP.currentTime + 0.3);
        gain.gain.setValueAtTime(0.3, audioCtxP.currentTime);
        gain.gain.exponentialRampToValueAtTime(0.01, audioCtxP.currentTime + 0.3);
        osc.connect(gain); gain.connect(audioCtxP.destination);
        osc.start(); osc.stop(audioCtxP.currentTime + 0.3);
    }

    function toggleFreeze() {
        isFrozen = !isFrozen;
        if (isFrozen) {
            freezeBtn.innerText = "FROZEN";
            freezeBtn.classList.add('frozen');
        } else {
            freezeBtn.innerText = "FREEZE";
            freezeBtn.classList.remove('frozen');
        }
    }

    function applySensorData(data) {
                targetW   = data.hW;
                targetLG  = data.lG;
                targetLA  = data.lA;
                targetRG  = data.rG;
                targetRA  = data.rA;
                targetAx  = data.hAx;
                targetAy  = data.hAy;
                targetAz  = data.hAz;
                targetHOk = data.hOk;
                targetLOk = data.lOk;
                targetROk = data.rOk;
                serverError = data.err;
                serverJerk  = data.jerk;
                targetLAy  = data.lAy  ?? 0;
                targetRAy  = data.rAy  ?? 0;
                targetLGr  = data.lGr  ?? 0;
                targetRGr  = data.rGr  ?? 0;
                targetLAx  = data.lAx  ?? 0;
                targetRAx  = data.rAx  ?? 0;
                targetPOk  = data.pOk === true;
                targetPG   = data.pG   ?? 0;
                targetPA   = data.pA   ?? 1.0;
                targetPAy  = data.pAy  ?? 0;
                targetPYaw = data.pYaw ?? 0;
                targetPAx  = data.pAx  ?? 0;

                // Battery warning: blinking overlay if any active sensor ≤ 20%
                { const BATT_WARN = 20;
                  let warns = [];
                  if ((data.mBatt??0) > 0 && data.mBatt <= BATT_WARN) warns.push('Master ' + data.mBatt + '%');
                  if (targetLOk  && (data.lBatt??0) > 0 && data.lBatt <= BATT_WARN) warns.push('L ' + data.lBatt + '%');
                  if (targetROk  && (data.rBatt??0) > 0 && data.rBatt <= BATT_WARN) warns.push('R ' + data.rBatt + '%');
                  if (targetPOk  && (data.pBatt??0) > 0 && data.pBatt <= BATT_WARN) warns.push('Pelvis ' + data.pBatt + '%');
                  if (targetHOk  && (data.hBatt??0) > 0 && data.hBatt <= BATT_WARN) warns.push('Hand ' + data.hBatt + '%');
                  let wDiv = document.getElementById('battWarnDiv');
                  if (wDiv) { if (warns.length) { wDiv.innerText = '⚡ LOW BATTERY: ' + warns.join(' · '); wDiv.style.display = 'block'; } else { wDiv.style.display = 'none'; } }
                }
    }

    function onZeroBtn() {
        fetch('/tare').catch(() => {});
        tareFootOffsets();
    }

    function tareFootOffsets() {
        footL.zero();
        footR.zero();
    }

    // One tick per 100 Hz frame, with the real time step from the master clock. While the stream is
    // down, idle ticks (10 per 100 ms) keep the graphs scrolling at the same speed with empty points.
    let streamUp = false;
    openSensorStream(data => {
        streamUp = true;
        if (isFrozen) return;
        streamSync(data.ms);
        forEachFrame(data, (d, frameMs) => {
            applySensorData(d);
            partnerTick(streamTime(frameMs), frameDt(frameMs));
        });
    }, () => {
        streamUp = false;
        targetHOk = false;
        targetLOk = false;
        targetROk = false;
        targetPOk = false;
    });
    setInterval(() => {
        if (streamUp) return;
        for (let i = 0; i < nFrames(100); i++) partnerTick(Date.now(), FRAME_S);
    }, 100);

    // Interpolation & Glättungs-Schleife — one call per frame; `sampleNow` = sample time in ms,
    // `stepS` = seconds since the previous frame
    function partnerTick(sampleNow, stepS) {
        if (isFrozen) return;

        // Anzeige Oben Links
        if (targetHOk) {
            wertAnzeige.innerText = Math.round(targetW) + " g";
            wertAnzeige.style.color = targetW >= 0 ? "#00ff00" : "#ff0000";
        } else {
            wertAnzeige.innerText = "- g";
            wertAnzeige.style.color = "#888888";
        }

        // --- HAND / WAAGE (KraftGraph) ---
        if (targetHOk) {
            currentW  += (targetW - currentW) * SMOOTH_ALPHA;
            currentAx += (targetAx - currentAx) * SMOOTH_ALPHA;
            currentAy += (targetAy - currentAy) * SMOOTH_ALPHA;
            currentAz += (targetAz - currentAz) * SMOOTH_ALPHA;

            let y_kraft = 125 - (currentW / 10000) * 125; // 10000g = full scale (±10 kg)
            y_kraft = Math.max(0, Math.min(250, y_kraft));
            kraftPoints.shift(); kraftPoints.push(y_kraft);

            // Jerk
            let dWeight = Math.abs(currentW - prevWeight);
            prevWeight = currentW;
            let dAx = currentAx - prevAx;
            let dAy = currentAy - prevAy;
            let dAz = currentAz - prevAz;
            prevAx = currentAx; prevAy = currentAy; prevAz = currentAz;

            // Express both terms as per-second rates so units are consistent before combining.
            // Previously dWeight/50 mixed grams with g*15 — that was unit-incoherent.
            let dt_s = stepS;
            let forceRate  = dWeight / dt_s;                                         // g/s
            lastForceRate  = forceRate;
            let motionRate = Math.sqrt(dAx*dAx + dAy*dAy + dAz*dAz) / dt_s;        // g/s
            // Normalise: 2000 g/s force rate and 10 g/s motion rate define full scale (equal weight)
            let jerkIndex = Math.min(1.0, forceRate / 2000.0 * 0.5 + motionRate / 10.0 * 0.5);

            let y_jerk = 245 - jerkIndex * 240;
            y_jerk = Math.max(5, Math.min(245, y_jerk));
            let isJerkPeak = serverJerk; // firmware computes at native sample rate; browser duplicate was inaccurate

            jerkPoints.shift(); jerkPoints.push({ y: y_jerk, isJerkPeak: isJerkPeak });
        } else {
            kraftPoints.shift(); kraftPoints.push(null);
            jerkPoints.shift();  jerkPoints.push({ y: null, isJerkPeak: false });
            lastForceRate = 0;
        }

        // --- FRAME / CONNECTION COUPLING (no extra hardware) ---
        // Compares the lead-force impulse (dF/dt) against the pelvis's horizontal motion
        // response over a ~300 ms window. Strong force impulse + little body acceleration =
        // the force is absorbed elastically instead of moving the body (SOFT LINK).
        // Thresholds are PROVISIONAL — calibrate against your own recordings.
        // LIMITATION: this cannot distinguish a *correct* counterbalance (holding ground
        // against the connection, which is good) from a true frame collapse. Only a torso
        // sensor (thorax pitch under load) can disambiguate those two.
        {
            let pHoriz = targetPOk ? Math.sqrt(targetPAy * targetPAy + targetPAx * targetPAx) : 0; // body horizontal accel (g)
            frRateBuf.shift(); frRateBuf.push(lastForceRate);
            pHorizBuf.shift(); pHorizBuf.push(pHoriz);
            let frameEl = document.getElementById('p-frameBadge');
            if (frameEl) {
                if (targetPOk && targetHOk) {
                    let peakFR = Math.max(...frRateBuf);   // g/s
                    let peakPH = Math.max(...pHorizBuf);   // g
                    if (Math.abs(currentW) < 1500 || peakFR < 800) {
                        frameEl.className = 'p-badge'; frameEl.innerText = '— LINK';           // no active lead impulse
                    } else if (peakPH >= 0.12) {
                        frameEl.className = 'p-badge p-green';  frameEl.innerText = 'TRANSMITTED ✓';
                    } else {
                        frameEl.className = 'p-badge p-yellow'; frameEl.innerText = 'SOFT LINK ⚠';
                    }
                } else {
                    frameEl.className = 'p-badge'; frameEl.innerText = '— LINK';
                }
            }
        }

        // --- LINKER FUSS ---
        if (targetLOk) {
            currentLG += (targetLG - currentLG) * SMOOTH_ALPHA;
            currentLA += (targetLA - currentLA) * SMOOTH_ALPHA;

            let leftImpactDev = Math.max(0, Math.abs(currentLA) - 1.0); // only penalise impacts above 1g, not foot-lifting
            let leftQuality  = Math.abs(currentLG) / (1.0 + leftImpactDev * 2.0);
            let y_lg = 250 - (leftQuality / 300) * 250;
            y_lg = Math.max(0, Math.min(250, y_lg));
            let isLeftErr = (serverError === 1 || serverError === 3) || (Math.abs(currentLA) > 1.5 && Math.abs(currentLG) < 80.0);

            leftFootPoints.shift(); leftFootPoints.push({ y: y_lg, isError: isLeftErr });
        } else {
            leftFootPoints.shift(); leftFootPoints.push({ y: null, isError: false });
        }

        // --- RECHTER FUSS ---
        if (targetROk) {
            currentRG += (targetRG - currentRG) * SMOOTH_ALPHA;
            currentRA += (targetRA - currentRA) * SMOOTH_ALPHA;

            let rightImpactDev = Math.max(0, Math.abs(currentRA) - 1.0); // only penalise impacts above 1g, not foot-lifting
            let rightQuality = Math.abs(currentRG) / (1.0 + rightImpactDev * 2.0);
            let y_rg = 250 - (rightQuality / 300) * 250;
            y_rg = Math.max(0, Math.min(250, y_rg));
            let isRightErr = (serverError === 2 || serverError === 3) || (Math.abs(currentRA) > 1.5 && Math.abs(currentRG) < 80.0);

            rightFootPoints.shift(); rightFootPoints.push({ y: y_rg, isError: isRightErr });
        } else {
            rightFootPoints.shift(); rightFootPoints.push({ y: null, isError: false });
        }

        // === STEP DETECTION (same algorithm as solo.html) ===
        // A step = a foot LANDING (FootLandingDetector in common.js), reported ~100 ms after the contact
        // once confirmed; stepAt = time of the contact.
        const now = sampleNow;
        const dt  = stepS;
        if (streamUp) checkFeetOnline(now);   // stream down = Wi-Fi lost, says nothing about the feet
        let gPitchL_s = targetLG, gPitchR_s = targetRG;   // + = toes up
        let landL = footL.update(targetLOk, now, dt, targetLG, targetLAx, targetLAy, targetLA);
        let landR = footR.update(targetROk, now, dt, targetRG, targetRAx, targetRAy, targetRA);
        let aZL_s = footL.aZf, aZR_s = footR.aZf;         // foot-flat frame: ≈ 1 g standing flat
        if (Date.now() < cfWarmupUntil) { landL = null; landR = null; heldLanding = null; }
        // A landing held back in the last frame (both feet confirmed at once) comes now
        if (heldLanding) {
            if (heldLanding.foot === "L" && !landL) landL = heldLanding.landing;
            else if (heldLanding.foot === "R" && !landR) landR = heldLanding.landing;
            heldLanding = null;
        }
        let detFoot = null;
        if (landL && landR) {  // both at once: the earlier contact now, the other one in the next frame
            detFoot = (landL.ms <= landR.ms) ? "L" : "R";
            heldLanding = detFoot === "L" ? { foot: "R", landing: landR } : { foot: "L", landing: landL };
        }
        else if (landL)  detFoot = "L";
        else if (landR)  detFoot = "R";
        let landing = detFoot === "L" ? landL : detFoot === "R" ? landR : null;
        let stepAt = landing ? landing.ms : now;

        // Lockout + alternation guard: L→L without R in between is a settling jolt, not a step. Only while
        // the other foot sends (else every step would be "same foot twice" and the badges would freeze
        // after the first one), and not after a pause (ALT_PAUSE_MS). solo.html also has a 130 ms
        // lockout across both feet and lets a clear contact of the same foot pass (ALT_REAL_DEG).
        let lockMs = Math.max(180, Math.min(320, stepDurationMs * 0.55));
        if (detFoot === "L") {
            if (stepAt - lastStepTimeLeft < lockMs) detFoot = null;
            else { lastStepTimeLeft = stepAt; if (lastActiveFoot === "L" && targetROk && stepAt - lastStepTimestamp < ALT_PAUSE_MS) detFoot = null; }
        } else if (detFoot === "R") {
            if (stepAt - lastStepTimeRight < lockMs) detFoot = null;
            else { lastStepTimeRight = stepAt; if (lastActiveFoot === "R" && targetLOk && stepAt - lastStepTimestamp < ALT_PAUSE_MS) detFoot = null; }
        }

        if (detFoot) {
            lastActiveFoot = detFoot;
            let isLeft = detFoot === "L";
            // Foot angle 20 ms before the contact (θ + = toes up)
            let activeTheta = Math.round(landing.theta);
            activeTheta = Math.max(-45, Math.min(45, activeTheta));
            // Step duration tracking
            let stepDur = Math.max(200, Math.min(1500, stepAt - lastStepTimestamp));
            lastStepTimestamp = stepAt; stepDurationMs = stepDur;
            // Direction: heel first (θ ≥ 0) = forward, toes first = backward — unless the step began with a
            // toe-off (toeOff): then it is a forward step onto the ball
            let activeDir = landing.theta < 0 && !landing.toeOff ? "BACKWARD" : "FORWARD";
            // Ambiguous zone override: θ trend before the contact (see FootSensor)
            if (activeTheta > 0 && activeTheta < 10 && !landing.toeOff) {
                let trend = landing.trend;
                if (trend !== null) {
                    let trendThr = activeTheta > 5 ? 0.5 : 0.8;
                    if      (trend >  trendThr) activeDir = "FORWARD";
                    else if (trend < -trendThr) activeDir = "BACKWARD";
                    else                   activeDir = "AMBIGUOUS";
                } else { activeDir = "AMBIGUOUS"; }
            }
            // Hip-Foot Coupling badge (fires on each confirmed step)
            if (targetPOk && gYawTimedBuf.length >= 3) {
                let peak = gYawTimedBuf.reduce((a,b) => b.v > a.v ? b : a);
                let leadMs = stepAt - peak.t;
                let hfEl = document.getElementById('p-couplingBadge');
                if (hfEl) {
                    if      (leadMs > 100) { hfEl.className='p-badge p-green';  hfEl.innerText='HIP LEADS'; }
                    else if (leadMs > 40)  { hfEl.className='p-badge p-yellow'; hfEl.innerText='IN SYNC'; }
                    else                   { hfEl.className='p-badge p-red';    hfEl.innerText='HIP LAGS'; }
                }
            }
            // Anchor Settle — AMBIGUOUS steps extend the window only within the first 2000ms (anchor triple duration at 60BPM)
            if (anchorSettleActive && targetPOk && activeDir === "AMBIGUOUS") {
                if (stepAt - anchorSettleStartTime < 2000 && anchorSettleBwdCount < 2) {
                    anchorSettleLastTrigger = stepAt;
                }
            }
            // Only a clear FORWARD step force-evaluates (≥1 bwd) or cancels (no bwd yet)
            if (anchorSettleActive && targetPOk && activeDir === "FORWARD") {
                if (anchorSettleBwdCount >= 1) {
                    anchorSettleLastTrigger = 0; // forces evaluation on next setInterval tick
                } else {
                    anchorSettleActive = false; anchorSettleBwdCount = 0;
                    let ab = document.getElementById('p-anchorBadge');
                    if (ab && ab.innerText === 'MEASURING...') { ab.className='p-badge'; ab.innerText='— ANCHOR'; }
                }
            }

            // Anchor Settle trigger — start fresh on first backward step, extend deadline on each subsequent one
            if (activeDir === "BACKWARD" && now >= anchorSettleHoldUntil) {
                if (!anchorSettleActive) {
                    anchorSettleActive = true; anchorSettleStartTime = stepAt;
                    anchorSettleSamples = { aYP: [], gYawP: [], aLatP: [] };
                    anchorSettleBwdCount = 0;
                }
                anchorSettleBwdCount++;
                anchorSettleWindowMs = Math.min(400, Math.max(280, Math.round(stepDurationMs * 0.55)));
                if (anchorSettleBwdCount <= 2) {
                    anchorSettleLastTrigger = stepAt;
                }
                let ab = document.getElementById('p-anchorBadge');
                if (ab) { ab.className='p-badge'; ab.innerText='MEASURING...'; }
                let hse0 = document.getElementById('p-hipSettleBadge');
                if (hse0) { hse0.className='p-badge'; hse0.style.cssText='background:#1e272e;color:#8b949e;'; hse0.innerText='MEASURING...'; }
            }
            // Landing jerk, same scale as solo.html (internal = 4 × g/s, see IMPACT_HARD_GS); one hard limit for all zones
            let activeJerk_p = landing.jerk * 4;
            const jerkThr    = IMPACT_HARD_GS * 4;
            const jerkThrMod = IMPACT_MODERATE_GS * 4;
            // Direction badge: reliable only at θ-zone extremes, or after a toe-off (forward onto the ball)
            let dirEl = document.getElementById('p-dirBadge');
            let angEl = document.getElementById('p-angleVal');
            let strEl = document.getElementById('p-strikeBadge');
            let fStr = isLeft ? ' L' : ' R';
            if (dirEl) {
                if      (activeTheta >= 8 || landing.toeOff) { dirEl.className='p-badge p-blue'; dirEl.innerText='➡ FWD'+fStr; }
                else if (activeTheta < -8)  { dirEl.className='p-badge p-purple'; dirEl.innerText='⬅ BACK'+fStr; }
                else                        { dirEl.className='p-badge';          dirEl.innerText='—'+fStr; }
            }
            if (angEl) angEl.innerText = activeTheta + '°';
            // Strike badge: landing quality, direction-agnostic
            if (strEl) {
                if (activeTheta >= 8) {
                    if (activeJerk_p > jerkThr) { strEl.className='p-badge p-red';    strEl.innerText='HEEL SLAM ⚠'; playPartnerBeep(500); }
                    else                        { strEl.className='p-badge p-green';  strEl.innerText='HEEL STRIKE ✓'; }
                } else if (activeTheta < -8) {
                    if (activeJerk_p > jerkThr) { strEl.className='p-badge p-red';    strEl.innerText='TOE JAM ⚠'; playPartnerBeep(500); }
                    else                        { strEl.className='p-badge p-green';  strEl.innerText='TOE-FIRST ✓'; }
                } else {
                    if      (activeJerk_p > jerkThr)    { strEl.className='p-badge p-red';    strEl.innerText='HARD IMPACT ⚠'; playPartnerBeep(500); }
                    else if (activeJerk_p > jerkThrMod) { strEl.className='p-badge p-yellow'; strEl.innerText='MODERATE'; }
                    else                                { strEl.className='p-badge p-green';  strEl.innerText='SOFT ✓'; }
                }
            }
            // Start delay ramp monitor
            delayMonActive = true; delayMonFoot = detFoot; delayMonDir = activeDir;
            delayMonStartTime = stepAt; delayMonConsec = 0;
            let dlEl = document.getElementById('p-loadBadge');
            if (dlEl) { dlEl.className='p-badge'; dlEl.innerText='…'; }
            for (const f of footRing) if (f.t >= stepAt) delayMonFrame(f.t, isLeft ? f.aZL : f.aZR, isLeft ? f.gPitchL : f.gPitchR);
        }
        footRing.push({ t: now, aZL: aZL_s, aZR: aZR_s, gPitchL: gPitchL_s, gPitchR: gPitchR_s });
        if (footRing.length > FOOT_RING_LEN) footRing.shift();

        // === DELAY RAMP MONITOR — tempo-normalised weight transfer timing (see delayMonFrame) ===
        if (delayMonActive) delayMonFrame(now, delayMonFoot === "L" ? aZL_s : aZR_s, delayMonFoot === "L" ? gPitchL_s : gPitchR_s);

        // === PELVIS METRICS (all 5 — same thresholds as solo.html, no level gating) ===
        // Axis mapping identical to solo.html (since commit 263879a) and the docs:
        // pA = accel_z = vertical (+1 g at rest), pAy = accel_y = sagittal, pAx = accel_x = lateral.
        // (Previously still the pre-263879a mapping: pA as lateral, -pAy as vertical, pAx as sagittal.)
        let gYawP_p = targetPYaw, aZP_p = targetPA, aYP_p = targetPAy, aXP_p = targetPAx;
        if (targetPOk) {
            document.getElementById('pelvisInfoDiv').style.visibility = 'visible';
            // Hip Activation — rolling max of |gYawP| over 500ms, IIR-smoothed
            gYawAbsHistory.shift(); gYawAbsHistory.push(Math.abs(gYawP_p));
            let gYawPeak = Math.max(...gYawAbsHistory);
            hipActSmoothed += (gYawPeak - hipActSmoothed) * emaAlpha(0.1);
            let hipEl = document.getElementById('p-hipActBadge');
            if (hipEl) {
                let hipThrActive = Math.round(45 * 500 / Math.max(400, stepDurationMs));
                let hipThrMod    = Math.round(25 * 500 / Math.max(400, stepDurationMs));
                if      (hipActSmoothed >= hipThrActive) { hipEl.className='p-badge p-green';  hipEl.innerText='🌀 ACTIVE'; }
                else if (hipActSmoothed >= hipThrMod)    { hipEl.className='p-badge p-yellow'; hipEl.innerText='MODERATE'; }
                else                                     { hipEl.className='p-badge p-red';    hipEl.innerText='STIFF HIPS'; }
            }
            // Lateral Stability — variance of aXP over 1s
            aXPHistory.shift(); aXPHistory.push(aXP_p);
            let aXMean = aXPHistory.reduce((a,b)=>a+b,0) / aXPHistory.length;
            let aXVar  = aXPHistory.reduce((a,b)=>a+(b-aXMean)**2,0) / aXPHistory.length;
            let latEl = document.getElementById('p-slotBadge');
            if (latEl) {
                if      (aXVar < 0.004) { latEl.className='p-badge p-green';  latEl.innerText='STABLE'; }
                else if (aXVar < 0.015) { latEl.className='p-badge p-yellow'; latEl.innerText='SLIGHT SWAY'; }
                else if (Math.abs(currentW) > 1500) { latEl.className='p-badge p-yellow'; latEl.innerText='SLIGHT SWAY'; }
                else                    { latEl.className='p-badge p-red';    latEl.innerText='LATERAL SWAY';
                    if (prevLatBadge !== 'LATERAL SWAY') playPartnerBeep(400, 0.25);
                }
                prevLatBadge = latEl.innerText;
            }
            // Vertical Bounce — variance of dynamic aZP (gravity removed) over 1s
            aZPDynHistory.shift(); aZPDynHistory.push(aZP_p - 1.0);
            let aZMean = aZPDynHistory.reduce((a,b)=>a+b,0) / aZPDynHistory.length;
            let aZVar  = aZPDynHistory.reduce((a,b)=>a+(b-aZMean)**2,0) / aZPDynHistory.length;
            let bncEl = document.getElementById('p-bounceBadge');
            if (bncEl) {
                if      (aZVar < 0.006) { bncEl.className='p-badge p-green';  bncEl.innerText='GROUNDED'; }
                else if (aZVar < 0.038) { bncEl.className='p-badge p-yellow'; bncEl.innerText='SLIGHT BOUNCE'; }
                else                    { bncEl.className='p-badge p-red';    bncEl.innerText='BOUNCY';
                    if (prevBncBadge !== 'BOUNCY') { playPartnerBeep(600, 0.08); setTimeout(()=>playPartnerBeep(600, 0.08), 130); }
                }
                prevBncBadge = bncEl.innerText;
            }
            // gYaw timed ring — {t, v} pairs, 600ms window (for hip-foot coupling)
            gYawTimedBuf.push({ t: now, v: Math.abs(gYawP_p) });
            while (gYawTimedBuf.length > 0 && now - gYawTimedBuf[0].t > 600) gYawTimedBuf.shift();
            // Anchor Settle — collect samples only (timer evaluation is outside pelvicOk to survive brief sensor dropouts)
            if (anchorSettleActive) {
                anchorSettleSamples.aYP.push(aYP_p);
                anchorSettleSamples.gYawP.push(Math.abs(gYawP_p));
                anchorSettleSamples.aLatP.push(aXP_p);
            }
        } else {
            document.getElementById('pelvisInfoDiv').style.visibility = 'hidden';
        }

        // Timer evaluation outside pelvicOk — survives brief sensor dropouts
        if (anchorSettleActive && now - anchorSettleLastTrigger >= anchorSettleWindowMs) {
            anchorSettleActive = false;
            if (anchorSettleBwdCount >= 1) {   // same as solo: one backward step is enough (flat anchor steps are often not classed BACKWARD)
                let n = anchorSettleSamples.aYP.length;
                if (n >= nFrames(60)) {
                    let half = Math.floor(n/2);
                    let earlyAY  = anchorSettleSamples.aYP.slice(0,half),  lateAY  = anchorSettleSamples.aYP.slice(half);
                    let earlyYaw = anchorSettleSamples.gYawP.slice(0,half), lateYaw = anchorSettleSamples.gYawP.slice(half);
                    let earlyAYMag = earlyAY.reduce((a,b)=>a+Math.abs(b),0)/earlyAY.length;
                    let lateAYMag  = lateAY.reduce((a,b)=>a+Math.abs(b),0)/lateAY.length;
                    let earlyYawM  = earlyYaw.reduce((a,b)=>a+b,0)/earlyYaw.length;
                    let lateYawM   = lateYaw.reduce((a,b)=>a+b,0)/lateYaw.length;
                    let decelScore   = Math.min(1,Math.max(0,(earlyAYMag-lateAYMag+0.05)/0.25));
                    let yawDampScore = Math.min(1,Math.max(0,(earlyYawM-lateYawM)/25));
                    let lateYawVar   = lateYaw.reduce((a,b)=>a+(b-lateYawM)**2,0)/lateYaw.length;
                    let stabilScore  = Math.max(0, 1-lateYawVar/400);
                    let score = Math.round((decelScore*0.35+yawDampScore*0.35+stabilScore*0.30)*100);
                    let ab = document.getElementById('p-anchorBadge');
                    if (ab) {
                        if      (score >= 42) { ab.className='p-badge p-green';  ab.innerText='ANCHORED ('+score+')'; }
                        else if (score >= 30) { ab.className='p-badge p-yellow'; ab.innerText='SETTLING ('+score+')'; }
                        else                  { ab.className='p-badge p-red';    ab.innerText='UNSTABLE ('+score+')'; playDescendingSweep(); }
                    }
                    let earlyLat    = anchorSettleSamples.aLatP.slice(0, half);
                    let lateLat     = anchorSettleSamples.aLatP.slice(half);
                    let earlyLatPeak = Math.max(...earlyLat.map(v => Math.abs(v)));
                    let lateLatMean  = lateLat.reduce((a,b) => a+b, 0) / lateLat.length;
                    let lateLatVar   = lateLat.reduce((a,b) => a + (b - lateLatMean)**2, 0) / lateLat.length;
                    let hse = document.getElementById('p-hipSettleBadge');
                    if (hse) {
                        hse.style.cssText = '';
                        if      (earlyLatPeak > 0.30)                           { hse.className='p-badge p-yellow'; hse.innerText='OVERSWING ⚠'; }
                        else if (earlyLatPeak > 0.10 && lateLatVar < 0.015)     { hse.className='p-badge p-green';  hse.innerText='HIP SETTLE ✓'; }
                        else if (earlyLatPeak > 0.05)                           { hse.className='p-badge p-yellow'; hse.innerText='SLIGHT SETTLE'; }
                        else                                                     { hse.className='p-badge p-red';    hse.innerText='NO HIP SETTLE'; }
                    }
                    anchorSettleHoldUntil = now + 3000;
                } else {
                    let ab = document.getElementById('p-anchorBadge');
                    if (ab) { ab.className='p-badge'; ab.innerText='— ANCHOR'; }
                    anchorSettleHoldUntil = now + 3000;
                }
            } else {
                let ab = document.getElementById('p-anchorBadge');
                if (ab && ab.innerText === 'MEASURING...') { ab.className='p-badge'; ab.innerText='— ANCHOR'; }
                anchorSettleHoldUntil = now + 3000;
            }
        }

    }

    function draw() {
        if (!isFrozen) {
            drawKraftGraph();
            drawKombiGraph();
        }
        requestAnimationFrame(draw);
    }
    requestAnimationFrame(draw);

    function drawKraftGraph() {
        ctxKraft.clearRect(0, 0, canvasKraft.width, canvasKraft.height);
        
        // Nulllinie
        ctxKraft.strokeStyle = 'rgba(255, 255, 255, 0.2)'; 
        ctxKraft.lineWidth = 2;
        ctxKraft.beginPath(); ctxKraft.moveTo(0, 125); ctxKraft.lineTo(canvasKraft.width, 125); ctxKraft.stroke();

        ctxKraft.lineWidth = 6;
        let drawing = false;
        let isGreen = true;

        for (let i = 0; i < kraftPoints.length; i++) {
            let val = kraftPoints[i];
            let x = i * xStep;

            if (val === null) {
                if (drawing) {
                    ctxKraft.stroke();
                    drawing = false;
                }
                continue;
            }

            let nextIsGreen = (val < 125);

            if (!drawing) {
                ctxKraft.beginPath();
                ctxKraft.strokeStyle = nextIsGreen ? '#00ff00' : '#ff0000';
                ctxKraft.moveTo(x, val);
                isGreen = nextIsGreen;
                drawing = true;
            } else {
                if (nextIsGreen !== isGreen) {
                    ctxKraft.lineTo(x, val);
                    ctxKraft.stroke();
                    ctxKraft.beginPath();
                    ctxKraft.strokeStyle = nextIsGreen ? '#00ff00' : '#ff0000';
                    ctxKraft.moveTo(x, val);
                    isGreen = nextIsGreen;
                } else {
                    ctxKraft.lineTo(x, val);
                }
            }
        }
        if (drawing) ctxKraft.stroke();
    }

    function drawKombiGraph() {
        ctxKombi.clearRect(0, 0, canvasKombi.width, canvasKombi.height);
        
        // Nulllinie
        ctxKombi.strokeStyle = 'rgba(255, 255, 255, 0.2)';
        ctxKombi.lineWidth = 2;
        ctxKombi.beginPath(); ctxKombi.moveTo(0, 125); ctxKombi.lineTo(canvasKombi.width, 125); ctxKombi.stroke();

        // Fehler-Markierungen (vertikal)
        for (let i = 0; i < maxPoints; i++) {
            let x = i * xStep;
            let leftErr  = leftFootPoints[i].isError;
            let rightErr = rightFootPoints[i].isError;
            let jerkPeak = jerkPoints[i].isJerkPeak;

            if (leftErr || rightErr || jerkPeak) {
                ctxKombi.beginPath();
                ctxKombi.setLineDash([]); 

                if (leftErr && rightErr) {
                    ctxKombi.strokeStyle = '#ff0000'; 
                    ctxKombi.lineWidth = 3;
                } else if (leftErr) {
                    ctxKombi.strokeStyle = 'rgba(0, 255, 255, 0.9)'; 
                    ctxKombi.lineWidth = 2;
                } else if (rightErr) {
                    ctxKombi.strokeStyle = 'rgba(255, 0, 255, 0.9)'; 
                    ctxKombi.lineWidth = 2;
                } else if (jerkPeak) {
                    ctxKombi.strokeStyle = 'rgba(255, 255, 0, 0.6)'; 
                    ctxKombi.setLineDash([4, 4]);
                    ctxKombi.lineWidth = 2;
                }

                ctxKombi.moveTo(x, 0);
                ctxKombi.lineTo(x, canvasKombi.height);
                ctxKombi.stroke();
                ctxKombi.setLineDash([]); 
            }
        }

        // Linien zeichnen mit Unterbrechung bei offline (null)
        drawSeries(ctxKombi, leftFootPoints, '#00ffff', 4);  // Links (Cyan)
        drawSeries(ctxKombi, rightFootPoints, '#ff00ff', 4); // Rechts (Magenta)
        drawSeries(ctxKombi, jerkPoints, '#ffff00', 3);      // Jerk (Gelb)
    }

    // Hilfsfunktion zum Zeichnen von Punktfolgen mit Unterbrechungen
    function drawSeries(ctx, points, color, width) {
        ctx.lineWidth = width;
        ctx.strokeStyle = color;
        let drawing = false;

        for (let i = 0; i < points.length; i++) {
            let pt = points[i];
            let x = i * xStep;

            if (pt.y === null) {
                if (drawing) {
                    ctx.stroke();
                    drawing = false;
                }
                continue;
            }

            if (!drawing) {
                ctx.beginPath();
                ctx.moveTo(x, pt.y);
                drawing = true;
            } else {
                ctx.lineTo(x, pt.y);
            }
        }
        if (drawing) ctx.stroke();
    }
