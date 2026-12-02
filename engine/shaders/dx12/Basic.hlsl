// CoD3 Port - Basic Shaders (DirectX 12 / HLSL)
// ==============================================
// Shaders base para testing y forward rendering

#include "Common.hlsl"

// -----------------------------------------------------------------------------
// VERTEX SHADER - Basic Triangle / Mesh
// -----------------------------------------------------------------------------
struct VSInput {
    float2 Position : POSITION;
    uint4  Color    : COLOR;  // Packed RGBA8
};

struct VSOutput {
    float4 Position : SV_POSITION;
    float4 Color    : COLOR0;
};

VSOutput VS_Main(VSInput input) {
    VSOutput output;
    output.Position = float4(input.Position, 0.0f, 1.0f);
    output.Color = UnpackColor(input.Color);
    return output;
}

// -----------------------------------------------------------------------------
// PIXEL SHADER - Basic
// -----------------------------------------------------------------------------
float4 PS_Main(VSOutput input) : SV_TARGET {
    return input.Color;
}

// -----------------------------------------------------------------------------
// VERTEX SHADER - Skinned Mesh (CoD3 style)
// -----------------------------------------------------------------------------
struct SkinnedVSInput {
    float3 Position    : POSITION;
    float3 Normal      : NORMAL;
    float2 TexCoord    : TEXCOORD0;
    float4 Tangent     : TANGENT;
    uint4  BoneIndices : BLENDINDICES;
    float4 BoneWeights : BLENDWEIGHT;
};

struct SkinnedVSOutput {
    float4 Position     : SV_POSITION;
    float3 WorldPos     : TEXCOORD0;
    float3 Normal       : TEXCOORD1;
    float2 TexCoord     : TEXCOORD2;
    float3 Tangent      : TEXCOORD3;
    float3 Binormal     : TEXCOORD4;
};

SkinnedVSOutput SkinnedVS_Main(SkinnedVSInput input) {
    SkinnedVSOutput output;

    // Skinning (4 bones max)
    float4x4 blendMatrix = 0;
    blendMatrix += input.BoneWeights.x * g_BoneMatrices[input.BoneIndices.x];
    blendMatrix += input.BoneWeights.y * g_BoneMatrices[input.BoneIndices.y];
    blendMatrix += input.BoneWeights.z * g_BoneMatrices[input.BoneIndices.z];
    blendMatrix += input.BoneWeights.w * g_BoneMatrices[input.BoneIndices.w];

    float4 skinnedPos = mul(float4(input.Position, 1.0), blendMatrix);
    float3 skinnedNormal = mul(input.Normal, (float3x3)blendMatrix);
    float3 skinnedTangent = mul(input.Tangent.xyz, (float3x3)blendMatrix);

    // Transform
    output.Position = mul(skinnedPos, g_ViewProjMatrix);
    output.WorldPos = mul(skinnedPos, g_ModelMatrix).xyz;
    output.Normal = normalize(mul(skinnedNormal, g_NormalMatrix));
    output.TexCoord = input.TexCoord;
    output.Tangent = normalize(mul(skinnedTangent, g_NormalMatrix));
    output.Binormal = cross(output.Normal, output.Tangent) * input.Tangent.w;

    return output;
}

// -----------------------------------------------------------------------------
// PIXEL SHADER - Forward Lighting (CoD3 style)
// -----------------------------------------------------------------------------
struct ForwardPSOutput {
    float4 Color : SV_TARGET0;
    float4 Normal : SV_TARGET1;  // Para deferred/SSAO si se usa
    float4 Depth  : SV_TARGET2;  // Linear depth
};

