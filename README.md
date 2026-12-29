# Klangbild Lupe

Der **Klang-Finder**: Zieh eine Aufnahme hinein, deren Gitarrenklang dir gefällt. Klangbild Lupe hört sie sich an, probiert deine
eigenen Amp-Profile (NAM) und Boxen-IRs durch und schlägt die Kombinationen vor, die dem Vorbild am nächsten kommen. Den Rest
gleicht ein feiner EQ an. Audio Unit für Logic Pro (außerdem VST3 und Standalone), gebaut mit [JUCE](https://juce.com).

![Klangbild Lupe](docs/screenshot.png)

## So geht es

| Schritt | Was passiert |
|---|---|
| **1 Vorbild** | Aufnahme laden oder hineinziehen, dann den Ausschnitt in der Wellenform verschieben (2 bis 20 Sekunden). Am besten eine Stelle, an der die Gitarre allein spielt. *Nur links/rechts* hilft bei zwei Gitarren im Stereobild, *Nur die Seiten* blendet aus, was in der Mitte liegt (Gesang, Bass, große Trommel) |
| **Zerre** | Wie stark das Vorbild zerrt, wird geschätzt. Liegt die Schätzung daneben: Schieber ziehen und noch einmal suchen. Doppelklick holt die Schätzung zurück |
| **2 Suchen** | Beim ersten Mal hört die Lupe jeden Amp einmal mit einer eingebauten Gitarrenphrase an und merkt sich das Ergebnis. Danach ist die Suche sofort fertig. Die wahrscheinlichsten Amps kommen zuerst dran |
| **3 Vorschläge** | Klick lädt Amp und Box sofort, einfach dazu spielen. Rechtsklick zeigt weitere Boxen zum selben Amp |
| **Angleichen** | Rückt den Klang mit einem feinen EQ an das Vorbild heran, stufenlos von 0 % (Amp und Box pur) bis 100 %. Die Vorgabe von 35 % ist bewusst zurückhaltend: Ein Teil des Unterschieds kommt immer von den gespielten Noten |
| **Vorbild hören / Hörprobe** | Schaltet zwischen dem Vorbild und deinen eigenen Takten in Schleife um, beides gleich laut |
| **Klang sichern** | Schreibt die Box samt Angleichung als IR (Ordner *Klangbild Lupe* in deiner IR-Sammlung) und legt Presets für **Klangbild Duo** und **Klangbild Box** an. Im Kanalzug findest du sie in den Modulen Duo und Box |

### Tipps
- Verglichen wird der Klang, nicht das Gespielte: Ob tiefe Akkorde oder hohe Einzeltöne, rechnet die Lupe weitgehend heraus.
- Wie deine Gitarre klingt, weiß die Lupe nicht. Mit *Eingang* und *Angleichen* passt du den Vorschlag an deine Gitarre und deinen Anschlag an.
- Die Prozentzahl ist eine Schätzung. Hör dir ruhig die ersten fünf Vorschläge an.
- Hall, Echo und Modulation gehören nicht zum Amp. Die Lupe kann sie nicht nachbauen, dafür gibt es Raum, Echo, Platte und Chorus.
- Ordner, Messungen und ausgeblendete Dateien sind dieselben wie in Klangbild Kompass und Klangbild Atlas. Neue Profile misst die Lupe beim ersten Mal selbst.
- Die Aufnahme bleibt, wo sie ist. Das Projekt merkt sich nur den Pfad, den Ausschnitt und den gewählten Klang.

### Signalweg in Logic
Gitarrenspur → Klangbild Kalibrator → **Klangbild Lupe** → Klangbild Raum oder Platte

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
