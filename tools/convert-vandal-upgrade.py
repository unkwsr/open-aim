"""Import locally supplied Vandal models and ActorX tracks. Requires NumPy and Pillow."""

import argparse
from copy import deepcopy
from functools import lru_cache
from importlib.util import module_from_spec, spec_from_file_location
from pathlib import Path
import struct
import subprocess
import tempfile
import wave

import numpy as np
from PIL import Image, ImageChops


ROOT = Path(__file__).resolve().parents[1]
SITE = ROOT / 'app/site'
VIEW = SITE / 'aim-viewmodel'
ICONS = SITE / 'aim-ui/collection'
SOURCE_SPEC = spec_from_file_location('melee_converter', ROOT / 'tools/convert-holoflare.py')
SHARED = module_from_spec(SOURCE_SPEC)
SOURCE_SPEC.loader.exec_module(SHARED)
Pack, block, write_json = SHARED.Pack, SHARED.block, SHARED.write_json
inverse = np.linalg.inv
BASIS = np.array([[1, 0, 0], [0, 0, -1], [0, 1, 0]])
VANDAL_ANIMS = Path('Holoflare/anims/ShooterGame/Content/Equippables/Guns/Rifles/AK')
BASE_FP = 'FP_Core_AK_S0_'
BASE_GN = 'GN_Core_AK_S0_'
HOLO_FP = 'FP_Core_AK_SeaOfStars_'
HOLO_GN = 'GN_Core_AK_SeaOfStars_'


def require(ok, message):
    if not ok:
        raise ValueError(message)


def qmatrix(q):
    x, y, z, w = q
    return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)],
                     [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)],
                     [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])


def matrix(position=(0, 0, 0), quaternion=(0, 0, 0, 1), scale=(1, 1, 1)):
    result = np.eye(4)
    result[:3, :3] = qmatrix(quaternion) @ np.diag(scale)
    result[:3, 3] = position
    return result


def quat(m):
    # Compute rotation from the strongest quaternion component, including 180Р В Р’В Р вЂ™Р’В Р В Р вЂ Р В РІР‚С™Р Р†РІР‚С›РЎС›Р В Р’В Р Р†Р вЂљРІвЂћСћР В РІР‚в„ўР вЂ™Р’В° rotations.
    candidates = [m[0, 0]-m[1, 1]-m[2, 2], m[1, 1]-m[0, 0]-m[2, 2],
                  m[2, 2]-m[0, 0]-m[1, 1], np.trace(m)]
    i = int(np.argmax(candidates))
    x, y, z = m[2, 1]-m[1, 2], m[0, 2]-m[2, 0], m[1, 0]-m[0, 1]
    xy, xz, yz = m[0, 1]+m[1, 0], m[0, 2]+m[2, 0], m[1, 2]+m[2, 1]
    strongest = candidates[i]+1
    rows = [(strongest, xy, xz, x), (xy, strongest, yz, y), (xz, yz, strongest, z), (x, y, z, strongest)]
    return SHARED.norm(rows[i])


def bind(skeleton):
    local = [matrix(skeleton['t'][3*i:3*i+3], skeleton['q'][4*i:4*i+4])
             for i in range(len(skeleton['names']))]
    world = []
    for i, parent in enumerate(skeleton['parents']):
        world.append(local[i] if parent < 0 else world[parent] @ local[i])
    return local, world


@lru_cache(maxsize=None)
def actorx(path):
    data = path.read_bytes()
    chunks = {}
    cursor = 0
    while cursor < len(data):
        name, _, size, count = struct.unpack_from('<20siii', data, cursor)
        name = SHARED.cstring(name)
        cursor += 32
        require(size >= 0 and count >= 0 and cursor+size*count <= len(data) and name not in chunks, path.name)
        chunks[name] = (cursor, size, count)
        cursor += size*count
    offset, size, count = chunks['BONENAMES']
    require(size == 120, path.name)
    bones = [struct.unpack_from('<64siii', data, offset+i*size) for i in range(count)]
    names = [SHARED.cstring(row[0]) for row in bones]
    parents = np.array([row[3] for row in bones])
    offset, size, sequences = chunks['ANIMINFO']
    name, _, tracks, _, _, _, _, _, rate, first_bone, first_frame, frames = struct.unpack_from('<64s64s4i3f3i', data, offset)
    require(sequences == 1 and size == 168 and tracks == count and frames > 0 and rate > 0
            and first_bone == first_frame == 0 and len(set(names)) == count, path.name)
    offset, size, keys = chunks['ANIMKEYS']
    require(size == 32 and keys == frames*count, path.name)
    xyzq = np.frombuffer(data, dtype='<f4', offset=offset, count=keys*8).reshape(frames,count,8)[:,:,:7].copy()
    xyzq[:,parents>=0,6] *= -1
    xyzq[:,:,3:7] /= np.linalg.norm(xyzq[:,:,3:7], axis=2, keepdims=True)
    offset, size, keys = chunks['SCALEKEYS']
    require(size == 16 and keys == frames*count, path.name)
    scale = np.frombuffer(data,dtype='<f4',offset=offset,count=keys*4).reshape(frames,count,4)[:,:,:3]
    values = np.concatenate((xyzq,scale),axis=2)
    require(np.isfinite(values).all(), path.name)
    return names, parents, values, frames/rate


