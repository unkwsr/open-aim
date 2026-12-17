// Registers the Ayakashi Phantom (assets from tools/import-ayakashi-phantom.cjs, sounds, kill pictures and collection
// cards from tools/build-ayakashi-phantom-media.py). Its anchors are the Mystbloom Phantom lines; it applies on top of
// tools/patch-kogitsune.cjs.
// usage: node tools/patch-ayakashi-phantom.cjs <site dir> <app js dir (extracted app.asar)>
// The four chromas share one .bin/.equip family. Kills play the Ayakashi kill banner sound and picture (user's choice),
// shown the way the Mystbloom Phantom shows its kills; the picture follows the chroma.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const [siteArg, appArg] = process.argv.slice(2);
assert(siteArg && appArg, 'usage: patch-ayakashi-phantom.cjs <site dir> <app js dir>');
const site = path.resolve(siteArg), appDir = path.resolve(appArg);
const mark = '/* ayakashi-phantom-v1 */';

function edit(file, transform, tag = mark) {
  const before = fs.readFileSync(file, 'utf8');
  if (before.includes(tag)) return console.log('already patched', file);
  const backup = file + '.ayakashi-phantom-backup';
  const after = transform(before);
  assert.notEqual(after, before, file);
  if (!fs.existsSync(backup)) fs.writeFileSync(backup, before);
  fs.writeFileSync(file, after);
  console.log('patched', file);
}
function replace(text, from, to, count = 1) {
  assert.equal(text.split(from).length - 1, count, from);
  return text.split(from).join(to);
}
const variants = [['', 'Standard', '#e8e2d6'], ['-red', 'Red', '#c0313a'], ['-pink', 'Pink', '#e07aa8'], ['-blue', 'Blue', '#3f7fd9']];
const ids = variants.map(([s]) => 'ayakashi-phantom' + s);

for (const route of ['next/js/', '_assets/r20261021-1/next/js/']) {
  edit(path.join(site, route, 'DXHU7cEs.js'), t => {
    t = replace(t, "I.startsWith('mystbloom-')", "I.startsWith('mystbloom-')||I.startsWith('ayakashi-')"); // preload / culling list
    t = replace(t, "H='mystbloom-phantom';", "H='mystbloom-phantom';if(H==='phantom'&&/^ayakashi-phantom/.test(window.__aimPhantomSkin||localStorage.getItem('es-phantom-skin')||''))H='ayakashi-phantom';");
    t = replace(t, '/^mystbloom-phantom(-blue|-orange|-purple)?$/.test(choice)',
      '/^mystbloom-phantom(-blue|-orange|-purple)?$/.test(choice)||/^ayakashi-phantom(-red|-pink|-blue)?$/.test(choice)');
    t = replace(t, "/^mystbloom-phantom/.test(H)?'mystbloom-phantom':", "/^mystbloom-phantom/.test(H)?'mystbloom-phantom':/^ayakashi-phantom/.test(H)?'ayakashi-phantom':");
    t = replace(t, "||/^mystbloom-phantom/.test(J.skin?.id||'')", "||/^mystbloom-phantom/.test(J.skin?.id||'')||/^ayakashi-phantom/.test(J.skin?.id||'')");
    return mark + t;
  });
  // The rifle action sounds get the inspect events (as the sheriff/melee audio already do) for the Ayakashi inspect sound.
  edit(path.join(site, route, 'OkAdunfX.js'), t => replace(t, 'ce.reloadSince,re,t.phase.current))/* rifle-action-audio-v1 */',
    'ce.reloadSince,re,t.phase.current,en))/* rifle-action-audio-v1 */' + mark));
  // The inspect key only queued inspects for a few Sheriff/Vandal skins: the Ayakashi Phantom gets one too (same rule as
  // the Kuronami Vandal: not while firing or reloading).
  const inspectMark = '/* ayakashi-inspect-v2 */';
  edit(path.join(site, route, 'OkAdunfX.js'), t => replace(t,
    "||window.__aimVandalSkin?.startsWith('kuronami-vandal-')&&!je.fire&&at===0))",
    "||window.__aimVandalSkin?.startsWith('kuronami-vandal-')&&!je.fire&&at===0)||Ye()==='phantom'&&/^ayakashi-phantom/.test(window.__aimPhantomSkin||localStorage.getItem('es-phantom-skin')||'')&&!je.fire&&at===0)" + inspectMark), inspectMark);
}

