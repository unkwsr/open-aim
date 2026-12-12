// Custom melee audio follows simulation events, not render frames. Decode each asset once.
(() => {
  if(window.__aimMeleeAudio)return;
  const packs={
    'headhunter':{folder:'headhunter',files:{equip:'equip.wav',shot1:'fire-1.wav',shot2:'fire-2.wav',shot3:'fire-3.wav',shot4:'fire-4.wav'}},
    'prime-axe':{folder:'prime-axe',files:{equip:'equip.wav',attack1:'attack1.wav',attack2:'attack2.wav',attack3:'attack3.wav'}},
    'silkleaf-fan':{folder:'silkleaf-fan',files:{equip:'equip.wav',inspect:'inspect.wav',attack1:'attack1.wav',attack2:'attack2.wav'}},
    'blackmarket-butterfly':{folder:'blackmarket-butterfly',files:{equip:'equip.wav',inspect:'inspect.wav',attack1:'attack1.wav',attack1Recovery:'attack1-recovery.wav',attack2RightClick:'attack2-rightclick.wav'}}
  },buffers=new Map(),voices=new Map();
  let weapon=null,skin=null,equipTick=null,lastAction=-Infinity,lastSeconds=-Infinity,wasPaused=false;
  const decoder=new AudioContext();
  const assets=Object.entries(packs).flatMap(([skin,pack])=>Object.entries(pack.files).map(([name,file])=>({skin,name,url:'/media/'+pack.folder+'/'+file})));
  const ready=Promise.all(assets.map(async asset=>{try{const response=await fetch(asset.url);if(!response.ok)throw Error('Missing melee sound '+asset.url);buffers.set(asset.skin+':'+asset.name,await decoder.decodeAudioData(await response.arrayBuffer()));}catch(e){console.warn('Melee audio:',e);}})).finally(()=>decoder.close());
  /* melee-action-audio-v1 (3 Dec 2026): VALORANT equip / inspect / left (attack1..N) / right (heavy) sounds per melee skin,
     built by tools/build-melee-action-audio.py into media/melee-<skin>/ (+ source.json). Loaded only for the selected skin.
     Naru-Kami also has toKunai / toKatana / kunaiInspect / kunaiAttack1-3 / kunaiHeavy. Black Market Butterfly and the
     Half-Life Crowbar (old prime-axe files) keep their packs above. */
  const EXT_GAIN=.8,extLoads=new Map(),extAttacks=new Map();
  function extPack(id){
    if(!id||id==='default')return 'melee-tactical';
    if(id==='prime-axe'||id==='soulstrife'||id==='kuronami')return 'melee-'+id;
    if(/^naru-kami/.test(id))return 'melee-naru-kami';
    if(/^prime-kunai/.test(id))return 'melee-prime-kunai';/* prime-kunai-v1 */
    if(/^kogitsune/.test(id))return 'melee-kogitsune';/* kogitsune-v7 */if(/^prime-karambit/.test(id))return id==='prime-karambit-lv1'?'melee-prime-karambit-lv1':'melee-prime-karambit';/* prime-karambit-v1 */if(/^reaver-karambit/.test(id))return id==='reaver-karambit-lv1'?'melee-reaver-karambit-lv1':'melee-reaver-karambit';/* reaver-karambit-v3 */if(/^phaseguard-splitter/.test(id))return 'melee-phaseguard-splitter';/* phaseguard-splitter-v1 */
    if(id==='xenohunter-knife')return 'melee-xenohunter';
    if(id==='holoflare')return 'melee-holoflare';
    if(id==='champions-2024-blade')return 'melee-champions-2024';
    if(id==='damascus-karambit'||id==='champions-2021-karambit-mvp')return 'melee-champions-2021';
    if(id.startsWith('vct-2025-karambit-'))return 'melee-vct-2025';
    if(id.startsWith('vct-2026-sigil-'))return 'melee-vct-2026';
    return null;
  }
  function loadExt(pack){
    if(!pack||extLoads.has(pack))return extLoads.get(pack);
    const p=(async()=>{try{/* melee-actions-json-v1: source.json is not in the installed build */let r=await fetch('/media/'+pack+'/actions.json');if(!r.ok)r=await fetch('/media/'+pack+'/source.json');if(!r.ok)throw Error('Missing '+pack+'/actions.json');const names=Object.keys((await r.json()).actions||{});const ctx=new OfflineAudioContext(2,1,48000);
      await Promise.all(names.map(async name=>{try{const w=await fetch('/media/'+pack+'/'+name+'.wav');if(!w.ok)return;buffers.set(pack+':'+name,await ctx.decodeAudioData(await w.arrayBuffer()));}catch(e){console.warn('Melee audio:',pack,name,e);}}));
      let n=0;while(buffers.has(pack+':attack'+(n+1)))n++;extAttacks.set(pack,n);}catch(e){console.warn('Melee audio:',e);}})();
    extLoads.set(pack,p);return p;
  }
  function stop(channel){const voice=voices.get(channel);if(voice){voices.delete(channel);try{voice.stop();}catch{}}}
  function stopAll(){if(!voices.size)return;for(const channel of voices.keys())stop(channel);}
  function stopActions(){for(const channel of voices.keys())if(!channel.startsWith('headhunter:shot:'))stop(channel);}
  function play(selected,name,audio,elapsed=0,delay=0,channel=name){const buffer=buffers.get(selected+':'+name);if(!buffer)return;const relative=elapsed-delay;if(relative>=buffer.duration)return;const output=audio?.ensure();if(!output)return;
    const source=output.context.createBufferSource();source.__aimSlot=selected+':'+name;source.buffer=buffer;let gain=null;if(selected.startsWith('melee-')){gain=output.context.createGain();gain.gain.value=EXT_GAIN;source.connect(gain);gain.connect(output.master);}else source.connect(output.master);const key=selected+':'+channel;voices.set(key,source);source.onended=()=>{source.disconnect();gain?.disconnect();if(voices.get(key)===source)voices.delete(key);};source.start(relative<0?output.context.currentTime-relative:0,Math.max(0,relative));
  }
  function update(currentWeapon,seconds,currentEquipTick,actions,audio,phase='running',holoflareEquipForm='standard'){
    const choice=window.__aimMeleeSkin==='half-life-crowbar'?'prime-axe':window.__aimMeleeSkin==='orange-butterfly'?'blackmarket-butterfly':window.__aimMeleeSkin;const meleeOut=currentWeapon==='melee'||currentWeapon==='knife',ext=meleeOut&&!packs[choice]||meleeOut&&window.__aimMeleeSkin==='prime-axe'?extPack(window.__aimMeleeSkin):null;if(ext)loadExt(ext);const selected=currentWeapon==='headhunter'?'headhunter':ext||(meleeOut&&packs[choice]?choice:null);
    if(!selected){if(phase!=='running'||seconds<lastSeconds)stopAll();else stopActions();weapon=currentWeapon;skin=null;equipTick=currentEquipTick;lastSeconds=seconds;lastAction=-Infinity;wasPaused=false;return;}
    if(phase!=='running'){stopAll();wasPaused=true;lastSeconds=seconds;return;}
    const rewound=seconds<lastSeconds; if(rewound){stopAll();lastAction=-Infinity;}
    const entering=weapon!==currentWeapon||skin!==selected||rewound;
    if(entering||currentEquipTick!==equipTick){stopActions();play(selected,selected==='melee-holoflare'&&holoflareEquipForm==='alien'?'alienEquip':'equip',audio);lastAction=-Infinity;}
    weapon=currentWeapon;skin=selected;equipTick=currentEquipTick;lastSeconds=seconds;
    const event=actions?.[actions.length-1];
    if(selected!=='headhunter'&&event&&event.at<=seconds&&event.at>lastAction){lastAction=event.at;const elapsed=seconds-event.at;stopActions();
      // Suppress stale history when equipping/resuming; preserve sub-frame offsets.
      if(!wasPaused&&elapsed<.15&&selected.startsWith('melee-')){
        const kunai=selected==='melee-naru-kami'&&(event.form??window.__aimNaru?.form)==='kunai';
        if(selected==='melee-holoflare'){
          const action=event.inspect?'inspect':event.heavy?'heavy':'attack'+((event.combo??0)%3+1);
          const name=event.holoflareForm==='alien'?'alien'+action[0].toUpperCase()+action.slice(1):action;
          play(selected,name,audio,elapsed,0,'action');
        }
        else if(event.transform)play(selected,event.form==='kunai'?'toKunai':'toKatana',audio,elapsed,0,'action');
        else if(event.inspect)play(selected,kunai?'kunaiInspect':'inspect',audio,elapsed,0,'action');
        else if(event.heavy)play(selected,kunai?'kunaiHeavy':'heavy',audio,elapsed,0,'action');
        else{const combo=event.combo??0;if(kunai)play(selected,'kunaiAttack'+(combo%3+1),audio,elapsed,0,'action');else{const n=extAttacks.get(selected)||1;play(selected,'attack'+(combo%n+1),audio,elapsed,0,'action');}}
      }else if(!wasPaused&&elapsed<.15){
        if(event.inspect)play(selected,'inspect',audio,elapsed);
        else if(event.heavy)play(selected,selected==='blackmarket-butterfly'?'attack2RightClick':'attack2',audio,elapsed);
        else if(selected==='prime-axe')play(selected,'attack'+((event.combo??0)%3+1),audio,elapsed);
        else if(selected==='blackmarket-butterfly'){
          play(selected,'attack1',audio,elapsed);
          // The supplied "after left click" cue begins when the initial slash clip ends.
          play(selected,'attack1Recovery',audio,elapsed,buffers.get(selected+':attack1')?.duration??.58,'attack1Recovery');
        }else play(selected,(event.combo??0)%2?'attack2':'attack1',audio,elapsed);
      }
    }
    wasPaused=false;
  }
  let shotSerial=0;
  function playFire(context,master,currentWeapon){
    if(currentWeapon!=='headhunter')return false;
    const variant=shotSerial%4+1;const buffer=buffers.get('headhunter:shot'+variant);if(!buffer)return false;
    if(voices.size>=32){const oldest=[...voices.keys()].find(key=>key.startsWith('headhunter:shot:'));if(oldest)stop(oldest);}
    const source=context.createBufferSource(),gain=context.createGain(),key='headhunter:shot:'+shotSerial++;
    source.__aimSlot='headhunter:shot'+variant;source.buffer=buffer;gain.gain.value=.5;
    source.connect(gain).connect(master);voices.set(key,source);
    source.onended=()=>{source.disconnect();gain.disconnect();voices.delete(key);};source.start();return true;
  }
  loadExt(extPack(window.__aimMeleeSkin));
  window.__aimMeleeAudio={ready,update,playFire,stop:stopAll,loadPack:loadExt,warmPack:loadExt,packFor:extPack,info:()=>({loaded:[...buffers.keys()],active:[...voices.keys()]})};
  window.__aimFanAudio=window.__aimMeleeAudio;
  addEventListener('pagehide',stopAll);document.addEventListener('visibilitychange',()=>{if(document.hidden)stopAll();});
})();

