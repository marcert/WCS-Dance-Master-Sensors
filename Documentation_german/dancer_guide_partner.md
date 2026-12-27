# WCS Dance Master Sensors — Tänzer-Leitfaden: Partner-Dashboard

> Dieser Leitfaden behandelt das Partner-Dashboard (`/`) — die Ansicht für einen Coach oder Tanzpartner, der von der Seite zuschaut.  
> Die Solo-Trainingsansicht mit stufengesteuertem Feedback ist unter [dancer_guide_solo.md](dancer_guide_solo.md) beschrieben.  
> **Grounding-Metriken (SDR, SETTLE, ROLL, GND-Score) sind ausschließlich im Solo-Dashboard** (`/solo`, ADV-Level) verfügbar. Das Partner-Dashboard enthält keine Grounding-Kachel.

---

## 1. Erste Schritte

1. Verbinde ein zweites Handy oder Tablet mit dem WLAN des Masters (`M5-Dance-Master`, Passwort `12345678`; erst den Master einschalten, dann die Sensoren) und öffne `http://192.168.4.1/` (Root-URL — kein `/solo`), während der Tänzer das Solo-Dashboard auf seinem eigenen Gerät verwendet.
2. **Tippe auf `START CAM`**, um die Kamera-Einblendung zu aktivieren. Richte das Gerät so aus, dass der Tänzer im Bild ist.
3. **Tippe einmal auf `ZERO`**, während der Tänzer in einer neutralen Haltung steht. Damit werden die Fußwinkel-Offsets tariert und gleichzeitig der Hardware-Nullpunkt der Kraftwaage zurückgesetzt.
4. Das Dashboard aktualisiert sich in Echtzeit — keine weitere Einrichtung erforderlich.

> Das Partner-Dashboard läuft auf demselben M5-Controller wie das Solo-Dashboard. Beide Ansichten empfangen dieselben Live-Sensordaten.

---

## 2. Bildschirmaufbau

```
┌──────────────────────────────────────────────────────────────┐
│  ← g  START CAM  FLIP CAM  FULL  FREEZE  ZERO  AUDIO  REC   │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│   CONNECTION FORCE  (−10,0 kg bis +10,0 kg)                 │
│   ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━   │
│                                                              │
├──────────────────────────────────────────────────────────────┤
│                                                              │
│   COMBINED ANALYSIS  (Roll-off quality · Jerk · Errors)      │
│   ━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━   │
│   ■ Sound/Error Left   ■ Sound/Error Right   ■ Hand Jerk     │
├──────────────────────────────────────────────────────────────┤
│  STEP:  ⬅ BACK R  −7°   TOE-FIRST ✓                         │
│  PELVIS: 🌀 ACTIVE  STABLE  HIP LEADS  GROUNDED  ANCHORED  HIP SETTLE ✓ │
└──────────────────────────────────────────────────────────────┘
```

**Zahl oben links** (`114 g`, `−39 g`, `— g`): aktueller Verbindungskraft-Messwert vom Hand-Sensor. Grün (positiv) = Druck/Kompression, Rot (negativ) = Zug/Spannung, grauer Strich = Sensor offline.

> 📷 **Screenshot-Platzhalter — vollständige Dashboard-Übersicht**  
> *(Ersetzen durch: Vollbild-Foto des Partner-Dashboards mit allen aktiven Sensoren, sichtbarer Kamera-Einblendung im Hintergrund, Statusleiste mit Schritt- und Becken-Badges)*

---

## 3. Verbindungskraft-Diagramm (Oberes Diagramm)

Zeigt die vom Dehnungsmessstreifen zwischen den beiden Tänzern gemessene Kraft, skaliert auf ±10,0 kg. Da die Verbindungskraft auf All-Star-Niveau bei Kompression (Whip-Catches, Redirects) über 6 kg erreicht, wurde der Diagrammbereich von ursprünglich ±5 kg erweitert, um Clipping zu vermeiden.

| Linienfarbe | Bedeutung |
| :--- | :--- |
| **Grün** (oberhalb der Mitte) | Leader drückt — Kompression in der Verbindung |
| **Rot** (unterhalb der Mitte) | Leader zieht — Spannung in der Verbindung |
| **Flache Linie in der Mitte** | Neutral — keine messbare Verbindungskraft |

**Worauf zu achten ist:**

