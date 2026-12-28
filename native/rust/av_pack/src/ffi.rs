use std::ffi::{c_char, c_void, CStr, CString};
use std::path::Path;
use std::ptr;
use std::slice;

use crate::pack::{
    pack_is_current, read_pack, read_pack_checked, write_pack, AlphaMode, Material, Mesh, Node,
    Pack, PackedBlob, PackedImage, Primitive, Scene, Texture, TextureFormat, TextureMip,
    TextureSlot, Vertex,
};
use crate::skin_plan::validate_registry_json;

#[repr(C)]
pub struct AvError {
    pub message: *mut c_char,
}

#[repr(C)]
pub struct AvBlob {
    pub name: *const u8,
    pub name_len: usize,
    pub data: *const u8,
    pub data_len: usize,
}

#[repr(C)]
pub struct AvTextureMip {
    pub width: u32,
    pub height: u32,
    pub bytes: *const u8,
    pub byte_count: usize,
}

#[repr(C)]
pub struct AvTexture {
    pub format: u8,
    pub srgb: bool,
    pub mips: *const AvTextureMip,
    pub mip_count: usize,
}

#[repr(C)]
pub struct AvImage {
    pub name: *const u8,
    pub name_len: usize,
    pub texture: AvTexture,
}

#[repr(C)]
pub struct AvPrimitive {
    pub vertices: *const Vertex,
    pub vertex_count: usize,
    pub indices: *const u32,
    pub index_count: usize,
    pub material: u32,
    pub mode: u32,
}

#[repr(C)]
pub struct AvMesh {
    pub name: *const u8,
    pub name_len: usize,
    pub primitives: *const AvPrimitive,
    pub primitive_count: usize,
}

#[repr(C)]
pub struct AvNode {
    pub name: *const u8,
    pub name_len: usize,
    pub mesh: u32,
    pub parent: u32,
    pub local: [f32; 16],
    pub world: [f32; 16],
    pub extras: *const u8,
    pub extras_len: usize,
}

#[repr(C)]
pub struct AvMaterial {
    pub name: *const u8,
    pub name_len: usize,
    pub base_color: [f32; 4],
    pub emissive: [f32; 3],
    pub metallic: f32,
    pub roughness: f32,
    pub normal_scale: f32,
    pub occlusion_strength: f32,
    pub alpha_cutoff: f32,
    pub alpha_mode: u8,
    pub double_sided: bool,
    pub base_color_texture: TextureSlot,
    pub normal_texture: TextureSlot,
    pub metallic_roughness_texture: TextureSlot,
    pub occlusion_texture: TextureSlot,
    pub emissive_texture: TextureSlot,
    pub extras: *const u8,
    pub extras_len: usize,
}

#[repr(C)]
pub struct AvScene {
    pub meshes: *const AvMesh,
    pub mesh_count: usize,
    pub nodes: *const AvNode,
    pub node_count: usize,
    pub materials: *const AvMaterial,
    pub material_count: usize,
    pub textures: *const AvTexture,
    pub texture_count: usize,
    pub roots: *const u32,
    pub root_count: usize,
}

#[repr(C)]
pub struct AvPack {
    pub source_key: u64,
    pub scene: AvScene,
    pub blobs: *const AvBlob,
    pub blob_count: usize,
    pub images: *const AvImage,
    pub image_count: usize,
    pub owner: *mut c_void,
}

struct OwnedPack {
    _pack: Pack,
    _meshes: Vec<AvMesh>,
    _mesh_primitives: Vec<Vec<AvPrimitive>>,
    _nodes: Vec<AvNode>,
    _materials: Vec<AvMaterial>,
    _textures: Vec<AvTexture>,
    _texture_mips: Vec<Vec<AvTextureMip>>,
    _blobs: Vec<AvBlob>,
    _images: Vec<AvImage>,
    _image_mips: Vec<Vec<AvTextureMip>>,
}

fn set_error(out_err: *mut AvError, msg: &str) {
    if out_err.is_null() {
        return;
    }
    let clean = msg.replace('\0', " ");
    let cstr = CString::new(clean).unwrap_or_else(|_| CString::new("unknown error").unwrap());
    unsafe {
        (*out_err).message = cstr.into_raw();
    }
}

