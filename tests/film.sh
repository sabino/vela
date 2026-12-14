#!/bin/bash
# Verify lengths, picture colours and tone frequencies with independent decoders.
set -euo pipefail
cd "$(dirname "$0")/.."
b="$PWD/devices/a5/build/mini/host"
m="$PWD/devices/a5/tools/desktop/mini"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc -Os -I"$b" -I"$m" tests/film.c "$b"/{layer-shell,foreign,xdg-shell}.c -o "$tmp/film" \
  $(pkg-config --cflags --libs pangocairo fontconfig wayland-client xkbcommon json-c gio-2.0 libcurl) -lm
cd "$tmp"
ln -s film test-feed
./film
./film portrait
./film landscape 30
./film portrait 30
python3 - <<'PY'
from pathlib import Path
import json,struct,subprocess
sizes=set()
for file in Path(".").glob("film-*/*.avi"):
    info=json.loads(subprocess.check_output(["ffprobe","-v","error","-count_frames","-show_streams","-of","json",file]))
    video,audio=info["streams"]
    fps=int(video["r_frame_rate"].split("/")[0])
    assert fps in (15,30) and video["codec_name"]=="mjpeg" and video["r_frame_rate"]==f"{fps}/1"
    assert int(video["nb_read_frames"])==4*fps and float(video["duration"])==4
    assert audio["codec_name"]=="pcm_s16le" and int(audio["sample_rate"])==24000 and audio["channels"]==1
    sizes.add((video["width"],video["height"],fps))
    def decode(*args):
        return subprocess.check_output(["ffmpeg","-loglevel","error","-threads","1","-i",file,"-threads","1",*args,"pipe:1"])
    sound=struct.unpack("<96000h",decode("-vn","-f","s16le"))
    rgb=decode("-an","-vf","crop=8:8,scale=1:1","-pix_fmt","rgb24","-f","rawvideo")
    assert len(rgb)==12*fps
    transitions=[]
    for j in range(4):
        samples=sound[j*24000:(j+1)*24000]
        freq=sum(a<0<=b for a,b in zip(samples,samples[1:]))
        assert abs(freq-[440,660,880][j%3])<=1
        idx=next(i for i in range(max(0,j*fps-3),j*fps+4) if rgb[3*i+j%3]>190)
        assert abs(idx-j*fps)<=2, (idx,j)
        transitions.append(idx)
    print("PASS",video["width"],"x",video["height"],4*fps,"MJPEG frames, 96,000 decoded samples, colour transitions",transitions)
assert sizes=={(480,640,15),(640,480,15),(480,640,30),(640,480,30)}
PY
