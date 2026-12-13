#!/bin/bash
# Runs develop.comp on a real GLES 3.1 driver on the Mac (ANGLE + SwiftShader from VS Code or Chrome's Electron libs):
# blur scan vs CPU, YUV round trip with rotation, and six looks vs the Mac app's CPU path on a real Oppo frame.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; root="$here/../.."
work="$(mktemp -d)"; trap 'rm -rf "$work"' EXIT
libs="/Applications/Visual Studio Code.app/Contents/Frameworks/Electron Framework.framework/Versions/A/Libraries"
cp "$libs"/{libEGL.dylib,libGLESv2.dylib,libvk_swiftshader.dylib,vk_swiftshader_icd.json} "$work/"
clang -O1 -w -o "$work/gltest" "$here/gltest.c"; clang -O1 -w -o "$work/parity" "$here/parity.c"
assets="$here/../app/src/main/assets"
(cd "$work" && ./gltest "$assets/develop.comp")
clip="${1:?Pfad zu einem O-Log2-Clip angeben}"
cp -R "$root/Lichtwerk Atelier 2.app" "$work/R.app"
(cd "$root" && source Atelier/flags.sh && clang++ "${flags[@]}" "$here/ref.mm" obj/atelier.tables -o "$work/R.app/Contents/MacOS/ref")
mkdir "$work/out"; "$work/R.app/Contents/MacOS/ref" "$clip" "$work/out" >/dev/null
(cd "$work" && ./parity "$assets" out/*.bin)