// Effects: the manifest's primeKunai block loads ayakashi-fx*.json into prime-kunai.mjs (idle, equip and inspect play as
// for the knives). Packs with fire / reload sets also start them on the newest shot and at the reload's start.
edit(path.join(site, 'aim-viewmodel/prime-kunai.mjs'), t => replace(t,
  '      if (!visible || !start) { for (const f of fading) hide(sets[f.set]);',
  '      const shot = snapshot.shots?.[snapshot.shots.length - 1]; ' + mark + '\n' +
  "      if (sets.fire && shot != null && now >= shot && (!start || shot >= start.at)) start = { at: shot, set: 'fire' };\n" +
  '      // reload start rounded: seconds - reloadSince is recomputed every frame and must not restart the set\n' +
  '      const reloadAt = snapshot.reloadSince != null && snapshot.reloadSince >= 0 ? Math.round((now - snapshot.reloadSince) * 100) / 100 : null;\n' +
  "      if (sets.reload && reloadAt != null && (!start || reloadAt >= start.at)) start = { at: reloadAt, set: 'reload' };\n" +
  '      if (!visible || !start) { for (const f of fading) hide(sets[f.set]);'));

edit(path.join(appDir, 'collection.js'), t => {
  const eol = t.includes('\r\n') ? '\r\n' : '\n';
  const anchor = '      { id: "mystbloom-phantom-purple", name: "Mystbloom Phantom", family: "mystbloom-phantom", swatch: "#9d62e8", variant: "Purple" },' + eol;
  return replace(t, anchor, anchor + '      ' + mark + eol + variants.map(([s, label, swatch]) =>
    `      { id: "ayakashi-phantom${s}", name: "Ayakashi Phantom", family: "ayakashi-phantom", swatch: "${swatch}", variant: "${label}" },` + eol).join(''));
});

