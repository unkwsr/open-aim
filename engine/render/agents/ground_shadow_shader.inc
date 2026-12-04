R"(
struct AgentShadowParams {
    float4 blob;
    uint count;
    uint mode;
    float contactStrength;
    float padding;
};

struct AgentShadow {
    float4 feetScale;
};

StructuredBuffer<AgentShadow> agentCasters : register(t14);

float agent_ground_visibility(float3 world, float3 normal, AgentShadowParams params) {
    [branch] if (params.count == 0) {
        return 1;
    }
    float visibility = 1;
    float floorFacing = smoothstep(.15, .65, normal.y);
    [loop] for (uint i = 0; i < params.count; ++i) {
        AgentShadow caster = agentCasters[i];
        float scale = caster.feetScale.w;
        float3 offset = world - caster.feetScale.xyz;
        if (offset.y < -1.5 * scale || offset.y > 2.4 * scale) {
            continue;
        }
        float below = max(-offset.y, 0);
        float fade = 1 - smoothstep(.1 * scale, 1.5 * scale, below);
        float blobRadius = params.blob.x * scale;
        float horizontal = length(offset.xz);
        float indirect = (1 - smoothstep(blobRadius * (1 - params.blob.z), blobRadius, horizontal)) *
                         (1 - smoothstep(.14 * scale, .25 * scale, offset.y)) * floorFacing;
        visibility = min(visibility, 1 - fade * indirect * params.blob.y);
    }
    return visibility;
}
)"
