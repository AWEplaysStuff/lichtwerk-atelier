#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
source Atelier/flags.sh
app="${ATELIER_OUTPUT:-Lichtwerk Atelier 2.2.app}"
out="$app/Contents"
mkdir -p "$out/MacOS" "$out/Resources" obj
python3 Atelier/assets.py "$out/Resources"
sed '/^#include "hdr.h"$/{
r src/hdr.h
d
}' Atelier/Develop.metal > "$out/Resources/Develop.metal"
python3 - <<'PY'
import array
with open('obj/atelier-tables','wb') as out:
 for mode in [2,1]:
  a=array.array('f',(float(x) for l in open(f'Profile/o{mode}.cube') if len(l.split())==3 and l[0] in '0123456789-.' for x in l.split()))
  assert len(a)==65**3*3
  a.tofile(out)
PY
printf '.const\n.p2align 4\n.globl _tables\n_tables:\n.incbin "obj/atelier-tables"\n' | clang -x assembler -c - -o obj/atelier.tables
clang++ "${flags[@]}" Atelier/main.mm obj/atelier.tables -o "$out/MacOS/Atelier"
cat > "$out/Info.plist" <<'PLIST'
<plist version="1.0"><dict>
<key>CFBundleName</key><string>Lichtwerk Atelier</string>
<key>CFBundleIdentifier</key><string>de.lichtwerk.atelier.v13</string>
<key>CFBundleExecutable</key><string>Atelier</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>CFBundleShortVersionString</key><string>2.2</string>
<key>CFBundleVersion</key><string>22</string>
<key>CFBundleIconFile</key><string>Atelier.icns</string>
<key>NSHighResolutionCapable</key><true/>
<key>CFBundleDevelopmentRegion</key><string>de</string>
<key>CFBundleDocumentTypes</key><array><dict>
<key>CFBundleTypeName</key><string>Video</string>
<key>CFBundleTypeRole</key><string>Viewer</string>
<key>LSHandlerRank</key><string>Alternate</string>
<key>LSItemContentTypes</key><array><string>public.movie</string></array>
</dict><dict>
<key>CFBundleTypeName</key><string>Foto und RAW</string>
<key>CFBundleTypeRole</key><string>Viewer</string>
<key>LSHandlerRank</key><string>Alternate</string>
<key>LSItemContentTypes</key><array><string>public.image</string><string>public.camera-raw-image</string><string>com.adobe.raw-image</string></array>
</dict><dict>
<key>CFBundleTypeName</key><string>Lichtwerk-Projekt</string>
<key>CFBundleTypeRole</key><string>Editor</string>
<key>LSHandlerRank</key><string>Owner</string>
<key>LSItemContentTypes</key><array><string>de.lichtwerk.projekt</string></array>
</dict></array>
<key>UTExportedTypeDeclarations</key><array><dict>
<key>UTTypeIdentifier</key><string>de.lichtwerk.projekt</string>
<key>UTTypeDescription</key><string>Lichtwerk-Projekt</string>
<key>UTTypeConformsTo</key><array><string>public.json</string></array>
<key>UTTypeTagSpecification</key><dict><key>public.filename-extension</key><array><string>lichtwerk</string></array></dict>
</dict></array>
</dict></plist>
PLIST
if [[ ! -f "$out/Resources/Atelier.icns" || Atelier/icon.mm -nt "$out/Resources/Atelier.icns" ]]; then
mkdir -p obj/Atelier.iconset
clang++ "${flags[@]}" Atelier/icon.mm obj/atelier.tables -o obj/atelier-icon
obj/atelier-icon
iconutil -c icns obj/Atelier.iconset -o "$out/Resources/Atelier.icns"
fi
codesign --force --sign - "$app"
codesign --verify --strict "$app"
