// Weapon skin choices, and the sounds that come with a skin (RGX, Gaia and Champions Vandal, BlastX
// Recon and Helix Phantom, Singularity Sheriff, Prime Guardian).
(() => {
  if (window.__aimLocalAudio) return;
  window.__aimPlayerModel = localStorage.getItem('es-player-model') || 'jett';
  const folderHas = (weapon,id) => (window.__aimFolderSkins || []).some(s => s.weapon === weapon && s.id === id);
  const SKIN = 'es-vandal-skin';
  // skin-merge-v1: one skin, two ids (skin-merge.js). Saved ids move to the one Collection shows; the old id is
  // kept, so the choice comes back when the imported skins are gone.
  window.__aimSkinAlias = (weapon,id) => {
    // skin-state-parts-v1: VCT knives are one skin per color (the MVP pack, its outline from the first kill)
    if (weapon === 'melee' && window.__aimSkinStateParts === true && /^vct-202[56]-(sigil|karambit)-[a-z]+(-[a-z]+)?$/.test(id || '') && !id.endsWith('-mvp')) return id + '-mvp';
    const list = (window.__aimFolderSkins || []).filter(s => s.weapon === weapon);
    return id && list.find(s => s.replaces === id)?.id || list.find(s => s.id === id)?.sameAs || id;
  };
  const MERGED = ['vandal','phantom','sheriff','ghost','guardian','operator','warden','melee']; // skin-dedupe-v1: and knives
  for (const weapon of MERGED) {
    const [from,to] = (localStorage.getItem('es-skin-was-' + weapon) || '').split('>');
    if (to && localStorage.getItem('es-' + weapon + '-skin') === to && !folderHas(weapon,to)) localStorage.setItem('es-' + weapon + '-skin', from);
  }
  const savedVandal = localStorage.getItem(SKIN);
  if (savedVandal === 'holo-meridian') localStorage.setItem(SKIN, 'holo-meridian-level-2');/* holo-meridian-lvl2-only-v1 */
  else if (['kuronami-vandal-white', 'kuronami-vandal-purple'].includes(savedVandal)) { // not in Collection: the imported color when installed, else Standard
    const imported = savedVandal.replace('kuronami-vandal-', 'kuronami-vandal-all-');
    localStorage.setItem(SKIN, folderHas('vandal', imported) ? imported : 'kuronami-vandal-standard');
  }
  else if(savedVandal&&!folderHas('vandal',savedVandal)&&!['default-vandal','black-market-vandal','holo-meridian','holo-meridian-level-2','champions-vandal','champions-vandal-mvp','vct-2025-vandal','rgx-vandal-yellow','rgx-vandal-blue','gaia-vandal-orange','gaia-vandal-white','gaia-vandal-blue','primordium-vandal','primordium-vandal-cobalt','kuronami-vandal-standard','kuronami-vandal-black-red','prime-vandal','prime-vandal-orange','prime-vandal-blue','prime-vandal-yellow','singularity-vandal','rogue-vandal','rogue-vandal-white','evori-vandal-pink','solarstride-vandal-blue','solarstride-vandal-purple','prelude-vandal'/* rogue-vandal-v1 rogue-vandal-white-v1 evori-vandal-v1 solarstride-vandal-v1 prelude-vandal-v1 */].includes(savedVandal))localStorage.setItem(SKIN,'default-vandal');
  for (const weapon of MERGED) {
    const saved = localStorage.getItem('es-' + weapon + '-skin'), now = window.__aimSkinAlias(weapon,saved);
    if (now === saved) {
      // skin-dedupe-v1: the remembered id now plays itself (its pair switched over): remember the way back instead
      const [from,to] = (localStorage.getItem('es-skin-was-' + weapon) || '').split('>');
      if (saved && from === saved && to && to !== saved) localStorage.setItem('es-skin-was-' + weapon, to + '>' + saved);
      continue;
    }
    localStorage.setItem('es-skin-was-' + weapon, saved + '>' + now);
    localStorage.setItem('es-' + weapon + '-skin', now);
  }
  const savedMelee = localStorage.getItem('es-melee-skin');
  // reaver-karambit is the Reaver Karambit (Purple) tile now; it no longer turns into Champions 2021 Karambit.
  if (['silkleaf-fan', 'orange-butterfly'].includes(savedMelee)) localStorage.setItem('es-melee-skin', 'default');
  window.__aimMeleeSkin = localStorage.getItem('es-melee-skin') || 'default';
  function restoreSkin(weapon, choices, fallback = 'default', missing = fallback) {
    const key = 'es-' + weapon + '-skin';
    const saved = localStorage.getItem(key);
    if (saved === null) return missing;
    if (folderHas(weapon,saved) || choices.includes(saved)) return saved;
    localStorage.setItem(key, fallback);
    return fallback;
  }
  window.__aimPhantomSkin = restoreSkin('phantom', ['default', 'blastx-phantom', 'recon-phantom', 'recon-phantom-red', 'helix-phantom-purple', 'oni-phantom', 'mystbloom-phantom', 'mystbloom-phantom-blue', 'mystbloom-phantom-orange', 'mystbloom-phantom-purple','ayakashi-phantom','ayakashi-phantom-red','ayakashi-phantom-pink','ayakashi-phantom-blue'] /* oni-phantom-v1 mystbloom-phantom-v1 *//* ayakashi-phantom-v1 */, 'default', 'blastx-phantom');
  window.__aimSheriffSkin = restoreSkin('sheriff', ['default', 'singularity-sheriff', 'arcane-sheriff', 'kuronami-sheriff-white', 'kuronami-sheriff-black-red'] /* kuronami-sheriff-v1 */);
  window.__aimOperatorSkin = restoreSkin('operator', ['default', 'rogue-operator']);
  window.__aimGuardianSkin = restoreSkin('guardian', ['default', 'prime-guardian']);
  window.__aimWardenSkin = restoreSkin('warden', ['default']); // warden-skins-v1: imported skins only
  localStorage.setItem('es-classic-skin','default');
  window.__aimClassicSkin = 'default';
  window.__aimGhostSkin = restoreSkin('ghost', ['default', 'smite-ghost', 'phaseguard-ghost'] /* phaseguard-ghost-v1 */);
  localStorage.removeItem('es-frenzy-skin');
  window.__aimVandalSkin = localStorage.getItem(SKIN) || 'default-vandal';
  const primordiumReady=import('/local/primordium-audio.mjs').then(module=>window.__aimPrimordiumAudio=module);
  let decoder, killVoice, gaiaFireBuffer;
  const voices = new Set(), blastBuffers = new Map(), singularityBuffers = new Map(), rgxBuffers = new Map(), gaiaKills = new Map();
  function lazyAudio(load){let promise;return {then(resolve,reject){return (promise??=load()).then(resolve,reject)}};}
  function context() { return decoder ||= new AudioContext(); }
  const ids = ['fire', 'kill1', 'kill2', 'kill3', 'kill4', 'kill5'];
  // RGX Vandal: the shot and kills 1-5 the player had imported, at the 0.46 volume they had set.
  const RGX_VOLUME = 0.46;
  const rgxReady = lazyAudio(()=>Promise.all(ids.map(async name=>{try{const response=await fetch('/media/rgx-vandal-yellow/'+name+'.wav');if(!response.ok)throw Error('Missing RGX sound '+name);rgxBuffers.set(name,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('RGX audio:',error);}})));
  const skinReady = lazyAudio(()=>fetch('/media/gaia-vandal-orange/fire.wav').then(r=>{if(!r.ok)throw Error('Gaia firing sound unavailable');return r.arrayBuffer();}).then(bytes=>context().decodeAudioData(bytes)).then(buffer=>{gaiaFireBuffer=buffer;}).catch(error=>console.warn('Gaia firing sound:',error)));
  const gaiaKillsReady= lazyAudio(()=>Promise.all([1,2,3,4,5].map(async stage=>{try{const response=await fetch('/media/gaia-vandal-orange/kill'+stage+'.mp3');if(!response.ok)throw Error('Missing Gaia kill sound '+stage);gaiaKills.set('kill'+stage,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Gaia kill sound:',stage,error);}})));
  const blastReady = lazyAudio(()=>Promise.all(['fire','kill1','kill2','kill3','kill4','kill5'].map(async name=>{try{const response=await fetch('/media/blastx-phantom/'+name+(name==='fire'?'.wav':'.mp3'));if(!response.ok)throw Error('Missing BlastX sound '+name);blastBuffers.set(name,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('BlastX audio:',error);}})));
  const reconBuffers=new Map();
  const reconReady= lazyAudio(()=>Promise.all([1,2,3,4,5].map(async stage=>{try{const response=await fetch('/media/recon-phantom/kill'+stage+'.mp3');if(!response.ok)throw Error('Missing Recon kill sound '+stage);reconBuffers.set('kill'+stage,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Recon kill sound:',stage,error);}})));
  const oniKills=new Map();
  const oniReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async n=>{try{const r=await fetch('/media/oni-phantom/kill'+n+'.wav');if(!r.ok)throw Error('Missing Oni kill '+n);oniKills.set('kill'+n,await context().decodeAudioData(await r.arrayBuffer()));}catch(e){console.warn('Oni audio:',e);}})));
  const helixKillBuffers=new Map();
  let helixFireBuffer;
  /* mystbloom-phantom-audio-v1: fire takes, kill sequences (user's mystbloom_N_kills.zip: sound + picture) for the Mystbloom Phantom */
  const mystbloomFire=[],mystbloomKills=new Map();let mystbloomIndex=0,mystbloomIconEl=null;
  const mystbloomReady=lazyAudio(()=>Promise.all([...[1,2,3,4,5].map(async n=>{try{const r=await fetch('/media/mystbloom-phantom/'+'fire'+n+'.wav');if(!r.ok)throw Error('Missing Mystbloom fire '+n);mystbloomFire[n-1]=await context().decodeAudioData(await r.arrayBuffer());}catch(e){console.warn('Mystbloom audio:',e);}}),...[1,2,3,4,5].map(async n=>{try{const r=await fetch('/media/mystbloom-phantom/'+'kill'+n+'.mp3');if(!r.ok)throw Error('Missing Mystbloom kill '+n);mystbloomKills.set('kill'+n,await context().decodeAudioData(await r.arrayBuffer()));}catch(e){console.warn('Mystbloom audio:',e);}})]));
  const mystbloomIcons=new Map();function mystbloomIcon(n,src='/media/mystbloom-phantom/'+'kill'+n+'.png'){let image=mystbloomIcons.get(src);if(!image){image=new Image();image.decoding='async';image.src=src;mystbloomIcons.set(src,image);}return image;}
  /* ayakashi-finisher-v3 */let ayakashiFinisher=null;const ayakashiFinisherReady=lazyAudio(()=>fetch('/media/ayakashi-phantom/finisher.wav').then(r=>{if(!r.ok)throw Error('Missing Ayakashi finisher sound');return r.arrayBuffer();}).then(b=>context().decodeAudioData(b)).then(b=>{ayakashiFinisher=b;}).catch(e=>console.warn('Ayakashi finisher sound:',e)));function preloadMystbloomIcons(){for(const n of [1,2,3,4,5])mystbloomIcon(n);}/* ayakashi-phantom-v1 */const ayakashiFire=[],ayakashiKills=new Map();let ayakashiIndex=0;const ayakashiReady=lazyAudio(()=>Promise.all([...[1,2,3,4,5].map(n=>['fire'+n,b=>{ayakashiFire[n-1]=b;}]),...[1,2,3,4,5].map(n=>['kill'+n,b=>{ayakashiKills.set('kill'+n,b);}])].map(async([name,set])=>{try{const r=await fetch('/media/ayakashi-phantom/'+name+'.wav');if(!r.ok)throw Error('Missing Ayakashi '+name);set(await context().decodeAudioData(await r.arrayBuffer()));}catch(e){console.warn('Ayakashi audio:',e);}})));function ayakashiPicture(n){const chroma=/-(red|pink|blue)$/.exec(window.__aimPhantomSkin||'');return mystbloomIcon(n,'/media/ayakashi-phantom/kill'+n+(chroma?'-'+chroma[1]:'')+'.png');}
  function showMystbloomKill(n,src){try{if(!document.body)return;if(!mystbloomIconEl){mystbloomIconEl=document.createElement('img');mystbloomIconEl.setAttribute('aria-hidden','true');mystbloomIconEl.style.cssText='position:fixed;left:50%;bottom:15vh;width:min(170px,19vh);height:auto;transform:translateX(-50%);pointer-events:none;z-index:40;opacity:0;will-change:transform,opacity';document.body.appendChild(mystbloomIconEl);}mystbloomIconEl.src=src||mystbloomIcon(n).src;mystbloomIconEl.getAnimations().forEach(a=>a.cancel());mystbloomIconEl.animate([{opacity:0,transform:'translateX(-50%) scale(1.35)'},{opacity:1,transform:'translateX(-50%) scale(1)',offset:.08},{opacity:1,transform:'translateX(-50%) scale(1)',offset:.75},{opacity:0,transform:'translateX(-50%) scale(.96)'}],{duration:n===5?2600:1700,easing:'ease-out',fill:'forwards'});}catch(e){console.warn('Mystbloom kill picture:',e);}}
  // default-kills-v1 (14 Nov 2026): kill sequence (sound + banner picture, 1-5 kills) for every gun whose skin has
  // no kill set of its own (default skins, Smite Ghost, Classic, Spectre, Bucky...) and for Headhunter, Tour de
  // Force and Blade Storm. Files in site/media/default-kills/. Melee is left alone.
  const defaultKillBuffers=new Map();
  const defaultKillsReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async stage=>{try{const response=await fetch('/media/default-kills/kill'+stage+'.mp3');if(!response.ok)throw Error('Missing default kill sound '+stage);defaultKillBuffers.set('kill'+stage,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Default kill sound:',stage,error);}})));
  const helixKillsReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async stage=>{try{const response=await fetch('/media/helix-phantom-purple/kill'+stage+'.mp3');if(!response.ok)throw Error('Missing Helix kill sound '+stage);helixKillBuffers.set('kill'+stage,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Helix kill sound:',stage,error);}})));
  const kuronamiKillBuffers=new Map();
  const kuronamiSheriffFire=[],kuronamiSheriffActions=new Map();let kuronamiSheriffIndex=0;
  const kuronamiSheriffReady=lazyAudio(()=>Promise.all([...['equip','reload','inspect'],...[1,2,3,4,5].map(n=>'fire'+n)].map(async name=>{try{const r=await fetch('/media/kuronami-sheriff/'+name+'.wav');if(!r.ok)throw Error('Missing Kuronami Sheriff '+name);const b=await context().decodeAudioData(await r.arrayBuffer());if(name.startsWith('fire'))kuronamiSheriffFire[Number(name.slice(4))-1]=b;else kuronamiSheriffActions.set(name,b);}catch(e){console.warn('Kuronami Sheriff audio:',e);}})));
  const kuronamiFireBuffers=[];let kuronamiFireIndex=0;
  const kuronamiKillsReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async stage=>{try{const response=await fetch('/media/kuronami-vandal-white/kill'+stage+'.mp3');if(!response.ok)throw Error('Missing Kuronami kill sound '+stage);kuronamiKillBuffers.set('kill'+stage,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Kuronami kill sound:',stage,error);}})));
  const kuronamiFireReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async stage=>{try{const response=await fetch('/media/kuronami-vandal-white/fire'+stage+'.wav');if(!response.ok)throw Error('Missing Kuronami firing layer '+stage);kuronamiFireBuffers[stage-1]=await context().decodeAudioData(await response.arrayBuffer());}catch(error){console.warn('Kuronami fire sound:',stage,error);}})));
  const helixFireReady=lazyAudio(()=>fetch('/media/helix-phantom-purple/fire.wav').then(response=>{if(!response.ok)throw Error('Missing Helix fire sound');return response.arrayBuffer();}).then(bytes=>context().decodeAudioData(bytes)).then(buffer=>{helixFireBuffer=buffer;}).catch(error=>console.warn('Helix fire sound:',error)));
  /* prime-vandal-v1: Prime Vandal fire takes + kill banner sounds (tools/build-prime-vandal-audio.py) */
  const primeFire=[],primeKills=new Map();let primeFireIndex=0;
  /* rogue-vandal-audio-v1: Rogue Vandal fire takes (tools/build-rogue-vandal-audio.py), both chromas */
  const rogueVandalFire=[];let rogueVandalIndex=0;
  const phaseguardFire=[];let phaseguardFireIndex=0;
  const phaseguardReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async n=>{try{const response=await fetch('/media/phaseguard-ghost/fire'+n+'.wav');if(!response.ok)throw Error('Missing Phaseguard fire '+n);phaseguardFire[n-1]=await context().decodeAudioData(await response.arrayBuffer());}catch(error){console.warn('Phaseguard audio:',error);}})));
  const rogueVandalReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async n=>{try{const response=await fetch('/media/rogue-vandal/fire'+n+'.wav');if(!response.ok)throw Error('Missing Rogue Vandal sound fire'+n);rogueVandalFire[n-1]=await context().decodeAudioData(await response.arrayBuffer());}catch(error){console.warn('Rogue Vandal audio:',error);}})));
  /* evori-vandal-audio-v1: Evori Dreamwings Vandal fire takes + kill sounds 1-5 (tools/build-evori-vandal-audio.py) */
  const evoriVandalFire=[],evoriVandalKills=new Map();let evoriVandalIndex=0;
  /* solarstride-vandal-v1: Solarstride Vandal fire takes + kill sounds 1-5 (tools/build-solarstride-vandal-audio.py), both chromas */
  const solarstrideFire=[],solarstrideKills=new Map();let solarstrideIndex=0;
  /* prelude-vandal-v1: Prelude to Chaos Vandal fire takes 1-5 (tools/build-prelude-vandal-audio.py); kills keep the default sounds */
  const preludeFire=[],preludeKills=new Map();let preludeIndex=0;
  /* prelude-vandal-kills-v1: kill sound + kill icon pop-in for the Prelude to Chaos Vandal only */
  const preludeKillsReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async n=>{try{const response=await fetch('/media/prelude-vandal/kill'+n+'.mp3');if(!response.ok)throw Error('Missing Prelude to Chaos kill sound '+n);preludeKills.set('kill'+n,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Prelude to Chaos Vandal audio:',error);}})));
  const preludeIcons=[1,2,3,4,5].map(n=>{const image=new Image();image.decoding='async';image.src='/media/prelude-vandal/kill'+n+'.png';return image;});let preludeIconEl=null,preludeIconTimer=0;
  function showPreludeKill(n){try{if(!document.body)return;if(!preludeIconEl){preludeIconEl=document.createElement('img');preludeIconEl.setAttribute('aria-hidden','true');preludeIconEl.style.cssText='position:fixed;left:50%;bottom:17vh;width:min(150px,17vh);height:auto;transform:translateX(-50%);pointer-events:none;z-index:40;opacity:0;will-change:transform,opacity';document.body.appendChild(preludeIconEl);}preludeIconEl.src=preludeIcons[n-1].src;preludeIconEl.getAnimations().forEach(a=>a.cancel());preludeIconEl.animate([{opacity:0,transform:'translateX(-50%) scale(1.35)'},{opacity:1,transform:'translateX(-50%) scale(1)',offset:.08},{opacity:1,transform:'translateX(-50%) scale(1)',offset:.75},{opacity:0,transform:'translateX(-50%) scale(.96)'}],{duration:n===5?2600:1700,easing:'ease-out',fill:'forwards'});}catch(error){console.warn('Prelude to Chaos kill icon:',error);}}
  const preludeReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async n=>{try{const response=await fetch('/media/prelude-vandal/fire'+n+'.wav');if(!response.ok)throw Error('Missing Prelude to Chaos Vandal sound fire'+n);preludeFire[n-1]=await context().decodeAudioData(await response.arrayBuffer());}catch(error){console.warn('Prelude to Chaos Vandal audio:',error);}})));
  const solarstrideReady=lazyAudio(()=>Promise.all([...[1,2,3,4,5].map(n=>'fire'+n),...[1,2,3,4,5].map(n=>'kill'+n)].map(async name=>{try{const response=await fetch('/media/solarstride-vandal/'+name+'.wav');if(!response.ok)throw Error('Missing Solarstride Vandal sound '+name);const buffer=await context().decodeAudioData(await response.arrayBuffer());if(name.startsWith('fire'))solarstrideFire[Number(name.slice(4))-1]=buffer;else solarstrideKills.set(name,buffer);}catch(error){console.warn('Solarstride Vandal audio:',error);}})));
  const evoriVandalReady=lazyAudio(()=>Promise.all([...[1,2,3,4,5].map(n=>'fire'+n),...[1,2,3,4,5].map(n=>'kill'+n)].map(async name=>{try{const response=await fetch('/media/evori-vandal/'+name+'.wav');if(!response.ok)throw Error('Missing Evori Vandal sound '+name);const buffer=await context().decodeAudioData(await response.arrayBuffer());if(name.startsWith('fire'))evoriVandalFire[Number(name.slice(4))-1]=buffer;else evoriVandalKills.set(name,buffer);}catch(error){console.warn('Evori Vandal audio:',error);}})));
  /* singularity-vandal-v1: Singularity Vandal fire takes + kill banner sounds (tools/build-singularity-vandal-audio.py) */
  const singularityVandalFire=[],singularityVandalKills=new Map();let singularityVandalIndex=0;
  const singularityVandalReady=lazyAudio(()=>Promise.all([...[1,2,3,4,5].map(n=>'fire'+n),...[1,2,3,4,5].map(n=>'kill'+n)].map(async name=>{try{const response=await fetch('/media/singularity-vandal/'+name+'.wav');if(!response.ok)throw Error('Missing Singularity Vandal sound '+name);const buffer=await context().decodeAudioData(await response.arrayBuffer());if(name.startsWith('fire'))singularityVandalFire[Number(name.slice(4))-1]=buffer;else singularityVandalKills.set(name,buffer);}catch(error){console.warn('Singularity Vandal audio:',error);}})));
  const primeReady=lazyAudio(()=>Promise.all([...[1,2,3,4,5].map(n=>'fire'+n),...[1,2,3,4,5].map(n=>'kill'+n)].map(async name=>{try{const response=await fetch('/media/prime-vandal/'+name+'.wav');if(!response.ok)throw Error('Missing Prime Vandal sound '+name);const buffer=await context().decodeAudioData(await response.arrayBuffer());if(name.startsWith('fire'))primeFire[Number(name.slice(4))-1]=buffer;else primeKills.set(name,buffer);}catch(error){console.warn('Prime Vandal audio:',error);}})));
  /* champions-vandal-2021-v1 */const championsBuffers=new Map();
  const championsActions=import('/local/champions-2021-audio.mjs');
  const midasBuffers = new Map();
  let midasFireIndex = 0;
  const midasTakes = ['fire1', 'fire2', 'fire3', 'fire4', 'fire5'];
  const midasReady = lazyAudio(() => Promise.all([...midasTakes, ...ids.slice(1)].map(async name => {
    const extension = name.startsWith('fire') ? 'wav' : 'mp3';
    try {
      const response = await fetch('/media/vct-2025-vandal/' + name + '.' + extension);
      if (!response.ok) throw Error('Missing Champions 2025 sound ' + name);
      midasBuffers.set(name, await context().decodeAudioData(await response.arrayBuffer()));
    } catch (error) {
      console.warn('Champions 2025 audio:', error);
    }
  })));
  const championsReady= lazyAudio(()=>Promise.all(['fire','kill1','kill2','kill3','kill4','kill5'].map(async name=>{try{const response=await fetch('/media/champions-vandal/'+name+'.wav');if(!response.ok)throw Error('Missing Champions sound '+name);championsBuffers.set(name,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Champions audio:',name,error);}})));
  const singularityReady = lazyAudio(()=>Promise.all(ids.map(async name=>{try{const response=await fetch('/media/singularity-sheriff/'+name+(name==='fire'?'.wav':'.mp3'));if(!response.ok)throw Error('Missing Singularity sound '+name);singularityBuffers.set(name,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Singularity audio:',error);}})));
  const rogueBuffers=new Map();
  const rogueReady= lazyAudio(()=>Promise.all(ids.map(async name=>{try{const response=await fetch('/media/rogue-operator/'+name+(name==='fire'?'.wav':'.mp3'));if(!response.ok)throw Error('Missing Rogue sound '+name);rogueBuffers.set(name,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Rogue audio:',error);}})));
  const guardianBuffers=new Map(),guardianBuses=new WeakMap(),guardianVoices=new Set(),guardianActions=new Map();
  const guardianVolumes={fire:4,reload:1.5,kill:.65};
  let guardianWeapon=null,guardianEquip=null,guardianReload=null,guardianSeconds=-Infinity;
  const guardianReady= lazyAudio(()=>Promise.all(['fire','reload','kill1','kill2','kill3','kill4','kill5'].map(async name=>{try{const response=await fetch('/media/prime-guardian/'+name+(name.startsWith('kill')?'.mp3':'.wav'));if(!response.ok)throw Error('Missing Prime Guardian sound '+name);guardianBuffers.set(name,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Prime Guardian audio:',error);}})));
  const tourFireBuffers=[];let tourFireIndex=0;
  const tourReady= lazyAudio(()=>Promise.all([1,2,3,4,5].map(async number=>{try{const response=await fetch('/media/tour-de-force/fire-'+number+'.wav');if(!response.ok)throw Error('Missing Tour de Force firing sound '+number);tourFireBuffers[number-1]=await context().decodeAudioData(await response.arrayBuffer());}catch(error){console.warn('Tour de Force audio:',error);}})));
  /* aim-bucky-altfire: Bucky right-click shot, 3 takes built by previews/bucky-alt/build-sound.py */
  const buckyAltBuffers=[];let buckyAltIndex=0;
  const buckyAltReady=lazyAudio(()=>Promise.all([1,2,3].map(async number=>{try{const response=await fetch('/media/bucky-alt/fire-'+number+'.wav');if(!response.ok)throw Error('Missing Bucky alt-fire sound '+number);buckyAltBuffers[number-1]=await context().decodeAudioData(await response.arrayBuffer());}catch(error){console.warn('Bucky alt-fire audio:',error);}})));
  const primordiumKills=new Map();
  const arcaneKills=new Map();
  const arcaneKillsReady=lazyAudio(()=>Promise.all([1,2,3,4,5].map(async stage=>{try{const response=await fetch('/media/arcane-sheriff-kills/kill'+stage+'.mp3');if(!response.ok)throw Error('Missing Arcane kill '+stage);arcaneKills.set('kill'+stage,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Arcane kill sound:',stage,error);}})));
  let primordiumFireBuffer;
  const primordiumFireReady= lazyAudio(()=>fetch('/media/primordium-vandal/fire.wav').then(r=>{if(!r.ok)throw Error('Missing Primordium fire');return r.arrayBuffer();}).then(bytes=>context().decodeAudioData(bytes)).then(buffer=>{primordiumFireBuffer=buffer;}).catch(error=>console.warn('Primordium fire sound:',error)));
  const primordiumKillsReady= lazyAudio(()=>Promise.all([1,2,3,4,5].map(async stage=>{try{const response=await fetch('/media/primordium-vandal/kill'+stage+'.mp3');if(!response.ok)throw Error('Missing Primordium kill '+stage);primordiumKills.set('kill'+stage,await context().decodeAudioData(await response.arrayBuffer()));}catch(error){console.warn('Primordium kill sound:',stage,error);}})));
  const rifleActionManifests=new Set(['default-vandal','holo-meridian','rgx-vandal-yellow','gaia-vandal-orange','prelude-vandal','vct-2025-vandal','solarstride-vandal','singularity-vandal']);
  const rifleBuffers=new Map(),rifleLoads=new Map(),rifleVoices=new Map();/* rifle-action-audio-v1 */
  window.__aimPrepareSkinAudio=()=>prepareSelectedAudio();
  function isLegion(id){return /^legion-vandal(?:-v[123])?$/.test(id);}
  const legionSounds=new Map();
  let legionTake=0;
  const legionReady=lazyAudio(async()=>{
    const names=['finisher',...[1,2,3,4,5].flatMap(i=>['fire'+i,'kill'+i])];
    await Promise.all(names.map(async name=>{
      try{
        const r=await fetch('/media/legion-vandal/'+name+'.wav');
        if(!r.ok)throw Error('Missing '+name);
        legionSounds.set(name,await context().decodeAudioData(await r.arrayBuffer()));
      }catch(e){console.warn('Legion audio',name,e);}
    }));
  });
  function prepareSelectedAudio(){
    const jobs=[tourReady,buckyAltReady,defaultKillsReady,rifleReady('default-vandal')];
    const vandal=window.__aimVandalSkin,phantom=window.__aimPhantomSkin,sheriff=window.__aimSheriffSkin,operator=window.__aimOperatorSkin;
    if(vandal==='holo-meridian')jobs.push(rifleReady('holo-meridian'));
    if(vandal?.startsWith('rgx-vandal-'))jobs.push(rgxReady);
    if(vandal?.startsWith('gaia-vandal-'))jobs.push(skinReady,gaiaKillsReady);
    if(vandal==='champions-vandal'||vandal==='champions-vandal-mvp')jobs.push(championsReady,championsActions.then(m=>m.ready(context)));
    if(vandal==='vct-2025-vandal')jobs.push(midasReady);
    if(vandal?.startsWith('prime-vandal'))jobs.push(primeReady);
    if(vandal==='singularity-vandal')jobs.push(singularityVandalReady);
    if(vandal==='evori-vandal-pink')jobs.push(evoriVandalReady);
    if(vandal?.startsWith('solarstride-vandal-'))jobs.push(solarstrideReady);
    if(isLegion(vandal))jobs.push(legionReady);
    if(vandal==='prelude-vandal')jobs.push(preludeReady,preludeKillsReady);
    if(vandal==='rogue-vandal'||vandal==='rogue-vandal-white')jobs.push(rogueVandalReady);
    if(vandal?.startsWith('primordium-vandal'))jobs.push(primordiumFireReady,primordiumKillsReady);
    if(vandal?.startsWith('kuronami-vandal-'))jobs.push(kuronamiFireReady,kuronamiKillsReady);
    if(phantom==='oni-phantom')jobs.push(oniReady);
    if(phantom==='blastx-phantom')jobs.push(blastReady);
    if(phantom?.startsWith('recon-phantom'))jobs.push(reconReady);
    if(phantom==='helix-phantom-purple')jobs.push(helixKillsReady,helixFireReady);
    if(phantom?.startsWith('mystbloom-phantom')){jobs.push(mystbloomReady);preloadMystbloomIcons();}if(phantom?.startsWith('ayakashi-phantom')){jobs.push(ayakashiReady,ayakashiFinisherReady);for(const n of [1,2,3,4,5])ayakashiPicture(n);}
    if(sheriff?.startsWith('kuronami-sheriff-'))jobs.push(kuronamiSheriffReady,kuronamiKillsReady);
    if(sheriff==='singularity-sheriff')jobs.push(singularityReady);
    if(sheriff==='arcane-sheriff')jobs.push(arcaneKillsReady,window.__aimArcaneAudio?.ready);
    if(operator==='rogue-operator'||vandal==='rogue-vandal'||vandal==='rogue-vandal-white')jobs.push(rogueReady);
    if(window.__aimGhostSkin==='phaseguard-ghost')jobs.push(phaseguardReady);
    if(window.__aimGuardianSkin==='prime-guardian')jobs.push(guardianReady);
    for(const weapon of ['vandal','phantom','operator'])jobs.push(rifleReady(rifleFolder(weapon)));/* rifle-action-audio-v1 */
    return Promise.all(jobs);
  }
  const ready=prepareSelectedAudio();
  function guardianBus(ctx,destination,name){let buses=guardianBuses.get(destination);if(!buses){buses=new Map();guardianBuses.set(destination,buses);}let gain=buses.get(name);if(!gain){gain=ctx.createGain();gain.gain.value=guardianVolumes[name];gain.connect(destination);buses.set(name,gain);}return gain;}
  function stopGuardianAction(name){const source=guardianActions.get(name);if(source){guardianActions.delete(name);guardianVoices.delete(source);try{source.stop();}catch{}source.disconnect();if(killVoice===source)killVoice=null;}}
  function stopGuardian(){for(const source of guardianVoices){try{source.stop();}catch{}source.disconnect();if(killVoice===source)killVoice=null;}guardianVoices.clear();guardianActions.clear();}
  function playGuardian(name,ctx,destination,elapsed=0){
    const buffer=guardianBuffers.get(name);if(!buffer||elapsed>=buffer.duration||ctx.state==='closed')return false;
    const isKill=name.startsWith('kill'),channel=isKill?'kill':name;
    if(name==='fire')stopGuardianAction('reload');else stopGuardianAction(channel);
    if(isKill&&killVoice){try{killVoice.stop();}catch{}}
    if(guardianVoices.size>=8){const activeKill=guardianActions.get('kill');let oldest;for(const voice of guardianVoices)if(voice!==activeKill){oldest=voice;break;}if(oldest){guardianVoices.delete(oldest);try{oldest.stop();}catch{}oldest.disconnect();}}
    const source=ctx.createBufferSource();source.__aimSlot='prime-guardian-'+name;source.buffer=buffer;source.connect(guardianBus(ctx,destination,channel));guardianVoices.add(source);if(name!=='fire')guardianActions.set(channel,source);if(isKill)killVoice=source;
    source.onended=()=>{source.disconnect();guardianVoices.delete(source);if(guardianActions.get(channel)===source)guardianActions.delete(channel);if(killVoice===source)killVoice=null;};source.start(0,Math.max(0,elapsed));return true;
  }
  async function warmGuardian(audio){await prepareSelectedAudio();await (await primordiumReady).warm(audio);if(window.__aimGuardianSkin!=='prime-guardian')return;await guardianReady;const output=audio?.ensure();if(output)for(const name of ['fire','reload','kill'])guardianBus(output.context,output.master,name);}
  function updateGuardian(weapon,seconds,equipAt,reloadSince,audio,phase='running'){window.__aimPrimordiumAudio?.update(weapon,seconds,equipAt,reloadSince,audio,phase);
    const selected=weapon==='guardian'&&window.__aimGuardianSkin==='prime-guardian';
    const rewound=seconds<guardianSeconds,settings=audio?.settings?.current,muted=settings&&(settings.enabled===false||settings.volume<=0);
    if(settings?.killSound===false)stopGuardianAction('kill');
    if(phase!=='running'||muted||rewound)stopGuardian();
    if(!selected||phase!=='running'||muted){if(phase==='running'&&!muted&&!rewound)stopGuardianAction('reload');guardianWeapon=selected?weapon:null;guardianEquip=equipAt;guardianReload=reloadSince;guardianSeconds=seconds;return;}
    const entering=guardianWeapon!==weapon||rewound;
    if(entering||guardianEquip!==equipAt)stopGuardianAction('reload');
    const reloading=reloadSince!=null&&reloadSince>=0;
    if(reloading&&(entering||guardianReload==null||reloadSince<guardianReload-.0001)){const output=audio?.ensure();if(output)playGuardian('reload',output.context,output.master,reloadSince);}
    else if(!reloading)stopGuardianAction('reload');
    if(guardianVoices.size&&audio?.settings?.current&&(audio.settings.current.enabled===false||audio.settings.current.volume<=0))stopGuardian();
    guardianWeapon=weapon;guardianEquip=equipAt;guardianReload=reloadSince;guardianSeconds=seconds;
  }
  addEventListener('pagehide',stopGuardian);
  const sheriffActionVoices=new Map();let sheriffActionWeapon=null,sheriffActionEquip=null,sheriffActionReload=null,sheriffActionInspect=null,sheriffActionSeconds=-Infinity;
  function stopSheriffActions(){for(const s of sheriffActionVoices.values()){try{s.stop();}catch{}s.disconnect();}sheriffActionVoices.clear();}
  function playSheriffAction(name,audio,elapsed){const output=audio?.ensure(),buffer=kuronamiSheriffActions.get(name);if(!output||!buffer||elapsed<0||elapsed>=buffer.duration)return;
    const old=sheriffActionVoices.get(name);if(old){try{old.stop();}catch{}old.disconnect();}
    const source=output.context.createBufferSource(),gain=output.context.createGain();source.__aimSlot='kuronami-sheriff-'+name;source.buffer=buffer;gain.gain.value=.8;source.connect(gain);gain.connect(output.master);sheriffActionVoices.set(name,source);source.onended=()=>{source.disconnect();gain.disconnect();if(sheriffActionVoices.get(name)===source)sheriffActionVoices.delete(name);};source.start(0,elapsed);
  }
  function updateKuronamiSheriff(weapon,seconds,equipAt,reloadSince,events,audio,phase='running'){
    const selected=weapon==='sheriff'&&window.__aimSheriffSkin?.startsWith('kuronami-sheriff-'),settings=audio?.settings?.current,muted=settings&&(settings.enabled===false||settings.volume<=0),rewound=seconds<sheriffActionSeconds;
    if(!selected||phase!=='running'||muted||rewound){stopSheriffActions();sheriffActionWeapon=null;sheriffActionEquip=null;sheriffActionReload=null;sheriffActionInspect=null;sheriffActionSeconds=seconds;return;}
    const entering=sheriffActionWeapon!==weapon,reloading=reloadSince!=null&&reloadSince>=0;
    const inspect=(events||[]).filter(e=>e.inspect&&e.at<=seconds).at(-1)?.at??null;
    if(equipAt!=null&&(entering||sheriffActionEquip!==equipAt)){stopSheriffActions();playSheriffAction('equip',audio,Math.max(0,seconds-equipAt));}
    if(reloading&&(entering||sheriffActionReload==null||reloadSince<sheriffActionReload-.0001)){stopSheriffActions();playSheriffAction('reload',audio,reloadSince);}
    if(!reloading&&inspect!=null&&inspect!==sheriffActionInspect){stopSheriffActions();playSheriffAction('inspect',audio,Math.max(0,seconds-inspect));}
    sheriffActionWeapon=weapon;sheriffActionEquip=equipAt;sheriffActionReload=reloadSince;sheriffActionInspect=inspect;sheriffActionSeconds=seconds;
  }
  addEventListener('pagehide',stopSheriffActions);
  /* rifle-action-audio-v1 (3 Dec 2026): each Vandal / Phantom / Operator skin's own equip + reload sound
     (media/<folder>/equip.wav + reload.wav, tools/build-skin-equip-reload-audio.py). Champions Vandal keeps
     champions-2021-audio.mjs; Primordium keeps its reload timeline (primordium-audio.mjs) and only gets equip here. */
  const RIFLE_RELOAD_TIME={vandal:2.5,phantom:2.5,operator:3.7};
  function rifleFolder(weapon){
    if(weapon==='phantom'){const s=window.__aimPhantomSkin||'';return s==='blastx-phantom'||s==='oni-phantom'||s==='helix-phantom-purple'?s:s.startsWith('mystbloom-phantom')?'mystbloom-phantom':s.startsWith('ayakashi-phantom')?'ayakashi-phantom':s.startsWith('recon-phantom')?'recon-phantom':'default-phantom';}
    if(weapon==='operator')return window.__aimOperatorSkin==='rogue-operator'?'rogue-operator':'default-operator';
    if(weapon!=='vandal')return null;
    const s=window.__aimVandalSkin||'';
    if(s==='holo-meridian-level-2')return 'holo-meridian';
    if(/^champions-vandal(?:-mvp)?$/.test(s))return null;
    for(const [prefix,folder] of [['rgx-vandal-','rgx-vandal-yellow'],['gaia-vandal-','gaia-vandal-orange'],['primordium-vandal','primordium-vandal'],['kuronami-vandal-','kuronami-vandal-white'],['prime-vandal','prime-vandal'],['rogue-vandal','rogue-vandal'],['evori-vandal','evori-vandal'],['solarstride-vandal-','solarstride-vandal']])if(s.startsWith(prefix))return folder;
    return ['vct-2025-vandal','singularity-vandal','prelude-vandal'].includes(s)?s:isLegion(s)?'legion-vandal':'default-vandal';
  }
  function rifleReady(folder){if(!folder)return Promise.resolve();if(rifleActionManifests.has(folder)){
    const custom=window.__aimVandalAudio;
    return custom?.load(folder)??Promise.resolve();
  }let p=rifleLoads.get(folder);if(!p){p=Promise.all(((folder==='ayakashi-phantom'||folder==='legion-vandal')?['equip','reload','inspect']:['equip','reload']).map(async name=>{try{const r=await fetch('/media/'+folder+'/'+name+'.wav');if(!r.ok)throw Error('Missing '+folder+' '+name);rifleBuffers.set(folder+'/'+name,await context().decodeAudioData(await r.arrayBuffer()));}catch(e){console.warn('Rifle action audio:',e);}}));rifleLoads.set(folder,p);}return p;}
  function stopRifleAction(name){const v=rifleVoices.get(name);if(!v)return;rifleVoices.delete(name);
    if(v.folder==='holo-meridian'){
      const now=v.source.context.currentTime;
      v.gain.gain.setTargetAtTime(0,now,.006);
      try{v.source.stop(now+.025);return;}catch{}
    }else{try{v.source.stop();}catch{}}
    v.source.disconnect();v.gain.disconnect();
  }
  function stopRifleActions(){stopRifleAction('equip');stopRifleAction('reload');stopRifleAction('inspect');}
  function playRifleAction(folder,name,audio,elapsed,action=name){const buffer=window.__aimVandalAudio?.buffer(folder,action)??rifleBuffers.get(folder+'/'+action);if(!buffer){rifleReady(folder);return false;}if(elapsed<0||elapsed>=buffer.duration)return true;const output=audio?.ensure();if(!output)return true;
    stopRifleAction(name);const source=output.context.createBufferSource(),gain=output.context.createGain();source.__aimSlot='rifle-'+folder+'-'+action;source.buffer=buffer;gain.gain.value=.8;source.connect(gain);gain.connect(output.master);const voice={source,gain,folder};rifleVoices.set(name,voice);source.onended=()=>{if(rifleVoices.get(name)===voice)rifleVoices.delete(name);source.disconnect();gain.disconnect();};source.start(0,elapsed);return true;}
  let rifleWeapon=null,rifleSoundPack=null,rifleEquip=null,rifleReloadStart=null,rifleReloadLast=null,rifleInspect=-Infinity,rifleSeconds=-Infinity;
  function updateRifleActions(weapon,seconds,equipAt,reloadSince,audio,phase='running',events=null,ads=0,equipRate=1){
    const folder=rifleFolder(weapon),settings=audio?.settings?.current,muted=settings&&(settings.enabled===false||settings.volume<=0),rewound=seconds<rifleSeconds;
    rifleSeconds=seconds;
    if(!folder||phase!=='running'||muted||rewound){stopRifleActions();rifleWeapon=rifleSoundPack=null;rifleEquip=null;rifleReloadStart=null;rifleReloadLast=null;rifleInspect=-Infinity;return;}
    if(weapon!==rifleWeapon||folder!==rifleSoundPack){stopRifleActions();rifleWeapon=weapon;rifleSoundPack=folder;rifleEquip=null;rifleReloadStart=null;rifleReloadLast=null;rifleInspect=-Infinity;}
    const reloading=reloadSince!=null&&reloadSince>=0;
    // Reload cleared before it was done (fired, cancelled): cut the sound. A finished reload keeps its tail.
    if(!reloading&&rifleReloadLast!=null&&rifleReloadLast<RIFLE_RELOAD_TIME[weapon]*.94)stopRifleAction('reload');
    if(!reloading){rifleReloadStart=null;rifleReloadLast=null;}
    if(equipAt!=null&&equipAt!==rifleEquip){
      stopRifleActions();
      const fast=weapon==='vandal'&&equipRate>1;
      if(playRifleAction(fast?'default-vandal':folder,'equip',audio,seconds-equipAt,fast?'equipFast':'equip'))rifleEquip=equipAt;
    }
    if(folder==='holo-meridian'){
      const event=events?.at(-1);
      if(reloading||ads>0||!event?.inspect)stopRifleAction('inspect');
      else if(event.at!==rifleInspect&&seconds>=event.at&&seconds-event.at<.2){
        if(playRifleAction(folder,'inspect',audio,seconds-event.at)){rifleInspect=event.at;stopRifleAction('equip');}
      }
    }
    if(reloading){const start=seconds-reloadSince;rifleReloadLast=reloadSince;
      if(folder!=='primordium-vandal'&&(rifleReloadStart==null||Math.abs(start-rifleReloadStart)>.02)){stopRifleAction('equip');if(playRifleAction(folder,'reload',audio,reloadSince))rifleReloadStart=start;}}
    if(folder==='legion-vandal'){
      const event=events?.at(-1);
      if(reloading||!event?.inspect||event.at<(equipAt??-Infinity)){
        stopRifleAction('inspect');
        rifleInspect=null;
      }else if(event.at<=seconds&&event.at!==rifleInspect){
        stopRifleAction('equip');
        if(playRifleAction(folder,'inspect',audio,seconds-event.at))rifleInspect=event.at;
      }
    }
    if(folder==='ayakashi-phantom'){if(reloading)stopRifleAction('inspect');else{const inspect=(events||[]).filter(e=>e.inspect&&e.at<=seconds).at(-1)?.at??null;if(inspect!=null&&inspect!==rifleInspect){stopRifleAction('inspect');if(playRifleAction(folder,'inspect',audio,seconds-inspect))rifleInspect=inspect;}}}
  }
  addEventListener('pagehide',stopRifleActions);
  function play(id, ctx, destination, isKill, buffer, volume) {
    if (!buffer) return false;
    const source = ctx.createBufferSource(), gain = ctx.createGain();
    source.__aimSlot = id; source.buffer = buffer; gain.gain.value = volume;
    source.connect(gain); gain.connect(destination);
    if (isKill && killVoice) { try { killVoice.stop(); } catch {} }
    if (voices.size >= 24) { try { voices.values().next().value.stop(); } catch {} }
    voices.add(source); if (isKill) killVoice = source;
    source.onended = () => { voices.delete(source); source.disconnect(); gain.disconnect(); if (killVoice === source) killVoice = null; };
    source.start(); return true;
  }
  // valorant-spray-v1: Play_Items_SprayCan_Spray = spraycan_spray_01 at 0 s + spraycan_rattle_01 at 0.45 s
  // (event length 1.1436508 s - rattle 0.6936508 s). Played through the game's own volume.
  const wallSprayBuffers=new Map();
  const wallSprayReady=lazyAudio(()=>Promise.all(['spray','rattle'].map(async name=>{try{const r=await fetch('/aim-sprays/spraycan-'+name+'.wav');if(!r.ok)throw Error('Missing spray sound '+name);wallSprayBuffers.set(name,await context().decodeAudioData(await r.arrayBuffer()));}catch(e){console.warn('Wall spray audio:',e);}})));
  function playWallSpray(){
    const out=globalThis.__aimGameAudioRef?.ensure?.();
    if(!out)return false;
    wallSprayReady.then(()=>{
      const ctx=out.context,now=ctx.currentTime;
      for(const [name,delay,volume] of [['spray',0,.7],['rattle',.45,.6]]){
        const buffer=wallSprayBuffers.get(name);if(!buffer)continue;
        const source=ctx.createBufferSource(),gain=ctx.createGain();
        source.buffer=buffer;gain.gain.value=volume;source.connect(gain).connect(out.master);
        source.onended=()=>{source.disconnect();gain.disconnect();};
        source.start(now+delay);
      }
    });
    return true;
  }
  window.__aimLocalAudio = {
    playWallSpray,
    get ready(){return prepareSelectedAudio();},
    warmGuardian,updateGuardian,stopGuardian,updateKuronamiSheriff,updateRifleActions,stopRifleActions,
    rifleInfo:()=>({folders:{vandal:rifleFolder('vandal'),phantom:rifleFolder('phantom'),operator:rifleFolder('operator')},loaded:[...rifleBuffers.keys()],voices:[...rifleVoices].map(([name,v])=>v.folder+'/'+name)}),
    updateChampions:(...args)=>championsActions.then(m=>m.update(...args)),stopChampions:()=>championsActions.then(m=>m.stopAll()),
    guardianInfo:()=>({loaded:[...guardianBuffers.keys()],voices:guardianVoices.size,actions:[...guardianActions.keys()]}),
    playSkinFire: (ctx, destination, weapon='vandal') => {
      if(weapon==='vandal'&&isLegion(window.__aimVandalSkin)){
        stopRifleAction('inspect');
        const take='fire'+(legionTake++%5+1);
        return play('legion-'+take,ctx,destination,false,legionSounds.get(take),.73);
      }
      if(weapon==='sheriff'&&window.__aimSheriffSkin?.startsWith('kuronami-sheriff-')){stopSheriffActions();return play('kuronami-sheriff-fire',ctx,destination,false,kuronamiSheriffFire[kuronamiSheriffIndex++%5],.8);}
      if(weapon==='ghost'&&window.__aimGhostSkin==='phaseguard-ghost')return play('phaseguard-fire',ctx,destination,false,phaseguardFire[phaseguardFireIndex++%5],.8);
      if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('prime-vandal'))return play('prime-fire',ctx,destination,false,primeFire[primeFireIndex++%5],0.75);
      if(weapon==='vandal'&&window.__aimVandalSkin==='evori-vandal-pink')return play('evori-vandal-fire',ctx,destination,false,evoriVandalFire[evoriVandalIndex++%5],0.75);
      if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('solarstride-vandal-'))return play('solarstride-fire',ctx,destination,false,solarstrideFire[solarstrideIndex++%5],0.75);
      if(weapon==='vandal'&&window.__aimVandalSkin==='prelude-vandal')return play('prelude-fire',ctx,destination,false,preludeFire[preludeIndex++%5],0.75);
      if(weapon==='vandal'&&window.__aimVandalSkin==='singularity-vandal')return play('singularity-vandal-fire',ctx,destination,false,singularityVandalFire[singularityVandalIndex++%5],0.75);
      if(weapon==='vandal'&&(window.__aimVandalSkin==='rogue-vandal'||window.__aimVandalSkin==='rogue-vandal-white'))return play('rogue-vandal-fire',ctx,destination,false,rogueVandalFire[rogueVandalIndex++%5],0.75);
      if (weapon === 'vandal' && window.__aimVandalSkin === 'vct-2025-vandal') {
        const take = midasTakes[midasFireIndex++ % midasTakes.length];
        return play('midas-' + take, ctx, destination, false, midasBuffers.get(take), 0.75);
      }
      if(weapon==='vandal'&&/^champions-vandal(?:-mvp)?$/.test(window.__aimVandalSkin||''))championsActions.then(m=>m.stopInspect());
      if(weapon==='vandal'&&(window.__aimVandalSkin==='holo-meridian'||window.__aimVandalSkin==='holo-meridian-level-2'))return window.__aimVandalAudio?.fire(ctx,destination)??false;
      if(weapon==='bucky-alt')return play('bucky-alt-fire',ctx,destination,false,buckyAltBuffers[buckyAltIndex++%3],.5);if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('kuronami-vandal-'))return play('kuronami-fire',ctx,destination,false,kuronamiFireBuffers[kuronamiFireIndex++%5],0.8);return weapon==='vandal'&&window.__aimVandalSkin?.startsWith('primordium-vandal') ? play('primordium-fire',ctx,destination,false,primordiumFireBuffer,.65) : weapon==='sheriff'&&window.__aimSheriffSkin==='arcane-sheriff' ? (window.__aimArcaneAudio?.playFire(ctx,destination)??false) : weapon==='tourdeforce' ? play('tour-de-force-fire',ctx,destination,false,tourFireBuffers[tourFireIndex++%5],.85) : weapon==='vandal'&&window.__aimVandalSkin?.startsWith('gaia-vandal-') ? play('gaia-fire',ctx,destination,false,gaiaFireBuffer,0.55) : weapon==='vandal'&&window.__aimVandalSkin?.startsWith('rgx-vandal-') ? play('rgx-fire',ctx,destination,false,rgxBuffers.get('fire'),RGX_VOLUME) : weapon==='vandal'&&(window.__aimVandalSkin==='champions-vandal'||window.__aimVandalSkin==='champions-vandal-mvp') ? play('champions-fire',ctx,destination,false,championsBuffers.get('fire'),0.75) : weapon==='phantom'&&window.__aimPhantomSkin==='blastx-phantom' ? play('blastx-fire',ctx,destination,false,blastBuffers.get('fire'),1) : weapon==='phantom'&&window.__aimPhantomSkin==='helix-phantom-purple' ? play('helix-fire',ctx,destination,false,helixFireBuffer,1) : weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('ayakashi-phantom') ? play('ayakashi-fire',ctx,destination,false,ayakashiFire[ayakashiIndex++%5],1) : weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('mystbloom-phantom') ? play('mystbloom-fire',ctx,destination,false,mystbloomFire[mystbloomIndex++%5],1) : weapon==='sheriff'&&window.__aimSheriffSkin==='singularity-sheriff' ? play('singularity-fire',ctx,destination,false,singularityBuffers.get('fire'),1) : weapon==='operator'&&window.__aimOperatorSkin==='rogue-operator' ? play('rogue-fire',ctx,destination,false,rogueBuffers.get('fire'),1.15) : weapon==='guardian'&&window.__aimGuardianSkin==='prime-guardian' ? playGuardian('fire',ctx,destination) : false;},
    playLegionFinisher: audio => {
      const prefs=audio?.settings?.current;
      if(prefs?.enabled===false||prefs?.killSound===false||prefs?.volume<=0)return;
      const out=audio?.ensure();
      if(out)play('legion-finisher',out.context,out.master,false,legionSounds.get('finisher'),.65);
    },
    playAyakashiFinisher: audio => { ayakashiFinisherReady.then(() => { const out = audio?.ensure(); if (out) play('ayakashi-finisher', out.context, out.master, false, ayakashiFinisher, 0.65); }); return true; },
    playSkinKill: (ctx,destination,count,weapon) => {
      const slot='kill'+((Math.max(1,Math.floor(count))-1)%5+1);
      if(weapon==='vandal'&&isLegion(window.__aimVandalSkin))return play('legion-'+slot,ctx,destination,true,legionSounds.get(slot),.65);
      if(weapon==='phantom'&&window.__aimPhantomSkin==='oni-phantom')return play('oni-'+slot,ctx,destination,true,oniKills.get(slot),.65);
      if(weapon==='sheriff'&&window.__aimSheriffSkin?.startsWith('kuronami-sheriff-'))return play('kuronami-'+slot,ctx,destination,true,kuronamiKillBuffers.get(slot),.65);
      if(weapon==='vandal'&&(window.__aimVandalSkin==='rogue-vandal'||window.__aimVandalSkin==='rogue-vandal-white'))return play('rogue-'+slot,ctx,destination,true,rogueBuffers.get(slot),0.52);
      if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('prime-vandal'))return play('prime-'+slot,ctx,destination,true,primeKills.get(slot),0.65);
      if(weapon==='vandal'&&window.__aimVandalSkin==='evori-vandal-pink')return play('evori-vandal-'+slot,ctx,destination,true,evoriVandalKills.get(slot),0.65);
      if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('solarstride-vandal-'))return play('solarstride-'+slot,ctx,destination,true,solarstrideKills.get(slot),0.65);
      if(weapon==='vandal'&&window.__aimVandalSkin==='prelude-vandal'){showPreludeKill(Number(slot.slice(4)));return play('prelude-'+slot,ctx,destination,true,preludeKills.get(slot),0.65);}
      if(weapon==='vandal'&&window.__aimVandalSkin==='singularity-vandal')return play('singularity-vandal-'+slot,ctx,destination,true,singularityVandalKills.get(slot),0.65);
      if (weapon === 'vandal' && window.__aimVandalSkin === 'vct-2025-vandal') {
        return play('midas-' + slot, ctx, destination, true, midasBuffers.get(slot), 0.65);
      }
      if(weapon==='sheriff'&&window.__aimSheriffSkin==='arcane-sheriff')return play('arcane-'+slot,ctx,destination,true,arcaneKills.get(slot),.65);
      if(weapon==='vandal'&&window.__aimVandalSkin==='holo-meridian-level-2'){
        const custom=window.__aimVandalAudio?.buffer('holo-meridian',slot);
        if(custom)return play('holo-meridian-'+slot,ctx,destination,true,custom,.65);
      }
      if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('primordium-vandal'))return play('primordium-'+slot,ctx,destination,true,primordiumKills.get(slot),.65);
      if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('gaia-vandal-'))return play('gaia-'+slot,ctx,destination,true,gaiaKills.get(slot),.65);
      if(weapon==='guardian'&&window.__aimGuardianSkin==='prime-guardian')return playGuardian(slot,ctx,destination);
      if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('rgx-vandal-'))return play('rgx-'+slot,ctx,destination,true,rgxBuffers.get(slot),RGX_VOLUME);
      if(weapon==='vandal'&&(window.__aimVandalSkin==='champions-vandal'||window.__aimVandalSkin==='champions-vandal-mvp')){championsActions.then(m=>m.kill(count));return play('champions-'+slot,ctx,destination,true,championsBuffers.get(slot),0.65);}
      // kill-icons-removed-v1 (20 Nov 2026): no kill icon pictures for any gun; sounds stay.
      if(weapon==='vandal'&&window.__aimVandalSkin?.startsWith('kuronami-vandal-'))return play('kuronami-'+slot,ctx,destination,true,kuronamiKillBuffers.get(slot),0.65);
      if(weapon==='phantom'&&window.__aimPhantomSkin==='blastx-phantom')return play('blastx-'+slot,ctx,destination,true,blastBuffers.get(slot),0.65);
      if(weapon==='phantom'&&['recon-phantom','recon-phantom-red'].includes(window.__aimPhantomSkin))return play('recon-'+slot,ctx,destination,true,reconBuffers.get(slot),0.65);
      if(weapon==='phantom'&&window.__aimPhantomSkin==='helix-phantom-purple')return play('helix-'+slot,ctx,destination,true,helixKillBuffers.get(slot),0.65);
      if(weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('ayakashi-phantom')){const n=Number(slot.slice(4));showMystbloomKill(n,ayakashiPicture(n).src);return play('ayakashi-'+slot,ctx,destination,true,ayakashiKills.get(slot),0.65);}if(weapon==='phantom'&&window.__aimPhantomSkin?.startsWith('mystbloom-phantom')){showMystbloomKill(Number(slot.slice(4)));return play('mystbloom-'+slot,ctx,destination,true,mystbloomKills.get(slot),0.65);}
      if(weapon==='sheriff'&&window.__aimSheriffSkin==='singularity-sheriff')return play('singularity-'+slot,ctx,destination,true,singularityBuffers.get(slot),0.65);
      if(weapon==='operator'&&window.__aimOperatorSkin==='rogue-operator')return play('rogue-'+slot,ctx,destination,true,rogueBuffers.get(slot),0.52);
      // default-kills-v1: everything else except melee.
      if(!weapon||(weapon==='melee'||weapon==='knife')&&!/^(reaver-karambit|kogitsune)/.test(window.__aimMeleeSkin||''))return false;
      return play('default-'+slot,ctx,destination,true,defaultKillBuffers.get(slot),0.65);
    },
  };
  const css = document.createElement('style');
  // The Vandal firing and kill sound settings are hidden: each skin brings its own sounds.
  css.textContent = `[data-setting="fireKit"],[data-setting="killKit"],[data-setting="killBanners"]{display:none!important}.es-skin-select button{padding:7px 12px;background:#222b36;color:#eee;border:1px solid #48515f;cursor:pointer}.es-skin-select{display:flex;gap:6px;flex-wrap:wrap}.es-skin-select .is-active{background:#8e2435;border-color:#ff4655}.hall-choice:is(.es-melee-row,.es-vandal-row){flex-wrap:wrap!important;row-gap:10px}:is(.es-melee-row,.es-vandal-row)>:is(.hall-field-text,.es-skin-select){flex:1 1 100%!important;min-width:0}`;
  document.head.append(css);
  function addMeleeChoice() {
    const anchor=document.querySelector('.es-vandal-row');if(!anchor||document.querySelector('.es-melee-row'))return;
    const row=document.createElement('div');row.className='hall-field hall-choice es-melee-row';
    for(const a of anchor.attributes)if(a.name.startsWith('data-v-'))row.setAttribute(a.name,a.value);
    row.innerHTML='<span class="hall-field-text"><b>Melee skin</b><small>Existing agent arms. Equip, attacks and inspect (Y). Applied when entering a scene.</small></span><div class="es-skin-select" role="radiogroup" aria-label="Melee skin"></div>';
    for(const [id,label]of [['default','Default knife'],['blackmarket-butterfly','Black Market Butterfly'],['prime-axe','Prime Axe'],['soulstrife','Soulstrife Scythe'],['kuronami','Kuronami no Yaiba'],['champions-2024-blade','Champions 2024 Blade'],['half-life-crowbar','Half Life Crowbar'],/* xenohunter-knife */['xenohunter-knife','Xenohunter Knife'],['holoflare','Holoflare'],['damascus-karambit','Champions 2021 Karambit'],['champions-2021-karambit-mvp','Champions 2021 Karambit (MVP)'],/* phaseguard-splitter-v1 */['phaseguard-splitter','Phaseguard Splitter (Orange)'],['phaseguard-splitter-blue','Phaseguard Splitter (Blue)'],['phaseguard-splitter-black','Phaseguard Splitter (Black)'],['phaseguard-splitter-gold','Phaseguard Splitter (Gold)'],/* reaver-karambit-v3 */['reaver-karambit','Reaver Karambit (Purple)'],['reaver-karambit-red','Reaver Karambit (Red)'],['reaver-karambit-black','Reaver Karambit (Black)'],['reaver-karambit-white','Reaver Karambit (White)'],['reaver-karambit-lv1','Reaver Karambit (Level 1)'],/* prime-karambit-v1 */['prime-karambit','Prime Karambit (Level 2)'],['prime-karambit-lv1','Prime Karambit (Level 1)'],/* kogitsune-v7 */['kogitsune','Kogitsune (Standard)'],['kogitsune-red','Kogitsune (Red)'],['kogitsune-pink','Kogitsune (Pink)'],['kogitsune-blue','Kogitsune (Blue)'],['kogitsune-red-lv1','Kogitsune (Red Lv1 (No VFX))'],/* prime-kunai-v1 */['prime-kunai','Prime Kunai (Blue)'],['prime-kunai-orange','Prime Kunai (Orange)'],['prime-kunai-cyan','Prime Kunai (Cyan)'],['prime-kunai-yellow','Prime Kunai (Yellow)'],/* naru-kami-v1 */['naru-kami','Kuronami Naru-Kami (Standard)'],['naru-kami-purple','Kuronami Naru-Kami (Purple)'],['naru-kami-white','Kuronami Naru-Kami (White)'],['naru-kami-black','Kuronami Naru-Kami (Black)'],/* vct-2025-karambit-v1 */...[["standard","Standard"],["cn","CN"],["pacific","Pacific"],["americas","Americas"],["emea","EMEA"]].flatMap(([color,label])=>[['vct-2025-karambit-'+color,'VCT 2025 Karambit ('+label+')'],['vct-2025-karambit-'+color+'-mvp','VCT 2025 Karambit ('+label+' MVP)']]),...[
      ['standard','Standard'], ['purple-red','CN'], ['pacific','Pacific'], ['americas','Americas'], ['green','EMEA']
    ].flatMap(([color, label]) => {
      const id = 'vct-2026-sigil-' + color;
      if (window.__aimSkinStateParts === true) return [[id + '-mvp', 'VCT 2026 Sigil (' + label + ')']]; // skin-state-parts-v1
      return [[id, 'VCT 2026 Sigil (' + label + ')'], [id + '-mvp', 'VCT 2026 Sigil (' + label + ' MVP)']];
    })]){const b=document.createElement('button');b.type='button';b.textContent=label;b.dataset.melee=id;b.setAttribute('role','radio');const active=window.__aimMeleeSkin===id;b.classList.toggle('is-active',active);b.setAttribute('aria-checked',String(active));b.onclick=()=>{localStorage.setItem('es-melee-skin',id);window.__aimMeleeSkin=id;for(const item of row.querySelectorAll('button')){const on=item===b;item.classList.toggle('is-active',on);item.setAttribute('aria-checked',String(on));}};row.lastChild.append(b);}anchor.after(row);
  }
  function addPhantomChoice() {
    const anchor=document.querySelector('.es-vandal-row');if(!anchor||document.querySelector('.es-phantom-row'))return;
    const row=document.createElement('div');row.className='hall-field hall-choice es-phantom-row';
    for(const a of anchor.attributes)if(a.name.startsWith('data-v-'))row.setAttribute(a.name,a.value);
    row.innerHTML='<span class="hall-field-text"><b>Phantom skin</b><small>Applied the next time you enter a scene.</small></span><div class="es-skin-select" role="radiogroup" aria-label="Phantom skin"></div>';
    for(const [id,label]of [['default','Default'],['blastx-phantom','BlastX'],['recon-phantom','Recon'],['recon-phantom-red','Recon Red Camo'],['helix-phantom-purple','Helix Purple'],['oni-phantom','Oni'],['mystbloom-phantom','Mystbloom Pink'],['mystbloom-phantom-blue','Mystbloom Blue'],['mystbloom-phantom-orange','Mystbloom Orange'],['mystbloom-phantom-purple','Mystbloom Purple'],['ayakashi-phantom','Ayakashi Standard'],['ayakashi-phantom-red','Ayakashi Red'],['ayakashi-phantom-pink','Ayakashi Pink'],['ayakashi-phantom-blue','Ayakashi Blue']]){const b=document.createElement('button');b.type='button';b.textContent=label;b.dataset.phantom=id;b.setAttribute('role','radio');const active=window.__aimPhantomSkin===id;b.classList.toggle('is-active',active);b.setAttribute('aria-checked',String(active));b.onclick=()=>{localStorage.setItem('es-phantom-skin',id);window.__aimPhantomSkin=id;prepareSelectedAudio();for(const item of row.querySelectorAll('button')){const on=item===b;item.classList.toggle('is-active',on);item.setAttribute('aria-checked',String(on));}};row.lastChild.append(b);}anchor.after(row);
  }
  function addSheriffChoice() {
    const anchor=document.querySelector('.es-vandal-row');if(!anchor||document.querySelector('.es-sheriff-row'))return;
    const row=document.createElement('div');row.className='hall-field hall-choice es-sheriff-row';
    for(const a of anchor.attributes)if(a.name.startsWith('data-v-'))row.setAttribute(a.name,a.value);
    row.innerHTML='<span class="hall-field-text"><b>Sheriff skin</b><small>Applied the next time you enter a scene.</small></span><div class="es-skin-select" role="radiogroup" aria-label="Sheriff skin"></div>';
    for(const [id,label]of [['default','Default'],['singularity-sheriff','Singularity'],['arcane-sheriff','Arcane'],['kuronami-sheriff-white','Kuronami White'],['kuronami-sheriff-black-red','Kuronami Black/Red']]){
      const button=document.createElement('button');button.type='button';button.textContent=label;button.dataset.sheriff=id;button.setAttribute('role','radio');
      const active=window.__aimSheriffSkin===id;button.classList.toggle('is-active',active);button.setAttribute('aria-checked',String(active));
      button.onclick=()=>{localStorage.setItem('es-sheriff-skin',id);window.__aimSheriffSkin=id;prepareSelectedAudio();for(const item of row.querySelectorAll('button')){const on=item===button;item.classList.toggle('is-active',on);item.setAttribute('aria-checked',String(on));}};
      row.lastChild.append(button);
    }
    anchor.after(row);
  }
  function addOperatorChoice() {
    const anchor=document.querySelector('.es-vandal-row');if(!anchor||document.querySelector('.es-operator-row'))return;
    const row=document.createElement('div');row.className='hall-field hall-choice es-operator-row';
    for(const a of anchor.attributes)if(a.name.startsWith('data-v-'))row.setAttribute(a.name,a.value);
    row.innerHTML='<span class="hall-field-text"><b>Operator skin</b><small>Applied the next time you enter a scene.</small></span><div class="es-skin-select" role="radiogroup" aria-label="Operator skin"></div>';
    for(const [id,label]of [['default','Default'],['rogue-operator','Rogue']]){
      const button=document.createElement('button');button.type='button';button.textContent=label;button.dataset.operator=id;button.setAttribute('role','radio');
      const active=window.__aimOperatorSkin===id;button.classList.toggle('is-active',active);button.setAttribute('aria-checked',String(active));
      button.onclick=()=>{localStorage.setItem('es-operator-skin',id);window.__aimOperatorSkin=id;prepareSelectedAudio();for(const item of row.querySelectorAll('button')){const on=item===button;item.classList.toggle('is-active',on);item.setAttribute('aria-checked',String(on));}};
      row.lastChild.append(button);
    }
    anchor.after(row);
  }
  function addGuardianChoice() {
    const anchor=document.querySelector('.es-vandal-row');if(!anchor||document.querySelector('.es-guardian-row'))return;
    const row=document.createElement('div');row.className='hall-field hall-choice es-guardian-row';
    for(const a of anchor.attributes)if(a.name.startsWith('data-v-'))row.setAttribute(a.name,a.value);
    row.innerHTML='<span class="hall-field-text"><b>Guardian skin</b><small>Applied the next time you enter a scene.</small></span><div class="es-skin-select" role="radiogroup" aria-label="Guardian skin"></div>';
    for(const [id,label]of [['default','Default'],['prime-guardian','Prime']]){
      const button=document.createElement('button');button.type='button';button.textContent=label;button.dataset.guardian=id;button.setAttribute('role','radio');
      const active=window.__aimGuardianSkin===id;button.classList.toggle('is-active',active);button.setAttribute('aria-checked',String(active));
      button.onclick=()=>{localStorage.setItem('es-guardian-skin',id);window.__aimGuardianSkin=id;prepareSelectedAudio();for(const item of row.querySelectorAll('button')){const on=item===button;item.classList.toggle('is-active',on);item.setAttribute('aria-checked',String(on));}};
      row.lastChild.append(button);
    }
    anchor.after(row);
  }
  function addGhostChoice() {
    const anchor=document.querySelector('.es-vandal-row');if(!anchor||document.querySelector('.es-ghost-row'))return;
    const row=document.createElement('div');row.className='hall-field hall-choice es-ghost-row';
    for(const a of anchor.attributes)if(a.name.startsWith('data-v-'))row.setAttribute(a.name,a.value);
    row.innerHTML='<span class="hall-field-text"><b>Ghost skin</b><small>Applied the next time you enter a scene.</small></span><div class="es-skin-select" role="radiogroup" aria-label="Ghost skin"></div>';
    for(const [id,label]of [['default','Default'],['smite-ghost','Smite'],['phaseguard-ghost','Phaseguard Blue']]){
      const button=document.createElement('button');button.type='button';button.textContent=label;button.dataset.ghost=id;button.setAttribute('role','radio');
      const active=window.__aimGhostSkin===id;button.classList.toggle('is-active',active);button.setAttribute('aria-checked',String(active));
      button.onclick=()=>{localStorage.setItem('es-ghost-skin',id);window.__aimGhostSkin=id;for(const item of row.querySelectorAll('button')){const on=item===button;item.classList.toggle('is-active',on);item.setAttribute('aria-checked',String(on));}};
      row.lastChild.append(button);
    }
    anchor.after(row);
  }
  function mount() {
    addMeleeChoice();addPhantomChoice();addSheriffChoice();addOperatorChoice();addGuardianChoice();addGhostChoice();
    // The game's Vandal button reads "Vandal" in English and its translation otherwise.
    // ak47-removed-v1 (20 Nov 2026): the game's own "Weapon skin" row (now only Vandal) is found by its setting
    // key, in every language; it stays hidden and anchors our skin rows.
    const native = document.querySelector('[data-setting="viewModelGun"]')?.closest('.hall-field');
    if (native && !native.nextElementSibling?.classList.contains('es-vandal-row')) {
      native.style.display='none';
      const row=document.createElement('div'); row.className='hall-field hall-choice es-vandal-row';
      for(const a of native.attributes) if(a.name.startsWith('data-v-'))row.setAttribute(a.name,'');
      row.innerHTML='<span class="hall-field-text"><b>Vandal skin</b><small>Applied the next time you enter a scene.</small></span><div class="es-skin-select" role="radiogroup" aria-label="Weapon skin"></div>';
      let selected=localStorage.getItem(SKIN)||'default-vandal';
      for(const [id,label] of [['default-vandal','Default'],['black-market-vandal','Black Market'],['holo-meridian-level-2','Holo Meridian'],['champions-vandal','Champions 2021 (Normal)'],['champions-vandal-mvp','Champions 2021 (MVP)'],['vct-2025-vandal','VCT 2025'],['rgx-vandal-yellow','RGX Yellow'],['rgx-vandal-blue','RGX Blue'],['gaia-vandal-orange','Gaia Orange'],['gaia-vandal-white','Gaia White'],['gaia-vandal-blue','Gaia Blue'],['primordium-vandal','Primordium'],['primordium-vandal-cobalt','Primordium Cobalt'],['kuronami-vandal-standard','Kuronami Standard'],['kuronami-vandal-black-red','Kuronami Black'],['prime-vandal','Prime'],['prime-vandal-orange','Prime Orange'],['prime-vandal-blue','Prime Blue'],['prime-vandal-yellow','Prime Yellow'],['singularity-vandal','Singularity'],['rogue-vandal-white','Rogue White'],['rogue-vandal','Rogue Standard'],['evori-vandal-pink','Evori Pink'],['solarstride-vandal-blue','Solarstride Blue'],['solarstride-vandal-purple','Solarstride Purple'],['prelude-vandal','Prelude to Chaos']]) {
        const b=document.createElement('button');b.type='button';b.textContent=label;b.setAttribute('role','radio');
        const update=()=>{for(const item of row.querySelectorAll('button')){const on=item===b;item.classList.toggle('is-active',on);item.setAttribute('aria-checked',String(on));}};
        b.classList.toggle('is-active',selected===id);b.setAttribute('aria-checked',String(selected===id));
        b.onclick=()=>{localStorage.setItem(SKIN,id);window.__aimVandalSkin=id;prepareSelectedAudio();update();};
        row.lastChild.append(b);
      }
      native.after(row);addMeleeChoice();addPhantomChoice();addSheriffChoice();addOperatorChoice();addGuardianChoice();addGhostChoice();
    }
  }
  let queued=false;
  window.__aimWatchPage(()=>{if(queued)return;queued=true;requestAnimationFrame(()=>{queued=false;mount();});},{subtree:true,childList:true});
  mount();
  addEventListener('pagehide',()=>{for(const s of voices)try{s.stop();}catch{} decoder?.close();});
})();


/* vm-pose-recorder-v1 (4 Dec 2026): Ctrl+Shift+P saves the gun pose (tools/patch-vm-pose-recorder.cjs). The note shows
   the real result reported by the game (file saved or the error); it sits in the empty bottom-left game area for a
   few seconds and never covers HUD panels. */
(() => {
  if (window.__aimVmPoseNoteShow) return;
  let note = null, timer = 0, waiting = 0;
  window.__aimVmPoseNoteShow = (text, ms = 2500) => {
    clearTimeout(waiting); waiting = 0;
    if (!note) { note = document.createElement('div'); note.style.cssText = 'position:fixed;left:40px;bottom:120px;z-index:2147483000;pointer-events:none;font:600 13px/1.2 system-ui,sans-serif;color:#fff;background:rgba(10,14,20,.82);padding:6px 10px;border-left:3px solid #ff4655;letter-spacing:.04em;max-width:420px'; document.body.append(note); }
    note.textContent = text; note.style.display = ''; clearTimeout(timer); timer = setTimeout(() => { note.style.display = 'none'; }, ms);
  };
  addEventListener('keydown', e => {
    if (!(e.ctrlKey && e.shiftKey && e.code === 'KeyJ') || e.repeat || window.aimDesktop?.installed) return;
    window.__aimVmPoseNoteShow('Saving gun pose...', 4000);
    waiting = setTimeout(() => window.__aimVmPoseNoteShow('Gun pose NOT saved: no reply from the game', 4000), 3000);
  }, true);
})();
