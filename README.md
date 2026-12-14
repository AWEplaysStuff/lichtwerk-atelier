# Lichtwerk Atelier

**Filmlooks für Handyvideos und Fotos, auf dem Mac und auf Android.** Lichtwerk Atelier macht aus flachen O-Log2-Aufnahmen vom OPPO-Handy fertige Bilder: 18 Looks, Filmkorn, Halation, Tonkurve, Vorher/Nachher-Vergleich und Export in voller Auflösung. Die Bilder werden komplett auf der Grafikkarte berechnet.

![Vorher und nachher: O-Log2 vom Handy und der Look Goldene Stunde](docs/titel.jpg)

**[⬇ Download für Mac und Android](../../releases/latest)** · [Anleitung Mac](docs/Mac-Anleitung.md) · [Anleitung Android](docs/Android-Anleitung.md)

---

## Was die App kann

- **18 Looks auf einen Klick:** acht Stimmungen (Teal & Orange, Goldene Stunde, Stiller Winter, Low Key, Nordic Noir, 70er Film, Bleach Bypass, Pastell Traum) und zehn Filmprofile (Portra 400, Gold 200, Ektar 100, Ultramax 400, Portra 800 +2, Fuji Pro 400H, Fuji C200, Vision3 500T, 250D und 50D).
- **Licht, Farbe, Schein und Textur:** Tonkurve, Belichtung, Kontrast, weiche Lichter, lokaler Kontrast, Wärme und Tönung, Hauttonschutz, Halation, Lichtschein, Filmkorn, Schärfe und Vignette.
- **Vergleichen:** Look, geteiltes Bild mit verschiebbarer Linie, neutral, Graustufen und 1:1-Pixelansicht. Gedrückt halten zeigt kurz das Original.
- **Videos und Fotos:** O-Log2, O-Log und Rec.709. Dazu RAW-Fotos (DNG), JPEG und HEIC mit eigenem RAW-Reiter für Temperatur, Tönung, Belichtung und Lichter.
- **Export in voller Qualität:** Video als HEVC 10 Bit mit Originalton, Fotos als JPEG (Mac zusätzlich HEIC und 16-Bit-TIFF), bei SDR mit Aufnahmedaten. Auf dem Mac auch mehrere Clips auf einmal.
- **Flüssige Wiedergabe:** Korn und Halation laufen beim Abspielen mit, du siehst also schon beim Anschauen das fertige Bild.

## HDR und Versand

Unter **Export** bleiben SDR und HDR getrennt wählbar. Auf dem Mac zeigt Atelier ab macOS 14 Standbilder und Videos auf HDR-fähigen Displays automatisch in HDR. Die Videovorschau verwendet die Helligkeitskurve von **Kamera HDR**. Die sichtbare Spitzenhelligkeit hängt vom Display und dessen Einstellung ab. Auf SDR-Bildschirmen bleibt die Vorschau in SDR.

Auf dem Mac klappt ein Klick auf **Looks** die Leiste unter der Zeitleiste ein oder aus. Auf Android tippst du dafür im Hochformat erneut auf **Looks**. Beim Start bleibt das Standbild sichtbar, bis das erste Videobild auf dem Display erscheint.

- **Kamera HDR** erzeugt eine einzelne MP4 für Galerie und Versand. Wie bei der OPPO-Referenz bleiben die kodierte Auflösung und der Drehhinweis der Kamera erhalten. Das Profil verwendet 10-Bit-HEVC mit HLG und bei passendem Encoder Dolby Vision 8.4. Nur bei SDR und Log werden die Mitteltöne leicht angehoben. Die Darstellung nach einer Umwandlung durch einen Messenger hängt von dessen Verarbeitung ab.
- **HDR · Handy** hebt die Mitteltöne an und speichert 10-Bit-HEVC mit BT.2020 und HLG ohne Dolby-Vision-Metadaten. Die Galerie bestimmt, wann das Display auf HDR umschaltet.
- **Dolby Vision 8.4** nutzt HLG als Basissignal. Die Verfügbarkeit hängt vom Encoder ab. Die App rechnet HLG und PQ vor dem Look in den Arbeitsfarbraum um und erzeugt das HDR-Signal nach der Bearbeitung neu.
- **WhatsApp · SDR** erzeugt eine H.264-Kopie in Rec.709 für die direkte Wiedergabe im Chat. Um HDR zu erhalten, die HDR-Datei als Dokument oder im ZIP-Archiv senden und in der Galerie öffnen.
- **HDR-Fotos** enthalten ein SDR-JPEG und eine Helligkeitskarte. Dafür sind Android 14 oder macOS 15 erforderlich. Bei Android entfällt im HDR-JPEG die nachträgliche EXIF-Kopie.

