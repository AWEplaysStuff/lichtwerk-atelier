# Lichtwerk Atelier für den Mac · Anleitung

![Atelier auf dem Mac](app-teilen.jpg)

Ziehe Videos oder einen Ordner ins Fenster. Links wählst du den Clip, unten den Look und rechts die Werkzeuge. Die 18 Looks beginnen bei 50 % und behalten deine gewählte Stärke beim Wechsel. Ein Klick auf das Symbol neben „Öffnen“ blendet die Clipspalte aus.

## HDR und Versand

Unter **Export** bleiben SDR und HDR getrennt wählbar. Auf dem Mac zeigt Atelier ab macOS 14 Standbilder und Videos auf HDR-fähigen Displays automatisch in HDR. Die Videovorschau verwendet die Helligkeitskurve von **Kamera HDR**. Die sichtbare Spitzenhelligkeit hängt vom Display und dessen Einstellung ab. Auf SDR-Bildschirmen bleibt die Vorschau in SDR.

Ein Klick auf **Looks** klappt die Leiste unter der Zeitleiste ein oder aus. Beim Start bleibt das Standbild sichtbar, bis das erste Videobild auf dem Display erscheint.

- **Kamera HDR** erzeugt eine einzelne MP4 für Galerie und Versand. Wie bei der OPPO-Referenz bleiben die kodierte Auflösung und der Drehhinweis der Kamera erhalten. Das Profil verwendet 10-Bit-HEVC mit HLG und bei passendem Encoder Dolby Vision 8.4. Nur bei SDR und Log werden die Mitteltöne leicht angehoben. Die Darstellung nach einer Umwandlung durch einen Messenger hängt von dessen Verarbeitung ab.
- **HDR · Handy** hebt die Mitteltöne an und speichert 10-Bit-HEVC mit BT.2020 und HLG ohne Dolby-Vision-Metadaten. Die Galerie bestimmt, wann das Display auf HDR umschaltet.
- **Dolby Vision 8.4** nutzt HLG als Basissignal. Die Verfügbarkeit hängt vom Encoder ab. Die App rechnet HLG und PQ vor dem Look in den Arbeitsfarbraum um und erzeugt das HDR-Signal nach der Bearbeitung neu.
- **WhatsApp · SDR** erzeugt eine H.264-Kopie in Rec.709 für die direkte Wiedergabe im Chat. Um HDR zu erhalten, die HDR-Datei als Dokument oder im ZIP-Archiv senden und in der Galerie öffnen.
- **HDR-Fotos** enthalten ein SDR-JPEG und eine Helligkeitskarte. Dafür sind Android 14 oder macOS 15 erforderlich. Bei Android entfällt im HDR-JPEG die nachträgliche EXIF-Kopie.

## Filmlicht in 1.3

**Lookstärke** mischt nur die Farbtransformation. Halation, Korn, lokaler Kontrast und Vignette bleiben unabhängig davon wirksam. Für das neutrale Ausgangsbild oben **Neutral** wählen oder im eingepassten Bild die Maustaste gedrückt halten.

Bei **Goldene Stunde** beginnt Halation bei 55 %, das Korn bei 15 % und die Vignette bei 25 %. **Teal & Orange** beginnt wie in Lichtwerk ohne Halation. Für den direkten Vergleich am Restaurantclip bei 00:02 unter **Schein** die Halation auf 50 % setzen, die Farbe ganz nach links ziehen und 12 px Radius wählen. Lichtschein und Halation können getrennt dosiert werden.

Bei sechs 1600 Pixel breiten Vergleichsbildern aus drei Clips wichen die RGB-Kanäle höchstens um eine 16-Bit-Stufe von Lichtwerk ab. Die beiden direkten Halation-Tests waren pixelgleich. Der Vergleich gilt für diese Einstellungen. Atelier behält seine eigenen Tonkurven, die weichen Lichter, den Fotoabgleich und die zusätzliche Regelung der Lichtschwelle und Streuweite.

## Trackpad und Drehregler

Streiche mit zwei Fingern über die Lookleiste. Die Kacheln folgen der Bewegung und laufen mit dem Schwung des Trackpads aus. Du kannst horizontal oder vertikal streichen. Ein Klick wählt den Look. Beim Scrollen bleibt die Vorschau unverändert.

Ziehe einen Drehknopf nach oben oder rechts, um einen Wert zu erhöhen. Nach unten oder links wird er kleiner. Halte ⇧ zum Feinabgleich, auch während du drehst. Der kleine Punkt markiert die Vorgabe. Ein Doppelklick stellt sie wieder her. Auf unterstützten Trackpads gibt es haptische Rückmeldungen an der Vorgabe, den Grenzen und bei Zehntelschritten. Unter **Ansicht → Trackpad-Feedback** kannst du sie abschalten. Die Schiebespur neben dem Drehknopf kannst du weiterhin direkt anklicken.

