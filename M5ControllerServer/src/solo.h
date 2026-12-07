#ifndef SOLO_H
#define SOLO_H

const char HTML_SOLO_PAGE[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, maximum-scale=1.0, user-scalable=no">
    <title>WCS Solo-Training Dashboard</title>
    <style>
                :root {
            --bg-color: #0b0e14;
            --card-bg: rgba(20, 20, 30, 0.15);
            --accent-left: #00f0ff;
            --accent-right: #ff007f;
            --text-color: #f0f6fc;
            --ok-color: #2ea043;
            --warn-color: #d29922;
            --danger-color: #f85149;
        }

                body {
            background: transparent;
            color: var(--text-color);
            font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, Helvetica, Arial, sans-serif;
            margin: 0;
            padding: 12px;
            box-sizing: border-box;
            display: flex;
            flex-direction: column;
            gap: 12px;
            min-height: 100vh;
        }

        #camera-feed {
            position: fixed;
            top: 0;
            left: 0;
            width: 100vw;
            height: 100vh;
            object-fit: cover;
            z-index: -1;
        }

        header {
            display: flex;
            justify-content: space-between;
            align-items: center;
            padding-bottom: 8px;
            border-bottom: 1px solid rgba(255, 255, 255, 0.1);
        }

        h1 { margin: 0; font-size: 1.4rem; font-weight: 800; background: linear-gradient(90deg, var(--accent-left), var(--accent-right)); -webkit-background-clip: text; -webkit-text-fill-color: transparent; }

        .audio-toggle {
            background: rgba(255, 255, 255, 0.1);
            border: 1px solid rgba(255, 255, 255, 0.2);
            color: #fff;
            padding: 6px 12px;
            border-radius: 6px;
            cursor: pointer;
            font-weight: bold;
        }

        /* GRID LAYOUT */
        .dashboard-grid {
            display: grid;
            grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
            gap: 12px;
        }

                .card {
            background: var(--card-bg);
            border: 1px solid rgba(255, 255, 255, 0.25);
            border-radius: 10px;
            padding: 6px 10px;
            backdrop-filter: none;
            -webkit-backdrop-filter: none;
            box-shadow: 0 4px 12px rgba(0, 0, 0, 0.3);
            text-shadow: 0 1px 3px rgba(0,0,0,0.9);
            min-width: 0;
        }

                .card-flash {
            animation: flashCard 0.3s ease-out;
        }

        @keyframes flashCard {
            0% { border-color: rgba(255, 255, 255, 0.8); box-shadow: 0 0 12px rgba(255, 255, 255, 0.4); }
            100% { border-color: rgba(255, 255, 255, 0.1); box-shadow: none; }
        }

        /* METRICS & GAUGES */
        .metric-value { font-size: 2rem; font-weight: bold; text-shadow: 0 1px 3px rgba(0,0,0,0.9); }
        .badge { display: inline-block; padding: 2px 8px; border-radius: 12px; font-size: 0.75rem; font-weight: bold; margin-left: 6px; text-shadow: 0 1px 3px rgba(0,0,0,0.9); white-space: nowrap; line-height: 1.2; }
        /* Fixed line-height: with "normal", a colour emoji in the text (➡ FWD, 🚀 POWER PUSH on Android) makes
           the badge taller than its "—" placeholder, so the step card and the cards above it jumped. */
        .badge-green { background: var(--ok-color); color: #fff; }
        .badge-yellow { background: var(--warn-color); color: #000; }
        .badge-red { background: var(--danger-color); color: #fff; }

        /* CANVASES — absolute-fill inside #canvas-wrapper; pixel dims set by ResizeObserver */
        canvas {
            position: absolute;
            top: 0; left: 0;
            width: 100%;
            height: 100%;
            display: block;
        }

        .bar-container { height: 8px; background: rgba(255,255,255,0.1); border-radius: 4px; overflow: hidden; margin-top: 4px; }
        .bar-fill { height: 100%; width: 0%; transition: width 0.1s ease; }

        /* STANCE TIMELINE */
        .stance-timeline {
            display: flex;
            height: 30px;
            background: rgba(0,0,0,0.4);
            border-radius: 6px;
            overflow: hidden;
            position: relative;
            margin-top: 8px;
        }
        .stance-indicator { height: 100%; position: absolute; top: 0; }
        .stance-left { background: var(--accent-left); opacity: 0.8; }
        .stance-right { background: var(--accent-right); opacity: 0.8; }
        .stance-double { background: #e3b341; opacity: 0.9; }

        /* ====================================================
           CARD TITLE
           ==================================================== */
        /* Titles and row labels sit on the near-transparent cards (camera behind them). Grey text with
           the cards' soft dark shadow smeared on light backgrounds, so they get their own dark backing
           like the badges: light text, no blur shadow, readable over any camera image. */
        .card-title, .row-label {
            background: rgba(13, 17, 23, 0.5);  /* half see-through: camera stays visible behind */
            color: #e6edf3;
            text-shadow: none;
            border-radius: 6px;
            padding: 1px 6px;
            font-weight: 600;
        }
        .card-title {
            font-size: 0.8rem;
            margin-bottom: 6px;
            width: fit-content;
            max-width: 100%;
            box-sizing: border-box;
        }
        .row-label { font-size: 0.78rem; -webkit-box-decoration-break: clone; box-decoration-break: clone; }  /* backing on each wrapped line */

        /* ====================================================
           GRAPH CARD & CANVAS WRAPPER
           ==================================================== */
        #graphCard {
            display: flex;
            flex-direction: column;
            min-height: 0;
        }

        /* Sized to 160px in portrait; flex:1 in landscape via media query below */
        #canvas-wrapper {
            position: relative;
            height: 160px;
            background: rgba(0, 0, 0, 0.15);
            border: 1px solid rgba(255, 255, 255, 0.2);
            border-radius: 6px;
            overflow: hidden;
        }

        /* ====================================================
           MAIN LAYOUT WRAPPER (graph + metric cards)
           ==================================================== */
        #main-layout {
            display: flex;
            flex-direction: column;
            gap: 12px;
            flex: 1;
            min-height: 0;
        }

        /* ====================================================
           PORTRAIT — single-column, scrollable (default)
           ==================================================== */
        @media (orientation: portrait) {
            body { min-height: 100vh; }
            .dashboard-grid {
                grid-template-columns: repeat(auto-fit, minmax(280px, 1fr));
                gap: 12px;
            }
            .hud-spacer { display: none; }
        }

        /* ====================================================
           LANDSCAPE — left: graph (bottom-half) + right: 2×2 grid
           ==================================================== */
        @media (orientation: landscape) {
            body {
                min-height: unset;
                height: 100vh;
                overflow: hidden;
                padding: 6px 10px;
                gap: 6px;
            }
            header { padding-bottom: 4px; }
            h1 { font-size: 1.05rem; }
            .audio-toggle { padding: 4px 8px; font-size: 0.78rem; }
            .card-title { font-size: 0.72rem; margin-bottom: 3px; }

            /* Left (graph) + right (metric cards) side by side */
            #main-layout {
                flex-direction: row;
                gap: 8px;
                overflow: hidden;
            }

            /* Graph: bottom ~50% of left column; top half stays empty (camera visible) */
            #graphCard {
                flex: 0 0 45%;
                height: 52%;
                align-self: flex-end;
                overflow: hidden;
            }

            /* Canvas wrapper grows to fill graphCard */
            #canvas-wrapper {
                flex: 1;
                height: auto;
                min-height: 0;
            }

            /* Right column: 2×2 grid fills full height */
            .dashboard-grid {
                flex: 1;
                grid-template-columns: 1fr 1fr;
                grid-template-rows: 1fr 1fr;
                gap: 6px;
                align-content: stretch;
                overflow: hidden;
                min-height: 0;
            }

            .hud-spacer { display: block; }

            .card { padding: 5px 8px; height: 100%; box-sizing: border-box; min-height: 0; }
            .metric-value { font-size: 1.4rem; }
            .stance-timeline { height: 22px; margin-top: 4px; }
            .bar-container { margin-top: 2px; }

            /* ADV: narrow graph to make room for grounding card */
            main.level-advanced #graphCard {
                flex: 0 0 26%;
            }
            main.level-advanced #groundingCard {
                display: flex !important;
                flex-direction: column;
                justify-content: space-around;
                flex: 0 0 17%;
                height: 52%;
                align-self: flex-end;
                overflow: hidden;
            }
        }

        /* --- LEVEL-BASED VISIBILITY --- */

        /* BEGINNER: only step direction + strikeBadge + ROLL visible; hide Double Stance, ASI, jerk, and the advanced lower badges (keep rollSmoothBadge) */
        main.level-beginner #doubleStanceCard,
        main.level-beginner #asiCard,
        main.level-beginner .jerk-section,
        main.level-beginner #powerBadge,
        main.level-beginner #loadBadge,
        main.level-beginner #rollBadge,
        main.level-beginner #delayBadge,
        main.level-beginner #ballHeelBadge,
        main.level-beginner #heelBallBadge,
        main.level-beginner .bar-container { display: none !important; }
        .step-lower-badges { display:grid; grid-template-columns:1fr 1fr; gap:3px; margin-top:3px; }
        .step-lower-badges .badge { display:block; text-align:center; margin-left:0; box-sizing:border-box; white-space:nowrap; overflow:hidden; font-size:min(2.9vw,11px); }
        /* 7 badges in 2 columns: the last one spans the row. Kept in CSS, not inline — the step logic
           rewrites the badges' inline style, and the 4-column landscape layout below overrides it. */
        .step-lower-badges #heelBallBadge { grid-column: 1 / -1; }

        /* BEGINNER: push sole visible card to bottom-right */
        main.level-beginner #stepCard { grid-column: 2; grid-row: 2; }

        /* INTERMEDIATE: step card full (with jerk + power push); Double Stance visible; hide ASI, load/roll badges */
        main.level-intermediate #asiCard,
        main.level-intermediate #loadBadge,
        main.level-intermediate #rollBadge { display: none !important; }

        /* INTERMEDIATE: push both visible cards to bottom row */
        main.level-intermediate #doubleStanceCard { grid-column: 1; grid-row: 2; }
        main.level-intermediate #stepCard         { grid-column: 2; grid-row: 2; }

        /* ADVANCED: everything visible — no rules needed */
        /* Grounding card: visible in ADV (any orientation) */
        main.level-advanced #groundingCard { display: flex !important; flex-direction: column; }

        /* --- PELVIS CARD --- */
        /* Hidden by default; JS sets display when sensor comes online */
        #pelvicCard { display: none; }

        /* Level gating for pelvis sub-sections */
        main.level-beginner     .pelvis-int,
        main.level-beginner     .pelvis-adv { display: none !important; }
        main.level-intermediate .pelvis-adv { display: none !important; }

        /* Lock pelvis card to top-left slot in landscape grid */
        @media (orientation: landscape) {
            #pelvicCard { grid-column: 1; grid-row: 1; overflow: hidden; }

            /* ADV + pelvis/thorax online = up to ~14 rows — too many for a half-height cell.
               Layout: Core spans the left column over the top TWO rows; Double Stance + ASI
               stack in the right column's top two rows; Last Step runs FULL WIDTH along the
               bottom, so its 7 badges flow 4-up in two rows instead of clipping. Core badges
               keep their normal, readable size. */
            main.level-advanced.core-online .dashboard-grid {
                grid-template-columns: 1fr 1fr;
                grid-template-rows: minmax(0, 1fr) minmax(0, 1fr) minmax(0, auto);
            }
            main.level-advanced.core-online #pelvicCard       { grid-column: 1; grid-row: 1 / 3; }
            main.level-advanced.core-online #doubleStanceCard { grid-column: 2; grid-row: 1; }
            main.level-advanced.core-online #asiCard          { grid-column: 2; grid-row: 2; }
            main.level-advanced.core-online #stepCard         { grid-column: 1 / -1; grid-row: 3; overflow: hidden; }

            /* Core: tighten vertical rhythm only (0 margin + line-height) — font stays default/readable */
            main.level-advanced.core-online #pelvicCard .card-title { margin-bottom: 2px; }
            main.level-advanced.core-online #pelvicCard #pelvisRows > div,
            main.level-advanced.core-online #pelvicCard #torsoRows > div { margin-bottom: 0 !important; line-height: 1.15; }
            main.level-advanced.core-online #pelvicCard .badge { padding: 1px 7px; line-height: 1.15; }
            main.level-advanced.core-online #pelvicCard #torsoRows > .pelvis-int:first-child { margin: 3px 0 1px !important; padding-top: 3px !important; }

            /* Last Step is full-width at the bottom → badges flow 4 across in 2 rows */
            main.level-advanced.core-online #stepCard .card-title { margin-bottom: 3px; }
            main.level-advanced.core-online #stepCard .step-lower-badges { grid-template-columns: repeat(4, 1fr); gap: 3px; margin-top: 3px; }
            main.level-advanced.core-online #stepCard #heelBallBadge { grid-column: auto; }

            /* Double Stance + ASI: compact numbers/bar so content stays inside the card box
               (big 1.4rem metrics + 22px bar otherwise bleed past the bottom border). */
            main.level-advanced.core-online #doubleStanceCard,
            main.level-advanced.core-online #asiCard { overflow: hidden; }
            main.level-advanced.core-online #doubleStanceCard .card-title,
            main.level-advanced.core-online #asiCard .card-title { margin-bottom: 2px; line-height: 1.1; }
            main.level-advanced.core-online #doubleStanceCard .metric-value,
            main.level-advanced.core-online #asiCard .metric-value { font-size: 1.1rem; }
            main.level-advanced.core-online #doubleStanceCard #stanceRatioVal { font-size: 0.9rem; }
            main.level-advanced.core-online #doubleStanceCard .stance-timeline { height: 14px; margin-top: 3px; }
        }

        /* Battery warning overlay */
        #battWarnDiv {
            display: none; position: fixed; bottom: 12px; left: 50%; transform: translateX(-50%);
            background: rgba(180,0,0,0.92); color: #fff; font-weight: bold;
            font-size: min(3.5vw, 14px); padding: 5px 14px; border-radius: 20px;
            z-index: 9999; pointer-events: none; white-space: nowrap;
            animation: battBlink 0.8s infinite;
        }
        @keyframes battBlink { 0%,100%{opacity:1} 50%{opacity:0.15} }
    </style>
