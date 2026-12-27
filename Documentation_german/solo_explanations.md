# WCS Solo-Training Dashboard: Biomechanische & Technische Dokumentation

Dieses Dokument bietet eine umfassende Übersicht über die biomechanischen Metriken, Sensorfusions-Algorithmen, Schwellenwert-Konfigurationen, Zustandsmaschinen-Sperrlogik (State Machine Lockout) und akustischen Biofeedback-Mechanismen des **WCS Solo-Training-Dashboards** (`/solo`).

<p align="center">
<img src="../Attachments/screenshots/solo_portrait_adv.jpg" width="300">
</p>

---

## 1. Systemarchitektur & Hochfrequenz-Datenerfassung

Das Solo-Training-System arbeitet als hochfrequenter biomechanischer Feedback-Kreislauf für die West Coast Swing-Schritttechnikanalyse:

```text
 +--------------------------+           +--------------------------+
 |  Linker Fußsensor (ID 1) |           | Rechter Fußsensor (ID 2) |
 |  M5Stick S3 @ 100 Hz     |           | M5Stick S3 @ 100 Hz      |
 |  Auf Schnürung, Taste→Zeh|           | Auf Schnürung, Taste→Zeh |
 +------------+-------------+           +------------+-------------+
              |                                      |
              +-----------------+  +-----------------+
                                |  |  ESP-NOW (2 Samples / 20 ms)
                                v  v
 +------------------------+   +-+-----------------------------+
 | Beckensensor (opt.)    |-->|  Zentrale Master-Einheit      |
 | ID: 4 | M5Stick @ 100Hz|   |  M5Stick S3 Web-Server        |
 +------------------------+   +---------------+---------------+
                                              |
                                              | WebSocket-JSON-Push (`/ws`) @ 50 Hz, 100-Hz-Frames
                                              v
                             +--------------------------------+
                             | Web-Browser-Dashboard (`/solo`)|
                             | Transparentes WebRTC-Overlay   |
                             | Web Audio API Biofeedback      |
                             +--------------------------------+
```

* **Fußknoten (IDs 1 & 2):** M5Stick-S3-Einheiten mit 6-Achsen-IMUs (Inertial Measurement Units, BMI270 / MPU6886). Die Firmware tastet in einem festen **100-Hz-Takt (10 ms)** ab — der Ausgaberate des BMI270-Beschleunigungssensors, wie M5Unified ihn konfiguriert — und sendet 2 Samples pro ESP-NOW-Paket (Protokoll v2, `shared/wcs_protocol.h`). Der Master reicht jedes Sample an das Dashboard weiter (100-Hz-Frames, siehe Zentrale Master-Einheit) und prüft jedes Sample auf den Aufprall-Alarm.
  **Montage:** beide Füße gleich herum — auf die Schnürung geklemmt, Display nach oben, Taste Richtung Zehen (keine gespiegelte Seite). Die Firmware dreht die IMU-Achsen in ein Fuß-Koordinatensystem: `lG`/`rG` = Neigungsrate (+ = Zehen hoch), `lGr`/`rGr` = Rollrate, `lAy`/`rAy` = Beschleunigung Richtung Zehen, `lA`/`rA` = Beschleunigung aus dem Rist heraus. Weil der Rist schräg ist, steht ein ruhender Sensor um etwa 30–40° geneigt; `📐 ZERO` nimmt diese Neigung heraus (siehe §2B).
* **Beckenknoten (ID 4, optional):** Gleiche Hardware, am Kreuzbein auf einem Gürtel getragen. Überträgt 3-Achsen-Beschleunigung (`pA`, `pAy`, `pAx`) und Gier-Gyro (`pYaw`, `pG`) bei 100 Hz. Ermöglicht Hüftaktivierung, seitliche Stabilität, vertikales Hüpfen, Beckenneigung und Anchor Settle (in der Partner-Ansicht auch Hüft-Fuß-Kopplung und Hip Settle). Fehlt der Sensor, arbeitet das Dashboard normal ohne Beckenkarten.
* **Thoraxknoten (ID 5, optional):** Gleiche Hardware, hoch am oberen Rücken (C7–T1) getragen, identisch montiert und achsen-gemappt wie der Beckenknoten. Überträgt `tA`/`tAy`/`tAx`-Beschleunigung und `tYaw`/`tG`-Gyro bei 100 Hz. Ermöglicht die Oberkörper-Poise-Metriken (§7). **Provisorisch — noch nicht WCS-validiert.** Fehlt der Sensor, sind die Torso-Zeilen ausgeblendet.
* **Zentrale Master-Einheit:** Aggregiert ESP-NOW-Streams und liefert JSON-Datenpakete (`lG`, `lA`, `lAy`, `lGr`, `rG`, `rA`, `rAy`, `rGr`; optional `pA`, `pAy`, `pAx`, `pYaw`, `pG`, `pOk`) an den Browser: alle 20 ms einen Snapshot über den WebSocket `/ws`, jeweils mit Master-Zeitstempel (`ms`) und Zähler (`seq`). Jedes Sample bekommt den Zeitpunkt, zu dem es gemessen wurde (Sensoruhr auf die Master-Uhr umgerechnet), und alle Sensoren werden auf ein gemeinsames 10-ms-Raster gelegt: Jeder Snapshot enthält die **100-Hz-Frames** seit dem vorherigen (`f0` = Master-Zeit des ersten Frames, `f` = 20 Werte pro Frame). Ein Frame wird 40 ms nach seinem Zeitpunkt gebaut, damit verspätete Pakete noch hineinkommen; die Zähler `hdL`… (Frames, die den vorherigen Wert halten mussten) und `dpL`… (verworfene Samples) zeigen, wie oft das nicht klappt. Das Dashboard führt pro Frame einen Verarbeitungsschritt aus. Seine Konstanten wurden auf den früheren 50-Hz-Schritt (20 ms) abgestimmt und so umgerechnet, dass sie zeitlich gleich wirken (Fensterlängen in ms, IIR-Gewichte pro 20 ms, Sample-Differenzen über 20 ms). Der Endpunkt `/data` liefert die neuesten Werte auf Anfrage.
* **Web-Dashboard (`/solo`):** Clientseitiges JavaScript führt Zustandsmaschinen-Filterung, Richtungszuordnung, Neigungsintegration, Standphasen-Berechnungen und Web-Audio-API-Feedback aus. Quelle: `M5ControllerServer/web/solo.html`; der Code, den es mit der Partner-Seite teilt (Kamera, Vollbild, WebSocket-Stream, Frame-Timing), steht in `web/common.js` (`/common.js`). Der Build packt beide gzip-komprimiert in die Firmware, und der Master liefert sie komprimiert aus.

![Solo-Dashboard im ADV-Level mit allen vier Sensoren](/Attachments/screenshots/solo_dashboard_adv.jpg)

*ADV-Level, Querformat, Kamera aus: Im leeren Bereich oben links erscheint sonst das Kamerabild.*

---

## 2. Mathematische & Biomechanische Definitionen

### A. Kinematische Abrollphasen (Rocker-Modell)

Die Fußmechanik im West Coast Swing folgt einem biomechanischen 4-Phasen-Abrollmodell (*Rocker-Modell*) bei Vorwärts- und Rückwärts-Gewichtstransfers:

```text
Vorwärtsschritt (Fersenaufsatz / Ferse-Ballen-Zehe):
  [Erstkontakt]       -->  [Belastungsreaktion] -->  [Mittlere Standphase] -->  [Abstoß (Windlass)]
    (Fersenaufsatz)         (Exzentrische Kont.)     (Ganzer Fuß)                (Zehenantrieb)
      θ > 10°                  Plantarflexion         θ ≈ 0°                    -ω_pitch > 120°/s

Rückwärtsschritt (Zehenlandung / Zehe-Ballen-Ferse):
  [Zehenkontakt]      -->  [Absenkphase]       -->  [Volle Gewichtsübernahme (Anchor Settle)]
    (Ballen / Spitze)        (Exz. Sprunggelenk)    (Ferse berührt Boden & COM-Verlagerung)
      -20° ≤ θ ≤ 5°           θ → 0°                  θ ≈ -2° to 5°, aZ > 0.85g
```

**Die drei Rocker (Modell nach Perry & Burnfield):**

| Rocker | Standphase | Drehpunkt | Muskuläre Kontrolle |
| :--- | :--- | :--- | :--- |
| **Fersenrocker** (1.) | Erstkontakt → Belastungsreaktion | Ferse | Exzentr. M. tibialis anterior — senkt Fuß zum Boden |
| **Sprunggelenkrocker** (2.) | Belastungsreaktion → Mittlere Standphase | Sprunggelenk | Exzentr. Gastrocnemius/Soleus — kontrolliert Tibiavorlauf |
| **Vorfußrocker** (3.) | Terminale Standphase → Abstoß | Metatarsalköpfe | Windlass-Mechanismus + konzentrische Plantarflexoren |

Im WCS sind bei **Vorwärtsschritten** alle drei Rocker vorhanden: Fersenaufsatz → Tibiavorlauf → Vorfußabrollbewegung. Bei **Rückwärtsschritten** wirken nur Vorfuß- und Sprunggelenkrocker in umgekehrter Reihenfolge (Zehenerstkontakt → Fersenabsenken). Der θ-Winkel zum T-1-Zeitpunkt erfasst die Fußposition an den Übergängen zwischen den Rocker-Phasen; Jerk quantifiziert, wie abrupt jeder Übergang ausgeführt wird.

