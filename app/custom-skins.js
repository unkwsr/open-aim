// Folder skins are data only. After startup and each Collection change, share the same
// accepted catalog with the picker and the native child. No package JavaScript or native plug-ins. Only trusted HLSL is compiled by D3D.
"use strict";
const fs = require("fs"), path = require("path"), crypto = require("crypto");
const { mergeSkins, retiredDownloads } = require("./skin-merge.js");
const weapons = new Set("classic shorty frenzy ghost bandit sheriff stinger spectre bucky judge bulldog guardian warden phantom vandal marshal outlaw operator ares odin melee".split(" "));
const validID = /^[a-z0-9][a-z0-9_-]{0,63}$/;
function ensure(value, message) { if (!value) throw Error(message); }
function file(dir, rel, limit = 512 * 1024 * 1024) {
  let p = dir;
  for (const part of rel.split("/")) {
    ensure(/^[a-z0-9_-][a-z0-9._-]*$/i.test(part) && !part.endsWith("."), "unsafe file path");
    p = path.join(p,part);
    ensure(!fs.lstatSync(p).isSymbolicLink(), "link rejected: "+rel);
  }
  const s = fs.statSync(p);
  ensure(s.isFile() && s.size > 0 && s.size <= limit, "invalid file: "+rel);
  return p;
}
function json(p) { return JSON.parse(fs.readFileSync(p,"utf8").replace(/^\uFEFF/,"")); }
// Skip image pixels and payloads. Full pack checksums are verified by the native reader.
function checkPack(p,id,partial=false) {
  const fd = fs.openSync(p,"r");
  try {
    const size=fs.fstatSync(fd).size;
    let pos=0;
    function take(n) {
      ensure(pos+n<=size,"truncated pack");
      const b=Buffer.alloc(n);
      ensure(fs.readSync(fd,b,0,n,pos)===n,"short read");
      pos+=n; return b;
    }
    const header=take(76);
    const magic=header.subarray(0,8).toString();
    if(magic==="AIMVALZ1" || magic==="AIMVALZ2") {
      const raw=header.readUInt32LE(8), n=header.readUInt32LE(12);
      ensure(raw>=84 && raw<=512*1024*1024 && n>=2 && n<=65536 && size>20+n,
        "invalid compressed viewmodel header");
      pos=16;
      const names=JSON.parse(take(n).toString("utf8"));
      ensure(Array.isArray(names) && names.every(k=>typeof k==="string" &&
        k.length>0 && Buffer.byteLength(k)<=8192) && (magic==="AIMVALZ1" || take(1)[0]===0) && take(4).readUInt32LE()===0xfd2fb528,
        "invalid compressed viewmodel index or Zstandard frame");
      const blobs=new Set(names);
      if(!partial) for(const ext of [".json",".bin"])
        ensure(blobs.has("aim-viewmodel/"+id+ext),"missing internal model data: "+id+ext);
      return blobs;
    }
    ensure(header.subarray(0,8).toString()==="AIMVALPK" && header.readUInt32LE(8)===1 &&
      header.readBigUInt64LE(20)===BigInt(size-36) && header.subarray(36).equals(Buffer.alloc(40)),
      "expected native viewmodel pack v1");
    const number=()=>Number(take(8).readBigUInt64LE());
    const count=number(), blobs=new Set();
    ensure((partial || count>0) && count<=100000,"invalid blob count");
    for(let i=0;i<count;i++) {
      const n=number(); ensure(n>0 && n<=8192,"bad blob name");
      const name=take(n).toString("utf8"), bytes=number();
      ensure(bytes<=size-pos,"truncated blob");
      if(bytes) blobs.add(name);
      pos+=bytes;
    }
    if(!partial) for(const ext of [".json",".bin"])
      ensure(blobs.has("aim-viewmodel/"+id+ext),"missing internal model data: "+id+ext);
    return blobs;
  } finally { fs.closeSync(fd); }
}
function validateIdentity(m,base) {
  ensure(m.id===base && m.version===1,"manifest id must match the folder and version must be 1");
  ensure(weapons.has(m.weapon),"unsupported weapon");
  ensure(typeof m.name==="string" && m.name.trim() && m.name.length<=80 && !/[<>&"\\\x00-\x1f]/.test(m.name),"invalid display name");
}
function validateThumbnail(png) {
  ensure(png.length>=24 && png.subarray(0,8).toString("hex")==="89504e470d0a1a0a" &&
    png.readUInt32BE(16)<=4096 && png.readUInt32BE(20)<=4096,"invalid thumbnail");
}
function readSkin(root,id,reserved,warnings,parent=null,key=null) {
  const base=parent?.id || id;
  const prefix=parent ? "variants/"+key+"/" : "";
  ensure(validID.test(id) && !reserved.has(id) && !id.startsWith("default-"),"invalid or reserved skin ID");
  const dir=path.join(root,base);
  const m=parent?.manifest || json(file(dir,"manifest.json",256*1024));
  validateIdentity(m,base);
  const {weapon,name}=m;
  // Only mandatory model files can reject a complete skin.
  const hasOverride=rel=>parent && fs.existsSync(path.join(dir,prefix,rel));
  const variant=parent ? json(file(dir,prefix+"variant.json",65536)) : null;
  if(parent) {
    ensure(variant?.version===1 && typeof variant.name==="string" && variant.name.trim() &&
      variant.name.length<=48 && !/[<>&"\\\x00-\x1f]/.test(variant.name),"invalid variant label or version");
    ensure(variant.swatch===undefined || /^#[0-9a-f]{6}$/i.test(String(variant.swatch)) &&
      typeof variant.swatch==="string","invalid swatch");
    for(const folder of ["audio","ui","viewmodel","effects","sight"]) {
      const location=path.join(dir,prefix,folder);
      if(fs.existsSync(location)) ensure(!fs.lstatSync(location).isSymbolicLink() &&
        fs.statSync(location).isDirectory(),"unsafe variant folder");
    }
  }
  // Hash inherited files once per family, even with many colorways.
  const verified=parent?.verified || new Set();
  function checked(rel,max) {
    const specific=hasOverride(rel);
    const local=rel;
    if(specific) rel=prefix+rel;
    const p=file(dir,rel,max);
    const info=(specific && variant.files?.[local]) || m.files?.[rel];
    if(info && !verified.has(p)) ensure(fs.statSync(p).size===info.bytes &&
      crypto.createHash("sha256").update(fs.readFileSync(p)).digest("hex")===info.sha256,"checksum mismatch: "+rel);
    if(info) verified.add(p);
    return p;
  }
  const exists=rel=>hasOverride(rel) || fs.existsSync(path.join(dir,rel));
  const optional=(feature,fn)=>{
    try { return fn(); }
    catch(e) { warnings.push({id,feature,reason:e.message}); return null; }
  };
  let flags="",blobs;
  blobs=parent?.blobs || checkPack(checked("viewmodel/"+id+".pack"),id);
  if(parent) {
    flags="D";
    if(hasOverride("viewmodel/override.pack")) {
      const extra=checkPack(checked("viewmodel/override.pack"),base,true);
      blobs=new Set([...blobs,...extra]);
      flags+="P";
    }
  }
  const thumbnail=exists("ui/thumbnail.png") && optional("thumbnail",()=>{
    const p=checked("ui/thumbnail.png",8*1024*1024), png=fs.readFileSync(p);
    validateThumbnail(png);
    return p;
  });
  if(exists("audio")) optional("audio",()=>{
    const cues=new Set();
    for(const location of new Set(["audio",prefix+"audio"])) {
      const audio=path.join(dir,location);
      if(!fs.existsSync(audio)) continue;
      ensure(!fs.lstatSync(audio).isSymbolicLink() && fs.statSync(audio).isDirectory(),"invalid audio folder");
      for(const cue of fs.readdirSync(audio)) cues.add(cue);
    }
    let found=false;
    for(const n of cues){
      if(!/^(?:fire|alternate|reload|inspect|equip|intro|kill[1-5]|Trn[1-5]|Tail[1-5]|inspectintro|inspectloop|inspectend)\.wav$/.test(n)&&
         !(weapon==="melee"&&/^(?:attack[1-7]|heavy)\.wav$/.test(n))) continue;
      checked("audio/"+n,64*1024*1024); found=true;
    }
    if(found) flags+="a";
    if(found && exists("audio/profile.json")) optional("layered audio",()=>{
      const profile=json(checked("audio/profile.json",16384));
      const {fire,inspect}=profile;
      ensure(profile.version===1 && Number.isInteger(fire?.variants) &&
        fire.variants>=1 && fire.variants<=5 &&
        [inspect?.introMs,inspect?.loopMs,inspect?.stopMs].every(Number.isInteger) &&
        inspect.introMs>=0 && inspect.introMs<=inspect.loopMs && inspect.loopMs<inspect.stopMs &&
        inspect.stopMs<=300000 &&
        [fire.tailGain,fire.shotGain,inspect.gain,profile.killGain].every(x=>Number.isFinite(x)&&x>=0&&x<=2),
        "invalid layered audio profile");
      checked("audio/intro.wav",64*1024*1024);
      checked("audio/inspect.wav",64*1024*1024);
      for(let i=1;i<=fire.variants;i++) for(const base of ["Tail","Trn"])
        checked("audio/"+base+i+".wav",64*1024*1024);
      flags+="l";
    });
  });
  // An optional, non-emissive housing can ship before any effects module.
  if(exists("sight")) optional("sight",()=>{
    const spec=json(checked("sight/sight.json",2*1024*1024));
    ensure(spec?.version===1 && typeof spec.socket==="string" && spec.socket.length>0 &&
        spec.device?.bones?.names?.length && Array.isArray(spec.device.groups),"invalid sight description");
    checked("sight/sight.bin",16*1024*1024);
    for(const name of ["color","normal","orm","scope"]){
      const rel="sight/"+name+".png";
      if(name==="scope" && !spec.device.groups.some(g=>g?.role==="scope")) continue;
      if(name!=="color" && name!=="scope" && !exists(rel)) continue;
      const png=fs.readFileSync(checked(rel,16*1024*1024));
      ensure(png.length>=24 && png.subarray(0,8).toString("hex")==="89504e470d0a1a0a" &&
        png.readUInt32BE(16)<=4096 && png.readUInt32BE(20)<=4096,"invalid "+rel);
    }
    if(spec.projection){
      const p=spec.projection;
      ensure([p.width,p.height,p.rate].every(x=>Number.isFinite(x)&&x>0) &&
          Number.isFinite(p.delay)&&p.delay>=0,"invalid sight projection");
      for(const k of ["normal","orm","ao","reticle"]) checked("sight/"+k+".png",16*1024*1024);
    }
    flags+="h";
  });
  if(exists("vfx.json")) optional("descriptor",()=>{
    const desc=json(checked("vfx.json",4*1024*1024));
    ensure(typeof desc?.skin==="string" && Array.isArray(desc.levels?.vfx) &&
      desc.levels.vfx.every(k=>typeof k==="string" && Object.hasOwn(desc.effects||{},k)),
      "expected native levels.vfx and named effects");
    for(const ext of [".vfx.json",".vfx.bin"])
      ensure(blobs.has("aim-viewmodel/"+base+ext),"missing optional "+ext+" blob");
    flags+="v";
  });
  if(exists("effects/meshes.json")) optional("mesh effects",()=>{
    const cfg=json(checked("effects/meshes.json",16384));
    const keys=cfg?.meshes;
    ensure(cfg?.version===1 && Array.isArray(keys) && keys.length>0 && keys.length<=16 &&
      new Set(keys).size===keys.length,"invalid mesh list");
    let total=0;
    for(const key of keys){
      ensure(typeof key==="string" && /^[a-z][a-z0-9_-]{0,47}$/.test(key),"invalid mesh name");
      const stem="effects/"+key;
      const spec=json(checked(stem+".json",16384));
      ensure(spec.version===1 && typeof spec.bone==="string" && spec.bone.length>0 &&
        ["always","idle","equip","inspect","reload","fire","ads"].includes(spec.event),"invalid mesh settings");
      const tint=exists(stem+".tint.json")?json(checked(stem+".tint.json",1024)):spec;
      ensure(Array.isArray(tint.color)&&tint.color.length===4&&tint.color.every((v,i)=>
        Number.isFinite(v)&&v>=0&&v<=(i===3?1:16)),"invalid mesh color");
      checked(stem+".hlsl",262144);
      const bin=checked(stem+".bin",32*1024*1024);
      const size=fs.statSync(bin).size;
      total+=size;
      const h=Buffer.alloc(24),fd=fs.openSync(bin,"r");
      try{fs.readSync(fd,h,0,24,0)}finally{fs.closeSync(fd)}
      const v=h.readUInt32LE(8),n=h.readUInt32LE(12),m=h.readUInt32LE(16),f=h.readUInt32LE(20);
      ensure(h.toString("ascii",0,4)==="AVFX" && h.readUInt32LE(4)===1 && v>0 && v<=500000 &&
        n>0 && n<=1500000 && n%3===0 && m>0 && m<=128 && f>0 && f<=3601 &&
        size===24+32*v+n*4+m*8+64*f*m && total<=64*1024*1024,"invalid mesh data");
    }
    flags+="g";
  });
  const cfg=exists("effects/controller.json") && optional("controller",()=>{
    const doc=json(checked("effects/controller.json",512*1024));
    ensure(doc?.version===1,"unsupported effect controller");
    return doc;
  });
  if(cfg?.material) optional("material",()=>{
    checked("effects/surface.hlsl",262144);
    const event=cfg.material.event||"inspect";
    ensure(["equip","reload","fire","kill","milestone","inspect"].includes(event),"invalid event");
    if(exists("effects/vertex.hlsl")) { checked("effects/vertex.hlsl",262144); flags+="x"; }
    flags+="s";
  });
  if(cfg?.flash) optional("flash",()=>{
    checked("effects/flash.hlsl",262144);
    const f=cfg.flash;
    const positive=(a,n,max)=>Array.isArray(a) && a.length===n && a.every(x=>Number.isFinite(x)&&x>0&&x<=max);
    ensure(positive(f.life,2,10)&&positive(f.span,4,4096)&&Array.isArray(f.textures)&&f.textures.length===6,"invalid flash");
    for(const n of f.textures) {
      ensure(typeof n==="string" && /^[a-z0-9_-][a-z0-9_.-]*\.png$/i.test(n),"invalid flash map");
      checked("viewmodel/"+n);
    }
    flags+="m";
  });
  // Explicit false suppresses even the default banner. Omission keeps the usual fallback.
  if(cfg?.banner===false) flags+="n";
  else if(cfg?.banner) optional("banner",()=>{
    const b=cfg.banner;
    ensure(Array.isArray(b.seconds) && b.seconds.length===2 && b.seconds.every(t=>Number.isFinite(t)&&t>0&&t<=60)
      && Array.isArray(b.introFrames) && b.introFrames.length===2 &&
      [...b.introFrames,b.fps,b.fadeFrames].every(k=>Number.isInteger(k)&&k>0&&k<=120),"invalid atlas timing");
    checked("ui/banner.png",64*1024*1024); flags+="b";
  });
  return {id,weapon,name,flags,thumbnail,manifest:m,blobs,verified,
    ...(parent ? {family:"custom:"+base,variant:variant.name,swatch:variant.swatch} : {})};
}
function scan(root, reserved) {
  const skins=[], errors=[], warnings=[];
  try {
    fs.mkdirSync(root,{recursive:true});
    ensure(!fs.lstatSync(root).isSymbolicLink(),"CustomSkins must be a real directory");
    for(const d of fs.readdirSync(root,{withFileTypes:true}).sort((a,b)=>a.name.localeCompare(b.name))) {
      if(!d.isDirectory() && !d.isSymbolicLink()) continue;
      try {
        ensure(!d.isSymbolicLink(),"package links are unsupported");
        ensure(skins.length<256,"catalog full");
        skins.push(readSkin(root,d.name,reserved,warnings));
      } catch(e) { errors.push(d.name+": "+e.message); }
    }
  } catch(e) { errors.push(e.message); }
  // Reserve all valid standalone IDs before assigning generated IDs.
  const used=new Set([...reserved,...skins.map(s=>s.id)]);
  for(const parent of skins.slice()) {
    const dir=path.join(root,parent.id,"variants");
    if(!fs.existsSync(dir)) continue;
    const warn=reason=>warnings.push({id:parent.id,feature:"variants",reason});
    try {
      ensure(!fs.lstatSync(dir).isSymbolicLink(),"variant root must be a real folder");
      for(const d of fs.readdirSync(dir,{withFileTypes:true}).sort((a,b)=>a.name.localeCompare(b.name, "en",{numeric:true}))) {
        if(skins.length>=256) { warn("catalog full"); break; }
        if(!d.isDirectory() && !d.isSymbolicLink()) continue;
        try {
          ensure(d.isDirectory() && !d.isSymbolicLink() && validID.test(d.name) &&
            !d.name.includes("--") && d.name!=="standard","invalid variant folder");
          const id=parent.id+"--"+d.name;
          const child=readSkin(root,id,used,warnings,parent,d.name);
          used.add(id);
          skins.push(child);
          parent.family=child.family;
          parent.variant="Standard";
          const color=parent.manifest.swatch;
          if(typeof color==="string" && /^#[0-9a-f]{6}$/i.test(color)) parent.swatch=color;
        } catch(e) { warn(d.name+": "+e.message); }
      }
    } catch(e) { warn(e.message); }
  }
  const list=skins.map(({id,weapon,name,thumbnail,family,variant,swatch})=>({id,weapon,name,hasPreview:!!thumbnail,
    ...(family ? {family,variant,...(swatch ? {swatch} : {})} : {})}));
  const thumbs=new Map(skins.map(s=>["/aim-ui/collection/"+s.weapon+"--"+s.id+".png",s.thumbnail]));
  return {list,errors,warnings,thumbnail:url=>thumbs.get(url),
    env:{AIMVAL_SKIN_ROOT:root,AIMVAL_SKIN_LIST:skins.map(s=>[s.id,s.weapon,s.flags].join(":")).join(";")}};
}
// Keep installed skins outside resources. The patch updater manages that entire tree.
function reservedIds(appDir, nativeDir) {
  const reserved=new Set([...weapons,"default","viewmodel","holo-meridian","silkleaf-fan","orange-butterfly"]);
  const collection=fs.readFileSync(path.join(appDir,"collection.js"),"utf8");
  for(const m of collection.matchAll(/\bid["']?\s*:\s*["']([a-z0-9_-]+)["']/g)) reserved.add(m[1]);
  // On first installed launch the stock packs may still be downloading.
  const contentList = path.join(appDir, "content-list.json");
  if (fs.existsSync(contentList)) {
    try {
      for (const [rel] of JSON.parse(fs.readFileSync(contentList, "utf8")).files) {
        if (rel.startsWith("native/assets-local/content/viewmodels/") && rel.endsWith(".pack"))
          reserved.add(path.basename(rel, ".pack"));
      }
    } catch (e) { console.warn("Stock skin list:", e.message); }
  }
  const viewmodels=path.join(nativeDir,"assets-local/content/viewmodels");
  try { for(const f of fs.readdirSync(viewmodels)) reserved.add(path.basename(f,".pack")); }
  catch(e) { console.warn("Stock skins:",e.message); }
  return reserved;
}
// skin-levels-v1: what each upgrade level of a skin unlocks, for the menu. The engine reads the same file.
// level-looks-v1: a level with another model has its own pack ("look") and often its own picture ("pic").
// Both are named only when their file is installed, so the menu never promises a look that cannot show.
function skinLevels(nativeDir, sites=[]) {
  const packs=path.join(nativeDir,"assets-local/content/viewmodels");
  const pack=id=>/^[a-z0-9-]+$/.test(id||"") && fs.existsSync(path.join(packs,id+".pack"));
  const pic=(weapon,id)=>/^[a-z0-9-]+$/.test(id||"") && sites.some(s=>fs.existsSync(path.join(s,"aim-ui/collection",weapon+"--"+id+".png")));
  // finishers-off-v1: a "Finisher" level promises a finisher only when the engine has one for the skin
  // (data/skins/finishers.json names it and its pack is installed); otherwise that level adds the kill banner, so it says so.
  let finishers={};try{finishers=JSON.parse(fs.readFileSync(path.join(nativeDir,"data/skins/finishers.json"),"utf8"))||{}}catch{}
  const finisherOn=ids=>(ids||[]).some(id=>/^[a-z0-9-]+$/.test(finishers[id]||"")&&fs.existsSync(path.join(nativeDir,"assets-local/content/finishers",finishers[id]+".pack")));
  try {
    return JSON.parse(fs.readFileSync(path.join(nativeDir,"data/skins/levels.json"),"utf8")).skins
      .map(s=>({family:s.family,tier:s.tier,ids:s.ids,base:s.base,levels:s.levels.map(l=>({label:l.item==="Finisher"&&!finisherOn(s.ids)?"Kill banner":l.label,
        ...(l.otherLook&&!pack(l.look)?{otherLook:true}:{}),...(pack(l.look)?{look:l.look}:{}),...(pic(s.weapon,l.pic)?{pic:l.pic}:{})}))}));
  } catch(e) {
    if(e.code!=="ENOENT") console.warn("Skin levels:",e.message);
    return [];
  }
}
// Skins with one engine pack per color (assets-local, never in git). A PC that imported them has its own list beside the
// packs; everywhere else data/skins/collection.json names them all, and those whose pack is here or can be downloaded count.
function packSkins(nativeDir) {
  for(const name of ["assets-local/skins.json","data/skins/collection.json"]) try {
    return {imported:name.startsWith("assets-local"),skins:JSON.parse(fs.readFileSync(path.join(nativeDir,name),"utf8"))
      .filter(s=>weapons.has(s.weapon) && /^[a-z0-9-]+$/.test(s.id))};
  } catch(e) {
    if(e.code!=="ENOENT") console.warn("Skin list:",e.message);
  }
  return {imported:false,skins:[]};
}
// The skins a build can download one by one (content-store.js), by id.
function downloadable(appDir) {
  try { return new Set(Object.values(JSON.parse(fs.readFileSync(path.join(appDir,"content-list.json"),"utf8")).groups || {}).flatMap(g=>g.ids || [])); }
  catch(e) { if(e.code!=="ENOENT") console.warn("Skin downloads:",e.message); return new Set(); }
}
// skin-state-parts-v1: the installed engine shows parts by state rules (the top player outline of VCT knives from the
// first kill). The engine marks that with a text in its file; read once per engine file.
const MARK="aimval-feature:skin-state-parts-v1";
let engineSeen=null;
function engineHasStateParts(nativeDir) {
  const exe=[process.env.AIM_NATIVE_EXE,path.join(nativeDir,"aimval-engine.exe"),path.join(nativeDir,"build/release/apps/client/aimval-engine.exe")]
    .find(p=>p && fs.existsSync(p));
  if(!exe) return false;
  try {
    const stat=fs.statSync(exe), key=exe+"|"+stat.size+"|"+stat.mtimeMs;
    if(engineSeen?.key===key) return engineSeen.on;
    const bytes=fs.readFileSync(exe);
    engineSeen={key,on:bytes.includes(MARK)};
    return engineSeen.on;
  } catch(e) { console.warn("Engine features:",e.message); return false; }
}
function discover(appDir, home=path.resolve(appDir,".."), nativeDir=path.join(home,"native")) {
  const result=scan(path.join(home,"CustomSkins"),reservedIds(appDir, nativeDir));
  const report={loaded:result.list,skipped:result.errors,warnings:result.warnings,features:result.env.AIMVAL_SKIN_LIST};
  try {fs.writeFileSync(path.join(home,"skin-loader-report.json"),JSON.stringify(report,null,2)+"\n");}
  catch(e) {console.warn("Skin report:",e.message);}
  if(result.errors.length) console.warn("Skipped skin packages:",result.errors);
  const packs=path.join(nativeDir,"assets-local/content/viewmodels"), sites=[path.join(appDir,"site"),path.join(nativeDir,"../site")];
  const hasPack=id=>fs.existsSync(path.join(packs,id+".pack"));
  let {imported,skins:local}=packSkins(nativeDir);
  result.more=[];
  if(!imported && local.length) {
    const offered=downloadable(appDir), picture=s=>sites.some(dir=>fs.existsSync(path.join(dir,"aim-ui/collection",s.weapon+"--"+s.id+".png")));
    const all=local.map(s=>({...s,local:true,hasPreview:picture(s)}));
    local=all.filter(s=>hasPack(s.id));
    // Not here yet, for Collection's downloads. replaces: the openVaim skin it takes the place of once it is here.
    result.more=mergeSkins(all.filter(s=>!hasPack(s.id) && offered.has(s.id)));
  }
  // skin-dedupe-v1: one tile per skin, openVaim's own version or the import (skin-merge.js prefer).
  const custom=result.list, more=new Set(result.more.map(s=>s.id));
  result.list=mergeSkins(local,hasPack,custom);
  result.retired=retiredDownloads([...local,...result.more],id=>more.has(id) || hasPack(id));
  result.levels=skinLevels(nativeDir,sites);
  result.stateParts=engineHasStateParts(nativeDir);
  return result;
}
let installed, library;
function refresh() {
  const {home,nativeDir} = library;
  return installed = discover(__dirname,home,nativeDir);
}
function locations(app) {
  const packaged = app?.isPackaged;
  const home = packaged ? app.getPath("userData") : path.resolve(__dirname, "..");
  const nativeDir = packaged ? path.join(process.resourcesPath, "native")
    : path.resolve(__dirname, process.env.AIM_NATIVE_ROOT || "../native");
  return {home, nativeDir};
}
// Start after game asset repair and before either menu injection or a native launch.
async function prepare(app, progress, signal) {
  const {home, nativeDir} = locations(app);
  library = require("./skin-updates.js").createLibrary({
    home, nativeDir, packaged: app.isPackaged, appVersion: require("./package.json").version,
    reserved: reservedIds(__dirname, nativeDir), progress, signal
  });
  // skin-dedupe-v1: a download whose pair prefers the installed import is not offered.
  const catalog = library.catalog;
  library.catalog = (list,retry) => catalog(list,retry).then(result => {
    const retired = current().retired || new Set();
    return {...result,available:(result.available || []).filter(s => !retired.has(s.id))};
  });
  try {
    await library.start();
  } catch (error) {
    console.warn("Skin updates unavailable:", error.message);
  }
  return refresh();
}
function current() {
  if (installed) return installed;
  const {home, nativeDir} = locations(require("electron").app);
  return installed = discover(__dirname, home, nativeDir);
}
module.exports = { skinLevels, scan, discover, engineHasStateParts, current, prepare, locations, reservedIds, validateIdentity, validateThumbnail,
  refresh, library: () => library };
