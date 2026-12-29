# WCS-Verbindungs-Dashboard — Technische Referenz

Dieses Dokument beschreibt die mathematischen und biomechanischen Grundlagen des **Verbindungs-Dashboards** (`/`) — Verbindungskraftmessung, Jerk/Führungsqualität und Fußabroll-Visualisierung im Partner-Graphen.

> **Zielgruppe:** Entwickler und technisch interessierte Trainer. Für den tänzergerichteten Leitfaden siehe [dancer_guide_partner.md](dancer_guide_partner.md).

> Systemarchitektur, Sensorfusion, ESP-NOW-Protokoll und die vollständige Schritterkennungs-Pipeline sind unter [Solo-Dashboard — Technische Referenz](solo_explanations.md) beschrieben.

---

## 1. Fußabrollqualität (Partner-Graph)

Die Cyan- (links) und Magenta- (rechts) Linien im kombinierten Analyse-Graphen zeigen einen kontinuierlichen Qualitätswert aus Aufprallbeschleunigung und Rotationsartikulation:

$$\text{FootQuality} = \frac{\lvert \omega_\text{pitch} \rvert}{1{,}0 + \max(0,\  \lvert a_z \rvert - 1{,}0) \times 2{,}0}$$

> Der Nenner bestraft nur Aufpralle oberhalb von 1 g — das Anheben des Fußes (Werte unter 1 g) verschlechtert den Qualitätswert nicht.

Ein **Stampf-Fehler** (vertikaler Cyan/Magenta-Marker) wird ausgelöst, wenn beide Bedingungen gleichzeitig gelten:

`|accel_z| > ACCEL_MAX`  und  `|gyro_x| < GYRO_MIN`

Die vollständige biomechanische Herleitung dieser Schwellenwerte (Rocker-Modell, Plantarflexionsphasen, empirische Analyse) ist unter [solo_explanations.md](solo_explanations.md) beschrieben.

---

## 2. Verbindungskraft & Gewichtsverteilung

*   **Gemessener Wert:** `weight` — Druck-/Zugkraft in Gramm (g) vom Dehnungsmessstreifen zwischen den beiden Tänzern.
*   **Biomechanische Bedeutung:** Repräsentiert die physische Spannung und Kompression, die durch den Verbindungsrahmen zwischen den Tanzpartnern übertragen wird.
    *   **Positive Werte (> 0 g):** Kompression (drücken / aufeinander zugehen).
    *   **Negative Werte (< 0 g):** Zugspannung (ziehen / voneinander wegstrecken).

---

## 3. Hand-Jerk & Führungsgeschmeidigkeit

Jerk (Ruck) bezeichnet die Änderungsrate der Beschleunigung — abrupte Spitzen korrelieren direkt mit ruckartiger, unangekündigter Umlenkung oder Ziehen in der Partnerverbindung.

*   **Berechnungen:**
    1.  **Gewichts-Änderungsrate (Kraftrate)** in g/s, aus der Handkraft $W$ (in g) zweier aufeinanderfolgender Hand-Pakete:

        $$\text{forceRate} = \frac{\lvert W_{\text{aktuell}} - W_{\text{vorher}} \rvert}{\Delta t}$$

    2.  **Räumliche Beschleunigungsrate (Bewegungsrate)** in g/s, mit $\Delta a_x = a_{x,\text{aktuell}} - a_{x,\text{vorher}}$ (ebenso $\Delta a_y$, $\Delta a_z$):

        $$\text{motionRate} = \frac{\sqrt{(\Delta a_x)^2 + (\Delta a_y)^2 + (\Delta a_z)^2}}{\Delta t}$$

    3.  **Normierter Hand-Jerk-Index** (0 bis 1):

        $$\text{jerkIndex} = \min\left(1;\ \frac{\text{forceRate}}{8000\ \text{g/s}} + \frac{\text{motionRate}}{8\ \text{g/s}}\right)$$

        $\Delta t$ beträgt 100 ms: Der HX711 der Hand-Einheit liefert alle 100 ms einen neuen Wert. Die Raten werden einmal pro neuem Handwert berechnet und bis zum nächsten gehalten; kommt 200 ms lang kein neuer Wert, fallen sie auf 0. Geglättet wird für die Anzeige nur der fertige Index.

    > Beide Terme werden *vor* der Kombination in Raten pro Sekunde umgerechnet, sodass die Einheiten kohärent sind (die frühere Form `ΔW/50 + accelJerk×15` mischte Gramm mit g und wird nicht mehr verwendet). Es gelten dieselben Grenzen wie beim Jerk-Alarm (§4); der obere Rand des Diagramms entspricht also der Alarmgrenze.