</head>
<body>

        <video id="camera-feed" autoplay playsinline></video>
        <div id="battWarnDiv">⚡ AKKU SCHWACH</div>

                <header>
            <h1>🕺 WCS Solo-Training Dashboard</h1>
            <div style="display: flex; gap: 8px;">
                <button id="camBtn" class="audio-toggle" style="background: rgba(0, 122, 255, 0.6);" onclick="startCamera()">📷 CAM</button>
                <button id="flipBtn" class="audio-toggle" style="background: rgba(255, 149, 0, 0.6); display: none;" onclick="flipCamera()">🔄 FLIP</button>
                <button id="fullBtn" class="audio-toggle" style="background: rgba(80, 80, 80, 0.6);" onclick="toggleFullscreen()">⛶ FULL</button>
                <button id="tareBtn" class="audio-toggle" style="background: rgba(0, 122, 255, 0.4);" onclick="tareFootAngles()">📐 ZERO</button>
                <button id="audioBtn" class="audio-toggle" onclick="toggleAudio()">🔇 Biofeedback: OFF</button>
                <button id="levelBtn" class="audio-toggle" style="background: rgba(46, 160, 67, 0.6);" onclick="cycleLevel()">👤 BEG</button>
                <button id="roleBtn"  class="audio-toggle" style="background: rgba(30,120,220,0.6);"  onclick="toggleRole()">👤 LEADER</button>
                <button id="dbgBtn"   class="audio-toggle" style="background: rgba(80,80,80,0.5); display:none;" onclick="toggleDebug()">🔍 DBG</button>
                <button id="logBtn"   class="audio-toggle" style="background: rgba(80,80,80,0.5); display:none;" onclick="toggleLog()">⏺ LOG</button>
            </div>
        </header>

