#!/bin/bash
# Reads the existing tags from standard input, one per line, and prints the next
# one. Each beta is 0.10 above the last release: v0.20-beta, v0.30-beta ...
# A stable release takes the number of the beta before it: v0.30-beta, then v0.30.
#   next-version.sh stable|beta
set -euo pipefail
tags=$(cat)
last=$(sed -nE 's/^v([0-9]{1,2}\.[0-9]{2})(-beta(\.[0-9]+)?)?$/\1/p' <<< "$tags" | sort -t . -k 1,1n -k 2,2n | tail -n 1)
last=${last:-0.00}
n=$((10#${last%.*} * 100 + 10#${last#*.}))
if [[ $1 == beta || $n == 0 ]] || grep -qxF "v$last" <<< "$tags"; then
  n=$(((n / 10 + 1) * 10))
fi
next=$(printf 'v%d.%02d' $((n / 100)) $((n % 100)))
if [[ $1 == beta ]]; then next=$next-beta; fi
echo "$next"