## Bilder

Alle Beispiele sind unveränderte Einzelbilder aus der App, aufgenommen mit einem OPPO Find X9 Ultra in O-Log2.

![Neun Szenen mit verschiedenen Looks](docs/looks.jpg)

| Vorher / nachher | |
|---|---|
| ![Berliner Dom, O-Log2 und Ektar 100](docs/vergleich-dom.jpg) | ![Ostseestrand, O-Log2 und Fuji Pro 400H](docs/vergleich-strand.jpg) |

**Alle 18 Looks auf derselben Szene**

![Alle 18 Looks am Strand](docs/alle-looks.jpg)

**Filmkorn in 1:1**, also ein Bildpixel pro Bildschirmpixel. Links ohne, rechts mit Korn:

![Ausschnitt ohne und mit Filmkorn](docs/korn.jpg)

## Die App

| | |
|---|---|
| ![Geteilte Ansicht mit Tonkurve](docs/app-teilen.jpg) | ![Halation und Lichtschein](docs/app-schein.jpg) |
| **Licht:** Tonkurve über dem Histogramm, links neutral, rechts Look | **Schein:** Halation von Rot bis Gold in einem Feld |
| ![Farbe](docs/app-farbe.jpg) | ![Filmkorn](docs/app-textur.jpg) |
| **Farbe:** Wärme und Tönung auf zwei Achsen | **Textur:** Korngröße quer, Menge nach oben |

## Installieren

### Mac

Voraussetzung ist ein Mac mit Apple-Chip (M1 oder neuer) und macOS 13 oder neuer.

1. Unter [Releases](../../releases/latest) die Datei `Lichtwerk-Atelier-Mac.zip` laden und entpacken.
2. `Lichtwerk Atelier.app` in den Ordner **Programme** ziehen.
3. Die App ist nicht bei Apple notarisiert. Beim ersten Start deshalb **Rechtsklick → Öffnen** und dann noch einmal **Öffnen** wählen. Wenn macOS nur „Löschen“ anbietet: **Systemeinstellungen → Datenschutz & Sicherheit**, ganz unten **Trotzdem öffnen**.
4. Videos, Fotos oder einen ganzen Ordner ins Fenster ziehen.

### Android

Voraussetzung ist Android 13 oder neuer und OpenGL ES 3.1. Getestet auf dem OPPO Find X9 Ultra.

1. Unter [Releases](../../releases/latest) auf dem Handy `Lichtwerk-Atelier.apk` laden.
2. Die Datei öffnen. Android fragt, ob der Browser oder Dateimanager Apps installieren darf. Das einmal erlauben, dann **Installieren**.
3. In der App oben **Öffnen** tippen oder ein Video aus der Galerie mit Lichtwerk Atelier teilen.

Fertige Exporte landen in **Filme/Lichtwerk** bzw. **Bilder/Lichtwerk**.

## So gehst du vor

1. **Clip öffnen.** O-Log2-Aufnahmen vom OPPO erkennt die App selbst. Oben rechts lässt sich das Eingangsprofil ändern, falls die Automatik danebenliegt.
2. **Look wählen.** Unten durch die Looks blättern und einen antippen. Mit **Lookstärke** mischst du ihn stärker oder schwächer.
3. **Feinschliff.** In **Licht**, **Farbe**, **Schein** und **Textur** die Regler nach Geschmack stellen. Doppelklick oder Doppeltipp auf einen Regler stellt die Vorgabe wieder her.
4. **Vergleichen.** **Teilen** zeigt links neutral und rechts den Look. Die Linie lässt sich ziehen. **1 : 1** zeigt das echte Korn.
5. **Exportieren.** **Export** schreibt eine neue Datei, das Original bleibt unverändert.

Alle Tastenkürzel und Details stehen in der [Mac-Anleitung](docs/Mac-Anleitung.md) und der [Android-Anleitung](docs/Android-Anleitung.md).

## Geschwindigkeit