<main id="main-layout">

        <!-- LIVE PITCH GRAPH -->
    <div class="card" id="graphCard">
        <div class="card-title">Live Roll-off Dynamics – Pitch Angular Velocity (&omega;_pitch)</div>
        <div id="canvas-wrapper"><canvas id="chartPitch"></canvas></div>
    </div>

    <!-- GROUNDING CARD (ADV only, sits next to graph in landscape) -->
    <div class="card" id="groundingCard" style="display:none;">
        <div class="card-title" style="font-size:min(2.8vw,11px);letter-spacing:.05em;">🌍 GROUNDING</div>
        <span id="sdrBadge"        class="badge" style="background:#1e272e;color:#8b949e;display:block;margin-top:3px;text-align:center;">— SDR</span>
        <span id="phaseDelayBadge" class="badge" style="background:#1e272e;color:#8b949e;display:block;margin-top:3px;text-align:center;">— SETTLE</span>
        <div id="groundingScore" style="margin-top:5px;font-size:min(3vw,13px);font-weight:bold;color:#aaa;text-align:center;">—</div>
        <div style="margin-top:3px;height:5px;background:#1e272e;border-radius:3px;overflow:hidden;">
            <div id="groundingBar" style="height:100%;width:0%;background:#aaa;border-radius:3px;transition:width 0.3s,background 0.3s;"></div>
        </div>
    </div>

    <!-- METRICS GRID -->
    <div class="dashboard-grid">

                                <!-- TOP-LEFT: empty spacer keeps camera HUD visible when pelvis is offline -->
                <div class="hud-spacer" id="pelvicSpacer"></div>

                <!-- TOP-LEFT: PELVIS HIP MECHANICS (replaces spacer while sensor is online) -->
                <div id="pelvicCard" class="card">
                    <div class="card-title">Pelvis &amp; Torso — Core Mechanics</div>
                    <div id="pelvisRows">
                    <div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;">
                        <span class="row-label">Hip Activation</span>
                        <span id="hipActBadge" class="badge" style="background:#1e272e;color:#8b949e;">— HIP</span>
                    </div>
                    <div class="pelvis-int" style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;">
                        <span class="row-label">Lateral Stability</span>
                        <span id="slotBadge" class="badge" style="background:#1e272e;color:#8b949e;">— LATERAL</span>
                    </div>
                    <div class="pelvis-int" style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;">
                        <span class="row-label">Hip-Foot Coupling</span>
                        <span id="hipFootBadge" class="badge" style="background:#1e272e;color:#8b949e;">— COUPLING</span>
                    </div>
                    <div class="pelvis-int" style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;">
                        <span class="row-label">Vertical Bounce</span>
                        <span id="bounceBadge" class="badge" style="background:#1e272e;color:#8b949e;">— BOUNCE</span>
                    </div>
                    <div class="pelvis-int" style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;">
                        <span class="row-label">Pelvic Tilt</span>
                        <span id="pelvicTiltBadge" class="badge" style="background:#1e272e;color:#8b949e;">— TILT</span>
                    </div>
                    <div class="pelvis-adv" style="display:flex;justify-content:space-between;align-items:center;">
                        <span class="row-label">Anchor Settle</span>
                        <span id="anchorSettleBadge" class="badge" style="background:#1e272e;color:#8b949e;">— ANCHOR</span>
                    </div>
                    <div class="pelvis-adv" style="display:flex;justify-content:space-between;align-items:center;">
                        <span class="row-label">Hip Settle</span>
                        <span id="hipSettleBadge" class="badge" style="background:#1e272e;color:#8b949e;">— HIP SETTLE</span>
                    </div>
                    </div><!-- /pelvisRows -->
                    <div id="torsoRows">
                        <div class="pelvis-int" style="margin:5px 0 2px;border-top:1px solid #2a2a3a;padding-top:4px;"><span class="row-label" style="font-size:0.7rem;text-transform:uppercase;letter-spacing:0.04em;">Torso</span></div>
                        <div class="pelvis-int" style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;">
                            <span class="row-label">Poise (upright)</span>
                            <span id="thoraxPoiseBadge" class="badge" style="background:#1e272e;color:#8b949e;">— POISE</span>
                        </div>
                        <div class="pelvis-adv" style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;">
                            <span class="row-label">Level (side)</span>
                            <span id="thoraxRollBadge" class="badge" style="background:#1e272e;color:#8b949e;">— LEVEL</span>
                        </div>
                        <div class="pelvis-adv" style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;">
                            <span class="row-label">Top-Line Quiet</span>
                            <span id="thoraxQuietBadge" class="badge" style="background:#1e272e;color:#8b949e;">— QUIET</span>
                        </div>
                        <div class="pelvis-adv" style="display:flex;justify-content:space-between;align-items:center;">
                            <span class="row-label">Torso–Pelvis Stack</span>
                            <span id="thoraxFlexBadge" class="badge" style="background:#1e272e;color:#8b949e;">— STACK</span>
                        </div>
                    </div>
                </div>

                                <!-- TOP-RIGHT: BILATERAL OVERLAP (DOUBLE STANCE) -->
                <div class="card" id="doubleStanceCard">
                    <div class="card-title">Double Stance Overlap (&Delta;t double_stance)</div>
                    <div style="display: flex; justify-content: space-between; align-items: baseline;">
                        <div>
                            <span class="metric-value" id="doubleStanceVal">0 ms</span>
                            <span id="stanceRatioVal" style="font-size: 1.2rem; color: #f0f6fc; margin-left: 6px;">(0%)</span>
                        </div>
                        <span id="stanceBadge" class="badge badge-green">OPTIMAL ROLL</span>
                    </div>
                    <div class="stance-timeline">
                        <div id="stanceBarLeft" class="stance-indicator stance-left" style="width: 0%;"></div>
                        <div id="stanceBarDouble" class="stance-indicator stance-double" style="width: 0%;"></div>
                        <div id="stanceBarRight" class="stance-indicator stance-right" style="width: 0%;"></div>
                    </div>
                    <div id="dsDebugCard" style="display:none; margin-top:6px; font-size:min(3.5vw,14px); font-family:monospace; letter-spacing:0.03em;">
                        <span style="color:#4fc3f7;">L <strong id="dbgAzL2">0.00</strong>g <span id="dbgGndL2" style="font-size:1.1em;">○</span></span>
                        <span style="margin-left:14px; color:#ef5350;">R <strong id="dbgAzR2">0.00</strong>g <span id="dbgGndR2" style="font-size:1.1em;">○</span></span>
                        <span style="margin-left:14px; color:#ffa726;">acc:<strong id="dbgDsAcc2">0</strong>ms</span>
                    </div>
                </div>

                                <!-- BOTTOM-LEFT: ASI (SYMMETRY) & SMOOTHNESS -->
                <div class="card" id="asiCard">
                    <div class="card-title">Roll-off Symmetry (ASI) & Smoothness</div>
                    <div style="display: flex; justify-content: space-between; align-items: flex-start;">
                        <div style="flex: 0 0 50%;">
                            <div><span class="row-label" style="font-size: 0.8rem;">Symmetry Index (ASI):</span></div>
                            <div class="metric-value" id="asiVal">0 %</div>
                            <span id="asiBadge" class="badge badge-green">SYMMETRIC</span>
                        </div>
                        <div style="flex: 0 0 50%; text-align: right;">
                            <div><span class="row-label" style="font-size: 0.8rem;">Roll-Smoothness (100 = smooth):</span></div>
                            <div class="metric-value" id="smoothVal" style="font-size: 1.4rem;">0</div>
                            <span id="smoothBadge" class="badge badge-green">SMOOTH</span>
                        </div>
                    </div>
                </div>

                                <!-- BOTTOM-RIGHT: HEEL STRIKE & IMPACT JERK -->
                <div class="card" id="stepCard">
                    <div style="display: flex; justify-content: space-between; align-items: center; margin-bottom: 8px;">
                        <div class="card-title" style="margin: 0;">Last Step (Heel/Toe-Strike & Jerk)</div>
                    </div>
                    <div id="debugRow" style="display:none; margin-bottom:5px; border-bottom:1px solid #2a2a3a; padding-bottom:4px; font-family:monospace; font-size:11px; color:#666;">
                        <div>
                            <span>dθ&nbsp;<strong id="dbgDirVal" style="color:#aaa;">—</strong>&nbsp;<span id="dbgDirSrc" style="color:#666;">[θ]</span></span>
                            <span style="margin-left:10px;">L&nbsp;<strong id="dbgAYL" style="color:#4fc3f7;">0.00</strong>&nbsp;R&nbsp;<strong id="dbgAYR" style="color:#ef5350;">0.00</strong></span>
                            <span style="margin-left:10px;">P&nbsp;gPitch&nbsp;<strong id="dbgPPitch" style="color:#ce93d8;">0.0</strong>&nbsp;gYaw&nbsp;<strong id="dbgPYaw" style="color:#ce93d8;">0.0</strong></span>
                        </div>
                        <div style="margin-top:3px; color:#555;">
                            <span>L&nbsp;z:<strong id="dbgLOff" style="color:#888;">0.0</strong>°&nbsp;θ:<strong id="dbgLTheta" style="color:#4fc3f7;">0.0</strong>°&nbsp;a:<strong id="dbgAccL" style="color:#4fc3f7;">0.0</strong>°</span>
                            <span style="margin-left:12px;">R&nbsp;z:<strong id="dbgROff" style="color:#888;">0.0</strong>°&nbsp;θ:<strong id="dbgRTheta" style="color:#ef5350;">0.0</strong>°&nbsp;a:<strong id="dbgAccR" style="color:#ef5350;">0.0</strong>°</span>
                        </div>
                        <div id="dbgDsRow" style="margin-top:3px; color:#555;">
                            <span>L&nbsp;aZ:<strong id="dbgAzL" style="color:#4fc3f7;">0.00</strong>g&nbsp;<span id="dbgGndL">○</span></span>
                            <span style="margin-left:12px;">R&nbsp;aZ:<strong id="dbgAzR" style="color:#ef5350;">0.00</strong>g&nbsp;<span id="dbgGndR">○</span></span>
                            <span style="margin-left:12px;">DS_acc:<strong id="dbgDsAcc" style="color:#ffa726;">0</strong>ms</span>
                        </div>
                        <div id="dbgPelvisRow" style="margin-top:3px; color:#555; display:none;">
                            <span style="color:#ce93d8;">P&nbsp;</span>
                            <span>sag:<strong id="dbgPAY" style="color:#ce93d8;">0.00</strong>g</span>
                            <span style="margin-left:8px;">lat:<strong id="dbgPAX" style="color:#ce93d8;">0.00</strong>g</span>
                            <span style="margin-left:8px;">vert:<strong id="dbgPAZ" style="color:#ce93d8;">0.00</strong>g</span>
                        </div>
                    </div>
                    <div style="display: flex; justify-content: space-between; align-items: center; margin-bottom: 4px;">
                        <span id="dirBadge" class="badge" style="background:#30363d; font-size:0.85rem; white-space:nowrap;">—</span>
                        <div class="jerk-section row-label" style="text-align: right; font-size: 0.9rem;">
                            Impact Jerk: <strong id="jerkVal" style="color:#fff;">0</strong> g/s
                        </div>
                    </div>
                    <div style="display:flex; align-items:center; justify-content:flex-end;">
                        <span id="strikeBadge" class="badge badge-green" style="min-width:7.5rem; text-align:center; display:inline-block;">OPTIMAL</span>
                    </div>
                    <div class="step-lower-badges">
                        <span id="powerBadge" class="badge" style="background:#1e272e; color:#8b949e;">— PUSH-OFF</span>
                        <span id="loadBadge"  class="badge" style="background:#1e272e; color:#8b949e;">— LOADING</span>
                        <span id="rollBadge"  class="badge" style="background:#1e272e; color:#8b949e;">— ANKLE ROLL</span>
                        <span id="delayBadge" class="badge" style="background:#1e272e; color:#8b949e;">— DELAY</span>
                        <span id="rollSmoothBadge" class="badge" style="background:#1e272e; color:#8b949e;">— ROLL</span>
                        <span id="ballHeelBadge" class="badge" style="background:#1e272e; color:#8b949e;">— BALL→HEEL</span>
                        <span id="heelBallBadge" class="badge" style="background:#1e272e; color:#8b949e;">— HEEL→BALL</span>
                    </div>
                </div>

    </div>

</main>

