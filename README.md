# Klangbild Lupe

Der **Klang-Finder**: Zieh eine Aufnahme hinein, deren Gitarren- oder Bassklang dir gefällt. Klangbild Lupe hört sie sich an, probiert deine
eigenen Amp-Profile (NAM) und Boxen-IRs durch und schlägt die Kombinationen vor, die dem Vorbild am nächsten kommen. Den Rest
gleicht ein feiner EQ an, auch Echo und Hall hört sie heraus. Spielst du das Riff nach, gleicht sie Ton für Ton auf deine Gitarre an. Audio Unit für Logic Pro (außerdem VST3 und Standalone), gebaut mit [JUCE](https://juce.com).

![Klangbild Lupe](docs/screenshot.png)

## So geht es

| Schritt | Was passiert |
|---|---|
| **1 Vorbild** | Aufnahme laden oder hineinziehen, dann den Ausschnitt in der Wellenform verschieben (2 bis 20 Sekunden). Am besten eine Stelle, an der die Gitarre allein spielt. *Nur links/rechts* hilft bei zwei Gitarren im Stereobild, *Nur die Seiten* blendet aus, was in der Mitte liegt (Gesang, Bass, große Trommel) |
| **Gitarre / Bass** | Mit *Bass* vergleicht die Lupe mit einer Bassphrase und schlägt Amps auch ganz ohne Box vor, wie direkt aus der DI-Box |
| **Zerre** | Wie stark das Vorbild zerrt, wird geschätzt. Liegt die Schätzung daneben: Schieber ziehen und noch einmal suchen. Doppelklick holt die Schätzung zurück |
| **2 Suchen** | Beim ersten Mal hört die Lupe jeden Amp einmal mit einer eingebauten Gitarrenphrase an und merkt sich das Ergebnis. Danach ist die Suche sofort fertig. Die wahrscheinlichsten Amps kommen zuerst dran |
| **3 Vorschläge** | Klick lädt Amp und Box sofort, einfach dazu spielen. Rechtsklick zeigt weitere Boxen zum selben Amp |
| **Angleichen** | Rückt den Klang mit einem feinen EQ an das Vorbild heran, stufenlos von 0 % (Amp und Box pur) bis 100 %. Die Vorgabe von 35 % ist bewusst zurückhaltend: Ein Teil des Unterschieds kommt immer von den gespielten Noten |
| **Üben** | Der Ausschnitt läuft in Schleife, 40 bis 100 % schnell und ohne tiefer zu klingen. Du hörst dich weiter und spielst dazu, *VORBILD* regelt die Lautstärke der Aufnahme. *SCHNELLER WERDEN* legt nach je zwei Runden 5 % zu, bis zum Originaltempo |
| **Riff einspielen** | Spiel die Stelle aus dem Vorbild mit deiner Gitarre nach. Die Aufnahme beginnt mit dem ersten Ton und endet nach einer kurzen Pause. Die Lupe prüft, ob es dieselben Töne sind, und vergleicht dann direkt: Was noch anders klingt, liegt an Gitarre, Amp und Box und wird ausgeglichen. Such danach noch einmal, dann hören die 40 besten Amps dein Riff |
| **Echo und Hall** | Was im Vorbild davon zu hören ist, stellt die Lupe selbst ein: Echozeit, Wiederholungen, Hallzeit und wie laut beides ist. Du kannst nachregeln, *Erkennen* holt das Gehörte zurück |
| **Effekt** | Chorus, Phaser und Tremolo erkennt die Lupe ebenfalls und stellt Tempo und Stärke ein (Blatt *EFFEKT*). Bei Stereoaufnahmen hört sie jede Seite für sich an. Stimmt es nicht, wählst du den Effekt selbst |
| **Vorbild hören / Hörprobe** | Schaltet zwischen dem Vorbild und deinen eigenen Takten in Schleife um, beides gleich laut |
| **Klang sichern** | Schreibt die Box samt Angleichung als IR (Ordner *Klangbild Lupe* in deiner IR-Sammlung) und legt Presets für **Klangbild Duo** und **Klangbild Box** an. Im Kanalzug findest du sie in den Modulen Duo und Box. Mit Echo oder Hall kommen Presets für **Klangbild Echo**, **Klangbild Platte** und das Modul **Raum** dazu, mit Effekt eines für **Klangbild Chorus**, **Phaser** oder **Vibe**, auch für die Pedal-Plätze im Kanalzug |
| **Sterne und Notizen** | Rechtsklick auf einen Vorschlag: Amp und Box bekommen bis zu fünf Sterne und eine kurze Notiz, sichtbar in allen Klangbild-Karten |

![Effekt](docs/effekt.png)

![Üben](docs/ueben.png)

### Tipps
- Verglichen wird der Klang, nicht das Gespielte: Ob tiefe Akkorde oder hohe Einzeltöne, rechnet die Lupe weitgehend heraus.
- Wie deine Gitarre klingt, weiß die Lupe erst, wenn du das Riff nachspielst. Im Test hat sich der Abstand zum Vorbild damit mehr als halbiert. Es muss nicht perfekt sein und nicht im selben Tempo, nur dieselben Töne enthalten.
- Ohne Riff hilft *Eingang*, den Vorschlag an deinen Anschlag anzupassen.
- Die Prozentzahl ist eine Schätzung. Hör dir ruhig die ersten fünf Vorschläge an.
- Die Echozeit trifft die Lupe auf wenige Millisekunden, die Hallzeit nur ungefähr. Am besten klappt beides, wenn das Instrument allein spielt. Programmierte Drums im Hintergrund können ein Echo vortäuschen, dann *Anteil* auf null drehen.
- Effekte findet die Lupe am besten an Stellen, an denen Töne oder Akkorde stehen bleiben, und wenn sie deutlich zu hören sind. Im Test hat sie etwa zwei von drei gefunden, Tremolo am sichersten, Chorus am seltensten. Einen Effekt, der nicht da ist, meldet sie nur selten. Längere Ausschnitte machen das Urteil sicherer. Phaser und Tremolo trifft sie meist auf das genaue Tempo, beim Chorus nur ungefähr.
- Ordner, Messungen und ausgeblendete Dateien sind dieselben wie in Klangbild Kompass und Klangbild Atlas. Neue Profile misst die Lupe beim ersten Mal selbst.
- Die Aufnahme bleibt, wo sie ist. Das Projekt merkt sich nur den Pfad, den Ausschnitt und den gewählten Klang. Deine Riffs liegen neben den Messungen der Sammlung, aufgehoben werden die letzten 60.

### Signalweg in Logic
Gitarrenspur → Klangbild Kalibrator → **Klangbild Lupe**

Die Lupe ersetzt Amp und Box. Hast du deinen Klang gefunden, kannst du ihn sichern und mit Duo und Box oder im Kanalzug weiterspielen.

## Installation in Logic Pro

Am einfachsten über den [Klangbild Installer](https://github.com/Guitoli1/KlangbildInstaller). Einzeln:

Tab **Actions** → letzter grüner Lauf → **Artifacts** → `Klangbild-Lupe-macOS`, dann:

1. `Klangbild-Lupe-AU.zip` entpacken → `Klangbild Lupe.component`
2. Finder → ⇧⌘G → `~/Library/Audio/Plug-Ins/Components` → Datei hineinkopieren
3. Einmal im Terminal:
   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"Klangbild Lupe.component"
   ```
4. Logic starten: **Audio Units → Klangbild → KB Lupe**

## Lizenzen

*NeuralAmpModelerCore* und *AudioDSPTools* von Steven Atkinson (MIT), *Eigen* (MPL 2.0), *nlohmann/json* (MIT, Lizenz im Dateikopf) – Lizenztexte in `ThirdParty/`.
Schriften *Oswald* (OFL 1.1) und *Yellowtail* (Apache 2.0) – Lizenztexte in `Resources/`.
JUCE: AGPLv3 bzw. kommerziell – für den privaten Gebrauch unproblematisch.
