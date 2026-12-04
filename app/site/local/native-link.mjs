// native-render-v1 (26 Nov 2026, native-renderer-plan.md phase 2). Worker side of "Godot draws the round".
// Only active when globalThis.__aimNativeRenderOn (set by the Native launcher, see worker-test-main.cjs).
// Input is untouched: the page keeps pointer lock and the mouse ring, the sim computes hits as before. While a round
// runs and Godot is connected, three.js draws are skipped and each sim frame is sent to Godot instead.
// Map batches are not sent (Godot loads the exported map, previews/native-godot/export/<map>).
//
// native-render-v3 (26 Nov 2026): bots + gun, binary frames. Measured with v2 (JSON frames): Godot spent ~480 us per
// drawn frame parsing ~13 KB JSON frames, more than its whole GPU frame. Now:
//   per frame, binary (Int32/Float32 words): 'NFR1', frame, flags(1 = gun pass), cam m16 fov near far,
//     gun cam m16 fov near far, object count, then per object: id, matrices k, k * m16
//     (static: matrixWorld; skinned: pre = matrixWorld * bindMatrixInverse; instanced: matrixWorld + k-1 instances)
//   bones, binary, <= 250/s and at once for a new skeleton: 'NFB1', count, then per skeleton: id, bones n, n * m16
//     (three.js skeleton.boneMatrices; world = pre * sum(w * bone) * post * v, like three.js skinning)
//   JSON only when something appears or changes: {t:'obj', id, k:'static'|'inst'|'skin', p, g, ...}, {t:'defs'},
//     {t:'geo'} + binary, {t:'mat'}, {t:'tex'} + binary, {t:'phase'} every 100 ms, {t:'log'}, {t:'describe'} on request.
//   p: 0 = world pass, 1 = gun pass (own scene + camera in the game, drawn over the world after a depth clear).
import { translate } from './native-shader.mjs';
const PORT = globalThis.__aimNativePort || 8146;
// native-render-v6: passes drawn in Godot with the game's own shaders (translated, native-shader.mjs); others keep the
// simple Godot shaders. 0 = world pass (bots, their rifles, targets; the map stays Godot's own), 1 = gun pass.
const TRANSLATE = new Set([0, 1]);
// native-render-v7: effects passes in Godot too. The game draws effects into render targets (muzzle flash, tracers:
// clear, [gun mask], particle scenes) and blends each onto the screen with a full-screen quad (tone / light pass).
// Each such use of a target becomes a Godot "layer" (pass 2 + k: own SubViewport, HDR, transparent) and its quad a
// canvas_item shader over the view. Perspective draws straight onto the screen with the world / gun camera go into
// Godot's world / gun view. Anything the translator can't do is drawn by three.js as before (replayed).
const FX_GODOT = () => globalThis.__aimNativeFxOff !== true;   // launcher env AIM_NATIVE_FX=0: effects stay in three.js (v6); read late (globals arrive after imports)
const MAX_LAYERS = 6;      // passes 2..7
const FX_GEO_MS = 4;       // dynamic (particle) geometry at most 250/s per geometry
const REFRESH_MS = 16;   // zero-size refresh draw (three fills material uniforms / compiles programs only when drawing)
const BONE_MS = 4;          // bone matrices at most 250/s; the camera and object matrices go every frame
const MAX_TEX = 2048;
const MAGIC_FRAME = 0x3152464e, MAGIC_BONES = 0x3142464e;   // 'NFR1', 'NFB1' little-endian

