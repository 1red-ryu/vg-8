#!/bin/sh
# run.sh <guitar.wav> <new folder> : all module plugins in the test host, twelve at a time; windows on a hidden desktop
cd "$(dirname "$0")/.." && mkdir -p "$2" || exit 2
export H=build2/ModuleCheck_artefacts/Release/ModuleCheck.exe G="$1" O="$2"
export VG8_LOOK_FILE="$(cygpath -m "$PWD/$2" 2>/dev/null)"; case "$2" in /*|?:*) VG8_LOOK_FILE="$(cygpath -m "$2")";; esac; VG8_LOOK_FILE="$VG8_LOOK_FILE/look.ini"
for m in cosm pitch pedal amp pickup body synth delay reverb eq noise; do for n in sound basics state fuzz gui; do echo "$m $n"; done; done |
	xargs -P 12 -L 1 sh -c 'V=$(ls -d build2/VG8_$0_artefacts/Release/VST3/*.vst3); if [ $1 = gui ]; then timeout 60 python ../plugin/Test/hidden.py $H "$V" gui "$G"; else timeout 170 $H "$V" $1 "$G"; fi > "$O/$0-$1.txt" 2>&1 || echo "exit code $? in $0 $1" >> "$O/$0-$1.txt"'
for m in cosm synth reverb; do $H "$(ls -d build2/VG8_${m}_artefacts/Release/VST3/*.vst3)" load "$G" > "$O/$m-load.txt" 2>&1; done
echo "$(cat "$O"/*.txt | grep -c ^PASS) passed"
! grep -h "FAIL\|exit code" "$O"/*.txt
