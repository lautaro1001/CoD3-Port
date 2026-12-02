// CoD3 Port - Common Shader Definitions (HLSL)
// =============================================
// Shared constants, structures, functions entre shaders

#ifndef COD3_COMMON_HLSL
#define COD3_COMMON_HLSL

// -----------------------------------------------------------------------------
// CONSTANT BUFFER REGISTERS (b#)
// -----------------------------------------------------------------------------
#define CB_MODEL         register(b0)  // Per-draw: model, normal matrix
#define CB_VIEW          register(b1)  // Per-frame: view, proj, camera
#define CB_LIGHT         register(b2)  // Per-frame: lights, ambient, fog
#define CB_MATERIAL      register(b3)  // Per-material: params
#define CB_BONES         register(b4)  // Per-skinned: bone matrices
#define CB_POST          register(b5)  // Post-process params

// -----------------------------------------------------------------------------
// TEXTURE REGISTERS (t#)
// -----------------------------------------------------------------------------
#define TEX_ALBEDO       register(t0)
#define TEX_NORMAL       register(t1)
#define TEX_ROUGHNESS    register(t2)
#define TEX_METALLIC     register(t3)
#define TEX_AO           register(t4)
#define TEX_EMISSIVE     register(t5)
#define TEX_DETAIL       register(t6)
#define TEX_MASK         register(t7)
#define TEX_SHADOW       register(t8)
#define TEX_ENVIRONMENT  register(t9)
#define TEX_IRRADIANCE   register(t10)
#define TEX_PREFILTER    register(t11)
#define TEX_BRDFLUT      register(t12)
#define TEX_SCENE_COLOR  register(t13)
#define TEX_SCENE_DEPTH  register(t14)
#define TEX_SCENE_NORMAL register(t15)

// -----------------------------------------------------------------------------
// SAMPLER REGISTERS (s#)
// -----------------------------------------------------------------------------
#define SAM_LINEAR_WRAP      register(s0)
#define SAM_LINEAR_CLAMP     register(s1)
#define SAM_POINT_WRAP       register(s2)
#define SAM_POINT_CLAMP      register(s3)
#define SAM_ANISO_WRAP       register(s4)
#define SAM_ANISO_CLAMP      register(s5)
#define SAM_SHADOW_COMP      register(s6)
#define SAM_SHADOW_POINT     register(s7)

// -----------------------------------------------------------------------------
// UAV REGISTERS (u#)
// -----------------------------------------------------------------------------
#define UAV_INSTANCE_DATA  register(u0)
#define UAV_PARTICLE_DATA  register(u1)
#define UAV_FRUSTUM_CULL   register(u2)

// -----------------------------------------------------------------------------
// CONSTANT BUFFER STRUCTS
// -----------------------------------------------------------------------------
cbuffer ModelCB : CB_MODEL {
    float4x4 g_ModelMatrix;
    float4x4 g_ModelViewMatrix;
    float4x4 g_ModelViewProjMatrix;
    float4x4 g_NormalMatrix;        // inverse-transpose 3x3
    float4x4 g_PrevModelViewProj;   // Para motion vectors
};

cbuffer ViewCB : CB_VIEW {
    float4x4 g_ViewMatrix;
    float4x4 g_ProjMatrix;
    float4x4 g_ViewProjMatrix;
    float4x4 g_InvViewMatrix;
    float4x4 g_InvProjMatrix;
    float4x4 g_InvViewProjMatrix;
    float3   g_CameraPosition;
    float    g_NearPlane;
    float3   g_CameraForward;
    float    g_FarPlane;
    float2   g_ViewportSize;
    float2   g_InvViewportSize;
    float    g_Time;
    float    g_DeltaTime;
    float2   g_FrameJitter;         // Para TAA
    uint     g_FrameIndex;
};

cbuffer LightCB : CB_LIGHT {
    float4   g_LightDirection[MAX_LIGHTS];
    float4   g_LightColor[MAX_LIGHTS];      // rgb = color, w = intensity
    float4   g_LightParams[MAX_LIGHTS];     // x=type, y=range, z=innerAngle, w=outerAngle
    float4   g_AmbientColor;                // rgb = color, w = intensity
    float3   g_FogColor;
    float    g_FogStart;
    float    g_FogEnd;
    float    g_FogDensity;
    uint     g_ActiveLightCount;
    float3   _pad;
};

cbuffer MaterialCB : CB_MATERIAL {
    float4   g_MaterialAlbedo;          // Base color + alpha
    float4   g_MaterialParams;          // x=roughness, y=metallic, z=ao, w=alphaRef
    float4   g_MaterialEmissive;        // Emissive color * intensity
    float4   g_MaterialTilingOffset;    // xy = tiling, zw = offset
    uint     g_MaterialFlags;           // Bitflags: normalMap, detailMap, etc.
    float3   _pad;
};

cbuffer BonesCB : CB_BONES {
    float4x4 g_BoneMatrices[MAX_BONES];
};

cbuffer PostCB : CB_POST {
    float4   g_TonemapParams;           // exposure, whitePoint, etc.
    float4   g_BloomParams;             // threshold, intensity, etc.
    float4   g_FXAAParams;              // spanMax, reduceMin, reduceMul
    float4   g_TAAParams;               // jitter, blend, etc.
    float4   g_VignetteParams;
    float4   g_ColorGradeParams;
};

