#!/bin/sh
# all parts of ModCheck, side by side except the one that measures load
cd "$(dirname "$0")/.." && V="${1:-build/VG8Mod_artefacts/Release/VST3/VG-8 Mod.vst3}" && t=$(mktemp -d) && H=build/ModCheck_artefacts/Release/ModCheck.exe
export VG8_LOOK_FILE="$(cygpath -m "$t")/look.ini"
for n in list rates blocks latency clicks state layouts fuzz; do timeout 90 $H "$V" $n > "$t/$n" 2>&1 || echo "exit code not 0 in $n" >> "$t/$n" & done; (timeout 60 python ../plugin/Test/hidden.py $H "$V" gui > "$t/gui" 2>&1) & wait
timeout 60 $H "$V" load > "$t/load" 2>&1
for n in list rates blocks latency clicks state layouts fuzz gui load; do echo "== $n"; cat "$t/$n"; done
! grep -q "FAIL\|exit code not 0\|timeout" "$t"/*