<script>
    // --- FULLSCREEN LOGIC ---
    const fullBtn = document.getElementById('fullBtn');
    function toggleFullscreen() {
        if (!document.fullscreenElement && !document.webkitFullscreenElement) {
            if (document.documentElement.requestFullscreen) document.documentElement.requestFullscreen();
            else if (document.documentElement.webkitRequestFullscreen) document.documentElement.webkitRequestFullscreen();
            if (fullBtn) fullBtn.innerText = "EXIT";
        } else {
            if (document.exitFullscreen) document.exitFullscreen();
            else if (document.webkitExitFullscreen) document.webkitExitFullscreen();
            if (fullBtn) fullBtn.innerText = "⛶ FULL";
        }
    }

    // --- CAMERA LOGIC (WITH FLIP) ---
    const videoElement = document.getElementById('camera-feed');
    const camBtn = document.getElementById('camBtn');
    const flipBtn = document.getElementById('flipBtn');

    let currentFacingMode = "environment";
    let activeStream = null;

    async function startCamera() {
        if (navigator.mediaDevices && navigator.mediaDevices.getUserMedia) {
            try {
                if (activeStream) {
                    activeStream.getTracks().forEach(track => track.stop());
                }
                activeStream = await navigator.mediaDevices.getUserMedia({
                    video: { facingMode: currentFacingMode }
                });

                videoElement.srcObject = activeStream;
                document.body.classList.add('cam-active');
                camBtn.style.display = 'none';
                flipBtn.style.display = 'inline-block';
            } catch (error) { 
                alert("Camera access failed: " + error.message); 
            }
        }
    }

    async function flipCamera() {
        currentFacingMode = (currentFacingMode === "environment") ? "user" : "environment";
        await startCamera();
    }

    // --- WEB AUDIO API (BIOFEEDBACK) ---
    let audioCtx = null;
    let audioEnabled = false;

        function toggleAudio() {
        if (!audioCtx) {
            audioCtx = new (window.AudioContext || window.webkitAudioContext)();
        }
        audioEnabled = !audioEnabled;
        document.getElementById('audioBtn').innerText = audioEnabled ? "🔊 Biofeedback: ON" : "🔇 Biofeedback: OFF";
    }

    function playImpactClick(freq = 800) {
        if (!audioEnabled || !audioCtx) return;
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

    // --- 100 Hz FRAMES ---
    // Each push from the master (50/s) carries every IMU sample since the previous push as 100 Hz
    // frames: "f0" = master time of the first frame, "f" = one array of 20 values per frame, 10 ms
    // apart, in FRAME_KEYS order. The DSP below runs once per frame; the push's other fields (online
    // flags, battery, hand unit, alerts) apply to all of its frames.
    // The DSP's constants were tuned when it ran once per 50 Hz snapshot (TUNED_MS = 20 ms per step).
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

    const maxHistory = nFrames(2000);  // chart: last 2 s
    let pitchLeftHistory  = new Array(maxHistory).fill(0);
    let pitchRightHistory = new Array(maxHistory).fill(0);
    let gYawHistory       = new Array(maxHistory).fill(0);

        // Values of the previous frame (…1) and of the frame before (…2 = 20 ms ago, see LAG)
        let prevAccelZLeft = 1.0,  prevAccelZLeft2 = 1.0;
        let prevAccelZRight = 1.0, prevAccelZRight2 = 1.0;
        let prevGyroPitchLeft = 0.0,  prevGyroPitchLeft2 = 0.0;
        let prevGyroPitchRight = 0.0, prevGyroPitchRight2 = 0.0;
        let pitchLeftAngleRaw  = -28.0; // Left sensor aY is physically inverted: rest angle = atan2(-aYL, aZL) ≈ -28°
        let pitchRightAngleRaw =   0.0; // Right sensor rests at ~0° with atan2(aY, aZ) formula

                let lastStepTimeLeft = 0;
                let lastStepTimeRight = 0;
                let lastActiveFoot = "";
                let leftWasOnGround = false, rightWasOnGround = false;
                let leftLandedAt = 0, rightLandedAt = 0;
                let lastPowerPushTime = 0;
                // "T-1" CF angle = 20 ms before the current frame (one step at the tuned 50 Hz);
                // lastPitch…Angle = the CF angle one frame (10 ms) ago
                let prevPitchLeftAngle  = -28.0, lastPitchLeftAngle  = -28.0;
                let prevPitchRightAngle =   0.0, lastPitchRightAngle =   0.0;

                // Instep pitch offsets
        let leftMountOffset  = -28.0; // Left sensor: aY inverted, rest angle ≈ -28° with atan2(-aYL, aZL)
        let rightMountOffset =   0.0; // Right sensor neutral = 0° with atan2(aYR, aZR)

                let doubleStanceMs = 0;
        let currentStepOverlap = 0;
        let dsEpisodeStart = 0, dsEpisodeActive = false;
        let lastCompletedDsMs = 0, dsEpisodeEndTime = 0;
        let dsEpisodeGated = false; // true after timeout fires — blocks restart until next step clears it
        let peakDsThisStep = 0;    // max DS episode ms since last step event
        let lastStepTimestamp = Date.now();
        let stepDurationMs = 500; // Standard 500ms ~= 120 BPM
        let prevLeftOk = true, prevRightOk = true; // for sensor-lost alert
        let phantomSuppressCount = 0;
        // -- delay ramp monitor (tempo-normalised weight transfer timing) --
        let delayMonActive = false, delayMonFoot = null, delayMonDir = null;
        let delayMonStartTime = 0, delayMonConsec = 0;
        // Tuned: 2 consecutive quiet samples 20 ms apart → 3 frames spanning the same 20 ms
        const DELAY_QUIET_FRAMES = LAG + 1;

                function tareFootAngles() {
                    // Use the live accel-snapshot angle (not the CF angle) so the offset is
                    // immune to gyro drift that may have accumulated during active movement.
                    leftMountOffset  = lastAccelAngleL;
                    rightMountOffset = lastAccelAngleR;
                    // Sync CF integration to the same reference so the graph re-centres too.
                    pitchLeftAngleRaw  = leftMountOffset;
                    pitchRightAngleRaw = rightMountOffset;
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
        let stanceBuffer = new Array(nFrames(2000)).fill(0);  // rolling 2 s stance timeline
        let asiSmoothed = 0;
        let loadingSamples = []; let loadingActive = false; let loadingFoot = "";
        let rollSamples    = []; let rollActive    = false; let rollFoot    = "";
        let brushPending = false; let brushPendingTime = 0; let brushPendingFoot = "";

        // Pre-contact pitch-angle ring buffers — THETA_BUF_LEN frames = 200 ms history per foot.
        // Used to resolve direction in the ambiguous θ zone via pitch-angle trend (dθ).
        // Forward step: θ rises (dorsiflexion during swing) → positive trend.
        // Backward step: θ falls (plantarflexion during swing) → negative trend.
        // Both feet use the calibrated θ convention — no left/right sign inversion required.
        let thetaBufferL = [];
        let thetaBufferR = [];
        const THETA_BUF_LEN = nFrames(200);

        // CF filter warmup — suppress step detection for 2 s after page load
        // while the complementary filter converges to the physical mount angle.
        const cfWarmupUntil = Date.now() + 2000;

        // Debug mode state
        let lastDirVal  = null;   // most recent direction decision value shown in debug row
        let lastDirSrc  = "θ";
        let debugMode   = false;

        // Last confirmed step direction per foot — used to set directional push-off threshold.
        // A foot that last stepped BACKWARD is now trailing in a forward walk → needs higher push threshold.
        // A foot that last stepped FORWARD is trailing in backward walk / anchor → lower threshold applies.
        let lastDirectionL = "FORWARD";
        let lastDirectionR = "FORWARD";

        // Push-off energy integrals — accumulated each frame while aY > 0.15g, reset when that foot lands.
        // Captures total angular impulse during push-off (°), complementing instantaneous peak detection.
        let pushIntegralL = 0;
        let pushIntegralR = 0;

        // Last accel-snapshot angles — updated every poll cycle, used by tare instead of CF angle
        let lastAccelAngleL = 0;
        let lastAccelAngleR = 0;

        // --- PELVIS METRICS STATE ---
        let gYawAbsHistory = new Array(nFrames(500)).fill(0);   // rolling |gYawP| — 500 ms, for hip activation
        let aXPHistory     = new Array(nFrames(1000)).fill(0);  // rolling aXP — 1 s, for slot adherence
        let aZPDynHistory  = new Array(nFrames(1000)).fill(0);  // rolling (aZP−1) — 1 s, for vertical bounce
        let aHorizTHistory = new Array(nFrames(1000)).fill(0);  // rolling thorax horizontal accel magnitude — 1 s, for top-line quiet
        let gYawTimedBuf   = [];                      // {t, v} pairs — last 600ms, for hip-foot coupling
        let hipActSmoothed = 0;                       // IIR-smoothed hip activation amplitude
        let pelvicPitchOffset   = 0;                  // zeroed at ZERO press, sagittal tilt reference
        let pelvicPitchSmoothed = 0;                  // IIR-smoothed pelvis pitch deviation
        let lastPelvicSagP  = 0, lastPelvicVertP = 1.0, lastPelvicLatP = 0; // last known accel values for tare
        let thoraxPitchOffset = 0, thoraxRollOffset = 0;      // zeroed at ZERO press (standing tall/upright)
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
        let pollLastT = 0, pollWinStart = 0, pollCount = 0, pollHz = 0, fetchErrCount = 0;
        let logActive = false, logRows = [], logKeys = null, logStartT = 0;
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
                                 procMs.toFixed(1) + ',' + i + ',' + (fMs ?? '') + ',' + vals.join(','));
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
                if (btn) btn.style.background = 'rgba(220,20,60,0.75)';
                updateLogBtn();
                return;
            }
            logActive = false;
            if (btn) btn.style.background = 'rgba(80,80,80,0.5)';
            updateLogBtn();
            if (!logRows.length || !logKeys) return;
            const csv = 't_ms,poll_dt_ms,stream_err,proc_ms,fi,f_ms,' + logKeys.join(',') + '\n' + logRows.join('\n') + '\n';
            logRows = [];
            const url = URL.createObjectURL(new Blob([csv], { type: 'text/csv' }));
            const a = document.createElement('a');
            a.href = url;
            a.download = 'wcs-data-' + new Date().toISOString().replace(/[:.]/g, '-') + '.csv';
            document.body.appendChild(a);
            a.click();
            setTimeout(() => { document.body.removeChild(a); URL.revokeObjectURL(url); }, 100);
        }

        // --- SENSOR STREAM: 50 Hz WebSocket push from the master (/ws) ---
        // Replaces polling /data, which reached only ~4 Hz in the home WiFi (plus ~5 s stalls). Each push
        // carries "ms" (master clock), "seq" (counter) and the 100 Hz frames ("f0", "f", see FRAME_KEYS).
        // Reconnects on its own; a connection that stays silent for 2 s is abandoned and reopened.
        function openSensorStream(onData, onDown) {
            let ws = null, lastMsgT = 0, retryTimer = null;
            function drop() {
                if (ws) {
                    ws.onmessage = ws.onclose = ws.onerror = null;
                    try { ws.close(); } catch (e) {}
                    ws = null;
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

        // One DSP step per 100 Hz frame (see forEachFrame); frameMs = master time of the frame
        function onSensorData(data, frameMs) {
                    let dt = frameDt(frameMs);     // real time since the previous frame (s)
                    let now = streamTime(frameMs); // sample time: master clock mapped onto Date.now()

                                        let gPitchL = data.lG   ?? 0;
                    let aZL     = data.lA   ?? 1.0;
                    let aYL     = data.lAy  ?? 0.0;
                    let gRollL  = data.lGr  ?? 0;
                    let aXL     = data.lAx  ?? 0.0;
                    let gPitchR = data.rG   ?? 0;
                    let aZR     = data.rA   ?? 1.0;
                    let aYR     = data.rAy  ?? 0.0;
                    let gRollR  = data.rGr  ?? 0;
                    let aXR     = data.rAx  ?? 0.0;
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
                      if (wDiv) { if (warns.length) { wDiv.innerText = '⚡ AKKU SCHWACH: ' + warns.join(' · '); wDiv.style.display = 'block'; } else { wDiv.style.display = 'none'; } }
                    }

                    // Sensor-lost alert: play descending tone on offline transition
                    if (!leftOk  && prevLeftOk)  playLostAlert();
                    if (!rightOk && prevRightOk) playLostAlert();
                    prevLeftOk  = leftOk;
                    prevRightOk = rightOk;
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

                    // aY swing-phase ring buffers — update every poll before step detection.
                    // Left foot aY is stored raw (inversion applied at read time, not here).
                    if (thetaBufferL.length >= THETA_BUF_LEN) thetaBufferL.shift();
                    thetaBufferL.push(pitchLeftAngleRaw  - leftMountOffset);
                    if (thetaBufferR.length >= THETA_BUF_LEN) thetaBufferR.shift();
                    thetaBufferR.push(pitchRightAngleRaw - rightMountOffset);

                    // Complementary filter: gyro integration for short-term dynamics,
                    // accel angle for long-term drift correction (6% per 20 ms).
                    // α=0.94 per 20 ms (≈0.9695 per 10 ms frame). Impact-gated variants (α=0.985 / magnitude gate 0.3g/0.6g) both
                    // corrupted the T-8→T-1 dθ window — α=0.985 compressed dθ; magnitude gate fired during
                    // swing phase (1.5–2.5g). T-1 snapshot + angle reset at trigger already
                    // protect θ from impact corruption — no additional gate needed.
                    const CF_ALPHA = 1 - emaAlpha(0.06);
                    // Left sensor aY is physically inverted: negate aYL so heel-down gives positive angle
                    let accelAngleL = Math.atan2(-aYL, aZL) * (180 / Math.PI);
                    let accelAngleR = Math.atan2( aYR, aZR) * (180 / Math.PI);
                    lastAccelAngleL = accelAngleL; // keep fresh for tare
                    lastAccelAngleR = accelAngleR;
                    // Save T-1 CF angles (20 ms ago) before this frame's update — used for direction & theta at trigger
                    prevPitchLeftAngle  = lastPitchLeftAngle;  lastPitchLeftAngle  = pitchLeftAngleRaw;
                    prevPitchRightAngle = lastPitchRightAngle; lastPitchRightAngle = pitchRightAngleRaw;
                    if (leftOk) {
                        pitchLeftAngleRaw  = CF_ALPHA * (pitchLeftAngleRaw  + gPitchL * dt) + (1 - CF_ALPHA) * accelAngleL;
                    }
                    if (rightOk) {
                        pitchRightAngleRaw = CF_ALPHA * (pitchRightAngleRaw + gPitchR * dt) + (1 - CF_ALPHA) * accelAngleR;
                    }

                    // Push-off energy integrals — accumulate floor-shear impulse each frame.
                    // Gated by aY > 0.15g (floor contact); reset when foot lands (see step trigger block).
                    if (aYL > 0.15) pushIntegralL += Math.max(0, -gPitchL) * dt;
                    if (aYR > 0.15) pushIntegralR += Math.max(0, -gPitchR) * dt;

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

                        // Hip Activation — rolling max of |gYawP| over 500ms, IIR-smoothed
                        gYawAbsHistory.shift(); gYawAbsHistory.push(Math.abs(gYawP));
                        let gYawPeak = Math.max(...gYawAbsHistory);
                        hipActSmoothed += (gYawPeak - hipActSmoothed) * emaAlpha(0.1);
                        let hipBadge = document.getElementById('hipActBadge');
                        if (hipBadge) {
                            let hipThrActive = Math.round(60 * 500 / Math.max(400, stepDurationMs));
                            let hipThrMod    = Math.round(25 * 500 / Math.max(400, stepDurationMs));
                            if      (hipActSmoothed >= hipThrActive) { hipBadge.className = 'badge badge-green';  hipBadge.style.cssText = ''; hipBadge.innerText = '🌀 ACTIVE'; }
                            else if (hipActSmoothed >= hipThrMod)    { hipBadge.className = 'badge badge-yellow'; hipBadge.style.cssText = ''; hipBadge.innerText = 'MODERATE'; }
                            else                                     { hipBadge.className = 'badge badge-red';    hipBadge.style.cssText = ''; hipBadge.innerText = 'STIFF HIPS'; }
                        }

                        // Lateral Stability — variance of aXP over 1s
                        aXPHistory.shift(); aXPHistory.push(aLatP);
                        let aXMean = aXPHistory.reduce((a,b)=>a+b,0) / aXPHistory.length;
                        let aXVar  = aXPHistory.reduce((a,b)=>a+(b-aXMean)**2,0) / aXPHistory.length;
                        let slotBadge = document.getElementById('slotBadge');
                        if (slotBadge) {
                            if      (aXVar < 0.004)  { slotBadge.className = 'badge badge-green';  slotBadge.style.cssText = ''; slotBadge.innerText = 'STABLE'; }
                            else if (aXVar < 0.015)  { slotBadge.className = 'badge badge-yellow'; slotBadge.style.cssText = ''; slotBadge.innerText = 'SLIGHT SWAY'; }
                            else                     { slotBadge.className = 'badge badge-red';    slotBadge.style.cssText = ''; slotBadge.innerText = 'LATERAL SWAY'; }
                        }

                        // Vertical Bounce — variance of dynamic aZP (gravity removed) over 1s
                        aZPDynHistory.shift(); aZPDynHistory.push(aVertP - 1.0);
                        let aZMean = aZPDynHistory.reduce((a,b)=>a+b,0) / aZPDynHistory.length;
                        let aZVar  = aZPDynHistory.reduce((a,b)=>a+(b-aZMean)**2,0) / aZPDynHistory.length;
                        let bounceBadge = document.getElementById('bounceBadge');
                        if (bounceBadge) {
                            if      (aZVar < 0.006)  { bounceBadge.className = 'badge badge-green';  bounceBadge.style.cssText = ''; bounceBadge.innerText = 'GROUNDED'; }
                            else if (aZVar < 0.030)  { bounceBadge.className = 'badge badge-yellow'; bounceBadge.style.cssText = ''; bounceBadge.innerText = 'SLIGHT BOUNCE'; }
                            else                     { bounceBadge.className = 'badge badge-red';    bounceBadge.style.cssText = ''; bounceBadge.innerText = 'BOUNCY'; }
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
                            else if (t > 12)           { tiltBadge.className = 'badge badge-red';    tiltBadge.style.cssText = ''; tiltBadge.innerText = 'LORDOSIS ⚠'; }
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
                    // Stack stays asymmetric (pike caught earlier than extension).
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
                            else if (t > 13)             { poiseBadge.className = 'badge badge-red';    poiseBadge.style.cssText = ''; poiseBadge.innerText = 'SLOUCHING ⚠'; }
                            else if (t >= -13)           { poiseBadge.className = 'badge badge-yellow'; poiseBadge.style.cssText = ''; poiseBadge.innerText = 'LEANING BACK'; }
                            else                         { poiseBadge.className = 'badge badge-red';    poiseBadge.style.cssText = ''; poiseBadge.innerText = 'LEANING BACK ⚠'; }
                        }

                        // Level — lateral tilt of the torso, zeroed at ZERO press
                        let thoraxRollRaw = tiltRollDeg(aVertT, aSagT, aLatT) - thoraxRollOffset;
                        thoraxRollSmoothed += (thoraxRollRaw - thoraxRollSmoothed) * emaAlpha(0.08);
                        let rollBadge = document.getElementById('thoraxRollBadge');
                        if (rollBadge) {
                            let r = Math.abs(thoraxRollSmoothed);
                            if      (r <= 6)  { rollBadge.className = 'badge badge-green';  rollBadge.style.cssText = ''; rollBadge.innerText = 'LEVEL ✓'; }
                            else if (r <= 11) { rollBadge.className = 'badge badge-yellow'; rollBadge.style.cssText = ''; rollBadge.innerText = 'SLIGHT TILT'; }
                            else              { rollBadge.className = 'badge badge-red';    rollBadge.style.cssText = ''; rollBadge.innerText = 'TILTED ⚠'; }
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
                            else                      { quietBadge.className = 'badge badge-red';    quietBadge.style.cssText = ''; quietBadge.innerText = 'RESTLESS ⚠'; }
                        }

                        // Torso–Pelvis Stack — requires both sensors; separates whole-body lean from breaking at the waist
                        let flexBadge = document.getElementById('thoraxFlexBadge');
                        if (flexBadge) {
                            if (pelvicOk) {
                                let flex = thoraxPitchSmoothed - pelvicPitchSmoothed; // >0 = chest folds forward relative to pelvis (pike)
                                if      (flex >= -5 && flex <= 7) { flexBadge.className = 'badge badge-green';  flexBadge.style.cssText = ''; flexBadge.innerText = 'STACKED ✓'; }
                                else if (flex > 7 && flex <= 12)  { flexBadge.className = 'badge badge-yellow'; flexBadge.style.cssText = ''; flexBadge.innerText = 'PIKING'; }
                                else if (flex > 12)               { flexBadge.className = 'badge badge-red';    flexBadge.style.cssText = ''; flexBadge.innerText = 'PIKING ⚠'; }
                                else if (flex >= -10)             { flexBadge.className = 'badge badge-yellow'; flexBadge.style.cssText = ''; flexBadge.innerText = 'OPENING'; }
                                else                              { flexBadge.className = 'badge badge-red';    flexBadge.style.cssText = ''; flexBadge.innerText = 'OPENING ⚠'; }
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
                                    else                        { ab.className = 'badge badge-red';    ab.style.cssText = ''; ab.innerText = 'UNSTABLE (' + anchorScore + ')'; }
                                }
                                let earlyLat = anchorSettleSamples.aLatP.slice(0, half);
                                let lateLat  = anchorSettleSamples.aLatP.slice(half);
                                let earlyLatPeak = Math.max(...earlyLat.map(v => Math.abs(v)));
                                let lateLatMean  = lateLat.reduce((a,b) => a+b, 0) / lateLat.length;
                                let lateLatVar   = lateLat.reduce((a,b) => a + (b - lateLatMean)**2, 0) / lateLat.length;
                                let hse = document.getElementById('hipSettleBadge');
                                if (hse) {
                                    hse.style.cssText = '';
                                    if      (earlyLatPeak > 0.10 && lateLatVar < 0.015)        { hse.className = 'badge badge-green';  hse.innerText = 'HIP SETTLE ✓'; }
                                    else if (earlyLatPeak > 0.30 && lateLatVar >= 0.015)        { hse.className = 'badge badge-yellow'; hse.innerText = 'OVERSWING ⚠'; }
                                    else if (earlyLatPeak > 0.05)                              { hse.className = 'badge badge-yellow'; hse.innerText = 'SLIGHT SETTLE'; }
                                    else                                                        { hse.className = 'badge badge-red';    hse.innerText = 'NO HIP SETTLE'; }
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

                                        let triggerImpact = false;
                                        let activeFoot = "";
                                        let activeTheta = 0;
                                        let activeJerk = 0;
                                        let activeDirection = "FORWARD";

                                                                                // 1. Raw Transient Step Impact Sensing — offline sensors never trigger
                                                                                // gPitch trigger requires a minimum aZ change (preJerk > 8) to suppress zero-jerk
                                                                                // liftoff/rotation ghosts that have high gyro but no vertical impact signature.
                                                                                // Change of aZ over 20 ms (LAG frames), scaled ÷0.005 as tuned at 50 Hz
                                                                                let preJerkL = Math.abs(aZL - prevAccelZLeft2)  / 0.005;
                                                                                let preJerkR = Math.abs(aZR - prevAccelZRight2) / 0.005;
                                                                                // Step trigger: tempo-adaptive threshold — slow practice (stepDurationMs>800ms, <75 BPM) uses 0.92g
                                                                                // to capture soft anchor ball-landings (aZ≈0.90–0.93g, preJerk≈3 g/s); dance tempo uses 0.95g to suppress brush artefacts.
                                                                                // preJerk>2.0 gate on aZ path suppresses stance-foot drift (preJerk~0.5–2); real impacts have preJerk>3.
                                                                                // Lockout (180–320 ms) + alternation guard remain the false-trigger protection.
                                                                                let aZThr = stepDurationMs > 800 ? 0.92 : 0.95;
                                                                                let leftSignal  = leftOk  && ((Math.abs(aZL) > aZThr && preJerkL > 2.0) || (Math.abs(gPitchL) > 80 && preJerkL > 8));
                                                                                let rightSignal = rightOk && ((Math.abs(aZR) > aZThr && preJerkR > 2.0) || (Math.abs(gPitchR) > 80 && preJerkR > 8));
                                                                                if (Date.now() < cfWarmupUntil) { leftSignal = false; rightSignal = false; }

                                                                                let detectedFoot = null;

                                                                                if (leftSignal && rightSignal) {
                                                                                    // Pick the foot with higher vertical ground-reaction force (landing foot has more |aZ|).
                                                                                    // |aZ| is more reliable than |gPitch| here: the swinging/pushing-off foot can have high gyro
                                                                                    // even when it is NOT the one making contact.
                                                                                    detectedFoot = (Math.abs(aZL) >= Math.abs(aZR)) ? "L" : "R";
                                                                                } else if (leftSignal) {
                                                                                    detectedFoot = "L";
                                                                                } else if (rightSignal) {
                                                                                    detectedFoot = "R";
                                                                                }

                                                                                // Opposing-foot plausibility: suppress brush/scuff phantom triggers.
                                                                                // Stance foot clearly loaded (>1.1g) while detected foot is unloaded (<0.90g) → no real weight transfer.
                                                                                if (detectedFoot === "L" && Math.abs(aZR) > 1.1 && Math.abs(aZL) < 0.90) { detectedFoot = null; phantomSuppressCount++; }
                                                                                if (detectedFoot === "R" && Math.abs(aZL) > 1.1 && Math.abs(aZR) < 0.90) { detectedFoot = null; phantomSuppressCount++; }

                                                                                // Global lockout: reject any trigger within 130 ms of the last confirmed step.
                                                                                // Per-foot lockout misses the case where the OPPOSITE foot false-triggers shortly after a
                                                                                // real step (e.g. R oscillates at ~1.0g and triggers 70 ms after real L: lastStepTimeRight
                                                                                // is stale, per-foot lockout does not block it). lastStepTimestamp is updated on every
                                                                                // confirmed step, so this catches cross-foot false triggers.
                                                                                if (detectedFoot !== null && (now - lastStepTimestamp) < 130) detectedFoot = null;

                                                                                                                                                                // 2. Per-Foot cadence-aware lockout + Alternation Guard
                                                                                // Lockout = 55% of the last measured step period, clamped 180–320 ms.
                                                                                // At rest (stepDurationMs=500): 275 ms. At 160 BPM (375 ms): 206 ms. At 200 BPM (300 ms): 180 ms.
                                                                                // Feet must alternate (L→R→L or R→L→R). Same foot firing twice without
                                                                                // the other foot in between = liftoff re-detection or vibration ghost.
                                                                                let lockoutMs = Math.max(180, Math.min(320, stepDurationMs * 0.55));
                                                                                if (detectedFoot === "L") {
                                                                                    if (now - lastStepTimeLeft < lockoutMs) {
                                                                                        detectedFoot = null; // hard lockout: too soon after last L event
                                                                                    } else {
                                                                                        lastStepTimeLeft = now;
                                                                                        if (lastActiveFoot === "L") {
                                                                                            detectedFoot = null; // alternation guard: L→L without R in between
                                                                                        }
                                                                                    }
                                                                                } else if (detectedFoot === "R") {
                                                                                    if (now - lastStepTimeRight < lockoutMs) {
                                                                                        detectedFoot = null; // hard lockout: too soon after last R event
                                                                                    } else {
                                                                                        lastStepTimeRight = now;
                                                                                        if (lastActiveFoot === "R") {
                                                                                            detectedFoot = null; // alternation guard: R→R without L in between
                                                                                        }
                                                                                    }
                                                                                }

                                                                                // 3. Process Verified Step Trigger & Polarity Logic
                                                                                if (detectedFoot === "L") {
                                                                                    lastActiveFoot = "L";
                                                                                    triggerImpact = true;
                                                                                    activeFoot = "L";
                                                                                    // Use T-1 CF angle (frame before trigger): captures pre-contact orientation
                                                                                    // before roll-through distorts the instantaneous accel angle at impact.
                                                                                    activeTheta = Math.round(prevPitchLeftAngle - leftMountOffset);
                                                                                    activeJerk = preJerkL; // aZ change over 20 ms ÷ 0.005 s (historic 200 Hz scaling: 4× g/s)

                                                                                    let is_backward = (prevPitchLeftAngle < leftMountOffset);
                                                                                    activeDirection = is_backward ? "BACKWARD" : "FORWARD";
                                                                                    lastDirectionL = activeDirection;
                                                                                    pushIntegralL = 0; // L just landed — reset its push-off accumulator
                                                                                }
                                                                                else if (detectedFoot === "R") {
                                                                                    // RIGHT FOOT
                                                                                    lastActiveFoot = "R";
                                                                                    triggerImpact = true;
                                                                                    activeFoot = "R";
                                                                                    // Use T-1 CF angle — same principle as left foot.
                                                                                    activeTheta = Math.round(prevPitchRightAngle - rightMountOffset);
                                                                                    activeJerk = preJerkR; // aZ change over 20 ms ÷ 0.005 s (historic 200 Hz scaling: 4× g/s)

                                                                                    let is_backward = (prevPitchRightAngle < rightMountOffset);
                                                                                    activeDirection = is_backward ? "BACKWARD" : "FORWARD";
                                                                                    lastDirectionR = activeDirection;
                                                                                    pushIntegralR = 0; // R just landed — reset its push-off accumulator
                                                                                }

                                        // --- Grounding: open measurement windows ---
                                        if (triggerImpact) {
                                            if (pelvicOk) {
                                                sdrActive = true; sdrStartTime = now; sdrFootJerk = activeJerk; sdrPelvisJerkPeak = 0;
                                                pdActive = true;  pdStartTime = now;  pdMinAz = aVertP; pdMinTime = now;
                                            }
                                            rsmActive = true; rsmStartTime = now; rsmActiveFoot = activeFoot;
                                            rsmSum = 0; rsmCount = 0; rsmPrevGPitch = new Array(LAG).fill((activeFoot === "L") ? gPitchL : gPitchR);
                                        }

                                        // 4. TERMINAL STANCE / POWER PUSH DETECTION (Windlass Push-off from Trailing Foot)
                                        // Directional thresholds: a foot that last stepped BACKWARD is trailing in a forward walk
                                        // → needs more drive (≥200°/s). A foot that last stepped FORWARD is trailing in a
                                        // backward walk / anchor redistribution → subtler push sufficient (≥160°/s).
                                        // Detection gate: aY > 0.15g confirms floor shear (filters unweighted foot swings).
                                        // Two complementary signals: instantaneous peak (catches short explosive pushes) and
                                        // energy integral accumulated since last landing (catches sustained lower-amplitude drives).
                                        let   sfPush            = 500 / Math.max(400, stepDurationMs);
                                        const PUSH_DETECT       = Math.round(120 * sfPush);
                                        // Follower push-off is more compact — lower POWER threshold.
                                        // bwd→fwd (BACKWARD last step): 200→160°/s | fwd→bwd (FORWARD last step): 160→130°/s
                                        const PUSH_OPT_FWD      = Math.round((followerMode ? 160 : 200) * sfPush);
                                        const PUSH_OPT_BWD      = Math.round((followerMode ? 130 : 160) * sfPush);
                                        const PUSH_INT_DETECT   = 12;
                                        const PUSH_INT_OPT_FWD  = followerMode ? 16 : 20;
                                        const PUSH_INT_OPT_BWD  = followerMode ? 13 : 16;
                                        let pushPeakL = aYL > 0.15 ? -gPitchL : 0;
                                        let pushPeakR = aYR > 0.15 ? -gPitchR : 0;
                                        let pushOptL    = (lastDirectionL === "BACKWARD") ? PUSH_OPT_FWD : PUSH_OPT_BWD;
                                        let pushOptR    = (lastDirectionR === "BACKWARD") ? PUSH_OPT_FWD : PUSH_OPT_BWD;
                                        let pushIntOptL = (lastDirectionL === "BACKWARD") ? PUSH_INT_OPT_FWD : PUSH_INT_OPT_BWD;
                                        let pushIntOptR = (lastDirectionR === "BACKWARD") ? PUSH_INT_OPT_FWD : PUSH_INT_OPT_BWD;
                                        let pushLevelPeakL = (pushPeakL >= pushOptL)        ? 2 : (pushPeakL >= PUSH_DETECT)     ? 1 : 0;
                                        let pushLevelPeakR = (pushPeakR >= pushOptR)        ? 2 : (pushPeakR >= PUSH_DETECT)     ? 1 : 0;
                                        let pushLevelIntL  = (pushIntegralL >= pushIntOptL) ? 2 : (pushIntegralL >= PUSH_INT_DETECT) ? 1 : 0;
                                        let pushLevelIntR  = (pushIntegralR >= pushIntOptR) ? 2 : (pushIntegralR >= PUSH_INT_DETECT) ? 1 : 0;
                                        let pushLevelL = Math.max(pushLevelPeakL, pushLevelIntL);
                                        let pushLevelR = Math.max(pushLevelPeakR, pushLevelIntR);
                                        let pushLevel  = Math.max(pushLevelL, pushLevelR);
                                        if (pushLevel > 0) lastPowerPushTime = now;
                                        let powerBadge = document.getElementById('powerBadge');
                                        if (powerBadge) {
                                            if (now - lastPowerPushTime < 400) {
                                                if (pushLevel === 2) {
                                                    powerBadge.className = "badge badge-green";
                                                    powerBadge.style.cssText = "";
                                                    powerBadge.innerText = followerMode ? "🚀 POWER PUSH " + Math.round(Math.max(pushPeakL, pushPeakR)) + "°/s" : "🚀 POWER PUSH";
                                                } else {
                                                    powerBadge.className = "badge badge-yellow";
                                                    powerBadge.style.cssText = "";
                                                    powerBadge.innerText = followerMode ? "↗ PUSH " + Math.round(Math.max(pushPeakL, pushPeakR)) + "°/s" : "↗ PUSH";
                                                }
                                            } else {
                                                powerBadge.className = "badge";
                                                powerBadge.style.cssText = "background:#1e272e; color:#8b949e;";
                                                powerBadge.innerText = "— PUSH-OFF";
                                            }
                                        }

                                        // Wenn ein Schritt gelandet ist -> UI & Richtungsbewertung sofort aktualisieren
                    if (triggerImpact) {
                                                // Determine step duration t_step since last step; update cadence estimate for lockout
                        let currentStepDuration = Math.max(200, Math.min(1500, now - lastStepTimestamp));
                        lastStepTimestamp = now;
                        // EMA smooth — prevents single anomalous interval from corrupting DS% denominator.
                        // α=0.55 (new sample weight) — fast convergence on tempo changes.
                        stepDurationMs = Math.round(stepDurationMs * 0.45 + currentStepDuration * 0.55);
                        // Reset both landedAt — timed-exit clock starts fresh for both feet from the step event.
                        leftLandedAt = now; rightLandedAt = now;

                        let dirBadge = document.getElementById('dirBadge');
                        let badge = document.getElementById('strikeBadge');
                        
                        // Guard against accel transients during rapid direction changes (e.g. 107° spike in v4 analysis).
                        // No valid WCS step angle exceeds ±45° — values outside that range are sensor artefacts.
                        activeTheta = Math.max(-45, Math.min(45, activeTheta));

                        // Reset debug source — overwritten below if dθ window fires.
                        lastDirVal = null;  lastDirSrc = "θ";

                        // Ambiguous zone (0° < θ < +10°): resolve direction from pitch-angle trend.
                        // Negative θ already confirms plantarflexion → BACKWARD, no trend check needed.
                        // Forward step: foot dorsiflexes during swing → θ rises → positive trend.
                        // Backward step: foot plantarflexes during swing → θ falls → negative trend.
                        // No left/right sign inversion required — both use same calibrated θ convention.
                        if (activeTheta > 0 && activeTheta < 10) {
                            let tBuf = (activeFoot === "L") ? thetaBufferL : thetaBufferR;
                            // tBuf[len-j] = θ j frames ago. Tuned at 50 Hz as tBuf[len-2] − tBuf[len-9] with
                            // the buffer filled before the CF update: θ 40 ms ago minus θ 180 ms ago.
                            const TR_NEW = 2 * LAG, TR_OLD = 9 * LAG;
                            if (tBuf.length >= TR_OLD) {
                                let thetaTrend = tBuf[tBuf.length - TR_NEW] - tBuf[tBuf.length - TR_OLD]; // 40 ms ago minus 180 ms ago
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


                        document.getElementById('jerkVal').innerText = Math.round(activeJerk / 4); // ÷4 converts internal 200Hz-scaled value to actual g/s at poll rate

                                                // Direction badge: reliable only at θ-zone extremes
                                                if (activeTheta >= 6) {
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
                                                badge.style.cssText = "";
                                                if (activeTheta >= 6) {
                                                    if (activeJerk > 520) {
                                                        badge.className = "badge badge-red";    badge.innerText = "HEEL SLAM ⚠";
                                                        playImpactClick(1200);
                                                    } else {
                                                        badge.className = "badge badge-green";  badge.innerText = "HEEL STRIKE ✓";
                                                    }
                                                } else if (activeTheta < -6) {
                                                    if (activeJerk > 520) {
                                                        badge.className = "badge badge-red";    badge.innerText = "TOE JAM ⚠";
                                                        playImpactClick(1200);
                                                    } else {
                                                        badge.className = "badge badge-green";  badge.innerText = "TOE-FIRST ✓";
                                                    }
                                                } else {
                                                    // Ambiguous zone: quality only (all backward steps + flat forward steps)
                                                    // Internal values are 4× displayed g/s (aZ change over 20 ms ÷ 0.005 s divisor)
                                                    // 520 = 130 g/s displayed (genuine hard impact), 220 = 55 g/s (elevated but normal)
                                                    if (activeJerk > 520) {
                                                        badge.className = "badge badge-red";    badge.innerText = "HARD IMPACT ⚠";
                                                        playImpactClick(1200);
                                                    } else if (activeJerk > 220) {
                                                        badge.className = "badge badge-yellow"; badge.innerText = "MODERATE";
                                                    } else {
                                                        badge.className = "badge badge-green";  badge.innerText = "SOFT ✓";
                                                    }
                                                    brushPending = true; brushPendingTime = now; brushPendingFoot = activeFoot;
                                                }

                        // Hip-Foot Coupling — compare when pelvis gYaw peaked vs foot impact time
                        // leadMs = ms since peak: large = hips moved well before foot landed (leads)
                        if (pelvicOk && gYawTimedBuf.length >= 3) {
                            let peak = gYawTimedBuf.reduce((a,b) => b.v > a.v ? b : a);
                            let leadMs = now - peak.t;
                            let hfBadge = document.getElementById('hipFootBadge');
                            if (hfBadge) {
                                if      (leadMs > 100) { hfBadge.className = 'badge badge-green';  hfBadge.style.cssText = ''; hfBadge.innerText = 'HIP LEADS'; }
                                else if (leadMs > 40)  { hfBadge.className = 'badge badge-yellow'; hfBadge.style.cssText = ''; hfBadge.innerText = 'IN SYNC'; }
                                else                   { hfBadge.className = 'badge badge-red';    hfBadge.style.cssText = ''; hfBadge.innerText = 'HIP LAGS'; }
                            }
                        }

                        // Anchor Settle — AMBIGUOUS steps extend the window only within the first 2000ms (anchor triple duration at 60BPM)
                        // After 2000ms the timer fires naturally; this prevents walk-steps classified as AMBIGUOUS from locking the window open indefinitely
                        if (anchorSettleActive && pelvicOk && activeDirection === "AMBIGUOUS") {
                            if (now - anchorSettleStartTime < 2000 && anchorSettleBwdCount < 2) {
                                anchorSettleLastTrigger = now; // extend deadline for beat& arriving within anchor triple (bwd<2 only)
                            }
                            // after bwd>=2 (beat6 done) or after 2000ms: ignore, let timer evaluate
                        }
                        // Only a clear FORWARD step force-evaluates (≥2 bwd) or cancels (<2 bwd)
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
                                anchorSettleStartTime = now;
                                anchorSettleSamples   = { aSagP: [], gYawP: [], aLatP: [] };
                                anchorSettleBwdCount  = 0;
                            }
                            anchorSettleBwdCount++;
                            if (anchorSettleBwdCount <= 2) {
                                anchorSettleLastTrigger = now;  // extend deadline only for triple (beat5 + beat6); subsequent backward steps don't reopen window
                            }
                            anchorWindowMs = Math.min(900, Math.max(280, Math.round(stepDurationMs * 1.05)));
                            // Close settle window before next FWD step: at 90 BPM → 367ms, at 80 BPM → 400ms (cap)
                            anchorSettleWindowMs = Math.min(400, Math.max(280, Math.round(stepDurationMs * 0.55)));
                            let ab = document.getElementById('anchorSettleBadge');
                            if (ab) { ab.className = 'badge'; ab.style.cssText = 'background:#1e272e;color:#8b949e;'; ab.innerText = 'MEASURING...'; }
                            let hse = document.getElementById('hipSettleBadge');
                            if (hse) { hse.className = 'badge'; hse.style.cssText = 'background:#1e272e;color:#8b949e;'; hse.innerText = 'MEASURING...'; }
                        }

                        // Ball-to-Heel anchor progression — always triggered on backward step (no pelvis required)
                        if (activeDirection === "BACKWARD") {
                            anchorThetaActive      = true;
                            anchorThetaFoot        = activeFoot;
                            anchorThetaStart       = now;
                            anchorThetaSamples     = [];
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
                            heelBallStart    = now;
                            heelBallWindowMs = Math.min(500, Math.max(280, stepDurationMs));
                            heelBallSamples  = [];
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


                        if (activeJerk > 520) playImpactClick(500); // 520 = 130 g/s displayed (genuine hard impact; ×4 scale: 20 ms change ÷ 0.005 s)

                        // Start post-impact monitoring windows — reset badges to pending
                        loadingSamples = []; loadingActive = true; loadingFoot = activeFoot;
                        rollSamples    = []; rollActive    = true; rollFoot    = activeFoot;
                        let lBadge = document.getElementById('loadBadge');
                        let rBadge = document.getElementById('rollBadge');
                        if (lBadge) { lBadge.className = "badge"; lBadge.style.cssText = "background:#1e272e;color:#8b949e;"; lBadge.innerText = "— LOADING"; }
                        if (rBadge) { rBadge.className = "badge"; rBadge.style.cssText = "background:#1e272e;color:#8b949e;"; rBadge.innerText = "— ANKLE ROLL"; }
                        // Start delay ramp monitor
                        delayMonActive = true; delayMonFoot = activeFoot; delayMonDir = activeDirection;
                        delayMonStartTime = now; delayMonConsec = 0;
                        let dBadge = document.getElementById('delayBadge');
                        if (dBadge) { dBadge.className = "badge"; dBadge.style.cssText = "background:#1e272e;color:#8b949e;"; dBadge.innerText = "— DELAY"; }
                    
                        // Force-close any running DS episode so it is not unboundedly accumulated
                        // across multiple steps (v12 fix for bimodal 0%/800%+ failure from v11).
                        if (dsEpisodeActive) {
                            lastCompletedDsMs = Math.min(now - dsEpisodeStart, stepDurationMs);
                            peakDsThisStep = Math.max(peakDsThisStep, lastCompletedDsMs);
                            dsEpisodeEndTime = now;
                            dsEpisodeActive = false;
                        }
                        dsEpisodeGated = false; // clear timeout gate — episode may start fresh after this step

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

                    // C. Delay Ramp — tempo-normalised weight transfer timing
                    if (delayMonActive) {
                        let monAz = delayMonFoot === "L" ? aZL : aZR;
                        let monGy = delayMonFoot === "L" ? gPitchL : gPitchR;
                        if (Math.abs(monAz - 1.0) < 0.15 && Math.abs(monGy) < 40) {
                            delayMonConsec++;
                        } else {
                            delayMonConsec = 0;
                        }
                        let elapsed = now - delayMonStartTime;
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

                    // D. Brush+Heel reclassification — 200 ms window after flat/ambiguous forward contact
                    // If a second aZ peak (>1.05g) with positive accel angle (>8°) is detected on the
                    // same foot, the initial flat contact was the brush phase → reclassify to BRUSH+HEEL.
                    if (brushPending) {
                        if (now - brushPendingTime < 200) {
                            let footAZ    = Math.abs(brushPendingFoot === "L" ? aZL : aZR);
                            let footAngle = brushPendingFoot === "L"
                                ? (lastAccelAngleL - leftMountOffset)
                                : (lastAccelAngleR - rightMountOffset);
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

                    // F. Ball-to-Heel anchor progression — sample foot θ during anchor window
                    if (anchorThetaActive) {
                        let thetaAnch = anchorThetaFoot === 'L'
                            ? (pitchLeftAngleRaw  - leftMountOffset)
                            : (pitchRightAngleRaw - rightMountOffset);
                        anchorThetaSamples.push(thetaAnch);
                        if (now - anchorThetaStart >= anchorWindowMs) {
                            anchorThetaActive = false;
                            let n = anchorThetaSamples.length;
                            if (n >= nFrames(120)) {
                                let half      = Math.floor(n / 2);
                                let earlyMean = anchorThetaAtTrigger;  // T-1 snapshot: pre-reset actual plantarflexion
                                let qStart    = Math.max(0, n - Math.max(nFrames(60), Math.floor(n / 4)));
                                let lateMean  = anchorThetaSamples.slice(qStart).reduce((a, b) => a + b, 0) / (n - qStart);
                                let bh = document.getElementById('ballHeelBadge');
                                if (bh) {
                                    if      (earlyMean >= 0)                 { bh.className = 'badge badge-yellow'; bh.style.cssText = ''; bh.innerText = 'HEEL-FIRST'; }
                                    else if (earlyMean < -2 && lateMean > 3) { bh.className = 'badge badge-green';  bh.style.cssText = ''; bh.innerText = 'BALL→HEEL ✓'; }
                                    else if (earlyMean <  0 && lateMean > 0) { bh.className = 'badge badge-yellow'; bh.style.cssText = ''; bh.innerText = 'PARTIAL ROLL'; }
                                    else                                     { bh.className = 'badge badge-red';    bh.style.cssText = ''; bh.innerText = 'BALL ONLY ⚠'; }
                                }
                            }
                        }
                    }

                    // G. Heel-to-Ball forward progression — sample foot θ during forward step window
                    if (heelBallActive) {
                        let thetaFwd = heelBallFoot === 'L'
                            ? (pitchLeftAngleRaw  - leftMountOffset)
                            : (pitchRightAngleRaw - rightMountOffset);
                        heelBallSamples.push(thetaFwd);
                        if (now - heelBallStart >= heelBallWindowMs) {
                            heelBallActive = false;
                            let n = heelBallSamples.length;
                            if (n >= nFrames(120)) {
                                let half      = Math.floor(n / 2);
                                let earlyMean = heelBallSamples.slice(0, half).reduce((a, b) => a + b, 0) / half;
                                let lateMean  = heelBallSamples.slice(half).reduce((a, b) => a + b, 0) / (n - half);
                                let drop = earlyMean - lateMean;   // positive = θ dropped (heel → ball)
                                let rise = lateMean - earlyMean;   // positive = θ rose   (ball → heel)
                                let hb = document.getElementById('heelBallBadge');
                                if (hb) {
                                    // Heel-lead forward step
                                    if      (earlyMean >  2 && drop >  3) { hb.className = 'badge badge-green';  hb.style.cssText = ''; hb.innerText = 'HEEL→BALL ✓'; }
                                    else if (earlyMean >  0 && drop >  1) { hb.className = 'badge badge-yellow'; hb.style.cssText = ''; hb.innerText = 'PARTIAL ROLL'; }
                                    else if (earlyMean >  2)              { hb.className = 'badge badge-red';    hb.style.cssText = ''; hb.innerText = 'HEEL STUCK ⚠'; }
                                    // Ball-lead forward step
                                    else if (earlyMean < -2 && rise >  3) { hb.className = 'badge badge-green';  hb.style.cssText = ''; hb.innerText = 'TOE→HEEL ✓'; }
                                    else if (earlyMean <  0 && rise >  1) { hb.className = 'badge badge-yellow'; hb.style.cssText = ''; hb.innerText = 'PARTIAL ROLL'; }
                                    else                                  { hb.className = 'badge badge-yellow'; hb.style.cssText = ''; hb.innerText = 'FLAT-FOOT'; }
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

                    // Rolling 2-second proportional stance timeline (left / double / right)
                    let stanceState = 0;
                    if      (leftOnGround && rightOnGround) stanceState = 3;
                    else if (leftOnGround)                  stanceState = 1;
                    else if (rightOnGround)                 stanceState = 2;
                    stanceBuffer.shift(); stanceBuffer.push(stanceState);

                    let countLeft   = stanceBuffer.filter(s => s === 1).length;
                    let countDouble = stanceBuffer.filter(s => s === 3).length;
                    let countRight  = stanceBuffer.filter(s => s === 2).length;
                    let bufTotal    = stanceBuffer.length;

                    let leftPct   = (countLeft   / bufTotal * 100).toFixed(1);
                    let doublePct = (countDouble / bufTotal * 100).toFixed(1);
                    let rightPct  = (countRight  / bufTotal * 100).toFixed(1);

                    let leftBarEl   = document.getElementById('stanceBarLeft');
                    let doubleBarEl = document.getElementById('stanceBarDouble');
                    let rightBarEl  = document.getElementById('stanceBarRight');
                    leftBarEl.style.left    = "0%";
                    leftBarEl.style.width   = leftPct + "%";
                    doubleBarEl.style.left  = leftPct + "%";
                    doubleBarEl.style.width = doublePct + "%";
                    rightBarEl.style.left   = (parseFloat(leftPct) + parseFloat(doublePct)).toFixed(1) + "%";
                    rightBarEl.style.width  = rightPct + "%";

                    // 4. ASI (Abroll-Symmetrie) & GEGLÄTTETE Roll-Smoothness
                    // Only recalculate while either foot is actively moving — prevents noise accumulation during static standing
                    if (Math.abs(gPitchL) > 15 || Math.abs(gPitchR) > 15) {
                        let intL = pitchLeftHistory.reduce((a, b) => a + Math.abs(b), 0);
                        let intR = pitchRightHistory.reduce((a, b) => a + Math.abs(b), 0);
                        let intSum = intL + intR;
                        let asiRaw = (intSum > 0) ? (2 * Math.abs(intL - intR) / intSum) * 100 : 0;
                        // IIR smoothing (α=0.15 per 20 ms): suppresses single-swing asymmetry spikes while tracking real bilateral imbalance
                        asiSmoothed += (Math.min(100, asiRaw) - asiSmoothed) * emaAlpha(0.15);
                        let asiRounded = Math.round(asiSmoothed);
                        document.getElementById('asiVal').innerText = asiRounded + " %";
                        let asiBadge = document.getElementById('asiBadge');
                        if (asiBadge) {
                            // Follower pattern is structurally more asymmetric (connection side, reactive timing).
                            // Leader: ≤15 % SYMMETRIC, ≤35 % MINOR | Follower: ≤25 % SYMMETRIC, ≤40 % MINOR
                            let asiSymThr = followerMode ? 25 : 15;
                            let asiMinThr = followerMode ? 40 : 35;
                            if (asiRounded <= asiSymThr)      { asiBadge.className = "badge badge-green";  asiBadge.innerText = "SYMMETRIC"; }
                            else if (asiRounded <= asiMinThr) { asiBadge.className = "badge badge-yellow"; asiBadge.innerText = "MINOR ASYM"; }
                            else                              { asiBadge.className = "badge badge-red";    asiBadge.innerText = "ASYMMETRIC"; }
                        }
                    }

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
                        else                          { smoothBadge.className = "badge badge-red";    smoothBadge.innerText = "ROUGH"; }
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
                                    else                 { el.className='badge badge-red';    el.innerText='STIFF'; }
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
                                if (rollVar < 130) { el.className='badge badge-green';  el.innerText='CLEAN ROLL ✓'; }
                                else if (rollVar < 300) { el.className='badge badge-yellow'; el.innerText='MODERATE ROLL'; }
                                else                    { el.className='badge badge-red';    el.innerText='SLAPPING'; }
                            }
                        }
                    }
                    // Composite grounding score
                    {
                        let gs = document.getElementById('groundingScore');
                        if (gs) {
                            let scores = [
                                { id:'sdrBadge',        w:0.40 },
                                { id:'phaseDelayBadge', w:0.30 },
                                { id:'rollSmoothBadge', w:0.30 }
                            ];
                            let total = 0, wSum = 0;
                            scores.forEach(s => {
                                let el = document.getElementById(s.id);
                                if (!el) return;
                                let v = el.className.includes('badge-green') ? 1.0
                                      : el.className.includes('badge-yellow') ? 0.5
                                      : el.className.includes('badge-red')    ? 0.0
                                      : -1;
                                if (v >= 0) { total += v * s.w; wSum += s.w; }
                            });
                            if (wSum > 0) {
                                let score = Math.round((total / wSum) * 100);
                                gs.innerText = score + ' GND';
                                let gndColor = score >= 65 ? '#66bb6a' : score >= 35 ? '#ffa726' : '#ef5350';
                                gs.style.color = gndColor;
                                let gb = document.getElementById('groundingBar');
                                if (gb) { gb.style.width = score + '%'; gb.style.background = gndColor; }
                            }
                        }
                    }

                    prevAccelZLeft2     = prevAccelZLeft;     prevAccelZLeft     = aZL;
                    prevAccelZRight2    = prevAccelZRight;    prevAccelZRight    = aZR;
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
                        let lOff = leftMountOffset,  lTh = pitchLeftAngleRaw  - lOff;
                        let rOff = rightMountOffset, rTh = pitchRightAngleRaw - rOff;
                        let elLO = document.getElementById('dbgLOff');   if (elLO) elLO.innerText = lOff.toFixed(1);
                        let elLT = document.getElementById('dbgLTheta'); if (elLT) elLT.innerText = lTh.toFixed(1);
                        let elRO = document.getElementById('dbgROff');   if (elRO) elRO.innerText = rOff.toFixed(1);
                        let elRT = document.getElementById('dbgRTheta'); if (elRT) elRT.innerText = rTh.toFixed(1);
                        let elAL = document.getElementById('dbgAccL');   if (elAL) elAL.innerText = lastAccelAngleL.toFixed(1);
                        let elAR = document.getElementById('dbgAccR');   if (elAR) elAR.innerText = lastAccelAngleR.toFixed(1);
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
        forEachFrame(data, (d, frameMs) => {
            try { onSensorData(d, frameMs); } catch (e) { fetchErrCount++; console.error(e); }
        });
        drawPitchChart();
        notePoll(data, tArrive, performance.now() - tArrive);
    }, () => { fetchErrCount++; streamClockOffset = null; lastFrameMs = null; });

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

    // Landscape packs the cards into fixed grid cells. When a card's content is taller than its cell
    // (ADV with pelvis + thorax on a short phone screen, a taller header with the dev buttons, the
    // debug rows), shrink that card's content just enough to fit instead of clipping its bottom rows.
    // Cards that grow with their content (portrait) never overflow and stay at full size.
    function fitDashboardCards() {
        document.querySelectorAll('.dashboard-grid > .card').forEach(card => {
            const kids = Array.from(card.children);
            kids.forEach(k => { k.style.zoom = ''; });
            if (card.offsetParent === null) return;  // hidden
            let z = 1;
            for (let i = 0; i < 6 && z > 0.6 && card.scrollHeight > card.clientHeight + 1; i++) {
                z = Math.max(0.6, z * Math.min(0.98, card.clientHeight / card.scrollHeight));
                kids.forEach(k => { k.style.zoom = z.toFixed(3); });
            }
        });
    }
    window.addEventListener('resize', fitDashboardCards);
    setInterval(fitDashboardCards, 500);  // also catches rows/badges appearing as sensors come online
    fitDashboardCards();
</script>
</body>
</html>
)rawliteral";

#endif