- **Ruhige Linie mit geringer Amplitude nahe null** → leichte, reaktionsfähige Verbindung. Ideal.
- **Anhaltende rote Erhöhung** → Leader hält durchgehend Spannung — prüfen, ob die Follow genug Bewegungsfreiheit hat.
- **Scharfe Spitzen** → plötzliche Kraftänderungen — ruckartiges Führen oder abruptes Stoppen. Zum Bestätigen mit der gelben Jerk-Linie im unteren Diagramm vergleichen.
- **Abwechselnd grün/rot** → Leader hält keine gerichtete Absicht — Wechsel zwischen Druck und Zug innerhalb derselben Phrase.

> 📷 **Screenshot-Platzhalter — Verbindungskraft-Diagramm: ruhiges Führen**  
> *(Ersetzen durch: Screenshot einer glatten, grünen Linie mit geringer Amplitude nahe der Mitte — gute Verbindungsqualität)*

> 📷 **Screenshot-Platzhalter — Verbindungskraft-Diagramm: ruckartiges Führen**  
> *(Ersetzen durch: Screenshot mit wiederholten roten/grünen Spitzen — zum Vergleich mit gelben Jerk-Spitzen im unteren Diagramm zum selben Zeitpunkt)*

---

## 4. Kombiniertes Analyse-Diagramm (Unteres Diagramm)

Drei überlagerte Datenströme in einer einzigen Zeichenfläche:

### Cyan-Linie — Abrollqualität linker Fuß

Ein höherer Wert bedeutet, dass der Fuß mit geringem Aufprall sauber abgerollt ist. Die Linie steigt, wenn der linke Fuß mit guter Technik aufgesetzt wird, und fällt bei schweren, flachen Aufprallen.

### Magenta-Linie — Abrollqualität rechter Fuß

Gleiches Maß wie Cyan, für den rechten Fuß.

**Beide Linien zusammen lesen:**
- Beide Linien verlaufen ähnlich auf mittlerer Höhe → symmetrische, konsistente Technik.
- Eine Linie konstant niedriger → dieser Fuß setzt mit mehr Wucht auf oder rollt weniger sauber ab als der andere.
- Beide Linien nahe null → Fußsensoren offline oder Tänzer steht still.

### Gelbe Linie — Hand-Jerk-Index

Kombiniert, wie schnell sich die Verbindungskraft ändert, mit der Ruckartigkeit der Handbewegung. Steigt bei plötzlichen Führungsimpulsen, fällt bei gleichmäßiger Bewegung.

- **Gelb nahe null** → gleichmäßiges Führen.
- **Gelbe Spitzen** → abrupte Kraft- oder Beschleunigungsänderungen in der Handverbindung.

### Vertikale Markierungslinien

| Farbe | Bedeutung |
| :--- | :--- |
| **Cyan vertikaler Balken** | Fehler linker Fuß: schwerer Aufprall ohne Abrollbewegung |
| **Magenta vertikaler Balken** | Fehler rechter Fuß: schwerer Aufprall ohne Abrollbewegung |
| **Roter vertikaler Balken** | Fehler beider Füße gleichzeitig |
| **Gelbe gestrichelte Linie** | Jerk-Spitze von der Firmware erkannt |

Fehler-Markierungen werden ausgelöst, wenn ein Fuß hart aufsetzt (scharfer Aufprall), ohne abzurollen — ein Stampfmuster. Mehrere Markierungen hintereinander auf derselben Seite weisen auf ein wiederkehrendes Technikproblem an diesem Fuß hin.

> 📷 **Screenshot-Platzhalter — kombiniertes Analyse-Diagramm: asymmetrische Fußqualität**  
> *(Ersetzen durch: Screenshot, auf dem die Cyan-Linie über eine vollständige Phrase deutlich höher liegt als die Magenta-Linie — schwächerer rechter Fuß sichtbar)*

> 📷 **Screenshot-Platzhalter — kombiniertes Analyse-Diagramm: Jerk + Fehlerkorrelation**  
> *(Ersetzen durch: Screenshot mit einer gelben Spitze und einem magenta/roten vertikalen Fehler-Marker zum selben Zeitpunkt)*

---

## 5. Schritt-Badges (Statusleiste)

Wird bei jeder erkannten Fußlandung aktualisiert (dieselbe Landeerkennung wie in der Solo-Ansicht; die Badges erscheinen etwa 100 ms nach der Landung). Eine Stufenauswahl gibt es in der Partner-Ansicht nicht. **Hinweis:** Eine Landung gilt über 100 g/s als hart und über 55 g/s als mittel. Die Solo-Ansicht erlaubt bei Landungen auf Zehen oder flachem Fuß mehr (hart erst über 140 g/s). Die Richtungszone ist breiter als in der Solo-Ansicht: ±8° statt ±6°.

