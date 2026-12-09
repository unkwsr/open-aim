"""agent-smoke-v1: convert the web game's agent smoke packs to D3D11 HLSL.

Web: original/base/aim-viewmodel/smoke-<agent>-<team>.<hash>.json (+ smoke-<agent>.<hash>.bin).
Each material holds GLSL ES 3.0 that the web build generated from the game's DXBC
(uint4 registers, asuint/asfloat everywhere), so the bodies map 1:1 onto HLSL.

Output: <out>/smoke-<agent>-<team>.json, same JSON with each material's vs/fs replaced by
HLSL (entry points vs_main / ps_main) plus "slots" (register numbers), and the .bin copied.

Usage: python tools/smoke_hlsl.py <web base/aim-viewmodel dir> <out dir>
Compiles every shader with fxc (Windows SDK) and stores the bytecode as base64 (vs_dxbc / fs_dxbc).
"""
import base64
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

TYPES = {
    'uvec4': 'uint4', 'uvec3': 'uint3', 'uvec2': 'uint2',
    'ivec4': 'int4', 'ivec3': 'int3', 'ivec2': 'int2',
    'bvec4': 'bool4', 'bvec3': 'bool3', 'bvec2': 'bool2',
    'vec4': 'float4', 'vec3': 'float3', 'vec2': 'float2',
}
FUNCS = {
    'floatBitsToUint': 'asuint', 'uintBitsToFloat': 'asfloat', 'floatBitsToInt': 'asint',
    'intBitsToFloat': 'asfloat', 'fract': 'frac', 'mix': 'lerp', 'inversesqrt': 'rsqrt',
    'dFdx': 'ddx', 'dFdy': 'ddy',
}
CTOR = set(TYPES) | {'uint', 'int', 'float', 'bool'}


def split_args(text, start):
    """text[start] == '('. Returns (args, index after ')')."""
    depth, args, cur, i = 0, [], '', start
    while i < len(text):
        c = text[i]
        if c == '(':
            depth += 1
            if depth > 1:
                cur += c
        elif c == ')':
            depth -= 1
            if depth == 0:
                args.append(cur)
                return args, i + 1
            cur += c
        elif c == ',' and depth == 1:
            args.append(cur)
            cur = ''
        else:
            cur += c
        i += 1
    raise ValueError('unbalanced parens')


def rewrite_calls(text):
    """Rewrites GLSL builtins whose argument shape differs in HLSL."""
    out, i = [], 0
    pattern = re.compile(r'\b([A-Za-z_]\w*)\s*\(')
    while True:
        m = pattern.search(text, i)
        if not m:
            out.append(text[i:])
            break
        name = m.group(1)
        out.append(text[i:m.start()])
        paren = m.end() - 1
        if name in CTOR or name in ('lessThan', 'greaterThan', 'lessThanEqual', 'greaterThanEqual',
                                    'equal', 'notEqual', 'texture', 'textureLod', 'textureGrad',
                                    'texelFetch', 'textureSize'):
            args, end = split_args(text, paren)
            args = [rewrite_calls(a).strip() for a in args]
            out.append(call(name, args))
            i = end
        else:
            out.append(text[m.start():m.end()])
            i = m.end()
    return ''.join(out)


def call(name, a):
    ops = {'lessThan': '<', 'greaterThan': '>', 'lessThanEqual': '<=', 'greaterThanEqual': '>=',
           'equal': '==', 'notEqual': '!='}
    if name in ops:
        return f'(({a[0]}) {ops[name]} ({a[1]}))'
    if name in CTOR:
        t = TYPES.get(name, name)
        if len(a) == 1:
            return f'(({t})({a[0]}))'
        return f'{t}({", ".join(a)})'
    tex, rest = a[0], a[1:]
    if name == 'texture':
        if len(rest) == 2:
            return f'{tex}.SampleBias({tex}_s, {rest[0]}, {rest[1]})'
        return f'{tex}.Sample({tex}_s, {rest[0]})'
    if name == 'textureLod':
        return f'{tex}.SampleLevel({tex}_s, {rest[0]}, {rest[1]})'
    if name == 'textureGrad':
        return f'{tex}.SampleGrad({tex}_s, {rest[0]}, {rest[1]}, {rest[2]})'
    if name == 'texelFetch':
        return f'{tex}.Load(int3({rest[0]}, {rest[1]}))'
    if name == 'textureSize':
        return f'tex_size_{tex}()'
    raise ValueError(name)