def clip(path, skeleton, reference=None):
    names, parents, values, duration = actorx(path)
    local, _ = bind(skeleton)
    output = np.empty((len(values), len(local), 10), dtype='<f4')
    for i, (name, parent) in enumerate(zip(skeleton['names'], skeleton['parents'])):
        if name not in names:
            output[:,i] = [*local[i][:3,3], *quat(local[i][:3,:3]), 1, 1, 1]
            continue
        j = names.index(name)
        require((None if parents[j] < 0 else names[parents[j]]) == (None if parent < 0 else skeleton['names'][parent]),
                f'Parent mismatch for {name} in {path.name}')
        output[:,i] = values[:,j]
        if name.startswith('SOS_') and reference is not None:
            # Apply the authored delta in parent coordinates around the model bind pose.
            ref_names, _, ref_values, _ = actorx(reference)
            rest = ref_values[0,ref_names.index(name)]
            change = local[i] @ inverse(matrix(rest[:3],rest[3:7]))
            for k, frame in enumerate(values[:,j]):
                pose = change @ matrix(frame[:3],frame[3:7])
                output[k,i,:7] = [*pose[:3,3], *quat(pose[:3,:3])]
    require(abs(np.dot(output[0,0,3:7],skeleton['q'][:4])) > .9999, f'Root basis in {path.name}')
    spec = dict(source=path.stem, rig='arms' if path.stem.startswith('FP_') else 'gun',
                format='trs32', bones=list(range(len(local))), hold=[], frames=len(values), duration=duration)
    return spec, output


def write_clip(pack, name, animation):
    spec, values = animation
    pack.add(name+'.anim', values.astype('<f4', copy=False).tobytes())
    return spec


