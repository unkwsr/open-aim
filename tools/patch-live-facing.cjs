const fs = require('node:fs');
const path = require('node:path');

function transform(source) {
  if (source.includes('/* aim-live-facing */')) return source;
  const replace = (before, after) => {
    if (source.split(before).length !== 2) throw new Error('live facing: expected one ' + before);
    source = source.replace(before, after);
  };
  replace('lB=new Set([...pg.filter(c=>c.faceTarget',
    '/* aim-live-facing */aimLiveFacing=new Set([...bA.values()].filter(t=>t.behaviors.some(b=>b.facePlayer===!0)).map(t=>t.id)),lB=new Set([...pg.filter(c=>c.faceTarget');
  replace('if(lB.size>0)for(const h of iA){if(!lB.has(h.spawnerId))continue;',
    'if(lB.size>0||aimLiveFacing.size>0)for(const h of iA){const liveFacing=aimLiveFacing.has(h.templateId);if(!lB.has(h.spawnerId)&&!liveFacing)continue;');
  replace('if(A.rules.trackNoFire===!0){h.facingYaw=',
    'if(A.rules.trackNoFire===!0||liveFacing){delete h.__aimHold;h.facingYaw=');
  return source;
}

if (require.main === module) {
  for (const dir of ['next/js', '_assets/r20261021-1/next/js']) {
    const file = path.join(__dirname, '../app/site', dir, 'CnrSARj_.js');
    fs.writeFileSync(file, transform(fs.readFileSync(file, 'utf8')));
  }
}
module.exports = { transform };
