#!/bin/sh
# render_all.sh <folder for the renders> : textures, all renders (about 3 minutes on an RTX 5080), and the pictures for the plugins in assets/
cd "$(dirname "$0")"; B="${BLENDER:-/c/Program Files/Blender Foundation/Blender 5.2/blender.exe}"; P="${PY:-python}"; O="$1"; mkdir -p "$O" assets; $P sign.py
for l in w0 w1 w2 w3; do for v in classic mouse pedals module; do $P textures.py $v $l & done; wait; done      # each takes 1.5 GB
r() { "$B" -b --factory-startup -P scene.py -- $1 $2 "$O" 200 2 $3 > "$O/log-$1-$2.txt" 2>&1; }
(r classic w0 up,down; r classic w1 up,down,glow,dial) & (r classic w2 up,down; r classic w3 up,down; r mouse w3 up,down) & (r mouse w0 up,down; r mouse w1 up,down,glow; r mouse w2 up,down) & (for l in w0 w1 w2 w3; do r module $l up; r pedals $l up,down; done) & wait
for v in classic mouse pedals module; do $P post.py "$O" assets $v & done; wait
