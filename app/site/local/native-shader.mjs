// native-render-v6 (26 Nov 2026): three.js -> Godot shader translator for the native display (native-renderer-plan.md).
// Input: the final GLSL ES 3.0 that three.js compiled for a material (vertex + fragment, gl.getShaderSource), so every
// skin / effect / ability shader comes over with its exact look instead of being ported by hand.
// Output: one Godot spatial shader (unshaded: three.js' own lighting + tone mapping run inside it; Godot only does the
// final linear -> sRGB like three.js' colorspace_fragment would).
// Conventions the Godot side (live.gd) provides:
//   global uniform mat4 three_view_<pass>, three_vinv_<pass>, three_proj_<pass>; vec3 three_campos_<pass>
//     (pass 0 = world, 1 = gun SubViewport); the node transform = the object's matrixWorld;
//   skinning: uniform int bone_base + the shared bone texture (4 texels per bone, 4096 wide, like three's boneTexture);
//   light struct arrays become flat uniform arrays in WORLD space (<name>_<field>[i]); view space is made here.
//   attributes: position/normal/uv -> VERTEX/NORMAL/UV, uv1 -> UV2, color -> COLOR, skinIndex/skinWeight -> CUSTOM0/1,
//   any other attribute -> CUSTOM2, CUSTOM3 (attrSlots in the result tells the geometry sender).

const STRIP_DEFINES = new Set(['USE_SHADOWMAP', 'USE_LOGDEPTHBUF', 'USE_MORPHTARGETS', 'USE_MORPHNORMALS', 'USE_MORPHCOLORS']);