edit(path.join(appDir, 'local-customization.js'), t => {
  t = replace(t, "'mystbloom-phantom-purple'] /* oni-phantom-v1 mystbloom-phantom-v1 */",
    "'mystbloom-phantom-purple'," + ids.map(id => `'${id}'`).join(',') + "] /* oni-phantom-v1 mystbloom-phantom-v1 */" + mark);
  t = replace(t, "['mystbloom-phantom-purple','Mystbloom Purple']",
    "['mystbloom-phantom-purple','Mystbloom Purple']," + variants.map(([s, label]) => `['ayakashi-phantom${s}','Ayakashi ${label}']`).join(','));
  // Kill pictures: the Mystbloom picture element, with the Ayakashi banner for the current chroma.
  t = replace(t, "function mystbloomIcon(n){const src='/media/mystbloom-phantom/'+'kill'+n+'.png';",
    "function mystbloomIcon(n,src='/media/mystbloom-phantom/'+'kill'+n+'.png'){");
  t = replace(t, 'function showMystbloomKill(n){', 'function showMystbloomKill(n,src){');
  t = replace(t, 'mystbloomIconEl.src=mystbloomIcon(n).src;', 'mystbloomIconEl.src=src||mystbloomIcon(n).src;');
  t = replace(t, 'function preloadMystbloomIcons(){for(const n of [1,2,3,4,5])mystbloomIcon(n);}',
    'function preloadMystbloomIcons(){for(const n of [1,2,3,4,5])mystbloomIcon(n);}' + mark +
    "const ayakashiFire=[],ayakashiKills=new Map();let ayakashiIndex=0;" +
    "const ayakashiReady=lazyAudio(()=>Promise.all([...[1,2,3,4,5].map(n=>['fire'+n,b=>{ayakashiFire[n-1]=b;}]),...[1,2,3,4,5].map(n=>['kill'+n,b=>{ayakashiKills.set('kill'+n,b);}])].map(async([name,set])=>{try{const r=await fetch('/media/ayakashi-phantom/'+name+'.wav');if(!r.ok)throw Error('Missing Ayakashi '+name);set(await context().decodeAudioData(await r.arrayBuffer()));}catch(e){console.warn('Ayakashi audio:',e);}})));" +
    "function ayakashiPicture(n){const chroma=/-(red|pink|blue)$/.exec(window.__aimPhantomSkin||'');return mystbloomIcon(n,'/media/ayakashi-phantom/kill'+n+(chroma?'-'+chroma[1]:'')+'.png');}");
  t = replace(t, "if(phantom?.startsWith('mystbloom-phantom')){jobs.push(mystbloomReady);preloadMystbloomIcons();}",
    "if(phantom?.startsWith('mystbloom-phantom')){jobs.push(mystbloomReady);preloadMystbloomIcons();}if(phantom?.startsWith('ayakashi-phantom')){jobs.push(ayakashiReady);for(const n of [1,2,3,4,5])ayakashiPicture(n);}");
  t = replace(t, "weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('mystbloom-phantom') ? play('mystbloom-fire'",
    "weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('ayakashi-phantom') ? play('ayakashi-fire',ctx,destination,false,ayakashiFire[ayakashiIndex++%5],1) : weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('mystbloom-phantom') ? play('mystbloom-fire'");
  t = replace(t, "if(weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('mystbloom-phantom')){showMystbloomKill(",
    "if(weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('ayakashi-phantom')){const n=Number(slot.slice(4));showMystbloomKill(n,ayakashiPicture(n).src);return play('ayakashi-'+slot,ctx,destination,true,ayakashiKills.get(slot),0.65);}" +
    "if(weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('mystbloom-phantom')){showMystbloomKill(");
  // Equip / reload / inspect sounds: media/ayakashi-phantom/{equip,reload,inspect}.wav.
  t = replace(t, "s.startsWith('mystbloom-phantom')?'mystbloom-phantom':", "s.startsWith('mystbloom-phantom')?'mystbloom-phantom':s.startsWith('ayakashi-phantom')?'ayakashi-phantom':");
  t = replace(t, "p=Promise.all(['equip','reload'].map(", "p=Promise.all((folder==='ayakashi-phantom'?['equip','reload','inspect']:['equip','reload']).map(");
  t = replace(t, "function stopRifleActions(){stopRifleAction('equip');stopRifleAction('reload');}",
    "function stopRifleActions(){stopRifleAction('equip');stopRifleAction('reload');stopRifleAction('inspect');}");
  t = replace(t, "function updateRifleActions(weapon,seconds,equipAt,reloadSince,audio,phase='running'){",
    "function updateRifleActions(weapon,seconds,equipAt,reloadSince,audio,phase='running',events=null){");
  t = replace(t, 'let rifleWeapon=null,rifleEquip=null,', 'let rifleInspect=null,rifleWeapon=null,rifleEquip=null,');
  return replace(t, 'rifleReloadStart=start;}}',
    "rifleReloadStart=start;}}" +
    "if(folder==='ayakashi-phantom'){if(reloading)stopRifleAction('inspect');else{const inspect=(events||[]).filter(e=>e.inspect&&e.at<=seconds).at(-1)?.at??null;" +
    "if(inspect!=null&&inspect!==rifleInspect){stopRifleAction('inspect');if(playRifleAction(folder,'inspect',audio,seconds-inspect))rifleInspect=inspect;}}}");
});
