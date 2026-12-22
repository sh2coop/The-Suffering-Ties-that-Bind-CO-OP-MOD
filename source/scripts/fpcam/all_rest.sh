f(){ sh scripts/fpcam/run.sh "$@" | grep -v "NPC\|freeze" | cut -c1-165; ls runs/$1/*.bmp | wc -l; echo; }
f fpcam_p2_before 2 ";S2_COOP_OLD_STATES=1"
export TARGET=scripts/fpcam/target.txt SHOOTER=scripts/fp_on.txt
f fpcam_foe_before 2 ";S2_COOP_ENEMY=1500,0,-1.5,2;S2_COOP_OLD_STATES=1"
f fpcam_foe_after 2 ";S2_COOP_ENEMY=1500,0,-1.5,2"
export TARGET=scripts/fpcam/soak_p1.txt SHOOTER=scripts/fpcam/soak_p2.txt T=310 LIMIT=420 N=8
f fpcam_soak_after 1
echo ALLDONE
