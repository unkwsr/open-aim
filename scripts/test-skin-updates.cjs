// No network, local game assets or user settings required.
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const os = require("node:os");
const path = require("node:path");
const { createHash } = require("node:crypto");
const { createLibrary } = require("../app/skin-updates.js");
const { discover } = require("../app/custom-skins.js");
const { parseTree } = require("../app/skin-github.js");
const { receipt } = require("../app/skin-files.js");
const key = "example-vandal";
const variant = "variants/blue/variant.json";
const packName = "viewmodel/" + key + ".pack";
const json = obj => Buffer.from(JSON.stringify(obj));
const sha = data => createHash("sha1").update(data).digest("hex");

function fixture(t) {
  const root = fs.mkdtempSync(path.join(os.tmpdir(),"openvaim-sync-"));
  t.after(() => {
    assert.equal(path.dirname(root),path.resolve(os.tmpdir()));
    assert.ok(path.basename(root).startsWith("openvaim-sync-"));
    fs.rmSync(root,{recursive:true,force:true});
  });
  const app = path.join(root,"app"), dir = path.join(root,"CustomSkins",key);
  fs.mkdirSync(app);
  fs.writeFileSync(path.join(app,"collection.js"),"[]");
  fs.mkdirSync(path.join(root,"native/assets-local/content/viewmodels"),{recursive:true});
  // Only the native index is read by the desktop loader.
  const names=json(["bin","json"].map(ext=>"aim-viewmodel/"+key+"."+ext));
  const pack=Buffer.alloc(16+names.length+64);
  pack.write("AIMVALZ1");
  pack.writeUInt32LE(100,8);
  pack.writeUInt32LE(names.length,12);
  names.copy(pack,16);
  pack.writeUInt32LE(0xfd2fb528,16+names.length);
  const files = {
    "manifest.json":json({version:1,weapon:"vandal",id:key,name:"Demo"}),
    [packName]:pack,
    [variant]:json({version:1,name:"Blue"})
  };
  const api = "https://api.github.com/repos/tester/fork/";
  const assets = [], requests = [];
  let commit, doc, frozen;
  function publish() {
    frozen = {...files};
    const tree = Object.entries(frozen).map(([rel,bytes]) => ({
      path:key+"/"+rel,type:"blob",mode:"100644",size:bytes.length,
      sha:sha(Buffer.concat([Buffer.from("blob "+bytes.length+"\0"),bytes]))
    }));
    const id = sha(json(tree));
    commit = sha("commit"+id);
    doc = {sha:sha("root"+id),truncated:false,tree:[
      {path:key,type:"tree",mode:"040000",sha:id},...tree
    ]};
    return doc;
  }
  publish();
  function fetchImpl(url, init) {
    requests.push(url);
    assert.equal(init.redirect,"error");
    assert.equal(init.credentials,"omit");
    if (url===api+"commits?sha=main&path=CustomSkins&per_page=1") return new Response(json([{sha:commit}]));
    if (url===api+"git/trees/"+commit+":CustomSkins?recursive=1") return new Response(json(doc));
    const prefix="https://raw.githubusercontent.com/tester/fork/"+commit+"/CustomSkins/"+key+"/";
    assert.ok(url.startsWith(prefix),url);
    const rel=url.slice(prefix.length);
    assets.push(rel);
    return new Response(frozen[rel]);
  }
  let library;
  const run = opts => {
    library = createLibrary({home:root,packaged:true,repository:"tester/fork",appVersion:"1.6.0",fetchImpl,...opts});
    return library.start();
  };
  const list = () => discover(app,root).list;
  const browse = () => library.catalog(list());
  const change = (action,id=key,opts={}) => library.change(action,id,{count:list().length,...opts});
  const download = async opts => {
    const report = await run(opts);
    assert.equal(report.skins[0].status,"available");
    assert.equal((await browse()).available[0].id,key);
    return change("download");
  };
  return {root,dir,files,assets,requests,publish,run,list,fetchImpl,browse,change,download,get library(){return library;}};
}