*   **Biomechanische Bedeutung:** Hohe Werte weisen auf abrupte Stöße, plötzliche Rucke oder Mikrostottern im Führungs-/Folge-Rahmen hin — kein kontinuierlicher, flüssiger Impulstransfer.

---

## 4. Schwellenwerte

| Parameter | Wert | Herleitung / Begründung |
| :--- | :--- | :--- |
| **`GYRO_MIN`** | $80{,}0\ \text{deg/s}$ | Empirisch aus Tests sauberer Fußartikulierung abgeleitet; Werte darunter fehlt die notwendige Rollbewegung. |
| **`ACCEL_MAX`** | $1{,}5\ g$ | Typische Grenze zwischen gedämpften Schritten und harten Aufprallstößen. |
| **Jerk-Alarm (`jerk` → `serverJerk`)** | $\dfrac{\text{forceRate}}{8000\ \text{g/s}} + \dfrac{\text{motionRate}}{8\ \text{g/s}} > 1$ | Berechnet der Master für jedes Hand-Paket mit den Raten aus §3. $\Delta t$ ist die Zeit zwischen zwei Hand-Paketen nach der eigenen Uhr der Hand-Einheit, begrenzt auf 10–100 ms (der HX711 liefert alle 100 ms einen neuen Wert). Der Alarm wird für die Alarm-Haltezeit gehalten und erzeugt die senkrechte orange Markierung (eine Markierung am Beginn jedes Alarms, kein Ton); der Browser leitet ihn nicht neu ab. Die gelbe Graph-Linie nutzt den normierten `jerkIndex` aus §3. Frühere Firmware verglich die rohen Differenzen pro Paket, sodass der Alarm davon abhing, wie oft die Hand-Einheit sendete. |
| **Schritt-Jerk (SLAM/JAM/HARD)** | $400$ intern (= $100\ \text{g/s}$ angezeigt); `MODERATE` über $220$ (= $55\ \text{g/s}$) | Dieselben Werte wie im Solo-Dashboard. Historie: ursprünglich $88$ (= $22\ \text{g/s}$), später $136$ (= $34\ \text{g/s}$) mit Verbindungskraft-Gate. Im Dezember 2026 an Solo angeglichen (damals $130\ \text{g/s}$), im selben Monat auf $100\ \text{g/s}$ gesenkt, als der Schritt-Jerk zum Jerk des ganzen Beschleunigungsvektors rund um die Landung wurde — eine erste Schätzung, die mit echten Slams noch geprüft werden muss. Das Kraft-Gate ist vorerst aus. Siehe §7. |
| **Diagramm-Skalierung** | $-10000\ \text{g}$ bis $+10000\ \text{g}$ | Von ±5000 g erweitert, nachdem Kraftspitzen über 6 kg auf All-Star-Niveau am alten Bereich clippten. |

---

## 5. Visualisierungsarchitektur

Das Frontend erhält alle 20 ms einen Sensor-Snapshot über den WebSocket-Push des Masters (`/ws`, 50 Hz), der die 100-Hz-Frames seit dem vorherigen enthält (jedes Sensor-Sample), führt pro Frame einen Verarbeitungsschritt aus und stellt die Ergebnisse über `requestAnimationFrame` auf HTML5-Canvas-Elementen dar:

1.  **Verbindungskraft-Diagramm (`graph_kraft`):**
    *   Echtzeit-Gewichtskurven über ein gleitendes 10-Sekunden-Fenster.
    *   Dynamische Linienfärbung: **Grün** (Kompression / positive Last) und **Rot** (Zugspannung / negative Last) basierend auf Nulldurchgangslogik.
2.  **Kombiniertes Analyse-Diagramm (`graph_kombi`):**
    *   **Fußqualitätskurven:** Linker Fuß (Cyan), rechter Fuß (Magenta) — kontinuierlicher Qualitätswert aus der Formel in §1. Die Kurve nutzt die volle Canvas-Höhe: `Q = 0` liegt am unteren Rand, `Q = 150` an der horizontalen Mittellinie, `Q = 300` am oberen Rand. Die Mittellinie ist damit eine aussagekräftige Schwelle: Kurven in der oberen Hälfte = überdurchschnittliche Abrollqualität; untere Hälfte = passiv oder impact-dominiert.
    *   **Jerk-Verfolgungskurve:** Gelbe Linie — normierter `jerkIndex` aus §3; der obere Rand des Diagramms ist die Alarmgrenze.
    *   **Fehlermarkierungen:** Vertikale Vollhöhen-Linien bei Schwellenwertüberschreitung:
        *   **Cyan / Blau:** Linker Fuß — Aufprall-/Artikulationsfehler.
        *   **Magenta / Lila:** Rechter Fuß — Aufprall-/Artikulationsfehler.
        *   **Orange:** Hand-Jerk-Alarm — eine Linie mit Dreieck an seinem Beginn, über den Kurven und Fuß-Markierungen gezeichnet.