| Element | Bedeutung |
| :--- | :--- |
| **➡ FWD L / R** | Vorwärtsschritt (Fußwinkel +8° oder mehr, oder ein Schritt auf den Ballen nach einem Abdruck), linker oder rechter Fuß |
| **⬅ BACK L / R** | Rückwärtsschritt (Fußwinkel unter −8°), linker oder rechter Fuß |
| **— L / R** | Unklare Zone (−8° bis +7°) — Richtung aus dem Winkel allein nicht erkennbar |
| **Fußwinkel** | Fußneigung kurz vor dem Aufsetzen (positiv = Zehen hoch / Ferse zuerst, negativ = Zehen runter / Ballen zuerst) |
| **Schritt-Badge** | Klassifizierung der Landung — siehe Tabelle unten |
| **Verzögerungs-Badge** | Temponormierte Zeitgebung der Gewichtsverlagerung — siehe Tabelle unten |
| **Frame-Badge** (`LINK`) | Ob ein Führungsimpuls den Körper tatsächlich bewegt — siehe unten |

### Schritt-Badge Referenz

| Badge | Zone | Jerk | Bewertung |
| :--- | :--- | :--- | :--- |
| `HEEL STRIKE ✓` | HEEL (+8° oder mehr) | ≤ 100 g/s | Korrekter Fersen-zuerst-Kontakt |
| `HEEL SLAM ⚠` | HEEL (+8° oder mehr) | > 100 g/s | Harter Fersenaufprall — zu viel Landekraft |
| `TOE-FIRST ✓` | TOE (unter −8°) | ≤ 100 g/s | Korrekter Zehenball-Kontakt |
| `TOE JAM ⚠` | TOE (unter −8°) | > 100 g/s | Harter Zehenaufprall — überstreckter oder erzwungener Kontakt |
| `SOFT ✓` | Ambiguous (−8° bis +7°) | ≤ 55 g/s | Leichte, kontrollierte Landung — Kamera für Richtungsprüfung nutzen |
| `MODERATE` | Ambiguous (−8° bis +7°) | 55–100 g/s | Mittlerer Aufprall in der Flachzone |
| `HARD IMPACT ⚠` | Ambiguous (−8° bis +7°) | > 100 g/s | Harte Flachfuß-Landung — Stampfmuster |

> **Kein Verbindungskraft-Gate auf diesen Grenzen (vorerst):** Frühere Versionen haben die Grenze angehoben, solange die Verbindungskraft über ±2 kg lag, weil Kraft aus den Händen als Stoß im Fußsensor ankommt. Mit der höheren Grenze von 100 g/s ist dieses Gate abgeschaltet. Es kann zurückkommen, falls Tests Falschalarme zeigen, wenn du mit viel Kraft führst oder folgst.

![Schritt-Zeile: ⬅ BACK L, −14°, TOE-FIRST ✓, DELAYED ✓](/Attachments/screenshots/partner_step_row.jpg)

### Verzögerungs-Badge Referenz

Der Verzögerungs-Badge misst, wie schnell das Gewicht nach dem Fußkontakt verlagert wurde, ausgedrückt als Anteil des Schrittintervalls — er ist daher **automatisch an das Musiktempo angepasst**. Bei einem langsamen und einem schnellen Lied wird für dieselbe Bewegungsqualität dasselbe Badge angezeigt.

Die Schwellenwerte unterscheiden sich je nach Richtung, da eine Rückwärtslandung (Zehe zuerst) von Natur aus mehr Einschwingzeit benötigt als eine Vorwärtslandung (Ferse zuerst).

| Badge | Vorwärtsschritt | Rückwärtsschritt | Bewertung |
| :--- | :--- | :--- | :--- |
| `DELAYED ✓` ✅ | 12–38 % des Beats | 18–50 % des Beats | Charakteristisches WCS-„Hover" — Gewicht kommt nach dem Fuß |
| `QUICK` ⚠️ | < 12 % | < 18 % | Gewicht sofort beim Aufprall verlagert — mechanisch, nicht musikalisch |
| `LATE` ⚠️ | > 38 % | > 50 % | Gewicht nie vollständig angekommen — schwebendes oder unvollständiges Transfer |

