#!/bin/sh
# One online test game with two hidden copies behind the test's own routers and meeting point (tools/pair.ps1), in
# level 03a, and its outcome in a few lines.
#   sh tools/pairrun.sh NAME SECONDS HOSTSCRIPT JOINSCRIPT "HOSTVARS" "JOINVARS" [more arguments for pair.ps1]
# HOSTVARS and JOINVARS are "NAME=value;NAME2=value" ("-" for none). The host's script counts its times from the
# moment the level is in play. LEVEL=<level> in the environment starts the host in another level; RA=<router> and
# RB=<router> put the two copies behind other routers than "one,port" (tools/natsim.py has the kinds). RA=direct: no
# routers at all, the friend joins by typed address (pair.ps1's -Join, 127.0.0.1): one such pair at a time.
cd "$(dirname "$0")/.."
name=$1; secs=$2; hs=$3; js=$4; hv=$5; jv=$6; shift 6
[ "$hv" = "-" ] && hv="S2_TEST_SCRIPT_FROM_LEVEL=1" || hv="S2_TEST_SCRIPT_FROM_LEVEL=1;$hv"
[ "$jv" = "-" ] && jv="S2_TEST_NOTHING=1"
# (the scripts' clock waits while a copy stands still: pad.cpp ScriptLost)
hv="S2_TEST_SCRIPT_WAITS=1;$hv"; jv="S2_TEST_SCRIPT_WAITS=1;$jv"
ra=${RA:-one,port}; rb=${RB:-one,port}
if [ "$ra" = direct ]; then ra=""; rb=""; fi
# (a pair takes about 1.7 GB of what this PC can give out; MEMORY=<GB> in the environment asks for more or less room)
# (nothing is started while somebody plays on this PC, and a run that is cut short by that is played again)
while :; do
  python tools/memwait.py "${MEMORY:-5}" 600 || { echo "nothing is run: somebody plays"; exit 3; }
  said=$(timeout $((secs + 90)) powershell -NoProfile -ExecutionPolicy Bypass -File tools/pair.ps1 -Name $name -Level "${LEVEL:-03_Streets_South\\03a_Streets}" -Seconds $secs -Priority Normal \
    -HostScript $hs -JoinScript $js -HostVars "$hv" -JoinVars "$jv" -RouterA "$ra" -RouterB "$rb" "$@" 2>&1 \
    | grep "^host: exc\|^join: exc\|^join1: exc\|^join2: exc\|exited\|nothing is run\|asked to end\|ended when\|new joining\|stopped without\|stopped by the test\|stopped after\|specified more than once\|Cannot\|error\|given way" | tail -8)
  echo "$said"
  case "$said" in *"given way"*) ;; *) break;; esac
done