Gemessen mit 3840 × 1608 großen 60-fps-Clips vom Handy, mit Look, Halation, Korn und Vignette:

| Gerät | Clip | Exportzeit |
|---|---|---|
| MacBook Pro M1 Max | 5,5 s (333 Bilder) | **2,1 s** statt 60 s mit der früheren CPU-Version |
| OPPO Find X9 Ultra (Adreno 840) | 17,5 s (1050 Bilder) | **33 s**, HEVC 10 Bit mit Ton |

Die Android-Shader rechnen dieselbe Bildverarbeitung wie die Metal-Version auf dem Mac. In sechs Look-Kombinationen auf einem echten O-Log2-Bild wichen sie höchstens um 1 von 1023 Stufen ab. Den Test findest du in [Android/test/gpu-test.sh](Android/test/gpu-test.sh).

## Selbst bauen

### Mac

Du brauchst die Apple Command Line Tools (`xcode-select --install`) und Python 3.

```bash
git clone https://github.com/AWEplaysStuff/lichtwerk-atelier.git
cd lichtwerk-atelier
bash Atelier/build.sh
open "Lichtwerk Atelier 2.4.app"
```

### Android

Du brauchst JDK 21, Gradle 9 und das Android SDK 36. In `Android/local.properties` steht der Pfad zum SDK, zum Beispiel `sdk.dir=/Users/du/Library/Android/sdk`.

```bash
cd Android
gradle :app:assembleRelease
```

Die APK liegt danach in `Android/app/build/outputs/apk/release/`. Mit `adb install -r` landet sie auf dem Handy.

### Looks neu backen

`App/bake_looks.py` erzeugt aus den Stimmungen in `Tools/moods.py` und den Filmprofilen in `Showcase/Film-LUTs` die 33³-LUTs in `App/Looks`. Dafür brauchst du numpy und scipy. Die Mac-App packt sie beim Bauen ein. Für Android liegen sie fertig in `Android/app/src/main/assets`.

## Aufbau

```
Atelier/          Mac-App: Objective-C++ und Metal (Develop.metal ist die ganze Bildverarbeitung)
src/              gemeinsame Bausteine der Mac-App: Videolesen, Farbumwandlung, Film-Effekte
Android/          Android-App: Kotlin und OpenGL ES 3.1 Compute (assets/develop.comp)
Android/test/     Shader-Tests gegen die Mac-Version
App/Looks/        die 18 Looks als 33³-LUTs mit looks.json
Profile/          Umwandlung von O-Log und O-Log2 nach Rec.709 (65³-LUTs)
Showcase/         spektrafilm-Filmprofile, aus denen die zehn Filmlooks gebacken sind
Tools/            Werkzeuge zum Backen der Looks und für die Bilder in dieser README
docs/             Anleitungen und Bilder
```

## Grenzen

- Android 1.6 zeigt Fotos und Videos auf unterstützten Displays automatisch in HDR an. Dafür muss der Grafiktreiber 10-Bit-Ausgabe mit BT.2020 und HLG oder PQ unterstützen. Die HDR-Wiedergabe hängt von Display und Galerie ab.
- Auf Android entwickelt das System die DNG, nicht die RAW-Engine von macOS. Rauschminderung, RAW-Schärfe und Fotoabgleich gibt es dort nicht. Sehr große Fotos werden je nach Grafikchip verkleinert.
- Die Mac-App ist nicht notarisiert, siehe Installation.

## Lizenz

- **Code und eigene Looks:** [CC BY-NC-SA 4.0](LICENSE). Du darfst alles nutzen, teilen und verändern, mit Namensnennung und nicht kommerziell. Veränderte Fassungen müssen unter derselben Lizenz stehen.
- **Filmprofile:** Die zehn Filmlooks sind Bearbeitungen von [spektrafilm](https://github.com/andreavolpato/spektrafilm) 0.3.4 von Andrea Volpato unter [CC BY-SA 4.0](Showcase/Film-LUTs). `App/bake_looks.py` hat vor dem Umrechnen auf das 33³-Gitter die Belichtung linear mit 0,6 multipliziert.
- **Kameraprofile:** `Profile/o1.cube` ist die O-Log-Umwandlung von OPPO, `Profile/o2.cube` die O-Log2-Umwandlung. Die Rechte daran liegen bei OPPO.
