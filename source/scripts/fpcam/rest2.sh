while ! grep -q ALLDONE runs/fpcam_results2.txt; do sleep 3; done
. scripts/fpcam/f.sh
unset TARGET SHOOTER
f fpcam_p2_before 2 ";S2_COOP_OLD_STATES=1"
export TARGET=scripts/fpcam/target_long.txt SHOOTER=scripts/fp_on.txt T=125
f fpcam_foe_before 2 ";S2_COOP_ENEMY=1200,$1,-1.5,2;S2_COOP_OLD_STATES=1"
f fpcam_foe_after 2 ";S2_COOP_ENEMY=1200,$1,-1.5,2"
echo ALLDONE2
