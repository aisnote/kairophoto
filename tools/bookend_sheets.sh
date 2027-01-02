#!/usr/bin/env bash
# bookend_sheets.sh <kairophoto> <kairoframe> <out folder> <journey> <opening> <closing> <ending template> <lang> <size> [times of the opening] [times of the closing]
# Draws moments of a film's opening and closing for a made-up journey (tests/journeys): to be looked at after a change to
# bookends.js or bookends.cpp. <out>/<journey>-<opening>-<lang>-<size>.jpg (and -end.jpg)
set -e
X=$1; K=$2; OUT=$3; J=$4; OP=$5; CL=$6; END=$7; LANG_=$8; SIZE=$9; TO=${10:-0.4,1.5,2.4,3.35,3.75,3.95,4.5,5.4}; TC=${11:-0.3,0.9,1.6,2.1,2.9,3.4,5.5}
ROOT=$(cd "$(dirname "$0")/.." && pwd); N=$J-$OP-$LANG_-$SIZE; P=$OUT/$N; W=$(command -v cygpath >/dev/null && cygpath -w "$P" || echo "$P"); mkdir -p "$OUT/cat"; C=$(command -v cygpath >/dev/null && cygpath -w "$OUT/cat" || echo "$OUT/cat")
STYLE=poetic; [ "$END" = newyear ] && STYLE=newyear
"$X" journey --data "$C" --stops "$ROOT/tests/journeys/$J.json" --opening "$OP" --closing "$CL" --ending-style $STYLE --ending-template "$END" --lang "$LANG_" --size "$SIZE" --project "$W" >/dev/null
D=$(grep -o '"duration":[0-9.]*' "$P/assets/data.js" | head -1 | cut -d: -f2)
[ "$OP" = none ] || [ "$TO" = - ] || "$K" sheet "$P" --at "$TO" -o "$OUT/$N.jpg" >/dev/null
if [ "$CL" != none ] && [ "$TC" != - ]; then O=6.2; [ "$OP" = none ] && O=0; "$K" sheet "$P" --at "$(echo "$TC" | tr , '\n' | awk -v b="$D" -v o="$O" '{printf "%s%.2f", (NR>1?",":""), $1+b+o}')" -o "$OUT/$N-end.jpg" >/dev/null; fi
rm -rf "$P"
