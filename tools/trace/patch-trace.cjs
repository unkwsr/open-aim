"use strict";

const assert = require("node:assert/strict");
const path = require("node:path");

function replaceOnce(source, from, to) {
  assert.equal(source.split(from).length - 1, 1, "Trace patch anchor: " + from);
  return source.replace(from, () => to);
}

function transform(file, source, workerTrace) {
  const rep = (from, to) => { source = replaceOnce(source, from, to); };
  switch (path.basename(file)) {
    case "OkAdunfX.js":
      rep("function eg(e,t,n){return Jy(e,t,n)}",
        "function eg(e,t,n){return Jy(e,t,n)} export {eg as __aimTraceCreateGame};");
      rep("Xa=()=>Math.floor(Math.random()*2147483647)",
        "Xa=()=>globalThis.__aimTrace?.seed??Math.floor(Math.random()*2147483647)");
      rep("M=a.advance(x)",
        "M=a.advance(globalThis.__aimTrace?globalThis.__aimTrace.frameDelta(ve):x)");
      rep("let je=se.drainForTick();",
        "globalThis.__aimTrace?.applyInput();let je=se.drainForTick();");
      rep('const Ae=__aimTime("snapshot",()=>hs(de));',
        'const Ae=__aimTime("snapshot",()=>hs(de));'
        + 'globalThis.__aimTrace?.capture(je,Ae,Ze,_n,kc(Ae.player,Ae.player));');
      break;
    case "CnrSARj_.js":
      rep("n.buckyAltShot=__aimBA?1:0;n.aimShotTick=U;/* rush-mimic-v1 */n.aimShotN=(n.aimShotN??0)+1;kA&&(n.aimShotDir={x:kA.x,y:kA.y,z:kA.z});/* rush-mimic-aim-v1 */c.push(",
        "n.buckyAltShot=__aimBA?1:0;n.aimShotTick=U;/* rush-mimic-v1 */n.aimShotN=(n.aimShotN??0)+1;kA&&(n.aimShotDir={x:kA.x,y:kA.y,z:kA.z});/* rush-mimic-aim-v1 */const __aimTraceDamage=[];c.push(");
      rep("...B?{firingDeg:b}:{}});",
        "...B?{firingDeg:b}:{},damage:__aimTraceDamage});");
      rep('const y=N8(z);if(y!==null){const $=bA.get(z.templateId)?.dotBody===!0/* dot-body-hp-v1 */?"body":V.part??"body",IA=y-(V.__dmg!==void 0&&bA.get(z.templateId)?.dotBody===!0?V.__dmg/(V.part==="head"?2:1):V.__dmg??_g(jA(),$,V.distance))*(V.wallbang??1);',
        'const y=N8(z);if(y!==null){const $=bA.get(z.templateId)?.dotBody===!0/* dot-body-hp-v1 */?"body":V.part??"body",__aimDamage=(V.__dmg!==void 0&&bA.get(z.templateId)?.dotBody===!0?V.__dmg/(V.part==="head"?2:1):V.__dmg??_g(jA(),$,V.distance))*(V.wallbang??1);'
        + "__aimTraceDamage.push({actorId:z.id,zone:$,damage:__aimDamage,healthBefore:y});"
        + "const IA=y-__aimDamage;");
      break;
    case "threaded-game-bridge.mjs":
      rep("const diagnostic={engine,canvas,worker,ready:started,status:()=>latestReport};",
        "const diagnostic={engine,canvas,worker,ready:started,status:()=>latestReport,"
        + "trace:(doc,tape,seed)=>request('trace',[doc,tape,seed])};");
      rep("async function lock(){if(document.pointerLockElement===canvas)return;await canvas.requestPointerLock({unadjustedMovement:true}).catch(async e=>{if(e.name==='NotSupportedError')return canvas.requestPointerLock();throw e});}",
        "async function lock(){}");
      rep("else if(m.method==='unlock')document.exitPointerLock();",
        "else if(m.method==='unlock'){}");
      // Real desktop events are irrelevant to the simulated worker input device.
      rep("target.addEventListener(type,handler,options);listeners.push(",
        "if(['keydown','keyup','mousedown','mouseup','wheel','contextmenu','pointerrawupdate','mousemove','pointerlockchange','visibilitychange','focus','blur'].includes(type))return;target.addEventListener(type,handler,options);listeners.push(");
      break;
    case "worker-game-entry.mjs":
      rep("if(method==='setOpening'){instance.setOpening(args[0]);",
        "if(method==='trace'){value=await runTrace(...args);"
        + "}else if(method==='setOpening'){instance.setOpening(args[0]);");
      source += "\n" + workerTrace + "\n";
      break;
  }
  return source;
}

module.exports = { replaceOnce, transform };
