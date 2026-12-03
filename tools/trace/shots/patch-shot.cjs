"use strict";

// Shot-render transforms for the pinned openVaim bundle. These mirror the trace
// transforms in ../patch-trace.cjs but expose a separate diagnostic entry point so
// trace recording keeps its own behavior unchanged.
const path = require("node:path");
const { replaceOnce } = require("../patch-trace.cjs");

function transform(file, source, workerShot) {
  const rep = (from, to) => { source = replaceOnce(source, from, to); };
  switch (path.basename(file)) {
    case "OkAdunfX.js":
      rep("function eg(e,t,n){return Jy(e,t,n)}",
        "function eg(e,t,n){return Jy(e,t,n)} export {eg as __aimShotCreateGame};");
      break;
    case "threaded-game-bridge.mjs":
      rep("const diagnostic={engine,canvas,worker,ready:started,status:()=>latestReport};",
        "const diagnostic={engine,canvas,worker,ready:started,status:()=>latestReport,"
        + "shot:(doc,poses,options)=>request('shot',[doc,poses,options])};");
      // The capture never uses the real cursor or real input.
      rep("async function lock(){if(document.pointerLockElement===canvas)return;await canvas.requestPointerLock({unadjustedMovement:true}).catch(async e=>{if(e.name==='NotSupportedError')return canvas.requestPointerLock();throw e});}",
        "async function lock(){}");
      rep("else if(m.method==='unlock')document.exitPointerLock();",
        "else if(m.method==='unlock'){}");
      rep("target.addEventListener(type,handler,options);listeners.push(",
        "if(['keydown','keyup','mousedown','mouseup','wheel','contextmenu','pointerrawupdate','mousemove','pointerlockchange','visibilitychange','focus','blur'].includes(type))return;target.addEventListener(type,handler,options);listeners.push(");
      break;
    case "worker-game-entry.mjs":
      rep("if(method==='setOpening'){instance.setOpening(args[0]);",
        "if(method==='shot'){value=await runShot(...args);"
        + "}else if(method==='setOpening'){instance.setOpening(args[0]);");
      source += "\n" + workerShot + "\n";
      break;
    default:
      break;
  }
  return source;
}

module.exports = { transform };
