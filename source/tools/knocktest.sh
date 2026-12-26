#!/bin/sh
# Test: strangers at a hosting game's door (tools/knock.py), while a friend joins and plays (tools/pair.ps1, two
# hidden copies behind the test's own routers). What must come back:
#   before the friend is in: the right code is let in; a wrong code, another version and no code at all are not
#   while he plays: the right code hears that somebody is in already
#   twenty-five wrong codes from one address: twenty refusals, then nothing more from that address, not even for
#   the right code; another address with the right code is answered as before, and the friend's game plays on.
#   sh tools/knocktest.sh NAME        (the knocks' answers in runs/NAME/knocks.txt)
cd "$(dirname "$0")/.."
N=${1:-knock}
(timeout 170 powershell -NoProfile -ExecutionPolicy Bypass -File tools/pair.ps1 -Name $N -Level "03_Streets_South\03a_Streets" -Seconds 75 -Priority Normal \
  -HostScript scripts/pair_p1.txt -JoinScript scripts/pair_p2.txt -HostVars "S2_TEST_SCRIPT_FROM_LEVEL=1" -RouterA "one,port" -RouterB "one,port" -JoinAfter 14 \
  > runs/$N.out 2>&1) &
sleep 9
K="python tools/knock.py --to 127.0.0.2:27025"
{
echo "-- nobody is in yet"
$K --code WOLF-4271
$K --code BEAR-0001
$K --code WOLF-4271 --protocol 2
$K
sleep 22
echo "-- the friend plays"
$K --code WOLF-4271 --session 777
echo "-- twenty-five wrong codes from 127.0.0.8, then the right one"
$K --bind 127.0.0.8 --code WOLF-4271 --wrong 25 --count 1
echo "-- another address, the right code"
$K --code WOLF-4271 --session 777
} > knocks_$N.txt 2>&1
wait
mv knocks_$N.txt runs/$N/knocks.txt
cat runs/$N/knocks.txt
grep "^host: exc\|^join: exc" runs/$N.out
