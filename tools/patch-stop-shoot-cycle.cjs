const fs = require('node:fs');
const path = require('node:path');
function transform(source) {
  if (source.includes('/* aim-stop-shoot-cycle */')) return source;
  const replace = (before, after) => {
    if (source.split(before).length !== 2) throw new Error('stop-shoot cycle: expected one ' + before);
    source = source.replace(before, after);
  };
  source = '/* aim-stop-shoot-cycle */import {stopShootReady as aimStopShootReady,stopShootFired as aimStopShootFired,preparePeekCombat as aimPreparePeekCombat} from "/local/stop-shoot-cycle.mjs";\n' + source;
  replace('return}if(r.pauseUntil>=0){if(r.speed=0,t.elapsed<r.pauseUntil)return;', 'return}/* aim-peek-combat */if(aimPreparePeekCombat(n,e,t,i,r))return;if(r.pauseUntil>=0){if(r.speed=0,t.elapsed<r.pauseUntil)return;');
  replace('return}if(r.pauseUntil!==void 0){if(r.speed=0,t.elapsed<r.pauseUntil)return;', 'return}if(aimPreparePeekCombat(n,e,t,i,r))return;if(r.pauseUntil!==void 0){if(r.speed=0,t.elapsed<r.pauseUntil)return;');
  replace('if(e.brake)return t<=c*c/(2*Math.max(.001,l))+.05?vs(c,0,l*r):Zv(c,o,i,r,s,e.accel);', 'if(e.brake)return vs(c,0,l*r);');
  replace('if(e.brake)return t<=o*o/(2*Math.max(.001,a))+.05?ga(o,0,a,r):Zv(o,Math.max(0,e.speed)*s,i,r,s,e.accel);', 'if(e.brake)return ga(o,0,a,r);');
  replace('const _=dA(e).some(w=>w?.air===1),M=', 'if(!aimStopShootReady(n,e,t,i,r))return;const _=dA(e).some(w=>w?.air===1),M=');
  const start = source.indexOf('MN={init('), end = source.indexOf('ob=n=>', start);
  const part = source.slice(start, end);
  if (part.split('e.pendingShotTick=t.tick').length !== 4) throw new Error('Expected 3 shooter emission sites');
  source = source.slice(0, start) + part.replaceAll('e.pendingShotTick=t.tick', 'aimStopShootFired(n,e,t,i,r),e.pendingShotTick=t.tick') + source.slice(end);
  return source;
}
if (require.main === module) {
  for (const dir of ['next/js', '_assets/r20261021-1/next/js']) {
    const file = path.join(__dirname, '../app/site', dir, 'BiMsX6Xn.js');
    fs.writeFileSync(file, transform(fs.readFileSync(file, 'utf8')));
  }
}
module.exports = { transform };