test("first install, unchanged launch, one-file update and stale GitHub response",async t=>{
  const f=fixture(t);
  const old=f.files[variant];
  assert.equal(await f.download(),"installed");
  assert.deepEqual(f.list().map(s=>s.variant),["Standard","Blue"]);
  assert.equal(f.assets.length,3); // the verified catalog manifest is reused
  f.assets.length=0;
  assert.equal((await f.run()).skins[0].status,"current");
  assert.deepEqual(f.assets,[]);
  f.files[variant]=json({version:1,name:"Sky"});
  f.publish();
  const result=(await f.run()).skins[0];
  assert.equal(result.status,"updated");
  assert.equal(result.reused,2);
  assert.deepEqual(f.assets,[variant]);
  f.files[variant]=old;
  f.publish();
  assert.equal((await f.run()).skins[0].status,"older");
  assert.equal(f.list()[1].variant,"Sky");
});
test("managed files removed in a revision disappear, omitted families are retained",async t=>{
  const f=fixture(t);
  await f.download();
  delete f.files[variant]; f.publish();
  assert.equal((await f.run()).skins[0].downloaded,0);
  assert.equal(f.list().length,1);
  assert.deepEqual((await f.run({fetchImpl:()=>new Response("[]")})).skins,[]);
  assert.equal(f.list().length,1);
});
test("a folder locked for a moment by another program still installs and deletes",async t=>{
  const f=fixture(t);
  await f.run(); await f.browse();
  const real=fs.renameSync;
  t.after(()=>{fs.renameSync=real;});
  let locks=3, tries=0;
  fs.renameSync=(a,b)=>{
    tries++;
    if(locks-->0) throw Object.assign(Error("EPERM: operation not permitted, rename"),{code:"EPERM"});
    return real(a,b);
  };
  assert.equal(await f.change("download"),"installed");
  assert.equal(tries,4);
  assert.equal(f.list().length,2);
  locks=2;
  assert.equal(await f.change("delete"),"deleted");
  assert.equal(f.list().length,0);
});
test("unfinished download files do not block the next download",async t=>{
  const f=fixture(t);
  await f.run(); await f.browse();
  fs.mkdirSync(path.join(f.root,".skin-updates/incoming/old"),{recursive:true});
  assert.equal(await f.change("download"),"installed");
});
test("a manual install is never taken over, even if the ID matches",async t=>{
  const f=fixture(t);
  fs.mkdirSync(f.dir,{recursive:true});
  fs.writeFileSync(path.join(f.dir,"notes.txt"),"mine");
  assert.equal((await f.run()).skins[0].status,"manual");
  assert.equal(f.assets.length,0);
  assert.equal(fs.readFileSync(path.join(f.dir,"notes.txt"),"utf8"),"mine");
});
test("edits before or during a download survive",async t=>{
  const f=fixture(t);
  await f.download();
  f.files[variant]=json({version:1,name:"New"});
  f.publish();
  const change=()=>fs.writeFileSync(path.join(f.dir,variant),json({version:1,name:"My edit"}));
  assert.equal((await f.run({progress:change})).skins[0].status,"modified");
  f.assets.length=0;
  assert.equal((await f.run()).skins[0].status,"modified");
  assert.equal(f.assets.length,0);
  assert.equal(f.list()[1].variant,"My edit");
});
test("refuse unsafe entries, links, duplicate names, missing model and truncated trees",t=>{
  const f=fixture(t);
  const doc=f.publish();
  for(const rel of ["../x.json","audio/../../a.wav","C:/plugin.exe","audio/aux.wav","effects/a.wav:bad","ui/file.js","variants/BLUE/variant.json"]){
    assert.throws(()=>parseTree({...doc,tree:[...doc.tree,{...doc.tree[1],path:key+"/"+rel}]}));
  }
  for(const mode of ["120000","160000","100755"]) {
    assert.throws(()=>parseTree({...doc,tree:[...doc.tree.slice(0,3),{...doc.tree[3],mode}]}));
  }
  assert.throws(()=>parseTree({...doc,truncated:true}));
  assert.throws(()=>parseTree({...doc,tree:doc.tree.slice(0,2)}));
});
test("an incomplete model folder cannot block a complete sibling",async t=>{
  const f=fixture(t);
  const doc=f.publish();
  doc.tree.push({type:"blob",mode:"100644",path:"README.md",sha:sha("info"),size:4});
  doc.tree.push({type:"tree",mode:"040000",path:"unfinished",sha:sha("empty")});
  const result=await f.run();
  assert.match(result.errors[0],/unfinished/);
  assert.equal(result.skins[0].status,"available");
  assert.equal((await f.browse()).available.length,1);
  assert.equal(await f.change("download"),"installed");
  assert.equal(f.list().length,2);
});
test("offline startup, redirects and API throttling keep the previous catalog",async t=>{
  const f=fixture(t);
  await f.download();
  for(const fetchImpl of [
    ()=>{throw Error("offline");},
    ()=>new Response(null,{status:302,headers:{location:"https://example.invalid/"}}),
    ()=>new Response("limit",{status:403}),
    ()=>new Response(json([{sha:"../main"}]))
  ]) assert.equal((await f.run({fetchImpl})).errors.length,1);
  assert.equal(f.list().length,2);
});
test("never accept corrupted or oversized content, including after a valid install",async t=>{
  const f=fixture(t);
  await f.download();
  f.files[variant]=json({version:1,name:"Test"});
  f.publish();
  for (const diff of [-1,0,1]) {
    const fetchImpl=(url,init)=>url.endsWith(variant)?new Response(Buffer.alloc(f.files[variant].length+diff)):f.fetchImpl(url,init);
    assert.match((await f.run({fetchImpl})).errors[0],/checksum|declared size/);
    assert.equal(f.list()[1].variant,"Blue");
  }
});
test("wire encoding size can exceed decoded file size for small gzip files",async t=>{
  const f=fixture(t);
  const fetchImpl=(url,init)=>url.endsWith(variant)?new Response(f.files[variant],{
    headers:{"Content-Encoding":"gzip","Content-Length":String(f.files[variant].length+15)}
  }):f.fetchImpl(url,init);
  assert.equal(await f.download({fetchImpl}),"installed");
});
test("manifest SHA-256 mismatch and invalid pack are rejected before replacement",async t=>{
  const f=fixture(t);
  await f.download();
  const original=f.files["manifest.json"];
  f.files["manifest.json"]=json({...JSON.parse(original),files:{[packName]:{bytes:f.files[packName].length,sha256:"0".repeat(64)}}});
  f.publish();
  assert.match((await f.run()).errors[0],/Manifest checksum/);
  f.files["manifest.json"]=original;
  f.files[packName]=Buffer.from("bad");
  f.publish();
  assert.match((await f.run()).errors[0],/validation failed/);
  assert.equal(f.list().length,2);
});
test("skip aborts transfers, leaves original data and no stale staging directory",async t=>{
  const f=fixture(t);
  await f.download();
  f.files[variant]=json({version:1,name:"Test"}); f.publish();
  const controller=new AbortController();
  const report=await f.run({signal:controller.signal,progress:()=>controller.abort()});
  assert.equal(report.skipped,true);
  assert.deepEqual(report.errors,[]);
  assert.ok(!fs.existsSync(path.join(f.root,".skin-updates/incoming")));
  assert.equal(f.list()[1].variant,"Blue");
});
test("source checkouts never pull into the author folder",async t=>{
  const f=fixture(t);
  await f.run({packaged:false});
  assert.equal(f.requests.length,0);
});
test("reserved IDs skip all requests for assets and future versions stop after metadata",async t=>{
  const f=fixture(t);
  f.files["manifest.json"]=json({...JSON.parse(f.files["manifest.json"]),minAppVersion:"1.10.0"});
  f.publish();
  assert.equal((await f.run({reserved:new Set([key])})).skins[0].status,"reserved");
  assert.equal(f.assets.length,0);
  assert.equal((await f.run()).skins[0].status,"available");
  assert.deepEqual((await f.browse()).available,[]);
  assert.deepEqual(f.assets,["manifest.json"]);
});
test("interrupted swap restores on next offline launch",async t=>{
  const f=fixture(t);
  await f.download();
  assert.ok(fs.existsSync(path.join(f.dir,receipt)));
  fs.renameSync(f.dir,path.join(f.root,".skin-updates","previous"));
  assert.deepEqual((await f.run({packaged:false})).restored,[key]);
  assert.equal(f.list().length,2);
});
test("locked swap restores the existing folder immediately",async t=>{
  const f=fixture(t);
  await f.download();
  f.files[variant]=json({version:1,name:"Test"}); f.publish();
  const rename=fs.renameSync;
  t.mock.method(fs,"renameSync",(from,to)=>{
    if(path.basename(path.dirname(from))==="incoming") throw Error("locked");
    return rename(from,to);
  });
  assert.match((await f.run()).errors[0],/locked/);
  assert.equal(f.list()[1].variant,"Blue");
});
test("unrecognized staging contents are preserved",async t=>{
  const f=fixture(t);
  const incoming=path.join(f.root,".skin-updates","incoming");
  fs.mkdirSync(incoming,{recursive:true});
  fs.writeFileSync(path.join(incoming,"notes.txt"),"preserve");
  assert.match((await f.run()).errors[0],/Unknown staging/);
  assert.equal(fs.readFileSync(path.join(incoming,"notes.txt"),"utf8"),"preserve");
});

