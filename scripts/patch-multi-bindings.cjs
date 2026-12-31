// Patch both shipped copies. Fail before writing if a bundle no longer matches.
const fs = require('node:fs');
const path = require('node:path');
const files = ['next', '_assets/r20261021-1/next'].map(dir =>
  path.join(__dirname, '../app/site', dir, 'js/Dc2Dm9E6.js'));
let source = fs.readFileSync(files[0], 'utf8');
if (source !== fs.readFileSync(files[1], 'utf8')) throw Error('Launcher bundles differ');
const writes = new Map();
for (const [file, original, replacement] of [
  ['OkAdunfX.js', 're=$=>{const[de,Ve]=s[$];return de!==null&&o.has(de)||Ve!==null&&o.has(Ve)}',
    're=$=>s[$].some(key=>key!=null&&o.has(key))'],
  ['OkAdunfX.js', 'o.delete($)&&Ct(s,"cloudburst",$)&&(v+=1),e==="hold"&&Ct(s,"ads",$)&&',
    'o.delete($)&&Ct(s,"cloudburst",$)&&!re("cloudburst")&&(v+=1),e==="hold"&&Ct(s,"ads",$)&&!re("ads")&&'],
  ['Hwnlm6zD.js', "dE['buyMenu'][0x0]===null&&dE['buyMenu'][0x1]===null", '!dE.buyMenu.some(Boolean)'],
]) {
  const paths = files.map(f => path.join(path.dirname(f), file));
  const text = writes.get(paths[0]) ?? fs.readFileSync(paths[0], 'utf8');
  if (text !== (writes.get(paths[1]) ?? fs.readFileSync(paths[1], 'utf8'))) throw Error('Copies differ for ' + file);
  if (text.includes(replacement)) continue;
  if (text.split(original).length !== 2) throw Error('Unexpected bundle ' + file);
  for (const f of paths) writes.set(f, text.replace(original, () => replacement));
}
function edit(start, end, text) {
  const i = source.indexOf(start), j = end ? source.indexOf(end, i + start.length) : i + start.length;
  if (i < 0 || j < 0 || source.lastIndexOf(start) !== i) throw Error('Unexpected bundle at ' + start);
  source = source.slice(0, i) + text + source.slice(j);
}
if (!source.includes('/* multi-bindings-v1 */')) {
edit('const np=(cw,cx,cy)', 'function __aimAgentShare', `
/* multi-bindings-v1 */
const np=(map,action,code)=>code!=null && map[action].includes(code);
function Es(map,code) {
  const found=[];
  for(const action of Object.keys(me)) map[action].forEach((key,slot)=>{
    if(key===code) found.push({action,slot});
  });
  return found;
}
function Ln(map) {
  return Object.fromEntries(Object.keys(me).map(action=>[action,[...(map[action]??me[action])]]));
}
function trimSlots(keys) {
  while(keys.length>2 && keys.at(-1)==null) keys.pop();
  while(keys.length<2) keys.push(null);
  return keys;
}
`);
edit('function ha(cw,cx,cy,cz)', 'Os=cw=>', `
function ha(original,action,slot,code,keep=false) {
  const map=Ln(original), cleared=[];
  if(code!==null) for(const entry of Es(original,code)) {
    if(entry.action===action && entry.slot===slot) continue;
    if(entry.action!==action && (keep||__aimAgentShare(entry.action,action))) continue;
    map[entry.action][entry.slot]=null;
    cleared.push(entry);
  }
  map[action][slot]=code;
  for(const keys of Object.values(map)) trimSlots(keys);
  return {map,cleared};
}
const Cs=(a,b)=>Object.keys(me).every(id=>a[id].length===b[id].length && a[id].every((v,i)=>v===b[id][i])),
`);
edit("cy=Object['keys'](me),cz=new Set(),cA=new Map(),cB=cx['restart']", null, "cy=Object.keys(me),cB=cx.restart");
edit("return Array['isArray'](cG)?[bt(cG", "const bt=cw=>", `return Array.isArray(cG)?cG:null;};
  const map={};
  for(const action of cy) {
    const seen=new Set();
    map[action]=trimSlots(Array.from(cD(action)??me[action],raw=>{
      const key=bt(raw);
      if(!key||seen.has(key)) return null;
      seen.add(key);
      return key;
    }));
  }
  globalThis.__aimKeybinds=map;
  return map;
}`);
edit('function lp(cw,cx){const [cy,cz]', 'function Rs()', "function lp(map,id){return map[id].filter(Boolean).map(Mt).join(' / ')||'Unbound';}");
edit("aY(cw,cA=>{try{localStorage['setItem'](b0",null,"aY(cw,cA=>{globalThis.__aimKeybinds=cA;try{localStorage['setItem'](b0");
edit("function cx(cA,cB,cC){const {map:cD,cleared:cE}=ha(cw['value'],cA,cB,cC)",null,"function cx(cA,cB,cC,keep){const {map:cD,cleared:cE}=ha(cw.value,cA,cB,cC,keep)");
edit("cA=[0x0,0x1],cB=b2(()=>cx['keybinds']",null,`cA=keys=>{
  const indexes=keys.flatMap((key,i)=>key?[i]:[]);
  const empty=keys.indexOf(null);
  return [...indexes,empty<0?keys.length:empty];
},cB=b2(()=>cx['keybinds']`);
edit(":Mt(cB['value'][cS][cT]);function cI",null,":cB.value[cS][cT]?Mt(cB.value[cS][cT]):'+ Add';function cI");
edit("cE['value']='Setting",",window['addEventListener']('keydown',cL", "cE.value='Choose a key for '+cD(cS)+'. Esc cancels.'");
edit("function cP(cS){const cT=cF['value']", "function cR(){cJ(),cx['keybinds']", `
let promptBox;
function focusSlot(action,slot) {
  queueMicrotask(()=>{
    const row=document.querySelector('[data-action-row="'+action+'"]');
    (row?.querySelector('[data-slot="'+action+':'+slot+'"]')??row?.querySelector('.kb-cap'))?.focus();
  });
}
function cP(code) {
  if(!cF.value) return;
  const {action,slot}=cF.value;
  cJ();
  const existing=cB.value[action].indexOf(code);
  if(existing>=0) {
    cE.value=Mt(code)+' already assigned to '+cD(action)+'.';
    focusSlot(action,existing);
    return;
  }
  const conflicts=Es(cB.value,code).filter(x=>!__aimAgentShare(x.action,action));
  function apply(keep) {
    cx.keybinds.bind(action,slot,code,keep);
    cE.value=cD(action)+' · '+cB.value[action].filter(Boolean).map(Mt).join(' / ');
    focusSlot(action,slot);
  }
  if(!conflicts.length) return apply(false);
  const box=promptBox=document.createElement('dialog');
  box.setAttribute('aria-labelledby','kb-choice-title');
  box.style.cssText='max-width:min(420px,85vw);background:#152130;color:white;padding:22px;border:1px solid #718094;line-height:1.5;font:15px/1.5 Arial,sans-serif';
  const title=document.createElement('strong');
  title.id='kb-choice-title';
  title.textContent='Assign '+Mt(code)+' to '+cD(action)+'?';
  const info=document.createElement('p');
  info.textContent='Already used by '+conflicts.map(x=>cD(x.action)).join(', ')+'. Keep both to share the input, or replace its previous assignments.';
  box.append(title,info);
  for(const [label,value] of [['Keep both','keep'],['Replace','replace'],['Cancel','cancel']]) {
    const button=document.createElement('button');
    button.type='button';
    button.textContent=label;
    button.style.cssText='cursor:pointer;color:white;background:#30475d;border:1px solid #8da3b7;margin:4px;padding:9px 14px';
    button.onclick=()=>box.close(value);
    box.append(button);
  }
  box.addEventListener('keydown',e=>e.stopPropagation());
  box.onclose=()=>{
    box.remove();
    if(promptBox!==box) return;
    promptBox=null;
    if(box.returnValue==='keep'||box.returnValue==='replace') apply(box.returnValue==='keep');
    else {cE.value='Canceled. The key was not changed.';focusSlot(action,slot);}
  };
  document.body.append(box);
  box.showModal();
}
function cQ(action,slot) {
  cJ();
  cx.keybinds.clear(action,slot);
  cE.value=cD(action)+' · '+lp(cB.value,action);
  focusSlot(action,slot);
}
`);
edit('return b9(cJ),(cS,cT)',null,'return b9(()=>{cJ();promptBox?.remove();promptBox=null;}),(cS,cT)');
edit('Each key does one action:',"')],-0x1)),bz('button'",'Use Add for more inputs. You can keep or replace shared bindings.');
edit("bz('div',xc,[(bC(),bv(bA,null,bB(cA,cW=>",null,"bz('div',{...xc,style:{display:'flex',flexWrap:'wrap',justifyContent:'flex-end',maxWidth:'65%'}},[(bC(true),bv(bA,null,bB(cA(cB.value[cV.id]),cW=>");
edit("cB['value'][cV['id']][cW]===null",null,"!cB.value[cV.id][cW]");
edit("'title':cW===0x0?'Primary':'Secondary'",null,"'title':cV.label+' · '+cH(cV.id,cW),'aria-label':cV.label+' · '+cH(cV.id,cW)");
edit("Tc=['data-slot','title','onClick']",null,"Tc=['data-slot','title','aria-label','onClick']");
edit("cB['value'][cV['id']][cW]!==null",null,"cB.value[cV.id][cW]");
edit("'aria-label':'Clear",",'title':'Clear','onClick':cX=>cQ", "'aria-label':'Clear '+Mt(cB.value[cV.id][cW])+' from '+cV.label");
edit("Ic)):bG('',!0x0)])),0x40))",null,"Ic)):bG('',!0x0)])),0x80))");
for(const file of files) writes.set(file,source);
}
for(const [file,text] of writes) fs.writeFileSync(file,text);