> **Verbindungskraft-Gate:** Überschreitet die Verbindungskraft im Schritt-Moment ±1,5 kg (in beide Richtungen), wird das Verzögerungs-Badge unabhängig vom gemessenen Verhältnis auf `DELAYED ✓` gesetzt. Hohe Verbindungskraft belastet den Fußsensor und verzerrt das Gewichtsverlagerungs-Signal in beide Richtungen und erzeugt falsche `QUICK`- und `LATE`-Anzeigen, die nicht das tatsächliche Timing des Tänzers widerspiegeln. Das Gate reagiert auf den Kraftbetrag und ist unter 1,5 kg deaktiviert, dort ist das Verhältnis verlässlich.

> **Coaching-Tipp:** `QUICK` bei jedem Anchor-Schritt ist der häufigste Befund auf Newcomer-/Intermediate-Niveau. Der Tänzer tritt zurück, verlagert aber sofort das Gewicht und verliert damit die Dehnung in der Verbindung. Auf `QUICK` in der Statusleiste achten und als Cue geben: *„Tritt zurück und atme, bevor du landest."*

![Anchor-Schritt mit DELAYED ✓](/Attachments/screenshots/partner_step_row.jpg)

### Frame-Badge (`LINK`) — Kraft-zu-Bewegung-Kopplung

Dieser Badge braucht **keinen Zusatzsensor** — er vergleicht den Führungs-Kraftimpuls (wie schnell sich die Verbindungskraft ändert) mit der tatsächlichen **Becken-Beschleunigung** als Antwort. Er beantwortet eine Frage: *Wenn Kraft über die Verbindung eingeleitet wird — bewegt sich der Körper, oder wird die Kraft irgendwo absorbiert?*

| Badge | Bedeutung |
| :--- | :--- |
| `— LINK` | Gerade kein aktiver Führungsimpuls (Verbindung ruhig, oder ein Sensor offline) |
| `TRANSMITTED ✓` | Ein Kraftimpuls wurde mit Körperbewegung beantwortet — die Verbindung trug bis ins Zentrum durch |
| `SOFT LINK ⚠` | Ein klarer Kraftimpuls erzeugte kaum Körperbewegung — die Kraft wurde elastisch absorbiert, statt den Tänzer zu bewegen |

> **Wichtige Einschränkung — vor dem Coaching lesen.** Ein `SOFT LINK` bedeutet **nicht** immer einen Fehler. Im WCS zeigt sich das Halten gegen die Verbindung (eine gute Counterbalance am Anchor) *ebenfalls* als „Kraft eingeleitet, Körper bewegt sich nicht" — was genau richtig ist, kein Kollaps. Dieser Badge kann eine korrekte Counterbalance nicht von einem echten Frame-Kollaps unterscheiden; nur ein Oberkörper-/Torso-Sensor (Brust-Haltung unter Last) kann das. Behandle `SOFT LINK` als **Hinweis, das Paar anzusehen**, nicht als Urteil. Benötigt Hand- und Beckensensor gleichzeitig online.

> **Frame halten — mentale Cues:** Halte die Schulter in ihrer neutralen Position, statt sie unter Last nach vorn rollen zu lassen, und halte den oberen Rücken aktiv, als ob du einen Punkt zwischen den Schulterblättern leicht zusammenhältst. Bewege deine Mitte und die Verbindung als eine Einheit — nicht den Arm allein — und bewahre deine Achse. Ein so gehaltener Frame macht aus einem Führungsimpuls ein `TRANSMITTED ✓`; gibt er nach, dann als *kontrolliertes Nachgeben* mit aktiver Mitte — kein Kollaps in den Arm.
>
> **Hinweis zu den Schwellenwerten:** Vorläufige Startwerte — anhand eigener Aufnahmen kalibrieren.

## 5b. Becken-Badges (Statusleiste — erscheint wenn der Sensor online ist)

Alle sechs Becken-Metriken werden gleichzeitig angezeigt, wenn der Becken-Sensor aktiv ist — es gibt keine Stufenauswahl in der Partner-Ansicht.

