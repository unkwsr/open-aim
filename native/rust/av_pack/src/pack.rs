use std::fs::{self, File};
use std::io::{BufReader, BufWriter, Read, Seek, SeekFrom, Write};
use std::path::Path;
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::{SystemTime, UNIX_EPOCH};

static TMP_COUNTER: AtomicU64 = AtomicU64::new(0);

use thiserror::Error;
use xxhash_rust::xxh3::Xxh3;

pub const PACK_MAGIC: [u8; 8] = *b"AIMVALPK";
pub const PACK_VERSION: u32 = 1;
pub const HEADER_SIZE: usize = 8 + 4 + 8 + 8 + 8; // 36 bytes

#[derive(Debug, Error)]
pub enum PackError {
    #[error("truncated pack header")]
    TruncatedHeader,
    #[error("invalid pack signature")]
    InvalidSignature,
    #[error("unsupported pack version")]
    UnsupportedVersion,
    #[error("pack payload length mismatch")]
    PayloadLengthMismatch,
    #[error("pack checksum mismatch")]
    ChecksumMismatch,
    #[error("original material source changed while loading")]
    SourceIdentityMismatch,
    #[error("field exceeds pack payload")]
    FieldExceedsPayload,
    #[error("invalid pack boolean")]
    InvalidBoolean,
    #[error("invalid pack container length")]
    InvalidContainerLength,
    #[error("unexpected extra pack data")]
    UnexpectedExtraData,
    #[error("truncated or unreadable file")]
    TruncatedOrUnreadable,
    #[error("cannot open file: {0}")]
    OpenFailed(#[source] std::io::Error),
    #[error("pack write failed: {0}")]
    WriteFailed(#[source] std::io::Error),
    #[error("invalid utf-8 string in pack")]
    InvalidUtf8,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum AlphaMode {
    Opaque = 0,
    Mask = 1,
    Blend = 2,
}

impl AlphaMode {
    pub fn from_u8(v: u8) -> Result<Self, PackError> {
        match v {
            0 => Ok(Self::Opaque),
            1 => Ok(Self::Mask),
            2 => Ok(Self::Blend),
            _ => Err(PackError::TruncatedOrUnreadable),
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
#[repr(u8)]
pub enum TextureFormat {
    Rgba8 = 0,
    Bc7 = 1,
    Bc5 = 2,
    Bc4 = 3,
    Bc1 = 4,
    Bc3 = 5,
}

impl TextureFormat {
    pub fn from_u8(v: u8) -> Result<Self, PackError> {
        match v {
            0 => Ok(Self::Rgba8),
            1 => Ok(Self::Bc7),
            2 => Ok(Self::Bc5),
            3 => Ok(Self::Bc4),
            4 => Ok(Self::Bc1),
            5 => Ok(Self::Bc3),
            _ => Err(PackError::TruncatedOrUnreadable),
        }
    }
}

#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Vertex {
    pub position: [f32; 3],
    pub normal: [f32; 3],
    pub tangent: [f32; 4],
    pub uv0: [f32; 2],
    pub uv1: [f32; 2],
    pub color: [f32; 4],
}

const _: () = assert!(std::mem::size_of::<Vertex>() == 18 * 4);

#[derive(Debug, Clone, PartialEq)]
pub struct Primitive {
    pub vertices: Vec<Vertex>,
    pub indices: Vec<u32>,
    pub material: u32,
    pub mode: u32,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Mesh {
    pub name: String,
    pub primitives: Vec<Primitive>,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Node {
    pub name: String,
    pub mesh: u32,
    pub parent: u32,
    pub local: [f32; 16],
    pub world: [f32; 16],
    pub extras: String,
}

#[repr(C)]
#[derive(Debug, Clone, Copy, PartialEq)]
pub struct TextureSlot {
    pub texture: u32,
    pub uv_set: u32,
    pub offset: [f32; 2],
    pub scale: [f32; 2],
    pub rotation: f32,
    pub wrap_s: u32,
    pub wrap_t: u32,
    pub min_filter: u32,
    pub mag_filter: u32,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Material {
    pub name: String,
    pub base_color: [f32; 4],
    pub emissive: [f32; 3],
    pub metallic: f32,
    pub roughness: f32,
    pub normal_scale: f32,
    pub occlusion_strength: f32,
    pub alpha_cutoff: f32,
    pub alpha_mode: AlphaMode,
    pub double_sided: bool,
    pub base_color_texture: TextureSlot,
    pub normal_texture: TextureSlot,
    pub metallic_roughness_texture: TextureSlot,
    pub occlusion_texture: TextureSlot,
    pub emissive_texture: TextureSlot,
    pub extras: String,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct TextureMip {
    pub width: u32,
    pub height: u32,
    pub bytes: Vec<u8>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Texture {
    pub format: TextureFormat,
    pub srgb: bool,
    pub mips: Vec<TextureMip>,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Scene {
    pub meshes: Vec<Mesh>,
    pub nodes: Vec<Node>,
    pub materials: Vec<Material>,
    pub textures: Vec<Texture>,
    pub roots: Vec<u32>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct PackedBlob {
    pub name: String,
    pub bytes: Vec<u8>,
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct PackedImage {
    pub name: String,
    pub texture: Texture,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Pack {
    pub source_key: u64,
    pub scene: Scene,
    pub blobs: Vec<PackedBlob>,
    pub images: Vec<PackedImage>,
}

struct Header {
    source_key: u64,
    size: u64,
    checksum: u64,
}

fn read_exact_checked<R: Read>(r: &mut R, buf: &mut [u8]) -> Result<(), PackError> {
    r.read_exact(buf)
        .map_err(|_| PackError::TruncatedOrUnreadable)
}

fn read_header<R: Read>(r: &mut R, file_len: u64) -> Result<Header, PackError> {
    if file_len < HEADER_SIZE as u64 {
        return Err(PackError::TruncatedHeader);
    }
    let mut magic = [0u8; 8];
    read_exact_checked(r, &mut magic)?;
    if magic != PACK_MAGIC {
        return Err(PackError::InvalidSignature);
    }
    let mut u32_buf = [0u8; 4];
    read_exact_checked(r, &mut u32_buf)?;
    let version = u32::from_le_bytes(u32_buf);
    if version != PACK_VERSION {
        return Err(PackError::UnsupportedVersion);
    }
    let mut u64_buf = [0u8; 8];
    read_exact_checked(r, &mut u64_buf)?;
    let source_key = u64::from_le_bytes(u64_buf);
    read_exact_checked(r, &mut u64_buf)?;
    let size = u64::from_le_bytes(u64_buf);
    read_exact_checked(r, &mut u64_buf)?;
    let checksum = u64::from_le_bytes(u64_buf);

    if size != file_len - HEADER_SIZE as u64 {
        return Err(PackError::PayloadLengthMismatch);
    }
    Ok(Header {
        source_key,
        size,
        checksum,
    })
}

fn verify_checksum<R: Read>(r: &mut R, header: &Header) -> Result<(), PackError> {
    let mut hasher = Xxh3::new();
    hasher.update(&header.source_key.to_le_bytes());
    let mut remaining = header.size;
    let mut buf = [0u8; 128 * 1024];
    while remaining > 0 {
        let to_read = (remaining as usize).min(buf.len());
        read_exact_checked(r, &mut buf[..to_read])?;
        hasher.update(&buf[..to_read]);
        remaining -= to_read as u64;
    }
    if hasher.digest() != header.checksum {
        return Err(PackError::ChecksumMismatch);
    }
    Ok(())
}

struct Reader<R: Read> {
    inner: R,
    remaining: u64,
}

impl<R: Read> Reader<R> {
    fn new(inner: R, remaining: u64) -> Self {
        Self { inner, remaining }
    }

    fn read_bytes(&mut self, buf: &mut [u8]) -> Result<(), PackError> {
        let len = buf.len() as u64;
        if len > self.remaining {
            return Err(PackError::FieldExceedsPayload);
        }
        read_exact_checked(&mut self.inner, buf)?;
        self.remaining -= len;
        Ok(())
    }

    fn read_u8(&mut self) -> Result<u8, PackError> {
        let mut b = [0u8; 1];
        self.read_bytes(&mut b)?;
        Ok(b[0])
    }

    fn read_bool(&mut self) -> Result<bool, PackError> {
        let v = self.read_u8()?;
        if v > 1 {
            return Err(PackError::InvalidBoolean);
        }
        Ok(v != 0)
    }

    fn read_u32(&mut self) -> Result<u32, PackError> {
        let mut b = [0u8; 4];
        self.read_bytes(&mut b)?;
        Ok(u32::from_le_bytes(b))
    }

    fn read_u64(&mut self) -> Result<u64, PackError> {
        let mut b = [0u8; 8];
        self.read_bytes(&mut b)?;
        Ok(u64::from_le_bytes(b))
    }

    fn read_f32(&mut self) -> Result<f32, PackError> {
        let mut b = [0u8; 4];
        self.read_bytes(&mut b)?;
        Ok(f32::from_le_bytes(b))
    }

    fn read_f32_array<const N: usize>(&mut self) -> Result<[f32; N], PackError> {
        let mut out = [0.0f32; N];
        for v in &mut out {
            *v = self.read_f32()?;
        }
        Ok(out)
    }

    fn read_count(&mut self, element_size: usize) -> Result<usize, PackError> {
        let count = self.read_u64()?;
        let max_elements = self.remaining / (element_size as u64);
        if count > max_elements {
            return Err(PackError::InvalidContainerLength);
        }
        usize::try_from(count).map_err(|_| PackError::InvalidContainerLength)
    }

    fn read_vec_u8(&mut self) -> Result<Vec<u8>, PackError> {
        let count = self.read_count(1)?;
        let mut out = vec![0u8; count];
        self.read_bytes(&mut out)?;
        Ok(out)
    }

    fn read_string(&mut self) -> Result<String, PackError> {
        let bytes = self.read_vec_u8()?;
        String::from_utf8(bytes).map_err(|_| PackError::InvalidUtf8)
    }

    fn read_vec_u32(&mut self) -> Result<Vec<u32>, PackError> {
        let count = self.read_count(4)?;
        let mut out = Vec::with_capacity(count);
        for _ in 0..count {
            out.push(self.read_u32()?);
        }
        Ok(out)
    }

    fn read_vec_vertices(&mut self) -> Result<Vec<Vertex>, PackError> {
        let count = self.read_count(std::mem::size_of::<Vertex>())?;
        let mut out = Vec::with_capacity(count);
        for _ in 0..count {
            out.push(Vertex {
                position: self.read_f32_array()?,
                normal: self.read_f32_array()?,
                tangent: self.read_f32_array()?,
                uv0: self.read_f32_array()?,
                uv1: self.read_f32_array()?,
                color: self.read_f32_array()?,
            });
        }
        Ok(out)
    }

    fn read_texture_slot(&mut self) -> Result<TextureSlot, PackError> {
        Ok(TextureSlot {
            texture: self.read_u32()?,
            uv_set: self.read_u32()?,
            offset: self.read_f32_array()?,
            scale: self.read_f32_array()?,
            rotation: self.read_f32()?,
            wrap_s: self.read_u32()?,
            wrap_t: self.read_u32()?,
            min_filter: self.read_u32()?,
            mag_filter: self.read_u32()?,
        })
    }

    fn read_texture_mip(&mut self) -> Result<TextureMip, PackError> {
        Ok(TextureMip {
            width: self.read_u32()?,
            height: self.read_u32()?,
            bytes: self.read_vec_u8()?,
        })
    }

    fn read_texture(&mut self) -> Result<Texture, PackError> {
        let format = TextureFormat::from_u8(self.read_u8()?)?;
        let srgb = self.read_bool()?;
        let count = self.read_count(8)?;
        let mut mips = Vec::with_capacity(count);
        for _ in 0..count {
            mips.push(self.read_texture_mip()?);
        }
        Ok(Texture { format, srgb, mips })
    }

    fn read_primitive(&mut self) -> Result<Primitive, PackError> {
        Ok(Primitive {
            vertices: self.read_vec_vertices()?,
            indices: self.read_vec_u32()?,
            material: self.read_u32()?,
            mode: self.read_u32()?,
        })
    }

    fn read_mesh(&mut self) -> Result<Mesh, PackError> {
        let name = self.read_string()?;
        let count = self.read_count(8)?;
        let mut primitives = Vec::with_capacity(count);
        for _ in 0..count {
            primitives.push(self.read_primitive()?);
        }
        Ok(Mesh { name, primitives })
    }

    fn read_node(&mut self) -> Result<Node, PackError> {
        Ok(Node {
            name: self.read_string()?,
            mesh: self.read_u32()?,
            parent: self.read_u32()?,
            local: self.read_f32_array()?,
            world: self.read_f32_array()?,
            extras: self.read_string()?,
        })
    }

    fn read_material(&mut self) -> Result<Material, PackError> {
        Ok(Material {
            name: self.read_string()?,
            base_color: self.read_f32_array()?,
            emissive: self.read_f32_array()?,
            metallic: self.read_f32()?,
            roughness: self.read_f32()?,
            normal_scale: self.read_f32()?,
            occlusion_strength: self.read_f32()?,
            alpha_cutoff: self.read_f32()?,
            alpha_mode: AlphaMode::from_u8(self.read_u8()?)?,
            double_sided: self.read_bool()?,
            base_color_texture: self.read_texture_slot()?,
            normal_texture: self.read_texture_slot()?,
            metallic_roughness_texture: self.read_texture_slot()?,
            occlusion_texture: self.read_texture_slot()?,
            emissive_texture: self.read_texture_slot()?,
            extras: self.read_string()?,
        })
    }

    fn read_scene(&mut self) -> Result<Scene, PackError> {
        let mesh_count = self.read_count(8)?;
        let mut meshes = Vec::with_capacity(mesh_count);
        for _ in 0..mesh_count {
            meshes.push(self.read_mesh()?);
        }

        let node_count = self.read_count(8)?;
        let mut nodes = Vec::with_capacity(node_count);
        for _ in 0..node_count {
            nodes.push(self.read_node()?);
        }

        let material_count = self.read_count(8)?;
        let mut materials = Vec::with_capacity(material_count);
        for _ in 0..material_count {
            materials.push(self.read_material()?);
        }

        let texture_count = self.read_count(8)?;
        let mut textures = Vec::with_capacity(texture_count);
        for _ in 0..texture_count {
            textures.push(self.read_texture()?);
        }

        let roots = self.read_vec_u32()?;
        Ok(Scene {
            meshes,
            nodes,
            materials,
            textures,
            roots,
        })
    }

    fn read_blob(&mut self) -> Result<PackedBlob, PackError> {
        Ok(PackedBlob {
            name: self.read_string()?,
            bytes: self.read_vec_u8()?,
        })
    }

    fn read_image(&mut self) -> Result<PackedImage, PackError> {
        Ok(PackedImage {
            name: self.read_string()?,
            texture: self.read_texture()?,
        })
    }

    fn read_pack(&mut self, source_key: u64) -> Result<Pack, PackError> {
        let scene = self.read_scene()?;

        let blob_count = self.read_count(8)?;
        let mut blobs = Vec::with_capacity(blob_count);
        for _ in 0..blob_count {
            blobs.push(self.read_blob()?);
        }

        let image_count = self.read_count(8)?;
        let mut images = Vec::with_capacity(image_count);
        for _ in 0..image_count {
            images.push(self.read_image()?);
        }

        if self.remaining != 0 {
            return Err(PackError::UnexpectedExtraData);
        }

        Ok(Pack {
            source_key,
            scene,
            blobs,
            images,
        })
    }
}

struct Writer<W: Write> {
    inner: W,
    hasher: Xxh3,
    size: u64,
}

impl<W: Write> Writer<W> {
    fn new(inner: W, source_key: u64) -> Self {
        let mut hasher = Xxh3::new();
        hasher.update(&source_key.to_le_bytes());
        Self {
            inner,
            hasher,
            size: 0,
        }
    }

    fn write_bytes(&mut self, data: &[u8]) -> Result<(), PackError> {
        if !data.is_empty() {
            self.inner.write_all(data).map_err(PackError::WriteFailed)?;
            self.hasher.update(data);
            self.size += data.len() as u64;
        }
        Ok(())
    }

    fn write_u8(&mut self, v: u8) -> Result<(), PackError> {
        self.write_bytes(&[v])
    }

    fn write_bool(&mut self, v: bool) -> Result<(), PackError> {
        self.write_u8(if v { 1 } else { 0 })
    }

    fn write_u32(&mut self, v: u32) -> Result<(), PackError> {
        self.write_bytes(&v.to_le_bytes())
    }

    fn write_u64(&mut self, v: u64) -> Result<(), PackError> {
        self.write_bytes(&v.to_le_bytes())
    }

    fn write_f32(&mut self, v: f32) -> Result<(), PackError> {
        self.write_bytes(&v.to_le_bytes())
    }

    fn write_f32_slice(&mut self, values: &[f32]) -> Result<(), PackError> {
        for &v in values {
            self.write_f32(v)?;
        }
        Ok(())
    }

    fn write_str(&mut self, s: &str) -> Result<(), PackError> {
        self.write_u64(s.len() as u64)?;
        self.write_bytes(s.as_bytes())
    }

    fn write_u8_slice(&mut self, bytes: &[u8]) -> Result<(), PackError> {
        self.write_u64(bytes.len() as u64)?;
        self.write_bytes(bytes)
    }

    fn write_u32_slice(&mut self, values: &[u32]) -> Result<(), PackError> {
        self.write_u64(values.len() as u64)?;
        for &v in values {
            self.write_u32(v)?;
        }
        Ok(())
    }

    fn write_vertices(&mut self, vertices: &[Vertex]) -> Result<(), PackError> {
        self.write_u64(vertices.len() as u64)?;
        for v in vertices {
            self.write_f32_slice(&v.position)?;
            self.write_f32_slice(&v.normal)?;
            self.write_f32_slice(&v.tangent)?;
            self.write_f32_slice(&v.uv0)?;
            self.write_f32_slice(&v.uv1)?;
            self.write_f32_slice(&v.color)?;
        }
        Ok(())
    }

    fn write_texture_slot(&mut self, slot: &TextureSlot) -> Result<(), PackError> {
        self.write_u32(slot.texture)?;
        self.write_u32(slot.uv_set)?;
        self.write_f32_slice(&slot.offset)?;
        self.write_f32_slice(&slot.scale)?;
        self.write_f32(slot.rotation)?;
        self.write_u32(slot.wrap_s)?;
        self.write_u32(slot.wrap_t)?;
        self.write_u32(slot.min_filter)?;
        self.write_u32(slot.mag_filter)
    }

    fn write_texture_mip(&mut self, mip: &TextureMip) -> Result<(), PackError> {
        self.write_u32(mip.width)?;
        self.write_u32(mip.height)?;
        self.write_u8_slice(&mip.bytes)
    }

    fn write_texture(&mut self, tex: &Texture) -> Result<(), PackError> {
        self.write_u8(tex.format as u8)?;
        self.write_bool(tex.srgb)?;
        self.write_u64(tex.mips.len() as u64)?;
        for mip in &tex.mips {
            self.write_texture_mip(mip)?;
        }
        Ok(())
    }

    fn write_primitive(&mut self, prim: &Primitive) -> Result<(), PackError> {
        self.write_vertices(&prim.vertices)?;
        self.write_u32_slice(&prim.indices)?;
        self.write_u32(prim.material)?;
        self.write_u32(prim.mode)
    }

    fn write_mesh(&mut self, mesh: &Mesh) -> Result<(), PackError> {
        self.write_str(&mesh.name)?;
        self.write_u64(mesh.primitives.len() as u64)?;
        for prim in &mesh.primitives {
            self.write_primitive(prim)?;
        }
        Ok(())
    }

    fn write_node(&mut self, node: &Node) -> Result<(), PackError> {
        self.write_str(&node.name)?;
        self.write_u32(node.mesh)?;
        self.write_u32(node.parent)?;
        self.write_f32_slice(&node.local)?;
        self.write_f32_slice(&node.world)?;
        self.write_str(&node.extras)
    }

    fn write_material(&mut self, mat: &Material) -> Result<(), PackError> {
        self.write_str(&mat.name)?;
        self.write_f32_slice(&mat.base_color)?;
        self.write_f32_slice(&mat.emissive)?;
        self.write_f32(mat.metallic)?;
        self.write_f32(mat.roughness)?;
        self.write_f32(mat.normal_scale)?;
        self.write_f32(mat.occlusion_strength)?;
        self.write_f32(mat.alpha_cutoff)?;
        self.write_u8(mat.alpha_mode as u8)?;
        self.write_bool(mat.double_sided)?;
        self.write_texture_slot(&mat.base_color_texture)?;
        self.write_texture_slot(&mat.normal_texture)?;
        self.write_texture_slot(&mat.metallic_roughness_texture)?;
        self.write_texture_slot(&mat.occlusion_texture)?;
        self.write_texture_slot(&mat.emissive_texture)?;
        self.write_str(&mat.extras)
    }

    fn write_scene(&mut self, scene: &Scene) -> Result<(), PackError> {
        self.write_u64(scene.meshes.len() as u64)?;
        for mesh in &scene.meshes {
            self.write_mesh(mesh)?;
        }
        self.write_u64(scene.nodes.len() as u64)?;
        for node in &scene.nodes {
            self.write_node(node)?;
        }
        self.write_u64(scene.materials.len() as u64)?;
        for mat in &scene.materials {
            self.write_material(mat)?;
        }
        self.write_u64(scene.textures.len() as u64)?;
        for tex in &scene.textures {
            self.write_texture(tex)?;
        }
        self.write_u32_slice(&scene.roots)
    }

    fn write_pack(&mut self, pack: &Pack) -> Result<(), PackError> {
        self.write_scene(&pack.scene)?;
        self.write_u64(pack.blobs.len() as u64)?;
        for blob in &pack.blobs {
            self.write_str(&blob.name)?;
            self.write_u8_slice(&blob.bytes)?;
        }
        self.write_u64(pack.images.len() as u64)?;
        for image in &pack.images {
            self.write_str(&image.name)?;
            self.write_texture(&image.texture)?;
        }
        Ok(())
    }
}

fn write_header<W: Write>(w: &mut W, header: &Header) -> Result<(), PackError> {
    w.write_all(&PACK_MAGIC).map_err(PackError::WriteFailed)?;
    w.write_all(&PACK_VERSION.to_le_bytes())
        .map_err(PackError::WriteFailed)?;
    w.write_all(&header.source_key.to_le_bytes())
        .map_err(PackError::WriteFailed)?;
    w.write_all(&header.size.to_le_bytes())
        .map_err(PackError::WriteFailed)?;
    w.write_all(&header.checksum.to_le_bytes())
        .map_err(PackError::WriteFailed)?;
    Ok(())
}

// Decode an already expanded frame through the same archive and checksum checks.
pub fn read_pack_bytes(bytes: &[u8]) -> Result<Pack, PackError> {
    let mut reader = std::io::Cursor::new(bytes);
    let header = read_header(&mut reader, bytes.len() as u64)?;
    verify_checksum(&mut reader, &header)?;
    reader.set_position(HEADER_SIZE as u64);
    Reader::new(reader, header.size).read_pack(header.source_key)
}

pub fn read_pack(path: &Path) -> Result<Pack, PackError> {
    read_pack_impl(path, None)
}

/// Bind the checksum-verified archive to an earlier source identity without
/// checking one file handle and parsing another.
pub fn read_pack_checked(path: &Path, source_key: u64, checksum: u64) -> Result<Pack, PackError> {
    read_pack_impl(path, Some((source_key, checksum)))
}

fn read_pack_impl(path: &Path, expected: Option<(u64, u64)>) -> Result<Pack, PackError> {
    let file = File::open(path).map_err(PackError::OpenFailed)?;
    let file_len = file
        .metadata()
        .map_err(|_| PackError::TruncatedOrUnreadable)?
        .len();
    // Keep the material cache's 2 GiB source bound on the same handle.
    if expected.is_some() && (file_len <= HEADER_SIZE as u64 || file_len > 2 * 1024 * 1024 * 1024) {
        return Err(PackError::SourceIdentityMismatch);
    }
    let mut reader = BufReader::new(file);
    let header = read_header(&mut reader, file_len)?;
    if expected.is_some_and(|identity| identity != (header.source_key, header.checksum)) {
        return Err(PackError::SourceIdentityMismatch);
    }
    verify_checksum(&mut reader, &header)?;
    reader
        .seek(SeekFrom::Start(HEADER_SIZE as u64))
        .map_err(|_| PackError::TruncatedOrUnreadable)?;
    let mut archive = Reader::new(reader, header.size);
    archive.read_pack(header.source_key)
}

pub fn pack_is_current(path: &Path, source_key: u64) -> bool {
    let Ok(file) = File::open(path) else {
        return false;
    };
    let Ok(meta) = file.metadata() else {
        return false;
    };
    let mut reader = BufReader::new(file);
    let Ok(header) = read_header(&mut reader, meta.len()) else {
        return false;
    };
    header.source_key == source_key && verify_checksum(&mut reader, &header).is_ok()
}

pub fn write_pack(path: &Path, pack: &Pack) -> Result<(), PackError> {
    if let Some(parent) = path.parent() {
        if !parent.as_os_str().is_empty() {
            fs::create_dir_all(parent).map_err(PackError::WriteFailed)?;
        }
    }

    let nanos = SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_nanos())
        .unwrap_or(0);
    let pid = std::process::id();
    let seq = TMP_COUNTER.fetch_add(1, Ordering::Relaxed);
    let tmp_name = format!(
        "{}.tmp-{}-{}-{}",
        path.file_name()
            .and_then(|n| n.to_str())
            .unwrap_or("pack"),
        nanos,
        pid,
        seq
    );
    let tmp_path = path.with_file_name(tmp_name);

    let result = (|| -> Result<(), PackError> {
        let file = File::create(&tmp_path).map_err(PackError::WriteFailed)?;
        let mut writer = BufWriter::new(file);
        write_header(
            &mut writer,
            &Header {
                source_key: 0,
                size: 0,
                checksum: 0,
            },
        )?;
        let mut archive = Writer::new(&mut writer, pack.source_key);
        archive.write_pack(pack)?;
        let payload_size = archive.size;
        let checksum = archive.hasher.digest();

        writer.flush().map_err(PackError::WriteFailed)?;
        writer
            .seek(SeekFrom::Start(0))
            .map_err(PackError::WriteFailed)?;
        write_header(
            &mut writer,
            &Header {
                source_key: pack.source_key,
                size: payload_size,
                checksum,
            },
        )?;
        writer.flush().map_err(PackError::WriteFailed)?;
        drop(writer);
        fs::rename(&tmp_path, path).map_err(PackError::WriteFailed)?;
        Ok(())
    })();

    if result.is_err() {
        let _ = fs::remove_file(&tmp_path);
    }
    result
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sample_pack() -> Pack {
        let mut slot = TextureSlot {
            texture: u32::MAX,
            uv_set: 0,
            offset: [0.0, 0.0],
            scale: [1.0, 1.0],
            rotation: 0.0,
            wrap_s: 10497,
            wrap_t: 10497,
            min_filter: 0,
            mag_filter: 0,
        };
        let mut normal_slot = slot;
        normal_slot.texture = 1;
        slot.texture = u32::MAX;

        Pack {
            source_key: 0x1234_5678_9abc_def0,
            scene: Scene {
                meshes: vec![Mesh {
                    name: "mesh".into(),
                    primitives: vec![Primitive {
                        vertices: vec![Vertex {
                            position: [1.0, 2.0, 3.0],
                            normal: [0.0, 1.0, 0.0],
                            tangent: [1.0, 0.0, 0.0, 1.0],
                            uv0: [0.5, 0.5],
                            uv1: [0.0, 0.0],
                            color: [1.0, 1.0, 1.0, 1.0],
                        }],
                        indices: vec![0],
                        material: 0,
                        mode: 4,
                    }],
                }],
                nodes: vec![Node {
                    name: "root".into(),
                    mesh: 0,
                    parent: u32::MAX,
                    local: [1.0; 16],
                    world: [1.0; 16],
                    extras: "{}".into(),
                }],
                materials: vec![Material {
                    name: "mat".into(),
                    base_color: [1.0, 1.0, 1.0, 1.0],
                    emissive: [0.0, 0.0, 0.0],
                    metallic: 1.0,
                    roughness: 1.0,
                    normal_scale: 1.0,
                    occlusion_strength: 1.0,
                    alpha_cutoff: 0.5,
                    alpha_mode: AlphaMode::Opaque,
                    double_sided: false,
                    base_color_texture: slot,
                    normal_texture: normal_slot,
                    metallic_roughness_texture: slot,
                    occlusion_texture: slot,
                    emissive_texture: slot,
                    extras: String::new(),
                }],
                textures: vec![],
                roots: vec![0],
            },
            blobs: vec![PackedBlob {
                name: "test/source.json".into(),
                bytes: b"first".to_vec(),
            }],
            images: vec![PackedImage {
                name: "test/atlas.png".into(),
                texture: Texture {
                    format: TextureFormat::Rgba8,
                    srgb: false,
                    mips: vec![TextureMip {
                        width: 1,
                        height: 1,
                        bytes: vec![8, 9, 1, 0],
                    }],
                },
            }],
        }
    }

    #[test]
    fn round_trip_and_error_cases() {
        let dir = std::env::temp_dir().join(format!("av_pack_test_{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        let path = dir.join("asset.pack");

        let pack = sample_pack();
        write_pack(&path, &pack).unwrap();
        let loaded = read_pack(&path).unwrap();
        assert_eq!(loaded, pack);

        // Corrupt last byte -> pack checksum mismatch
        let mut bytes = fs::read(&path).unwrap();
        let last = bytes.len() - 1;
        bytes[last] ^= 0xff;
        fs::write(&path, &bytes).unwrap();
        let err = read_pack(&path).unwrap_err();
        assert!(err.to_string().contains("pack checksum mismatch"));

        // Truncate last byte -> pack payload length mismatch
        bytes.pop();
        fs::write(&path, &bytes).unwrap();
        let err = read_pack(&path).unwrap_err();
        assert!(err.to_string().contains("pack payload length mismatch"));

        // Corrupt magic -> invalid pack signature
        bytes[0] = b'X';
        fs::write(&path, &bytes).unwrap();
        let err = read_pack(&path).unwrap_err();
        assert!(err.to_string().contains("invalid pack signature"));

        // Truncate header -> truncated pack header
        fs::write(&path, &bytes[..10]).unwrap();
        let err = read_pack(&path).unwrap_err();
        assert!(err.to_string().contains("truncated pack header"));

        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn pack_is_current_checks_key_and_integrity() {
        let dir = std::env::temp_dir().join(format!("av_pack_current_test_{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        let path = dir.join("asset.pack");

        let pack = sample_pack();
        write_pack(&path, &pack).unwrap();

        assert!(pack_is_current(&path, pack.source_key));
        assert!(!pack_is_current(&path, pack.source_key ^ 1));

        // Corrupt checksum
        let mut bytes = fs::read(&path).unwrap();
        let last = bytes.len() - 1;
        bytes[last] ^= 0xff;
        fs::write(&path, &bytes).unwrap();
        assert!(!pack_is_current(&path, pack.source_key));

        // Truncate file
        bytes.pop();
        fs::write(&path, &bytes).unwrap();
        assert!(!pack_is_current(&path, pack.source_key));

        let _ = fs::remove_dir_all(&dir);
    }

    #[test]
    fn checked_read_rejects_replaced_archive() {
        let dir = std::env::temp_dir().join(format!("av_pack_checked_test_{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        let path = dir.join("asset.pack");
        let original = sample_pack();
        write_pack(&path, &original).unwrap();
        let bytes = fs::read(&path).unwrap();
        let checksum = u64::from_le_bytes(bytes[28..36].try_into().unwrap());
        assert_eq!(
            read_pack_checked(&path, original.source_key, checksum).unwrap(),
            original
        );
        assert!(matches!(
            read_pack_checked(&path, original.source_key ^ 1, checksum),
            Err(PackError::SourceIdentityMismatch)
        ));

        // A matching header must not bypass full payload validation.
        let mut corrupt = bytes;
        *corrupt.last_mut().unwrap() ^= 1;
        fs::write(&path, corrupt).unwrap();
        assert!(matches!(
            read_pack_checked(&path, original.source_key, checksum),
            Err(PackError::ChecksumMismatch)
        ));

        // A valid replacement can keep the same source key and image names.
        let mut replacement = original.clone();
        replacement.images[0].texture.mips[0].bytes[0] ^= 0xff;
        write_pack(&path, &replacement).unwrap();
        let result = read_pack_checked(&path, original.source_key, checksum);
        let _ = fs::remove_dir_all(&dir);
        assert!(
            matches!(result, Err(PackError::SourceIdentityMismatch)),
            "fallback accepted a different valid pack"
        );
    }
}
