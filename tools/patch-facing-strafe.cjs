const fs = require('node:fs');
const path = require('node:path');

function transform(source) {
  if (source.includes('/* aim-facing-strafe */')) return source;
  const replace = (before, after, count = 1) => {
    const actual = source.split(before).length - 1;
    if (actual !== count) throw new Error(`facing strafe: expected ${count}, got ${actual}: ${before}`);
    source = source.split(before).join(after);
  };
  source = '/* aim-facing-strafe */import {facingWaypoints as aimFacingWaypoints} from "/local/facing-strafe.mjs";\n' + source;
  replace('function il(n,e,t,i,r){', 'function il(n,e,t,i,r){const w=aimFacingWaypoints(n,t,i.me?.position??i.target?.eye,e.waypoints,e.facePlayerStrafe);return aimFacingFollow(n,w===e.waypoints?e:{...e,waypoints:w},t,i,r)}function aimFacingFollow(n,e,t,i,r){');
  replace('waypoints:[W0(e,0),W0(e,t.point)],', 'waypoints:[W0(e,0),W0(e,t.point)],facePlayerStrafe:n.facePlayer?[0,1,dl(e).x,dl(e).z]:void 0,', 3);
  replace('waypoints:c,loop:!1,speed:nN(n,r.index)', 'waypoints:c,facePlayerStrafe:n.facePlayerStrafe,loop:!1,speed:nN(n,r.index)');
  replace('waypoints:n.waypoints,loop:n.loop,speed:oN(n,r)', 'waypoints:n.waypoints,facePlayerStrafe:n.facePlayerStrafe,loop:n.loop,speed:oN(n,r)');
  return source;
}

if (require.main === module) {
  for (const dir of ['next/js', '_assets/r20261021-1/next/js']) {
    const file = path.join(__dirname, '../app/site', dir, 'BiMsX6Xn.js');
    fs.writeFileSync(file, transform(fs.readFileSync(file, 'utf8')));
  }
}
module.exports = { transform };