![Kombiniertes Analyse-Diagramm beim Tanzen: Fußlinien in Cyan und Magenta, gelbe Jerk-Linie, orange Alarm-Markierung](/Attachments/screenshots/partner_graph_dance.jpg)

---

## 6. Pelvis-Metriken (Partner-Dashboard)

Wenn der Pelvis-Sensor (`foot_id = 4`) online ist, erscheinen fünf Badge-Metriken in der Status-Leiste. Alle fünf sind immer aktiv — kein Level-Gate.

| Badge | Signal | Schwellenwerte |
| :--- | :--- | :--- |
| **Hip Activation** | `gYaw`-Peak über 500 ms, IIR-geglättet | ≥ 45°/s → ACTIVE ✅ \| 25–45°/s → MODERATE ⚠ \| < 25°/s → STIFF HIPS ❌ |
| **Lateral Stability** | Varianz der lateralen Beckenbeschleunigung über 1 s | < 0,004 → STABLE ✅ \| 0,004–0,015 → SLIGHT SWAY ⚠ \| ≥ 0,015 → LATERAL SWAY ❌ (kraft-gegated → SLIGHT SWAY bei \|Kraft\| > 1500 g) |
| **Hip-Foot Coupling** | Vorlaufzeit: Peak-Hüftrotation → Fußkontakt | > 100 ms → HIP LEADS ✅ \| 40–100 ms → IN SYNC ⚠ \| ≤ 40 ms (oder Hüfte nach Fuß) → HIP LAGS ❌ |
| **Vertical Bounce** | Varianz der vertikalen Beckenbeschleunigung (Schwerkraft entfernt) über 1 s | < 0,006 → GROUNDED ✅ \| 0,006–0,038 → SLIGHT BOUNCE ⚠ \| ≥ 0,038 → BOUNCY ❌ |
| **Hip Settle** | Peak der lateralen Beckenbeschleunigung (`earlyLatPeak`) in der ersten Hälfte des Fensters nach einem Rückwärtsschritt (unten) | `earlyLatPeak` > 0,30 g → OVERSWING ⚠ \| 0,10–0,30 g + späte Varianz < 0,015 → HIP SETTLE ✓ ✅ \| 0,05–0,10 g → SLIGHT SETTLE ⚠ \| ≤ 0,05 g → NO HIP SETTLE ❌ |

![Partner-Statusleiste: Schritt-Zeile und alle fünf Becken-Badges aktiv](/Attachments/screenshots/partner_status_bar.jpg)

> **Hip Activation — tempoabhängige Schwellenwerte:** Die oben angezeigten Werte (45 °/s / 25 °/s) sind Referenzwerte bei 500 ms/Schritt. Zur Laufzeit skalieren die Schwellenwerte mit dem aktuellen Schrittintervall: `scaleFactor = 500 / max(400, stepDurationMs)`. Effektive Schwellenwerte: ACTIVE ≥ `round(45 × scaleFactor)` °/s, MODERATE ≥ `round(25 × scaleFactor)` °/s. Bei langsamem Tempo (700 ms/Schritt, scaleFactor ≈ 0,71): ACTIVE ≥ 32 °/s, MODERATE ≥ 18 °/s. Bei schnellem Tempo (400 ms/Schritt, scaleFactor = 1,25): ACTIVE ≥ 56 °/s, MODERATE ≥ 31 °/s. Die ACTIVE-Basis wurde für den Partner-Kontext von 60 auf 45 °/s gesenkt — der Slot dämpft die Rotationsgeschwindigkeit auch bei echter aktiver Hüftnutzung.

### Hip Settle — Messfenster

Becken-Samples werden ab dem ersten Rückwärtsschritt gesammelt. Das Badge wird `min(400, max(280, round(stepDurationMs × 0,55)))` ms nach dem letzten Rückwärtsschritt ausgewertet, das Fenster schließt also vor Count 1 der nächsten Figur. Ein erkannter Rückwärtsschritt reicht, um es zu starten.

