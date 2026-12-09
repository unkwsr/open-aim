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
      "__aimEscResumePending",
    ],
    [
      'function p(v){if(v.repeat||v.defaultPrevented||!n.enabled||n.deferKey||n.covered||n.phase==="result")return;',
      'let __aimEscResumePending=!1;function __aimEscUp(v){v.key==="Escape"&&__aimEscResumePending&&(__aimEscResumePending=!1,n.phase==="paused"&&(globalThis.__aimEscResume=!0,s("resume")))}function p(v){if(v.repeat||v.defaultPrevented||!n.enabled||n.deferKey||n.covered||n.phase==="result")return;',
    ],
    [
      'if(n.phase==="paused"){s("resume");return}',
      'if(n.phase==="paused"){__aimEscResumePending=!0;return}',
    ],
    [
      'return pt(()=>window.addEventListener("keydown",p)),vt(()=>window.removeEventListener("keydown",p)),',
      'return pt(()=>{window.addEventListener("keydown",p),window.addEventListener("keyup",__aimEscUp)}),vt(()=>{window.removeEventListener("keydown",p),window.removeEventListener("keyup",__aimEscUp)}),',
    ],
    [
      'v==="paused"&&f!=="paused"?(c.value=c.value||l,l=!1):v!=="paused"&&(c.value=!1,l=!1)',
      'v==="paused"&&f!=="paused"?(c.value=c.value||l,l=!1,globalThis.__aimEscResume=!1,globalThis.__aimEscHint?.(!1)):v!=="paused"&&(c.value=!1,l=!1,__aimEscResumePending=!1,v!=="running"&&(globalThis.__aimEscResume=!1,globalThis.__aimEscHint?.(!1)))',
    ],
    [
      'const mn=()=>document.pointerLockElement===r.canvas;function ms(){Ce(()=>se.requestLock())}async function Iu(){ne=!1,qs(!1),await Ce(',
      'const mn=()=>document.pointerLockElement===r.canvas;function ms(){Ce(()=>se.requestLock())}globalThis.__aimEscHint=F=>{let Z=document.querySelector(".al-esc-capture-hint");if(!F){Z&&Z.remove();return}if(Z)return;Z=document.createElement("div");Z.className="al-esc-capture-hint";Z.textContent="Click to capture mouse";Z.style.cssText="position:fixed;left:50%;bottom:12%;transform:translateX(-50%);padding:10px 16px;border-radius:8px;background:rgba(0,0,0,.72);color:#fff;font:600 13px/1.2 system-ui,sans-serif;letter-spacing:.04em;z-index:2147483647;pointer-events:none;";document.body.appendChild(Z)};async function Iu(){ne=!1,qs(!1),globalThis.__aimEscHint?.(!1);if(globalThis.__aimEscResume){if(mn()){globalThis.__aimEscResume=!1;return}globalThis.__aimEscHint?.(!0);return}await Ce(',
    ],
    [
      'function we(){!K||mn()||X>0||ms()}',
      'function we(F){if(globalThis.__aimEscResume){if(!mn()&&X===0){try{F.preventDefault(),F.stopPropagation()}catch{}ms()}return}!K||mn()||X>0||ms()}',
    ],
    [
      'function kt(){return!T||t.phase.current!=="running"||mn()||K?(N=0,!1):(se.setLookOnly(!1),se.setEnabled(!1),X>0||q>0||(N+=1,N>=Wy&&(N=0,n.onPhaseChange("paused"))),!0)}',
      'function kt(){return!T||t.phase.current!=="running"||mn()||K?(N=0,!1):globalThis.__aimEscResume?(N=0,!1):(se.setLookOnly(!1),se.setEnabled(!1),X>0||q>0||(N+=1,N>=Wy&&(N=0,n.onPhaseChange("paused"))),!0)}',
    ],
    [
      'se.onLockChange(F=>{const Z=performance.now();if(F)te=Z,q=0,ne=!1,ke("renewed");else{',
      'se.onLockChange(F=>{const Z=performance.now();if(F)te=Z,q=0,ne=!1,globalThis.__aimEscResume=!1,globalThis.__aimEscHint?.(!1),ke("renewed");else{',
    ],
    [
      "t.canBuy&&(t.canBuy.current=Ld(F)),",
      "t.canBuy&&(t.canBuy.current=Ld(F)),globalThis.__aimIsoBuyHide=!!(F.rules.isoDuel&&!F.rules.isoDuel.record),",
    ],
    [
      "z=Q(!1),M=Q(null),w=Q(null),O=Q(!1);let U=null;",
      'z=Q(!1),M=Q(null),w=Q(null),O=Q(!1);let U=null;const __aimIsoHint=Q("");let __aimIsoHintTimer=null;const __aimIsoHintShow=()=>{__aimIsoHint.value="Abilities are suppressed";__aimIsoHintTimer!==null&&window.clearTimeout(__aimIsoHintTimer);__aimIsoHintTimer=window.setTimeout(()=>{__aimIsoHint.value="";__aimIsoHintTimer=null;},1800);};',
    ],
    [
      "onPerformance(G){g.value=G},onAirWall:k,",
      "onPerformance(G){g.value=G},onAirWall:k,onAbilityBlocked:__aimIsoHintShow,",
    ],
    [
      "airWallHint:O,fellHint:L,",
      "airWallHint:O,abilityHint:__aimIsoHint,fellHint:L,",
    ],
    [
      'vt(()=>{U!==null&&window.clearTimeout(U),D!==null&&window.clearTimeout(D),window.removeEventListener("resize",St)',
      'vt(()=>{U!==null&&window.clearTimeout(U),D!==null&&window.clearTimeout(D),__aimIsoHintTimer!==null&&window.clearTimeout(__aimIsoHintTimer),globalThis.__aimEscResume=!1,globalThis.__aimEscHint?.(!1),window.removeEventListener("resize",St)',
    ],
    [
      'if(t.phase.current==="running"){aimJettEdges.updraft&&de.requestUpdraft();aimJettEdges.bladestorm&&de.requestBladeStorm();}',
      'if(t.phase.current==="running"){aimJettEdges.updraft&&(de.requestUpdraft(),globalThis.__aimIsoBuyHide===!0&&n.onAbilityBlocked?.());aimJettEdges.bladestorm&&(de.requestBladeStorm(),globalThis.__aimIsoBuyHide===!0&&n.onAbilityBlocked?.());}',
    ],
    [
      't.phase.current==="running"&&(ys>0&&de.requestTailwind()&&void 0,__aimAlt>0&&(de.requestBuckyAlt?.()||de.requestNeonSlide?.()),Js.down&&de.pressSmoke()&&void 0,Js.up&&de.releaseSmoke()&&void 0);',
      't.phase.current==="running"&&(ys>0&&(de.requestTailwind(),globalThis.__aimIsoBuyHide===!0&&n.onAbilityBlocked?.()),__aimAlt>0&&(de.requestBuckyAlt?.()||de.requestNeonSlide?.()),Js.down&&(de.pressSmoke(),globalThis.__aimIsoBuyHide===!0&&n.onAbilityBlocked?.()),Js.up&&de.releaseSmoke()&&void 0);',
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
    [
      "jn={'key':0x0,'class':'al-airwall-hint','role':'status','data-role':'fell-hint'},Xn={'key':0x1,'class':'al-airwall-hint','role':'status','data-role':'air-wall-hint'},el=bk({'__name':'AirWallHint','setup'(cb){const cc=bw(ke);return(cd,cf)=>(bu(),bD(bE,{'name':'al-airwall','mode':'out-in'},{'default':bF(()=>[by(cc)['fellHint']['value']?(bu(),bq('div',jn,' You fell off the map. Restarting ')):by(cc)['airWallHint']['value']?(bu(),bq('div',Xn,' Invisible wall ahead ')):bx('',!0x0)]),'_':0x1}));}})",
      "jn={'key':0x0,'class':'al-airwall-hint','role':'status','data-role':'fell-hint'},Xn={'key':0x1,'class':'al-airwall-hint','role':'status','data-role':'air-wall-hint'},__aimAbilityHint={'key':0x0,'class':'al-airwall-hint','role':'status','data-role':'ability-hint'},el=bk({'__name':'AirWallHint','setup'(cb){const cc=bw(ke);return(cd,cf)=>(bu(),bD(bE,{'name':'al-airwall','mode':'out-in'},{'default':bF(()=>[by(cc)['abilityHint']['value']?(bu(),bq('div',__aimAbilityHint,bC(by(cc)['abilityHint']['value']),0x1)):by(cc)['fellHint']['value']?(bu(),bq('div',jn,' You fell off the map. Restarting ')):by(cc)['airWallHint']['value']?(bu(),bq('div',Xn,' Invisible wall ahead ')):bx('',!0x0)]),'_':0x1}));}})",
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
    for (const [from, to, marker] of pairs) {
      if (text.includes(to)) continue;
      if (marker && text.includes(marker)) continue;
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
