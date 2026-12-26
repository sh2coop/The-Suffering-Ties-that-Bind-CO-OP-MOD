#!/bin/bash
# The black beside a whole-screen menu page (xdk/d3d8.cpp PageBars), in the game: one hidden game alone in a level
# opens the pause menu, Options and the Display and Co-op page (scripts/solo_pause_page.txt), with pictures of the
# window while the page is open; tools/pagebars.py reads them.
#
#   tools/pagebars.sh NAME WIDTH HEIGHT ["NAME=value;..." [split]]
#
# S2_PAGE_BARS_ASBEFORE=1 in the fourth argument is the twin (the black as it was until 2026-12-23); "split" as
# the fifth plays it in a split screen game (a second controller that does nothing).
cd "$(dirname "$0")/.." || exit 1
name=${1:?a name for the run}; w=${2:-1280}; h=${3:-720}; more=${4:-}; split=${5:-}
[ -n "$more" ] && [ "$more" != "-" ] && more=";$more" || more=""
coop="coop = 0"; second=()
if [ "$split" = "split" ]; then coop="coop = 1"; second=(-Script2 scripts/second_idle.txt); more=";S2_COOP=1$more"; fi
timeout 170 powershell -NoProfile -ExecutionPolicy Bypass -File tools/run.ps1 -Seconds 40 -Name "$name" \
  -Script scripts/solo_pause_page.txt "${second[@]}" -Level "03_Streets_South\03a_Streets" -Priority Normal -Tail 0 -Width "$w" -Height "$h" \
  -More "$coop" \
  -Vars "S2_MENU_TRACE=1;S2_STUN=off;S2_MEET_URL=off;S2_TEST_NAME=HOSTPC;S2_TEST_SCRIPT_FROM_LEVEL=1;S2_TEST_SCRIPT_WAITS=1;S2_TEST_MARK_AT=17.5,24,27$more" 2>&1 \
  | grep "exited\|nothing is run\|refus\|stopped after"
p=$(grep -h "pictures to" "runs/$name/log.txt" | sed 's/.*pictures to \([a-z0-9_]*\) .*/\1/')
cp out/build/release/logs/"$p"/mark_*.jpg "runs/$name/" 2>/dev/null
grep -h "2d: a whole-screen page\|pace: a frame took [0-9][0-9][0-9][0-9]" "runs/$name/log.txt" | sed 's/^\[ *\([0-9.]*\)\] \[[a-z]*\] \[[a-z0-9]*\] /  \1 /' | cut -c1-260
grep -c "menu: screen" "runs/$name/log.txt" | sed 's/^/  menu screens opened: /'
grep -h "coop: Player 2 is made\|coop: two views\|view cameras' rectangles" "runs/$name/log.txt" | head -2 | sed 's/^\[ *\([0-9.]*\)\] \[[a-z]*\] \[[a-z0-9]*\] /  \1 /' | cut -c1-200
python tools/pagebars.py "runs/$name"
