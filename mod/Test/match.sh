#!/bin/sh
# mod_match for every type and four settings on both units
cd "$(dirname "$0")/../.." && t=$(mktemp -d)
for k in 1 2 3 4 5 6; do for s in 0 1 2 3; do build/Release/mod_match.exe firmware $k $s > "$t/a$k$s" 2>&1 & done; done; wait
for k in 1 2 3 4 5 6 8; do for s in 0 1 2 3; do build/Release/mod_match.exe firmware/ex $k $s > "$t/b$k$s" 2>&1 & done; done; wait
cat "$t"/* | grep -v "^PASS"; echo "$(cat "$t"/* | grep -c "^PASS") of $(ls "$t" | wc -l) pass"
