// peeker-brake-v1: a Studio peeker with A-D steps (cross waypoints with pauses) stopped moving as soon as
// the shooter behavior saw the player: shooter sets combatHold=1, cross then brakes every tick (brake:true),
// and brake only decelerates: speed went to 0 and could never accelerate again, so the A-D steps after the
// peek point never ran. Now brake only slows the bot within its stopping distance of the waypoint; farther
// away it accelerates as usual, so it still stops to shoot at the peek point and keeps strafing after it.
// Usage: node tools/patch-peeker-brake.cjs   (patches both app/site copies of BiMsX6Xn.js; safe to run twice)
const fs = require("fs");
const path = require("path");
const root = path.join(__dirname, "..", "app", "site");
const files = [path.join(root, "next", "js", "BiMsX6Xn.js"), path.join(root, "_assets", "r20261021-1", "next", "js", "BiMsX6Xn.js")];
const OLD = "const o=Math.max(0,e.speed)*s,c=n.speed??0,l=fl(i,c);if(e.brake)return vs(c,0,l*r);";
const NEW = "const o=Math.max(0,e.speed)*s,c=n.speed??0,l=fl(i,c);if(e.brake)return t<=c*c/(2*Math.max(.001,l))+.05?vs(c,0,l*r):Zv(c,o,i,r,s,e.accel);/* aim-peeker-brake */";
const OLD_G = "const a=TM(Math.max(0,e.speed)*s),o=n.speed??0;if(e.brake)return ga(o,0,a,r);";
const NEW_G = "const a=TM(Math.max(0,e.speed)*s),o=n.speed??0;if(e.brake)return t<=o*o/(2*Math.max(.001,a))+.05?ga(o,0,a,r):Zv(o,Math.max(0,e.speed)*s,i,r,s,e.accel);/* aim-peeker-brake-ground */";
for (const f of files) {
  let s = fs.readFileSync(f, "utf8");
  if (s.includes("aim-peeker-brake")) { console.log("already patched", f); continue; }
  if (s.split(OLD).length !== 2) throw new Error("brake site not found once in " + f);
  if (s.split(OLD_G).length !== 2) throw new Error("ground brake site not found once in " + f);
  s = s.replace(OLD, NEW).replace(OLD_G, NEW_G);
  fs.writeFileSync(f, s);
  console.log("patched", f);
}