Vollständige Beschreibungen der einzelnen Badges sind unter [dancer_guide_solo.md — Abschnitt 9](dancer_guide_solo.md#9-die-becken---torso-karte-optionale-sensoren) zu finden. Die Partner-Ansicht hat eigene Grenzen für die Hüftaktivierung (Drehgeschwindigkeit statt Grad pro Doppelschritt) und zeigt zusätzlich Hüft-Fuß-Kopplung und Hip Settle; dafür gilt die Tabelle unten.

### Kurzübersicht

| Badge | Grün | Gelb | Rot |
| :--- | :--- | :--- | :--- |
| **Hüftaktivierung** | `🌀 ACTIVE` (≥45°/s) | `MODERATE` (25–45°/s) | `STIFF HIPS` (<25°/s) |
| **Seitliche Stabilität** | `STABLE` | `SLIGHT SWAY` | `LATERAL SWAY` |
| **Hüft-Fuß-Kopplung** | `HIP LEADS` (>100 ms vor dem Fuß) | `IN SYNC` (40–100 ms) | `HIP LAGS` (<40 ms) |
| **Vertikales Wippen** | `GROUNDED` | `SLIGHT BOUNCE` | `BOUNCY` (≥0,038) |
| **Anchor Settle** | `ANCHORED (n)` (≥42) | `SETTLING (n)` (30–41) | `UNSTABLE (n)` (<30) |
| **Hip Settle** | `HIP SETTLE ✓` | `SLIGHT SETTLE` | `OVERSWING ⚠` / `NO HIP SETTLE` |

> **Verbindungskraft-Gates in der Partner-Ansicht.** Drei Becken-/Schritt-Badges verhalten sich hier anders als in der Solo-Ansicht, weil die Verbindungskraft die Rohsignale verfälscht:
> - **Seitliche Stabilität:** `LATERAL SWAY` (rot) wird auf `SLIGHT SWAY` (gelb) herabgestuft, sobald die Verbindungskraft 1,5 kg überschreitet. Das Umlenken der Followerin erzeugt laterale Beckenbeschleunigung, die strukturell ist, kein Gleichgewichtsfehler.
> - **Vertikales Wippen:** Die `BOUNCY`-Schwelle liegt bei 0,038 statt 0,030 in der Solo-Ansicht. Das Anspannen des Rumpfes gegen Partner-Kraftspitzen lässt die Hüften eine Auf-und-Ab-Bewegung registrieren, auch ohne sichtbares Wippen.
> - **Hüftaktivierung:** Die `ACTIVE`-Schwelle wurde von 60°/s auf 45°/s gesenkt. Der Partner-Slot dämpft die Rotationsgeschwindigkeit, sodass echte aktive Hüften langsamer messen als im Solo-Tanz.

![Vollständige Statusleiste: Schritt-Zeile und PELVIS-Zeile mit allen sechs Badges](/Attachments/screenshots/partner_status_bar.jpg)

---

## 6. Akustische Alarme

Das Partner-Dashboard gibt synthetische Töne aus, wenn kritische Technikfehler erkannt werden — so muss der Coach nicht auf den Bildschirm schauen, während er den Tänzer direkt beobachtet.

**`🔇 Audio: OFF`** in der Kopfleiste antippen, um Alarme zu aktivieren. Erneutes Tippen stummt die Ausgabe.

| Ereignis | Ton | Bedingung |
| :--- | :--- | :--- |
| **`HEEL SLAM ⚠`** | 500-Hz-Klick (80 ms) | Harter Fersenaufprall in der HEEL-Zone (Jerk > 100 g/s) |
| **`TOE JAM ⚠`** | 500-Hz-Klick (80 ms) | Harter Zehenaufprall in der TOE-Zone (Jerk > 100 g/s) |
| **`HARD IMPACT ⚠`** | 500-Hz-Klick (80 ms) | Harte Flachfuß-Landung in der Ambiguous-Zone (Jerk > 100 g/s) |
| **`LATERAL SWAY`** | 400-Hz-Ton, gehalten (250 ms) | Hüften schwingen seitlich über die Schwelle **und** Verbindungskraft ≤ 1,5 kg — feuert einmalig beim Eintritt in den Fehlerzustand |
| **`BOUNCY`** | 600-Hz-Doppelklick | Auf-und-Ab-Bewegung der Hüften über die Schwelle — feuert einmalig beim Eintritt in den Fehlerzustand |
| **`UNSTABLE`-Anker** | 800 → 350-Hz-Absteigsweep (300 ms) | Anchor-Settle-Score < 30 nach jedem Rückwärtsschritt |

> **Zustandsübergangsbasierte Alarme:** `LATERAL SWAY` und `BOUNCY` feuern nur einmal, wenn das Badge erstmals rot wird — nicht bei jedem Frame. Der Alarm wird zurückgesetzt, sobald das Badge wieder gelb oder grün wird.

> **Warnungen:** Hat ein Akku 20 % oder weniger, zeigt ein blinkender Balken unten `⚡ LOW BATTERY` (Akku schwach) mit dem Gerät und seinem Prozentwert. Fällt ein Fußsensor aus, spielt das Dashboard zwei fallende Töne (nur bei `🔊 Audio: ON`). Sendet ein Fußsensor eine Sekunde lang nichts, zeigt ein oranger Balken `⚠ NO DATA: LEFT FOOT` (bzw. `RIGHT`) — die Schritt-Badges kommen dann nur vom anderen Fuß.

---

## 7. Schaltflächen

| Schaltfläche | Funktion |
| :--- | :--- |
| **START CAM** | Aktiviert die Kamera-Einblendung |
| **FLIP CAM** | Wechselt zwischen Front- und Rückkamera (erscheint, sobald die Kamera läuft) |
| **FULL / EXIT** | Startet den Vollbildmodus; im Vollbild heißt der Knopf EXIT und beendet ihn wieder |
| **FREEZE** | Pausiert beide Diagramme zur Inspektion — nützlich, um einen Moment nach einem Durchlauf zu besprechen |
| **ZERO** | Tariert Fußwinkel-Offsets (setzt die Richtungs-/Winkel-Basislinie zurück) UND löst Hardware-Tarierung der Kraftwaage aus. Tippen, während der Tänzer in neutraler Haltung steht. |
| **🔇 Audio: OFF / 🔊 Audio: ON** | Schaltet synthetische Akustik-Alarme für Technikfehler EIN/AUS — siehe [Abschnitt 6](#6-akustische-alarme) |
| **REC START / STOP** | Nimmt den vollständigen Bildschirm auf (Diagramme + Kamera-Einblendung + Audio) und speichert ihn als `.webm`-Datei, die beim Stoppen automatisch heruntergeladen wird |

---

## 8. Coaching-Anwendungsfälle

### Lead-Qualität in Echtzeit ablesen

Beobachte das **Verbindungskraft-Diagramm**, während das Paar tanzt. Ein gutes Führen erzeugt eine ruhige Linie mit kurzen, gezielten Spitzen — die Spannung steigt, wenn der Leader initiiert, kehrt nahe null zurück, wenn die Follow übernommen hat. Anhaltende Erhöhung oder wiederholte Spitzen deuten darauf hin, dass der Leader die Follow zwischen den Moves nicht loslässt.

### Den schwächeren Fuß identifizieren

Vergleiche die **Cyan- und Magenta-Linien** im kombinierten Analyse-Diagramm über eine vollständige Phrase. Wenn eine Linie konstant niedriger verläuft, ist das der Fuß, den es zu trainieren gilt. `FREEZE` nach einem Durchlauf verwenden und die Spitzenhöhen visuell vergleichen.

![Partner-Dashboard nach dem Tippen auf FREEZE (Button zeigt FROZEN)](/Attachments/screenshots/partner_freeze.jpg)

*In dieser Aufnahme war die Hand-Einheit nicht verbunden, deshalb bleibt das Verbindungskraft-Diagramm leer.*

### Hüftinitiierung prüfen

Der **Hüft-Fuß-Kopplungs**-Badge wird bei jedem Schritt ausgelöst. Konstantes `HIP LAGS` bedeutet, dass der Tänzer mit seinen Beinen läuft und nicht aus dem Kern — die häufigste technische Schwäche auf Newcomer- bis Intermediate-Niveau.

### Anchor-Qualität unter Belastung

Nach jedem Anchor zeigt der **Anchor Settle**-Badge einen Wert von 0–100. Ein Wert konstant unter 42 über einen ganzen Song bedeutet, dass das Becken des Tänzers sich noch bewegt, nachdem der Anchor-Schritt gelandet ist. Niedrige Werte gegen Ende eines Songs (aber nicht am Anfang) weisen auf einen erschöpfungsbedingten Anchor-Zusammenbruch hin.

> **Partner-Kontext:** Die ANCHORED-Schwelle in der Partner-Ansicht (≥42) ist niedriger als in der Solo-Ansicht (≥50). Anhaltende Verbindungsspannung hält das Becken unter leichter Restlast, sodass ein echter „Null-Bewegungs"-Anchor bei aktiver Verbindung physikalisch unmöglich ist — die niedrigere Schwelle bildet das ab.

### FREEZE für die Besprechung nutzen

Musik stoppen, unmittelbar nach einem bemerkenswerten Moment auf **FREEZE** tippen. Die Diagramme halten die letzten 10 Sekunden fest. Den Tänzer durch das Bild führen, bevor das Einfrieren aufgehoben wird.
