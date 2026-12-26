#!/bin/sh
# Test: every text of the Display and Co-op page through the game's own layout (scripts/online/menu_texts.txt, or
# another list of that form). One hidden game opens the page from its main menu; its log says what the game makes
# of each text there. Prints what does not fit, and the count. A row is one line and the instructions' box shows
# five: what is longer is cut off or left out.
#   sh tools/menufit.sh [NAME [LIST [WIDTH HEIGHT]]]      (the window's size; 640 x 480 unless given)
cd "$(dirname "$0")/.."
N=${1:-menufit}
F="$(cygpath -w "$PWD")\\${2:-scripts\\online\\menu_texts.txt}"
W=${3:-640}; H=${4:-480}
timeout 150 powershell -NoProfile -ExecutionPolicy Bypass -File tools/run.ps1 -Seconds 40 -Name $N -Script scripts/online/menu_tour.txt \
  -Priority Normal -Tail 0 -Width $W -Height $H -More "coop = 0" \
  -Vars "S2_TEST_MENU_FIT=$F;S2_STUN=off;S2_MEET_URL=off;S2_TEST_NAME=HOSTPC" 2>&1 | grep "exited\|nothing is run\|refus"
L=$(ls runs/$N/*.log runs/$N/log.txt 2>/dev/null | head -1)
grep -h "menu: fit check" "$L" | awk '{print} /texts, /{exit}' | grep "TOO LONG\|texts, \|cannot be read" | sed 's/^.*menu: fit check: //' | cut -c1-260
