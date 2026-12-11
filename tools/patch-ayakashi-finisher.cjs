// Ayakashi Phantom finisher: on the kill that clears the map's last bot (de.targetsExhausted()), with an Ayakashi
// Phantom chroma equipped, aim-viewmodel/ayakashi-finisher.mjs plays the Yokai finisher (packs from
// tools/import-ayakashi-finisher.cjs) at the victim, and the round's end screen waits until it is over. Its sound
// (media/ayakashi-phantom/finisher.wav from tools/build-ayakashi-phantom-media.py) plays on the page: the game loop may
// run in a worker, which forwards window.__aimLocalAudio calls (and the game audio argument) to local-customization.js.
// Applies on top of tools/patch-ayakashi-phantom.cjs.
// usage: node tools/patch-ayakashi-finisher.cjs <site dir> <app js dir (extracted app.asar)>
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const [siteArg, appArg] = process.argv.slice(2);
assert(siteArg && appArg, 'usage: patch-ayakashi-finisher.cjs <site dir> <app js dir>');
const site = path.resolve(siteArg), appDir = path.resolve(appArg);
const mark = '/* ayakashi-finisher-v3 */';

function replace(text, from, to) {
  assert.equal(text.split(from).length - 1, 1, from);
  return text.replace(from, () => to);
}

// module scope (also globalThis.__aimFinisher, for inspection; cam is the last world camera): the finisher loads in the background; kill() and later() are called from the game loop
const runtime = mark + `const __aimFinisher=globalThis.__aimFinisher={fx:null,m:null,until:0,cam:null,
kill(de,hit,snap,weapon,audio){const m=this.m;if(!m||weapon!=='phantom')return;
const stem=m.ayakashiFinisherStem(window.__aimPhantomSkin||localStorage.getItem('es-phantom-skin'));if(!stem)return;
if(!de.targetsExhausted?.())return;
const A=snap.actors,a=Array.isArray(A)?A.find(x=>x.id===hit.hitActorId):A?.get?.(hit.hitActorId),p=snap.player?.position;if(!a||!p)return;
const o=a.offset??{x:0,z:0};this.until=performance.now()+m.FINISHER_SECONDS*1000;
this.fx.start(stem,{x:a.position.x+(o.x??0),y:a.position.y,z:a.position.z+(o.z??0)},p);
window.__aimLocalAudio?.playAyakashiFinisher?.(audio);},
later(fn){const w=this.until-performance.now();w>0?setTimeout(fn,w):fn();}};
import('/aim-viewmodel/ayakashi-finisher.mjs').then(m=>{__aimFinisher.m=m;__aimFinisher.fx=m.createAyakashiFinisher();}).catch(e=>console.warn('Ayakashi finisher unavailable',e));
`;

for (const route of ['next/js/', '_assets/r20261021-1/next/js/']) {
  const file = path.join(site, route, 'OkAdunfX.js'), backup = file + '.ayakashi-finisher-backup';
  let before = fs.readFileSync(file, 'utf8');
  if (before.includes(mark)) { console.log('already patched', file); continue; }
  if (before.includes('/* ayakashi-finisher-v')) before = fs.readFileSync(backup, 'utf8'); // older finisher patch: redo from the pre-finisher file
  let t = runtime + before;
  t = replace(t, '__aimBot3p.render(x,z);', '__aimBot3p.render(x,z);__aimFinisher.cam=z;__aimFinisher.fx?.render(x,z);');
  t = replace(t, "if(Qn>0){if((/* skin-kill-sequences */", "if(Qn>0){__aimFinisher.kill(de,he,Ae,Ae.player.weapon??Ye(),re);if((/* skin-kill-sequences */");
  t = replace(t, '(St=!0,Du(zv(Xr,Yr)))', '(St=!0,__aimFinisher.later(()=>Du(zv(Xr,Yr))))');
  if (!fs.existsSync(backup)) fs.writeFileSync(backup, before);
  fs.writeFileSync(file, t);
  console.log('patched', file);
}

// Page side: the sound loads with the other Ayakashi sounds and plays through the game's own output (its volume).
const lc = path.join(appDir, 'local-customization.js'), lcBefore = fs.readFileSync(lc, 'utf8');
if (lcBefore.includes(mark)) console.log('already patched', lc);
else {
  let t = replace(lcBefore, "if(phantom?.startsWith('ayakashi-phantom')){jobs.push(ayakashiReady);",
    "if(phantom?.startsWith('ayakashi-phantom')){jobs.push(ayakashiReady,ayakashiFinisherReady);");
  t = replace(t, 'function preloadMystbloomIcons(){', mark +
    "let ayakashiFinisher=null;const ayakashiFinisherReady=lazyAudio(()=>fetch('/media/ayakashi-phantom/finisher.wav').then(r=>{if(!r.ok)throw Error('Missing Ayakashi finisher sound');return r.arrayBuffer();}).then(b=>context().decodeAudioData(b)).then(b=>{ayakashiFinisher=b;}).catch(e=>console.warn('Ayakashi finisher sound:',e)));" +
    'function preloadMystbloomIcons(){');
  t = replace(t, '    playSkinKill: (ctx,destination,count,weapon) => {',
    "    playAyakashiFinisher: audio => { ayakashiFinisherReady.then(() => { const out = audio?.ensure(); if (out) play('ayakashi-finisher', out.context, out.master, false, ayakashiFinisher, 0.65); }); return true; },\n" +
    '    playSkinKill: (ctx,destination,count,weapon) => {');
  const backup = lc + '.ayakashi-finisher-backup';
  if (!fs.existsSync(backup)) fs.writeFileSync(backup, lcBefore);
  fs.writeFileSync(lc, t);
  console.log('patched', lc);
}