fn build_mips_ffi(mips: &[TextureMip]) -> (Vec<AvTextureMip>, *const AvTextureMip, usize) {
    let mut ffi_mips = Vec::with_capacity(mips.len());
    for mip in mips {
        ffi_mips.push(AvTextureMip {
            width: mip.width,
            height: mip.height,
            bytes: mip.bytes.as_ptr(),
            byte_count: mip.bytes.len(),
        });
    }
    let ptr = ffi_mips.as_ptr();
    let len = ffi_mips.len();
    (ffi_mips, ptr, len)
}

fn pack_into_ffi(pack: Pack) -> AvPack {
    let mut mesh_primitives = Vec::with_capacity(pack.scene.meshes.len());
    let mut meshes = Vec::with_capacity(pack.scene.meshes.len());
    for mesh in &pack.scene.meshes {
        let mut prims = Vec::with_capacity(mesh.primitives.len());
        for prim in &mesh.primitives {
            prims.push(AvPrimitive {
                vertices: prim.vertices.as_ptr(),
                vertex_count: prim.vertices.len(),
                indices: prim.indices.as_ptr(),
                index_count: prim.indices.len(),
                material: prim.material,
                mode: prim.mode,
            });
        }
        meshes.push(AvMesh {
            name: mesh.name.as_ptr(),
            name_len: mesh.name.len(),
            primitives: prims.as_ptr(),
            primitive_count: prims.len(),
        });
        mesh_primitives.push(prims);
    }

    let mut nodes = Vec::with_capacity(pack.scene.nodes.len());
    for node in &pack.scene.nodes {
        nodes.push(AvNode {
            name: node.name.as_ptr(),
            name_len: node.name.len(),
            mesh: node.mesh,
            parent: node.parent,
            local: node.local,
            world: node.world,
            extras: node.extras.as_ptr(),
            extras_len: node.extras.len(),
        });
    }

    let mut materials = Vec::with_capacity(pack.scene.materials.len());
    for mat in &pack.scene.materials {
        materials.push(AvMaterial {
            name: mat.name.as_ptr(),
            name_len: mat.name.len(),
            base_color: mat.base_color,
            emissive: mat.emissive,
            metallic: mat.metallic,
            roughness: mat.roughness,
            normal_scale: mat.normal_scale,
            occlusion_strength: mat.occlusion_strength,
            alpha_cutoff: mat.alpha_cutoff,
            alpha_mode: mat.alpha_mode as u8,
            double_sided: mat.double_sided,
            base_color_texture: mat.base_color_texture,
            normal_texture: mat.normal_texture,
            metallic_roughness_texture: mat.metallic_roughness_texture,
            occlusion_texture: mat.occlusion_texture,
            emissive_texture: mat.emissive_texture,
            extras: mat.extras.as_ptr(),
            extras_len: mat.extras.len(),
        });
    }

    let mut texture_mips = Vec::with_capacity(pack.scene.textures.len());
    let mut textures = Vec::with_capacity(pack.scene.textures.len());
    for tex in &pack.scene.textures {
        let (ffi_mips, mips_ptr, mip_count) = build_mips_ffi(&tex.mips);
        textures.push(AvTexture {
            format: tex.format as u8,
            srgb: tex.srgb,
            mips: mips_ptr,
            mip_count,
        });
        texture_mips.push(ffi_mips);
    }

    let mut blobs = Vec::with_capacity(pack.blobs.len());
    for blob in &pack.blobs {
        blobs.push(AvBlob {
            name: blob.name.as_ptr(),
            name_len: blob.name.len(),
            data: blob.bytes.as_ptr(),
            data_len: blob.bytes.len(),
        });
    }

    let mut image_mips = Vec::with_capacity(pack.images.len());
    let mut images = Vec::with_capacity(pack.images.len());
    for img in &pack.images {
        let (ffi_mips, mips_ptr, mip_count) = build_mips_ffi(&img.texture.mips);
        images.push(AvImage {
            name: img.name.as_ptr(),
            name_len: img.name.len(),
            texture: AvTexture {
                format: img.texture.format as u8,
                srgb: img.texture.srgb,
                mips: mips_ptr,
                mip_count,
            },
        });
        image_mips.push(ffi_mips);
    }

    let scene = AvScene {
        meshes: meshes.as_ptr(),
        mesh_count: meshes.len(),
        nodes: nodes.as_ptr(),
        node_count: nodes.len(),
        materials: materials.as_ptr(),
        material_count: materials.len(),
        textures: textures.as_ptr(),
        texture_count: textures.len(),
        roots: pack.scene.roots.as_ptr(),
        root_count: pack.scene.roots.len(),
    };

    let source_key = pack.source_key;
    let blobs_ptr = blobs.as_ptr();
    let blob_count = blobs.len();
    let images_ptr = images.as_ptr();
    let image_count = images.len();

    let owned = Box::new(OwnedPack {
        _pack: pack,
        _meshes: meshes,
        _mesh_primitives: mesh_primitives,
        _nodes: nodes,
        _materials: materials,
        _textures: textures,
        _texture_mips: texture_mips,
        _blobs: blobs,
        _images: images,
        _image_mips: image_mips,
    });

    AvPack {
        source_key,
        scene,
        blobs: blobs_ptr,
        blob_count,
        images: images_ptr,
        image_count,
        owner: Box::into_raw(owned) as *mut c_void,
    }
}

