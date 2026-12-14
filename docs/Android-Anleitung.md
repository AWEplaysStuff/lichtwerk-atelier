# Lichtwerk Atelier für Android · Anleitung

Die Installationsdatei liegt unter [Releases](../../../releases/latest).

Die früheren Gerätetests liefen auf dem OPPO Find X9 Ultra. Die neuen Exportprofile wurden auf dem Mac geprüft.

## HDR und Versand

Unter **Export** bleiben SDR und HDR getrennt wählbar. Ab Version 1.6 zeigt Atelier Fotos und Videos automatisch in HDR, wenn Display und Grafiktreiber eine 10-Bit-Vorschau mit BT.2020 und HLG oder PQ unterstützen. Dann steht **HDR** in der Formatzeile. Andernfalls bleibt die Vorschau in SDR. Die Videovorschau verwendet die Helligkeitskurve von **Kamera HDR**.

Tippe im Hochformat erneut auf den aktiven Reiter **Looks**, um die Leiste ein- oder auszuklappen. Beim Fortsetzen der Wiedergabe verwendet die App den laufenden Decoder, solange er zum sichtbaren Bild passt.

- **Kamera HDR** erzeugt eine einzelne MP4 für Galerie und Versand. Wie bei der OPPO-Referenz bleiben die kodierte Auflösung und der Drehhinweis der Kamera erhalten. Das Profil verwendet 10-Bit-HEVC mit HLG und bei passendem Encoder Dolby Vision 8.4. Nur bei SDR und Log werden die Mitteltöne leicht angehoben. Die Darstellung nach einer Umwandlung durch einen Messenger hängt von dessen Verarbeitung ab.
- **HDR · Handy** hebt die Mitteltöne an und speichert 10-Bit-HEVC mit BT.2020 und HLG ohne Dolby-Vision-Metadaten. Die Galerie bestimmt, wann das Display auf HDR umschaltet.
- **Dolby Vision 8.4** nutzt HLG als Basissignal. Die Verfügbarkeit hängt vom Encoder ab. Die App rechnet HLG und PQ vor dem Look in den Arbeitsfarbraum um und erzeugt das HDR-Signal nach der Bearbeitung neu.
- **WhatsApp · SDR** erzeugt eine H.264-Kopie in Rec.709 für die direkte Wiedergabe im Chat. Um HDR zu erhalten, die HDR-Datei als Dokument oder im ZIP-Archiv senden und in der Galerie öffnen.
- **HDR-Fotos** enthalten ein SDR-JPEG und eine Helligkeitskarte. Dafür sind Android 14 oder macOS 15 erforderlich. Bei Android entfällt im HDR-JPEG die nachträgliche EXIF-Kopie.

## Bedienung

- Ziehe zwei Finger auseinander, um die Vorschau bis zu sechsfach zu vergrößern. Ein Doppeltipp wechselt zwischen zweifacher Vergrößerung und Gesamtbild. Ziehe mit einem Finger, um den Ausschnitt zu verschieben.
- Ziehe am Filmstreifen, um eine Videostelle anzusteuern. Bewege den Finger beim Ziehen weiter über oder unter die Leiste, um die Position feiner einzustellen. Tippe auf die Zeit, um zwischen Spielzeit und Restzeit zu wechseln.
- Unter **Looks** stehen bei ausreichendem Platz **Alle**, **Stimmungen** und **Filmprofile** zur Wahl. Ein Tipp auf den Looknamen über den Vorschaubildern öffnet die vollständige Liste.
- Ziehe einen Regler horizontal, um den aktuellen Wert zu ändern. Mit größerem vertikalem Abstand zum Regler wird die Einstellung feiner. Tippe auf den Zahlenwert für die direkte Eingabe oder doppelt auf den Namen, um den Ausgangswert des Looks wiederherzustellen. **XY-Feld** blendet das zweidimensionale Werkzeug ein.

- **Öffnen** lädt ein Video oder Foto über die Android-Dateiauswahl. Ein Tipp auf den Dateinamen zeigt zuletzt geöffnete Dateien. Die Galerie kann Dateien auch mit Atelier teilen.
- Unter **Looks** horizontal über die Vorschauen streichen. Ein Tipp wählt den Look. Die Stärke mischt die Farbtransformation. Korn, Halation und Vignette bleiben separat regelbar.
- **Licht**, **Farbe**, **Schein** und **Textur** verbinden je zwei Regler in einem Feld. Bei Schein steuert die Höhe die Halation und die horizontale Position den Farbton von Rot bis Gold. Alle Werte haben eigene Regler. Nach oben wischen zeigt weitere Werkzeuge. Ein Doppeltipp auf den Reglernamen stellt die Vorgabe wieder her.
- Neben dem Looknamen stehen Rückgängig, Wiederholen und Zurücksetzen. Das Zurücksetzen lässt die Eingangsentwicklung eines Fotos erhalten.
- **Vergleich** teilt das Bild. Ziehe die Grenze quer durch die Vorschau. Ein Doppeltipp zentriert die Grenze. Halte in der normalen Ansicht das Bild gedrückt, um die neutrale Entwicklung zu sehen. Bei Videos zeigt **1:1** einen verschiebbaren Ausschnitt in Originalauflösung.
- Tippe auf die Formatzeile, um bei Bedarf zwischen O-Log2, O-Log und Rec.709 zu wechseln. Die Automatik nimmt BT.2020 mit SDR-Transfer als Hinweis auf O-Log2. HLG und PQ werden automatisch erkannt.
- **Export** schreibt eine neue Datei unter Movies/Lichtwerk oder Pictures/Lichtwerk. A/B, Grau, Zoom und Stummschaltung betreffen nur die Vorschau. Die App während des Exports geöffnet lassen. Es gibt keinen separaten Hintergrunddienst.

## Verarbeitung und Tests

Auf dem OPPO liefert der Hardwaredecoder YUV über eine SurfaceTexture direkt an die GPU. Der Shader übernimmt die Farbraumkonvertierung. Bei fehlender Erweiterung steht die bisherige Pufferübergabe bereit. Der HEVC-Encoder bekommt auf dem Testgerät P010 mit 10 Bit. Für Geräte ohne passenden Encoder gibt es einen 8-Bit-Pfad. Fotos werden vom Android-Systemdecoder entwickelt und als JPEG gespeichert. DNG und sehr große Fotos sind auf diesem Telefon noch nicht verifiziert.

Der Bau verwendet JDK 21, Gradle 9.9.1 und Android SDK 36. Im Verzeichnis Android erzeugt `gradle :app:assembleRelease` die Datei app/build/outputs/apk/release/app-release.apk.

Die Instrumentierung liegt ausschließlich unter src/debug. Für einen erneuten Test einen Clip in der Debug-Version öffnen, die Einstellungen speichern und `adb shell am instrument -w de.lichtwerk.atelier/.DeviceCheck` ausführen. Dabei entsteht eine neue MP4 oder ein JPEG. Mit `-e stop 10` vor dem Paketnamen lässt sich ein Abbruch nach rund zehn Prozent prüfen. Die zusätzliche Geräteprüfung in test/Inspect.java zählt die Pakete und bildet die Prüfsumme der AAC-Nutzlast. Der separate Test test/gpu-test.sh nutzt SwiftShader auf dem Mac.
