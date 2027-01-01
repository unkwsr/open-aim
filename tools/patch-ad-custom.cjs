// ad-custom-v1 (31 Dec 2026): Custom A-D timing in the web game bundle (app/site/.../BiMsX6Xn.js).
//
// 1. Strafe (`cb`): a strafe behavior may carry `turn: [min, max]` (seconds a direction is kept).
//    Bursts run first (same as Duel); otherwise the leg is timed: distance = speed * range(turn),
//    clamped to the lane edge (turning early there). Same draw order as app/studio/strafe.js
//    customStep and native drill_behavior.cpp strafe_plan.
// 2. Hunter v2 (`aimHunter2Update`, "ad" fight): when the replay carries `adTurn` / `adPause`
//    ([min, max] seconds), each sideways move lasts speed * range(adTurn) and each stop lasts
//    range(adPause), instead of the built-in 1.2-2.4 m / 0.35-0.7 s.
// Peeker Custom steps are waypoints compiled by app/studio/drill.js (and native studio_compile.cpp),
// so the web engine needs no peeker change.
//
// Usage: node tools/patch-ad-custom.cjs   (patches both app/site copies; safe to run twice)
const fs = require("fs");
const path = require("path");
const root = path.join(__dirname, "..", "app", "site");
const files = [path.join(root, "next", "js", "BiMsX6Xn.js"), path.join(root, "_assets", "r20261021-1", "next", "js", "BiMsX6Xn.js")];

// Strafe leg: before the burst block, a Custom branch (burst first, then the timed leg).
const OLD_STRAFE = "function cb(n,e,t){if(n.burst){";
const NEW_STRAFE = "function cb(n,e,t){/* aim-ad-custom */if(n.turn){if(n.burst){const B=n.burst;if(!(t.burst>0)&&!t.tapLeg&&e.rng.next()<B[0])t.burst=B[1]+Math.floor(e.rng.next()*(B[2]-B[1]+1));if(t.burst>0){t.burst--;t.tapLeg=1;const h=n.travel[1]/2,s=e.rng.range(B[3],B[4]);let p=t.point+t.direction*s;if(Math.abs(p)>h){t.direction=-t.direction;p=t.point+t.direction*s}t.point=Math.max(-h,Math.min(h,p));t.cap=e.rng.range(n.speed[0],n.speed[1]);t.phase=\"go\";t.index=1;t.finished=!1;t.speed=0;return}t.tapLeg=0}const h=n.travel[1]/2,T=e.rng.range(n.turn[0],n.turn[1]);t.point=Math.max(-h,Math.min(h,t.point+t.direction*n.speed[1]*T));t.cap=e.rng.range(n.speed[0],n.speed[1]);t.phase=\"go\";t.index=1;t.finished=!1;t.speed=0;return}if(n.burst){";

// Hunter v2 A-D: the stop after a move.
const OLD_HUNTER_STOP = "if(h.ad===1){gx=h.fx;gz=h.fz;v=speed;if(Math.hypot(h.fx-p.x,h.fz-p.z)<.12&&sp<.8||tick>=h.adEnd){h.ad=0;h.adEnd=T(R(.35,.7));}}";
const NEW_HUNTER_STOP = "if(h.ad===1){gx=h.fx;gz=h.fz;v=speed;if(Math.hypot(h.fx-p.x,h.fz-p.z)<.12&&sp<.8||tick>=h.adEnd){h.ad=0;/* aim-ad-custom-hunter */h.adEnd=T(n.adPause?R(n.adPause[0],n.adPause[1]):R(.35,.7));}}";

// Hunter v2 A-D: the next sideways move (and how long its timer runs).
const OLD_HUNTER_MOVE = "else if(tick>=h.adEnd&&s.see===1){const sd=rng.next()<.7?-(h.adSide||1):(h.adSide||1),L=R(1.2,2.4);";
const NEW_HUNTER_MOVE = "else if(tick>=h.adEnd&&s.see===1){const sd=rng.next()<.7?-(h.adSide||1):(h.adSide||1),/* aim-ad-custom-hunter */mt=n.adTurn?R(n.adTurn[0],n.adTurn[1]):0,L=n.adTurn?Math.max(.4,speed*mt):R(1.2,2.4);";
const OLD_HUNTER_END = "h.adSide=sd;if(Math.hypot(tx-p.x,tz-p.z)>.6){h.fx=tx;h.fz=tz;h.ad=1;h.adEnd=T(.8);}else h.adEnd=T(.3);";
const NEW_HUNTER_END = "h.adSide=sd;if(Math.hypot(tx-p.x,tz-p.z)>.6){h.fx=tx;h.fz=tz;h.ad=1;h.adEnd=T(n.adTurn?Math.max(.6,mt+.25):.8);}else h.adEnd=T(.3);";

for (const f of files) {
  let s = fs.readFileSync(f, "utf8");
  if (s.includes("aim-ad-custom")) { console.log("already patched", f); continue; }
  for (const [name, old, neu] of [["strafe", OLD_STRAFE, NEW_STRAFE], ["hunter stop", OLD_HUNTER_STOP, NEW_HUNTER_STOP], ["hunter move", OLD_HUNTER_MOVE, NEW_HUNTER_MOVE], ["hunter end", OLD_HUNTER_END, NEW_HUNTER_END]]) {
    const n = s.split(old).length - 1;
    if (n !== 1) throw new Error(`${f}: ${name}: expected 1 match, found ${n}`);
    s = s.replace(old, neu);
  }
  fs.writeFileSync(f, s);
  console.log("patched", f);
}
