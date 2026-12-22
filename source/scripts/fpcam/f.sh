f(){ sh scripts/fpcam/run.sh "$@" | grep -v "NPC\|freeze\|test: the enemy" | cut -c1-165; ls runs/$1/*.bmp | wc -l; echo; }
