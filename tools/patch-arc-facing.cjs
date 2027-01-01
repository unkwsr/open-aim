const fs = require('node:fs');
const path = require('node:path');

function transform(source) {
  if (source.includes('/* aim-arc-facing */')) return source;
  const replace = (before, after) => {
    if (source.split(before).length !== 2) throw new Error('arc facing: expected one ' + before);
    source = source.replace(before, after);
  };
  source = '/* aim-arc-facing */import {applyArcFacing as aimApplyArcFacing} from "/local/arc-facing.mjs";\n' + source;
  replace('t.behaviors.some(b=>b.facePlayer===!0)', 't.behaviors.some(b=>b.facePlayer===!0||b.arc?.facing==="tangent")');
  replace('if(!lB.has(h.spawnerId)&&!liveFacing)continue;',
    'if(!lB.has(h.spawnerId)&&!liveFacing)continue;const arcRule=bA.get(h.templateId)?.behaviors.find(b=>b.arc?.facing==="tangent");if(arcRule){aimApplyArcFacing(arcRule,h);continue}');
  return source;
}

if (require.main === module) for (const dir of ['next/js', '_assets/r20261021-1/next/js']) {
  const file = path.join(__dirname, '../app/site', dir, 'CnrSARj_.js');
  fs.writeFileSync(file, transform(fs.readFileSync(file, 'utf8')));
}
module.exports = { transform };