test("clean launches fetch only the tree, Collection lists offers and installs only on demand",async t=>{
  const f=fixture(t);
  assert.equal((await f.run()).skins[0].status,"available");
  assert.deepEqual(f.assets,[]);
  assert.deepEqual(f.list(),[]);
  const {available,managed}=await f.browse();
  assert.equal(available[0].weapon,"vandal");
  assert.equal(available[0].variants,1);
  assert.equal(available[0].bytes,Object.values(f.files).reduce((n,b)=>n+b.length,0));
  assert.deepEqual(managed,[]);
  await f.browse();
  assert.deepEqual(f.assets,["manifest.json"]);
  assert.equal(await f.change("download"),"installed");
  assert.equal(f.library.managed(key),true);
  assert.equal((await f.browse()).managed[0].bytes,available[0].bytes);
  assert.equal(await f.change("delete"),"deleted");
  assert.equal(fs.existsSync(f.dir),false);
  f.files[variant]=json({version:1,name:"New"}); f.publish();
  f.assets.length=0;
  assert.equal((await f.run()).skins[0].status,"available");
  assert.deepEqual(f.assets,[]);
  assert.deepEqual(f.list(),[]);
  await f.browse();
  await f.change("download");
  assert.equal(f.list()[1].variant,"New");
});
test("manual, modified, reserved and unknown folders cannot be deleted",async t=>{
  const f=fixture(t);
  await f.download();
  for(const id of ["../"+key,key+"--blue","default-vandal",{},null]) await assert.rejects(f.change("delete",id));
  await f.run({reserved:new Set([key])});
  await assert.rejects(f.change("delete"));
  await f.run();
  fs.writeFileSync(path.join(f.dir,variant),json({version:1,name:"Local"}));
  await assert.rejects(f.change("delete"),/changed/);
  assert.equal(f.list()[1].variant,"Local");
  fs.unlinkSync(path.join(f.dir,receipt));
  assert.equal(f.library.managed(key),false);
  await assert.rejects(f.change("delete"),/Manual/);
  assert.deepEqual((await f.browse()).available,[]);
  assert.equal(f.list().length,2);
});
test("offline players can delete a downloaded skin even if the repository is unavailable",async t=>{
  const f=fixture(t);
  await f.download();
  await f.run({fetchImpl:()=>{throw Error("offline")}});
  const catalog=await f.browse();
  assert.equal(catalog.offline,true);
  assert.equal(catalog.managed[0].id,key);
  assert.equal(await f.change("delete"),"deleted");
  assert.deepEqual(f.list(),[]);
});
test("cancel, concurrent requests, invalid offers and local additions leave no partial install",async t=>{
  const f=fixture(t);
  await f.run();
  await assert.rejects(f.change("download"));
  await f.browse();
  await assert.rejects(f.change("download","../../bad"));
  const first=f.change("download",key,{progress:()=>f.library.cancel(key)});
  await assert.rejects(f.change("download"),/Wait/);
  await assert.rejects(first,{name:"AbortError"});
  assert.ok(!fs.existsSync(path.join(f.root,".skin-updates/incoming")));
  await assert.rejects(f.change("download",key,{count:255}),/full/);
  assert.ok(!fs.existsSync(f.dir));
  await assert.rejects(f.change("download",key,{progress:()=>fs.mkdirSync(f.dir,{recursive:true})}));
  assert.deepEqual(fs.readdirSync(f.dir),[]);
});
test("starting a round during a change prevents install and rolls back delete",async t=>{
  const f=fixture(t);
  await f.run();
  await f.browse();
  let checks=0;
  await assert.rejects(f.change("download",key,{beforeCommit(){if(++checks===2)throw Error("playing")}}),/playing/);
  assert.ok(!fs.existsSync(f.dir));
  await f.change("download");
  checks=0;
  await assert.rejects(f.change("delete",key,{beforeCommit(){if(++checks===3)throw Error("playing")}}),/playing/);
  assert.equal(f.list().length,2);
});
test("unsafe catalog names are not shown and bad preview bytes cannot reach the page",async t=>{
  const f=fixture(t);
  f.files["ui/thumbnail.png"]=Buffer.from("bad");
  f.publish();
  await f.run();
  await f.browse();
  await assert.rejects(f.library.preview(key),/thumbnail/);
  assert.equal(await f.library.preview("../../bad"),null);
  f.files["manifest.json"]=json({version:1,weapon:"vandal",id:key,name:"<img onerror=bad>"});
  f.publish();
  await f.run();
  assert.deepEqual((await f.browse()).available,[]);
});

