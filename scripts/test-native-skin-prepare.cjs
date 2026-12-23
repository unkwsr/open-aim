const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const { EventEmitter } = require('node:events');
const { pathToFileURL } = require('node:url');
const source = fs.readFileSync(path.join(__dirname, '../app/native-round.js'), 'utf8');

function fakeNative() {
  const ipc = new EventEmitter(), handlers = new Map(), sent = [], timers = new Map();
  ipc.handle = (channel, fn) => handlers.set(channel, fn);
  const win = { getNativeWindowHandle: () => Buffer.alloc(8), isDestroyed: () => false, show() {}, focus() {},
    webContents: { send() {} } };
  const app = Object.assign(new EventEmitter(), { getPath: () => '', isPackaged: false });
  let connect, socket, child, nextTimer = 0;
  const createServer = cb => { connect = cb; return Object.assign(new EventEmitter(), { listen(name, fn) { fn(); }, close() {} }); };
  const spawn = () => {
    child = Object.assign(new EventEmitter(), { exitCode: null, kill() {} });
    socket = Object.assign(new EventEmitter(), { setEncoding() {}, write(data) { sent.push(JSON.parse(data)); } });
    connect(socket); socket.emit('data', '{"type":"hello"}\n'); return child;
  };
  const deps = { electron: { app }, fs: { existsSync: () => true, appendFileSync() {}, writeFileSync() {} }, path,
    net: { createServer }, child_process: { spawn }, './custom-skins.js': { current: () => ({ env: {} }) } };
  const module = { exports: {} };
  vm.runInNewContext(source, { module, __dirname: '', require: key => deps[key],
    setTimeout: (fn, delay) => {const id=++nextTimer; timers.set(id,{fn,delay}); return id;}, clearTimeout: id => timers.delete(id),
    process: { platform: 'win32', pid: 123, env: {} } });
  module.exports.register({ app, ipcMain: ipc, getWindow: () => win, appId: 'test', itemFor: () => null });
  const event = { sender: win.webContents };
  const receive = m => socket.emit('data', JSON.stringify(m)+'\n');
  return { receive, sent, load: () => handlers.get('aim:native:load')(event, { rules:{} }, {}, {}),
    prepare: (weapon, storage, trusted=true) => handlers.get('aim:native:prepare-skin')(trusted ? event : {}, weapon, storage),
    resume: () => ipc.emit('aim:native:cmd',event,'resume',{}), disconnect: () => socket.emit('close'),
    stop: () => child.emit('exit',0), timeout: () => { const timer=[...timers.values()].find(t=>t.delay===30000); assert.ok(timer); timer.fn(); } };
}

test('Native skin prepare ACK, supersession, validation, timeout and disconnect', async () => {
  const h=fakeNative(), storage={'es-vandal-skin':'prelude-vandal','es-prelude-chroma':'blue'};
  assert.equal((await h.load()).ok,true);
  assert.equal(await h.prepare('vandal',storage),false); // not paused
  h.receive({type:'paused',reason:'focus'});
  assert.equal(await h.prepare('vandal',storage,false),false);
  assert.equal(await h.prepare('vandal',{...storage,'private':'value'}),false);
  assert.equal(await h.prepare('vandal',{'es-vandal-skin':'../../bad'}),false);
  const a=h.prepare('vandal',storage), ca=h.sent.at(-1);
  assert.equal(ca.type,'prepare-skin');assert.ok(Number.isSafeInteger(ca.request)&&ca.request>0);
  assert.deepEqual(ca.storage,storage);assert.equal(ca.weapon,'vandal');
  const b=h.prepare('classic',{'es-classic-skin':'prime-classic'}), cb=h.sent.at(-1);
  assert.equal(await a,false);assert.ok(cb.request>ca.request);
  h.receive({type:'skin-ready',request:ca.request,ok:true});
  let completed=false;b.then(()=>completed=true);await Promise.resolve();assert.equal(completed,false);
  h.receive({type:'skin-ready',request:cb.request,ok:true});assert.equal(await b,true);
  const c=h.prepare('classic',{'es-classic-skin':'default'});h.receive({type:'skin-ready',request:h.sent.at(-1).request,ok:false});assert.equal(await c,false);
  const refused=h.prepare('classic',{'es-classic-skin':'default'});h.receive({type:'error',for:'prepare-skin',msg:'unsupported'});assert.equal(await refused,false);
  const timeout=h.prepare('vandal',storage);h.timeout();assert.equal(await timeout,false);
  const resume=h.prepare('vandal',storage);h.resume();assert.equal(await resume,false);
  h.receive({type:'paused',reason:'focus'}); const stopped=h.prepare('vandal',storage), previous=h.sent.at(-1).request;h.stop();assert.equal(await stopped,false);
  assert.equal((await h.load()).ok,true);h.receive({type:'paused',reason:'focus'});
  const d=h.prepare('vandal',storage);assert.ok(h.sent.at(-1).request>previous);h.disconnect();assert.equal(await d,false);
});

test('Native page bridge prepares exact selection and uses current paused weapon', async t => {
  const {createNativeGame}=await import(pathToFileURL(path.join(__dirname,'../app/site/local/native-game-bridge.mjs')));
  let notify;const sent=[],storage=new Map();
  globalThis.localStorage={get length(){return storage.size},key:i=>[...storage.keys()][i],getItem:k=>storage.get(k)??null,setItem:(k,v)=>storage.set(k,String(v))};
  globalThis.document={documentElement:{dataset:{}},createElement:()=>({style:{},remove(){},removeAttribute(){}})};
  const api={onEvent(f){notify=f;return ()=>{}},async load(d,b,s){queueMicrotask(()=>notify({type:'ready'}));return {ok:true}},start(){},resume(s){sent.push(['resume',s])},quit(){},async prepareSkin(w,s){sent.push(['prepare',w,s]);return true}};
  globalThis.window={__aimDesktop:{native:api}};
  const {engine,dispose}=createNativeGame({appendChild(){}},{},{},{},()=>{throw Error('unexpected web route')});
  t.after(dispose);engine.loadScene({rules:{weapon:'vandal'}});await engine.prepareScenario();await engine.start();
  notify({type:'loadout',primary:'bulldog',secondary:'classic',active:0});
  notify({type:'paused',reason:'escape',skinWeapon:'melee'});assert.equal(await engine.skinWeapon(),'melee');
  localStorage.setItem('es-vandal-skin','prelude-vandal');localStorage.setItem('es-prelude-chroma','green');localStorage.setItem('private','do not send');
  assert.equal(await engine.refreshSkin('vandal'),true);assert.deepEqual(sent.at(-1),['prepare','vandal',{'es-vandal-skin':'prelude-vandal','es-prelude-chroma':'green'}]);
  await engine.start();assert.equal(sent.at(-1)[1]['es-vandal-skin'],'prelude-vandal');
  notify({type:'paused',reason:'escape',skinWeapon:null});assert.equal(await engine.skinWeapon(),null);
  await engine.start();notify({type:'paused',reason:'escape'});assert.equal(await engine.skinWeapon(),'vandal');
  const olderHost=sent.length;assert.equal(await engine.refreshSkin('vandal'),true);assert.equal(sent.length,olderHost);
  await engine.start();notify({type:'paused',reason:'escape',skinWeapon:'melee'});
  delete api.prepareSkin;assert.equal(await engine.refreshSkin('vandal'),true);
});
