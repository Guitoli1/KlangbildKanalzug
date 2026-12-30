# Klangbild Kanalzug

Alle Klangbild-Plugins in **einem** Plugin – die komplette Gitarrenkette auf einer Spur,
gespeichert als ein Preset pro Sound. Dazu neu: **Klangbild Drive**, ein Overdrive vor dem Amp,
der auch einzeln als Plugin beiliegt. Audio Unit für Logic Pro (außerdem VST3 und Standalone),
gebaut mit [JUCE](https://juce.com).

![Klangbild Kanalzug](docs/kanalzug.png)

## Signalweg

Standard: **Kalibrator → Gate → Pedal 1 (Wah) → Pedal 2 (Sustain) → Drive → Duo → Box → Opto → EQ → Pedal 3 (Chorus) → Pedal 4 (Vibe) → Raum → Ausgang**

**Umstecken per Ziehen:** Jede Kachel (außer dem Kalibrator, der immer vorn steht) lässt sich mit der Maus
an eine andere Stelle im Signalweg ziehen – z. B. das Wah hinter den Fuzz, den Opto vor den Drive
oder den Chorus hinter den Hall. Das Umstecken wird kurz übergeblendet und knackt nicht; die Reihenfolge
wird mit dem Song bzw. Preset gespeichert.

| Modul | Aufgabe |
|---|---|
| Kalibrator | Eingangspegel passend zu den NAM-Profilen |
| Gate | Noise Gate gegen Rauschen und Brummen (Schwelle mit Hysterese, Halten, Release, Tiefe) – neu |
| Pedal 1–4 | frei belegbare Steckplätze: **Wah, Fuzz, Sustain, Chorus, Vibe, Leslie, Phaser, Analog** (Eimerketten-Delay), **Oktave** (Oktaver/Harmonizer), **Harmonie** (zweite Stimme in der Tonart), **Akustik** (Holzkorpus), **NAM-Pedal** (Verzerrer, Booster und Preamps als NAM-Profil) oder **Schwell** (Einblenden und Freeze) |
| Drive | Overdrive/Booster vor dem Amp |
| Duo | zwei NAM-Profile mischen (Mix oder Stereo) |
| Box | zwei Boxen-IRs mit automatischem Ausrichten |
| Opto | Opto-Kompressor mit Röhrenstufe |
| EQ | 8-Band-EQ mit Analyzer |
| Raum | Doubler, Bandecho, Federhall |

- Oben auf ein Modul klicken → darunter erscheint seine vollständige Oberfläche (wie im Einzel-Plugin).
- **Karte:** *Laden* in Duo, Box und NAM-Pedal öffnet deine Sammlung als Liste und Klangkarte. Ein Klick lädt sofort zum Probehören,
  *Übernehmen* behält die Wahl, *Abbrechen* holt das Vorige zurück. In der Rack-Ansicht genügt ein Klick auf den Dateinamen.
  Der Stern links in der Zeile öffnet Sterne und Notiz, danach lässt sich filtern, sortieren und suchen.
  Ordner, Sterne, Notizen und Messungen sind dieselben wie in Klangbild Kompass und Klangbild Atlas.
- **Passende Box:** In der Box-Karte steht oben, was mit deinem Amp am ehesten wie eine gut abgenommene Gitarre klingt – wahlweise
  *Ausgewogen*, *Setzt sich durch* oder *Rund und weich*. Das ist ein Vorschlag nach Frequenzgang, entscheiden sollte dein Ohr.

  ![Box-Karte](docs/karte.png)

- **Echter Gain-Regler:** Lade im Duo eine Gain-Reihe aus Klangbild Kompass (`.kbgain`), dann fahren *Gain A* und *Gain B* stufenlos durch
  mehrere Aufnahmen desselben Amps. Jede Szene merkt sich ihre eigene Stellung, also zum Beispiel ein Amp für Strophe, Refrain und Solo.
- **Partner für A / B:** Ist im Duo der andere Kanal belegt, zeigt die Karte auf Wunsch zuerst die Profile, die ihn am besten ergänzen
  (*Ausgewogen*, *Mehr Klarheit*, *Mehr Druck*), und dreht bei Bedarf gleich die Phase.
- **Mikrofon bewegen:** Lade in der Box eine Mikrofonfahrt aus Klangbild Atlas (`.kbmic`), dann stellt der Regler *Mikrofon* die Position ein. Jede Szene
  merkt sich ihre eigene Stellung.
- **Anschlag wählt den Amp:** Im Duo auf *Anschlag* stellen, dann klingen leise Töne nach Amp A und feste nach Amp B. *Lernen* stellt alles ein.
  Gemessen wird immer die unbearbeitete Gitarre am Eingang des Kanalzugs, auch wenn davor Drive, Opto oder Pedale stecken. Jede Szene merkt sich ihre Einstellung.
- **Lebendige Box:** Der Regler *Leben* in der Box lässt den Lautsprecher bei festen Anschlägen nachgeben und leicht zerren, wie in echt.
- **Passt in den Mix:** Kennt Klangbild Atlas deinen Song, ordnet die Box-Karte danach, welche Box seine Lücken am besten füllt.
- **A2 sparen:** Der Schalter erscheint im Duo, sobald ein A2-Profil geladen ist, und gilt für die Amps aller Szenen.
- **NAM-Pedal:** Das Profil gilt je Steckplatz, nicht je Szene. An/Aus und Regler merkt sich jede Szene.
- **Pedaltyp:** Steckplatz anklicken, oben rechts unter **PEDALTYP** das Pedal wählen. Jeder Steckplatz merkt
  sich die Einstellungen aller schon benutzten Pedale – beim Zurückwechseln ist alles wieder da.
- **Ansicht RACK / EINZELN:** *RACK* zeigt alle eingeschalteten Module gleichzeitig als flache Streifen in Signal-Reihenfolge –
  mit den wichtigsten Reglern, Programm-Menü und Pegelanzeige (EIN, AUS, Pegelreduktion). Bis zu acht passen ohne Scrollen.
  Klick auf den Namen im Streifen öffnet das Modul groß; *EINZELN* ist die Ansicht mit einem Modul.
- **Leuchtleisten in den Kacheln:** grün = Pegel hinter dem Modul, blau = Pegelreduktion (Gate, Sustain, Opto).

  ![Rack-Ansicht](docs/rack.png)

- **Stimmgerät:** Knopf **STIMMGERÄT** oben – das Zeigerinstrument legt sich über den Modulbereich und misst den
  Eingang vor allen Modulen. Schalter *STUMM/DURCH* bestimmt, ob beim Stimmen etwas zu hören ist; Kammerton 430 – 450 Hz.

  ![Stimmgerät im Kanalzug](docs/stimmgeraet.png)

- Mit dem Kippschalter unter jedem Modul wird es an- oder ausgeschaltet. Ausgeschaltete Module
  kosten keine Rechenleistung; beim Umschalten wird kurz übergeblendet (kein Knacken).
- **Echo und Hall klingen aus:** Schaltest du Raum oder Analog-Delay aus – per Schalter oder Szene –, läuft der Nachklang
  weiter, während der neue Klang schon spielt (höchstens 10 s, dann wird er ausgeblendet). Eine gehaltene Fläche des
  Schwell blendet in 2 s aus. Danach wird das Modul geleert; beim Wiedereinschalten kommt kein alter Rest.
- **Gleichbleibende Verzögerung:** In Logic bleibt die Verzögerung in allen Szenen gleich. Nutzt eine Szene den Schwell, sind es
  überall 3 ms. Das eigene Programm für die Bühne rechnet ohne diesen Ausgleich, also immer so schnell wie möglich.
- **Duo spart Rechenleistung:** Steht *A / B* ganz auf einer Seite, schläft das andere Profil nach 2 s – außer eine Szene braucht es oder der *Anschlag* wählt den Amp.
- **Harmonie** steht am besten hinter Amp und Box, aber vor dem Raum (z. B. Pedal 3): Verzerrung stört die Erkennung nicht, Hall schon.
- Standardmäßig an: Kalibrator, Duo, Box, Raum. Aus: Gate, Pedale, Drive, Opto, EQ.
- **Ein Sound = ein Preset:** Über das Preset-Menü von Logic („Speichern unter …“) wird der komplette
  Kanalzug inklusive Reihenfolge, Pedalen, NAM-Profilen und IRs gespeichert.
- Für Automation: An/Aus-Schalter aller Module, Pedaltypen, Ausgangspegel und **Wah-Pedal**
  (steuert alle Wahs in den Steckplätzen – z. B. mit einem Expression-Pedal über Logics Controller-Zuweisung).
- Ältere Songs laden unverändert; war der Opto „vor Drive“ gestellt, steht er auch jetzt vor dem Drive.
- Tipp für zwei Amps im Stereobild: Duo **und** Box auf *Stereo* stellen. Auf einer Mono-Spur
  den Kanalzug als **Mono → Stereo** einsetzen.

## LIVE: Szenen für die Bühne

Knopf **LIVE** oben: acht große Felder, jedes hält einen kompletten Klang des Kanalzugs (Module an/aus, alle Regler,
Pedaltypen, Reihenfolge, Ausgangspegel). Umgeschaltet wird ohne Pause und ohne Knacken.

![Live-Ansicht](docs/live.png)

- **Speichern:** leeres Feld antippen – der jetzige Klang liegt darin. Später: Feld wählen → *SPEICHERN*. Steht *GEÄNDERT* im Feld,
  hast du seit dem Aufrufen etwas verstellt. *VIER VORSCHLÄGE ANLEGEN* macht aus deinem Klang Clean, Crunch, Solo und Fläche.
- **Gleich laut machen:** Spiel ein paar Takte, dann *LAUTSTÄRKE ANGLEICHEN*. Der Kanalzug spielt deine letzten Takte unhörbar durch jede
  Szene, misst die Lautheit und stellt den Ausgang jeder Szene passend ein. Die gerade aktive Szene ist das Maß. Hast du noch nichts
  gespielt, nimmt er eine eingebaute Testgitarre. 20 s lang lässt sich das Ergebnis mit *RÜCKGÄNGIG* zurücknehmen.
- **Zuschlag:** Mit – und + bekommt die gewählte Szene bis zu 6 dB mehr oder weniger, z. B. +3 dB fürs Solo. Das Angleichen behält ihn bei.
- **Fußschalter:** Programmwechsel 1–8 rufen sofort die Szenen 1–8 auf. Andere Schalter: *MIDI LERNEN* → Feld antippen → Schalter treten.
  Auch lernbar: nächste/vorige Szene, nächster/voriger Song, Stimmgerät, Wah-Pedal (ab Werk CC 11). Der Schalter muss als *Taster* arbeiten
  (beim Treten 127, beim Loslassen 0).
- **In Logic:** Logic gibt normalen Effekten kein MIDI. Dort schaltest du über den Parameter **Szene** um – per Automation oder
  mit einem Fußschalter über Logics Controller-Zuweisungen (Parameter anfassen, ⌘L, Schalter treten).
- **Als eigenes Programm:** *Klangbild Kanalzug Live* (kommt mit dem Klangbild-Installer) läuft ohne Logic. Unter *Options → Audio/MIDI Settings*
  das Interface wählen, den Fußschalter anhaken, *Mute audio input* ausschalten, Puffer auf 64 oder 128. Tasten: 1–8 Szenen, ←/→ Szene, ↑/↓ Song, T Stimmgerät.
- **Eigener Amp und eigene Box je Szene:** Am schnellsten über **AMP / BOX**: Feld antippen, Amp oder Box aus der Karte wählen, *Übernehmen* – fertig. Oder von Hand: Lade im Duo und in der Box, was du willst, und drück *SPEICHERN* – die Szene merkt sich ihre
  NAM-Profile und IRs. Die Amp-Namen stehen auf dem Feld. Alles liegt fertig geladen bereit; beim Umschalten klingt die alte Szene noch
  einen kurzen Moment weiter, bis sich der neue Amp eingespielt hat (je nach Rechner etwa 15 bis 90 ms), dann wechselt alles auf einmal.
  Szenen mit gleichem Amp schalten sofort um.
- Tauschst du in einer Szene den Amp, gilt das nur für sie und erst nach *SPEICHERN*. Für alle auf einmal: Rechtsklick auf das Feld →
  *Amp und Box dieser Szene in alle Szenen übernehmen*. Ältere Projekte behalten in allen Szenen ihren bisherigen Amp.

## SETLISTE: der ganze Abend

*SETLISTE ANLEGEN* in der Live-Ansicht macht aus den jetzigen Szenen den ersten Song. Jeder weitere Song hat seine eigenen acht Szenen.
Oben stehen groß der Titel und deine Notiz, daneben, was danach kommt.

![Setliste](docs/setliste.png)

- **Songs hinzufügen:** *+ SONG* → leer, als Kopie vom laufenden Song oder aus einem deiner Kanalzug-Presets. Doppelklick ändert Name und Notiz
  (Kapo, Stimmung, Einsatz), Ziehen die Reihenfolge, Rechtsklick kopiert und entfernt.
- **Weiterschalten:** Song antippen, Pfeile oben oder *NÄCHSTER SONG / VORIGER SONG* per Fußschalter (*MIDI LERNEN*). Im eigenen Programm auch mit
  Bild auf/ab oder ↑/↓, so melden sich viele Umblätter-Pedale. In Logic geht es über den Parameter **Song**.
- **Ohne Pause:** Während ein Song läuft, lädt der Kanalzug schon die Amps, Boxen und Pedale vom nächsten und vom vorigen. In der Liste steht dann
  *danach, bereit*. Der alte Klang bleibt stehen, bis der neue eingespielt ist (rund 0,1 s).
- **Womit ein Song beginnt:** mit der ersten belegten Szene. Andere Wahl: Rechtsklick auf das Feld → *Mit dieser Szene beginnt der Song*.
- **Alle Songs gleich laut:** Spiel ein paar Takte, dann *GLEICH LAUT* in der Setliste. Alle Szenen aller Songs werden gemessen und auf die Lautstärke
  der gerade aktiven Szene gebracht. Zuschläge fürs Solo bleiben. *RÜCKGÄNGIG* gibt es auch hier.
- **Speichern:** Wie bei den Szenen gilt eine Änderung erst nach *SPEICHERN*. Die Setliste steckt im Projekt und in jedem Preset, das du oben mit
  *Sichern* ablegst. So kommt sie auch von Logic in das eigene Programm. Wählst du ein Preset ohne Setliste, fragt der Kanalzug,
  ob es als Song dazukommen oder alles ersetzen soll.

## Klangbild Drive

![Klangbild Drive](docs/drive.png)

| Regler | Wirkung |
|---|---|
| Drive | Verzerrungsgrad |
| Ton | Höhen (GRÜN: Tiefpass 0,7–4,9 kHz · KLAR: Höhen ±8 dB) |
| Pegel | Ausgangspegel |
| GRÜN / KLAR | **Grün**: klassischer Mitten-Overdrive, die Bässe laufen sauber vorbei. **Klar**: transparenter Overdrive, sauberes und verzerrtes Signal gemischt |
| Fußschalter | an/aus (LED) |

Die Verzerrung wird 4-fach überabgetastet berechnet (weniger Aliasing). Der Drive rechnet wie
ein analoges Pedal mit Spannungen: 0 dBFS ≈ +12 dBu am Interface – zusammen mit dem Kalibrator
reagiert er auf deinen Anschlag wie ein echtes Pedal.

## Installation in Logic Pro

Tab **Actions** → letzter grüner Lauf → **Artifacts** → `Klangbild-Kanalzug-macOS`. Darin liegen
`Klangbild-Kanalzug-AU.zip` und `Klangbild-Drive-AU.zip`. Jeweils:

1. entpacken → `.component`-Datei
2. Finder → ⇧⌘G → `~/Library/Audio/Plug-Ins/Components` → hineinkopieren
3. einmal im Terminal:
   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"Klangbild Kanalzug.component"
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"Klangbild Drive.component"
   ```
4. Logic starten: **Audio Units → Klangbild**

## Aufbau

| Ordner | Inhalt |
|---|---|
| `Source/` | Kanalzug: Verkettung, Überblenden, Zustand, Oberfläche |
| `Modules/` | die einzelnen Plugins als Module (Kal, Gate, Drive, Duo, Box, Opto, EQ, Raum, Wah, Fuzz, Sustain, Chorus, Vibe, Leslie, Phaser, Analog, Oktave, Harmonie, Akustik, Schwell, Pedal) |
| `Shared/` | gemeinsame Bausteine (Vintage-Oberfläche, Presets, EQ-Filter) |
| `ThirdParty/` | NeuralAmpModelerCore (MIT), AudioDSPTools (MIT), Eigen (MPL2), nlohmann/json (MIT) |

## Lizenzen

Siehe `ThirdParty/` und `Resources/` (Schriften Oswald OFL 1.1, Yellowtail Apache 2.0).
JUCE: AGPLv3 bzw. kommerziell – für den privaten Gebrauch unproblematisch.
„Neural Amp Modeler“ ist ein Projekt von Steven Atkinson; dies ist ein unabhängiges Plugin, das dessen freien Code nutzt.