## Licht und Detail

- **Licht** zeigt die Helligkeitsverteilung. Ziehe links für Tiefen und rechts für Lichter einen Punkt nach oben oder unten. „Weiche Lichter“ senkt helle Spitzen sanft ab, auch auf Schnee. Bereits verlorene Zeichnung in ausgebrannten Stellen lässt sich damit nicht zurückholen.
- **[Farbe](app-farbe.jpg)** steuert Wärme und Tönung auf zwei Achsen. Die Richtung steht auch in Worten am Feld. „Hauttöne schützen“ erkennt warme Farben und kann etwa Holz mit erfassen. Ein Referenzfoto überträgt Helligkeitsverteilung und Farbstimmung. Wähle dafür ein ähnlich beleuchtetes Motiv.
- **[Schein](app-schein.jpg)** zeigt die Farbwahl von Rot bis Gold und die Stärke des Leuchtens. Ziehe im Feld nach oben für einen stärkeren Farbrand und quer von Rot nach Gold. Die Lichtschwelle bestimmt, welche hellen Flächen strahlen. „Lichtschein“ streut leicht warmes Licht mit einem engen Kern und einem weiten Saum. Anders als bei klassischer Diffusion bleibt das Grundbild scharf. Mit „Streuweite“ stellst du die Ausdehnung ein.
- **[Textur](app-textur.jpg)** zeigt ein Muster mit unterschiedlich feinem Korn. Ziehe hoch für mehr Korn und nach rechts für gröberes Korn. Unter „Schärfe“ wird das Bild links von der Mitte weicher und rechts davon schärfer. Der Lichtschein bleibt davon unabhängig.
- **Lupe** zeigt im jeweiligen Feld einen vergrößerten Ausschnitt des Clips. Ein Rechtsklick ins große Bild wählt eine eigene Stelle. Bei „Textur“ bleibst du im Kornfeld, sonst öffnet sich „Schein“. „Zurück zum Feld“ hebt die Auswahl auf.

## Vergleichen und zurücksetzen

Halte im eingepassten Bild in der Ansicht „Look“ die Maustaste für die neutrale Entwicklung gedrückt. In „Teilen“ verschiebst du die Trennlinie. Die Anzeige unter den Werkzeugen schätzt die Lichtfarbe und zeigt den Anteil fast schwarzer Pixel und sehr heller Einzelkanäle. Beim Zeigen auf ein Werkzeug erscheint dort eine Erklärung.

| Bedienung | Wirkung |
|---|---|
| ⌥ über einem Werkzeug halten | Dessen Wirkung in der Vorschau ausblenden. Bei Radius und Schwelle wird der zugehörige Schein ausgeblendet. |
| ⇧ beim Ansetzen halten und ziehen | Feinjustierung mit einem Fünftel der normalen Geschwindigkeit |
| Doppelklick | Vorgabe des aktuellen Looks wiederherstellen, bei einem Feld beide Achsen |
| ⌘R | Alle Einstellungen des aktuellen Looks zurücksetzen |
| Leertaste | Start oder Pause |
| ← und → | Look wechseln |
| ↑ und ↓ | Clip wechseln |
| ⌥← und ⌥→ | Ungefähr ein Quellbild springen |
| V oder ⌘1, ⌘2, ⌘3 | Vergleich umschalten oder Look, Vergleich, Neutral wählen |
| G oder ⌘G | Graustufen in der Vorschau |
| ⌘0 | Originalpixel oder Einpassen, im Zoom das Bild ziehen |
| ⌘C, ⌘V | Look und Einstellungen innerhalb der App übertragen. Das Eingangsprofil bleibt erhalten. Der Fotoabgleich wird entfernt. |
| ⌘Z, ⇧⌘Z | Rückgängig oder wiederholen |
| ⌘O, ⌘E | Video öffnen oder aktiven Clip exportieren |
| ⇧⌘E | Alle geladenen Clips mit ihren jeweiligen Einstellungen exportieren |

## Projekte

Projekte liegen als Ordner unter **Filme → Lichtwerk**:

```
Lichtwerk/
  Hochzeit Müller/
    Hochzeit Müller.lichtwerk   Projektdatei: Clips, Exportauswahl und die Einstellungen jedes Clips
    Clips/                      Verweise auf die Originalvideos, die selbst bleiben, wo sie sind
    Exporte/                    Hier schlägt Atelier beim Export als Ziel vor
```

