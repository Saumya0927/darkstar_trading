#!/usr/bin/env bash
# Writes each golden input again and compares it with the committed file. ItchDay.in is cut from
# the full day, which only the development machine has
set -euo pipefail
cd "$(dirname "$0")/.."
golden=darkstar/messages/golden
again=$(mktemp -d)
trap 'rm -rf "$again"' EXIT
python3 -I scripts/mold_pack.py "$golden/ItchDay.in" "$again/MoldUdp64.in" > /dev/null
python3 -I scripts/soup_golden.py "$again/SoupBinTcp.in" > /dev/null
python3 -I scripts/ouch_golden.py "$again/Ouch.in" > /dev/null
for name in MoldUdp64 SoupBinTcp Ouch; do
    cmp "$golden/$name.in" "$again/$name.in"
done
echo "golden inputs match their scripts"
