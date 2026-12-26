#!/bin/sh
# Test: the rows of online play on the Display and Co-op page as two players use them, at one window size. Two
# hidden copies of the game behind the test's own routers and meeting point (tools/pair.ps1). The host stays at its
# main menu and goes down the rows (scripts/online/menu_tour.txt); the joining copy sets Co-op to Online, types the
# host's code on the keyboard, joins with Enter, and leaves again (scripts/online/join_by_menu.txt). Full-size
# pictures of both windows at the moments that matter are in runs/NAME (host_mark_*.jpg, join_mark_*.jpg).
#   sh tools/menurun.sh 1280 720 NAME [more for pair.ps1, such as -Refresh]
# The two copies' made-up PC names can be given: HN=WWWWWWWWWWWWWWW JN=DESKTOP-M4W8QK2 sh tools/menurun.sh ...
# and more variables for both copies: XV="S2_TEST_MENU_ASBEFORE=1" (every text in its first wording, as before the
# page asked the game's layout: the twin of a run).
# The scripts, the typed keys and the pictures go by a clock that waits while a copy stands still
# (S2_TEST_SCRIPT_WAITS): each copy keeps its own order of presses through a pause. The two copies can still come
# apart, when one of them stands still for longer than the script leaves room (the host looks at the rows that
# speak of the friend 9 seconds after he joins): the summary line then does not say "joined 1 | left 1" for both.
cd "$(dirname "$0")/.."
W=$1; H=$2; N=$3
shift 3
HN=${HN:-HOSTPC}; JN=${JN:-FRIENDPC}; XV=${XV:+;$XV}
timeout 200 powershell -NoProfile -ExecutionPolicy Bypass -File tools/pair.ps1 -Name $N -Seconds 96 -Priority Normal \
  -HostScript scripts/online/menu_tour.txt -JoinScript scripts/online/join_by_menu.txt -Join "" -JoinCode "" \
  -HostWidth $W -HostHeight $H -JoinWidth $W -JoinHeight $H -RouterA "one,port" -RouterB "one,port" \
  -HostVars "S2_TEST_NAME=$HN$XV;S2_TEST_SCRIPT_WAITS=1;S2_MENU_TRACE=1;S2_TEST_MARK_AT=33,35.5,37,39.5,41,47,49,50.5,52,54.5,56,58.5,60.5,69.5,71.5,73.5,75.5,77.5" \
  -JoinVars "S2_TEST_NAME=$JN$XV;S2_TEST_SCRIPT_WAITS=1;S2_MENU_TRACE=1;S2_KEYS=43:W,43.4:O,43.8:L,44.2:F,44.6:4,45:2,45.4:7,45.8:1,57:n;S2_TEST_MARK_AT=33,37,39.2,41,42.6,46.5,58,60,64,72,80,83.5,86" "$@" \
  2>&1 | grep "^host: exc\|^join: exc\|exited\|nothing is run"
ls runs/$N | grep -c "mark_"
