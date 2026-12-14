#!/bin/bash
# Run after building the app. The test only creates files in a new temporary directory.
set -euo pipefail
cd "$(dirname "$0")/.."
app="${ATELIER_OUTPUT:-Lichtwerk Atelier 2.4.app}/Contents/MacOS/Atelier"
work="$(mktemp -d)"
echo "$work"
clip="${1:-$work/source.mp4}"
if [[ $# == 0 ]]; then
  ffmpeg -loglevel error -f lavfi -i testsrc2=size=1280x720:duration=3:rate=24 -c:v libx264 "$clip"
fi
ffmpeg -loglevel error -i "$clip" -frames:v 1 "$work/base.jpg"
"$app" --bench "$clip" "$work/camera" "Goldene Stunde" 1 --camera
"$app" --bench "$clip" "$work/mobile" "Goldene Stunde" 1 --mobile
"$app" --bench "$clip" "$work/chat" "Goldene Stunde" 1 --chat
"$app" --bench "$clip" "$work/video" "Goldene Stunde" 1 --hdr
"$app" --bench "$clip" "$work/sdr" "Goldene Stunde" 1
"$app" --bench "$work/base.jpg" "$work/photo" "Goldene Stunde" 1 --hdr
python3 - "$work" <<'PY'
import json, pathlib, subprocess, sys
root = pathlib.Path(sys.argv[1])
def video(name):
    streams = json.loads(subprocess.check_output([
        'ffprobe','-v','error','-select_streams','v:0','-show_streams','-of','json',root/name
    ]))['streams']
    return streams[0]
h = video('video-1.mp4')
s = video('sdr-1.mov')
camera = video('camera-1.mp4')
assert camera['nb_frames']==h['nb_frames'] and camera['color_transfer']=='arib-std-b67'
assert camera['profile']=='Main 10' and camera['color_primaries']=='bt2020'
if any(d.get('dv_profile')==8 for d in camera.get('side_data_list',[])):
    with (root/'camera-1.mp4').open('rb') as f:
        assert b'dby1' in f.read(28)
mobile = video('mobile-1.mp4')
chat = video('chat-1.mp4')
assert mobile['color_transfer']=='arib-std-b67' and mobile['profile']=='Main 10'
assert not any('dv_profile' in d for d in mobile.get('side_data_list',[]))
assert chat['codec_name']=='h264' and chat['pix_fmt']=='yuv420p' and chat['color_transfer']=='bt709'
assert mobile['nb_frames']==chat['nb_frames']==h['nb_frames']
assert all(h[k] == s[k] for k in ('width','height','nb_frames'))
assert h['profile'] == 'Main 10' and h['pix_fmt'] == 'yuv420p10le'
assert (h['color_space'],h['color_primaries'],h['color_transfer']) == ('bt2020nc','bt2020','arib-std-b67')
assert s['color_transfer'] == 'bt709'
dv = next((d for d in h.get('side_data_list',[]) if 'dv_profile' in d), None)
if dv:
    assert dv['dv_profile'] == 8 and dv['dv_bl_signal_compatibility_id'] == 4 and dv['rpu_present_flag']
    hevc = subprocess.check_output(['ffmpeg','-v','error','-i',root/'video-1.mp4','-map','0:v:0',
                                    '-c','copy','-bsf:v','hevc_mp4toannexb','-f','hevc','-'])
    assert hevc.count(b'\x00\x00\x01\x7c\x01') == int(h['nb_frames'])
    print('Dolby Vision 8.4 with per-frame metadata')
jpg = (root/'photo-1.jpg').read_bytes()
assert jpg.count(b'urn:iso:std:iso:ts:21496:-1') >= 2
print('HLG, SDR and ISO gain map verified')
PY
"$app" --gpu-check "$work/video-1.mp4" --hdr