def words(text):
    text = re.sub(r'\b(' + '|'.join(FUNCS) + r')\b', lambda m: FUNCS[m.group(1)], text)
    return text


def convert(src, stage, cbs, textures):
    lines = src.split('\n')
    head, body, decl = [], [], []
    ins, outs = [], []
    cb_slot, tex_slot = {}, {}
    samplers = []
    main_start = next(i for i, l in enumerate(lines) if l.startswith('void main()'))
    for line in lines[:main_start]:
        s = line.strip()
        if s.startswith('precision') or s.startswith('layout('):
            continue
        m = re.match(r'uniform uvec4 (\w+)\[(\d+)\];', s)
        if m:
            slot = len(cb_slot)
            cb_slot[m.group(1)] = slot
            decl.append(f'cbuffer cb_{m.group(1)} : register(b{slot}) {{ uint4 {m.group(1)}[{m.group(2)}]; }};')
            continue
        m = re.match(r'uniform (?:highp )?(sampler2D|sampler3D) (\w+);', s)
        if m:
            kind = 'Texture3D' if m.group(1) == 'sampler3D' else 'Texture2D'
            slot = len(tex_slot)
            tex_slot[m.group(2)] = slot
            samplers.append(m.group(2))
            decl.append(f'{kind} {m.group(2)} : register(t{slot}); SamplerState {m.group(2)}_s : register(s{slot});')
            if kind == 'Texture2D':
                decl.append(f'float2 tex_size_{m.group(2)}() {{ uint w, h; {m.group(2)}.GetDimensions(w, h); return float2(w, h); }}')
            continue
        if s.startswith('uniform vec4 u_sv') or s.startswith('uniform float u_encode'):
            continue
        m = re.match(r'(flat |centroid )?(in|out) (\w+) (\w+);', s)
        if m:
            qual = {'flat ': 'nointerpolation ', 'centroid ': 'centroid '}.get(m.group(1) or '', '')
            (ins if m.group(2) == 'in' else outs).append((qual, TYPES.get(m.group(3), m.group(3)), m.group(4)))
            continue
        m = re.match(r'(uvec4|vec4) (\w+(?:, \w+)*);$', s)
        if m:
            decl.append(f'static {TYPES[m.group(1)]} {m.group(2)};')
            continue
        head.append(line)
    host = len(cb_slot)
    decl.insert(0, f'cbuffer cb_host : register(b{host}) {{ float4 u_sv; float4 u_host; }};')
    code = '\n'.join(head)
    code = rewrite_calls(words(code))
    code = re.sub(r'\b(' + '|'.join(TYPES) + r')\b', lambda m: TYPES[m.group(1)], code)
    main = '\n'.join(lines[main_start:])
    assigns = []
    for line in main.split('\n')[1:]:
        s = line.strip()
        if not s or s == '}' or s.startswith('dxMain()'):
            continue
        assigns.append(s)
    ctx_in, ctx_out = [], []
    if stage == 'vs':
        vs_in = '\n'.join(f'  {t} {n} : {n.upper()};' for _, t, n in ins)
        vs_out = '\n'.join(f'  {f}{t} {n} : {n.upper()};' for f, t, n in outs)
        pre, post = [], []
        for s in assigns:
            if s.startswith('vx_') or s.startswith('gl_Position'):
                post.append(s)
            else:
                pre.append(s)
        pre = [re.sub(r'\b(a_ATTRIBUTE\d+)\b', r'i.\1', s) for s in pre]
        pre = [s.replace('gl_InstanceID', 'iid').replace('gl_VertexID', 'vid') for s in pre]
        post = [re.sub(r'\b(vx_\w+)\b', r'o.\1', s).replace('gl_Position', 'o.pos') for s in post]
        fn = (f'struct VsIn {{\n{vs_in}\n}};\nstruct VsOut {{\n{vs_out}\n  float clipw : CLIPW;\n  float4 pos : SV_Position;\n}};\n'
              f'VsOut vs_main(VsIn i, uint iid : SV_InstanceID, uint vid : SV_VertexID) {{\n  VsOut o;\n'
              + '\n'.join('  ' + s for s in pre) + '\n  dxMain();\n' + '\n'.join('  ' + s for s in post)
              + '\n  o.clipw = o.pos.w;\n  return o;\n}\n')
    else:
        ps_in = '\n'.join(f'  {f}{t} {n} : {n.upper()};' for f, t, n in ins)
        pre = []
        for s in assigns:
            if s.startswith('if (u_encode') or s.startswith('fragColor'):
                continue
            s = re.sub(r'\b(vx_\w+)\b', r'i.\1', s)
            s = s.replace('vec4(gl_FragCoord.x, u_sv.x - gl_FragCoord.y, u_sv.y * gl_FragCoord.w, 1.0 / gl_FragCoord.w)',
                          'float4(i.pos.x, i.pos.y, u_sv.y / i.clipw, i.clipw)')
            s = s.replace('gl_FrontFacing', 'front')
            pre.append(s)
        fn = (f'struct PsIn {{\n{ps_in}\n  float clipw : CLIPW;\n  float4 pos : SV_Position;\n}};\n'
              f'float4 ps_main(PsIn i, bool front : SV_IsFrontFace) : SV_Target {{\n'
              + '\n'.join('  ' + s for s in pre)
              + '\n  dxMain();\n  return u_host.x > .5 ? float4(dxEncode(o0.rgb), o0.a) : o0;\n}\n')
    fn = rewrite_calls(words(fn))
    fn = re.sub(r'\b(' + '|'.join(TYPES) + r')\b', lambda m: TYPES[m.group(1)], fn)
    hlsl = '\n'.join(decl) + '\n' + code + '\n' + fn
    slots = {'cb': cb_slot, 'tex': tex_slot, 'host': host}
    if stage == 'vs':
        slots['inputs'] = [[n, t] for _, t, n in ins]
    return hlsl, slots