ForwardPSOutput ForwardPS_Main(SkinnedVSOutput input) {
    ForwardPSOutput output;

    // Sample albedo
    float4 albedo = g_AlbedoMap.Sample(g_Sampler, input.TexCoord);
    if (albedo.a < g_AlphaTestRef) discard;

    // Sample normal map
    float3 normalTS = g_NormalMap.Sample(g_Sampler, input.TexCoord).rgb * 2.0 - 1.0;
    float3x3 tbn = float3x3(input.Tangent, input.Binormal, input.Normal);
    float3 worldNormal = normalize(mul(normalTS, tbn));

    // Lighting
    float3 lighting = ComputeLighting(input.WorldPos, worldNormal, albedo.rgb);

    // Fog
    float fogFactor = ComputeFog(input.WorldPos);
    lighting = lerp(lighting, g_FogColor.rgb, fogFactor);

    // Gamma correction (sRGB)
    lighting = pow(lighting, 1.0 / 2.2);

    output.Color = float4(lighting, albedo.a);
    output.Normal = float4(worldNormal * 0.5 + 0.5, 0);
    output.Depth = float4(LinearDepth(input.Position.z), 0, 0, 0);

    return output;
}

// -----------------------------------------------------------------------------
// VERTEX SHADER - Fullscreen Quad (Post-process)
// -----------------------------------------------------------------------------
struct FSQuadVSInput {
    uint VertexID : SV_VertexID;
};

struct FSQuadVSOutput {
    float4 Position : SV_POSITION;
    float2 TexCoord : TEXCOORD0;
};

FSQuadVSOutput FSQuadVS_Main(FSQuadVSInput input) {
    FSQuadVSOutput output;
    // Triángulo que cubre toda la pantalla
    float2 positions[3] = {
        float2(-1.0, -1.0),
        float2( 3.0, -1.0),
        float2(-1.0,  3.0)
    };
    float2 uvs[3] = {
        float2(0.0, 1.0),
        float2(2.0, 1.0),
        float2(0.0, -1.0)
    };
    output.Position = float4(positions[input.VertexID], 0.0, 1.0);
    output.TexCoord = uvs[input.VertexID];
    return output;
}

// -----------------------------------------------------------------------------
// PIXEL SHADER - Tonemap / Gamma / FXAA
// -----------------------------------------------------------------------------
float4 TonemapPS_Main(FSQuadVSOutput input) : SV_TARGET {
    float4 color = g_SceneColor.Sample(g_Sampler, input.TexCoord);

    // ACES tonemap
    float3 x = max(color.rgb * 0.6 - 0.004, 0.0);
    float3 y = x * (6.2 * x + 0.5) / (x * (6.2 * x + 1.7) + 0.06);
    color.rgb = y;

    // Gamma
    color.rgb = pow(color.rgb, 1.0 / 2.2);

    return color;
}

// -----------------------------------------------------------------------------
// COMPUTE SHADER - Frustum Culling / Particle Update
// -----------------------------------------------------------------------------
[numthreads(64, 1, 1)]
void FrustumCullCS(uint3 dispatchThreadID : SV_DispatchThreadID) {
    uint index = dispatchThreadID.x;
    if (index >= g_InstanceCount) return;

    // Cargar bounding sphere
    float4 sphere = g_BoundingSpheres[index]; // xyz = center, w = radius

    // Test contra frustum planes (6 planes en g_FrustumPlanes)
    for (int i = 0; i < 6; ++i) {
        float4 plane = g_FrustumPlanes[i];
        float dist = dot(plane.xyz, sphere.xyz) + plane.w;
        if (dist < -sphere.w) {
            g_VisibleFlags[index] = 0;
            return;
        }
    }
    g_VisibleFlags[index] = 1;
}

[numthreads(256, 1, 1)]
void ParticleUpdateCS(uint3 dispatchThreadID : SV_DispatchThreadID, float dt : float) {
    uint index = dispatchThreadID.x;
    if (index >= g_ParticleCount) return;

    // Simple particle physics
    Particle p = g_Particles[index];
    p.position += p.velocity * dt;
    p.velocity += p.acceleration * dt;
    p.life -= dt;
    p.size = lerp(p.endSize, p.startSize, p.life / p.maxLife);
    p.color.a = p.life / p.maxLife;

    if (p.life <= 0) {
        p.active = false;
    }
    g_Particles[index] = p;
}