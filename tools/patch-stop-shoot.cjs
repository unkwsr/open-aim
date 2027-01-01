// Stop before shooting, including the braking and acceleration parts of an A-D leg.
const fs = require('node:fs');
const path = require('node:path');

const BEFORE = '/* aim-strafe-fire: counter-strafers fire only once nearly stopped (<=20% run speed) */if(n.engage!=="move"&&!d&&e.behavior.strafe?.phase!==void 0&&(z0(e)||u>.2*M.runSpeed))return;if(m){if(e.combatHold=1,A){if(z0(e)||A.moveDeg>0)return}else if(_||u>rg*M.runSpeed)return}';
const AFTER = '/* aim-stop-shoot: fire only when grounded, stopped and accurate */if(n.engage!=="move"){if(m)e.combatHold=1;if(z0(e)||u>.1||(A&&A.moveDeg>0))return}';
function transform(source) {
  if (source.includes(AFTER)) return source;
  if (source.split(BEFORE).length !== 2) throw Error('Expected exactly one shooter movement gate');
  return source.replace(BEFORE, AFTER);
}
if (require.main === module) {
  for (const dir of ['next/js', '_assets/r20261021-1/next/js']) {
    const file = path.join(__dirname, '../app/site', dir, 'BiMsX6Xn.js');
    fs.writeFileSync(file, transform(fs.readFileSync(file, 'utf8')));
    console.log('Patched', file);
  }
}
module.exports = { transform };
