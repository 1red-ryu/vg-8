#!/bin/sh
# every control of every module on both units, side by side
cd "$(dirname "$0")/../.." && t=$(mktemp -d)
for u in firmware firmware/ex; do for m in cosm pitch pedal amp pickup body synth delay reverb eq noise; do echo "$u $m"; done; done |
	T=$t xargs -P 10 -L 1 sh -c 'timeout 100 build/Release/defs_test.exe $0 $1 > "$T/$1-$(basename $0)" 2>&1 || echo "exit code not 0 in $1 $0" >> "$T/$1-$(basename $0)"'
cat "$t"/*
[ "$(cat "$t"/* | grep -c '^PASS')" = 22 ] && ! grep -q "FAIL\|exit code not 0" "$t"/*
