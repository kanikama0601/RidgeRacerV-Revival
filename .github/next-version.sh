#!/bin/bash
# Reads the existing tags from standard input, one per line, and prints the next
# one. Stable: v0.10, v0.11 ... Beta of the coming version: v0.11-beta.1, .2 ...
#   next-version.sh stable|beta
set -euo pipefail
tags=$(cat)
last=$(grep -E '^v[0-9]{1,2}\.[0-9]{2}$' <<< "$tags" | sort -V | tail -n 1 || true)
if [[ -z $last ]]; then
  next=v0.10
else
  major=${last#v}; minor=${major#*.}; major=${major%.*}
  n=$((10#$major * 100 + 10#$minor + 1))
  next=$(printf 'v%d.%02d' $((n / 100)) $((n % 100)))
fi
if [[ $1 == beta ]]; then
  beta=$(sed -nE "s/^${next/./\\.}-beta\.([0-9]+)$/\1/p" <<< "$tags" | sort -n | tail -n 1)
  next=$next-beta.$((${beta:-0} + 1))
fi
echo "$next"