---

## 7. Verbindungskraft-Gates (nur Partner-Dashboard)

Das Partner-Dashboard liest die Live-Verbindungskraft (`currentW`, Gramm) im Moment der Badge-Auswertung und nutzt sie, um kraft-induzierte Falschalarme zu unterdrücken. Diese Gates existieren **nicht** im Solo-Dashboard, wo es keine Verbindungskraft gibt. Alle wurden nach der Validierung eines All-Star-Partnervideos hinzugefügt, in dem >90 % der Warn-Badges mit Kraftspitzen statt echten Technikfehlern korrelierten.

| Badge | Gate-Bedingung | Verhalten bei aktivem Gate |
| :--- | :--- | :--- |
| **Schritt-Jerk** (SLAM/JAM/HARD) | — (vorerst aus) | Kein Gate. Die Partner-Ansicht nutzt eine Grenze von 100 g/s (400 intern) für alle Landungen; die Solo-Ansicht erlaubt bei Zehen- und flachen Landungen 140 g/s. Das frühere Gate (Schwelle ×1,8 über 2 kg, Basis 34 g/s) kann zurückkommen, falls Hardware-Tests kraftbedingte Falschalarme zeigen. |
| **Lateral Stability** | `\|currentW\| > 1500 g` | `LATERAL SWAY` (rot) herabgestuft auf `SLIGHT SWAY` (gelb) |

**Nicht gegated:** `OVERSWING` braucht kein Kraft-Gate — in der Validierung erzeugte es null Falschalarme selbst bei Kraftspitzen über 6 kg; die Schwelle `earlyLatPeak > 0,30 g` ist bereits robust. `BOUNCY` ist nicht kraft-gegated, aber seine Schwelle liegt höher als in der Solo-Ansicht (0,038 statt 0,030), um den Anstieg der vertikalen Varianz durch Rumpfanspannung gegen Partnerkraft aufzufangen.

---

## 8. Frame / Verbindungs-Kopplung (`p-frameBadge`)

> **⚠ Provisorisch.** Neue Metrik; alle Schwellenwerte unten sind Kalibrier-Startwerte, noch nicht WCS-validiert.

Nutzt **keinen Zusatzsensor** — vergleicht den Führungs-Kraftimpuls (Änderungsrate der Verbindungskraft) mit der horizontalen Bewegungsantwort des Beckens über ein kurzes Fenster. Zweck: Kraft erkennen, die über die Verbindung eingeleitet wird, sich aber **nicht** in Körperbewegung umsetzt (Elastizitätsverlust / Frame-Kollaps).

**Signale (pro Frame, 100 Hz):**
- `forceRate` (g/s) — die Rate pro Hand-Paket aus dem Jerk-Index (§3), gespeichert in `lastForceRate`.
- `pHoriz = √(pAy² + pAx²)` (g) — horizontale (sagittal+lateral) Beckenbeschleunigung; diese Achsen liegen in Ruhe bei ≈ 0, daher keine Schwerkraft-Entfernung nötig.
- Rollierende Puffer `frRateBuf`, `pHorizBuf` — je 30 Frames (300 ms).

**Klassifizierung** (braucht Hand **und** Becken online):

| Badge | Bedingung | Bedeutung |
| :--- | :--- | :--- |
| `— LINK` | `|currentW| < 1500 g` **oder** `peak(frRateBuf) < 800 g/s` | Kein aktiver Führungsimpuls zu bewerten |
| `TRANSMITTED ✓` | Impuls aktiv **und** `peak(pHorizBuf) ≥ 0,12 g` | Kraft mit Körperbewegung beantwortet — bis ins Zentrum durchgetragen |
| `SOFT LINK ⚠` | Impuls aktiv **und** `peak(pHorizBuf) < 0,12 g` | Starker Kraftimpuls, kaum Körperbewegung — elastisch absorbiert |

**Bekannte Einschränkung (im Code und im Tänzerguide dokumentiert):** Die Metrik kann eine *korrekte Counterbalance* (Halten gegen die Verbindung — gut) nicht von einem *Frame-Kollaps* (schlecht) unterscheiden. Beide zeigen sich als „Kraft eingeleitet, Körper statisch". Die Auflösung erfordert einen Oberkörper-/Torso-Sensor (Thorax-Pitch unter Last), den die Poise-Metriken des Solo-Dashboards liefern, den die Partner-Ansicht aber noch nicht auswertet. `SOFT LINK` als Hinweis behandeln, das Paar anzusehen — nicht als Urteil.