class Model:
    def __init__(self, path, skeleton):
        self.path = path
        self.doc = SHARED.json_file(path/'vandal.gltf')
        self.nodes = self.doc['nodes']
        self.pairs = {child: i for i, node in enumerate(self.nodes) for child in node.get('children', [])}
        self.buffers = [(path/spec['uri']).read_bytes() for spec in self.doc['buffers']]
        require(all(len(data)==spec['byteLength'] for data,spec in zip(self.buffers,self.doc['buffers'])), path)
        self.world = lru_cache(maxsize=None)(self.world)
        self.parts = {n['mesh']:i for i,n in enumerate(self.nodes) if 'mesh' in n}
        self.skeleton = deepcopy(skeleton)
        self.index = {name:i for i,name in enumerate(skeleton['names'])}
        _, world_bind = bind(skeleton)
        body_skin = self.doc['skins'][self.nodes[self.parts[0]]['skin']]
        for index in body_skin['joints']:
            name = self.nodes[index]['name']
            transform = self.canonical_world(index)
            if name in self.index:
                if name in ('Root','Bullet','Charging_Handle','Magazine_Main','Magazine_Extra','Muzzle','Reflex'):
                    require(np.linalg.norm(transform[:3,3]-world_bind[self.index[name]][:3,3]) < .02,
                            f'Model socket disagrees with Vandal rig: {name}')
                continue
            parent = self.index[self.nodes[self.pairs[index]]['name']]
            local = inverse(world_bind[parent]) @ transform
            self.index[name] = len(world_bind)
            world_bind.append(transform)
            self.skeleton['names'].append(name)
            self.skeleton['parents'].append(parent)
            self.skeleton['t'].extend(local[:3,3].tolist())
            self.skeleton['q'].extend(quat(local[:3,:3]))
        self.bind = world_bind
        self.texture_cache = {}

    def world(self, index):
        node = self.nodes[index]
        local = matrix(node.get('translation',(0,0,0)), SHARED.norm(node.get('rotation',(0,0,0,1))),
                       node.get('scale',(1,1,1)))
        return self.world(self.pairs[index]) @ local if index in self.pairs else local

    def canonical_world(self, index):
        world = self.world(index).copy()
        world[:3,:3] = BASIS @ world[:3,:3]
        world[:3,3] = BASIS @ world[:3,3]*100
        return world

    def accessor(self,index):
        spec = self.doc['accessors'][index]
        view = self.doc['bufferViews'][spec['bufferView']]
        data = self.buffers[view['buffer']]
        dtype = np.dtype({5121:'u1',5123:'<u2',5125:'<u4',5126:'<f4'}[spec['componentType']])
        width = {'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}[spec['type']]
        stride = view.get('byteStride',width*dtype.itemsize)
        start = spec.get('byteOffset',0)
        require('sparse' not in spec and not spec.get('normalized') and stride >= width*dtype.itemsize
                and start+(spec['count']-1)*stride+width*dtype.itemsize <= view['byteLength'], f'Accessor {index}')
        return np.ndarray((spec['count'],width),dtype,buffer=data,offset=start+view.get('byteOffset',0),
                          strides=(stride,dtype.itemsize))

    def mesh(self, parts, magazine=None):
        optic = parts==(3,)
        socket = inverse(self.bind[self.index['Reflex']]) if optic else None
        optic_names = SHARED.json_file(SITE/'aim-ads/reflex/reddot.json')['device']['bones']['names'] if optic else None
        pos, normal, uv, joints, weights, faces = [], [], [], [], [], []
        groups, start, count = [], 0, 0
        for part in parts:
            node_id = self.parts[part]
            node = self.nodes[node_id]
            skin = self.doc['skins'][node['skin']] if 'skin' in node else None
            transform = np.eye(4) if skin else self.world(node_id)
            if skin:
                inverse_binds = self.accessor(skin['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1)
                require(max(np.max(np.abs(self.world(i)@b-np.eye(4))) for i,b in zip(skin['joints'],inverse_binds)) < 1e-4,
                        'Expected skinned geometry in glTF world bind space')
            for primitive in self.doc['meshes'][part]['primitives']:
                material = primitive['material']
                material_name = self.doc['materials'][material]['name']
                if material_name == 'Tritium_MI' or material_name.startswith('Effect_'):
                    continue
                attrs = {key:self.accessor(index) for key,index in primitive['attributes'].items()
                         if key in ('POSITION','NORMAL','TEXCOORD_0','JOINTS_0','WEIGHTS_0')}
                p = (attrs['POSITION'] @ transform[:3,:3].T + transform[:3,3]) @ BASIS.T * 100
                n = attrs['NORMAL'] @ inverse(transform[:3,:3]) @ BASIS.T
                rigid = {1:'Bullet',2:magazine}.get(part)
                if optic:
                    p = p @ socket[:3,:3].T + socket[:3,3]
                    n = n @ socket[:3,:3].T
                if part==2 and magazine=='Magazine_Extra':
                    swap = self.bind[self.index['Magazine_Extra']] @ inverse(self.bind[self.index['Magazine_Main']])
                    p = p @ swap[:3,:3].T + swap[:3,3]
                    n = n @ swap[:3,:3].T
                if rigid:
                    idx = np.zeros((len(p),4),dtype='u1')
                    idx[:,0] = self.index[rigid]
                    quant = np.zeros_like(idx)
                    quant[:,0] = 255
                else:
                    lookup = [(optic_names.index(self.nodes[j]['name']) if optic else self.index[self.nodes[j]['name']])
                              for j in skin['joints']]
                    idx = np.array(lookup,dtype='u1')[attrs['JOINTS_0']]
                    w = attrs['WEIGHTS_0']
                    require(np.all(w>=0) and np.all(w.sum(1)>0), 'Invalid skin weights')
                    quant = np.rint(w/w.sum(1,keepdims=True)*255).astype('i2')
                    quant[np.arange(len(p)),np.argmax(w,axis=1)] += 255-quant.sum(1)
                tri = self.accessor(primitive['indices']).ravel()
                require(tri.size%3==0 and tri.max()<len(p) and count+len(p)<=65536, 'Invalid 16-bit index buffer')
                pos.append(p)
                normal.append(n/np.linalg.norm(n,axis=1,keepdims=True))
                uv.append(attrs['TEXCOORD_0'])
                joints.append(idx)
                weights.append(quant)
                faces.append(tri.astype('i4')+count)
                groups.append(dict(start=start,count=tri.size,materialIndex=material))
                start += tri.size
                count += len(p)
        arrays = (pos,normal,uv,joints,weights,faces)
        data = b''.join(np.concatenate(a).astype(dtype).tobytes() for a,dtype in zip(arrays,('<f4','<f4','<f4','u1','u1','<u2')))
        require(len(data)==40*count+2*start, 'SoA block size')
        return dict(verts=count,tris=start//3,groups=groups),data

    def uri(self, texture):
        if texture is None:
            return None
        image = self.doc['textures'][texture['index']]['source']
        return self.path/self.doc['images'][image]['uri']

    def materials(self, out, stem):
        specs = []
        for mid,material in enumerate(self.doc['materials']):
            pbr = material.get('pbrMetallicRoughness',{})
            factor = pbr.get('baseColorFactor',[1,1,1,1])
            alpha = material.get('alphaMode','OPAQUE')
            color = self.uri(pbr.get('baseColorTexture'))
            normal = self.uri(material.get('normalTexture'))
            mrs = self.uri(pbr.get('metallicRoughnessTexture'))
            aem = self.uri(material.get('emissiveTexture'))
            if color and aem is None:
                mask = color.with_name(color.stem.removesuffix('_DF').removesuffix('_Gradient')+'_AEM.png')
                aem = mask if mask.exists() else None
            prefix = stem if mid==0 else f'{stem}-material-{mid}'
            maps = dict(map=None,normalMap=None,emissiveMap=None,aoMap=None,roughnessMap=None,metalnessMap=None)
            emissive = [0,0,0]

            def save(kind,image,key):
                if key not in self.texture_cache:
                    file = f'{prefix}-{kind}.png'
                    image.save(out/file,optimize=True)
                    self.texture_cache[key] = file
                return self.texture_cache[key]

            if color:
                image = Image.open(color).convert('RGBA')
                if color.stem.endswith('_Gradient'):
                    baked = Image.open(color.with_name(color.stem.removesuffix('_Gradient')+'_DF.png')).convert('RGB')
                    mask = Image.open(aem).getchannel('B')
                    ramp = np.asarray(image)[image.height//2,:,:3]
                    gradient = Image.fromarray(ramp[np.round(np.asarray(mask).astype('f4')*(len(ramp)-1)/255).astype('i4')])
                    image = Image.composite(gradient,baked,mask)
                maps['map'] = save('color',image,color)
            if normal:
                maps['normalMap'] = save('normal',Image.open(normal).convert('RGB'),normal)
            if aem and aem.stem.endswith('_LUT'):
                maps['emissiveMap'] = save('emissive',Image.open(aem).convert('RGB'),aem)
                emissive = [1,1,1]
            elif aem and stem=='holo-meridian' and mid==0:
                # G marks emissive areas. B selects a colour from the authored strip.
                mask = Image.open(aem)
                lut = Image.open(self.path/'SeaOfStars_Emissive_LUT.png').convert('RGB')
                ramp = np.asarray(lut)[lut.height//2]
                selectors = np.round(np.asarray(mask.getchannel('B')).astype('f4')*(len(ramp)-1)/255).astype('i4')
                glow = ImageChops.multiply(Image.fromarray(ramp[selectors]),mask.getchannel('G').convert('RGB'))
                maps['emissiveMap'] = save('emissive',glow,(aem,'emissive'))
                emissive = [.85,.85,.85]
            if mrs and not mrs.stem.endswith('_MSK'):
                surface = Image.open(mrs)
                ao = Image.open(aem).getchannel('R').resize(surface.size) if aem and aem.stem.endswith('_AEM') else Image.new('L',surface.size,255)
                orm = Image.merge('RGB',(ao,surface.getchannel('G'),surface.getchannel('R')))
                maps['aoMap'] = maps['roughnessMap'] = maps['metalnessMap'] = save('orm',orm,mrs)
            specs.append(dict(name=material['name'],baseColorFactor=factor,emissiveFactor=emissive,
                              materialMaps=maps,alphaMode=alpha,alphaCutoff=.45 if alpha=='MASK' else 0,
                              metalness=pbr.get('metallicFactor',1 if maps['metalnessMap'] else 0),
                              roughness=pbr.get('roughnessFactor',1 if maps['roughnessMap'] else .55),
                              normalScale=1,normalScaleY=-1,doubleSided=material.get('doubleSided',False)))
            if mid == 0:
                # Keep the new rifle bodies readable under the first-person lighting.
                specs[-1].update(albedoLift=.58, albedoFloor=.008)
        return specs


def pose_array(skeleton):
    n = len(skeleton['names'])
    return np.concatenate((np.array(skeleton['t']).reshape(n,3), np.array(skeleton['q']).reshape(n,4),
                           np.ones((n,3))),axis=1)[None,:,:]


def mesh_arrays(data, size):
    layout = (('<f4',3),('<f4',3),('<f4',2),('u1',4),('u1',4))
    offset = 0
    attributes = []
    for dtype, width in layout:
        array = np.frombuffer(data,dtype=dtype,offset=offset,count=size*width).reshape(size,width)
        attributes.append(array)
        offset += array.nbytes
    return attributes, np.frombuffer(data,dtype='<u2',offset=offset).reshape(-1,3)


def rigid_faces(attributes, triangles, bone):
    joints, weights = attributes[-2:]
    influence = np.where(joints==bone,weights,0).sum(axis=1)
    require(np.all((influence==0)|(influence==255)), f'Bone {bone} shares weights with another part')
    rigid = influence[triangles]==255
    require(np.all(rigid.any(axis=1)==rigid.all(axis=1)), f'Bone {bone} shares triangles with another part')
    require(rigid.any(), f'No geometry for bone {bone}')
    return rigid.all(axis=1)


def primordium_magazines(out, stem):
    manifest,data = SHARED.load_pack(VIEW/stem)
    if 'magazineSpare' in manifest:
        require('magazine' in manifest, f'{stem}: missing main magazine')
        (out/(stem+'.bin')).write_bytes(data)
        write_json(out/(stem+'.json'),manifest)
        return
    gun = manifest['gun']
    skeleton = gun['skeleton']
    main = skeleton['names'].index('Magazine_Main')
    extra = skeleton['names'].index('Magazine_Extra')
    attributes,triangles = mesh_arrays(block(manifest,data,'gun.mesh'),gun['verts'])
    magazine = rigid_faces(attributes,triangles,main)
    _,world = bind(skeleton)
    spare_transform = world[extra] @ inverse(world[main])

    def extract(mask, spare=False):
        used,indices = np.unique(triangles[mask],return_inverse=True)
        pos,normals,uv,joints,weights = (array[used] for array in attributes)
        if spare:
            rotation = spare_transform[:3,:3]
            pos = pos @ rotation.T + spare_transform[:3,3]
            normals = normals @ rotation.T
            joints[joints==main] = extra
        groups = []
        start = 0
        for group in gun['groups']:
            first = group['start']//3
            end = first + group['count']//3
            count = 3*int(mask[first:end].sum())
            if count:
                groups.append(dict(group,start=start,count=count))
                start += count
        require(start==indices.size, f'{stem}: inconsistent material groups')
        mesh = dict(verts=len(used),tris=indices.size//3,groups=groups)
        packed = zip((pos,normals,uv,joints,weights,indices),('<f4','<f4','<f4','u1','u1','<u2'))
        return mesh,b''.join(array.astype(dtype,copy=False).tobytes() for array,dtype in packed)

    gun_layout,gun_data = extract(~magazine)
    manifest['magazine'],main_data = extract(magazine)
    manifest['magazineSpare'],extra_data = extract(magazine,spare=True)
    gun.update(gun_layout)
    pack = Pack()
    for name in manifest['offsets']:
        pack.add(name,gun_data if name=='gun.mesh' else block(manifest,data,name))
    pack.add('magazine.mesh',main_data)
    pack.add('magazineSpare.mesh',extra_data)
    pack.save(out/stem,manifest)


def meridian_reload(gun, cosmetic_source, reference, mechanical_source):
    spec, keys = clip(cosmetic_source, gun, reference)
    mechanical_spec, mechanical = clip(mechanical_source, gun, reference)
    require(spec['frames'] == mechanical_spec['frames'] and abs(spec['duration'] - mechanical_spec['duration']) < 1e-5,
            'Meridian reload layers use different clocks')
    handle = gun['names'].index('Charging_Handle')
    keys[:,handle] = mechanical[:,handle]

    names, parents, source, _ = actorx(cosmetic_source)
    ref_names, _, ref, _ = actorx(reference)
    bind_local, _ = bind(gun)
    root = gun['names'].index('Root')
    root_reference = ref[0,ref_names.index('Root'),3:7]
    require(abs(np.dot(root_reference,gun['q'][4*root:4*root+4])) > .9999,
            'Meridian animated parts need the canonical Root basis')
    for name in ('SOS_Battery','SOS_Rear_Panel','SOS_Clapper'):
        idx, track = gun['names'].index(name), names.index(name)
        require(gun['parents'][idx] == root and names[parents[track]] == 'Root', name)
        rest = ref[0,ref_names.index(name)]
        target = bind_local[idx]
        # ActorX translates and rotates these parts in the weapon Root's axes.
        # Blender's bone-local basis differs, so apply the delta on the parent side.
        keys[:,idx,:3] = source[:,track,:3] - rest[:3] + target[:3,3]
        for frame,row in enumerate(source[:,track]):
            keys[frame,idx,3:7] = quat(qmatrix(row[3:7]) @ qmatrix(rest[3:7]).T @ target[:3,:3])

    battery = gun['names'].index('SOS_Battery')
    # The export jumps to an offscreen pose for the spent battery, then swaps
    # to the replacement. Its rigid triangles can be hidden through the gap.
    keys[25:39,battery,7:10] = 0
    spec['stepFrames'] = {str(battery):[25,39]}
    return spec, keys


def animation_set(base, custom, arms, gun, level):
    holo = 'SOS_Battery' in gun['names']
    reference = custom/(HOLO_GN+'Fire_Cosmetic.psa') if holo else None
    arm_sources = {'armsIdle':'IdlePose','armsFire':'Fire','armsWalk':'WalkAdd','armsAds':'AltIdlePose',
                   'armsReload':'Reload','armsInspect':'Inspect'}
    result = {}
    for key,suffix in arm_sources.items():
        path = custom/(HOLO_FP+suffix+'.psa') if level==2 and suffix in ('Reload','Inspect') else base/(BASE_FP+suffix+'.psa')
        result[key] = clip(path,arms)
    gun_fire = custom/(HOLO_GN+'Fire_Cosmetic.psa') if level==2 else base/(BASE_GN+'Fire.psa')
    result['gunFire'] = clip(gun_fire,gun,reference)
    if level==2:
        result['gunReload'] = meridian_reload(gun, custom/(HOLO_GN+'Reload_Cosmetic.psa'), reference,
                                              custom/'GN_Core_AK_HypeBeast_Reload.psa')
    else:
        spec, keys = clip(base/(BASE_GN+'Reload.psa'),gun,reference)
        result['gunReload'] = (dict(spec, spareWindow=[9/60,81/60]), keys)
    result['gunIdle'] = (dict(source='Vandal model bind',rig='gun',format='trs32',bones=list(range(len(gun['names']))),
                              hold=[],frames=1,duration=1/60),pose_array(gun))
    return result


def write_equip(out, base, custom, arms, gun=None, level=1):
    pack = Pack()
    model = gun is not None
    if level==2:
        arm_path = custom/(HOLO_FP+'Equip.psa')
        gun_path = custom/(HOLO_GN+'Equip_Cosmetic.psa')
    else:
        arm_path = base/(BASE_FP+'Equip.psa')
        gun_path = base/(BASE_GN+'Equip.psa')
    manifest = dict(readySeconds=1,fastPack='ak-s0.equipfast')
    arms_spec = write_clip(pack,'arms',clip(arm_path,arms))
    gun_spec = write_clip(pack,'gun',clip(gun_path,gun,custom/(HOLO_GN+'Fire_Cosmetic.psa'))) if model else None
    # The base arm export is sparsely sampled; both durations remain on the
    # montage clock. Interpolation does not change the cue timestamps.
    manifest['arms'] = dict(arms_spec, rate=1, blendOut=.16)
    if gun_spec:
        manifest['gun'] = dict(gun_spec,rate=1,blendOut=.16)
    pack.save(out,manifest)


def write_model(out, assets, base, custom, template, template_bytes, stem):
    model = Model(assets,template['gun']['skeleton'])
    pack = Pack()
    materials = model.materials(out,stem)
    manifest = {key:template[key] for key in ('toViewQuat','camera','attach','arms')}
    manifest['skinMaterials'] = materials
    manifest['skin'] = {'id':stem}
    manifest['vandalMotion'] = dict(reloadSeconds=2.5, inspectBlendIn=.22, inspectBlendOut=.18, integratedSight=True)
    manifest['gun'], data = model.mesh((0,1))
    manifest['gun'].update(skeleton=model.skeleton,texture=materials[0]['materialMaps']['map'])
    pack.add('gun.mesh',data)
    manifest['optic'], data = model.mesh((3,))
    pack.add('optic.mesh',data)
    pack.add('arms.mesh',block(template,template_bytes,'arms.mesh'))
    for key,bone in [('magazine','Magazine_Main'),('magazineSpare','Magazine_Extra')]:
        manifest[key],data = model.mesh((2,),bone)
        pack.add(key+'.mesh',data)
    arms = manifest['arms']['skeleton']
    layout = animation_set(base,custom,arms,model.skeleton,1)
    manifest['anims'] = {name:write_clip(pack,name,animation) for name,animation in layout.items()}
    write_equip(out/(stem+'.equip'),base,custom,arms,model.skeleton)
    if stem=='holo-meridian':
        attributes,triangles = mesh_arrays(block(dict(offsets=pack.offsets),pack.data,'gun.mesh'),manifest['gun']['verts'])
        rigid_faces(attributes,triangles,model.skeleton['names'].index('SOS_Battery'))
        manifest['vandalMotion']['strap'] = ['SOS_Rope_Anchor','SOS_Rope_03','SOS_Rope_06','SOS_Rope_Base']
        upgraded = deepcopy(manifest)
        upgraded['skin']['id'] = 'holo-meridian-level-2'
        upgraded['vandalMotion']['cosmeticReload'] = True
        special = animation_set(base,custom,arms,model.skeleton,2)
        for key in ('armsReload','gunReload','gunFire','armsInspect'):
            spec = write_clip(pack,key+'Level2',special[key])
            upgraded['anims'][key] = dict(spec,block=key+'Level2.anim')
        upgraded['offsets'] = pack.offsets
        write_json(out/'holo-meridian-level-2.json',upgraded)
        write_equip(out/'holo-meridian-level-2.equip',base,custom,arms,model.skeleton,2)
    pack.save(out/stem,manifest)
    return layout


def write_shared(out, base, custom, template, clips):
    pack = Pack()
    arms, gun = (template[rig]['skeleton']['names'] for rig in ('arms','gun'))
    specs = {}
    for key,(spec,values) in clips.items():
        if key=='gunIdle':
            continue
        spec = dict(spec,bones=arms if spec['rig']=='arms' else gun)
        specs[key] = write_clip(pack,key,(spec,values))
    pack.save(out/'vandal-s0.motions',dict(anims=specs))
    equip = Pack()
    arm_spec = write_clip(equip,'arms',clip(base/(BASE_FP+'Equip.psa'),template['arms']['skeleton']))
    gun_spec,gun_keys = clip(base/(BASE_GN+'Equip.psa'),template['gun']['skeleton'])
    handle = gun.index('Charging_Handle')
    # Apply the handle travel around each existing skin's own bind grip.
    gun_spec = dict(gun_spec,bones=['Charging_Handle'],relative=True)
    write_clip(equip,'gun',(gun_spec,gun_keys[:,handle:handle+1]))
    equip.save(out/'vandal-s0.equip',dict(readySeconds=1,fastPack='ak-s0.equipfast',
               arms=dict(arm_spec,rate=1,blendOut=.16),gun=dict(gun_spec,rate=1,blendOut=.16)))
    fast_pack = Pack()
    fast = write_clip(fast_pack,'arms',clip(base/(BASE_FP+'EquipFast.psa'),template['arms']['skeleton']))
    fast_pack.save(out/'ak-s0.equipfast',dict(readySeconds=.45,montage='FP_Core_AK_S0_EquipFast_Montage',
                                           montageSeconds=fast['duration'],arms=dict(fast,rate=.85,blendOut=.2)))


def graph_delta(values, ref, parents):
    local = values[:,:,:7]
    world = np.empty((*local.shape[:2],3,3))
    neutral = np.empty((len(parents),3,3))
    for i,parent in enumerate(parents):
        world[:,i] = np.array([qmatrix(q) for q in local[:,i,3:7]])
        neutral[i] = qmatrix(ref[i,3:7])
        if parent>=0:
            world[:,i] = world[:,parent] @ world[:,i]
            neutral[i] = neutral[parent] @ neutral[i]
    delta = world @ neutral.transpose(0,2,1)
    quaternions = np.array([quat(rotation) for rotation in delta.reshape(-1,3,3)]).reshape(*local.shape[:2],4)
    quaternions *= np.where(quaternions[:,:,3:4]<0,-1,1)
    return np.concatenate((local[:,:,:3]-ref[None,:,:3],quaternions),axis=2)


def update_fp_graph(base, source=None, out=None):
    source = source or SITE/'aim-ads/viewmodel.fpgraph.f955f486d1'
    out = out or source
    previous,data = SHARED.load_pack(source)
    candidates = {name:name for name in previous['clips'] if name.startswith(BASE_FP)}
    for suffix in ('JumpAdd','JumpLandAdd','RunAdd','WalkAdd'):
        candidates['FP_Core_Burst_S0_'+suffix] = BASE_FP+suffix
    for direction in 'ENSW':
        candidates['FP_Core_Carbine_S0_Aim'+direction] = BASE_FP+'Aim'+direction
    pack = Pack()
    manifest = deepcopy(previous)
    manifest['clips'] = {}
    for key, spec in previous['clips'].items():
        source_name = candidates.get(key, key)
        file = base/(source_name+'.psa')
        if not file.exists():
            manifest['clips'][key] = spec
            for ext in ('.anim','.hold','.scale'):
                if key+ext in previous['offsets']:
                    pack.add(key+ext,block(previous,data,key+ext))
            continue
        names,parents,values,duration = actorx(file)
        neutral_name = 'AltIdlePose' if source_name.startswith(BASE_FP+'Alt') else 'IdlePose'
        ref_names,ref_parents,ref,_ = actorx(base/(BASE_FP+neutral_name+'.psa'))
        require(names==ref_names and np.array_equal(parents,ref_parents), file.name)
        delta = graph_delta(values,ref[0],parents)
        t_scale,q_scale = manifest['tScale'],manifest['qScale']
        multiplier = [t_scale]*3+[q_scale]*4
        encoded = np.rint(delta*multiplier)
        require(np.max(np.abs(encoded))<=32767, 'Graph additive overflow')
        varies = np.any(encoded!=encoded[0:1],axis=(0,2))
        anim = np.flatnonzero(varies)
        hold = np.flatnonzero(~varies)
        pack.add(key+'.anim',encoded[:,anim].astype('<i2').tobytes())
        pack.add(key+'.hold',delta[0,hold].astype('<f4').tobytes())
        fields = dict(spec,bones=[names[i] for i in anim],hold=[names[i] for i in hold],frames=len(values),duration=duration)
        # Graph samples absolute non-unit scale only for additional helper bones.
        scale_names = fields.get('scaleBones',[])
        if scale_names:
            pack.add(key+'.scale',values[:,[names.index(n) for n in scale_names],7:10].astype('<f4').tobytes())
        manifest['clips'][key] = dict(fields,source=source_name)

    pack.save(out,manifest)


def icon(src,dst):
    with Image.open(src) as image:
        image = image.convert('RGBA')
        image.thumbnail((560,320),Image.Resampling.LANCZOS)
        image.save(dst,quality=91,method=6)


def validate_pack(stem):
    manifest,data = SHARED.load_pack(stem)
    end = 0
    for key, (off,size) in sorted(manifest['offsets'].items(),key=lambda item:item[1][0]):
        require(off%4==0 and off==end+(-end%4) and not any(data[end:off]) and off+size<=len(data), f'{stem.name}: {key}')
        end = off+size
    require(end==len(data), f'{stem.name}: trailing bytes')
    for key in ('gun','arms','magazine','magazineSpare','optic'):
        mesh = manifest.get(key)
        if mesh and 'verts' in mesh:
            size = manifest['offsets'][key+'.mesh'][1]
            require(size==40*mesh['verts']+6*mesh['tris'],f'{stem.name}: {key} size')
            if key=='arms':
                continue
            b = block(manifest,data,key+'.mesh')
            joints = np.frombuffer(b,dtype='u1',offset=32*mesh['verts'],count=4*mesh['verts'])
            weights = np.frombuffer(b,dtype='u1',offset=36*mesh['verts'],count=4*mesh['verts']).reshape(-1,4)
            limit = 7 if key=='optic' else len(manifest['gun']['skeleton']['names'])
            require(np.all(weights.sum(1)==255) and joints.max()<limit,key)
    for key,spec in manifest.get('clips',{}).items():
        if 'absolute' in spec:
            continue
        for suffix,size in (('.anim',14*spec['frames']*len(spec['bones'])),
                            ('.hold',28*len(spec['hold'])),
                            ('.scale',12*spec['frames']*len(spec.get('scaleBones',[])))):
            if size or key+suffix in manifest['offsets']:
                require(manifest['offsets'][key+suffix][1]==size,f'{stem.name}: {key}{suffix} size')
    clips = manifest.get('anims',{}) | {key:manifest[key] for key in ('arms','gun') if manifest.get(key,{}).get('format')=='trs32'}
    for k,spec in clips.items():
        stride = 40 if spec.get('format')=='trs32' else 28
        require(manifest['offsets'][spec.get('block',k+'.anim')][1]==stride*spec['frames']*len(spec['bones']),f'{stem.name}: {k} track size')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path,help='Local ValorantModels directory')
    parser.add_argument('--site',type=Path,default=SITE)
    parser.add_argument('--ffmpeg',default='ffmpeg')
    args = parser.parse_args()
    args.site.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='vandal-',dir=args.site.parent) as temp:
        build_site = Path(temp)
        build(build_site,args.source,args.ffmpeg)
        files = sorted((p for p in build_site.rglob('*') if p.is_file()),key=lambda p:p.suffix=='.json')
        for path in files:
            target = args.site/path.relative_to(build_site)
            target.parent.mkdir(parents=True,exist_ok=True)
            if not target.exists() or path.read_bytes()!=target.read_bytes():
                path.replace(target)
    print('Vandal packs, both Holo Meridian levels, animation graph, UI and action audio verified.')


def build(site, source, ffmpeg):
    out,icons = site/'aim-viewmodel',site/'aim-ui/collection'
    out.mkdir(parents=True,exist_ok=True)
    icons.mkdir(parents=True,exist_ok=True)
    # The older RGX pack carries the same arm bind and original 13-bone Vandal rig.
    template,template_bytes = SHARED.load_pack(VIEW/'viewmodel')
    base,custom = (source/VANDAL_ANIMS/'S0/1P/Anims',source/VANDAL_ANIMS/'SeaOfStars/Anims')
    sources = [('default-vandal','S0_Model'),('black-market-vandal','BlackMarket/Model'),('holo-meridian','Holoflare/Meridian')]
    for stem,directory in sources:
        clips = write_model(out,source/directory,base,custom,template,template_bytes,stem)
        validate_pack(out/stem)
        validate_pack(out/(stem+'.equip'))
        if stem=='default-vandal':
            write_shared(out,base,custom,template,clips)
    for stem in ('primordium-vandal','primordium-vandal-cobalt'):
        primordium_magazines(out,stem)
        validate_pack(out/stem)
    for name in ('vandal-s0.motions','vandal-s0.equip','ak-s0.equipfast','holo-meridian-level-2.equip'):
        validate_pack(out/name)
    # The two Meridian manifests share one physical model binary.
    upgraded = SHARED.json_file(out/'holo-meridian-level-2.json')
    for key,spec in upgraded['anims'].items():
        start,size = upgraded['offsets'][spec.get('block',key+'.anim')]
        require(start+size <= (out/'holo-meridian.bin').stat().st_size and size==40*spec['frames']*len(spec['bones']),key)
    ads = site/'aim-ads'
    ads.mkdir(exist_ok=True)
    graph = ads/'viewmodel.fpgraph.f955f486d1'
    update_fp_graph(base,out=graph)
    validate_pack(graph)
    media = custom/'images + sfx'
    icon(source/'BlackMarket/Model/black-market-vandal-displayicon.png',icons/'vandal--black-market-vandal.webp')
    for suffix in ('','-level-2'):
        icon(media/'images/holo-meridian-vandal-displayicon.png',icons/f'vandal--holo-meridian{suffix}.webp')
    icon(media/'images/holo-meridian-vandal-standard-swatch.png',icons/'vandal--holo-meridian-swatch.webp')
    write_audio(site,media/'sfx',ffmpeg)


def mix(ffmpeg, folder, prefix, output, layers):
    command = [ffmpeg,'-nostdin','-hide_banner','-loglevel','error','-y']
    filters = []
    for i,(name,offset,gain) in enumerate(layers):
        file = folder/(prefix+name+'.wav')
        require(file.is_file(),file.name)
        command.extend(['-i',str(file)])
        filters.append(f'[{i}:a]aresample=48000,aformat=channel_layouts=stereo,silenceremove=start_periods=1:start_duration=0.005:start_threshold=-52dB:detection=rms:window=0.005,volume={gain},adelay={round(offset*1000)}:all=1[a{i}]')
    filters.append(''.join(f'[a{i}]' for i in range(len(layers)))+f'amix=inputs={len(layers)}:normalize=0,alimiter=limit=0.85:level=0:latency=1[out]')
    subprocess.run([*command,'-filter_complex',';'.join(filters),'-map','[out]','-c:a','pcm_s16le',str(output)],check=True)


def accent_lead(file):
    with wave.open(str(file),'rb') as sound:
        require(sound.getsampwidth()==2, f'Expected PCM16 audio: {file.name}')
        samples = np.frombuffer(sound.readframes(sound.getnframes()),dtype='<i2').astype('f4')/32768
        width = max(1,round(sound.getframerate()*.005))*sound.getnchannels()
    blocks = samples[:len(samples)//width*width].reshape(-1,width)
    level = np.sqrt(np.mean(blocks*blocks,axis=1))
    onset = np.flatnonzero(level>10**(-52/20))
    attack = np.flatnonzero(level>level.max()*.25)
    require(len(onset)>0 and len(attack)>0,f'Silent audio layer: {file.name}')
    return min(.12,max(0,int(attack[0])-int(onset[0]))*.005)


def write_audio(site, source, ffmpeg):
    media = site/'media'
    rate = (176/60)/2.5
    for folder in ('default-vandal','rgx-vandal-yellow','gaia-vandal-orange','prelude-vandal','vct-2025-vandal',
                   'solarstride-vandal','singularity-vandal'):
        output = media/folder
        output.mkdir(parents=True,exist_ok=True)
        original = SITE/'media'/folder
        recording = SHARED.json_file(original/'equip-reload-source.json')
        (output/'equip.wav').write_bytes((original/'equip.wav').read_bytes())
        subprocess.run([ffmpeg,'-nostdin','-hide_banner','-loglevel','error','-y','-i',str(original/'reload.wav'),
                        '-af',f'atempo={rate}','-c:a','pcm_s16le',str(output/'reload-synced.wav')],check=True)
        actions = {
            'equip':{'file':'equip.wav','cues':recording['equip']['cues']},
            'reload':{'file':'reload-synced.wav','cues':[[round(t/rate,4),name] for t,name in recording['reload']['cues']]},
        }
        if folder=='default-vandal':
            # This shared fast montage moves the arms and leaves the gun rig static.
            layers = [('reload-mvt-a-01',.06,.40),('grab-01',.34,.52)]
            mix(ffmpeg,source,'holo-meridian-vandal-wp-ak47-seaofstars-',output/'equip-fast.wav',layers)
            actions['equipFast'] = {'file':'equip-fast.wav','cues':[[t,name] for name,t,_ in layers]}
        write_json(output/'actions.json',{'actions':actions})
    target = media/'holo-meridian'
    target.mkdir(exist_ok=True)
    prefix = 'holo-meridian-vandal-wp-ak47-seaofstars-'
    # Action offsets use source frames. Some independent mixing points
    # (cloth or cosmetic events) are inferred from the nearest hand gesture.
    mixes = {
        'equip':[('equip-elem-a-01',4,.65),('reload-mvt-a-01',7,.4),('chg-hndl-grab-01',23,.5),
                 ('chg-hndl-back-01',27,.65),('chg-hndl-fwd-01',42,.6),('equip-elem-c-01',49,.58),('grab-01',60,.55)],
        'reload':[('reload-mvt-a-01',3,.55),('chg-hndl-grab-01',12,.43),('chg-hndl-back-01',17,.66),
                  ('reload-elem-a-01',21,.7),('magout-01',25,.60),('reload-elem-b-01',39,.65),
                  ('magin-start-01',44,.55),('chg-hndl-fwd-01',85,.66),('magin-end-01',112,.64),
                  ('reload-elem-c-01',118,.49),('grab-01',136,.48)],
        'inspect':[('inspect-mvt-a-01',9,.53),('inspect-elem-a-01',15,.67),('inspect-mvt-b-01',30,.50),
                   ('inspect-elem-b-01',64,.67),('inspect-mvt-c-01',109,.5),('inspect-elem-c-01',119,.65),
                   ('inspect-mvt-d-01',192,.5),('inspect-elem-d-01',201,.65)],
    }
    mixes.update({f'fire{i}':[(f'fire-mech-{i:02}',0,.59),(f'fire-trn-{i:02}',0,.48)] for i in range(1,6)})
    actions = {}
    for name,layers in mixes.items():
        fps = 60*rate if name=='reload' else 60
        times = []
        for file,frame,gain in layers:
            accent = file.startswith(('equip-elem','inspect-elem','reload-elem','chg-hndl','magin','magout','grab'))
            lead = accent_lead(source/(prefix+file+'.wav')) if accent else 0
            times.append((file,max(0,frame/fps-lead),gain))
        mix(ffmpeg,source,prefix,target/(name+'.wav'),times)
        actions[name] = dict(file=name+'.wav',cues=[[round(frame/fps,4),file] for file,frame,_ in layers],
                             mixOffsets=[[round(t,4),file] for file,t,_ in times])
    for i in range(1,6):
        name = f'tail{i}'
        layer = f'fire-tail-{i:02}'
        mix(ffmpeg,source,prefix,target/(name+'.wav'),[(layer,0,.7)])
        actions[name] = dict(file=name+'.wav',cues=[[.012,layer]])
    for i in range(1,6):
        name = f'kill{i}'
        prefix = 'holo-meridian-vandal-ui-killbanner-seaofstars-'
        mix(ffmpeg,source,prefix,target/(name+'.wav'),[(f'{i:02}',0,.8)])
        actions[name] = dict(file=name+'.wav',cues=[[0,f'{prefix}{i:02}']])
    write_json(target/'actions.json',{'actions':actions})


if __name__ == '__main__':
    main()
