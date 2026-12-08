"use strict";
const fs = require("fs");
const path = require("path");

const ROOT = path.join(__dirname, "..");
const DIRS = [
  path.join(ROOT, "app", "site", "next", "js"),
  path.join(ROOT, "app", "site", "_assets", "r20261021-1", "next", "js"),
];
const EDITS = {
  "Dc2Dm9E6.js": [
    [
      "'equipMelee':['Digit3',null],",
      "'equipMelee':['Digit3',null],'equipLast':[null,null],",
    ],
    [
      "{'id':'equipMelee','group':'combat','label':'Melee\\x20(knife)','hint':'Draw the knife; you run faster holding it. Drawing takes 0.6 s; not available in target tasks'},{'id':'inspect'",
      "{'id':'equipMelee','group':'combat','label':'Melee\\x20(knife)','hint':'Draw the knife; you run faster holding it. Drawing takes 0.6 s; not available in target tasks'},{'id':'equipLast','group':'combat','label':'Equip last used item','hint':'Switch to the weapon you used before this one.'},{'id':'inspect'",
    ],
  ],
  "OkAdunfX.js": [
    [
      'Ct(s,"equipMelee",$)&&(m="melee"),',
      'Ct(s,"equipMelee",$)&&(m="melee"),Ct(s,"equipLast",$)&&(m="last"),',
    ],
    [
      'emits:["resume","restart","openSettings","openCrosshair","quit","update:sensitivity","update:timerPaused","update:preaimAssist","openAimAids","openTunables"],',
      'emits:["resume","pause","restart","openSettings","openCrosshair","quit","update:sensitivity","update:timerPaused","update:preaimAssist","openAimAids","openTunables"],',
    ],
    [
      'function p(v){if(!(v.key!=="Tab"||v.defaultPrevented)&&!(!n.enabled||n.deferKey||n.covered)&&n.phase!=="result"){if(v.preventDefault(),n.phase==="running"){l=!0,ho();return}c.value=!0,ho()}}',
      'function p(v){if(v.repeat||v.defaultPrevented||!n.enabled||n.deferKey||n.covered||n.phase==="result")return;if(v.key==="Escape"){v.preventDefault(),v.stopPropagation();if(n.phase==="paused"){s("resume");return}if(n.phase==="running"){l=!0,ho(),s("pause");return}return}if(v.key!=="Tab")return;v.preventDefault(),n.phase==="running"?(l=!0,ho()):(c.value=!0,ho())}',
    ],
    [
      "t.canBuy&&(t.canBuy.current=Ld(F)),",
      "t.canBuy&&(t.canBuy.current=Ld(F)),globalThis.__aimIsoBuyHide=!!(F.rules.isoDuel&&!F.rules.isoDuel.record),",
    ],
    [
      "const i=Sl.flatMap((x,z)=>{",
      'const __aimIsoSl=globalThis.__aimIsoBuyHide===!0?Sl.map(x=>({...x,groups:x.groups.map(z=>({...z,items:z.items.filter(M=>M!=="headhunter"&&M!=="tourdeforce")}))})):Sl,i=__aimIsoSl.flatMap((x,z)=>{',
    ],
    [
      "h=[...Sl.flatMap((x,z)=>",
      "h=[...__aimIsoSl.flatMap((x,z)=>",
    ],
  ],
  "Hwnlm6zD.js": [
    [
      "const dA=()=>{cc['mapLoading']['value']||ck['blocking']['value']||cg['active']['value']||nl(cc);};",
      "const dA=()=>{cc['mapLoading']['value']||ck['blocking']['value']||cg['active']['value']||nl(cc);};function dP(){cc['phase']['value']==='running'&&(cc['phase']['value']='paused')}",
    ],
    [
      "'onResume':dA,'onRestart':dB,",
      "'onResume':dA,'onPause':dP,'onRestart':dB,",
    ],
  ],
  "CnrSARj_.js": [
    [
      "rB=(c,G=!1)=>{__aimChOff();",
      'rB=(c,G=!1)=>{const __buyFrom=n.knife===1?"melee":n.bsActive===1?"primary":n.chActive===1?"primary":aimLoadout.held();c!==__buyFrom&&(n.__aimLastSlot=__buyFrom);__aimChOff();',
    ],
    [
      "eE=c=>{__aimChOff();",
      'eE=c=>{const __aimFrom=n.knife===1?"melee":n.bsActive===1?"primary":n.chActive===1?"primary":aimLoadout.held();c!==__aimFrom&&(n.__aimLastSlot=__aimFrom);__aimChOff();',
    ],
    [
      "requestSwitch(c){if(A.rules.trackNoFire===!0)return!1;",
      'requestSwitch(c){if(c==="last"){const __cur=n.bsActive===1?"bladestorm":n.chActive===1?"chamber":aimLoadout.held(),__other=__cur==="primary"?(aimLoadout.weapon("secondary")?"secondary":"melee"):(aimLoadout.weapon("primary")?"primary":aimLoadout.weapon("secondary")?"secondary":"melee");let __t=n.__aimLastSlot;__t&&__t!=="melee"&&!aimLoadout.weapon(__t)&&(__t=null);(__t==null||__t===__cur)&&(__t=__other);c=__t}if(A.rules.trackNoFire===!0)return!1;',
    ],
    [
      "requestUpdraft(){if(A.rules.trackNoFire===!0)return!1;",
      "requestUpdraft(){if((__isoDuel&&!__isoDuel.record)||A.rules.trackNoFire===!0)return!1;",
    ],
    [
      "requestBladeStorm(){if(A.rules.trackNoFire===!0)return!1;",
      "requestBladeStorm(){if((__isoDuel&&!__isoDuel.record)||A.rules.trackNoFire===!0)return!1;",
    ],
    [
      "requestBladeBurst(){if(A.rules.trackNoFire===!0)return!1;",
      "requestBladeBurst(){if((__isoDuel&&!__isoDuel.record)||A.rules.trackNoFire===!0)return!1;",
    ],
    [
      "requestNeonSlide(){if(A.rules.trackNoFire===!0)return!1;",
      "requestNeonSlide(){if((__isoDuel&&!__isoDuel.record)||A.rules.trackNoFire===!0)return!1;",
    ],
    [
      "requestTailwind(){if(A.rules.trackNoFire===!0)return!1;",
      "requestTailwind(){if((__isoDuel&&!__isoDuel.record)||A.rules.trackNoFire===!0)return!1;",
    ],
    [
      "pressSmoke(){return q===null",
      "pressSmoke(){if(__isoDuel&&!__isoDuel.record)return!1;return q===null",
    ],
    [
      "releaseSmoke(){return q===null",
      "releaseSmoke(){if(__isoDuel&&!__isoDuel.record)return!1;return q===null",
    ],
    [
      "if(QA.glide!==undefined)c={...c,glide:QA.glide};",
      "if(QA.glide!==undefined)c={...c,glide:(__isoDuel&&!__isoDuel.record)?!1:QA.glide};",
    ],
    [
      "requestBuy(c){",
      'requestBuy(c){if(__isoDuel&&!__isoDuel.record&&(c==="headhunter"||c==="tourdeforce"))return!1;',
    ],
  ],
};

let changed = 0;
for (const dir of DIRS) {
  for (const [name, pairs] of Object.entries(EDITS)) {
    const file = path.join(dir, name);
    let text = fs.readFileSync(file, "utf8");
    let touched = false;
    for (const [from, to] of pairs) {
      if (text.includes(to)) continue;
      if (!text.includes(from)) {
        throw new Error(`${file}: anchor not found (${from.slice(0, 100)})`);
      }
      text = text.replace(from, to);
      touched = true;
    }
    if (!touched) {
      console.log(`already patched: ${path.relative(ROOT, file)}`);
      continue;
    }
    fs.writeFileSync(file, text);
    console.log(`patched ${path.relative(ROOT, file)}`);
    changed += 1;
  }
}
console.log(changed ? `patched ${changed} files` : "nothing to do");