test("a new skin beside an installed revision stays optional", async t=>{
  const f=fixture(t);
  await f.download();
  f.assets.length=0;
  f.files[variant]=json({version:1,name:"Amber"});
  const doc=f.publish();
  const other="example-phantom";
  doc.tree.push({type:"tree",mode:"040000",path:other,sha:sha(other)});
  for(const entry of doc.tree.filter(e=>e.type==="blob")) {
    doc.tree.push({...entry,path:entry.path.replaceAll(key,other)});
  }
  const result=await f.run();
  assert.deepEqual(result.errors,[]);
  assert.deepEqual(result.skins.map(x=>x.status),["updated","available"]);
  assert.deepEqual(f.assets,[variant]);
  assert.equal(f.list()[1].variant,"Amber");
  assert.equal(fs.existsSync(path.join(f.root,"CustomSkins",other)),false);
});

test("idle native engine picks up Collection changes and an old exit cannot close its replacement",async t=>{
  const f=fixture(t);
  const { EventEmitter }=require("node:events");
  const vm=require("node:vm");
  const ipc=new EventEmitter();
  const handlers=new Map();
  ipc.handle=(channel,fn)=>handlers.set(channel,fn);
  const app=Object.assign(new EventEmitter(),{getPath:()=>f.root,isPackaged:false});
  const win={getNativeWindowHandle:()=>Buffer.alloc(8),isDestroyed:()=>false,webContents:{send(){}}};
  const children=[];
  let connect,env={AIMVAL_SKIN_LIST:"old"};
  const deps={
    electron:{app},fs, path,
    net:{createServer(cb){
      connect=cb;
      return Object.assign(new EventEmitter(),{listen(name,fn){fn()},close(){}});
    }},
    child_process:{spawn(exe,args,options){
      const child=Object.assign(new EventEmitter(),{exitCode:null,kill(){this.stopped=true}});
      children.push({child,list:options.env.AIMVAL_SKIN_LIST});
      const socket=Object.assign(new EventEmitter(),{setEncoding(){},write(){}});
      connect(socket);
      socket.emit("data",'{"type":"hello"}\n');
      return child;
    }},
    "./varied-bots.js": require("../app/varied-bots.js"),
    "./custom-skins.js":{current:()=>({env})}
  };
  const module={exports:{}};
  vm.runInNewContext(fs.readFileSync(require.resolve("../app/native-round.js"),"utf8"),{
    module,__dirname:f.root,require:key=>deps[key],setTimeout,clearTimeout,
    process:{platform:"win32",env:{AIM_NATIVE_EXE:process.execPath}}
  });
  const api=module.exports.register({app,ipcMain:ipc,getWindow:()=>win});
  const warm=handlers.get("aim:native:warm");
  const event={sender:win.webContents};
  assert.equal((await warm()).ok,true);
  assert.equal(api.inRound(),false);
  env={AIMVAL_SKIN_LIST:"new"};
  api.skinsChanged();
  assert.equal(children[0].child.stopped,true);
  assert.equal((await handlers.get("aim:native:load")(event,{},{},{})).ok,true);
  assert.deepEqual(children.map(c=>c.list),["old","new"]);
  children[0].child.emit("exit",0);
  assert.equal(api.inRound(),true);
  api.skinsChanged();
  assert.ok(!children[1].child.stopped);
  ipc.emit("aim:native:cmd",event,"quit-round");
  api.skinsChanged();
  assert.equal(children[1].child.stopped,true);
});