def fxc_path():
    kits = pathlib.Path('C:/Program Files (x86)/Windows Kits/10/bin')
    found = sorted(kits.glob('10.*/x64/fxc.exe'))
    return str(found[-1]) if found else None


def main():
    src, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    fxc = fxc_path()
    if not fxc:
        print('fxc.exe not found (Windows SDK)')
        return 1
    failures = 0
    for pack in sorted(src.glob('smoke-*-*.json')):
        data = json.loads(pack.read_text(encoding='utf-8'))
        name = f"smoke-{data['agent']}-{data['team']}"
        for key, mat in data['materials'].items():
            for stage in ('vs', 'fs'):
                hlsl, slots = convert(mat[stage], stage, mat['cbs'], mat['textures'])
                mat[stage] = hlsl
                mat[stage + '_slots'] = slots
                if fxc:
                    with tempfile.NamedTemporaryFile('w', suffix='.hlsl', delete=False) as f:
                        f.write(hlsl)
                    entry, profile = ('vs_main', 'vs_5_0') if stage == 'vs' else ('ps_main', 'ps_5_0')
                    blob = f.name + '.dxbc'
                    r = subprocess.run([fxc, '/nologo', '/O3', '/T', profile, '/E', entry, '/Fo', blob, f.name],
                                       capture_output=True, text=True)
                    if not r.returncode:
                        mat[stage + '_dxbc'] = base64.b64encode(pathlib.Path(blob).read_bytes()).decode()
                        pathlib.Path(blob).unlink()
                    if r.returncode:
                        failures += 1
                        dump = out / f'fail-{name}-{len(key)}-{stage}.hlsl'
                        dump.write_text(hlsl, encoding='utf-8')
                        print('FAIL', name, key, stage, (r.stderr or r.stdout).strip().split('\n')[:3])
                    pathlib.Path(f.name).unlink()
        (out / f'{name}.json').write_text(json.dumps(data), encoding='utf-8')
        shutil.copyfile(src / data['bin'], out / data['bin'])
        print('ok', name)
    print('failures', failures)
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
