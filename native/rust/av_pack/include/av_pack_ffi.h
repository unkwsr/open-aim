#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AvError {
    char* message;
} AvError;

typedef struct AvBlob {
    const uint8_t* name;
    size_t name_len;
    const uint8_t* data;
    size_t data_len;
} AvBlob;

typedef struct AvTextureMip {
    uint32_t width;
    uint32_t height;
    const uint8_t* bytes;
    size_t byte_count;
} AvTextureMip;

typedef struct AvTexture {
    uint8_t format;
    bool srgb;
    const AvTextureMip* mips;
    size_t mip_count;
} AvTexture;

typedef struct AvImage {
    const uint8_t* name;
    size_t name_len;
    AvTexture texture;
} AvImage;

typedef struct AvVertex {
    float position[3];
    float normal[3];
    float tangent[4];
    float uv0[2];
    float uv1[2];
    float color[4];
} AvVertex;

typedef struct AvPrimitive {
    const AvVertex* vertices;
    size_t vertex_count;
    const uint32_t* indices;
    size_t index_count;
    uint32_t material;
    uint32_t mode;
} AvPrimitive;

typedef struct AvMesh {
    const uint8_t* name;
    size_t name_len;
    const AvPrimitive* primitives;
    size_t primitive_count;
} AvMesh;

typedef struct AvNode {
    const uint8_t* name;
    size_t name_len;
    uint32_t mesh;
    uint32_t parent;
    float local[16];
    float world[16];
    const uint8_t* extras;
    size_t extras_len;
} AvNode;

typedef struct AvTextureSlot {
    uint32_t texture;
    uint32_t uv_set;
    float offset[2];
    float scale[2];
    float rotation;
    uint32_t wrap_s;
    uint32_t wrap_t;
    uint32_t min_filter;
    uint32_t mag_filter;
} AvTextureSlot;

typedef struct AvMaterial {
    const uint8_t* name;
    size_t name_len;
    float base_color[4];
    float emissive[3];
    float metallic;
    float roughness;
    float normal_scale;
    float occlusion_strength;
    float alpha_cutoff;
    uint8_t alpha_mode;
    bool double_sided;
    AvTextureSlot base_color_texture;
    AvTextureSlot normal_texture;
    AvTextureSlot metallic_roughness_texture;
    AvTextureSlot occlusion_texture;
    AvTextureSlot emissive_texture;
    const uint8_t* extras;
    size_t extras_len;
} AvMaterial;

typedef struct AvScene {
    const AvMesh* meshes;
    size_t mesh_count;
    const AvNode* nodes;
    size_t node_count;
    const AvMaterial* materials;
    size_t material_count;
    const AvTexture* textures;
    size_t texture_count;
    const uint32_t* roots;
    size_t root_count;
} AvScene;

typedef struct AvPack {
    uint64_t source_key;
    AvScene scene;
    const AvBlob* blobs;
    size_t blob_count;
    const AvImage* images;
    size_t image_count;
    void* owner;
} AvPack;

bool av_pack_read_bytes(const uint8_t* data, size_t len, AvPack* out_pack, AvError* out_err);
bool av_pack_read(const char* path, AvPack* out_pack, AvError* out_err);
bool av_pack_read_checked(const char* path, uint64_t source_key, uint64_t checksum, AvPack* out_pack, AvError* out_err);
bool av_pack_is_current(const char* path, uint64_t source_key);
bool av_pack_write(const char* path, const AvPack* pack, AvError* out_err);
void av_pack_free(AvPack* pack);
bool av_skin_plan_validate(const uint8_t* json_ptr, size_t json_len, AvPack* out_plan, AvError* out_err);
void av_error_free(AvError* err);

#ifdef __cplusplus
}
#endif
