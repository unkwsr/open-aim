"""Build/verify optional material caches without changing original AIMVALPK files.

A cache consists of a source-bound thin pack and content-addressed image blocks.
Run from a separate cache root, never the source content directory.
"""
import argparse
import ctypes
import hashlib
import json
import os
import re
from pathlib import Path
import struct
import subprocess
import tempfile
import time

PACK_HEADER = struct.Struct('<8sIQQQ')
BLOCK_HEADER = struct.Struct('<8sBBQ')
LEVEL_HEADER = struct.Struct('<IIQ')
VERSION = 1
MAX_PACK = 2 * 1024**3
MAX_BLOCK = 512 * 1024**2
MIB = 1024**2
ROOT = Path(__file__).resolve().parents[2]


def need(ok, msg):
    if not ok:
        raise ValueError(msg)


class XXH3:
    def __init__(self):
        try:
            import xxhash
            self.py = xxhash.xxh3_64()
        except ImportError:
            self.py = None
            dll = os.environ.get('AIMVAL_XXHASH_DLL')
            if not dll:
                for preset in ('dev', 'release'):
                    candidate = ROOT / 'build' / preset / 'apps/client/xxhash.dll'
                    if candidate.is_file():
                        dll = str(candidate)
                        break
            if not dll:
                raise RuntimeError('Install xxhash from tools/agents/requirements.txt or set AIMVAL_XXHASH_DLL')
            self.lib = ctypes.CDLL(dll)
            self.lib.XXH3_createState.restype = ctypes.c_void_p
            self.lib.XXH3_64bits_reset.argtypes = [ctypes.c_void_p]
            self.lib.XXH3_64bits_update.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_size_t]
            self.lib.XXH3_64bits_digest.argtypes = [ctypes.c_void_p]
            self.lib.XXH3_64bits_digest.restype = ctypes.c_uint64
            self.lib.XXH3_freeState.argtypes = [ctypes.c_void_p]
            self.state = self.lib.XXH3_createState()
            need(self.state and not self.lib.XXH3_64bits_reset(self.state), 'XXH3 initialization')

    def update(self, data):
        if self.py is not None:
            self.py.update(data)
        else:
            need(not self.lib.XXH3_64bits_update(self.state, data, len(data)), 'XXH3 update')

    def digest(self):
        return self.py.intdigest() if self.py is not None else self.lib.XXH3_64bits_digest(self.state)

    def __del__(self):
        if getattr(self, 'state', None):
            self.lib.XXH3_freeState(self.state)
            self.state = None


def xxh3_bytes(data):
    h = XXH3(); h.update(bytes(data)); return h.digest()


def canonical(obj):
    return json.dumps(obj, sort_keys=True, ensure_ascii=False, separators=(',', ':')).encode('utf-8')