> **Weiterführende Literatur:** Perry, J. & Burnfield, J.M. (2010). *Gait Analysis: Normal and Pathological Function* (2. Aufl.). SLACK Inc. — die klinische Standardreferenz für alle hier verwendeten Gangphasen-Begriffe. Frei zugänglicher Überblick: [Wikipedia — Ganganalyse](https://de.wikipedia.org/wiki/Ganganalyse).

---

### B. Fußneigungswinkel ($\theta$) & Landeartikulation

> **Messtechnischer Hinweis:** θ misst die sagittale Neigung des *Fußsegments* relativ zur Schwerkraft (Fußneigungswinkel), nicht den anatomischen Sprunggelenk- (Talokruralgelenk-)Winkel. Der anatomische Sprunggelenkwinkel würde einen zweiten Sensor am Schienbein erfordern. Aussagen wie „Dorsalflexion" beziehen sich im Folgenden auf die Fußsegment-Interpretation.

1. **Komplementärfilter-Neigungswinkel ($\theta_{\text{raw}}$) (Complementary Filter):**
   Gyro und Beschleunigungsmesser werden mit α = 0,94 pro 20 ms (≈ 0,97 pro 10-ms-Frame) fusioniert. Der T-1-Schnappschuss (20 ms *vor* der Landung) schützt die θ-Schätzung vor Aufprallverzerrungen — höhere α-Werte wurden getestet, verursachten jedoch dθ-Kompression und Gyro-Spike-Artefakte. Beide Füße verwenden dieselbe Formel (gleiche Montage, keine gespiegelte Seite; `FootSensor` in `common.js`):

   $$\theta_{\text{accel}} = \text{atan2}(aY,\ aZ)$$

   $$\theta_{\text{raw}}(t) = \alpha \cdot \bigl(\theta_{\text{raw}}(t-\Delta t) + \omega_{\text{pitch}} \cdot \Delta t\bigr) + (1-\alpha) \cdot \theta_{\text{accel}}, \quad \alpha = 0.94$$

   $\omega_{\text{pitch}}$ ist die Neigungsrate `lG`/`rG`, positiv = Zehen hoch. Vor Dezember 2026 las das Dashboard für die Schnürungs-Montage die falsche Gyro-Achse und spiegelte den linken Fuß; beides ist behoben (Achsen-Mapping in der Firmware, siehe §1).

   **T-1-Schnappschuss für Schrittklassifikation:** Für einen Schritt zählt der Winkel 20 ms *vor der Landung* — nicht der Wert in dem Moment, in dem der Schritt gemeldet wird. Die Landeerkennung (§4) meldet eine Landung etwa 100 ms, nachdem sie passiert ist; die Schrittfenster beginnen dann zur Landezeit und werden aus einem kurzen Puffer der letzten Frames nachgefüllt.

2. **Nullpunkt-Tarierung ($\theta_{\text{calibrated}}$):**
   Auf der Schnürung sitzt der Sensor auf dem schrägen Rist, ein flacher Fuß zeigt daher etwa 30–40° (je nach Schuh). Der `📐 ZERO`-Button speichert den aktuellen Beschleunigungswinkel jedes Fußes als Offset:
   $$\theta = \theta_{\text{raw}} - \text{offset}$$
   Bis ZERO gedrückt wird, setzt die erste halbe Sekunde Stillstehen (|ω| < 12 °/s, |a| höchstens 0,06 g von 1 g entfernt) den Offset einmalig; davor gilt ein typischer Wert von −33°. Die Beschleunigungen werden außerdem um den Offset in ein Fuß-flach-System zurückgedreht ($aZ \approx \cos\theta$, $aY \approx \sin\theta$, also 1 g / 0 g bei flachem Fuß); die Stand-, Belastungs- und Push-Schwellen unten verwenden dieses System.

3. **Richtungsanzeige & Landungsqualitäts-Badge:**

   Die Solo-Seite zeigt das Richtungs-Badge nicht. Berechnet wird die Richtung weiter: Sie wählt das Abroll-Badge und die Delay-Grenzen aus und startet Anchor Settle; LOG zeichnet den Badge-Text auf. Die Partner-Seite zeigt die Richtung.

   **Typische Landewinkel:** Fersenschritte vorwärts landen bei etwa θ = +10° bis +25°, Rückwärtsschritte auf den Ballen bei etwa −25° bis −40°. Sehr flache Schritte landen zwischen −6° und +6°, wo θ nichts über die Richtung aussagt. Das Richtungs-Badge wird daher nur angezeigt, wenn θ eindeutige physikalische Evidenz liefert:

   | θ bei T-1 | Richtungs-Badge |
   | :---: | :--- |
   | θ ≥ +6° | ➡ FWD (blau) — zuverlässiger Fersenerstkontakt |
   | θ < −6° | ⬅ BWD (lila) — zuverlässiger Zehenerstkontakt |
   | −6° ≤ θ < +6° | — (grau) — mehrdeutig; Richtung nicht angezeigt |
   | Schritt begann mit einem Abdruck vom Ballen (`toeOff`, §4) | ➡ FWD (blau) bei jedem θ — ein Vorwärtsschritt auf den Ballen |

   **Vorwärts auf den Ballen:** Die Ferse hebt sich weit, der Fuß drückt ab, schwingt nach vorn und landet mit gesenkten Zehen auf dem Ballen. Nach θ allein wäre das ein Rückwärtsschritt. Die Landeerkennung markiert deshalb eine Landung nach einem Abdruck vom Ballen (`toeOff`), und beide Seiten werten sie als vorwärts. Das Strike-Badge folgt weiter θ (`TOE-FIRST ✓` / `TOE JAM ⚠`), das HEEL→BALL-Badge misst das Abrollen vom Ballen auf die Ferse (`TOE→HEEL ✓`).

   **Interne Richtungsklassifikation (Anchor-Settle-Auslöser):** Unabhängig von der Badge-Anzeige verwendet die interne `activeDir`-Logik eine engere mehrdeutige Zone: Nur `0° < θ < +10°` erfordert eine Neigungstrend-Prüfung. Für `θ ≤ 0°` (jede Plantarflexion / Zehenerstkontakt) wird `activeDir` direkt auf BACKWARD gesetzt, ohne Trendanalyse — außer nach einem Abdruck vom Ballen (`toeOff`): Dieser Schritt ist FORWARD, ohne Trendprüfung. Dies stellt sicher, dass Rückwärtsschritte, die bei θ = −2° bis −5° landen, das Anchor-Settle-Auswertungsfenster korrekt auslösen, obwohl das Richtungs-Badge weiterhin „—" anzeigt (da |θ| < 6°).

   **Landungsqualitäts-Badge — richtungsunabhängig, basierend auf θ-Zone + Jerk:**

   Das Strike-Badge bewertet *wie* der Fuß gelandet ist, unabhängig von der Richtung. Dies ist für Vorwärts- und Rückwärtsschritte gleichermaßen nützlich: `SOFT ✓` bei θ ≈ 0° zeigt einen kontrollierten Rückwärtsschritt an; `HARD IMPACT ⚠` bei θ ≈ 0° bedeutet, dass der Tänzer auf den Fuß gefallen ist.

   Jerk-Schwellenwerte:
   - **HART, Ferse zuerst** (θ ≥ +6°): J > 100 g/s (intern > 400)
   - **HART, Zehen zuerst oder flach** (θ < +6°): J > 140 g/s (intern > 560)
   - **MODERAT** (nur flach): 55 g/s < J ≤ 140 g/s (intern 220–560)
   - **WEICH** (nur flach): J ≤ 55 g/s (intern ≤ 220)

   Die Konstanten heißen `IMPACT_HARD_GS`, `IMPACT_HARD_TOE_GS` und `IMPACT_MODERATE_GS` (in `common.js`). Für Landungen auf Zehen oder flachem Fuß gilt eine höhere Grenze, weil sie auch normal getanzt höhere Werte erreichen als Fersenlandungen (erst landet der Ballen, dann fällt die Ferse). **Beide Grenzen sind vorläufig** — anhand eigener Aufnahmen kalibrieren.

   | θ-Zone | Jerk | Badge | Bedeutung |
   | :---: | :---: | :--- | :--- |
   | ≥ +6° (Ferse) | ≤ 100 g/s | `HEEL STRIKE ✓` (Grün) | Saubere Fersenlandung — korrekte Vorwärtstechnik |
   | ≥ +6° (Ferse) | > 100 g/s | `HEEL SLAM ⚠` (Rot) | Fersenkontakt, aber zu abrupt — mit Knie/Knöchel abfedern |
   | < −6° (Zehe) | ≤ 140 g/s | `TOE-FIRST ✓` (Grün) | Kontrollierter Zehenerstkontakt — korrekt für tiefe Rückwärtsschritte oder Ball-Steps |
   | < −6° (Zehe) | > 140 g/s | `TOE JAM ⚠` (Rot) | Zehenkontakt zu hart |
   | −6° bis +5° (mehrdeutig) | ≤ 55 g/s | `SOFT ✓` (Grün) | Kontrollierte Landung — gute Qualität unabhängig von der Richtung |
   | −6° bis +5° (mehrdeutig) | 55–140 g/s | `MODERATE` (Gelb) | Akzeptabel; Aufprall reduzieren |
   | −6° bis +5° (mehrdeutig) | > 140 g/s | `HARD IMPACT ⚠` (Rot) | Auf den Fuß gefallen — löst 500-Hz-Klick aus |

   * **BRUSH+HEEL-Neuklassifikation (200-ms-Fenster):** Wenn eine Landung in der mehrdeutigen Zone innerhalb von 200 ms von einem zweiten aZ > 1,05 g-Peak mit accelAngle > 8° am gleichen Fuß gefolgt wird, wird das Badge zu `BRUSH+HEEL` (grün) aufgewertet und das Richtungs-Badge zeigt ➡ FWD.
   * **Später harter Kontakt (700-ms-Fenster):** Auf einen weichen ersten Kontakt kann ein harter zweiter folgen — der Vorfuß klatscht nach der Ferse auf, oder die Ferse fällt nach den Zehen. Dieser Stoß kommt oft erst, nachdem der Schritt bestätigt ist. Übersteigt der Jerk des gelandeten Fußes innerhalb von 700 ms nach dem Kontakt die Hart-Grenze der θ-Zone des Schritts (Ferse 100 g/s, Zehen oder flach 140 g/s), wird das Badge zu `HEEL SLAM ⚠` / `TOE JAM ⚠` / `HARD IMPACT ⚠` (nach der θ-Zone des Schritts) hochgestuft, der Jerk-Wert zeigt den späten Stoß und der 500-Hz-Klick ertönt einmal.

---

### C. Terminale Standphase & Abdruck

WCS-Antrieb erfordert ein aktives Zehenabdrücken (*Windlass-Mechanismus*) vom Standbein am Ende der Standphase. Das Badge zeigt, ob sich der hintere Fuß überhaupt abdrückt, nicht wie stark.

> **Der Windlass-Mechanismus** (Hicks, 1954): Beim Zehenabdrücken dorsalflexieren die Zehen, wodurch die Plantarfaszie — die unter den Metatarsalköpfen verläuft — sich wie ein Seil auf einer Winde (engl. *windlass*) strafft. Das hebt das mediale Längsgewölbe an und verwandelt den Fuß von einer flexiblen Stoßdämpferstruktur in einen steifen Hebel für den Vorwärtsantrieb. Im WCS zeigt ein `↗ PUSH`-Badge, dass sich die Ferse hebt und der Fuß über den Vorfuß abrollt, also die Bewegung, die diesen Mechanismus spannt. Die Antriebskraft misst es nicht.
>
> **Referenz:** Hicks, J.H. (1954). The mechanics of the foot. *Journal of Anatomy*, 87(4), 345–357. Freier Überblick (englisch): [Wikipedia — Windlass mechanism of the foot](https://en.wikipedia.org/wiki/Windlass_mechanism_of_the_foot).

* **Erkennung — zwei komplementäre Signale:**
  * **Momentaner Spitzenwert:** $-\omega_{\text{pitch}} \ge 120^\circ/\text{s}$ UND $aY < -0.15g$ — erfasst kurze explosive Abstoßbewegungen.
  * **Energieintegral:** $\Phi_{\text{push}} = \int -\omega_{\text{pitch}}\ dt$ während $aY < -0.15g$, akkumuliert seit der letzten Landung, zurückgesetzt bei jedem Schrittauslöser — erfasst anhaltende Antriebe mit geringerer Amplitude, die der Spitzendetektor allein übersehen würde.

  $aY$ ist im Fuß-flach-System (§2B, + = Richtung Zehen). $aY < -0.15g$ heißt, der Fuß ist um etwa 9° oder mehr Zehen-nach-unten geneigt, die Ferse also angehoben: Das Gate zählt Rotation nur, solange die Ferse oben ist (Fersenheben und Abdruck), nicht bei flachem Fuß. Eines der beiden Signale genügt für `↗ PUSH`.

* **Rückmeldung (hält 400 ms):**

| Spitzenwert $-\omega_{\text{pitch}}$ | Integral $\Phi_{\text{push}}$ | Badge | Bedeutung |
| :---: | :---: | :---: | :--- |
| $\ge 120^\circ/\text{s}$ | oder $\ge 12°$ | `↗ PUSH` (Grün) | Abdruck erkannt |
| $< 120^\circ/\text{s}$ | und $< 12°$ | `— PUSH-OFF` (Grau) | Kein nennenswerter Abdruck erkannt |

> **Tempoabhängige Skalierung:** Der Spitzen-Schwellenwert (120 °/s bei Referenztempo) skaliert mit dem Schrittintervall: `scaleFactor = 500 / max(400, stepDurationMs)`. Bei langsamem Tempo (700 ms/Schritt, scaleFactor ≈ 0,71) fällt er auf ≈86 °/s; bei schnellem Tempo (400 ms/Schritt, scaleFactor = 1,25) steigt er auf 150 °/s. Der Integral-Schwellenwert (12°) ist eine Gesamtdrehung und hängt nicht vom Tempo ab.

> **Warum nur eine Stufe:** Frühere Versionen hatten über 160–200 °/s eine zweite Stufe, `POWER PUSH`. Die Drehgeschwindigkeit des Fußes folgt aber vor allem dem Schritttempo, nicht der Stärke des Abdrucks. Eine Schwelle darauf kann einen starken Abdruck nicht von einem normalen unterscheiden. Die Stufe kann mit einem besseren Signal zurückkommen.

> **Hinweis:** Die $-\omega_{\text{pitch}}$-Werte sind Fußsegment-Winkelgeschwindigkeiten, keine anatomischen Sprunggelenk-Winkelgeschwindigkeiten.

---

### D. Aufprall-Jerk ($J_{\text{impact}}$) & Stoßdämpfung

Der Aufprall-Jerk quantifiziert, wie schnell sich die Beschleunigung des Fußes beim Schrittaufsetzen ändert — ein Proxy dafür, wie abrupt die kinematische Kette belastet wird. Er nutzt den ganzen Beschleunigungsvektor und hängt deshalb nicht von der Neigung des Fußes ab:

$$J(t) = \frac{\lVert \vec a(t) - \vec a(t - 20\ \text{ms}) \rVert}{20\ \text{ms}} \quad [\text{g/s}]$$

$J_{\text{impact}}$ ist das größte $J$ von 50 ms vor der Landung bis zu ihrer Bestätigung 100 ms danach (ein Zehenkontakt mit anschließendem Absenken der Ferse zählt so als eine Landung). Bis Dezember 2026 war der Jerk nur die Änderung von $aZ$ im Moment des alten Auslösers.

> **Einheitenhinweis:** Dieses $J$ ist in $g/\text{s}$, nicht in $N/\text{s}$ oder $\text{BW/s}$ wie in der Bodenreaktionskraft-Literatur. Die folgenden Schwellenwerte sind geräte- und algorithmusspezifische Heuristiken, keine direkten Äquivalente zu GRF-Belastungsratenstudien.

* **Weiche Dämpfung ($\le 55\text{ g/s}$):** Gute Gelenkabsorption (`SOFT ✓`).
* **Moderater Aufprall ($55\text{ bis }140\text{ g/s}$):** Erhöhter, aber normaler Aufprall eines flachen Schritts (`MODERATE`).
* **Hartes Stampfen (Ferse zuerst $> 100\text{ g/s}$, Zehen zuerst oder flach $> 140\text{ g/s}$):** Übermäßiger Schock auf die Gelenke (`HEEL SLAM ⚠` / `TOE JAM ⚠` / `HARD IMPACT ⚠`); löst einen niederfrequenten 500-Hz-Aufprallklick aus. (Interne Skala: Badge-Grenzen bei 220, 400 und 560 Roheinheiten = 55, 100 und 140 g/s angezeigt nach ÷4-Skalierung.)

---

### E. Doppelstandphasen-Überlappung ($\Delta t_{\text{double-stance}}$) & Bodenkontakt-Verhältnis

West Coast Swing betont einen kontinuierlichen, gegrundeten „Abroll"-Gewichtstransfer anstelle von abruptem Hüpfen oder verfrühtem Abheben vom Boden. Bodenkontakt wird über einen **Hysterese-Algorithmus** erkannt: Ein Fuß wechselt auf „am Boden" (●) wenn $|aZ| > 0{,}65\ g$, und auf „abgehoben" (○) wenn $|aZ| <$ exitAZ **ODER** $|\omega_{\text{pitch}}| > 80\ °/\text{s}$ **ODER** $|\omega_{\text{roll}}| > 80\ °/\text{s}$, nach Ablauf einer Mindest-Kontaktzeit.

> **Signalhinweis:** Der $|aZ|$-Schwellenwert ist eine Sensor-Heuristik für die Bodenreaktionskraft — keine direkte Kraftmessung. Dynamische Fußrotationen können $aZ$ unabhängig vom tatsächlichen Bodenkontakt verschieben. Der Gyro-Exit-Guard (80 °/s) verhindert vorzeitiges ○ beim normalen Push-off-Abrollen, das typischerweise 60–75 °/s erreicht. Die Schwellenwerte sind empirisch kalibriert.

> **Implementierungsdetail — Hysterese-Parameter:**
> * **Eintritt:** $|aZ| > 0{,}65\ g$ → Fuß wird ● (gelandet); `landedAt`-Timer startet
> * **Austrittsschwelle (exitAZ):** $0{,}48\ g$ wenn Gegenfuß $|aZ| > 0{,}75\ g$ (trägt Last), sonst $0{,}45\ g$
> * **Mindest-Kontaktzeit (minGnd):** $\text{clamp}(t_{\text{step}} \times 0{,}40,\ 150\ \text{ms},\ 300\ \text{ms})$ — Austritts-Bedingung wird bis zum Ablauf dieser Zeit nach Landung gesperrt
> * **Maximale Kontaktzeit (Timed-Exit):** $\text{clamp}(t_{\text{step}} \times 0{,}75,\ 350\ \text{ms},\ 600\ \text{ms})$ — Fuß wird nach dieser Dauer unabhängig von $aZ$ zwangsweise ○
> * **Schrittintervall-Glättung (EMA):** $t_{\text{step}} = 0{,}45 \times t_{\text{step,prev}} + 0{,}55 \times t_{\text{step,aktuell}}$ — schnell konvergierende EMA (α = 0,55) verhindert, dass ein einzelnes Ausreißer-Intervall den DS%-Nenner verfälscht

$$\text{Standphasenverhältnis in Prozent} = \left( \frac{\Delta t_{\text{double-stance}}}{t_{\text{step}}} \right) \times 100$$

> **Stand-Balken (unter den Zahlen):** Der Balken kommt nicht aus der Hysterese oben. Er zeigt ein 2-s-Fenster, das vor 0,6 s endet: Cyan = nur der linke Fuß am Boden, Gelb = beide, Pink = nur der rechte Fuß. Ein Fuß gilt vom Abheben — dem Beginn seiner Schwungphase (`liftMs` der Landung aus `FootLandingDetector`) — bis zur Landung als in der Luft, sonst als am Boden. Eine Schwungphase ist erst bekannt, wenn ihre Landung bestätigt ist (~100 ms nach dem Kontakt), daher die 0,6 s Verzögerung (Schwungphasen dauern etwa 0,2–0,65 s). Flache Schritte und „Schwungphasen“ über 1 s haben keine Luftphase; ein Fuß ohne Daten zählt nie als am Boden; beide Füße in der Luft lassen den Rest des Balkens leer. Bei langsamen Schritten mit Pausen ist der Balken überwiegend gelb, weil jeder Fuß nur kurz in der Luft ist. Die ms-/%-Werte kommen weiterhin aus der Hysterese.

#### Warum Überlappung in der WCS-Mechanik wichtig ist:
* **Geerdetes Abrollen:** Im West Coast Swing ist der Gewichtstransfer graduell. Während ein Fuß den Boden verlässt, nimmt der andere das Gewicht auf und erzeugt eine natürliche bilaterale Überlappungsphase (Bodenkontakt-Eintritt bei $|aZ| > 0{,}65\ g$).
* **Elastische Ausdehnung & Timing:** Überlappung erzeugt die charakteristische „elastische" Dehnung und den reibungslosen Impulsübergang im WCS. Zu wenig Überlappung zeigt Hetzen oder Springen an, zu viel führt zu schwerfälligen Übergängen.
* **Hinweis zur Fachliteratur:** Die klassische Ganganalyse (Perry & Burnfield, 2010 — zitiert in §2A; Winter, D.A., 1990: *Biomechanics and Motor Control of Human Gait*, University of Waterloo Press) gibt die Standphase mit ~60 % und die Schwungphase mit ~40 % des Gangzyklus bei komfortabler Gehgeschwindigkeit an. Dies ist eine andere Messung — sie beschreibt, wie lange *ein* Fuß während eines Gangzyklus auf dem Boden bleibt. Die hiesige Metrik misst das *gleichzeitige bilaterale Kontaktverhältnis* innerhalb eines Schrittintervalls, was ein Subset der Einzel-Fuß-Standphase ist. Freier Überblick über Gangphasendefinitionen: [Wikipedia — Ganganalyse](https://de.wikipedia.org/wiki/Ganganalyse).

**Keine Bewertung:** Die Karte zeigt ms und % ohne Badge. Die früheren Bereiche (`HECTIC` < 15 %, `SLUGGISH` > 60–80 %) trennen gehetzte nicht von ruhigen Schritten: Beim Hetzen werden Überlappung und Schrittzeit zusammen kürzer, das Verhältnis bleibt in beiden Fällen bei etwa einem Drittel.

---

### F. Abroll-Symmetrie-Index (ASI)

Vergleicht die Winkelarbeit des linken und des rechten Fußes über einen **Doppelschritt** — von einem Aufsetzen bis zum nächsten Aufsetzen desselben Fußes, höchstens 2,6 s:
$$\text{ASI}_{\text{Doppelschritt}} = \frac{2 \cdot \left(\int|\omega_{\text{links}}|\ dt - \int|\omega_{\text{rechts}}|\ dt\right)}{\int|\omega_{\text{links}}|\ dt + \int|\omega_{\text{rechts}}|\ dt} \times 100$$

Ein Doppelschritt enthält genau einen Schwung jedes Fußes. Ein festes Zeitfenster enthielte oft zwei Schwünge des einen und einen des anderen Fußes und würde das als Asymmetrie melden.

Mit jedem Schritt endet ein neuer Doppelschritt. Angezeigt wird der Betrag des **Mittelwerts der letzten 8 Werte** (4 volle Doppelschritte). Beim Mitteln bleibt das Vorzeichen erhalten: Unterschiede, die zwischen den Seiten wechseln, heben sich auf, ein dauerhafter Unterschied bleibt. Der Wert erscheint ab 4 Werten; nach einer Pause von mehr als 3 s beginnt die Mittelung neu.

* **Grenzen:** ≤ 15 % (`SYMMETRIC`, grün), 16–35 % (`MINOR ASYM`, gelb), > 35 % (`ASYMMETRIC`, gelb). Das sind Startwerte, sie stammen nicht aus der Literatur.

### Rollen-Modus: Leader / Follower

Der **👤 LEADER / 💃 FOLLOWER**-Schalter (in localStorage gespeichert) passt Schwellenwert-Gruppen für drei Metriken an, um die biomechanischen Unterschiede zwischen Leader- und Follower-Rolle im WCS widerzuspiegeln.

**Warum unterschiedliche Schwellenwerte:**
- **Timing:** Follower reagieren auf die Führung — ihr Gewichtstransfer ist von Natur aus schneller. Das gleiche schnelle Timing, das beim Leader „zu früh" signalisiert, ist für den Follower korrekt und beabsichtigt.
- **Push-Off:** Follower-Abstoß ist strukturell kompakter (kürzere Hebellänge, weniger vorbereitende Standphasenverlängerung).
- **Asymmetrie:** Follower haben eine strukturelle Verbindungsseiten-Asymmetrie, die unabhängig vom Können besteht.

**Schwellenwert-Vergleich:**

| Metrik | Leader | Follower |
|---|---|---|
| DELAY RAMP vorwärts — DELAYED ✓ | 12–38 % | 6–30 % |
| DELAY RAMP rückwärts — DELAYED ✓ | 18–50 % | 10–40 % |
| ASI — SYMMETRISCH | ≤ 15 % | ≤ 25 % |
| ASI — GERINGE ASYM. | ≤ 35 % | ≤ 40 % |

**Kalibrierungsanzeige (nur Follower-Modus):**
Im Follower-Modus helfen zwei zusätzliche Rohwerte bei der Algorithmus-Validierung. Das Push-Off-Badge zeigt seinen Wert an, der Richtungswert steht nur in der LOG-Aufnahme:
- **Richtungs-Badge:** Zeigt den gemessenen Fußwinkel θ beim Aufprall (z. B. `⬅ BWD −4°`, `— +2°`). Ermöglicht die Validierung der ±6°-Zonengrenze für Follower-Rückwärtsschritte.
- **Push-Off-Badge:** Zeigt die Spitzen-Winkelgeschwindigkeit des abstoßenden Fußes (z. B. `↗ PUSH 148 °/s`). Die Erkennungsschwelle ist dieselbe wie im Leader-Modus.
Im Leader-Modus entfallen beide Werte.

**Status:** Die Grenzen für DELAY RAMP und ASI sind Startwerte. Die θ-Zonengrenzen für Rückwärtsschritte des Followers müssen noch mit eigenem Follower-Material geprüft werden.

---

### G. Gewichtstransfer-Gradient & Sprunggelenk-Stoßdämpfung

Beide Metriken werden aus einem Post-Aufprall-Überwachungsfenster berechnet, das unmittelbar nach jedem Schrittauslöser öffnet. Die Solo-Seite zeigt ihre Badges nicht an; LOG zeichnet die Texte auf.

**Gewichtstransfer-Gradient** (240-ms-Fenster):

$$\text{loadRise} = \mathop{\overline{aZ}}\nolimits_{[160-240\text{ ms}]} - \mathop{\overline{aZ}}\nolimits_{[0-80\text{ ms}]}$$

| loadRise | Badge | Biomechanische Bedeutung |
| :---: | :---: | :--- |
| $> 0.12\ g$ | `SMOOTH LOAD` (Grün) | Progressiver Gewichtstransfer — Körperschwerpunkt bewegt sich schrittweise über den Fuß |
| $-0.10\text{ bis }+0.12\ g$ | `INSTANT LOAD` (Gelb) | Gewicht sofort beim Aufprall übertragen — weniger Gelenkschutz |
| $< -0.10\ g$ | `EARLY UNLOAD` (Gelb) | Gewicht verlagert sich bereits vor Stabilisierung zum nächsten Fuß |

**Sprunggelenk-Stoßdämpfung + Abrollumkehr** (200-ms-Fenster von `gRoll`):

> **Messtechnischer Hinweis:** `gRoll` misst die Rotation des *Schuhsegments* um die Roll-Achse des Sensors, nicht direkt den Subtalargelenk-Eversionswinkel. `rollIntegral` ist ein Fußrotations-Proxy für Pronations-Stoßdämpfung; die Umkehrprüfung ist ein Proxy für den Pronation→Supination-Zyklus, der den Windlass-Mechanismus vorspannt. Beide dienen als Trainingsindikatoren, keine anatomischen Gelenkmessungen.

Fußroll-Integral über die ersten 100 ms:

$$\text{rollIntegral} = \left\lvert\int_{0}^{100\ \text{ms}} \omega_{\text{roll}}\ dt\right\rvert \quad [\text{Grad}]$$

Abrollumkehr-Prüfung — Vorzeichenwechsel zwischen früher Phase (erste 80 ms) und später Phase (letzte 80 ms des Fensters):

$$\text{rollReversal} = \lvert\overline\omega_{\text{früh}}\rvert > 8°/\text{s} \quad\text{UND}\quad \overline\omega_{\text{früh}} \cdot \overline\omega_{\text{spät}} < 0$$

| Bedingung | Badge | Biomechanische Interpretation |
| :---: | :---: | :--- |
| rollReversal = wahr | `RIGID LEVER` (Grün) | Abrollumkehr erkannt — Proxy für Pronation→Supination-Vorspannung (Windlass-Mechanismus) |
| rollIntegral $> 4°$ | `ANKLE FLEX` (Grün) | Fußrollimpuls erkannt — Proxy für stoßabsorbierende Pronation |
| rollIntegral $1°\text{–}4°$ | `MODERATE ROLL` (Gelb) | Etwas Fußmobilität, könnte erhöht werden |
| rollIntegral $< 1°$ | `STIFF ANKLE` (Gelb) | Minimales Abrollen — Aufprall wahrscheinlich in die kinetische Kette weitergeleitet |

---

### H. Tempo-normiertes Gewichtstransfer-Timing (Delay Ramp)

Die Verzögerungsrampe misst, wie schnell das Gewicht nach dem Fußkontakt übertragen wurde — ausgedrückt als Bruchteil des aktuellen Schrittintervalls. Die Metrik passt sich dadurch automatisch an das Musiktempo an.

**Berechnung:** Nach jedem Schrittauslöser wird ein 500-ms-Überwachungsfenster gestartet. Das Fenster gilt als abgeschlossen, wenn $|aZ - 1{,}0| < 0{,}15\ g$ UND $|\omega_{\text{pitch}}| < 40°/\text{s}$ für etwa 20 ms (3 aufeinanderfolgende 10-ms-Frames) erfüllt sind; andernfalls zählt die Rampe als 500 ms.

$$\text{ratio} = \frac{t_{\text{ramp}}}{t_{\text{step}}}$$

| Bedingung | Richtung | Badge | Bedeutung |
| :---: | :---: | :---: | :--- |
| ratio 0,12–0,38 | FORWARD | `DELAYED ✓` (Grün) | WCS-typisches Schweben — Gewicht kommt nach dem Fuß an |
| ratio < 0,12 | FORWARD | `QUICK` (Gelb) | Sofortige Gewichtsübernahme — mechanisch, kein musikalischer Atem |
| ratio > 0,38 | FORWARD | `LATE` (Gelb) | Gewicht kam nie vollständig an — übermäßiges Schweben (nur ADV) |
| ratio 0,18–0,50 | BACKWARD | `DELAYED ✓` (Grün) | WCS-typisches kontrolliertes Einsinken |
| ratio < 0,18 | BACKWARD | `QUICK` (Gelb) | Zu schnelle Gewichtsübernahme beim Rückwärtsschritt |
| ratio > 0,50 | BACKWARD | `LATE` (Gelb) | Übermäßiges Schweben beim Rückwärtsschritt (nur ADV) |

---

## 3. Vollständige Schwellenwert- & Badge-Referenz

**Farben:** Rot gibt es nur für harte Landungen (`HEEL SLAM ⚠`, `TOE JAM ⚠`, `HARD IMPACT ⚠`). Alle anderen Badges werden höchstens gelb; ein `⚠` im Text kennzeichnet die stärkere Stufe.

| Metrik / Parameter | Wert / Bereich | Visuelles Badge / Zustand | Audio-Biofeedback |
| :--- | :--- | :--- | :--- |
| **Fersenzone — kontrolliert** | $\theta \ge +6°$, Jerk $\le 100$ g/s | `HEEL STRIKE ✓` (Grün) | Kein |
| **Fersenzone — abrupt** | $\theta \ge +6°$, Jerk $> 100$ g/s | `HEEL SLAM ⚠` (Rot) | 500-Hz-Klick |
| **Zehenzone — kontrolliert** | $\theta < -6°$, Jerk $\le 140$ g/s | `TOE-FIRST ✓` (Grün) | Kein |
| **Zehenzone — abrupt** | $\theta < -6°$, Jerk $> 140$ g/s | `TOE JAM ⚠` (Rot) | 500-Hz-Klick |
| **Mehrdeutig — weich** | $-6° \le \theta < +6°$, Jerk $\le 55$ g/s | `SOFT ✓` (Grün) | Kein |
| **Mehrdeutig — moderat** | $-6° \le \theta < +6°$, Jerk $55\text{–}140$ g/s | `MODERATE` (Gelb) | Kein |
| **Mehrdeutig — hart** | $-6° \le \theta < +6°$, Jerk $> 140$ g/s | `HARD IMPACT ⚠` (Rot) | 500-Hz-Klick |
| **BRUSH+HEEL-Neuklassifikation** | mehrdeutig → zweites aZ $> 1{,}05\ g$ + accelAngle $> 8°$ innerhalb 200 ms | `BRUSH+HEEL` (Grün) → ➡ FWD | Kein |
| **Standbein-Abstoß** | $-\omega_{\text{pitch}} \ge 120^\circ/\text{s}$ (tempoabhängig) oder Drehung $\ge 12°$, solange $aY < -0.15g$ | `↗ PUSH` (Grün) — hält 400 ms | Kein |
| **Aufprall-Jerk ($J_{\text{impact}}$)** | Ferse $> 100\text{ g/s}$, Zehen oder flach $> 140\text{ g/s}$ | Karten-Rand blinkt | 500-Hz-Aufprallklick (80 ms) |
| **Gewichtstransfer — Progressiv** | loadRise $> 0.12\ g$ | `SMOOTH LOAD` (Grün) | Kein |
| **Gewichtstransfer — Sofort** | $-0.10 \le$ loadRise $\le 0.12$ | `INSTANT LOAD` (Gelb) | Kein |
| **Gewichtstransfer — Frühzeitig** | loadRise $< -0.10\ g$ | `EARLY UNLOAD` (Gelb) | Kein |
| **Verzögerungsrampe — VW verzögert** | ratio 0,12–0,38 (VW) | `DELAYED ✓` (Grün) | Kein |
| **Verzögerungsrampe — VW schnell** | ratio $< 0.12$ (VW) | `QUICK` (Gelb) | Kein |
| **Verzögerungsrampe — VW spät** | ratio $> 0.38$ (VW) | `LATE` (Gelb) — nur ADV | Kein |
| **Verzögerungsrampe — RW verzögert** | ratio 0,18–0,50 (RW) | `DELAYED ✓` (Grün) | Kein |
| **Verzögerungsrampe — RW schnell** | ratio $< 0.18$ (RW) | `QUICK` (Gelb) | Kein |
| **Verzögerungsrampe — RW spät** | ratio $> 0.50$ (RW) | `LATE` (Gelb) — nur ADV | Kein |
| **Rigid Lever** | Pronation $> 8°/\text{s}$ UND Vorzeichenumkehr in 200 ms | `RIGID LEVER` (Grün) | Kein |
| **Sprunggelenk-Stoßdämpfung** | rollIntegral $> 4°$ (keine Umkehr) | `ANKLE FLEX` (Grün) | Kein |
| **Sprunggelenk — moderat** | rollIntegral $1°\text{–}4°$ | `MODERATE ROLL` (Gelb) | Kein |
| **Sprunggelenk-Steifigkeit** | rollIntegral $< 1°$ | `STIFF ANKLE` (Gelb) | Kein |
| **Ball→Ferse — optimal** | $\theta_c < -2°$, back $\ge \max(3°, \lvert\theta_c\rvert/2)$ | `BALL→HEEL ✓` (Grün) | Kein |
| **Ball→Ferse — partiell** | back $\ge \max(1°, \lvert\theta_c\rvert/5)$ | `PARTIAL ROLL` (Gelb) | Kein |
| **Ball→Ferse — Ferse zuerst** | $\theta_{T-1} \ge 0°$ | `HEEL-FIRST` (Gelb) | Kein |
| **Ball→Ferse — nur Ballen** | keine der Zeilen darüber | `BALL ONLY ⚠` (Gelb) | Kein |
| **Ferse→Ball — optimal** | $\theta_{hi} > 2°$, drop $\ge \max(3°, \theta_{hi}/2)$ | `HEEL→BALL ✓` (Grün) | Kein |
| **Ferse→Ball — partiell** | $\theta_{hi} > 2°$, drop $\ge \max(1°, \theta_{hi}/5)$ | `PARTIAL ROLL` (Gelb) | Kein |
| **Ferse→Ball — blockiert** | $\theta_{hi} > 2°$, weniger drop | `HEEL STUCK ⚠` (Gelb) | Kein |
| **Zehe→Ferse — optimal (Ballensch.)** | $\theta_{lo} < -2°$, rise $\ge \max(3°, \lvert\theta_{lo}\rvert/2)$ | `TOE→HEEL ✓` (Grün) | Kein |
| **Zehe→Ferse — partiell (Ballensch.)** | $\theta_{lo} < -2°$, rise $\ge \max(1°, \lvert\theta_{lo}\rvert/5)$ | `PARTIAL ROLL` (Gelb) | Kein |
| **Ferse→Ball — Flachfuß** | keine der Zeilen darüber | `FLAT-FOOT` (Gelb) | Kein |
| **SDR — gut gedämpft** | SDR > 0,65 | `ABSORBING ✓` (Grün) — nur ADV + Pelvis | Kein |
| **SDR — partiell** | SDR 0,35–0,65 | `PARTIAL SDR` (Gelb) — nur ADV + Pelvis | Kein |
| **SDR — steif** | SDR < 0,35 | `STIFF` (Gelb) — nur ADV + Pelvis | Kein |
| **SETTLE — gesund** | 10–32 % des Schrittintervalls (mind. 40 ms; Obergrenze zwischen 120 und 180 ms) | `SETTLING ✓ Xms` (Grün) — nur ADV + Pelvis | Kein |
| **SETTLE — starr** | < 10 % des Schrittintervalls (mind. 40 ms) | `QUICK Xms` (Gelb) — nur ADV + Pelvis | Kein |
| **SETTLE — verzögert** | über der Obergrenze (Dip später im Suchfenster von 160–220 ms) | `SLOW Xms` (Gelb) — nur ADV + Pelvis | Kein |
| **GND-Score — gut** | ≥ 65 | Grounding-Kachel grün — nur ADV | Kein |
| **GND-Score — mittel** | ≥ 35 | Grounding-Kachel gelb — nur ADV | Kein |
| **GND-Score — schwach** | < 35 | Grounding-Kachel gelb — nur ADV | Kein |
| **Pro-Fuß-Sperrzeitfenster** | $180\text{–}320\text{ ms}$ (kadenzadaptiv) + Alternierungswächter | Unterdrückt Doppelauslösung | Kein |

---

### I. Ball-to-Heel Anker-Progression

Bei einem gut ausgeführten Rückwärts-Anker setzt der Fuß zunächst auf dem Ballen auf (θ negativ — Plantarflexion) und senkt sich dann zur Ferse, während das Körpergewicht einsinkt. Der Sensor quantifiziert diese Progression durch Tracking des Fußneigungswinkels θ während eines tempoadaptiven Fensters nach jedem Rückwärtsschritt.

**Fenster:** `anchorWindowMs = clamp(stepDurationMs × 1,05; 280 ms; 900 ms)` — tempoadaptiv, unabhängig vom Becken-Anchor-Settle (der ein tempoadaptives Fenster von 280–400 ms nach dem letzten Rückwärtsschritt verwendet).

**Berechnung:**

θ ist relativ zu `📐 ZERO` (0° = Fuß flach). Das Fenster beginnt mit der Landung. Der Kontaktwinkel $\theta_c$ ist der Wert mit den Zehen am weitesten unten aus T-1-Schnappschuss und erster Fensterhälfte; $\theta_{\text{spät}}$ ist der Mittelwert des letzten Viertels (mindestens 60 ms), wo der Fuß zur Ruhe kommt. Das Badge fragt, wie viel vom Kontaktwinkel die Ferse zurückgeholt hat:

$$\theta_c = \min\bigl(\theta_{T-1},\ \min \theta_{[0,\ \lfloor n/2 \rfloor]}\bigr) \qquad \theta_{\text{spät}} = \overline\theta_{[n-q,\ n]}, \quad q = \max(\lfloor n/4 \rfloor,\ 60\ \text{ms})$$

$$\text{back} = \theta_{\text{spät}} - \theta_c \quad \text{(positiv = die Ferse ist heruntergekommen)}$$

| Bedingung | Badge | Biomechanische Bedeutung |
| :---: | :---: | :--- |
| $\theta_{T-1} \ge 0°$ | `HEEL-FIRST` (Gelb) | Fuß kam flach oder Ferse-zuerst an — kein initialer Ballenkontakt |
| $\theta_c < -2°$ UND back $\ge \max(3°, \lvert\theta_c\rvert/2)$ | `BALL→HEEL ✓` (Grün) | Klassische WCS-Landung: Ballen zuerst, dann kam beim Absenken der Ferse mindestens die Hälfte des Winkels zurück — kontrollierte exzentrische Belastung |
| back $\ge \max(1°, \lvert\theta_c\rvert/5)$ | `PARTIAL ROLL` (Gelb) | Ballenkontakt vorhanden, die Ferse hat sich im Fenster nur teilweise gesenkt |
| Sonst | `BALL ONLY ⚠` (Gelb) | Der Fuß blieb auf dem Ballen, die Ferse kam kaum herunter; typisch bei Hetzen oder unvollständigem Gewichtstransfer |

**Mindestdaten:** Die Auswertung erfordert mindestens 120 ms an Samples im Fenster. Wenn ein neuer Schritt auslöst, bevor das Fenster schließt, wird `anchorThetaActive` zurückgesetzt und kein Badge ausgegeben.

---

### J. Ferse-zu-Ballen / Zehe-zu-Ferse Vorwärts-Progression

Die Vorwärtsschritt-Rollmetrik erkennt das sagittale Sprunggelenk-Artikulationsmuster nach jedem Vorwärtsschritt. Im WCS gibt es zwei gültige Muster — Fersenschritt (Dorsalflexion beim Kontakt, θ > 0°) und Ballenschritt (Plantarflexion beim Kontakt, θ < 0°) — und das Badge identifiziert, welches vorlag und ob das Abrollen vollständig war.

**Fenster:** `heelBallWindowMs = clamp(stepDurationMs, 280 ms, 900 ms)`, ab der Landung. (Bis Dezember 2026 lag die Obergrenze bei 500 ms. Langsame Fersenschritte bleiben etwa 500 ms bei +12° bis +28° und sind erst nach 600–900 ms wieder nahe 0°, deshalb zeigten sie alle `HEEL STUCK ⚠`.)

**Berechnung:** Der Kontaktwinkel ist der höchste ($\theta_{hi}$, Fersenschritt) bzw. niedrigste ($\theta_{lo}$, Ballenschritt) Wert der ersten Fensterhälfte; $\theta_{\text{spät}}$ ist der Mittelwert des letzten Viertels (mindestens 60 ms). Das Badge fragt, wie viel vom Kontaktwinkel am Fensterende weg ist:

$$\theta_{hi} = \max \theta_{[0,\ \lfloor n/2 \rfloor]} \qquad \theta_{lo} = \min \theta_{[0,\ \lfloor n/2 \rfloor]} \qquad \theta_{\text{spät}} = \overline\theta_{[n-q,\ n]}, \quad q = \max(\lfloor n/4 \rfloor,\ 60\ \text{ms})$$

$$\text{drop} = \theta_{hi} - \theta_{\text{spät}} \quad \text{(positiv = θ sank = Ferse rollt zum Ballen)}$$
$$\text{rise} = \theta_{\text{spät}} - \theta_{lo} \quad \text{(positiv = θ stieg = Ballen rollt zur Ferse)}$$

| Bedingung | Badge | Biomechanische Bedeutung |
| :---: | :---: | :--- |
| **Fersenschritt:** $\theta_{hi} > 2°$ UND drop $\ge \max(3°, \theta_{hi}/2)$ | `HEEL→BALL ✓` (Grün) | Ferse kontaktiert zuerst, Sprunggelenk rollt nach vorne ab — korrekter Fersenschritt-WCS-Gang |
| **Fersenschritt:** $\theta_{hi} > 2°$ UND drop $\ge \max(1°, \theta_{hi}/5)$ | `PARTIAL ROLL` (Gelb) | Etwas Vorwärtsrollen vorhanden, aber unvollständig |
| **Fersenschritt:** $\theta_{hi} > 2°$, weniger drop | `HEEL STUCK ⚠` (Gelb) | Ferse kontaktiert, aber Fuß blieb dorsalflektiert — blockiertes Sprunggelenk |
| **Ballenschritt:** $\theta_{lo} < -2°$ UND rise $\ge \max(3°, \lvert\theta_{lo}\rvert/2)$ | `TOE→HEEL ✓` (Grün) | Ballen/Zehe kontaktiert zuerst, Ferse senkt sich ab — korrekter Ballenschritt (Triple Step, Coaster, Tap) |
| **Ballenschritt:** $\theta_{lo} < -2°$ UND rise $\ge \max(1°, \lvert\theta_{lo}\rvert/5)$ | `PARTIAL ROLL` (Gelb) | Ballenkontakt vorhanden, aber Fersenabsenken unvollständig |
| Sonst | `FLAT-FOOT` (Gelb) | Kein eindeutiges Kontaktmuster — flache oder mehrdeutige Landung |

**Mindestdaten:** Mindestens 120 ms an Samples erforderlich. Ein neuer Schritt setzt `heelBallActive` zurück.

---

### K. Roll-Glattheit pro Schritt (rollSmoothBadge, nicht angezeigt)

> **Wird nicht angezeigt und zählt nicht im GND-Score.** Der Wert trennt einen kontrolliert abgesenkten nicht von einem aufgeklatschten Vorfuß: Das Fenster endet 350 ms nach dem Kontakt, nach einer weichen Ferse kann der Vorfuß aber später aufklatschen, und auch weiche Schritte auf den Ballen drehen den Fuß schnell. Das Klatschen meldet der späte harte Kontakt (§2B). Der Wert wird weiter berechnet, LOG schreibt seinen Text mit.

**Berechnung:** Die Metrik wird über ein 350-ms-Fenster der Standphase nach dem Fußkontakt ausgewertet:

$$\text{rollVar} = \frac{\sum_{i} (\Delta g_{\text{Pitch},i})^2}{n}$$

Dabei ist $\Delta g_{\text{Pitch},i}$ die Änderung der sagittalen Winkelgeschwindigkeit über 20 ms, genommen bei jedem Frame des Fensters (der 20-ms-Abstand erhält die Schwellen der ursprünglichen 50-Hz-Abstimmung) — hohe quadratische Varianz zeigt ruckartige, unkontrollierte Vorfuß-Absenkbewegungen an.

| Zustand | Bedingung | Farbe | Biomechanische Bedeutung |
| :---: | :---: | :---: | :--- |
| `CLEAN ROLL ✓` | rollVar < 130 | Grün | Gleichmäßige, kontrollierte Abrollbewegung — M. tibialis anterior aktiv |
| `MODERATE ROLL` | rollVar 130–300 | Gelb | Teilweise Kontrolle; Abrollbewegung könnte gleichmäßiger sein |
| `SLAPPING` | rollVar > 300 | Gelb | Unkontrolliertes Abkippen des Vorfußes (siehe unten) |
| `— ROLL` | Noch kein Schritt | Grau | Initialer Zustand |

#### Mechanismus des SLAPPING-Phänomens

SLAPPING entsteht **nicht** durch die Stärke des Fersenaufschlags selbst. Die Ursache liegt im fehlenden exzentrischen Bremsen durch den **M. tibialis anterior** nach dem Fersenkontakt:

1. Der Fersenkontakt erfolgt (θ > +8°) — dieser Moment ist normal
2. Der M. tibialis anterior bremst den Vorfuß nach dem Fersenkontakt nicht exzentrisch ab
3. Der Vorfuß kippt unkontrolliert auf den Boden → steile Spitze in der $g_{\text{Pitch}}$-Winkelgeschwindigkeit → hohe rollVar

**Richtungsabhängiges Muster:**

- **Count 1+2 (Fersenerstkontakt bei Vorwärtsschritten):** Typischerweise höhere rollVar → `SLAPPING`-Risiko erhöht, da der volle Fersenrocker durchlaufen wird
- **Count 3&4 (Ballenerstkontakt bei Rückwärtsschritten):** Typischerweise niedrigere rollVar → `CLEAN ROLL`, da der Fuß bereits in Plantarflexion landet

**Korrektur:** Bewusstes exzentrisches Abbremsen des Vorfußes nach dem Fersenkontakt — Ferse → Fußaußenkante → Ballen mit aktiver Sprunggelenksspannung. Statt den Vorfuß fallen zu lassen: aktive Dorsalflexionskontrolle des Sprunggelenks im Fersenrocker.

---

### L. Grounding-Kachel (nur ADV-Level)

Die Grounding-Kachel erscheint im Querformat neben dem Abroll-Dynamik-Graphen und ist ausschließlich im **ADV-Traininglevel** sichtbar. Sie aggregiert zwei Metriken der Stoßdämpfungs- und Impulsübertragungs-Qualität der kinematischen Kette: SDR und SETTLE. Beide erfordern den Beckensensor (ID 4).

![Grounding-Kachel: ABSORBING ✓, QUICK 50ms, 55 GND mit Fortschrittsbalken](/Attachments/screenshots/solo_grounding_card.jpg)

---

#### SDR-Badge (Shock Damping Ratio — Stoßdämpfungsverhältnis)

Misst, wie viel des Fußaufprall-Jerks durch die Beinkette absorbiert wird, bevor er das Becken erreicht.

**Berechnung:** In einem 100-ms-Fenster nach dem Fußkontakt werden Spitzen-Jerk-Werte am Fuß ($J_{\text{Fuß,peak}}$) und am Becken (Spitzenwert der sagittalen Beckenbeschleunigung, $J_{\text{Becken,peak}}$) verglichen:

$$\text{SDR} = 1 - \frac{J_{\text{Becken,peak}}}{J_{\text{Fuß,peak}}}$$

Ein SDR von 1,0 bedeutet vollständige Dämpfung (kein Jerk erreicht das Becken); SDR = 0 bedeutet ungefilterte Weiterleitung.

| Badge | Bedingung | Farbe | Biomechanische Bedeutung |
| :---: | :---: | :---: | :--- |
| `ABSORBING ✓` | SDR > 0,65 | Grün | Beinkette dämpft Aufprall gut — Knie/Sprunggelenk absorbieren effektiv |
| `PARTIAL SDR` | SDR 0,35–0,65 | Gelb | Partielle Dämpfung; Aufprall wird teilweise weitergeleitet |
| `STIFF` | SDR < 0,35 | Gelb | Stoß wird ungefiltert weitergeleitet — steife Beinkette |
| `— SDR` | Kein Pelvis-Sensor | Grau | Beckensensor nicht verbunden |

---

#### SETTLE-Badge (Impact-Absorptions-Latenz / Beinketten-Compliance)

Misst die Zeit vom Fußkontakt bis zum **ersten** Minimum der vertikalen Beckenbeschleunigung (`pAz`) — die frühe Stoßabsorptions-Reaktion der Beinkette (Loading-Response-Phase). Dies ist NICHT das vollständige WCS-Settle (das erst bei 60–90 % des Schrittintervalls nach vollständiger Gewichtsübertragung eintritt — erfasst durch den Anchor-Settle-Badge).

$$\text{SETTLE-Zeit} = t\left(\min(pA_z)\right) - t_{\text{Fußkontakt}} \quad [\text{ms}]$$

Ein gesundes Impact-Absorptions-Fenster von 10–32 % des aktuellen Schrittintervalls (mindestens 40 ms, Obergrenze zwischen 120 und 180 ms) zeigt an, dass Knie- und Hüftgelenk den Aufprall in der Loading-Response-Phase aktiv abfedern — nicht starr in die kinetische Kette weiterleiten. Das Suchfenster beträgt `clamp(t_Schritt × 0,35, 160 ms, 220 ms)` — begrenzt auf 220 ms, um sicherzustellen, dass nur Dip 1 (Impact-Absorption) erfasst wird, nicht Dip 2 (vollständiges WCS-Settle).

| Badge | Bedingung | Farbe | Biomechanische Bedeutung |
| :---: | :---: | :---: | :--- |
| `SETTLING ✓ Xms` | `pdLo`–`pdHi` (10–32 % des Schrittintervalls; `pdHi` zwischen 120 und 180 ms) | Grün | Gesunde Beinketten-Compliance — kontrolliertes Einsinken |
| `QUICK Xms` | < `pdLo` (< 10 % des Schrittintervalls, min. 40 ms) | Gelb | Starre Absorption, kein messbares Verzögerungsplateau |
| `SLOW Xms` | > `pdHi` (Dip später, innerhalb des Suchfensters) | Gelb | Sehr verzögerte Reaktion — träge Gelenkaktivierung |
| `— SETTLE` | (Noch) kein Pelvis-Sensor | Grau | Beckensensor nötig. Zeigt ein Schritt keinen Dip in `pAz`, behält das Badge seinen vorherigen Wert |

---

#### GND-Score (Grounding-Gesamtscore)

Ein gewichteter Composite-Score (0–100) aus beiden Grounding-Metriken:

$$\text{GND} = \text{SDR-Score} \times 0{,}60 + \text{SETTLE-Score} \times 0{,}40$$

Jede Komponente zählt 100 bei grünem Badge, 50 bei gelbem und 0 bei `STIFF`.

| GND-Score | Farbe | Bedeutung |
| :---: | :---: | :--- |
| ≥ 65 | Grün | Gute Gesamtdämpfung und Bodenkontakt-Qualität |
| ≥ 35 | Gelb | Verbesserungspotenzial in mindestens einer Teilmetrik |
| < 35 | Gelb | Deutliche Schwächen in der Stoßdämpfungskette |

Ein **Fortschrittsbalken** in der Grounding-Kachel visualisiert den GND-Score. Der Score wird laufend aus den aktuellen Badges berechnet; graue (noch nicht gemessene) Komponenten zählen nicht mit — ohne Beckensensor bleibt der Score leer.

---

## 4. Signalfilterung & Sperrzeitkonzept (Lockout)

Um falsche sekundäre Schrittauslöser durch Mikrotipps, Fußentlastungen oder Bodenschwingungen zu verhindern, arbeitet die DSP-Pipeline (Digital Signal Processing) mit einem **zweistufigen Erkennungs- & Sperrzeitkonzept**:

1. **Landeerkennung pro Fuß (`FootLandingDetector` in `common.js`, gemeinsam für Solo- und Partner-Ansicht):**
   Ein Schritt ist der Moment, in dem ein Fuß **landet**. Die Neigungsrate $\omega$ verläuft in *Keulen* — Abschnitten mit einem Vorzeichen jenseits von ±25 °/s. Eine Keule endet beim anderen Vorzeichen oder wenn $|\omega|$ länger als 150 ms unter 25 °/s bleibt: Die nächste Bewegung mit demselben Vorzeichen ist eine neue Keule.
   * **Schwung:** eine Keule mit mindestens 80 °/s Spitze, die den Fuß um mindestens 22° dreht und mit einem Abheben beginnt: Sie kehrt die vorige Keule um (Fersenheben → Schwung nach vorn, Kippen auf die Ferse → Schwung zurück) oder beginnt mit einem Stoß von mindestens 10 g/s (250 ms vor bis 100 ms nach ihrem Beginn). Eine Keule, die innerhalb von 300 ms nach einer Landung beginnt, ist das Nachrollen (z. B. Ferse auf flach), kein Schwung. **Grenze:** Die schnellen „&“-Schritte eines Triple Steps drehen den Fuß oft weniger oder folgen zu dicht auf die vorige Landung desselben Fußes; sie können fehlen oder verspätet erscheinen.
   * **Landekandidat:** das Ende eines Schwungs — ein Stoß von mindestens 8 g/s, sobald die Rate auf 40 % der Keulenspitze gefallen ist, oder die Drehung klingt aus (|ω| < 25 °/s) bzw. kehrt um.
   * **Flacher Schritt** (kaum Neigungsdrehung, z. B. Seitschritt): ein Stoß von mindestens 20 g/s, während |ω| 300 ms lang unter 60 °/s blieb.
   * **Bestätigung:** Ein Kandidat wird 100 ms später zur Landung, außer es beginnt in dieser Zeit eine schnelle Drehung (|ω| über max(100 °/s, Rate beim Kandidaten + 40 °/s); 40 °/s beim flachen Schritt). Diese Drehung heißt: Der Stoß war ein Abdruck in einen Schwung, keine Landung — beim flachen Schritt: der Stoß des Abhebens, gefolgt von der Drehung des Schwungs.
   * **Ausnahme — der zweite Kontakt eines zu harten Schritts:** Nach einem harten Kontakt (≥ 100 g/s beim Kandidaten; auf der Fersenseite, θ ≥ +6°, auch innerhalb der 100 ms) oder nach einem klaren Fersenkontakt (θ ≥ +15° am Ende eines Schwungs nach vorn, unabhängig vom Stoß) ist eine schnelle Drehung zurück Richtung flach der aufklatschende Vorfuß oder die fallende Ferse, kein Abdruck. Die Landung bleibt. Ein Abdruck dreht in dieselbe Richtung, sein Stoß beim Kandidaten liegt aber bei höchstens etwa 60 g/s.
   * Wird ein Kandidat verworfen, weil sein Schwung in dieselbe Richtung wieder schneller wird, bleibt der Schwung offen und kann die echte Landung noch liefern. Ein Schwung liefert keine Landung mehr, wenn er vor über 1 s begann.
   * **Abdruck vom Ballen:** Ein Fersenheben, das bei θ ≤ −40° umkehrt, ist keine Landung, sondern der Abdruck vor einem Schritt. Die nächste Keule entscheidet:
     * **Schnell** (≥ 175 °/s innerhalb von 200 ms; gemessen 195–558 °/s, erreicht nach höchstens 160 ms): Der Fuß schwingt in der Luft. Die Landung ist das Ende dieses Schwungs — oder, wenn sich der Fuß innerhalb von 250 ms wieder schneller als 40 °/s dreht (er senkt die Zehen), das Ende dieser Bewegung: ein **Vorwärtsschritt auf den Ballen**. Ein Stoß von mindestens 50 g/s in den 250 ms gilt als der Kontakt. Endet der Schwung mit gehobenen Zehen (θ ≥ +6°) und senkt der Fuß danach ohne harten Kontakt schnell die Zehen (die Bestätigung scheitert), landet ebenfalls diese Bewegung. Diese Landungen tragen `toeOff` (§2B: als vorwärts angezeigt).
     * **Langsam** (unter 175 °/s; gemessen höchstens 160 °/s beim Gehen): Der Fuß war nie in der Luft. Er landete bei der Umkehr auf dem Ballen — ein weit nach hinten reichender Rückwärtsschritt — und die Ferse senkt sich. Die Landung ist der stärkste Stoß seit der Umkehr, gemeldet 200 ms nach Beginn der Keule.
   * **Auf den Ballen abgesenkt:** Wurde der Fuß am Ende eines Fersenhebens auf den Boden abgesenkt — die Gesamtbeschleunigung fiel zwischen 160 und 20 ms vor dem Kandidaten unter 0,92 g —, ist das Ende des Fersenhebens eine Landung auf dem Ballen, auch bei θ ≤ −40° (kein Abdruck). Beim Abdruck vom Boden bleibt die Beschleunigung bei etwa 1 g oder darüber; beim Absenken auf den Boden fällt sie deutlich darunter. Die Landung ist der Moment, in dem die Abwärtsdrehung stoppt (höchstens 250 ms nach dem Kandidaten). Das schnelle Absenken der Ferse danach — beim Tanzen bis etwa 220 °/s — verwirft sie nicht, sobald ein Stoß von mindestens 20 g/s kam; ohne diesen Stoß entscheidet die Abdruck-Regel oben. Zeigt der Fuß beim Stopp der Drehung um 55° oder mehr nach unten, ist es immer ein Abdruck: Auch manche Abdrücke vor einem Vorwärtsschritt fallen unter 0,92 g.

   Die Landung wird mit ihrer eigenen Zeit gemeldet, mit θ 20 ms davor, dem θ-Trend davor und dem Jerk (§2D). Alle Schrittfenster (Grounding, Roll, Settle, Delay-Rampe, Ferse→Ballen, …) beginnen zur Landezeit und werden aus einem 160-ms-Puffer der letzten Frames nachgefüllt. Melden beide Füße im selben Frame eine Landung, wird die frühere zuerst verarbeitet und die andere im nächsten Frame.

   > **Preis:** Die Rückmeldung zu einem Schritt kommt etwa 100 ms nach der Landung; nach einer Umkehr bei θ ≤ −40° bis zu 250 ms danach.

2. **Pro-Fuß Kadenz-Adaptives Sperrzeitfenster & Alternierungswächter:**
   * **Sperrzeitkonzept:** Das System verwaltet unabhängige Letztschritt-Zeitstempel für jedes Bein (`lastStepTimeLeft` und `lastStepTimeRight`). Wenn eine Landung gemeldet wird, prüft die Zustandsmaschine, ob die seit dem letzten Schritt *an diesem spezifischen Bein* verstrichene Zeit kleiner als das dynamische Sperrzeitfenster ist. Alle diese Zeiten sind Landezeiten, nicht die Zeitpunkte, zu denen die Landungen gemeldet wurden.
   * **Kadenz-Adaptives Fenster:** $t_{\text{lockout}} = \text{clamp}(t_{\text{step}} \times 0.55,\ 180\text{ ms},\ 320\text{ ms})$. Bei 120 BPM → 275 ms; bei 160 BPM → 206 ms; bei 200 BPM → 180 ms (Untergrenze).
   * **Alternierungswächter:** Schritte müssen alternieren (`Links → Rechts → Links`). Gleicher Fuß zweimal ohne Gegenfuß-Kontakt dazwischen wird als Artefakt verworfen. Das gilt nur, solange **beide** Füße Daten senden: Fehlt ein Fuß, wäre jede Landung des anderen „gleicher Fuß zweimal“, und die Badges blieben nach dem ersten Schritt stehen. Nach einer Pause von mindestens 1,5 s seit dem letzten Schritt darf derselbe Fuß wieder treten: Der andere Fuß hat dann nur das Gewicht verlagert, ohne erkennbaren Schritt (z. B. eine Gewichtsverlagerung im Stehen oder ein Tap ohne Gewicht, dem ein Schritt mit demselben Fuß folgt). Innerhalb der Pause zählt auch ein klarer Kontakt desselben Fußes: ein Aufprall mit mindestens 15° geneigtem Fuß, frühestens 600 ms nach dem letzten Schritt. Dann war der Schritt des anderen Fußes dazwischen echt, aber zu klein für die Erkennung (z. B. das „&“ eines Triple Steps); Nachschwing-Stöße kommen dagegen bei flachem Fuß. Die Partner-Ansicht hat diese zweite Ausnahme noch nicht. Die Seite zählt dann jede Landung des noch verbundenen Fußes und zeigt unten `⚠ NO DATA: LEFT FOOT — steps from one foot only` (bzw. `RIGHT`), sobald ein Fuß 1 s lang nichts gesendet hat.
   * **Globaler Cross-Fuß-Lockout (130 ms):** Jeder Schrittauslöser — unabhängig vom Fuß — wird verworfen, wenn er innerhalb von 130 ms nach dem letzten bestätigten Schritt eintrifft. Dieser übergreifende Lockout fängt eine falsche Landung am anderen Fuß kurz nach einem echten Schritt ab (z. B. den Stoß der echten Landung, den der Standfuß mitbekommt): Das per-Fuß-Sperrzeitfenster des Gegenfußes ist veraltet und würde ihn nicht blockieren. `lastStepTimestamp` wird bei jedem bestätigten Schritt aktualisiert und gilt für beide Füße.

---

## 5. UI-Architektur & Kamera-HUD-Overlay

Das Solo-Training-Dashboard ist für die mobile Browser-Nutzung optimiert (Tablets/Smartphones auf einem Stativ, dem Tänzer zugewandt):

* **Transparentes WebRTC-Kamera-HUD:** Das HTML-Videoelement ist im Hintergrund fixiert (`z-index: -1`). Dashboard-Kacheln haben einen **15-%-Hintergrund** (`rgba(20, 20, 30, 0.15)`), sodass der Tänzer seine Körperausrichtung direkt hinter den Live-Telemetriekurven sieht. Kachel-Titel und Zeilen-Beschriftungen (z. B. `Hip Activation`) haben einen eigenen halbdurchsichtigen dunklen Hintergrund (`rgba(13, 17, 23, 0.5)`) und bleiben so auch vor hellen Kamerabildern lesbar; um sie herum bleibt das Kamerabild sichtbar.
* **Stabile Kachelhöhen:** Badges haben eine feste Zeilenhöhe, damit ein farbiges Emoji (z. B. `HEEL SLAM ⚠` auf Android) ein Badge — und damit seine Kachel — nicht höher macht. Im Querformat wird eine Kachel, deren Inhalt nicht hineinpasst, verkleinert (höchstens auf 60 %), statt die Nachbarkacheln zu überlappen.
* **Responsives Hoch- & Querformat-Split:**
  * **Hochformat:** Vertikales Layout für die Stativ-Ansicht.
  * **Querformat:** 2-Spalten-Ansicht ohne vertikales Scrollen: links Kamera (oben) und Live-Neigungsgraph (unten) — in ADV mit der Grounding-Kachel neben dem Graphen —, rechts die Metrikkacheln im 2×2-Raster. In ADV mit aktivem Becken- oder Torso-Sensor wechselt die rechte Seite auf drei Reihen: Becken-&-Torso-Kachel links über zwei Reihen, Doppelstand und Symmetrie rechts übereinander, Last Step über die volle Breite unten.
* **Steuerungs-Header:**
  * `📷 CAM`: Aktiviert den WebRTC-Benutzermedien-Videostream.
  * `🔄 FLIP`: Wechselt zwischen Front- (`user`) und Rückkamera (`environment`).
  * `⛶ FULL`: Aktiviert die native Vollbild-API.
  * `📐 ZERO`: Kalibriert mit einem Druck die Neutralwinkel aller Sensoren neu — Fußneigung beider Füße, Beckenneigung und Torso-Haltung.
  * `🔊 Audio`: Schaltet synthetische Web-Audio-API-Biofeedback-Töne EIN/AUS.

> 📸 **[Screenshot: Solo-Dashboard mit aktivem Kamera-HUD — halbtransparente Datenkarten überlagern die Live-Körperansicht im Querformat]**

---

## 6. Becken-Metriken (Solo-Dashboard)

Wenn der Beckensensor (ID 4) verbunden ist, zeigt das Solo-Dashboard in der Becken-&-Torso-Kachel die Becken-Badge-Zeilen: Hip Activation ab BEG; Lateral Stability, Vertical Bounce und Pelvic Tilt ab INT; Anchor Settle in ADV. Der Sensor sitzt auf einem Gürtel am Kreuzbein und überträgt 3-Achsen-Beschleunigung (`pAx`, `pAy`, `pAz`) sowie Gier-Gyro (`pYaw`) mit 100 Hz.

### gYaw-Kurve im Live-Abroll-Dynamik-Graphen

Eine **gestrichelte gelbe Linie** im Live-Abroll-Dynamik-Graphen zeigt die gemessene Hüftgier-Rate (`pYaw` des Beckensensors), auf den gleichen Anzeigebereich wie die Fußneigungskurven skaliert. Die Kurve ist sichtbar, sobald der Beckensensor verbunden ist, und gibt in Echtzeit Aufschluss darüber, wie das Hüftrotations-Timing mit den Fußabroll-Ereignissen zusammenfällt.

![Abroll-Dynamik-Graph: linker Fuß Cyan, rechter Fuß Magenta, Hüftgierrate gestrichelt gelb](/Attachments/screenshots/solo_rolloff_graph.jpg)

### Hip Activation (Hüftaktivierung)

Misst, wie weit sich das Becken während eines Doppelschritts um die Vertikalachse dreht (derselbe Doppelschritt wie beim [Symmetrie-Index](#f-abroll-symmetrie-index-asi)).

**Signalverarbeitung:**
- Gierwinkel über den Doppelschritt: laufende Summe von `pYaw` × 0,01 s
- Drift entfernt: Die Gerade vom ersten zum letzten Wert wird abgezogen (Gyro-Offset, Drehung mit der Figur)
- Drehung des Doppelschritts = höchster − niedrigster Winkel, in Grad
- Anzeige: Mittelwert der letzten 8 Werte (4 volle Doppelschritte). Fehlen mehr als 5 % der Beckendaten, wird der Doppelschritt ausgelassen.

| Zustand | Schwellenwert | Farbe |
| :--- | :--- | :--- |
| ACTIVE | ≥ 4° | Grün |
| STIFF HIPS | < 4° | Gelb |
| — HIP | noch kein Doppelschritt oder 3 s kein Schritt | Grau |

Die Grenze hängt nicht vom Tempo ab: Ein Winkel pro Doppelschritt bleibt gleich, wenn dieselbe Bewegung schneller ausgeführt wird, eine Drehgeschwindigkeit nicht. Beim normalen Gehen dreht sich das Becken etwa 4° zu jeder Seite, insgesamt 8°; 4° insgesamt sind die Hälfte davon. Die Grenze ist ein Startwert.

### Lateral Stability (Seitliche Stabilität)

Überwacht die seitliche Schwingung des Beckens (mediolateral).

- Puffer: `aXPHistory` — die letzte 1 s der lateralen Beschleunigung `pAx`
- Metrik: `aXVar = variance(aXPHistory)`

| Zustand | Bedingung | Farbe |
| :--- | :--- | :--- |
| STABLE | `aXVar < 0,004` | Grün |
| SLIGHT SWAY | `aXVar < 0,015` | Gelb |
| LATERAL SWAY | `aXVar ≥ 0,015` | Gelb |

### Vertical Bounce (Vertikales Hüpfen)

Erkennt übermäßige vertikale Schwingung des Beckens — ein Zeichen für springende oder fersenbelastete Bewegung statt der geerdeten, ebenen Haltung im WCS.

- Puffer: `aZPDynHistory` — die letzte 1 s von `(pAz − 1,0)` (Schwerkraft abgezogen)
- Metrik: `aZVar = variance(aZPDynHistory)`

| Zustand | Bedingung | Farbe |
| :--- | :--- | :--- |
| GROUNDED | `aZVar < 0,006` | Grün |
| SLIGHT BOUNCE | `aZVar < 0,030` | Gelb |
| BOUNCY | `aZVar ≥ 0,030` | Gelb |

### Pelvic Tilt (Beckenneigung)

Erkennt Anterior Tilt (Hohlkreuz / Lordose) als kontinuierliche Haltungsmetrik. Der sagittale Neigungswinkel wird aus den Beckenbeschleunigungsachsen `pAy` (sagittal) und `pA` (vertikal) abgeleitet — dasselbe Prinzip wie beim Fußneigungswinkel:

$$\theta_{\text{Becken}} = \arctan2(aY_P,\  aZ_P) \cdot \frac{180°}{\pi} - \theta_{\text{Offset}}$$

Der Offset wird beim Drücken von `📐 ZERO` erfasst (Tänzer steht in neutraler Tanzposition). Der Rohwinkel wird IIR-geglättet (α = 0,08, τ ≈ 250 ms) um Schritterschütterungen zu unterdrücken.

| Zustand | Bedingung | Farbe | Biomechanische Bedeutung |
| :--- | :--- | :--- | :--- |
| ALIGNED | $\lvert\theta_{\text{Becken}}\rvert \le 6°$ | Grün | Neutrales Becken — Lendenwirbelsäule geschützt, Core aktiv |
| SLIGHT ARCH | $6° < \theta_{\text{Becken}} \le 12°$ | Gelb | Leichter Anterior Tilt — Verbindung noch funktional, aber Core-Spannung reduziert |
| LORDOSIS ⚠ | $\theta_{\text{Becken}} > 12°$ | Gelb | Deutliche Überstreckung — Partnerverbindung gestört, Verletzungsrisiko |
| TUCKED | $\theta_{\text{Becken}} < -6°$ | Gelb | Übermäßiger Posterior Tilt — Überkorrektur reduziert Hüftbeweglichkeit und Schwung |

**Kalibrierung:** `📐 ZERO` muss in neutraler Tanzposition gedrückt werden (aufrecht, Gewicht ausgeglichen). Der Becken-Offset wird gleichzeitig mit den Fuß-Offsets genullt.

### Anchor Settle (Anker-Einschwingen)

Bewertet die Qualität des Abbremsens und Einschwingens des Beckens nach jedem Anker-Rückwärtsschritt — der entscheidende Moment, in dem WCS-Dehnung in geerdet kontrollierten Gewichtstransfer umgewandelt wird.

**Auslöser:** Jeder bestätigte BACKWARD-Schritt (unabhängig vom Pelvis-Sensor-Status) öffnet ein frisches Auswertungsfenster. Das Fenster bleibt offen, solange AMBIGUOUS-Schritte innerhalb von 2 Sekunden folgen und bwd < 2. Der Timer feuert nach einem tempoadaptiven Fenster nach dem letzten relevanten Rückwärtsschritt:

$$t_{\text{eval}} = t_{\text{letzter BACKWARD-Schritt}} + t_{\text{Settle-Fenster}}$$

$$t_{\text{Settle-Fenster}} = \text{clamp}(\text{stepDurationMs} \times 0{,}55,\ 280\ \text{ms},\ 400\ \text{ms})$$

Typische Werte: 367 ms bei 90 BPM · 400 ms bei 80 BPM · 400 ms bei 75 BPM (begrenzt). Das Fenster schließt früher, wenn der erste Vorwärtsschritt erkannt wird (erzwingt sofortige Auswertung). Der Score bleibt 3 Sekunden sichtbar.

**Hintergrund des kürzeren Fensters:** Bei typischen WCS-Tempos (80–100 BPM) reichte das alte 700-ms-Fenster in den nächsten Beat hinein und erfasste die Übergangsbewegung der nächsten Figur statt des Anchor-Einschwingvorgangs. Das tempoadaptive Fenster schließt vor Count 1 der Folgephrase.

**Mindestdaten:** mindestens 60 ms an Becken-Samples (6 Frames). Der Beckensensor liefert 100 Frames/s, ein 280–400-ms-Fenster enthält also normalerweise 28–40 Frames; die Untergrenze greift nur nach einem Sensor-Aussetzer.

Gesammelte Signale: sagittale Beckenbeschleunigung (`aSagP`), Hüftgier-Rate (`gYawP`) und laterale Beckenbeschleunigung (`aLatP`) für Hip Settle (nicht angezeigt).

**Score-Zusammensetzung (skaliert 0–100):**

$$\text{score} = \text{decelScore} \times 0{,}35 + \text{yawDampScore} \times 0{,}35 + \text{stabilScore} \times 0{,}30$$

| Komponente | Formel | Bedeutung |
| :--- | :--- | :--- |
| **decelScore** | `clamp((earlyRMS / (lateRMS + 0,01) − 1,0) / 1,5, 0, 1)` | Sagittales Abbremsen: Frühphasen-RMS höher als Spätphase |
| **yawDampScore** | `clamp((earlyYawRMS / (lateYawRMS + 0,5) − 1,0) / 1,5, 0, 1)` | Gier-Dämpfung: Hüftrotation stoppt nach Landung |
| **stabilScore** | `max(0, 1 − lateYawVariance / 400)` | Spät-Phasen-Stabilität: geringe Gier-Varianz in zweiter Fensterhälfte |

| Zustand | Bedingung | Farbe |
| :--- | :--- | :--- |
| ANCHORED | score ≥ 50 | Grün |
| SETTLING | score 30–49 | Gelb |
| UNSTABLE | score < 30 | Gelb |

![Beckenkarte mit ANCHORED (81) nach einem Rückwärts-Ankerschritt](/Attachments/screenshots/solo_pelvis_anchored.jpg)

### Hip Settle (Hüft-Einschwingen, auf der Solo-Seite nicht angezeigt)

> Die Solo-Seite blendet diese Zeile aus: Das Fenster endet spätestens 400 ms nach dem Schritt, ein Hüftschwung im Anker kann seinen Höchstwert aber erst etwa eine Sekunde danach haben. Ein großer Schwung kann daher wie ein ruhiges Einschwingen aussehen. Das Partner-Dashboard zeigt sie weiterhin.

Wird am Ende des Anchor-Settle-Fensters ausgewertet. Verwendet laterale Beckenbeschleunigung (`pAx`) aus der ersten Fensterhälfte, um die charakteristische seitliche Gewichtsverlagerung eines gelungenen Ankers zu erkennen.

- `earlyLatPeak` = maximaler Betrag von `pAx` in der ersten Fensterhälfte
- `lateLatVar` = Varianz von `pAx` in der zweiten Fensterhälfte

| Zustand | Bedingung | Farbe |
| :--- | :--- | :--- |
| OVERSWING ⚠ | `earlyLatPeak > 0,30 g` | Gelb |
| HIP SETTLE ✓ | `earlyLatPeak > 0,10 g` UND `lateLatVar < 0,015` | Grün |
| SLIGHT SETTLE | `earlyLatPeak > 0,05 g` | Gelb |
| NO HIP SETTLE | `earlyLatPeak ≤ 0,05 g` | Gelb |

Die Zeilen werden von oben nach unten geprüft; die erste zutreffende gilt. Ein Impuls über 0,30 g ist OVERSWING, auch wenn die Haltung danach ruhig ist, denn das Einschwingen soll subtil sein. Das Partner-Dashboard nutzt dieselbe Reihenfolge.

---

## 7. Torso- / Poise-Metriken (Solo-Dashboard)

> **⚠ Provisorisch.** Der Thorax-Sensor (ID 5) und sämtliche Schwellenwerte unten sind neu und **noch nicht WCS-validiert**. Alle Zahlen sind Kalibrier-Startwerte, die an eigenen Aufnahmen (CSV-Log plus Video) justiert werden. Nur das qualitative Verhalten steht fest; die genauen Bänder verschieben sich noch.

Ist der Thorax-Sensor online, erscheinen vier Zeilen in der oberen linken Karte (geteilt mit den Becken-Zeilen; die Karte erscheint, sobald Becken **oder** Thorax online ist). Getragen hoch am oberen Rücken (C7–T1), montiert wie der Beckenknoten, überträgt vertikal `tA`, sagittal `tAy`, lateral `tAx` (Beschleunigung) sowie `tYaw`/`tG` (Gyro) bei 100 Hz.

**Designprinzip — nur driftfrei.** Poise nutzt **schwerkraftreferenziertes Pitch/Roll** (aus dem Beschleunigungssensor) und **Beschleunigungs-Varianz**; bewusst **kein integriertes Yaw** (das ohne Magnetometer driftet). Torso-Becken-Rotationsseparation / Counter-Body-Movement ist daher hier *nicht* implementiert — siehe §7.5.

### Poise (sagittale Brustneigung)

- Genullt bei `📐 ZERO`, gedrückt in der **natürlichen Tanz-Bereitschaftshaltung** (ein ZERO tariert Füße, Becken & Thorax): `thoraxPitchOffset = atan2(tAy, tA)·180/π`.
- Pro Frame: `raw = atan2(tAy, tA)·180/π − thoraxPitchOffset`; IIR `s = s·0,92 + raw·0,08` pro 20 ms (τ ≈ 0,24 s; pro 10-ms-Frame mit dem gleichwertigen Gewicht angewandt).

| Zustand | Bedingung (° von deiner Neutrallage) | Farbe |
| :--- | :--- | :--- |
| `UPRIGHT ✓` | `|s| ≤ 7` | Grün |
| `SLIGHT LEAN` | `+7 < s ≤ +13` | Gelb |
| `SLOUCHING ⚠` | `s > +13` | Gelb |
| `LEANING BACK` | `−13 ≤ s < −7` | Gelb |
| `LEANING BACK ⚠` | `s < −13` | Gelb |

> **Symmetrisch — und warum die ZERO-Haltung zählt:** Das Band ist symmetrisch, weil `0` deine **Tanz-Arbeitshaltung** ist, nicht die echte Senkrechte — du drückst `ZERO` in derselben natürlichen Haltung, in der auch Füße und Becken kalibriert werden (ein Knopf nullt alle drei). Abweichungen in beide Richtungen (weiteres Vorsacken oder Zurücklehnen) sind dann echte Fehler. **Nicht** aufrecht nullen und dann in die Tanzhaltung lehnen — das würde sowohl die Thorax-Poise- als auch die (symmetrische) Becken-Tilt-Basis verschieben, da beide die Segmentneigung im Raum relativ zur ZERO-Haltung messen.

> **Vorzeichen-Konvention:** auf Hardware bestätigt für Montage mit **USB/Anschluss nach unten** — Vorwärtslehnen → positives `s` (der sagittale Eingang `tAy` ist im Code negiert). Bei geänderter Montageorientierung neu prüfen und ggf. umdrehen. Die grüne ±Zone und alle Betrags-/Varianz-Badges sind unabhängig davon vorzeichenrobust.

### Level (seitliche Neigung)

`roll = atan2(tAx, tA)·180/π − thoraxRollOffset`, IIR 0,92/0,08.

| Zustand | Bedingung | Farbe |
| :--- | :--- | :--- |
| `LEVEL ✓` | `|roll| ≤ 6°` | Grün |
| `SLIGHT TILT` | `6° < |roll| ≤ 11°` | Gelb |
| `TILTED ⚠` | `|roll| > 11°` | Gelb |

### Top-Line Quiet

Horizontal-Magnitude `h = √(tAy² + tAx²)`, Varianz über `aHorizTHistory` (letzte 1 s). **Tempo-adaptiv**: `tlScale = 500 / max(400, stepDurationMs)` (1,0 @120 BPM, bis 1,25 bei schnellem Tempo, < 1 bei langsam) — schnelleres Tanzen toleriert mehr Fuß-Impuls-Mikrobewegung.

| Zustand | Bedingung | Farbe |
| :--- | :--- | :--- |
| `QUIET ✓` | `var(h) < 0,010 × tlScale` | Grün |
| `SOME MOTION` | `0,010 × tlScale ≤ var(h) < 0,035 × tlScale` | Gelb |
| `RESTLESS ⚠` | `var(h) ≥ 0,035 × tlScale` | Gelb |

### Torso–Becken-Stack (braucht Beckensensor)

`flex = thoraxPitchSmoothed − pelvicPitchSmoothed` (beide sind Abweichungen von ihrer eigenen ZERO-Neutrallage, `flex` ist also die relative sagittale Beugung). Der Wert wird mit einer Zeitkonstante von 3 s gemittelt, weil das Badge eine Haltung bewertet und nicht die kurze Vorbewegung innerhalb eines Schritts. Asymmetrisch: Pike (Vorbeugen) spricht etwas früher an als Öffnen (Überstrecken).

| Zustand | Bedingung | Bedeutung | Farbe |
| :--- | :--- | :--- | :--- |
| `STACKED ✓` | `−5 ≤ flex ≤ +7` | Torso und Becken bewegen sich als eine Säule | Grün |
| `PIKING` | `+7 < flex ≤ +12` | Brust beginnt gegenüber dem Becken nach vorn zu klappen | Gelb |
| `PIKING ⚠` | `flex > +12` | Klares Einknicken in der Taille (Brust klappt nach vorn) | Gelb |
| `OPENING` | `−10 ≤ flex < −5` | Brust öffnet sich gegenüber dem Becken nach hinten | Gelb |
| `OPENING ⚠` | `flex < −10` | Übermäßiges Überstrecken / Hohlkreuz | Gelb |
| `— needs pelvis` | Becken offline | Ohne beide Sensoren nicht berechenbar | Grau |

### Level- & Sensor-Gating

Zeilen erscheinen nur, wenn der Thorax-Sensor online ist (`tOk`) **und** das Level es erlaubt: `Poise` ab **INT**; `Level`, `Top-Line Quiet`, `Torso–Becken-Stack` ab **ADV** — dieselbe `.pelvis-int` / `.pelvis-adv`-CSS-Gatung wie bei den Becken-Zeilen.

### §7.5 Designhinweis — warum hier kein Yaw / CBM

Die Torso-Becken-Rotationsseparation (Counter-Body-Movement) wurde geprüft und bewusst **ausgeschlossen**: Ein absoluter Separationswinkel erfordert Yaw-Integration, die auf einem magnetometerfreien 6-Achsen-IMU in 20–40 s um ≈ 5–20° driftet. Eine ratenbasierte Dissoziations-Metrik (Δω-Peak, proximal-distaler Phasenvorlauf) ist der prinzipiell valide Weg und kann später ergänzt werden; sie ist nicht Teil dieses Poise-Releases.

