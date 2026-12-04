R"(
struct AgentShadowParams {
    float4 capsules[4];
    float4 blob;
    float4 light;
    float4 capsuleTuning;
    uint count;
    uint mode;
    float sourceAngleTan;
    float contactStrength;
};

struct AgentShadow {
    float4 feetScale;
    float4 rightHeight;
};

StructuredBuffer<AgentShadow> agentCasters : register(t14);

float capsule_occlusion(float3 receiver, float3 sun, float3 center, float halfSegment,
                        float radius, float sourceAngleTan, float2 penumbra) {
    float3 delta = center - receiver;
    float3 axis = float3(0, 1, 0) - sun * sun.y;
    float3 projected = delta - sun * dot(delta, sun);
    float t = clamp(-dot(projected, axis) / max(dot(axis, axis), 1e-5),
                    -halfSegment, halfSegment);
    float distanceToLight = dot(delta + float3(0, t, 0), sun);
    float width = clamp(distanceToLight * sourceAngleTan, penumbra.x, penumbra.y);
    float distanceToCapsule = length(projected + axis * t);
    return (1 - smoothstep(radius - width, radius + width, distanceToCapsule)) *
           smoothstep(-radius, 0, distanceToLight);
}

float agent_ground_visibility(float3 world, float3 normal, AgentShadowParams params) {
    [branch] if (params.count == 0) {
        return 1;
    }
    float visibility = 1;
    float3 sun = normalize(float3(params.light.x, max(params.light.y, params.capsuleTuning.w), params.light.z));
    float floorFacing = smoothstep(.15, .65, normal.y);
    float sunFacing = smoothstep(0, .25, dot(normal, sun));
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
        if (params.mode == 1) {
            visibility = min(visibility, 1 - fade * indirect * params.blob.y);
            continue;
        }
        if (horizontal > 8 * scale) {
            continue;
        }
        float direct = 0;
        [unroll] for (uint j = 0; j < 4; ++j) {
            float4 capsule = params.capsules[j];
            float3 center = caster.feetScale.xyz;
            center.xz += caster.rightHeight.xy * (capsule.y * scale);
            center.y += capsule.x * caster.rightHeight.z;
            float radius = capsule.z * scale;
            float halfSegment = max(0, capsule.w * caster.rightHeight.z - radius);
            direct = max(direct, capsule_occlusion(world, sun, center, halfSegment, radius,
                                                  params.sourceAngleTan, params.capsuleTuning.yz * scale));
        }
        float shadow = 1 - (1 - params.capsuleTuning.x * sunFacing * direct) * (1 - params.contactStrength * indirect);
        visibility = min(visibility, 1 - fade * shadow);
    }
    return visibility;
}
)"
