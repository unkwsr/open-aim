# hv-exposure.sh <exposure>
cd "$(dirname "$0")/../.."
export AIMVAL_PACK_ROOT=$PWD/assets-local/content AIMVAL_UPSTREAM=${AIMVAL_UPSTREAM:-$PWD/../original} AIMVAL_ASSETS=$PWD/assets-local APPDATA=$PWD/build/tmp-appdata
node -e "const fs=require('fs');const p='data/overrides/aim-maps/triad.visual.json';const v=JSON.parse(fs.readFileSync(p));v.exposure=Number(process.argv[1]);fs.writeFileSync(p,JSON.stringify(v,null,2)+'\n')" $1
./build/release/apps/import/aimval_import.exe --map triad 2>&1 | tail -1
D=$(cygpath -m $PWD/../screenshots/map-brightness)
cd build/release/apps/client; for p in 0 1 2 3 4; do ./aimval-engine.exe --shot triad $p --shot-size 960x540 --out "$D/triad-x$1-$p.png" >/dev/null 2>&1; done
cd $D && python -c "
from PIL import Image
def lum(f):
  im=Image.open(f).convert('RGB').resize((480,270));px=[p for p in im.get_flattened_data() if not (p[2]>p[0]+25 and p[2]>140)]
  return sum(.2126*r+.7152*g+.0722*b for r,g,b in px)/len(px)/255
print('exposure $1:',round(sum(lum(f'triad-x$1-{p}.png') for p in range(5))/5,3))"
