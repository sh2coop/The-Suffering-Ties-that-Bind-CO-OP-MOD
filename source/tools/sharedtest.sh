#!/bin/sh
# Test: who is let in by his address alone, without the invite code (src/game/net.cpp, RangeAllowed). A hosting
# game behind the test's own router judges the knocks that come from 127.0.0.7 as coming from the address given
# (S2_COOP_SEEN_AS), and tools/knock.py knocks from there without a code and with the right one. What must come
# back: for a home network's address (192.168.1.5) a ring both times; for an address of the range that internet
# providers share out among their customers (100.100.3.4) nothing without the code, and a ring with it; from an
# address of the internet nothing without the code. S2_COOP_SHARED_NEAR=1 as the third argument is the rule as it
# was: the shared range is let in without the code.
#   sh tools/sharedtest.sh NAME ADDRESS ["NAME=value;..."|- [-Refresh]]     (the knocks' answers in runs/NAME/knocks.txt)
cd "$(dirname "$0")/.."
N=${1:-shared}; A=${2:-100.100.3.4}; V=$3; [ "$V" = "-" ] && V=
if grep -v "[\\\\#]" out/hold_while.txt 2>/dev/null | tr -d "\r" | while read -r g; do [ -n "$g" ] && tasklist | grep -iF "$g"; done | grep -q .; then echo "nothing is run: a program of out/hold_while.txt runs"; exit 0; fi
(timeout 150 powershell -NoProfile -ExecutionPolicy Bypass -File tools/pair.ps1 -Name $N -Level "03_Streets_South\03a_Streets" -Seconds 34 -Priority Normal \
  -HostScript scripts/pair_p1.txt -JoinScript scripts/pair_p2.txt -HostVars "S2_TEST_SCRIPT_FROM_LEVEL=1;S2_TEST_NAME=HOSTPC;S2_COOP_SEEN_AS=127.0.0.7=$A;$V" \
  -JoinVars "S2_TEST_NAME=FRIENDPC" -RouterA "one,port" -RouterB "one,port" -JoinAfter 24 $4 > runs/$N.out 2>&1) &
sleep 11
K="python tools/knock.py --to 127.0.0.2:27025"
{
echo "-- no code, from an address the game takes for $A"
$K --bind 127.0.0.7
echo "-- the right code, from there"
$K --bind 127.0.0.7 --code WOLF-4271
echo "-- no code, from an address of the internet"
$K
} > knocks_$N.txt 2>&1
wait
mv knocks_$N.txt runs/$N/knocks.txt
cat runs/$N/knocks.txt
grep "^host: exc\|^join: exc" runs/$N.out