// ---------------------------------------------------------------- preprocessor
function stripComments(src) {
  return src.replace(/\/\*[\s\S]*?\*\//g, ' ').replace(/\/\/[^\n]*/g, '');
}
function parseDefine(rest) {
  const m = rest.match(/^([A-Za-z_]\w*)(\(([^)]*)\))?\s*(.*)$/);
  if (!m) return null;
  return { name: m[1], params: m[2] !== undefined ? m[3].split(',').map(s => s.trim()).filter(Boolean) : null, body: m[4].trim() };
}
function expandArgs(text, i) {   // text[i] === '(' : returns [args[], endIndex]
  const args = []; let depth = 0, start = i + 1;
  for (let j = i; j < text.length; j++) {
    const c = text[j];
    if (c === '(') depth++;
    else if (c === ')') { depth--; if (depth === 0) { args.push(text.slice(start, j).trim()); return [args, j]; } }
    else if (c === ',' && depth === 1) { args.push(text.slice(start, j).trim()); start = j + 1; }
  }
  return null;
}
function expand(text, macros, depth = 0) {
  if (depth > 12 || !macros.size) return text;
  let changed = false;
  const out = text.replace(/\b[A-Za-z_]\w*\b/g, (id, off, whole) => {
    const m = macros.get(id);
    if (!m || m.params) return id;
    changed = true; return m.body;
  });
  let res = out;
  // function-like macros
  for (const [name, m] of macros) {
    if (!m.params) continue;
    let idx = 0;
    while (true) {
      const re = new RegExp('\\b' + name + '\\s*\\(', 'g'); re.lastIndex = idx;
      const hit = re.exec(res); if (!hit) break;
      const open = res.indexOf('(', hit.index + name.length);
      const parsed = expandArgs(res, open); if (!parsed) break;
      const [args, end] = parsed;
      let body = m.body;
      m.params.forEach((p, k) => { body = body.replace(new RegExp('\\b' + p + '\\b', 'g'), args[k] ?? ''); });
      res = res.slice(0, hit.index) + '(' + body + ')' + res.slice(end + 1);
      idx = hit.index; changed = true;
    }
  }
  return changed ? expand(res, macros, depth + 1) : res;
}
function evalIf(expr, macros) {
  let e = expr.replace(/defined\s*\(\s*([A-Za-z_]\w*)\s*\)/g, (_, n) => macros.has(n) ? '1' : '0').replace(/defined\s+([A-Za-z_]\w*)/g, (_, n) => macros.has(n) ? '1' : '0');
  e = expand(e, macros).replace(/\b[A-Za-z_]\w*\b/g, '0');
  try { return !!Function('return (' + e + ');')(); } catch { return false; }
}
export function preprocess(src, strip = STRIP_DEFINES) {
  const macros = new Map(), out = [], stack = [];
  let active = true;
  const lines = stripComments(src.replace(/\\\r?\n/g, ' ')).split(/\r?\n/);
  for (const raw of lines) {
    const line = raw.trim();
    if (line.startsWith('#')) {
      const m = line.match(/^#\s*(\w+)\s*(.*)$/); if (!m) continue;
      const dir = m[1], rest = m[2].trim();
      if (dir === 'ifdef' || dir === 'ifndef' || dir === 'if') {
        const parent = active, name = rest.split(/\s/)[0];
        const cond = parent && (dir === 'ifdef' ? macros.has(name) : dir === 'ifndef' ? !macros.has(name) : evalIf(rest, macros));
        stack.push({ parent, taken: cond }); active = parent && cond; continue;
      }
      if (dir === 'elif') { const top = stack[stack.length - 1]; if (!top.parent || top.taken) active = false; else { active = evalIf(rest, macros); top.taken = active; } continue; }
      if (dir === 'else') { const top = stack[stack.length - 1]; active = top.parent && !top.taken; top.taken = true; continue; }
      if (dir === 'endif') { const top = stack.pop(); active = top ? top.parent : true; continue; }
      if (!active) continue;
      if (dir === 'define') { const d = parseDefine(rest); if (d && !strip.has(d.name)) macros.set(d.name, d); continue; }
      if (dir === 'undef') { macros.delete(rest); continue; }
      continue;   // version, extension, pragma, ...
    }
    if (active && line) out.push(expand(raw, macros));
  }
  return out.join('\n');
}

// ---------------------------------------------------------------- top-level split
function splitTop(code) {
  const items = []; let depth = 0, start = 0, paren = 0;
  for (let i = 0; i < code.length; i++) {
    const c = code[i];
    if (c === '(') paren++;
    else if (c === ')') paren--;
    else if (c === '{') depth++;
    else if (c === '}') {
      depth--;
      if (depth === 0) {
        let j = i + 1; while (j < code.length && /\s/.test(code[j])) j++;
        const end = code[j] === ';' ? j : i;   // struct definitions end with '};'
        items.push(code.slice(start, end + 1).trim()); start = end + 1; i = end;
      }
    } else if (c === ';' && depth === 0 && paren === 0) { items.push(code.slice(start, i + 1).trim()); start = i + 1; }
  }
  const tail = code.slice(start).trim(); if (tail) items.push(tail);
  return items.filter(Boolean);
}
const funcName = (t) => { const m = t.match(/^[\w\s]*?\b([A-Za-z_]\w*)\s*\(/); return m ? m[1] : null; };
const funcSig = (t) => t.slice(0, t.indexOf('{')).replace(/\s+/g, ' ').trim();
const bodyOf = (t) => t.slice(t.indexOf('{') + 1, t.lastIndexOf('}'));

// Godot has no mat3( 9 scalars ) / mat4( 16 scalars ) constructor: group the scalars into column vectors
export function fixMatrixCtors(code) {
  let out = '', i = 0;
  const re = /\bmat([234])\s*\(/g; let m;
  while ((m = re.exec(code))) {
    const open = code.indexOf('(', m.index), parsed = expandArgs(code, open);
    if (!parsed) break;
    const [args, end] = parsed, n = +m[1];
    if (args.length === n * n) {
      const cols = []; for (let c = 0; c < n; c++) cols.push(`vec${n}( ${args.slice(c * n, c * n + n).join(', ')} )`);
      out += code.slice(i, m.index) + `mat${n}( ${cols.join(', ')} )`; i = end + 1; re.lastIndex = end + 1;
    }
  }
  return out + code.slice(i);
}
// "uniform float lutPos, lutRow, strength;" (the game's effect shaders) -> one declaration per name
function splitDecl(t) {
  const body = t.replace(/;\s*$/, ''), parts = []; let depth = 0, start = 0;
  for (let i = 0; i < body.length; i++) { const c = body[i]; if (c === '[' || c === '(') depth++; else if (c === ']' || c === ')') depth--; else if (c === ',' && depth === 0) { parts.push(body.slice(start, i)); start = i + 1; } }
  parts.push(body.slice(start));
  if (parts.length === 1) return [t];
  const head = parts[0].trim(), m = head.match(/^(.*\s)\w+\s*(\[[^\]]*\])?$/);
  if (!m) return [t];
  return [head + ';', ...parts.slice(1).map(p => m[1] + p.trim() + ';')];
}
function classify(items) {
  const r = { uniforms: [], ins: [], outs: [], structs: [], consts: [], funcs: [], globals: [], main: null };
  for (const t of items) {
    if (/^precision\b/.test(t) || /^layout\s*\(/.test(t)) continue;
    if (/^struct\b/.test(t)) { r.structs.push(t); continue; }
    if (/^uniform\b/.test(t)) { r.uniforms.push(...splitDecl(t)); continue; }
    const first = t.replace(/^((flat|smooth|centroid)\s+)+/, '').split(/\s+/)[0];
    if (first === 'in' || first === 'out') { (first === 'in' ? r.ins : r.outs).push(...splitDecl(t)); continue; }
    if (t.endsWith('}') && t.includes('(')) { if (funcName(t) === 'main') r.main = bodyOf(t); else r.funcs.push(t); continue; }
    if (/^const\b/.test(t)) { r.consts.push(t); continue; }
    r.globals.push(t);
  }
  return r;
}
function parseVar(decl) {   // "uniform highp sampler2D map;" / "in vec3 position;" / "uniform X arr[ 2 ];"
  const m = decl.replace(/;$/, '').replace(/\b(uniform|in|out|flat|smooth|centroid|highp|mediump|lowp)\b/g, ' ').trim().match(/^(\w+)\s+(\w+)\s*(\[\s*(\w+)\s*\])?/);
  return m ? { type: m[1], name: m[2], array: m[3] ? Number(m[4]) : null, flat: /\bflat\b/.test(decl) } : null;
}
function parseStruct(t) {
  const m = t.match(/^struct\s+(\w+)\s*\{([\s\S]*)\}\s*;?$/); if (!m) return null;
  const fields = m[2].split(';').map(s => s.trim()).filter(Boolean).map(s => { const f = s.match(/(\w+)\s+(\w+)\s*(\[\s*\w+\s*\])?$/); return f ? { type: f[1], name: f[2], arr: f[3] || '' } : null; }).filter(Boolean);
  return { name: m[1], fields, text: t };
}

const BUILTIN_ATTRS = { position: 'VERTEX', normal: 'NORMAL', uv: 'UV', uv1: 'UV2', color: 'COLOR', skinIndex: 'CUSTOM0', skinWeight: 'CUSTOM1' };
const SAMPLER_TYPES = new Set(['sampler2D', 'samplerCube', 'sampler2DArray', 'sampler3D', 'isampler2D', 'usampler2D']);

// srgb: Set of sampler uniform names bound to sRGB textures (three decodes those in hardware: source_color in Godot)
// customAttrs: the geometry's non-standard attributes in the order the sender puts them in CUSTOM2, CUSTOM3
// flipFacing: three draws the object with frontFace CW but Godot's node isn't mirrored: FRONT_FACING inverts
// mode 'canvas' (native-render-v7): a full-screen composite quad (three: ortho camera + 2x2 plane, e.g. the effects tone
//   pass) becomes a canvas_item shader drawn over the Godot view; the vertex stage is dropped, its uv varying -> UV.
//   blendFactors [src, dst] (three constants) for CustomBlending: done in the shader from the screen texture.
// colorWrite false (e.g. the gun mask before the muzzle flash): depth only (ALPHA 0 + blend_mix + depth_draw_always).
export function translate({ vs, fs, pass = 0, cull = 'back', blend = null, depthWrite = true, depthTest = true, srgb = new Set(), alpha = false, customAttrs = [], flipFacing = false, mode = 'spatial', blendFactors = null, colorWrite = true }) {
  const v = classify(splitTop(preprocess(vs)));
  const f = classify(splitTop(preprocess(fs)));
  const problems = [];
  if (!v.main || !f.main) problems.push('no main()');

  // structs (both stages), by name
  const structs = new Map();
  for (const t of [...v.structs, ...f.structs]) { const s = parseStruct(t); if (s && !structs.has(s.name)) structs.set(s.name, s); }

  // uniforms: built-ins become Godot / globals; struct uniforms get flattened
  const P = String(pass);
  const builtinUniform = { viewMatrix: 'three_view_' + P, cameraPosition: 'three_campos_' + P, isOrthographic: 'false' };
  // in main(): Godot's own matrices (its projection has reversed depth, so translated objects sort right against the map)
  const stageOnly = { modelMatrix: 'MODEL_MATRIX', modelViewMatrix: 'MODELVIEW_MATRIX', normalMatrix: 'MODELVIEW_NORMAL_MATRIX', projectionMatrix: 'PROJECTION_MATRIX' };
  const uniforms = new Map(), flattened = new Map();   // name -> decl ; arrName -> {struct, n}
  for (const t of [...v.uniforms, ...f.uniforms]) {
    const u = parseVar(t); if (!u || uniforms.has(u.name) || flattened.has(u.name)) continue;
    if (u.name in builtinUniform || u.name in stageOnly) continue;
    if (structs.has(u.type)) {
      if (u.array === 0) { flattened.set(u.name, { struct: structs.get(u.type), n: 0 }); continue; }
      flattened.set(u.name, { struct: structs.get(u.type), n: u.array });
      for (const fl of structs.get(u.type).fields) uniforms.set(u.name + '_' + fl.name, { type: fl.type, name: u.name + '_' + fl.name, array: u.array, flat: true, of: u.name });
      continue;
    }
    if (u.array === 0) continue;
    uniforms.set(u.name, u);
  }
  // varyings
  const varyings = new Map();
  for (const t of [...v.outs, ...f.ins]) { const x = parseVar(t); if (x && !varyings.has(x.name)) varyings.set(x.name, x); }
  // attributes
  const attrSlots = {};
  const attrTex = Array.isArray(customAttrs?.tex) ? customAttrs.tex : [];
  if (attrTex.length) customAttrs = [];
  const attrs = v.ins.map(parseVar).filter(Boolean);
  const attrInit = attrs.map(a => {
    if (a.name === 'instanceMatrix') return 'mat4 instanceMatrix = mat4( 1.0 );   // Godot MultiMesh: already in MODEL_MATRIX';
    let src = BUILTIN_ATTRS[a.name];
    // v9: more than 2 extra attributes (e.g. the headshot effect: 8): all of them come from a float texture, one texel
    // per attribute per vertex (vertex v, attribute k -> texel v * K + k, 4096 wide), read with VERTEX_ID
    if (!src && attrTex.includes(a.name)) {
      const k = attrTex.indexOf(a.name), K = attrTex.length, comps = { float: 1, vec2: 2, vec3: 3, vec4: 4 }[a.type] ?? 4;
      attrSlots[a.name] = 'tex';
      const t = `texelFetch( three_attr_tex, ivec2( ( VERTEX_ID * ${K} + ${k} ) % 4096, ( VERTEX_ID * ${K} + ${k} ) / 4096 ), 0 )`;
      return `${a.type} ${a.name} = ${comps === 4 ? t : t + ['.x', '.xy', '.xyz'][comps - 1]};`;
    }
    if (!src) {
      const k = customAttrs.indexOf(a.name);
      if (k < 0 || k > 1) { problems.push('attribute not sent: ' + a.name); return `${a.type} ${a.name} = ${a.type}( 0.0 );`; }
      src = 'CUSTOM' + (2 + k); attrSlots[a.name] = src;
    }
    const comps = { float: 1, vec2: 2, vec3: 3, vec4: 4 }[a.type] ?? 4;
    const swz = src.startsWith('CUSTOM') || src === 'COLOR' ? (comps === 1 ? '.x' : comps === 2 ? '.xy' : comps === 3 ? '.xyz' : '') : '';
    return `${a.type} ${a.name} = ${a.type === 'float' && !swz ? 'float(' + src + ')' : src + swz};`;
  });

  // code rewriting shared by both stages
  const rewrite = (code, stage, inMain) => {
    let c = code;
    for (const [arr, { struct, n }] of flattened) {
      const viewOf = (field, idx) => {
        const base = `${arr}_${field}[ ${idx} ]`;
        if (field === 'direction') return `normalize( ( three_view_${P} * vec4( ${base}, 0.0 ) ).xyz )`;
        if (field === 'position') return `( three_view_${P} * vec4( ${base}, 1.0 ) ).xyz`;
        return base;
      };
      c = c.replace(new RegExp('\\b' + arr + '\\s*\\[\\s*([^\\]]+?)\\s*\\]\\s*\\.\\s*(\\w+)', 'g'), (_, idx, field) => viewOf(field, idx));
      c = c.replace(new RegExp('\\b' + arr + '\\s*\\[\\s*([^\\]]+?)\\s*\\]', 'g'), (_, idx) => `${struct.name}( ${struct.fields.map(fl => viewOf(fl.name, idx)).join(', ')} )`);
      if (n === null) c = c.replace(new RegExp('\\b' + arr + '\\.(\\w+)', 'g'), (_, field) => `${arr}_${field}`);
    }
    // a function's own parameters keep their names (e.g. transformNormalByInverseViewMatrix( normal, viewMatrix ))
    const params = inMain || !c.includes('(') ? new Set() : new Set((c.slice(c.indexOf('(') + 1, c.indexOf(')')).match(/\b\w+(?=\s*(,|$|\[))/g) || []));
    for (const [k, val] of Object.entries(builtinUniform)) if (!params.has(k)) c = c.replace(new RegExp('\\b' + k + '\\b', 'g'), val);
    for (const [k, val] of Object.entries(stageOnly)) if (!params.has(k)) c = c.replace(new RegExp('\\b' + k + '\\b', 'g'), () => {
      if (inMain) return val;
      if (k === 'projectionMatrix') return 'three_proj_' + P;   // helper functions can't read Godot built-ins
      problems.push(`${k} in a ${stage} function`); return val;
    });
    c = c.replace(/\bint\s+j\s*=\s*int\s*\(\s*i\s*\)\s*\*\s*4\s*;/g, 'int j = ( int( i ) + bone_base ) * 4;');   // shared bone texture slot
    c = c.replace(/\(\s*int\s*\(\s*i\s*\)\s*\+\s*boneBase\s*\)/g, '( int( i ) + bone_base )');   // bone-atlas-v1: game shaders now read boneBase; native keeps its own bone_base
    if (stage === 'fragment') c = c.replace(/\bpc_fragColor\b|\bgl_FragColor\b/g, 'three_out').replace(/\bgl_FragCoord\b/g, 'FRAGCOORD').replace(/\bgl_FrontFacing\b/g, flipFacing ? '( !FRONT_FACING )' : 'FRONT_FACING');
    if (stage === 'vertex') c = c.replace(/\bgl_Position\b/g, 'POSITION').replace(/\bgl_PointSize\s*=[^;]*;/g, '');
    if (!inMain && /\b(FRAGCOORD|FRONT_FACING|POSITION|MODEL_MATRIX|VIEW_MATRIX)\b/.test(c)) problems.push(`built-in in a ${stage} function`);
    c = c.replace(/\b(highp|mediump|lowp)\s+(?=(float|int|vec|mat|ivec|uvec|bool|sampler))/g, '');
    return c;
  };

  // functions: dedupe identical ones from both stages, rename conflicting vertex ones
  // parameters named like a uniform / varying (three: bilinearCubeUV( sampler2D envMap, ... )): Godot calls that a
  // redefinition, so they get a _p suffix inside their function
  const globalNames = new Set([...uniforms.keys(), ...varyings.keys(), ...flattened.keys()]);
  const fixParams = (t) => {
    const ps = (t.slice(t.indexOf('(') + 1, t.indexOf(')')).match(/\b\w+(?=\s*(,|$|\[))/g) || []).filter(n => globalNames.has(n));
    for (const n of ps) t = t.replace(new RegExp('(?<!\\.\\s*)\\b' + n + '\\b', 'g'), n + '_p');   // not struct members
    return t;
  };
  // locals named like a uniform / varying (three: BRDF_GGX's float roughness): renamed from their declaration on
  const structNames = [...structs.keys()].join('|');
  const declRe = new RegExp('(?:^|[;{}(\\s])(?:const\\s+)?(?:float|int|uint|bool|[iu]?vec[234]|mat[234]' + (structNames ? '|' + structNames : '') + ')\\s+([A-Za-z_]\\w*)\\s*(?==|;|\\[|,)', 'g');
  const fixLocals = (t, names = globalNames) => {
    const open = t.indexOf('{'); if (open < 0) return t;
    let head = t.slice(0, open), body = t.slice(open);
    for (const m of [...body.matchAll(declRe)]) {
      const n = m[1]; if (!names.has(n)) continue;
      const at = body.indexOf(m[0]); if (at < 0) continue;
      body = body.slice(0, at) + body.slice(at).replace(new RegExp('(?<!\\.\\s*)\\b' + n + '\\b', 'g'), n + '_l');   // not struct members
    }
    return head + body;
  };
  // Godot: no 'const' on parameters (it then refuses uniforms as arguments: "A constant value cannot be passed")
  const fixConstParams = (t) => { const open = t.indexOf('{'); return open < 0 ? t : t.slice(0, open).replace(/\bconst\s+(?=(in|out|inout)?\s*\w)/g, '') + t.slice(open); };
  for (let i = 0; i < f.funcs.length; i++) f.funcs[i] = fixLocals(fixConstParams(fixParams(f.funcs[i])));
  for (let i = 0; i < v.funcs.length; i++) v.funcs[i] = fixLocals(fixConstParams(fixParams(v.funcs[i])));
  if (f.main) f.main = fixLocals('{' + f.main).slice(1);
  // (vertex main: attributes are locals of Godot's vertex() too, so a local named like one, e.g. the headshot effect's
  // vec2 uv = position.xy + .5, is renamed from its declaration on)
  if (v.main) v.main = fixLocals('{' + v.main, new Set([...globalNames, ...v.ins.map(parseVar).filter(Boolean).map(a => a.name)])).slice(1);
  const funcs = [], seen = new Map(), renames = {};
  for (const t of f.funcs) { const r = rewrite(t, 'fragment', false); seen.set(funcSig(r), r); funcs.push(r); }
  for (const t of v.funcs) {
    let r = rewrite(t, 'vertex', false); const sig = funcSig(r);
    if (seen.has(sig)) { if (seen.get(sig).replace(/\s+/g, '') === r.replace(/\s+/g, '')) continue; const n = funcName(r); renames[n] = n + '_vs'; r = r.replace(new RegExp('\\b' + n + '\\s*\\('), n + '_vs('); }
    funcs.push(r);
  }
  let vMain = rewrite(v.main ?? '', 'vertex', true);
  for (const [a, b] of Object.entries(renames)) vMain = vMain.replace(new RegExp('\\b' + a + '\\s*\\(', 'g'), b + '(');
  // v9: Godot attributes are locals of vertex(): a helper function that reads one (the headshot effect's cell() reads
  // aG) gets it as an extra parameter, and so do the functions that call it (repeated until nothing changes)
  {
    const extra = attrs.filter(a => !BUILTIN_ATTRS[a.name] && a.name !== 'instanceMatrix');
    const vertexFuncs = new Set(funcs.filter(t => !f.funcs.some(ff => rewrite(ff, 'fragment', false) === t)));
    const added = new Map();   // function name -> [attributes added]
    for (let pass = 0; pass < 6; pass++) {
      let changed = false;
      for (let i = 0; i < funcs.length; i++) {
        const t = funcs[i]; if (!vertexFuncs.has(t)) continue;
        const name = funcName(t), have = added.get(name) ?? [], body = bodyOf(t), head = t.slice(0, t.indexOf('{'));
        const need = extra.filter(a => !have.includes(a.name) && new RegExp('\\b' + a.name + '\\b').test(body) && !new RegExp('\\b' + a.name + '\\b').test(head));
        if (!need.length) continue;
        const open = t.indexOf('('), close = t.indexOf(')'), params = t.slice(open + 1, close).trim();
        const add = need.map(a => `in ${a.type} ${a.name}`).join(', ');
        const nt = t.slice(0, open + 1) + (params && params !== 'void' ? params + ', ' + add : add) + t.slice(close);
        vertexFuncs.delete(t); vertexFuncs.add(nt); funcs[i] = nt; added.set(name, [...have, ...need.map(a => a.name)]); changed = true;
        // every call site (other functions, vertex main) passes them on
        const addArgs = (code) => {
          let out = '', at = 0; const re = new RegExp('\\b' + name + '\\s*\\(', 'g'); let m;
          while ((m = re.exec(code))) {
            const o = code.indexOf('(', m.index), parsed = expandArgs(code, o); if (!parsed) break;
            const [args, end] = parsed, before = code.slice(0, m.index);
            if (/\b(?:float|int|bool|void|[iu]?vec[234]|mat[234])\s+$/.test(before)) continue;   // the declaration itself
            const list = args.filter(x => x !== '' && x !== 'void');
            out += code.slice(at, o + 1) + [...list, ...need.map(a => a.name)].join(', ') + ')'; at = end + 1; re.lastIndex = end + 1;
          }
          return out + code.slice(at);
        };
        for (let j = 0; j < funcs.length; j++) if (j !== i && vertexFuncs.has(funcs[j])) { const before = funcs[j], after = addArgs(before); if (after !== before) { vertexFuncs.delete(before); vertexFuncs.add(after); funcs[j] = after; } }
        vMain = addArgs(vMain);
      }
      if (!changed) break;
    }
  }
  let fMain = rewrite(f.main ?? '', 'fragment', true);
  // v9: Godot allows no 'return' in vertex() / fragment(); three's main() may return early (the headshot effect does):
  // wrap the body in do { } while ( false ) and break out instead (a return inside a loop would only leave the loop)
  const noReturn = (code) => {
    if (!/\breturn\s*;/.test(code)) return code;
    if (/\b(for|while)\s*\(/.test(code)) problems.push('early return next to a loop in main()');
    return 'do {\n' + code.replace(/\breturn\s*;/g, 'break;') + '\n} while ( false );';
  };
  fMain = noReturn(fMain); vMain = noReturn(vMain);
  // three.js' final sRGB encode: Godot does that itself (unshaded ALBEDO is linear)
  // (a canvas composite writes the screen directly, like three's: it keeps the encode)
  if (mode !== 'canvas') for (let i = 0; i < funcs.length; i++) if (funcName(funcs[i]) === 'linearToOutputTexel') funcs[i] = funcSig(funcs[i]) + ' { return value; }';
  // mutable globals (Godot has none): unused -> dropped, used only in a main() -> moved into it, else reported
  let vMainG = vMain, fMainG = fMain;
  for (const g of [...v.globals, ...f.globals]) {
    const n = (g.match(/^\w+\s+(\w+)/) || [])[1]; if (!n) { problems.push('global: ' + g.slice(0, 80)); continue; }
    const re = new RegExp('\\b' + n + '\\b');   // (was '\b' = backspace: globals used in main() were dropped)
    if (funcs.some(t => re.test(t))) { problems.push('global used in a function: ' + n); continue; }
    if (re.test(fMainG)) fMainG = '\t' + g + '\n' + fMainG;
    if (re.test(vMainG)) vMainG = '\t' + g + '\n' + vMainG;
  }

  const hint = (u) => {
    if (!SAMPLER_TYPES.has(u.type)) return '';
    if (u.name === 'boneTexture') return ' : filter_nearest, repeat_disable';
    if (u.name === 'envMap' && u.type === 'sampler2D') return ' : filter_linear, repeat_disable';
    return (srgb.has(u.name) ? ' : source_color, ' : ' : ') + 'filter_linear_mipmap_anisotropic, repeat_enable';
  };
  if (mode === 'canvas') return canvasShader({ f, v, structs, uniforms, varyings, funcs, fMainG, hint, problems, blend, blendFactors });
  const modes = ['unshaded', 'cull_' + cull];
  if (blend) modes.push('blend_' + blend);
  if (!colorWrite) modes.splice(2, 9, 'blend_mix', 'depth_draw_always');
  else if (!depthWrite) modes.push('depth_draw_never');
  if (!depthTest) modes.push('depth_test_disabled');
  const code = [
    'shader_type spatial;',
    `render_mode ${modes.join(', ')};`,
    `global uniform mat4 three_view_${P};`, `global uniform mat4 three_proj_${P};`, `global uniform vec3 three_campos_${P};`,
    'uniform int bone_base = 0;',
    attrTex.length ? 'uniform sampler2D three_attr_tex : filter_nearest, repeat_disable;' : '',
    ...[...structs.values()].map(s => s.text.endsWith(';') ? s.text : s.text + ';'),
    ...[...uniforms.values()].filter(u => u.name !== 'bone_base').map(u => `uniform ${u.type} ${u.name}${u.array ? '[' + u.array + ']' : ''}${hint(u)};`),
    ...[...varyings.values()].map(x => `varying ${x.flat ? 'flat ' : ''}${x.type} ${x.name};`),
    ...[...v.consts, ...f.consts].filter((c, i, a) => a.indexOf(c) === i).map(c => rewrite(c, 'fragment', false)),
    ...funcs,
    'void vertex() {', ...attrInit.map(l => '\t' + l), vMainG, '}',
    'void fragment() {', '\tvec4 three_out = vec4( 0.0 );', fMainG, colorWrite ? '\tALBEDO = three_out.rgb;' : '\tALBEDO = vec3( 0.0 );', !colorWrite ? '\tALPHA = 0.0;' : alpha ? '\tALPHA = three_out.a;' : '', '}',
  ].join('\n');
  return { code: fixMatrixCtors(code), attrSlots, uniforms: [...uniforms.values()].map(u => ({ name: u.name, type: u.type, array: u.array, of: u.of ?? null })), problems };
}

// ---------------------------------------------------------------- canvas composite (native-render-v7)
const FACTOR = { 200: () => 'vec4( 0.0 )', 201: () => 'vec4( 1.0 )', 202: (s) => s, 203: (s) => `( vec4( 1.0 ) - ${s} )`, 204: (s) => `vec4( ${s}.a )`, 205: (s) => `vec4( 1.0 - ${s}.a )`,
  206: (s, d) => `vec4( ${d}.a )`, 207: (s, d) => `vec4( 1.0 - ${d}.a )`, 208: (s, d) => d, 209: (s, d) => `( vec4( 1.0 ) - ${d} )`, 210: (s, d) => `vec4( vec3( min( ${s}.a, 1.0 - ${d}.a ) ), 1.0 )` };
function canvasShader({ f, v, structs, uniforms, varyings, funcs, fMainG, hint, problems, blend, blendFactors }) {
  // the varying the vertex stage fills from the plane's uv becomes UV (three's quad uv: (0,0) bottom-left; Godot's
  // viewport textures are sampled top-down with UV, so texture lookups line up; other uses of it would be mirrored in y)
  const uvVar = (/\b(\w+)\s*=\s*uv\s*;/.exec(v.main ?? '') || [])[1];
  const has = (x, t) => new RegExp('\\b' + x + '\\b').test(t);
  let main = fMainG;
  for (const x of varyings.keys()) {
    if (x === uvVar) { main = main.replace(new RegExp('\\b' + x + '\\b', 'g'), 'UV'); if (funcs.some(t => has(x, t))) problems.push('uv varying used in a function'); }
    else if (has(x, main)) problems.push('varying in a composite: ' + x);
  }
  let modes, out = '\tCOLOR = three_out;', screen = '';
  if (blendFactors) {
    const [fs, fd] = blendFactors, F = (k) => FACTOR[k];
    if (!F(fs) || !F(fd)) { problems.push('blend factors ' + blendFactors); modes = ['blend_disabled']; }
    else { modes = ['blend_disabled']; screen = 'uniform sampler2D three_screen : hint_screen_texture, filter_nearest;'; out = `\tvec4 three_dst = texture( three_screen, SCREEN_UV );\n\tCOLOR = three_out * ${F(fs)('three_out', 'three_dst')} + three_dst * ${F(fd)('three_out', 'three_dst')};`; }
  } else modes = [blend === 'premul_alpha' ? 'blend_premul_alpha' : blend ? 'blend_' + blend : 'blend_disabled'];
  const fragNames = (t) => f.uniforms.some(d => has(t, d));
  const code = [
    'shader_type canvas_item;',
    `render_mode ${modes.join(', ')};`,
    screen,
    ...[...structs.values()].map(s => s.text.endsWith(';') ? s.text : s.text + ';'),
    ...[...uniforms.values()].filter(u => fragNames(u.of ?? u.name)).map(u => `uniform ${u.type} ${u.name}${u.array ? '[' + u.array + ']' : ''}${hint(u)};`),
    ...f.consts,
    ...funcs,
    'void fragment() {', '\tvec4 three_out = vec4( 0.0 );', main, out, '}',
  ].join('\n');
  return { code: fixMatrixCtors(code), attrSlots: {}, uniforms: [...uniforms.values()].map(u => ({ name: u.name, type: u.type })), problems };
}
