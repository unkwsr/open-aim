R"(
cbuffer Camera : register(b0) {
    row_major float4x4 camera;
    AgentShadowParams agentShadows;
    SsaoParams ssaoParams;
};

struct Vertex {
    float4 position : SV_POSITION;
    float4 color : COLOR;
    float3 world : TEXCOORD0;
    float depth : TEXCOORD1;
};

Vertex vs(float3 position : POSITION, float4 color : COLOR) {
    Vertex output;
    output.position = mul(float4(position, 1), camera);
    output.color = color;
    output.world = position;
    output.depth = output.position.w;
    return output;
}

float4 ps(Vertex vertex) : SV_TARGET {
    float3 normal = normalize(cross(ddy(vertex.world), ddx(vertex.world)));
    float visibility = agent_ground_visibility(vertex.world, normal, agentShadows);
    visibility *= sample_ssao(vertex.position.xy, vertex.depth, ssaoParams);
    return float4(vertex.color.rgb * visibility, vertex.color.a);
}

float ssao_ps(ScreenVertex input) : SV_Target {
    return horizon_ssao(input.position.xy, ssaoParams);
}
)"