unsafe fn slice_from_raw<'a, T>(ptr: *const T, len: usize) -> &'a [T] {
    if len == 0 || ptr.is_null() {
        &[]
    } else {
        unsafe { slice::from_raw_parts(ptr, len) }
    }
}

unsafe fn string_from_raw(ptr: *const u8, len: usize) -> Result<String, &'static str> {
    let bytes = unsafe { slice_from_raw(ptr, len) };
    std::str::from_utf8(bytes)
        .map(|s| s.to_owned())
        .map_err(|_| "invalid utf-8 string")
}

unsafe fn texture_from_ffi(tex: &AvTexture) -> Result<Texture, &'static str> {
    let format = TextureFormat::from_u8(tex.format).map_err(|_| "invalid texture format")?;
    let ffi_mips = unsafe { slice_from_raw(tex.mips, tex.mip_count) };
    let mut mips = Vec::with_capacity(ffi_mips.len());
    for m in ffi_mips {
        mips.push(TextureMip {
            width: m.width,
            height: m.height,
            bytes: unsafe { slice_from_raw(m.bytes, m.byte_count) }.to_vec(),
        });
    }
    Ok(Texture {
        format,
        srgb: tex.srgb,
        mips,
    })
}

unsafe fn pack_from_ffi(ffi: &AvPack) -> Result<Pack, &'static str> {
    let ffi_meshes = unsafe { slice_from_raw(ffi.scene.meshes, ffi.scene.mesh_count) };
    let mut meshes = Vec::with_capacity(ffi_meshes.len());
    for m in ffi_meshes {
        let ffi_prims = unsafe { slice_from_raw(m.primitives, m.primitive_count) };
        let mut primitives = Vec::with_capacity(ffi_prims.len());
        for p in ffi_prims {
            primitives.push(Primitive {
                vertices: unsafe { slice_from_raw(p.vertices, p.vertex_count) }.to_vec(),
                indices: unsafe { slice_from_raw(p.indices, p.index_count) }.to_vec(),
                material: p.material,
                mode: p.mode,
            });
        }
        meshes.push(Mesh {
            name: unsafe { string_from_raw(m.name, m.name_len) }?,
            primitives,
        });
    }

    let ffi_nodes = unsafe { slice_from_raw(ffi.scene.nodes, ffi.scene.node_count) };
    let mut nodes = Vec::with_capacity(ffi_nodes.len());
    for n in ffi_nodes {
        nodes.push(Node {
            name: unsafe { string_from_raw(n.name, n.name_len) }?,
            mesh: n.mesh,
            parent: n.parent,
            local: n.local,
            world: n.world,
            extras: unsafe { string_from_raw(n.extras, n.extras_len) }?,
        });
    }

    let ffi_mats = unsafe { slice_from_raw(ffi.scene.materials, ffi.scene.material_count) };
    let mut materials = Vec::with_capacity(ffi_mats.len());
    for m in ffi_mats {
        materials.push(Material {
            name: unsafe { string_from_raw(m.name, m.name_len) }?,
            base_color: m.base_color,
            emissive: m.emissive,
            metallic: m.metallic,
            roughness: m.roughness,
            normal_scale: m.normal_scale,
            occlusion_strength: m.occlusion_strength,
            alpha_cutoff: m.alpha_cutoff,
            alpha_mode: AlphaMode::from_u8(m.alpha_mode).map_err(|_| "invalid alpha mode")?,
            double_sided: m.double_sided,
            base_color_texture: m.base_color_texture,
            normal_texture: m.normal_texture,
            metallic_roughness_texture: m.metallic_roughness_texture,
            occlusion_texture: m.occlusion_texture,
            emissive_texture: m.emissive_texture,
            extras: unsafe { string_from_raw(m.extras, m.extras_len) }?,
        });
    }

    let ffi_texs = unsafe { slice_from_raw(ffi.scene.textures, ffi.scene.texture_count) };
    let mut textures = Vec::with_capacity(ffi_texs.len());
    for t in ffi_texs {
        textures.push(unsafe { texture_from_ffi(t) }?);
    }

    let roots = unsafe { slice_from_raw(ffi.scene.roots, ffi.scene.root_count) }.to_vec();

    let ffi_blobs = unsafe { slice_from_raw(ffi.blobs, ffi.blob_count) };
    let mut blobs = Vec::with_capacity(ffi_blobs.len());
    for b in ffi_blobs {
        blobs.push(PackedBlob {
            name: unsafe { string_from_raw(b.name, b.name_len) }?,
            bytes: unsafe { slice_from_raw(b.data, b.data_len) }.to_vec(),
        });
    }

    let ffi_images = unsafe { slice_from_raw(ffi.images, ffi.image_count) };
    let mut images = Vec::with_capacity(ffi_images.len());
    for i in ffi_images {
        images.push(PackedImage {
            name: unsafe { string_from_raw(i.name, i.name_len) }?,
            texture: unsafe { texture_from_ffi(&i.texture) }?,
        });
    }

    Ok(Pack {
        source_key: ffi.source_key,
        scene: Scene {
            meshes,
            nodes,
            materials,
            textures,
            roots,
        },
        blobs,
        images,
    })
}