def file_sha(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def mip_sizes(w, h):
    result = []
    while True:
        result.append((w, h))
        if w == h == 1:
            return result
        w, h = max(1, w // 2), max(1, h // 2)


def level_bytes(fmt, w, h):
    if fmt == 0: return w * h * 4
    need(fmt in (1, 2, 3, 4, 5), 'unsupported format')
    return ((w+3)//4)*((h+3)//4)*(8 if fmt in (3,4) else 16)


def role(name, srgb):
    name = name.lower().replace('\\', '/'); stem = Path(name).stem
    # Keep these in their original representation: the legacy renderer physically flips them.
    if name.startswith(('aim-viewmodel/gaia-vandal-white-', 'aim-viewmodel/damascus-karambit-')):
        return 'raw'
    if not srgb and (stem == 'normal' or stem.endswith(('-normal', '_normal', '-nrm', '-normalmap'))): return 'normal'
    if not srgb and (stem == 'orm' or stem.endswith(('-orm', '_orm', '-roughnessmap', '-metalnessmap'))): return 'orm'
    if srgb and (stem in ('albedo', 'color', 'arms', 'jett-wushu-arms') or stem.endswith(('-albedo','-color','_color')) or re.search(r'-\d+-map$',stem)): return 'color'
    return 'raw'


class Reader:
    def __init__(self, stream, size): self.f, self.size = stream, size
    def read(self, n):
        need(0 <= n <= self.size-self.f.tell(), 'read outside archive')
        b = self.f.read(n); need(len(b)==n, 'short read'); return b
    def skip(self, n):
        need(0 <= n <= self.size-self.f.tell(), 'seek outside archive'); self.f.seek(n, 1)
    def number(self, fmt): return struct.unpack('<'+fmt, self.read(struct.calcsize('<'+fmt)))
    def count(self, limit=1_000_000):
        n, = self.number('Q'); need(n<=limit, 'invalid count'); return n
    def name(self): return self.read(self.count(16384)).decode('utf-8', 'strict')
    def region(self):
        n, = self.number('Q'); offset = self.f.tell(); self.skip(n); return offset, n


def identity(path, policy, validate=False):
    need(policy in ('viewmodel','equipment'), 'unknown pack policy')
    size=path.stat().st_size
    need(36 < size <= MAX_PACK, 'unsupported pack length')
    with path.open('rb') as f:
        magic,version,key,payload,checksum=PACK_HEADER.unpack(f.read(PACK_HEADER.size))
        need(magic==b'AIMVALPK' and version==1 and payload==size-36, 'invalid pack header')
        if validate:
            h=XXH3();h.update(struct.pack('<Q',key))
            while b:=f.read(MIB):h.update(b)
            need(h.digest()==checksum, 'source checksum mismatch')
    return f'v{VERSION}-{policy}-{key:016x}-{checksum:016x}-{size}', checksum, size


def inventory(path, policy, validate=True):
    ident, checksum, size=identity(path,policy,validate)
    with path.open('rb') as f:
        f.seek(36);r=Reader(f,size)
        # The local 1P/equipment archive format stores meshes/motions in blobs.
        # Do not silently drop a scene table from other pack types.
        need(r.read(40)==bytes(40), 'nonempty scene tables not supported by material cache')
        for _ in range(r.count()):r.name();r.region()
        prefix_end=f.tell();need(prefix_end<=256*MIB,"non-texture prefix too large");images=[];seen=set()
        for _ in range(r.count(4096)):
            name=r.name();need(name and name not in seen,'duplicate or empty image name');seen.add(name)
            fmt,color,mips=r.number('BBQ');need(fmt<=5 and color<=1 and 1<=mips<=15,'invalid image descriptor')
            levels=[]
            for i in range(mips):
                w,h=r.number('II');offset,n=r.region()
                need(0<w<=16384 and 0<h<=16384 and n==level_bytes(fmt,w,h),'invalid mip data')
                if levels:need((w,h)==(max(1,levels[-1][0]//2),max(1,levels[-1][1]//2)),'bad mip chain')
                levels.append((w,h,offset,n))
            images.append((name,fmt,bool(color),levels))
        need(f.tell()==size,'trailing pack data')
    return ident,checksum,prefix_end,images


def atomic_bytes(path, data):
    path.parent.mkdir(parents=True,exist_ok=True)
    fd,temp=tempfile.mkstemp(prefix=path.name+'-',suffix='.tmp',dir=path.parent)
    try:
        with os.fdopen(fd,'wb') as f:
            f.write(data); f.flush(); os.fsync(f.fileno())
        os.replace(temp,path)
    finally:
        Path(temp).unlink(missing_ok=True)


def store(root, folder, ext, data):
    # Metadata is part of the block hash. Same bytes under different names share exactly one file.
    digest=hashlib.sha256(data).hexdigest();target=root/folder/(digest+ext)
    if target.exists():
        need(target.stat().st_size==len(data) and file_sha(target)==digest,'existing shared object corrupted')
        with target.open('rb') as f:
            for at in range(0,len(data),MIB):need(f.read(MIB)==data[at:at+MIB],'content address collision')
    else:
        atomic_bytes(target,data)
    return digest


def raw_block(path, fmt, srgb, levels):
    data=bytearray(BLOCK_HEADER.pack(b'AVTEX001',fmt,srgb,len(levels)))
    with path.open('rb') as f:
        for w,h,off,n in levels:
            f.seek(off);data.extend(LEVEL_HEADER.pack(w,h,n));data.extend(f.read(n))
    need(len(data)<=MAX_BLOCK,'image block too large');return bytes(data)


def unpack_block(data):
    magic,fmt,color,count=BLOCK_HEADER.unpack_from(data);need(magic==b'AVTEX001' and fmt<=5 and color<=1 and 1<=count<=15,'invalid block')
    offset=BLOCK_HEADER.size;levels=[]
    for _ in range(count):
        w,h,n=LEVEL_HEADER.unpack_from(data,offset);offset+=LEVEL_HEADER.size
        need(0<w<=16384 and 0<h<=16384 and n==level_bytes(fmt,w,h) and offset+n<=len(data),'invalid block mip')
        if levels:need((w,h)==(max(1,levels[-1][0]//2),max(1,levels[-1][1]//2)),'invalid block mip chain')
        levels.append((w,h,memoryview(data)[offset:offset+n]));offset+=n
    need(offset==len(data),'trailing block data');return fmt,bool(color),levels


def thin_pack(path, checksum, prefix_end):
    with path.open('rb') as f:f.seek(36);payload=f.read(prefix_end-36)+struct.pack('<Q',0)
    key=struct.pack('<Q',checksum);digest=xxh3_bytes(key+payload)
    return PACK_HEADER.pack(b'AIMVALPK',1,checksum,len(payload),digest)+payload


def manifest_file(root, ident): return root/'manifests'/(ident+'.json')

def valid_digest(d):return isinstance(d,str) and len(d)==64 and all(c in '0123456789abcdef' for c in d)


def verify(path, root, policy, source_verified=False):
    ident,checksum,source_size=identity(path,policy,not source_verified)
    envelope=json.loads(manifest_file(root,ident).read_bytes());body=envelope['manifest']
    need(envelope['sha256']==hashlib.sha256(canonical(body)).hexdigest() and body['id']==ident and body['version']==VERSION,'invalid manifest')
    thin=body['thin'];need(valid_digest(thin),'invalid thin hash')
    thin_file=root/'packs'/(thin+'.pack')
    need(thin_file.stat().st_size<=source_size and file_sha(thin_file)==thin,'thin pack integrity')
    with thin_file.open('rb') as f:
        magic,version,key,_,_=PACK_HEADER.unpack(f.read(36))
    need(magic==b'AIMVALPK' and version==1 and key==checksum,'thin source identity mismatch')
    need(not inventory(thin_file,policy,True)[3],'thin cache must not contain embedded images')
    seen=set()
    for image in body['images']:
        digest=image['block'];need(valid_digest(digest) and image['name'] not in seen,'invalid image reference');seen.add(image['name'])
        target=root/'blocks'/(digest+'.avtex');need(target.stat().st_size<=MAX_BLOCK,'oversized shared block');data=target.read_bytes()
        need(len(data)<=MAX_BLOCK and hashlib.sha256(data).hexdigest()==digest,'shared block integrity')
        unpack_block(data)
    return body


def cache_mode(root, mode):
    if mode not in ('dedup','bc7'):raise ValueError('invalid cache mode')
    mode_path=root/'recipe.json'
    data={'version':VERSION,'mode':mode,**({'legacy_material_policy':3} if mode=='bc7' else {})}
    if mode_path.exists():need(json.loads(mode_path.read_bytes())==data,'use separate cache root for another mode or recipe')
    else:atomic_bytes(mode_path,canonical(data))



def legacy_color_policy(manifest):
    # The legacy skin effect modules can sample the same image with a different color space,
    # and Kogitsune also reads the original alpha channel on CPU. Keep these shared inputs raw.
    if isinstance(manifest.get('primeKunai'), dict):
        return 'raw'
    skin = manifest.get('skin')
    skin = skin if isinstance(skin, dict) else {}
    materials = manifest.get('skinMaterials')
    legion = isinstance(materials, list) and len(materials) > 2 and isinstance(materials[2], dict) and materials[2].get('kuronamiMaps') == 'legion-edge'
    if any(isinstance(manifest.get(key), dict) for key in ('rogueLaser', 'solarstrideFx', 'naruKami')) or skin.get('id') in ('prelude-vandal', 'champions-2024-blade') or legion:
        return 'srgb-only'
    return 'all'


def shader_inputs(manifest):
    # A name such as "palette-color.png" can still be lookup data. Even a high
    # aggregate PSNR cannot establish that the shader selects the same values.
    pending = [manifest]
    protected = set()
    while pending:
        node = pending.pop()
        if isinstance(node, list):
            pending.extend(node)
        elif isinstance(node, dict):
            pending.extend(node.values())
            if 'gameShader' not in node:
                continue
            shader = node['gameShader']
            if not isinstance(shader, dict) or not isinstance(shader.get('textures', []), list):
                return None
            for binding in shader.get('textures', []):
                name = binding.get('picture') if isinstance(binding, dict) else None
                if not isinstance(name, str) or not name:
                    return None
                protected.add('aim-viewmodel/' + name)
    return protected


def pack_policy(path, policy):
    if policy != 'viewmodel':
        return 'all', set()
    stem = 'aim-viewmodel/' + path.stem
    target, effects = stem + '.json', stem + '.vfx.json'
    seen, protected = set(), set()
    constraint = 'raw'
    with path.open('rb') as f:
        f.seek(36)
        reader = Reader(f, path.stat().st_size)
        need(reader.read(40) == bytes(40), 'unsupported scene tables')
        for _ in range(reader.count()):
            name = reader.name()
            offset, length = reader.region()
            if name not in (target, effects):
                continue
            if name in seen or length > 16*MIB:
                return 'raw', set()
            seen.add(name)
            f.seek(offset)
            try:
                document = json.loads(reader.read(length))
            except (ValueError, RecursionError):
                return 'raw', set()
            if not isinstance(document, dict):
                return 'raw', set()
            if name == target:
                constraint = legacy_color_policy(document)
            else:
                # VFX masks may be named like ordinary material maps.
                textures = document.get('textures', [])
                if not isinstance(textures, list) or not all(isinstance(t, str) and t for t in textures):
                    return 'raw', set()
                protected.update('aim-viewmodel/' + t for t in textures)
            bindings = shader_inputs(document)
            if bindings is None:
                return 'raw', set()
            protected.update(bindings)
    if target in seen:
        return constraint, protected
    # Unknown pack metadata: retain original images rather than guessing their consumers.
    return 'raw', set()


# Codec-specific image cook supplied by the CLI. Keep raw fallback when validation fails.
def cook_pack(path, root, policy, mode='dedup', encoder=None, memo=None):
    path,root=Path(path).resolve(),Path(root).resolve()
    need(root!=path.parent and root not in path.parents and path.parent not in root.parents,'cache root must be separate from source folder')
    cache_mode(root,mode)
    ident,checksum,prefix_end,images=inventory(path,policy,True)
    if manifest_file(root,ident).exists():return verify(path,root,policy,True)
    thin=store(root,'packs','.pack',thin_pack(path,checksum,prefix_end))
    if memo is None:memo={}
    constraint,protected=pack_policy(path,policy) if mode=='bc7' else ('raw',set())
    result=[]
    for name,fmt,srgb,levels in images:
        raw=raw_block(path,fmt,srgb,levels)
        semantic=role(name,srgb)
        if name in protected or constraint=='raw' or (constraint=='srgb-only' and not srgb): semantic='raw'
        w,h,_,_=levels[0]
        if mode=='bc7' and encoder and fmt==0 and len(levels)==1 and semantic!='raw' and w%4==0 and h%4==0 and w>=4 and h>=4:
            cache_key=hashlib.sha256(raw).hexdigest()+':'+semantic
            block=memo.get(cache_key)
            if block is None:
                try:block=encoder(root,raw,semantic,name)
                except ValueError as exc:
                    print(f"{name}: optional BC7 rejected ({ascii(str(exc))}); source RGBA8 preserved",flush=True)
                    block=None
                if block is None:block=store(root,'blocks','.avtex',raw)
                memo[cache_key]=block
        else:block=store(root,'blocks','.avtex',raw)
        result.append({'name':name,'block':block})
    body={'version':VERSION,'id':ident,'thin':thin,'images':result}
    atomic_bytes(manifest_file(root,ident),canonical({'manifest':body,'sha256':hashlib.sha256(canonical(body)).hexdigest()}))
    return verify(path,root,policy,True)

def dds(w,h,fmt,mips,pixels):
    hdr=[0]*31
    flags=(0x81007 if fmt in (98,99) else 0x100f) | (0x20000 if mips>1 else 0)
    hdr[:7]=[124,flags,h,w,w*4 if fmt in (28,29) else len(pixels),0,mips]
    hdr[18:21]=[32,4,int.from_bytes(b'DX10','little')]
    hdr[26]=0x1000
    return b'DDS '+struct.pack('<31I5I',*hdr,fmt,3,0,1,0)+bytes(pixels)


def read_dds(path, fmt, dimensions):
    data=path.read_bytes()
    need(data[:4]==b'DDS ' and data[84:88]==b'DX10','expected DX10 DDS')
    h,w=struct.unpack_from('<II',data,12);mips,=struct.unpack_from('<I',data,28)
    code,dimension,_,array,_=struct.unpack_from('<5I',data,128)
    need((w,h,mips,code,dimension,array)==(*dimensions[0],len(dimensions),fmt,3,1),'DDS layout mismatch')
    at=148;levels=[]
    for w,h in dimensions:
        length=level_bytes(0 if fmt in (28,29) else 1,w,h)
        levels.append(memoryview(data)[at:at+length]);at+=length
    need(at==len(data),'DDS mip extent mismatch')
    return levels


def comparison(ref, bc, dim, semantic, index, srgb):
    from PIL import Image
    import numpy as np
    import io
    w,h=dim
    image=np.asarray(Image.open(io.BytesIO(dds(w,h,99 if srgb else 98,1,bc))).convert('RGBA'))
    reference=np.frombuffer(ref,dtype=np.uint8).reshape(h,w,4)
    sq=np.zeros(4,dtype=np.float64);coverage=0;angle=0.;angular_count=0;wide=0
    for y in range(0,h,64):
        a=reference[y:y+64].astype(np.float32)/255.;b=image[y:y+64].astype(np.float32)/255.
        sq+=np.sum((a-b)**2,axis=(0,1),dtype=np.float64)
        coverage+=int(np.sum(b[:,:,3]>=.5))-int(np.sum(a[:,:,3]>=.5))
        if semantic=='normal':
            v=a[:,:,:3]*2-1;u=b[:,:,:3]*2-1
            normv=np.linalg.norm(v,axis=2);normu=np.linalg.norm(u,axis=2)
            valid=(normv>.1)&(normu>.1)
            deg=np.degrees(np.arccos(np.clip(np.sum(v*u,axis=2)/np.maximum(normv*normu,1.e-8),-1,1)))[valid]
            angle+=float(deg.sum(dtype=np.float64));angular_count+=int(valid.sum());wide+=int((deg>5.).sum())
    def psnr(mse):return 100. if mse==0 else float(-10*np.log10(mse/(w*h)))
    rgb=psnr(float(sq[:3].mean()));channel=min(psnr(float(x)) for x in sq[:3]);alpha=psnr(float(sq[3]));coverage_fraction=abs(coverage)/(w*h)
    angle_mean=angle/max(1,angular_count);wide_fraction=wide/max(1,angular_count)
    ok=(rgb >= (40 if index==0 and semantic!='normal' else 36 if index==0 else 31)
        and channel >= (34 if index==0 else 27)
        and alpha >= (45 if index==0 else 38)
        and coverage_fraction <= max(1/(w*h),.002 if index==0 else .015)
        and (semantic!='normal' or (angle_mean <= (1.2 if index==0 else 3.) and wide_fraction <= (.02 if index==0 else .15))))
    return {'level':index,'rgb_psnr':round(rgb,3),'minimum_rgb_psnr':round(channel,3),'alpha_psnr':round(alpha,3),
            'alpha_coverage_delta_pp':round(coverage_fraction*100,5),'normal_mean_degrees':round(angle_mean,3),
            'normal_over5_percent':round(wide_fraction*100,3),'pass':bool(ok)}


def make_encoder(texconv, cpu=False):
    texconv=Path(texconv).resolve();need(texconv.is_file(),'texconv.exe is missing')
    tool_hash=file_sha(texconv)
    def encode(root,raw,semantic,name):
        fmt,srgb,levels=unpack_block(raw);w,h,pix=levels[0]
        recipe=hashlib.sha256(raw).hexdigest()+f'-{semantic}-{tool_hash[:16]}-nowic-bc7x-v{VERSION}'
        record=root/'encodes'/(recipe+'.json')
        if record.is_file():
            result=json.loads(record.read_bytes());block=result['block'];need(valid_digest(block),'invalid encoding record')
            target=root/'blocks'/(block+'.avtex');need(file_sha(target)==block,'encoded object missing or corrupt')
            return block
        started=time.perf_counter();dims=mip_sizes(w,h)
        with tempfile.TemporaryDirectory(prefix='texconv-',dir=root) as work:
            work=Path(work);src=work/'atlas.dds';src.write_bytes(dds(w,h,29 if srgb else 28,1,pix))
            ref_out=work/'reference';ref_out.mkdir();bc_out=work/'bc7';bc_out.mkdir()
            def run(dest,format):
                args=[str(texconv),'-nologo','-y','-dx10','-sepalpha','-nowic','-if',('BOX' if (w&(w-1))==0 and (h&(h-1))==0 else 'LINEAR'),'-m','0','-f',format,'-o',str(dest),str(src)]
                if format.startswith('BC7'):args[-1:-1]=['-bc','x']
                if cpu:args.insert(-1,'-nogpu')
                result=subprocess.run(args,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,check=False,
                    creationflags=getattr(subprocess,'BELOW_NORMAL_PRIORITY_CLASS',0))
                need(result.returncode==0,f'texconv exited {result.returncode}: '+result.stdout.decode(errors='replace')[-1000:].encode('ascii','backslashreplace').decode('ascii'))
                return dest/'atlas.dds'
            reference=read_dds(run(ref_out,'R8G8B8A8_UNORM_SRGB' if srgb else 'R8G8B8A8_UNORM'),29 if srgb else 28,dims)
            need(reference[0]==pix,'reference base pixels changed')
            compressed=read_dds(run(bc_out,'BC7_UNORM_SRGB' if srgb else 'BC7_UNORM'),99 if srgb else 98,dims)
            metrics=[comparison(ref,bc,dim,semantic,i,srgb) for i,(ref,bc,dim) in enumerate(zip(reference,compressed,dims))]
            good=all(x['pass'] for x in metrics)
            if good:
                encoded=bytearray(BLOCK_HEADER.pack(b'AVTEX001',1,srgb,len(dims)))
                for (width,height),b in zip(dims,compressed):encoded.extend(LEVEL_HEADER.pack(width,height,len(b)));encoded.extend(b)
                block=store(root,'blocks','.avtex',encoded)
            else:block=store(root,'blocks','.avtex',raw)
        elapsed=time.perf_counter()-started
        atomic_bytes(record,canonical({'block':block,'bc7':good,'metrics':metrics,'source_bytes':len(raw),'tool_sha256':tool_hash,'elapsed_seconds':elapsed}))
        print(f'{name}: {"BC7" if good else "RGBA8 fallback"}, {w}x{h}, {len(dims)} mips, {elapsed:.2f}s, base RGB {metrics[0]["rgb_psnr"]:.2f}dB alpha {metrics[0]["alpha_psnr"]:.2f}dB',flush=True)
        return block
    return encode


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--cache',type=Path,required=True,help='separate cache root')
    p.add_argument('--policy',choices=['viewmodel','equipment'],required=True)
    p.add_argument('--mode',choices=['bc7','dedup'],default='dedup')
    p.add_argument('--texconv',type=Path)
    p.add_argument('--cpu',action='store_true',help='use CPU compressor (slower)')
    p.add_argument('--verify',action='store_true')
    p.add_argument('packs',type=Path,nargs='+')
    args=p.parse_args();encoder=None
    if args.mode=='bc7' and not args.verify:
        if not args.texconv:p.error('BC7 cook requires --texconv')
        encoder=make_encoder(args.texconv,args.cpu)
    memo={};start=time.perf_counter();errors=0
    for path in args.packs:
        try:
            body=verify(path,args.cache,args.policy) if args.verify else cook_pack(path,args.cache,args.policy,args.mode,encoder,memo)
            print(f'{path.name}: {len(body["images"])} images, manifest verified',flush=True)
        except (ValueError,OSError) as exc:
            print(f'{path.name}: rejected ({exc})',flush=True);errors+=1
    print(f'{len(args.packs)-errors}/{len(args.packs)} packs, {time.perf_counter()-start:.2f}s',flush=True)
    return int(errors>0)


if __name__=='__main__':
    raise SystemExit(main())