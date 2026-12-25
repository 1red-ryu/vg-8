#!/bin/sh
# pointer_test on both units, some patches side by side: run_pointer.sh [patches...]
cd "$(dirname "$0")/.." && t=$(mktemp -d); [ $# = 0 ] && set -- 0 7 11 45 58 63
for p in "$@"; do timeout 120 build/Release/pointer_test.exe firmware $p $p > "$t/a$p" & timeout 120 build/Release/pointer_test.exe firmware/ex $p $p > "$t/b$p" & done; wait
grep -h "PASS\|fields pressed" "$t"/*; for u in a b; do echo "== $u"; cat "$t"/$u* | grep "^FAIL" | sed "s/patch [0-9]* //" | sort | uniq -c | sort -rn | head -40; done
