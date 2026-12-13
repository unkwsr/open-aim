// Native media. Cue mixes and the HUD composition are renderer reconstructions.
const buffers=new Map(),voices=new Map();let pending,lastTime=-Infinity,equip=null,reload=null,inspect=null,blocked=-Infinity,active=false;
const selected=()=>/^champions-vandal(?:-mvp)?$/.test(globalThis.__aimVandalSkin||'');
export function ready(context){return pending??=Promise.all(['equip','reload','inspect','inspect-music'].map(async name=>{
 const r=await fetch('/media/champions-vandal/'+name+'.wav');if(!r.ok)throw Error('Missing Champions '+name);
 buffers.set(name,await context().decodeAudioData(await r.arrayBuffer()));
}));}
function stop(name){const v=voices.get(name);if(!v)return;voices.delete(name);try{v.source.stop();}catch{}v.source.disconnect();v.gain.disconnect();}
export function stopInspect(){stop('inspect');stop('inspect-music');inspect=null;blocked=lastTime;}
export function stopAll(){for(const name of [...voices.keys()])stop(name);active=false;equip=reload=inspect=null;banner?.remove();banner=null;}
function play(name,audio,elapsed=0,rate=1){
 const output=audio?.ensure(),buffer=(name==='equipFast'?window.__aimVandalAudio?.buffer('default-vandal',name):buffers.get(name)),looped=name==='inspect'||name==='inspect-music';if(!output||!buffer||elapsed<0||!looped&&elapsed>=buffer.duration)return false;
 stop(name);const source=output.context.createBufferSource(),gain=output.context.createGain();source.__aimSlot='champions-'+name;source.buffer=buffer;source.playbackRate.value=rate;
 gain.gain.value=name==='inspect-music'?.32:.75;source.connect(gain);gain.connect(output.master);
 if(looped)source.loop=true;
 if(name==='inspect'){source.loopStart=1.0555815;source.loopEnd=4.3999834;if(elapsed>source.loopEnd)elapsed=source.loopStart+(elapsed-source.loopStart)%(source.loopEnd-source.loopStart);}
 const voice={source,gain};voices.set(name,voice);source.onended=()=>{if(voices.get(name)===voice)voices.delete(name);source.disconnect();gain.disconnect();};source.start(0,name==='inspect-music'?elapsed%buffer.duration:elapsed);return true;
}
export function update(weapon,seconds,equipAt,reloadSince,events,audio,phase='running',ads=0,equipRate=1){
 const settings=audio?.settings?.current,on=selected()&&weapon==='vandal'&&phase==='running'&&settings?.enabled!==false&&!(settings?.volume<=0);
 if(!on||seconds<lastTime){stopAll();lastTime=seconds;blocked=seconds;return;}
 const entering=!active,reloading=reloadSince!=null&&reloadSince>=0,event=(events||[]).at(-1),at=event?.inspect?event.at:null;
 if(equipAt!=null&&(entering||equip!==equipAt)){stopAll();blocked=seconds;play(equipRate>1?'equipFast':'equip',audio,seconds-equipAt);}
 if(reloading&&(reload==null||reloadSince<reload-.001)){stopAll();blocked=seconds;play('reload',audio,reloadSince*2.93333/2.5,2.93333/2.5);}
 if(reloading||ads>0||equipAt!=null&&seconds-equipAt<1.65){stopInspect();blocked=seconds;}
 else if(at!=null&&at>blocked&&at!==inspect){stopInspect();inspect=at;play('inspect',audio,seconds-at);play('inspect-music',audio,seconds-at);}
 if(inspect!=null&&seconds-inspect>=45)stopInspect();
 active=true;equip=equipAt;reload=reloadSince;lastTime=seconds;
}
let banner=null,animation=null;
export function kill(count){
 if(!selected()||typeof document==='undefined')return;
 if(!banner){banner=document.createElement('div');banner.id='aim-champions-2021-kill';Object.assign(banner.style,{position:'fixed',left:'50%',bottom:'12%',width:'128px',height:'128px',transform:'translateX(-50%)',pointerEvents:'none',zIndex:'120'});document.body.append(banner);}
 const stage=(Math.max(1,Math.floor(count))-1)%5+1;
 banner.replaceChildren();const emblem=document.createElement('img');emblem.src='/aim-viewmodel/champions-2021-Esports_Emblem.png';Object.assign(emblem.style,{width:'100%',height:'100%',objectFit:'contain',filter:'drop-shadow(0 0 8px #e7b744)'});banner.append(emblem);
 for(let n=0;n<5;n++){const pip=document.createElement('img');pip.src='/aim-viewmodel/champions-2021-'+(n<stage?'EsportsKillPip_Hover':'Esports_KillPip_Up')+'.png';Object.assign(pip.style,{position:'absolute',left:(8+n*21)+'px',bottom:'-8px',width:'26px',height:'26px',objectFit:'contain',opacity:n<stage?'1':'.25'});banner.append(pip);}
 animation?.cancel();animation=banner.animate([{opacity:0,scale:'.8'},{opacity:1,scale:'1',offset:.15},{opacity:1,offset:.7},{opacity:0}],{duration:1500,fill:'forwards'});
}
export const info=()=>({loaded:[...buffers.keys()],voices:[...voices.keys()],inspect,blocked});
globalThis.addEventListener?.('pagehide',stopAll);
