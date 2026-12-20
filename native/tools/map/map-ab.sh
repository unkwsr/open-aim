# usage: $MAP-ab.sh <tag>
set -e
MAP=${2:-triad}
cd "$(dirname "$0")/../.."
export AIMVAL_PACK_ROOT=$PWD/assets-local/content AIMVAL_UPSTREAM=${AIMVAL_UPSTREAM:-$PWD/../original} AIMVAL_ASSETS=$PWD/assets-local APPDATA=$PWD/build/tmp-appdata
D=../screenshots/$MAP-hd/$1; mkdir -p $D
EXE=build/release/apps/client/aimval-engine.exe
for p in 0 1 2 3 4; do (cd build/release/apps/client && ./aimval-engine.exe --shot $MAP $p --shot-size 1920x1080 --out "$(cygpath -w $PWD/../../../../$D)/pose$p.png" >/dev/null 2>&1) || echo "shot $p failed"; done
(cd build/release/apps/client && ./aimval-engine.exe --bench $MAP --hold-bench-poses --out "$(cygpath -w $PWD/../../../../$D)/bench.json" > /dev/null 2>&1) || echo bench failed
ls $D
