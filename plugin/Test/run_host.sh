#!/bin/sh
# all parts of HostCheck, side by side except the ones that measure load
cd "$(dirname "$0")/../.." && V="${1:-plugin/build/VG8_artefacts/Release/VST3/VG-8.vst3}" && t=$(mktemp -d) && H=plugin/build/HostCheck_artefacts/Release/HostCheck.exe
export VG8_LOOK_FILE="$(cygpath -m "$t")/look.ini"      # not the look and the wear of the user
for n in list modes notes switches units state offline midi layouts fuzz; do timeout 100 $H "$V" $n > "$t/$n" 2>&1 || echo "exit code not 0 in $n" >> "$t/$n" & done; (timeout 60 python plugin/Test/hidden.py $H "$V" gui > "$t/gui" 2>&1) & wait
for n in rates many; do timeout 100 $H "$V" $n > "$t/$n" 2>&1 || echo "exit code not 0 in $n" >> "$t/$n"; done
for n in list rates modes notes switches units state offline many midi layouts fuzz gui; do echo "== $n"; cat "$t/$n"; done
! grep -q "FAIL\|exit code not 0\|timeout" "$t"/*