/// # Safety
/// data must be readable for len bytes. The output pointers must be writable.
#[no_mangle]
pub unsafe extern "C" fn av_pack_read_bytes(
    data: *const u8,
    len: usize,
    out_pack: *mut AvPack,
    out_err: *mut AvError,
) -> bool {
    if data.is_null() || out_pack.is_null() || len > 512 * 1024 * 1024 {
        set_error(out_err, "invalid memory pack");
        return false;
    }
    let bytes = unsafe { std::slice::from_raw_parts(data, len) };
    match crate::pack::read_pack_bytes(bytes) {
        Ok(pack) => {
            unsafe { *out_pack = pack_into_ffi(pack) };
            true
        }
        Err(err) => {
            set_error(out_err, &err.to_string());
            false
        }
    }
}

/// # Safety
/// path must be a valid NUL-terminated UTF-8 C string, and out_pack must be writable.
#[no_mangle]
pub unsafe extern "C" fn av_pack_read(
    path: *const c_char,
    out_pack: *mut AvPack,
    out_err: *mut AvError,
) -> bool {
    unsafe { read_file_pack(path, None, out_pack, out_err) }
}

/// # Safety
/// path must be a valid NUL-terminated UTF-8 C string, and out_pack must be writable.
#[no_mangle]
pub unsafe extern "C" fn av_pack_read_checked(
    path: *const c_char,
    source_key: u64,
    checksum: u64,
    out_pack: *mut AvPack,
    out_err: *mut AvError,
) -> bool {
    unsafe { read_file_pack(path, Some((source_key, checksum)), out_pack, out_err) }
}

