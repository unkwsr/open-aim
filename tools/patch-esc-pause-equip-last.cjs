// esc-pause-equip-last-v1 (issue #30): Esc toggles pause/resume, and a CS2-style
// "Equip last used item" action. Patches both served copies of the game bundles.
// Usage: node tools/patch-esc-pause-equip-last.cjs   (safe to run twice)
"use strict";
const fs = require("fs");
const path = require("path");

const ROOT = path.join(__dirname, "..");
const DIRS = [
  path.join(ROOT, "app", "site", "next", "js"),
  path.join(ROOT, "app", "site", "_assets", "r20261021-1", "next", "js"),
];
const MARK = "esc-pause-equip-last-v1";

const EDITS = {
  "Dc2Dm9E6.js": [
    [
      "'equipMelee':['Digit3',null],",
      `'equipMelee':['Digit3',null],'equipLast':[null,null],/* ${MARK} */`,
    ],
    [
      "{'id':'equipMelee','group':'combat','label':'Melee\\x20(knife)','hint':'Draw the knife; you run faster holding it. Drawing takes 0.6 s; not available in target tasks'},{'id':'inspect'",
      `{'id':'equipMelee','group':'combat','label':'Melee\\x20(knife)','hint':'Draw the knife; you run faster holding it. Drawing takes 0.6 s; not available in target tasks'},/* ${MARK} */{'id':'equipLast','group':'combat','label':'Equip last used item','hint':'Switch to the weapon you used before this one (like CS2). Unbound by default so it does not clash with agent abilities.'},{'id':'inspect'`,
    ],
  ],
  "OkAdunfX.js": [
    [
      'Ct(s,"equipMelee",$)&&(m="melee"),',
      `Ct(s,"equipMelee",$)&&(m="melee"),Ct(s,"equipLast",$)&&(m="last"),/* ${MARK} */`,
    ],
    [
      'emits:["resume","restart","openSettings","openCrosshair","quit","update:sensitivity","update:timerPaused","update:preaimAssist","openAimAids","openTunables"],',
      `emits:["resume","pause","restart","openSettings","openCrosshair","quit","update:sensitivity","update:timerPaused","update:preaimAssist","openAimAids","openTunables"],/* ${MARK} */`,
    ],
    [
      'function p(v){if(!(v.key!=="Tab"||v.defaultPrevented)&&!(!n.enabled||n.deferKey||n.covered)&&n.phase!=="result"){if(v.preventDefault(),n.phase==="running"){l=!0,ho();return}c.value=!0,ho()}}',
      `function p(v){if(v.repeat||v.defaultPrevented||!n.enabled||n.deferKey||n.covered||n.phase==="result")return;if(v.key==="Escape"){v.preventDefault(),v.stopPropagation();if(n.phase==="paused"){s("resume");return}if(n.phase==="running"){l=!0,ho(),s("pause");return}return}if(v.key!=="Tab")return;v.preventDefault(),n.phase==="running"?(l=!0,ho()):(c.value=!0,ho())}/* ${MARK} */`,
    ],
  ],
  "Hwnlm6zD.js": [
    [
      "const dA=()=>{cc['mapLoading']['value']||ck['blocking']['value']||cg['active']['value']||nl(cc);};",
      `const dA=()=>{cc['mapLoading']['value']||ck['blocking']['value']||cg['active']['value']||nl(cc);};/* ${MARK} */function dP(){cc['phase']['value']==='running'&&(cc['phase']['value']='paused')}`,
    ],
    [
      "'onResume':dA,'onRestart':dB,",
      `'onResume':dA,'onPause':dP,'onRestart':dB,/* ${MARK} */`,
    ],
  ],
  "CnrSARj_.js": [
    [
      "rB=(c,G=!1)=>{__aimChOff();",
      `rB=(c,G=!1)=>{/* ${MARK} */const __buyFrom=n.knife===1?"melee":n.bsActive===1?"primary":n.chActive===1?"primary":aimLoadout.held();c!==__buyFrom&&(n.__aimLastSlot=__buyFrom);__aimChOff();`,
    ],
    [
      "eE=c=>{__aimChOff();",
      `eE=c=>{/* ${MARK} */const __aimFrom=n.knife===1?"melee":n.bsActive===1?"primary":n.chActive===1?"primary":aimLoadout.held();c!==__aimFrom&&(n.__aimLastSlot=__aimFrom);__aimChOff();`,
    ],
    [
      "requestSwitch(c){if(A.rules.trackNoFire===!0)return!1;",
      `requestSwitch(c){/* ${MARK} */if(c==="last"){const __cur=n.bsActive===1?"bladestorm":n.chActive===1?"chamber":aimLoadout.held(),__other=__cur==="primary"?(aimLoadout.weapon("secondary")?"secondary":"melee"):(aimLoadout.weapon("primary")?"primary":aimLoadout.weapon("secondary")?"secondary":"melee");let __t=n.__aimLastSlot;__t&&__t!=="melee"&&!aimLoadout.weapon(__t)&&(__t=null);(__t==null||__t===__cur)&&(__t=__other);c=__t}if(A.rules.trackNoFire===!0)return!1;`,
    ],
  ],
};

let changed = 0;
for (const dir of DIRS) {
  for (const [name, pairs] of Object.entries(EDITS)) {
    const file = path.join(dir, name);
    let text = fs.readFileSync(file, "utf8");
    if (text.includes(MARK)) {
      console.log(`already patched: ${path.relative(ROOT, file)}`);
      continue;
    }
    for (const [from, to] of pairs) {
      if (!text.includes(from)) {
        throw new Error(`${file}: anchor not found (${from.slice(0, 100)})`);
      }
      text = text.replace(from, to);
    }
    fs.writeFileSync(file, text);
    console.log(`patched ${path.relative(ROOT, file)}`);
    changed += 1;
  }
}
console.log(changed ? `patched ${changed} files` : "nothing to do");
