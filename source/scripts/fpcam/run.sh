# One player is shot out of first person by the other (hidden game): sh scripts/fpcam/run.sh NAME 1|2 [";EXTRA=VARS"]
# (1: Player 1 is shot, 2: Player 2; S2_COOP_OLD_STATES=1 is the way it was). TARGET, SHOOTER, T, PUT change the case.
front=151.5; back=148.0
target=${TARGET:-scripts/fpcam/target.txt}; shooter=${SHOOTER:-scripts/fpcam/shooter.txt}
if [ "$2" = 1 ]; then one=$front; two=$back; p1=$target; p2=$shooter; else one=$back; two=$front; p1=$shooter; p2=$target; fi
rm -f runs/$1/*.bmp runs/$1/log.txt
timeout ${LIMIT:-240} powershell -NoProfile -ExecutionPolicy Bypass -File tools/run.ps1 -Seconds ${T:-102} -FpsCap 60 -Level '03_Streets_South\03a_Streets' -Script $p1 -Script2 $p2 -More "coop = 1" -Name $1 -Priority Normal -Tail 1 -Every 2 -From 73 -Vars "S2_TEST_PUT=240,1,$one,35.0,171.7,-90|240,2,$two,35.0,171.7,-90;S2_TEST_GIVE_WEAPONS=120;S2_TEST_GIVE_ONLY=${GUN:-3829}$3" > /dev/null
python tools/fpstuck.py runs/$1/log.txt --all
grep "hurt by\|first person\|check: Pl\|camera's mode\|2's camera: mode\|test:\|put:\|is down\|xception\|state: \|\[error\]" runs/$1/log.txt | grep -v "stand-in" | cut -c1-215 | awk -F'[][]' '$2>73' | grep -v "state: " | tail -${N:-45}