// native-render-v4 (26 Nov 2026): the page (HUD, crosshair, hit markers, menus) stays on top of Godot in a transparent
// window. notify(state) tells the page what to show: 'godot' = canvas transparent + its backgrounds see-through,
// 'hidden' = canvas hidden (pause menu over the normal background), 'normal' = the worker draws the canvas again.
// In 'godot' the canvas stays visible: it is transparent except for the game's own effects passes (see wrap()).
// native-render-v5 (late camera): frame header words 41-43 = mouse events the game had read when it built this frame's
// camera (the shared mouse ring's read count), radians per count (sim lookSensitivity * 0.07 deg), invert Y. The page
// sends every mouse event to Godot too (threaded-game-bridge.mjs), and Godot adds the newer ones right before drawing.
export function createNativeLink({ phase, scheduler, notify, highlight, mouseRead }) {
  let pageState = 'normal';
  const tell = (s) => { if (s === pageState) return; pageState = s; try { notify?.(s); } catch {} };
  let ws = null, open = false, frame = 0, pending = null, vmPending = null, lastSend = 0, lastBones = 0, mapId = null, prevPaced = null, active = false, scratch = null;
  let sentGeo = new Set(), sentMat = new Set(), sentTex = new Set(), objSig = new WeakMap(), skelIds = new WeakMap(), skelSent = new WeakSet(), skelNext = 1, wantDescribe = false;
  const wrapped = new WeakSet(), texQueue = []; let texBusy = false;
  let fxCensus = false; const fxSeen = new Set();
  let traceCall = () => {}, fxTrace = [], fxTraceSent = 0;
  const connect = () => {
    try { ws = new WebSocket('ws://127.0.0.1:' + PORT); } catch { setTimeout(connect, 1000); return; }
    ws.binaryType = 'arraybuffer';
    ws.onopen = () => {
      open = true; hlSent = ''; lmIds.clear(); compIds.clear(); dynVer.clear(); progSent.clear(); matState.clear(); for (const k in lightsSent) delete lightsSent[k]; sentGeo = new Set(); sentMat = new Set(); sentTex = new Set(); objSig = new WeakMap(); skelIds = new WeakMap(); skelSent = new WeakSet(); skelNext = 1; texQueue.length = 0;
      post({ t: 'hello', map: mapId });
    };
    ws.onmessage = (e) => { try { if (JSON.parse(e.data).t === 'describe') { wantDescribe = true; fxCensus = true; } } catch {} };
    ws.onclose = () => { open = false; ws = null; setTimeout(connect, 1000); };
    ws.onerror = () => {};
  };
  connect();
  const post = (o) => { if (open && ws?.readyState === 1) ws.send(JSON.stringify(o)); };
  const postBin = (b) => { if (open && ws?.readyState === 1) ws.send(b); };
  const isActive = () => open && phase() === 'running';
  // unlimited sim loop while Godot draws; give the previous pacing back afterwards
  const setActive = (on) => {
    if (on === active) return; active = on;
    tell(on ? 'godot' : 'hidden');
    const s = scheduler(); if (!s?.setPaced) return;
    if (on) { prevPaced = s.paced !== false; s.setPaced(false); } else if (prevPaced !== null) { s.setPaced(prevPaced); prevPaced = null; }
  };
  const comp = (a, i, j) => a.getComponent ? a.getComponent(i, j) : (j === 0 ? a.getX(i) : j === 1 ? a.getY(i) : j === 2 ? a.getZ(i) : a.getW(i));
  const floats = (a) => { const n = a.count, k = a.itemSize, out = new Array(n * k); for (let i = 0; i < n; i++) for (let j = 0; j < k; j++) out[i * k + j] = +comp(a, i, j).toFixed(5); return out; };
  const geoDef = (g) => ({ g: g.uuid, pos: floats(g.attributes.position), nrm: g.attributes.normal ? floats(g.attributes.normal) : null, uv: g.attributes.uv ? floats(g.attributes.uv) : null, idx: g.index ? Array.from(g.index.array) : null });
  const arr16 = (e) => Array.from(e, v => +v.toFixed(6));

  // skinned geometry: one binary message (Float32 pos3 nrm3 uv2 skinIndex4 skinWeight4 per vertex, then Uint32 indices)
  // non-standard attributes go to Godot's CUSTOM2 / CUSTOM3 in this order (the shader translator uses the same list)
  const STD_ATTRS = new Set(['position', 'normal', 'uv', 'uv1', 'color', 'skinIndex', 'skinWeight', 'tangent']);
  const customAll = (g) => Object.keys(g.attributes).filter(n => !STD_ATTRS.has(n) && !g.attributes[n].isInterleavedBufferAttribute).sort();
  const customAttrsOf = (g) => customAll(g).slice(0, 2);
  // v9: up to 2 extra attributes ride in CUSTOM2/3; more (the headshot effect has 8) all go into a float texture that
  // the translated shader reads by VERTEX_ID (native-shader.mjs attrTex)
  const attrSpec = (g) => { const a = customAll(g); return a.length > 2 ? { tex: a } : a; };
  // skinned geometry v2: binary Float32 blocks in 'layout' order ([name, components]), then Uint32 indices
  function sendSkinGeo(g) {
    const A = g.attributes, vc = A.position.count;
    const layout = [['pos', 3, A.position], ['nrm', 3, A.normal], ['uv', 2, A.uv]];
    if (A.uv1) layout.push(['uv1', 2, A.uv1]);
    if (A.color) layout.push(['col', 4, A.color]);
    layout.push(['si', 4, A.skinIndex], ['sw', 4, A.skinWeight]);
    const custom = customAttrsOf(g);
    custom.forEach((n, k) => layout.push(['c' + (2 + k), 4, A[n]]));
    const words = layout.reduce((n, l) => n + l[1] * vc, 0), f = new Float32Array(words);
    let base = 0;
    for (const [name, k, a] of layout) {
      if (a) { const n = Math.min(k, a.itemSize); for (let i = 0; i < vc; i++) for (let j = 0; j < n; j++) f[base + i * k + j] = comp(a, i, j); if (name === 'col' && a.itemSize === 3) for (let i = 0; i < vc; i++) f[base + i * 4 + 3] = 1; }
      base += k * vc;
    }
    const idx = g.index ? Uint32Array.from(g.index.array) : Uint32Array.from({ length: vc }, (_, i) => i);
    const groups = (g.groups?.length ? g.groups : [{ start: 0, count: idx.length, materialIndex: 0 }]).map(x => [x.start, Math.min(x.count, idx.length - x.start), x.materialIndex ?? 0]);
    const bin = new Uint8Array(f.byteLength + idx.byteLength); bin.set(new Uint8Array(f.buffer), 0); bin.set(new Uint8Array(idx.buffer), f.byteLength);
    post({ t: 'geo', g: g.uuid, vc, ic: idx.length, groups, layout: layout.map(l => [l[0], l[1]]), custom, bin: bin.byteLength }); postBin(bin.buffer);
  }

  // v7: plain (non-skinned) geometry in binary, e.g. particle batches rewritten every frame: only the drawn range of a
  // non-indexed geometry goes; sent again when an attribute's version or the draw range changes (<= 250/s)
  const dynVer = new Map(), dynAt = new Map();
  function sendMeshGeo(g) {
    const A = g.attributes, idx0 = g.index, dr = g.drawRange, vcAll = A.position.count;
    const start = idx0 ? 0 : Math.max(0, dr.start), end = idx0 ? vcAll : Math.min(vcAll, dr.start + dr.count), vc = Math.max(0, end - start);
    let ver = dr.start + ':' + dr.count + ':' + (idx0?.version ?? -1);
    for (const n in A) ver += ':' + A[n].version;
    if (dynVer.get(g.uuid) === ver) return;
    const now = performance.now(); if (dynVer.has(g.uuid) && now - (dynAt.get(g.uuid) ?? 0) < FX_GEO_MS) return;
    dynVer.set(g.uuid, ver); dynAt.set(g.uuid, now);
    const layout = [['pos', 3, A.position]];
    if (A.normal) layout.push(['nrm', 3, A.normal]);
    if (A.uv) layout.push(['uv', 2, A.uv]);
    if (A.uv1) layout.push(['uv1', 2, A.uv1]);
    if (A.color) layout.push(['col', 4, A.color]);
    const all = customAll(g), K = all.length > 2 ? all.length : 0;
    if (!K) customAttrsOf(g).forEach((n, k) => layout.push(['c' + (2 + k), 4, A[n]]));
    const words = layout.reduce((n, l) => n + l[1] * vc, 0) + K * 4 * vc, f = new Float32Array(words);
    let base = 0;
    for (const [name, k, a] of layout) {
      const n = Math.min(k, a.itemSize);
      if (!a.isInterleavedBufferAttribute && a.itemSize === k) f.set(a.array.subarray(start * k, end * k), base);
      else for (let i = 0; i < vc; i++) for (let j = 0; j < n; j++) f[base + i * k + j] = comp(a, start + i, j);
      if (name === 'col' && a.itemSize === 3) for (let i = 0; i < vc; i++) f[base + i * 4 + 3] = 1;
      base += k * vc;
    }
    if (K) {   // 'atex': per vertex, per attribute one RGBA float texel (vertex-major)
      all.forEach((n, k) => { const a = A[n], m = Math.min(4, a.itemSize); for (let i = 0; i < vc; i++) for (let j = 0; j < m; j++) f[base + (i * K + k) * 4 + j] = comp(a, start + i, j); });
      layout.push(['atex', 4 * K]);
    }
    const idx = idx0 ? Uint32Array.from(idx0.array.subarray(Math.max(0, dr.start), Math.min(idx0.count, dr.start + dr.count))) : Uint32Array.from({ length: vc - vc % 3 }, (_, i) => i);
    for (let i = 0; i + 2 < idx.length; i += 3) { const t = idx[i + 1]; idx[i + 1] = idx[i + 2]; idx[i + 2] = t; }   // Godot winding (clockwise)
    const bin = new Uint8Array(f.byteLength + idx.byteLength); bin.set(new Uint8Array(f.buffer), 0); bin.set(new Uint8Array(idx.buffer), f.byteLength);
    post({ t: 'geo', k: 'mesh', cw: 1, g: g.uuid, vc, ic: idx.length, layout: layout.map(l => [l[0], l[1]]), custom: customAttrsOf(g), atex: K, bin: bin.byteLength }); postBin(bin.buffer);
  }

  // ---------------------------------------------------------------- v6: the game's own shaders, translated
  let rendererRef = null, drawOriginal = null, lastRefresh = -1e9;
  const progSent = new Set(), matState = new Map(), lightsSent = {}, fxRtTex = new WeakSet();
  const hash = (str) => { let h = 2166136261; for (let i = 0; i < str.length; i++) { h ^= str.charCodeAt(i); h = Math.imul(h, 16777619); } return (h >>> 0).toString(36); };
  // three.js fills a material's uniforms (and compiles its program) only while drawing it: draw the pass with a zero
  // scissor (nothing reaches the screen), shadows off, the map hidden
  function refreshDraw(scene, camera) {
    const r = rendererRef; if (!r || !drawOriginal) return;
    // v9: shadows stay enabled (turning them off made three compile a second, shadowless program for every material:
    // measured 122 ms at round start); only the shadow-map pass is skipped (autoUpdate / needsUpdate off)
    const ac = r.autoClear, sc = r.getScissorTest(), au = r.shadowMap.autoUpdate, nu = r.shadowMap.needsUpdate, hidden = [];
    for (const c of scene.children) if (typeof c.name === 'string' && c.name.startsWith('map:') && c.visible) { c.visible = false; hidden.push(c); }
    r.autoClear = false; r.setRenderTarget(null); r.setScissorTest(true); r.setScissor(0, 0, 0, 0); r.shadowMap.autoUpdate = false; r.shadowMap.needsUpdate = false;
    try { drawOriginal(scene, camera); } catch (e) { post({ t: 'log', msg: 'refresh draw: ' + e.message }); }
    finally { for (const c of hidden) c.visible = true; r.autoClear = ac; r.setScissorTest(sc); r.shadowMap.autoUpdate = au; r.shadowMap.needsUpdate = nu; }
  }
  const BLEND = { 1: 'mix', 2: 'add', 3: 'sub', 4: 'mul' };
  function materialShader(m, o, pass) {
    const r = rendererRef, props = r?.properties.get(m), prog = props?.currentProgram;
    if (!prog) return null;
    const U = props.uniforms || {}, srgb = [];
    for (const [n, u] of Object.entries(U)) if (u?.value?.isTexture && u.value.colorSpace === 'srgb') srgb.push(n);
    // three flips the front face when det(matrixWorld) < 0; Godot does the same with its node's transform, which for a
    // skinned mesh is the bind matrix (live.gd: pre * post), not matrixWorld. Bots ('attached' skinning under a
    // (0.01, -0.01, 0.01) group) have det(matrixWorld) < 0 and det(bindMatrix) > 0: measured all-yellow (inside faces).
    const flip = (o.matrixWorld.determinant() < 0) !== (o.isSkinnedMesh ? o.bindMatrix.determinant() < 0 : o.matrixWorld.determinant() < 0);
    const cull = m.side === 2 ? 'disabled' : (m.side === 1) !== flip ? 'front' : 'back';
    let blend = m.transparent || m.blending !== 1 ? BLEND[m.blending] ?? null : null;
    if (m.blending === 5) blend = m.blendSrc === 201 && m.blendDst === 205 ? 'premul_alpha' : m.blendSrc === 201 && m.blendDst === 201 ? 'add' : 'mix';
    if (m.blending === 0) blend = null;
    const custom = o.isSkinnedMesh ? customAttrsOf(o.geometry) : pass >= 2 || customAll(o.geometry).length ? attrSpec(o.geometry) : [];   // static geometry ('defs') carries pos / nrm / uv only
    const key = hash(prog.cacheKey + '|' + cull + '|' + flip + '|' + blend + '|' + m.depthWrite + m.depthTest + m.colorWrite + '|' + srgb.sort().join() + '|' + JSON.stringify(custom) + '|' + pass);
    if (!progSent.has(key)) {
      progSent.add(key);
      const gl = r.getContext(), at = performance.now();
      try {
        const t = timed('translate', () => cachedTranslate({ vs: gl.getShaderSource(prog.vertexShader), fs: gl.getShaderSource(prog.fragmentShader), pass, cull, blend, depthWrite: m.depthWrite, depthTest: m.depthTest, srgb: new Set(srgb), alpha: !!blend, customAttrs: custom, flipFacing: flip, colorWrite: m.colorWrite !== false }));
        post({ t: 'prog', key, code: t.code, name: m.name || m.type, problems: t.problems, ms: +(performance.now() - at).toFixed(1), src: fxCensus ? { vs: gl.getShaderSource(prog.vertexShader), fs: gl.getShaderSource(prog.fragmentShader), opt: { pass, cull, blend, depthWrite: m.depthWrite, depthTest: m.depthTest, srgb, alpha: !!blend, customAttrs: custom, flipFacing: flip, colorWrite: m.colorWrite !== false } } : undefined });
        if (t.problems.length) progBad.add(key);
      } catch (e) { progBad.add(key); post({ t: 'log', msg: 'translate ' + (m.name || m.type) + ': ' + e.message }); return null; }
    }
    return key;
  }
  const progBad = new Set();   // keys the translator had problems with (Godot keeps the simple shader / three draws it)
  // v9: translations survive restarts (IndexedDB in the worker): a program's GLSL + options -> translated code. Measured
  // 4-14 ms per program (114 ms at a round start, 18 ms for the first melee switch) blocking the sim.
  // (entries carry a hash of native-shader.mjs's own text: a changed translator never reuses old output)
  const tcache = new Map(); let tdb = null, tver = null;
  fetch(new URL('./native-shader.mjs', import.meta.url)).then(r => r.text()).then((text) => {
    tver = hash(text) + text.length;
    const rq = indexedDB.open('aim-native-shaders', 1);
    rq.onupgradeneeded = () => rq.result.createObjectStore('t');
    rq.onsuccess = () => { tdb = rq.result; const all = tdb.transaction('t').objectStore('t').openCursor(); all.onsuccess = () => { const c = all.result; if (!c) return; if (c.value?.v === tver) tcache.set(c.key, c.value.t); c.continue(); }; };
  }).catch(() => {});
  function cachedTranslate(args) {
    if (!tver) return translate(args);
    const id = hash(args.vs) + hash(args.fs) + hash(JSON.stringify({ ...args, vs: 0, fs: 0, srgb: [...(args.srgb ?? [])].sort() }));
    let t = tcache.get(id);
    if (!t) { t = translate(args); tcache.set(id, t); try { tdb?.transaction('t', 'readwrite').objectStore('t').put({ v: tver, t }, id); } catch {} }
    return t;
  }
  // v7: a composite quad's material -> canvas_item shader
  function compShader(m) {
    const r = rendererRef, prog = r?.properties.get(m)?.currentProgram;
    if (!prog) return null;
    const custom = m.blending === 5 && !(m.blendSrc === 201 && m.blendDst === 205);
    const blend = m.blending === 0 ? null : m.blending === 5 ? (custom ? null : 'premul_alpha') : BLEND[m.blending] ?? 'mix';
    const key = hash('canvas|' + prog.cacheKey + '|' + m.blending + '|' + m.blendSrc + '|' + m.blendDst);
    if (!progSent.has(key)) {
      progSent.add(key);
      const gl = r.getContext();
      try {
        const t = cachedTranslate({ vs: gl.getShaderSource(prog.vertexShader), fs: gl.getShaderSource(prog.fragmentShader), mode: 'canvas', blend, blendFactors: custom ? [m.blendSrc, m.blendDst] : null });
        post({ t: 'prog', key, code: t.code, name: 'composite ' + (m.name || m.type), problems: t.problems, ms: 0, src: fxCensus ? { vs: gl.getShaderSource(prog.vertexShader), fs: gl.getShaderSource(prog.fragmentShader), opt: { mode: 'canvas', blend, blendFactors: custom ? [m.blendSrc, m.blendDst] : null } } : undefined });
        if (t.problems.length) progBad.add(key);
      } catch (e) { progBad.add(key); post({ t: 'log', msg: 'translate composite: ' + e.message }); return null; }
    }
    return progBad.has(key) ? null : key;
  }
  const SKIP_U = new Set(['directionalLights', 'directionalLightShadows', 'hemisphereLights', 'pointLights', 'pointLightShadows', 'spotLights', 'spotLightShadows', 'rectAreaLights', 'ambientLightColor', 'lightProbe',
    'boneTexture', 'bindMatrix', 'bindMatrixInverse', 'modelMatrix', 'modelViewMatrix', 'projectionMatrix', 'viewMatrix', 'normalMatrix', 'cameraPosition', 'isOrthographic',
    'directionalShadowMap', 'directionalShadowMatrix', 'spotShadowMap', 'spotLightMatrix', 'spotLightMap', 'pointShadowMap', 'pointShadowMatrix', 'ltc_1', 'ltc_2', 'logDepthBufFC']);
  function ser(v) {
    if (v === null || v === undefined) return null;
    if (typeof v === 'number' || typeof v === 'boolean') return v;
    if (v.isTexture && fxRtTex.has(v)) return { rtex: 1 };   // v7: an effects layer's target: Godot binds its own view
    if (v.isTexture) { if (!sentTex.has(v.uuid)) { sentTex.add(v.uuid); texQueue.push(v); pumpTex(); } return { tex: v.uuid }; }
    if (v.isColor) return { v3: [v.r, v.g, v.b] };
    if (v.isVector2) return { v2: [v.x, v.y] };
    if (v.isVector3) return { v3: [v.x, v.y, v.z] };
    if (v.isVector4 || v.isQuaternion) return { v4: [v.x, v.y, v.z, v.w] };
    if (v.isMatrix3) return { m3: Array.from(v.elements) };
    if (v.isMatrix4) return { m4: Array.from(v.elements) };
    if (Array.isArray(v) || ArrayBuffer.isView(v)) return { arr: Array.from(v, x => typeof x === 'number' ? x : ser(x)) };
    return undefined;
  }
  function sendUniforms(m) {
    const U = rendererRef?.properties.get(m)?.uniforms; if (!U) return;
    let st = matState.get(m.uuid); if (!st) { st = new Map(); matState.set(m.uuid, st); }
    const out = {}; let any = false;
    for (const n in U) {
      if (SKIP_U.has(n)) continue;
      const s = ser(U[n]?.value); if (s === undefined) continue;
      const j = s !== null && typeof s === 'object' ? JSON.stringify(s) : s;
      if (st.get(n) === j) continue;
      st.set(n, j); out[n] = s; any = true;
    }
    // set by three straight on the program (not in the material's uniforms)
    const ex = rendererRef.toneMappingExposure;
    if (st.get('toneMappingExposure') !== ex) { st.set('toneMappingExposure', ex); out.toneMappingExposure = ex; any = true; }
    if (any) post({ t: 'mu', k: m.uuid, v: out });
  }
  // lights of a pass in WORLD space, the values three.js' WebGLLights would give (the Godot shader makes view space)
  function sendLights(pass, scene) {
    const L = { t: 'lights', p: pass, ambient: [0, 0, 0], dir: [], hemi: [], point: [], spot: [], probe: null }, e = (m) => [m.elements[12], m.elements[13], m.elements[14]];
    const norm = (a) => { const l = Math.hypot(a[0], a[1], a[2]) || 1; return a.map(x => x / l); };
    scene.traverseVisible((l) => {
      if (!l.isLight) return;
      const c = [l.color.r * l.intensity, l.color.g * l.intensity, l.color.b * l.intensity];
      if (l.isAmbientLight) { L.ambient[0] += c[0]; L.ambient[1] += c[1]; L.ambient[2] += c[2]; }
      else if (l.isDirectionalLight) { const p = e(l.matrixWorld), t = e(l.target.matrixWorld); L.dir.push([...norm([p[0] - t[0], p[1] - t[1], p[2] - t[2]]), ...c]); }
      else if (l.isHemisphereLight) { const g = l.groundColor; L.hemi.push([...norm(e(l.matrixWorld)), ...c, g.r * l.intensity, g.g * l.intensity, g.b * l.intensity]); }
      else if (l.isPointLight) L.point.push([...e(l.matrixWorld), ...c, l.distance, l.decay]);
      else if (l.isSpotLight) { const p = e(l.matrixWorld), t = e(l.target.matrixWorld); L.spot.push([...p, ...norm([p[0] - t[0], p[1] - t[1], p[2] - t[2]]), ...c, l.distance, l.decay, Math.cos(l.angle), Math.cos(l.angle * (1 - l.penumbra))]); }
      else if (l.isLightProbe) L.probe = l.sh.coefficients.flatMap(v => [v.x * l.intensity, v.y * l.intensity, v.z * l.intensity]);
    });
    const j = JSON.stringify(L); if (lightsSent[pass] === j) return; lightsSent[pass] = j; post(L);
  }
  // GPU-only textures (render targets: the PMREM environment map): read back once as float RGBA
  function readGpuTexture(t) {
    const r = rendererRef, gl = r?.getContext(), tex = r?.properties.get(t)?.__webglTexture, w = t.image?.width, h = t.image?.height;
    if (!tex || !w || !h) return null;
    const fb = gl.createFramebuffer(); gl.bindFramebuffer(gl.FRAMEBUFFER, fb);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);
    let data = null;
    if (gl.checkFramebufferStatus(gl.FRAMEBUFFER) === gl.FRAMEBUFFER_COMPLETE) { data = new Float32Array(w * h * 4); gl.readPixels(0, 0, w, h, gl.RGBA, gl.FLOAT, data); }
    gl.bindFramebuffer(gl.FRAMEBUFFER, null); gl.deleteFramebuffer(fb);
    r.setRenderTarget(null);
    return data ? { fmt: 'rgbaf', w, h, data } : null;
  }
  // materials (sent once) and their colour textures (read later, one at a time, so a round start doesn't stall)
  const TEX_FMT = { 36492: 'bc7', 33776: 'dxt1', 33777: 'dxt1', 33779: 'dxt5' };
  function matKey(m) {
    if (!m) return null;
    if (!sentMat.has(m.uuid)) {
      sentMat.add(m.uuid);
      const t = m.map ?? null, c = m.color ?? { r: 1, g: 1, b: 1 };
      if (t && !sentTex.has(t.uuid)) { sentTex.add(t.uuid); texQueue.push(t); pumpTex(); }
      // hl: the game's enemy highlight rim (BiMsX6Xn XO/K_/X_) is on this material; Godot's bot shader redoes it
      const hl = m.isEnemyHighlightMaterial === true || m.highlight === true ? 1 : 0;
      post({ t: 'mat', k: m.uuid, c: [c.r, c.g, c.b, m.opacity ?? 1], tex: t?.uuid ?? null, fy: t?.flipY ? 1 : 0, at: m.alphaTest ?? 0, tr: m.transparent ? 1 : 0, side: m.side ?? 0, hl });
    }
    return m.uuid;
  }
  function readPixels(t) {
    if (t.isCompressedTexture) {
      const m0 = t.mipmaps?.[0], fmt = TEX_FMT[t.format];
      return m0?.data && fmt ? { fmt, w: m0.width, h: m0.height, data: m0.data } : null;
    }
    const img = t.image;
    if (t.isDataTexture) {
      // any channel count / type: 'raw' + ch (1, 2, 4) + type (u8, f16, f32), e.g. three's DFG LUT (RG half float 16x16)
      const d = img?.data, ch = { 1023: 4, 1030: 2, 1028: 1 }[t.format], ty = { 1009: 'u8', 1016: 'f16', 1015: 'f32' }[t.type];
      if (!d || !ch || !ty || d.length !== img.width * img.height * ch) return null;
      if (ty === 'u8' && ch === 4) return { fmt: 'rgba8', w: img.width, h: img.height, data: d };
      return { fmt: 'raw', ch, ty, w: img.width, h: img.height, data: new Uint8Array(d.buffer, d.byteOffset, d.byteLength) };
    }
    const src = img?.__bitmap ?? img;        // the worker's ImageElement keeps its decoded bitmap
    if (!src || !(src.width > 0) || typeof OffscreenCanvas === 'undefined') return null;
    const s = Math.min(1, MAX_TEX / Math.max(src.width, src.height)), w = Math.max(1, Math.round(src.width * s)), h = Math.max(1, Math.round(src.height * s));
    const x = new OffscreenCanvas(w, h).getContext('2d', { willReadFrequently: true });
    x.drawImage(src, 0, 0, w, h);
    return { fmt: 'rgba8', w, h, data: x.getImageData(0, 0, w, h).data };
  }
  // image files (the worker's ImageElement, e.g. gun skins): send the original file bytes, Godot decodes them on a
  // thread. Measured with v2: reading a 2048x2048 texture as pixels stalled the sim 23-32 ms at round start.
  // (worker-game-dom.mjs keeps ImageElement.__blob in native mode; its blob: URL is usually revoked after loading)
  async function readTex(t) {
    if (t.isRenderTargetTexture || (!t.isCompressedTexture && !t.isDataTexture && !t.image?.__bitmap && !(t.image?.width > 0 && (t.image.close || t.image.data)) && rendererRef?.properties.get(t)?.__webglTexture)) return readGpuTexture(t);
    const blob = t.image?.__blob;
    if (blob && !t.isCompressedTexture && !t.isDataTexture) {
      try { return { fmt: 'file', w: t.image.width, h: t.image.height, data: new Uint8Array(await blob.arrayBuffer()) }; } catch {}
    }
    return readPixels(t);
  }
  let texPause = 30;
  function pumpTex() {
    if (texBusy || !texQueue.length) return; texBusy = true;
    setTimeout(async () => {
      const t = texQueue.shift();
      try {
        const at = performance.now(), r = (t.image || t.mipmaps) ? await readTex(t) : null;
        // v7: the next read waits 30 ms only after a slow one (a big pixel read stalls the sim; file bytes don't)
        texPause = performance.now() - at > 4 ? 30 : 0;
        if (r) { post({ t: 'tex', k: t.uuid, w: r.w, h: r.h, fmt: r.fmt, ch: r.ch, ty: r.ty, fy: t.flipY && !t.isCompressedTexture && r.fmt !== 'rgbaf' ? 1 : 0, bin: r.data.byteLength }); postBin(r.data); texDone.add(t.uuid); }
        else if (!t.image && !t.mipmaps) { sentTex.delete(t.uuid); }   // not loaded yet: try again when seen next
        post({ t: 'log', msg: `texture ${t.uuid.slice(0, 8)} ${t.image?.constructor?.name ?? '-'} ${r ? r.fmt + ' ' + r.w + 'x' + r.h + ' ' + r.data.byteLength + ' B' : 'NOT SENT (fmt ' + t.format + ')'} read ${(performance.now() - at).toFixed(1)} ms` });
      } catch (e) { post({ t: 'log', msg: 'texture error ' + (e?.message ?? e) }); }
      texBusy = false; pumpTex();
    }, texPause);
  }
  const texDone = new Set();   // v7: textures already sent to Godot

  // v7: composite quad materials get a small integer handle for the frame (Godot: one canvas material each)
  const compIds = new Map(); let compNext = 1;
  function compHandle(m, texName) {
    const key = compShader(m), sig = key + '|' + texName;
    let h = compIds.get(m);
    if (!h || h.sig !== sig) { h = { id: h?.id ?? compNext++, sig }; compIds.set(m, h); post({ t: 'comp', h: h.id, k: m.uuid, key, tex: texName }); }
    return h.id;
  }

  // v7: (shader key, material, draw order) of layer meshes -> handle; the table goes to Godot once per entry ('lm')
  const lmIds = new Map(); let lmNext = 1;
  function layerMatHandle(sh, mk, ro) {
    if (!sh || !mk || progBad.has(sh)) return 0;
    const k = sh + '|' + mk + '|' + ro;
    let h = lmIds.get(k);
    if (!h) { h = lmNext++; lmIds.set(k, h); post({ t: 'lm', h, sh, mk, ro }); }
    return h;
  }

  // per-frame binary writer (grows as needed)
  let fb = new ArrayBuffer(64 * 1024), fi = new Int32Array(fb), ff = new Float32Array(fb), fn = 0;
  const need = (words) => { if (fn + words <= fi.length) return; const nb = new ArrayBuffer(Math.max(fb.byteLength * 2, (fn + words) * 4 * 2)); new Int32Array(nb).set(fi.subarray(0, fn)); fb = nb; fi = new Int32Array(fb); ff = new Float32Array(fb); };
  const wInt = (v) => { need(1); fi[fn++] = v; };
  const wMat = (e, o = 0) => { need(16); for (let i = 0; i < 16; i++) ff[fn++] = e[o + i]; };
  const wF = (v) => { need(1); ff[fn++] = v; };
  // object metadata goes once, and again when it changes
  const meta = (o, pass, sig, build) => { let m = objSig.get(o); if (!m) objSig.set(o, m = {}); if (m[pass] === sig) return; m[pass] = sig; post(build()); };
  const oid = (o, pass) => pass >= 2 ? o.id + pass * 67108864 : o.id;   // the same object can be in a layer and the gun view
  const skelId = (sk) => { let id = skelIds.get(sk); if (!id) { id = skelNext++; skelIds.set(sk, id); } return id; };

  const tm = { refresh: 0, skinGeo: 0, meshGeo: 0, translate: 0 };   // v9: ms per frame, logged when a capture is slow
  const timed = (k, f) => { const t = performance.now(); try { return f(); } finally { tm[k] += performance.now() - t; } };
  function capture(scene, camera, vm, layers = [], screen = []) {
    scene.updateMatrixWorld(); camera.updateMatrixWorld();
    const skels = [];
    let newSkel = false, count = 0;
    fn = 0;
    wInt(MAGIC_FRAME); wInt(++frame); wInt(vm ? 1 : 0);
    wMat(camera.matrixWorld.elements); wF(camera.fov); wF(camera.near); wF(camera.far);
    if (vm) { vm.scene.updateMatrixWorld(); vm.camera.updateMatrixWorld(); wMat(vm.camera.matrixWorld.elements); wF(vm.camera.fov); wF(vm.camera.near); wF(vm.camera.far); }
    else { need(19); fi.fill(0, fn, fn + 19); fn += 19; }
    // v6: refresh the translated passes' uniforms (and lights) at most every REFRESH_MS
    const refreshed = performance.now() - lastRefresh >= REFRESH_MS;
    if (refreshed) {
      lastRefresh = performance.now();
      if (vm && TRANSLATE.has(1)) { timed('refresh', () => refreshDraw(vm.scene, vm.camera)); sendLights(1, vm.scene); }
      if (TRANSLATE.has(0)) { timed('refresh', () => refreshDraw(scene, camera)); sendLights(0, scene); }
    }
    const translatedMats = refreshed ? new Set() : null;
    const sens = globalThis.__aimLookSens;
    wInt(mouseRead?.() ?? -1); wF(Number.isFinite(sens) ? sens * 0.07 * Math.PI / 180 : 0); wInt(globalThis.__aimLookInvertY ? 1 : 0);
    const countAt = fn; wInt(0);
    // ctx (v7 layers): ov = the scene's overrideMaterial (gun mask), fold = layer camera * this draw's view (when a draw
    // in the layer used another camera), ro = draw order in the layer (Godot render_priority)
    const visit = (o, pass, ctx = null) => {
      if (!o.visible) return;
      if (pass === 0 && typeof o.name === 'string' && o.name.startsWith('map:')) { mapId = o.name.slice(4); return; }
      const g = o.geometry;
      if (o.isSkinnedMesh && g?.attributes?.position && g.attributes.skinIndex && o.skeleton) {
        if (!sentGeo.has(g.uuid)) { sentGeo.add(g.uuid); timed('skinGeo', () => sendSkinGeo(g)); }
        const sk = o.skeleton, sid = skelId(sk);
        if (!skels.includes(sk)) { skels.push(sk); if (!skelSent.has(sk)) newSkel = true; }
        const ml = (Array.isArray(o.material) ? o.material : [o.material]).map(m => ctx?.ov ?? m), mats = ml.map(matKey);
        const sh = (TRANSLATE.has(pass) || pass >= 2) ? ml.map(m => m ? materialShader(m, o, pass) : null) : null;
        if (sh && translatedMats) for (const m of ml) if (m) translatedMats.add(m);
        meta(o, pass, g.uuid + '|' + sid + '|' + pass + '|' + mats.join(',') + '|' + o.bindMatrix.elements.join(',') + '|' + (sh ? sh.join(',') : ''),
          () => ({ t: 'obj', id: oid(o, pass), k: 'skin', p: pass, g: g.uuid, sk: sid, nb: sk.bones.length, mats, sh, post: arr16(o.bindMatrix.elements), ro: ctx ? ctx.ro * 64 + Math.min(63, o.renderOrder | 0) : 0 }));
        scratch = scratch ?? o.matrixWorld.clone();
        scratch.multiplyMatrices(o.matrixWorld, o.bindMatrixInverse);
        if (ctx?.fold) scratch.premultiply(ctx.fold);
        wInt(oid(o, pass)); wInt(1); wMat(scratch.elements); count++;
      } else if (o.isMesh && g?.attributes?.position && (pass >= 2 || customAll(g).length) && !g.index && g.drawRange.count <= 0) {
        // an empty particle batch: nothing to draw
      } else if (o.isMesh && g?.attributes?.position) {
        const m = ctx?.ov ?? (Array.isArray(o.material) ? o.material[0] : o.material), c = m?.color ?? { r: 1, g: 1, b: 1 };
        if (pass >= 2 || customAll(g).length) sendMeshGeo(g);   // v7: layer meshes (particles) in binary, again whenever they change (v9: also world meshes with extra attributes, e.g. the headshot effect)
        else if (!sentGeo.has(g.uuid)) { sentGeo.add(g.uuid); post({ t: 'defs', defs: [geoDef(g)] }); }   // before the object that uses it
        const sh = (TRANSLATE.has(pass) || pass >= 2) && m ? materialShader(m, o, pass) : null;   // v6: the game's own shader
        if (sh && translatedMats) translatedMats.add(m);
        const mk = m?.map || sh ? matKey(m) : null, inst = !!o.isInstancedMesh;
        const ro = ctx ? ctx.ro * 64 + Math.min(63, o.renderOrder | 0) : 0;
        // v7: a layer's static mesh (three's particle batch pool swaps their materials most frames) carries its
        // material as a handle in the frame (-1 = count word negative, then the handle) instead of new metadata
        const lm = !inst && sh ? layerMatHandle(sh, mk, ro) : 0;   // (any translated static mesh: colour / opacity live in its uniforms)
        if (lm) meta(o, pass, g.uuid + '|' + pass + '|lm', () => ({ t: 'obj', id: oid(o, pass), k: 'static', p: pass, g: g.uuid, c: [1, 1, 1, 1], tr: 1, mk: null, sh: null, ro: 0, lm: 1 }));
        else meta(o, pass, g.uuid + '|' + pass + '|' + inst + '|' + c.r + ',' + c.g + ',' + c.b + ',' + (m?.opacity ?? 1) + '|' + !!m?.transparent + '|' + mk + '|' + sh + '|' + ro,
          () => ({ t: 'obj', id: oid(o, pass), k: inst ? 'inst' : 'static', p: pass, g: g.uuid, c: [c.r, c.g, c.b, m?.opacity ?? 1], tr: m?.transparent ? 1 : 0, mk, sh, ro }));
        let mw = o.matrixWorld;
        if (ctx?.fold) { scratch = scratch ?? o.matrixWorld.clone(); mw = scratch.multiplyMatrices(ctx.fold, o.matrixWorld); }
        if (inst) { wInt(oid(o, pass)); wInt(1 + o.count); wMat(mw.elements); for (let k = 0; k < o.count; k++) wMat(o.instanceMatrix.array, k * 16); }
        else if (lm) { wInt(oid(o, pass)); wInt(-1); wInt(lm); wMat(mw.elements); }
        else { wInt(oid(o, pass)); wInt(1); wMat(mw.elements); }
        count++;
      }
      for (const ch of o.children) visit(ch, pass, ctx);
    };
    visit(scene, 0);
    if (vm) visit(vm.scene, 1);
    // v7: effects drawn straight onto the screen with the world / gun camera (contrails, ...)
    for (const d of screen) { d.scene.updateMatrixWorld(); visit(d.scene, d.pass); }
    // v7: effects layers: each draw into the layer's target, with the first draw's camera as the layer camera
    const layerInfo = [];
    layers.forEach((L) => {
      const pass = 2 + L.slot, lc = L.draws[0].camera;
      lc.updateMatrixWorld();
      L.draws.forEach((d, i) => {
        d.scene.updateMatrixWorld(); d.camera.updateMatrixWorld();
        let fold = null;
        if (d.camera !== lc) {   // fold the other camera's view (and field of view) into the objects' matrices
          fold = lc.matrixWorld.clone();
          const kk = lc.isPerspectiveCamera && d.camera.isPerspectiveCamera ? Math.tan(lc.fov * Math.PI / 360) / Math.tan(d.camera.fov * Math.PI / 360) : 1;
          fold.multiply(fold.clone().makeScale(kk, kk, 1)).multiply(d.camera.matrixWorldInverse);
        }
        visit(d.scene, pass, { ov: d.override, fold, ro: i });
      });
      if (translatedMats) translatedMats.add(L.comp.material);
      layerInfo.push({ pass, kind: lc === camera ? 0 : lc === vm?.camera ? 1 : 2, cam: lc, comp: compHandle(L.comp.material, L.texName), clear: L.clear });
    });
    fi[countAt] = count;
    wInt(layerInfo.length);
    for (const l of layerInfo) { wInt(l.pass); wInt(l.kind); wMat(l.cam.matrixWorld.elements); wF(l.cam.fov ?? 50); wF(l.cam.near); wF(l.cam.far); wInt(l.comp); for (let i = 0; i < 4; i++) wF(l.clear[i]); }
    if (translatedMats) for (const m of translatedMats) sendUniforms(m);
    const frameBuf = fb.slice(0, fn * 4);
    // bone matrices (three.js fills skeleton.boneMatrices in skeleton.update(); the skipped draw would have called it)
    let bones = null;
    const now = performance.now();
    if (skels.length && (newSkel || now - lastBones >= BONE_MS)) {
      lastBones = now;
      let words = 2; for (const sk of skels) words += 2 + sk.bones.length * 16;
      bones = new ArrayBuffer(words * 4); const bi = new Int32Array(bones), bf = new Float32Array(bones);
      bi[0] = MAGIC_BONES; bi[1] = skels.length; let at = 2;
      for (const sk of skels) { sk.update(); skelSent.add(sk); const n = sk.bones.length; bi[at] = skelId(sk); bi[at + 1] = n; bf.set(sk.boneMatrices.subarray(0, n * 16), at + 2); at += 2 + n * 16; }
    }
    return { frameBuf, bones };
  }

  // one-time description of what a running frame draws (debug: Godot asks for it with --verbose-link and saves it)
  let activeSince = 0, lastEnd = 0; const calls = [], describeAt = [2500, 6000];   // two snapshots (the diag fires around 6 s)
  const texInfo = (t) => t ? { src: t.image?._src ?? t.image?.src, repeat: t.repeat ? [t.repeat.x, t.repeat.y] : null, offset: t.offset ? [t.offset.x, t.offset.y] : null, ch: t.channel, type: t.constructor?.name, compressed: !!t.isCompressedTexture, data: !!t.isDataTexture, img: t.image?.constructor?.name, w: t.image?.width, h: t.image?.height, fmt: t.format, mips: t.mipmaps?.length ?? 0, flipY: t.flipY, cs: t.colorSpace } : null;
  const matInfo = (m) => m ? { type: m.type, name: m.name, color: m.color ? [m.color.r, m.color.g, m.color.b] : null, map: texInfo(m.map), emissiveMap: texInfo(m.emissiveMap), normalMap: texInfo(m.normalMap), normalScale: m.normalScale ? [m.normalScale.x, m.normalScale.y] : null,
    metalness: m.metalness, roughness: m.roughness, metalnessMap: texInfo(m.metalnessMap), roughnessMap: texInfo(m.roughnessMap), aoMap: texInfo(m.aoMap), emissive: m.emissive ? [m.emissive.r, m.emissive.g, m.emissive.b] : null, emissiveIntensity: m.emissiveIntensity,
    envMap: texInfo(m.envMap), envMapIntensity: m.envMapIntensity, lightMap: !!m.lightMap, vertexColors: m.vertexColors, flatShading: m.flatShading, sunGain: m.sunGain, highlight: m.highlight, cacheKey: m.customProgramCacheKey?.().slice?.(0, 80),
    transparent: m.transparent, opacity: m.opacity, side: m.side, uniforms: m.uniforms ? Object.keys(m.uniforms).slice(0, 30) : null, onBeforeCompile: m.onBeforeCompile ? m.onBeforeCompile.toString().slice(0, 400) : null } : null;
  const lightInfo = (l) => ({ type: l.type, name: l.name, color: l.color ? [l.color.r, l.color.g, l.color.b] : null, ground: l.groundColor ? [l.groundColor.r, l.groundColor.g, l.groundColor.b] : null, intensity: l.intensity, visible: l.visible,
    pos: l.matrixWorld ? [l.matrixWorld.elements[12], l.matrixWorld.elements[13], l.matrixWorld.elements[14]] : null, target: l.target?.matrixWorld ? [l.target.matrixWorld.elements[12], l.target.matrixWorld.elements[13], l.target.matrixWorld.elements[14]] : null, distance: l.distance, decay: l.decay, angle: l.angle, castShadow: l.castShadow, sh: l.sh ? Array.from(l.sh.coefficients ?? [], v => [v.x, v.y, v.z]) : null });
  function describeCall(c) {
    const meshes = []; let total = 0;
    const walk = (o, f) => { if (typeof o.name === 'string' && o.name.startsWith('map:')) return; f(o); for (const ch of o.children) walk(ch, f); };
    walk(c.scene, (o) => {
      if (!o.isMesh) return; total++;
      let hidden = false; for (let p = o; p; p = p.parent) if (!p.visible) { hidden = true; break; }
      if (meshes.length >= 80) return;
      const g = o.geometry, mats = Array.isArray(o.material) ? o.material : [o.material];
      meshes.push({ name: o.name, parent: o.parent?.name, type: o.type, hidden, verts: g?.attributes?.position?.count, idx: g?.index?.count ?? 0, attrs: Object.keys(g?.attributes ?? {}), groups: g?.groups?.length ?? 0,
        bones: o.skeleton?.bones?.length ?? 0, skel: o.skeleton?.uuid?.slice(0, 8), bindMode: o.bindMode, inst: o.isInstancedMesh ? o.count : undefined, layers: o.layers?.mask, mats: mats.map(matInfo) });
    });
    const lights = []; walk(c.scene, (o) => { if (o.isLight) lights.push(lightInfo(o)); });
    const r = c.renderer;
    return { scene: c.scene.name || c.scene.type, map: c.map, camera: c.camera.type, fov: c.camera.fov, near: c.camera.near, far: c.camera.far, autoClear: c.autoClear, target: c.target, meshesTotal: total, meshes, lights,
      environment: texInfo(c.scene.environment), environmentIntensity: c.scene.environmentIntensity, background: c.scene.background?.isColor ? [c.scene.background.r, c.scene.background.g, c.scene.background.b] : texInfo(c.scene.background), fog: c.scene.fog ? { type: c.scene.fog.type, color: [c.scene.fog.color.r, c.scene.fog.color.g, c.scene.fog.color.b], near: c.scene.fog.near, far: c.scene.fog.far, density: c.scene.fog.density } : null,
      toneMapping: r?.toneMapping, exposure: r?.toneMappingExposure, outputColorSpace: r?.outputColorSpace };
  }
  // transparent canvas (native mode creates it with alpha, worker-test-main.cjs), keeping three.js' state cache in sync
  let canvasDirty = true;
  function clearTransparent(r) {
    r.setRenderTarget(null);
    const b = r.state?.buffers; if (!b) return;
    b.color.setMask(true); b.depth.setMask(true); b.stencil?.setMask?.(0xffffffff);
    b.color.setClear(0, 0, 0, 0); b.depth.setClear?.(1);
    const gl = r.getContext(); gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT | gl.STENCIL_BUFFER_BIT);
  }
  // ---------------------------------------------------------------- v7 effects layers
  const fxOpen = new Map();   // render target -> { rt, draws: [{ scene, camera, override }], clear } (not drawn yet)
  const fxClear = new Map();  // render target -> its last clear colour (linear rgb + alpha); e.g. the light layer clears white
  let fxLayers = [], fxScreen = [];
  const quadOf = (scene) => scene.children.length === 1 && scene.children[0].isMesh && scene.children[0].visible ? scene.children[0] : null;
  function rtInput(m) {   // the composite quad's sampler bound to an open layer's target
    for (const [n, u] of Object.entries(m?.uniforms ?? {})) { const v = u?.value; if (v?.isTexture) for (const rt of fxOpen.keys()) if (rt.texture === v) return { rt, name: n }; }
    return null;
  }
  function drawsOk(scene, override, pass) {   // every visible mesh has a translated program without problems
    let ok = true;
    scene.traverseVisible((o) => {
      if (!ok || !o.isMesh) return;
      for (const m of override ? [override] : Array.isArray(o.material) ? o.material : [o.material]) {
        const k = m ? materialShader(m, o, pass) : null; if (!k || progBad.has(k)) { ok = false; return; }
        const U = rendererRef.properties.get(m)?.uniforms ?? {};
        for (const n in U) { const v = U[n]?.value; if (v?.isTexture && !fxRtTex.has(v) && !texDone.has(v.uuid)) { ser(v); ok = false; } }
      }
    });
    return ok;
  }
  // a layer keeps its slot (pass 2 + slot) per target + composite material, so its Godot objects and shaders stay put
  const fxSlots = new Map();
  function slotOf(rt, q) {
    const k = rt.texture.uuid + '|' + q.material.uuid;
    let s = fxSlots.get(k);
    if (s === undefined) { if (fxSlots.size >= MAX_LAYERS) return -1; s = fxSlots.size; fxSlots.set(k, s); }
    return s;
  }
  const layerOk = (L, q, slot) => slot >= 0 && !!compShader(q.material) && L.draws.every(d => drawsOk(d.scene, d.override, 2 + slot));
  function replay(L) {
    const r = rendererRef, prev = r.getRenderTarget();
    r.setRenderTarget(L.rt);
    for (const d of L.draws) { try { drawOriginal(d.scene, d.camera); } catch (e) { post({ t: 'log', msg: 'fx replay: ' + e.message }); } }
    r.setRenderTarget(prev);
  }

  let hlSent = '';
  setInterval(() => {
    setActive(isActive()); post({ t: 'phase', phase: phase(), map: mapId });
    const u = highlight?.();   // the player's enemy highlight settings (Settings > enemy outline)
    if (u?.alHlColor) { const h = JSON.stringify({ t: 'hl', c: Array.from(u.alHlColor.value), w: u.alHlWidth.value, s: u.alHlStrength.value, f: u.alHlFar.value }); if (h !== hlSent && open) { hlSent = h; ws.send(h); } }
  }, 100);
  return {
    wrap(viewport) {
      const r = viewport?.renderer; if (!r || wrapped.has(r)) return; wrapped.add(r);
      const draw = r.render.bind(r);
      rendererRef = r; drawOriginal = draw;
      // debug (verbose): exact call sequence of frames that draw effects (render / clear / target / scissor)
      const rtIds = new WeakMap(), objIds = new WeakMap(); let rtNext = 1, objNext = 1;
      const idOf = (map, o) => { if (!o) return 0; let i = map.get(o); if (!i) { i = map === rtIds ? rtNext++ : objNext++; map.set(o, i); } return i; };
      traceCall = (what, scene, camera, extra) => {
        const rt = r.getRenderTarget(), sc = { copy(v) { this.a = [v.x, v.y, v.z, v.w]; return this; } };
        r.getScissor(sc);
        fxTrace.push({ what, scene: scene ? (scene.name || scene.type) + '#' + idOf(objIds, scene) + ' kids ' + scene.children.length + (scene.overrideMaterial ? ' override ' + scene.overrideMaterial.type + ' colorWrite ' + scene.overrideMaterial.colorWrite : '') : undefined,
          cam: camera ? camera.type + '#' + idOf(objIds, camera) + (camera === pending?.camera ? ' MAIN' : camera === vmPending?.camera ? ' VM' : '') + (camera.fov ? ' fov ' + camera.fov.toFixed(1) : '') : undefined,
          rt: rt ? 'rt#' + idOf(rtIds, rt) + ' ' + rt.width + 'x' + rt.height + (rt.scissorTest ? ' rtScissor ' + rt.scissor.toArray().join(',') : '') : 'screen', scissor: r.getScissorTest() ? sc.a.join(',') : null, autoClear: r.autoClear, ...extra });
      };
      const clear0 = r.clear.bind(r);
      r.clear = (c = true, d = true, st = true) => {
        // v7: a target cleared again before its layer was composited: three keeps it (replay), a new layer begins
        const crt = r.getRenderTarget(); if (crt && fxOpen.has(crt)) { const L = fxOpen.get(crt); fxOpen.delete(crt); if (L.draws.length) replay(L); }
        if (crt && c) { const cc = { copy(x) { this.r = x.r; this.g = x.g; this.b = x.b; return this; } }; r.getClearColor(cc); fxClear.set(crt, [cc.r, cc.g, cc.b, r.getClearAlpha()]); }
        if (fxCensus && isActive() && fxTrace.length < 400) { const cc = { copy(c) { this.r = c.r; this.g = c.g; this.b = c.b; return this; } }; r.getClearColor(cc); traceCall('clear', null, null, { c, d, st, color: [cc.r, cc.g, cc.b, r.getClearAlpha()] }); } return clear0(c, d, st); };
      // remember the map id even before a round (Godot preloads the map)
      const scan = (scene) => { for (const c of scene.children) if (typeof c.name === 'string' && c.name.startsWith('map:')) return c.name.slice(4); return null; };
      r.render = (scene, camera) => {
        if (!mapId) mapId = scan(scene);
        if (!isActive()) { if (pageState !== 'normal' && phase() === 'running' && scan(scene)) tell('normal'); return draw(scene, camera); }
        setActive(true);
        if (fxCensus && fxTrace.length < 400) traceCall(scene.isMesh ? 'render(bare mesh)' : 'render', scene, camera);
        if (wantDescribe) calls.push({ scene, camera, renderer: r, map: !!scan(scene), autoClear: r.autoClear, target: !!r.getRenderTarget() });
        // main scene: mirror it to Godot, and clear the (alpha) canvas to transparent instead of drawing the world
        // (only after an effects pass drew on it: an untouched canvas commits no new frame, measured ~2x sim rate)
        if (!pending && scan(scene)) { pending = { scene, camera }; if (canvasDirty) { canvasDirty = false; clearTransparent(r); } return; }
        // the gun pass (stage.render -> viewModel.render: own scene + perspective camera, straight to the screen)
        if (pending && !vmPending && camera.isPerspectiveCamera && camera !== pending.camera && !r.getRenderTarget()) { vmPending = { scene, camera }; return; }
        if (scene.isMesh) return;   // SMAA passes (a bare Mesh as the scene): nothing to smooth on a transparent effects layer
        if (FX_GODOT() && pending) {   // v7: effects into Godot (see the top of the file)
          const rt = r.getRenderTarget();
          if (rt && camera.isPerspectiveCamera) {
            let L = fxOpen.get(rt); if (!L) { fxOpen.set(rt, L = { rt, draws: [], clear: fxClear.get(rt) ?? [0, 0, 0, 0] }); fxRtTex.add(rt.texture); }
            L.draws.push({ scene, camera, override: scene.overrideMaterial ?? null });
            return;
          }
          if (!rt && camera.isOrthographicCamera) {
            const q = quadOf(scene), hit = q ? rtInput(q.material) : null;
            if (hit) {
              const L = fxOpen.get(hit.rt); fxOpen.delete(hit.rt);
              const slot = slotOf(hit.rt, q);
              if (layerOk(L, q, slot)) { fxLayers.push({ draws: L.draws, comp: q, texName: hit.name, slot, clear: L.clear }); return; }
              replay(L);   // three draws it as before
            }
          }
          if (!rt && camera.isPerspectiveCamera && (camera === pending.camera || camera === vmPending?.camera)) {
            const pass = camera === pending.camera ? 0 : 1;
            if (drawsOk(scene, null, pass)) { fxScreen.push({ scene, pass }); return; }
          }
        }
        if (!r.getRenderTarget()) canvasDirty = true;
        if (fxCensus) {   // debug (Godot --verbose-link): every distinct effects draw, described once
          const rt = r.getRenderTarget(), k = (scene.name || scene.type) + '|' + camera.type + '|' + (rt ? 'rt ' + rt.width + 'x' + rt.height : 'screen') + '|' + scene.children.length;
          if (!fxSeen.has(k)) { fxSeen.add(k); try { post({ t: 'describe', n: 20 + fxSeen.size, key: k, calls: [{ ...describeCall({ scene, camera, renderer: r, map: false, autoClear: r.autoClear, target: !!rt }), rt: rt ? { w: rt.width, h: rt.height, type: rt.texture?.type, samples: rt.samples } : null, sameCam: camera === pending?.camera, vmCam: camera === vmPending?.camera, blend: r.state ? undefined : undefined }] }); } catch (e) { post({ t: 'log', msg: 'fx census: ' + e.message }); } }
        }
        return draw(scene, camera); // the game's effects passes (tracers, impacts, muzzle flash) draw over Godot
      };
    },
    frameEnd() {
      if (fxCensus) {
        if (fxTraceSent < 4 && fxTrace.filter(e => e.what === 'render').length > 2) { fxTraceSent++; post({ t: 'describe', n: 40 + fxTraceSent, trace: fxTrace, calls: [] }); }
        fxTrace = [];
      }
      const layers = fxLayers, screen = fxScreen; fxLayers = []; fxScreen = [];
      for (const L of fxOpen.values()) if (L.draws.length) replay(L);   // never composited: keep three's content
      fxOpen.clear();
      if (!pending) { calls.length = 0; vmPending = null; return; } const p = pending, vm = vmPending; pending = null; vmPending = null;
      if (!isActive()) { activeSince = 0; return; }
      const now = performance.now();
      if (!activeSince) activeSince = now;
      if (wantDescribe && now - activeSince > describeAt[0]) {
        describeAt.shift(); if (!describeAt.length) wantDescribe = false;
        post({ t: 'describe', n: 2 - describeAt.length, calls: calls.map(describeCall) });
        // debug: final GLSL of the gun pass materials (what a three.js -> Godot shader translator would start from)
        try {
          const r = calls[0]?.renderer, gl = r?.getContext(), progs = {};
          for (const c of calls.slice(0, 2)) c.scene.traverse((o) => { if (!o.isMesh || !o.visible) return; for (const m of (Array.isArray(o.material) ? o.material : [o.material])) { const p = r.properties.get(m)?.currentProgram; if (p && !progs[p.cacheKey?.slice(0, 40) ?? p.id]) progs[p.cacheKey?.slice(0, 40) ?? p.id] = { mat: m.name || m.type, vs: gl.getShaderSource(p.vertexShader), fs: gl.getShaderSource(p.fragmentShader), uniforms: Object.keys(r.properties.get(m)?.uniforms ?? {}) }; } });
          post({ t: 'describe', n: 9, programs: progs });
        } catch (e) { post({ t: 'log', msg: 'program dump: ' + e.message }); }
      }
      calls.length = 0;
      if (now - lastSend < 0.5) return; lastSend = now;
      const tc = performance.now(); for (const k in tm) tm[k] = 0;
      const { frameBuf, bones } = capture(p.scene, p.camera, vm, layers, screen);
      const dc = performance.now() - tc;
      if (dc > 15) post({ t: 'log', msg: `slow capture ${dc.toFixed(1)} ms: ` + Object.entries(tm).map(([k, v]) => k + ' ' + v.toFixed(1)).join(', ') });
      if (lastEnd && now - lastEnd > 40) post({ t: 'log', msg: `sim gap ${(now - lastEnd).toFixed(1)} ms before this frame` });
      lastEnd = now;
      postBin(frameBuf);
      if (bones) postBin(bones);
    },
  };
}