// -----------------------------------------------------------------------------
// RESOURCE DECLARATIONS
// -----------------------------------------------------------------------------
Texture2D<float4> g_AlbedoMap        : TEX_ALBEDO;
Texture2D<float4> g_NormalMap        : TEX_NORMAL;
Texture2D<float>  g_RoughnessMap     : TEX_ROUGHNESS;
Texture2D<float>  g_MetallicMap      : TEX_METALLIC;
Texture2D<float>  g_AOMap            : TEX_AO;
Texture2D<float4> g_EmissiveMap      : TEX_EMISSIVE;
Texture2D<float4> g_DetailMap        : TEX_DETAIL;
Texture2D<float4> g_MaskMap          : TEX_MASK;
Texture2D<float>  g_ShadowMap        : TEX_SHADOW;
TextureCube<float4> g_EnvironmentMap : TEX_ENVIRONMENT;
TextureCube<float4> g_IrradianceMap  : TEX_IRRADIANCE;
TextureCube<float4> g_PrefilterMap   : TEX_PREFILTER;
Texture2D<float4> g_BRDFLUT          : TEX_BRDFLUT;
Texture2D<float4> g_SceneColor       : TEX_SCENE_COLOR;
Texture2D<float>  g_SceneDepth       : TEX_SCENE_DEPTH;
Texture2D<float4> g_SceneNormal      : TEX_SCENE_NORMAL;

SamplerState g_Sampler               : SAM_LINEAR_WRAP;
SamplerState g_SamplerClamp          : SAM_LINEAR_CLAMP;
SamplerState g_SamplerPoint          : SAM_POINT_WRAP;
SamplerState g_SamplerPointClamp     : SAM_POINT_CLAMP;
SamplerState g_SamplerAniso          : SAM_ANISO_WRAP;
SamplerState g_SamplerAnisoClamp     : SAM_ANISO_CLAMP;
SamplerComparisonState g_SamplerShadow : SAM_SHADOW_COMP;
SamplerComparisonState g_SamplerShadowPoint : SAM_SHADOW_POINT;

// Structured buffers
StructuredBuffer<float4> g_BoundingSpheres : UAV_INSTANCE_DATA;
RWStructuredBuffer<uint> g_VisibleFlags    : UAV_FRUSTUM_CULL;

struct Particle {
    float3 position;
    float3 velocity;
    float3 acceleration;
    float  life;
    float  maxLife;
    float  startSize;
    float  endSize;
    float4 startColor;
    float4 endColor;
    bool   active;
};
StructuredBuffer<Particle> g_Particles : UAV_PARTICLE_DATA;

// -----------------------------------------------------------------------------
// CONSTANTS
// -----------------------------------------------------------------------------
#define MAX_LIGHTS    16
#define MAX_BONES     128
#define MAX_INSTANCES 10000

// -----------------------------------------------------------------------------
// UTILITY FUNCTIONS
// -----------------------------------------------------------------------------
float4 UnpackColor(uint packed) {
    return float4(
        (packed & 0xFF) / 255.0,
        ((packed >> 8) & 0xFF) / 255.0,
        ((packed >> 16) & 0xFF) / 255.0,
        ((packed >> 24) & 0xFF) / 255.0
    );
}

float LinearDepth(float z) {
    return g_NearPlane * g_FarPlane / (g_FarPlane - z * (g_FarPlane - g_NearPlane));
}

float3 ReconstructPosition(float2 uv, float linearDepth) {
    float4 clipPos = float4(uv * 2.0 - 1.0, 0, 1);
    clipPos.z = (2.0 * linearDepth - g_NearPlane - g_FarPlane) / (g_FarPlane - g_NearPlane);
    float4 viewPos = mul(g_InvProjMatrix, clipPos);
    viewPos /= viewPos.w;
    return mul(g_InvViewMatrix, float4(viewPos.xyz, 1)).xyz;
}

float3 ComputeLighting(float3 worldPos, float3 normal, float3 albedo) {
    float3 lighting = g_AmbientColor.rgb * g_AmbientColor.a * albedo;

    for (uint i = 0; i < g_ActiveLightCount; ++i) {
        float4 lightDir = g_LightDirection[i];
        float4 lightCol = g_LightColor[i];
        float4 lightParam = g_LightParams[i];

        float3 L = normalize(-lightDir.xyz);
        float NdotL = max(0.0, dot(normal, L));

        // Attenuation
        float dist = length(worldPos - lightDir.xyz * lightParam.y); // Para directional, lightDir.w = 0
        float attenuation = 1.0;
        if (lightParam.x == 1) { // Point light
            attenuation = saturate(1.0 - dist / lightParam.y);
            attenuation *= attenuation;
        } else if (lightParam.x == 2) { // Spot light
            float3 spotDir = normalize(lightDir.xyz);
            float spotCos = dot(-L, spotDir);
            float outerCos = cos(lightParam.w);
            float innerCos = cos(lightParam.z);
            float spotFactor = smoothstep(outerCos, innerCos, spotCos);
            attenuation = saturate(1.0 - dist / lightParam.y);
            attenuation *= attenuation * spotFactor;
        }

        float3 diffuse = lightCol.rgb * lightCol.a * albedo * NdotL * attenuation;

        // Specular (Blinn-Phong simple)
        float3 V = normalize(g_CameraPosition - worldPos);
        float3 H = normalize(L + V);
        float NdotH = max(0.0, dot(normal, H));
        float specular = pow(NdotH, 32.0) * lightCol.a * attenuation * g_MaterialParams.y; // metallic

        lighting += diffuse + float3(specular);
    }

    return lighting;
}

float ComputeFog(float3 worldPos) {
    float dist = distance(worldPos, g_CameraPosition);
    if (g_FogDensity > 0) {
        return 1.0 - exp(-g_FogDensity * dist * dist);
    } else {
        return saturate((dist - g_FogStart) / (g_FogEnd - g_FogStart));
    }
}

// Alpha test reference (CoD3 usa alpha test para folaje/partículas)
float g_AlphaTestRef = 0.5;

#endif // COD3_COMMON_HLSL