// Rifle action times are baked into the mixes generated from actions.json.
(() => {
  if (window.__aimVandalAudio) return;
  const loads = new Map(), buffers = new Map(), starts = new Map(), tails = new WeakMap();
  let variant = 0;
  function load(folder) {
    if (loads.has(folder)) return loads.get(folder);
    const base = '/media/' + folder + '/';
    const request = (async () => {
      const manifest = await fetch(base + 'actions.json');
      if (!manifest.ok) throw Error('Vandal action manifest HTTP ' + manifest.status);
      const {actions} = await manifest.json();
      const context = new OfflineAudioContext(2, 1, 48000);
      await Promise.all(Object.entries(actions).map(async ([name, action]) => {
        const response = await fetch(base + action.file);
        if (!response.ok) throw Error('Vandal action HTTP ' + response.status + ' for ' + action.file);
        const key = folder + '/' + name;
        buffers.set(key, await context.decodeAudioData(await response.arrayBuffer()));
        starts.set(key, action.cues?.[0]?.[0] ?? 0);
      }));
    })().catch(error => {
      console.warn('Vandal audio', folder, error);
      loads.delete(folder);
    });
    loads.set(folder, request);
    return request;
  }
  function buffer(folder, action) { return buffers.get(folder + '/' + action); }
  function voice(context, master, samples, volume, slot, at) {
    const source = context.createBufferSource(), gain = context.createGain();
    source.__aimSlot = slot;
    source.buffer = samples;
    gain.gain.value = volume;
    source.connect(gain);
    gain.connect(master);
    source.onended = () => { source.disconnect(); gain.disconnect(); };
    source.start(at);
    return {source, gain};
  }
  function fire(context, master) {
    const index = variant % 5 + 1;
    const shot = buffer('holo-meridian', 'fire' + index);
    if (!shot) { load('holo-meridian'); return false; }
    variant++;
    const now = context.currentTime, previous = tails.get(master);
    const burst = previous && now - previous.at < .18;
    voice(context, master, shot, burst ? .61 : .76, 'holo-meridian-fire', now);
    const samples = buffer('holo-meridian', 'tail' + index);
    if (samples) {
      if (previous && !previous.ended) {
        previous.gain.gain.setTargetAtTime(0, now, .025);
        previous.source.stop(now + .10);
      }
      const delay = starts.get('holo-meridian/tail' + index) ?? 0;
      const tail = voice(context, master, samples, burst ? .34 : .55, 'holo-meridian-tail', now + delay);
      tail.at = now;
      tail.source.addEventListener('ended', () => { tail.ended = true; }, {once:true});
      tails.set(master, tail);
    }
    return true;
  }
  window.__aimVandalAudio = {load, buffer, fire};
})();