unsafe fn read_file_pack(
    path: *const c_char,
    expected: Option<(u64, u64)>,
    out_pack: *mut AvPack,
    out_err: *mut AvError,
) -> bool {
    if path.is_null() || out_pack.is_null() {
        set_error(out_err, "null argument to av_pack_read");
        return false;
    }
    let path_str = match unsafe { CStr::from_ptr(path) }.to_str() {
        Ok(s) => s,
        Err(_) => {
            set_error(out_err, "invalid utf-8 path");
            return false;
        }
    };
    let path = Path::new(path_str);
    let result = match expected {
        Some((source_key, checksum)) => read_pack_checked(path, source_key, checksum),
        None => read_pack(path),
    };
    match result {
        Ok(pack) => {
            unsafe {
                *out_pack = pack_into_ffi(pack);
            }
            true
        }
        Err(err) => {
            set_error(out_err, &err.to_string());
            false
        }
    }
}

/// # Safety
/// `path` must be a valid NUL-terminated UTF-8 C string, and `pack` must point to a valid `AvPack`.
#[no_mangle]
pub unsafe extern "C" fn av_pack_write(
    path: *const c_char,
    pack: *const AvPack,
    out_err: *mut AvError,
) -> bool {
    if path.is_null() || pack.is_null() {
        set_error(out_err, "null argument to av_pack_write");
        return false;
    }
    let path_str = match unsafe { CStr::from_ptr(path) }.to_str() {
        Ok(s) => s,
        Err(_) => {
            set_error(out_err, "invalid utf-8 path");
            return false;
        }
    };
    let rust_pack = match unsafe { pack_from_ffi(&*pack) } {
        Ok(p) => p,
        Err(err) => {
            set_error(out_err, err);
            return false;
        }
    };
    match write_pack(Path::new(path_str), &rust_pack) {
        Ok(()) => true,
        Err(err) => {
            set_error(out_err, &err.to_string());
            false
        }
    }
}

/// # Safety
/// `pack` must be null or point to an `AvPack` previously returned by `av_pack_read` or `av_skin_plan_validate`.
#[no_mangle]
pub unsafe extern "C" fn av_pack_free(pack: *mut AvPack) {
    if pack.is_null() {
        return;
    }
    unsafe {
        if !(*pack).owner.is_null() {
            let _ = Box::from_raw((*pack).owner as *mut OwnedPack);
        }
        ptr::write_bytes(pack, 0, 1);
    }
}

/// # Safety
/// `json_ptr` must be valid for `json_len` bytes when `json_len > 0`, and `out_plan` must be non-null and writable.
#[no_mangle]
pub unsafe extern "C" fn av_skin_plan_validate(
    json_ptr: *const u8,
    json_len: usize,
    out_plan: *mut AvPack,
    out_err: *mut AvError,
) -> bool {
    if out_plan.is_null() {
        set_error(out_err, "null out_plan");
        return false;
    }
    let bytes = unsafe { slice_from_raw(json_ptr, json_len) };
    let validated = match validate_registry_json(bytes) {
        Ok(v) => v,
        Err(err) => {
            set_error(out_err, &err.to_string());
            return false;
        }
    };
    let encoded = match serde_json::to_vec(&validated) {
        Ok(b) => b,
        Err(err) => {
            set_error(out_err, &err.to_string());
            return false;
        }
    };
    let pack = Pack {
        source_key: 0,
        scene: Scene {
            meshes: Vec::new(),
            nodes: Vec::new(),
            materials: Vec::new(),
            textures: Vec::new(),
            roots: Vec::new(),
        },
        blobs: vec![PackedBlob {
            name: "skin_plan.json".into(),
            bytes: encoded,
        }],
        images: Vec::new(),
    };
    unsafe {
        *out_plan = pack_into_ffi(pack);
    }
    true
}

/// # Safety
/// `path` must be a valid NUL-terminated UTF-8 C string.
#[no_mangle]
pub unsafe extern "C" fn av_pack_is_current(path: *const c_char, source_key: u64) -> bool {
    if path.is_null() {
        return false;
    }
    let Ok(path_str) = unsafe { CStr::from_ptr(path) }.to_str() else {
        return false;
    };
    pack_is_current(Path::new(path_str), source_key)
}

/// # Safety
/// `err` must be null or point to an `AvError` whose `message` was allocated by this library.
#[no_mangle]
pub unsafe extern "C" fn av_error_free(err: *mut AvError) {
    if err.is_null() {
        return;
    }
    unsafe {
        if !(*err).message.is_null() {
            let _ = CString::from_raw((*err).message);
            (*err).message = ptr::null_mut();
        }
    }
}
