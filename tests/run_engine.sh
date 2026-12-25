#!/bin/sh
# all parts of engine_test side by side: run_engine.sh [firmware dir]
cd "$(dirname "$0")/.." && fw=${1:-firmware} && t=$(mktemp -d) && for n in 1 2 3 4 5 6 7 8 9 10 11; do build/Release/engine_test.exe "$fw" $n > "$t/$n" 2>&1 & done; wait; cat "$t"/* | grep -v " 0 failed\|^0 failed"; ! cat "$t"/* | grep -q "FAIL\|[1-9] failed"
