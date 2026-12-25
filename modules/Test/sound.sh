#!/bin/sh
# sound.sh <guitar.wav> <new folder for the results> : every knob of every module on both units, judged by its sound
cd "$(dirname "$0")/../.." && mkdir -p "$2" || exit 2
ffmpeg -v error -y -i "$1" -t 5 -ac 1 -ar 32000 -f f32le "$2/guitar.f32" || exit 2
for u in firmware firmware/ex; do for m in cosm:3 pitch:4 pedal:3 amp:5 pickup:2 body:4 synth:7 delay:1 reverb:1 eq:1 noise:1; do k=${m#*:}; for i in $(seq 0 $((k-1))); do echo "$u ${m%:*} $i $k"; done; done; done |
	G="$2/guitar.f32" O="$2" xargs -P 12 -L 1 sh -c 'timeout 150 build/Release/sound_test.exe $0 $1 "$G" $2 $3 > "$O/$1-$(basename $0)-$2.txt" 2>&1 || echo "exit code $? in $0 $1 $2" >> "$O/$1-$(basename $0)-$2.txt"'
echo "$(cat "$2"/*.txt | grep -c '^ok') ok"
cat "$2"/*.txt | grep "LOOK\|exit code [^1]\|opcodes [1-9]"