Ein Doppelklick auf die `.lichtwerk`-Datei öffnet das Projekt in Atelier, ebenso das Ziehen des Projektordners ins Fenster. Liegt der Ordner woanders, etwa auf einer externen Platte, wird er nach Lichtwerk kopiert und dort geöffnet. Weil die Projektdatei die Einstellungen der Clips mitführt, kommen diese auf einem anderen Mac mit, solange die Videos unter demselben Pfad liegen. Umbenennen benennt den Ordner um. Löschen legt den ganzen Projektordner samt „Exporte“ in den Papierkorb, die Originalvideos bleiben unberührt. Projekte aus der vorigen Version werden beim ersten Start automatisch in Ordner übernommen.

Oben in der Clipspalte steht das aktuelle Projekt. Ein Klick darauf oder das Menü **Projekte** wechselt das Projekt oder legt eins an, benennt es um, löscht es oder zeigt den Projektordner im Finder. Jedes Projekt merkt sich seine Clips und die Exportauswahl und lädt beides beim Wechsel und beim nächsten Start wieder. Clips, die inzwischen verschoben oder gelöscht wurden, fallen dabei heraus.

Fährst du über einen Clip, erscheint oben rechts ein Kreis. Ein Klick darauf oder ⇧-Klick auf den Clip wählt ihn für den Export aus. Über der Liste steht dann zum Beispiel „2 ausgewählt“, das × hebt die Auswahl auf. Sind Clips ausgewählt, exportieren der Pfeil neben **Export** und ⇧⌘E nur diese Auswahl.

**Fotos** öffnen sich wie Clips. DNG und andere RAW-Formate über die RAW-Engine von macOS, dazu JPEG, HEIC, TIFF und PNG. Bei RAW-Fotos kommt der Reiter „RAW“ dazu: Farbtemperatur in Kelvin ab dem Aufnahmewert, Grün bis Magenta, RAW-Belichtung, Lichter retten (nutzt die Reserven über Weiß), Rauschminderung, Farbrauschen und Feinzeichnung. Danach wirken alle Looks und Regler wie beim Video. Die Vorschau arbeitet mit 4096 Pixeln an der langen Seite. Der Export entwickelt in voller Auflösung, als JPEG, HEIC (10 Bit) oder TIFF (16 Bit), in sRGB und mit den Aufnahmedaten. Ein 50-MP-DNG der Oppo Find X9 Ultra braucht dafür 1–2 s.

Ein Rechtsklick auf einen Clip öffnet weitere Befehle: Öffnen, Auswählen, Exportieren, kopierten Look einfügen, im Finder zeigen, alle auswählen, zu einem anderen Projekt hinzufügen und aus dem Projekt entfernen. Ist der Clip ausgewählt, gelten die Befehle wie im Finder für die ganze Auswahl.

## Dateien und Export

Atelier speichert Einstellungen und Position lokal pro Clip. Beim erneuten Öffnen sucht es nach Dateipfad, Größe und Änderungszeit. Nach einem Verschieben oder Umbenennen wird der Clip wie eine neue Datei behandelt. 1.3 kann Einstellungen aus älteren Versionen übernehmen. Werte, die genau der alten Vorgabe entsprechen, erhalten beim Einlesen die neue Vorgabe. Individuell abweichende Werte bleiben als Zahlen erhalten. Die stärkere Wirkung der Effekte verändert das Bild auch bei gleicher Zahl. Frühere Versionen und ihre Speicherstände bleiben separat.

Für die getesteten OPPO-Dateien wertet die App BT.2020-Primärfarben mit BT.709-Transfer als O-Log2. Sonst nimmt sie Rec.709 an. Bei anderer Herkunft oben rechts prüfen und bei Bedarf auf O-Log, O-Log2 oder Rec.709 wechseln. HLG und PQ werden automatisch erkannt.

**Export → SDR** schreibt den aktiven Clip als neue HEVC-Main-10-MOV in Rec.709 mit der ausgerichteten Originalauflösung und der ersten kompatiblen Originaltonspur. Vergleich, Graustufen, Lupe, Zoom und Stummschaltung betreffen nur die Ansicht. Beim Abspielen rechnet die GPU jedes Bild in voller Auflösung mit Korn und Halation, dieselben Pixel wie im Export. Für feines Korn auf 1 : 1 schalten. Auch das Standbild rechnet die GPU. Nur beim Ziehen eines Reglers bleibt die Vorschau auf 1050 Pixel an der langen Seite begrenzt.

Über den Pfeil neben **Export** oder ⇧⌘E wählst du einen Zielordner für alle geladenen Clips. Vorhandene Namen bekommen eine laufende Nummer. Ein Abbruch lässt fertige Videos bestehen. Die Restzeit schätzt die App anhand der bisher gerenderten Bildfläche.


## Neubau

Siehe [README](../README.md#selbst-bauen).
