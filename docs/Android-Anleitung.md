# Lichtwerk Atelier für Android · Anleitung

Die Installationsdatei liegt unter [Releases](../../../releases/latest).

Getestet auf dem OPPO Find X9 Ultra CPH2841 mit Adreno 840.

## Bedienung

- **Öffnen** lädt ein Video oder Foto über die Android-Dateiauswahl. Ein Tipp auf den Dateinamen zeigt zuletzt geöffnete Dateien. Die Galerie kann Dateien auch mit Atelier teilen.
- Unter **Looks** horizontal über die Vorschauen streichen. Ein Tipp wählt den Look. Die Stärke mischt die Farbtransformation. Korn, Halation und Vignette bleiben separat regelbar.
- **Licht**, **Farbe**, **Schein** und **Textur** verbinden je zwei Regler in einem Feld. Bei Schein steuert die Höhe die Halation und die horizontale Position den Farbton von Rot bis Gold. Alle Werte haben eigene Regler. Nach oben wischen zeigt weitere Werkzeuge. Ein Doppeltipp auf den Reglernamen stellt die Vorgabe wieder her.
- Neben dem Looknamen stehen Rückgängig, Wiederholen und Zurücksetzen. Das Zurücksetzen lässt die Eingangsentwicklung eines Fotos erhalten.
- **A | B** teilt das Bild. Ziehe die Grenze quer durch die Vorschau. In der Ansicht **Look** zeigt Gedrückthalten kurz die neutrale Entwicklung. **1 : 1** zeigt einen verschiebbaren Ausschnitt. **Groß** blendet die Werkzeuge aus, bei Breitbildvideos im Querformat. Mit × oder der Zurück-Geste geht es zurück.
- Tippe auf die Formatzeile, um bei Bedarf zwischen O-Log2, O-Log und Rec.709 zu wechseln. Die Automatik nimmt BT.2020 mit SDR-Transfer als Hinweis auf O-Log2. Für HLG und PQ gibt es keine eigene HDR-Entwicklung.
- **Export** schreibt eine neue Datei unter Movies/Lichtwerk oder Pictures/Lichtwerk. A/B, Grau, Zoom und Stummschaltung betreffen nur die Vorschau. Die App während des Exports geöffnet lassen. Es gibt keinen separaten Hintergrunddienst.

## Verarbeitung und Tests

Auf dem OPPO liefert der Hardwaredecoder YUV über eine SurfaceTexture direkt an die GPU. Der Shader übernimmt die Farbraumkonvertierung. Bei fehlender Erweiterung steht die bisherige Pufferübergabe bereit. Der HEVC-Encoder bekommt auf dem Testgerät P010 mit 10 Bit. Für Geräte ohne passenden Encoder gibt es einen 8-Bit-Pfad. Fotos werden vom Android-Systemdecoder entwickelt und als JPEG gespeichert. DNG und sehr große Fotos sind auf diesem Telefon noch nicht verifiziert.

Der Bau verwendet JDK 21, Gradle 9.9.1 und Android SDK 36. Im Verzeichnis Android erzeugt `gradle :app:assembleRelease` die Datei app/build/outputs/apk/release/app-release.apk.

Die Instrumentierung liegt ausschließlich unter src/debug. Für einen erneuten Test einen Clip in der Debug-Version öffnen, die Einstellungen speichern und `adb shell am instrument -w de.lichtwerk.atelier/.DeviceCheck` ausführen. Dabei entsteht eine neue MP4 oder ein JPEG. Mit `-e stop 10` vor dem Paketnamen lässt sich ein Abbruch nach rund zehn Prozent prüfen. Die zusätzliche Geräteprüfung in test/Inspect.java zählt die Pakete und bildet die Prüfsumme der AAC-Nutzlast. Der separate Test test/gpu-test.sh nutzt SwiftShader auf dem Mac.
