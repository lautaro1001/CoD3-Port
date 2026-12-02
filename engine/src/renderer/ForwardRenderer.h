#pragma once
// CoD3 Port - Forward+ Renderer
// ==============================
// Implementación del pipeline Forward+ con:
// - Shadow Mapping (CSM)
// - Depth Prepass
// - Forward+ Opaque/Transparent
// - Particle System
// - Post-Process (Bloom, Tonemap, FXAA, TAA)
// - Debug Visualization

#include "Renderer.h"
#include "RenderGraph.h"
#include "dx12/DeviceDX12.h"
#include <array>
#include <vector>

namespace cod3::render {

// -----------------------------------------------------------------------------
// RENDERER CONFIGURATION
// -----------------------------------------------------------------------------
struct ForwardRendererConfig {
    // Shadow
    bool enableShadows = true;
    u32 shadowMapResolution = 2048;
    u32 cascadeCount = 4;
    f32 cascadeSplitLambda = 0.92f;
    f32 shadowBias = 0.005f;
    f32 shadowNormalBias = 0.02f;

    // Lighting
    u32 maxLights = 256;
    bool enableClusteredLighting = true;
    u32 clusterSizeX = 16;
    u32 clusterSizeY = 16;
    u32 clusterSizeZ = 24;

    // Post-process
    bool enableBloom = true;
    bool enableTonemap = true;
    bool enableFXAA = true;
    bool enableTAA = false;
    bool enableMotionBlur = false;
    bool enableVignette = true;
    bool enableColorGrading = true;

    // Debug
    bool debugDraw = false;
    u32 debugViewMode = 0; // 0=normal, 1=depth, 2=normal, 3=shadow, etc.
};

// -----------------------------------------------------------------------------
// PER-FRAME DATA
// -----------------------------------------------------------------------------
struct FrameData {
    // Camera
    Mat4 viewMatrix;
    Mat4 projMatrix;
    Mat4 viewProjMatrix;
    Mat4 invViewMatrix;
    Mat4 invProjMatrix;
    Mat4 invViewProjMatrix;
    Vec3 cameraPosition;
    Vec3 cameraForward;
    f32 nearPlane, farPlane;
    Vec2 viewportSize;
    Vec2 invViewportSize;
    f32 time;
    f32 deltaTime;
    u32 frameIndex;

    // Lighting
    struct LightData {
        Vec4 direction;  // xyz = dir, w = type (0=dir, 1=point, 2=spot)
        Vec4 color;      // rgb = color, w = intensity
        Vec4 params;     // x=range, y=innerAngle, z=outerAngle, w=pad
    } lights[256];
    u32 lightCount = 0;
    Vec4 ambientColor;
    Vec3 fogColor;
    f32 fogStart, fogEnd, fogDensity;

    // Shadows
    std::array<Mat4, 4> shadowViewProj;
    std::array<Vec4, 4> cascadeSplits;
    f32 shadowBias, shadowNormalBias;

    // TAA
    Vec2 jitterOffset;
    Vec2 prevJitterOffset;
    Mat4 prevViewProjMatrix;

    // Clustered
    Vec3 clusterGridDim;
    f32 clusterZNear, clusterZFar;
};

// -----------------------------------------------------------------------------
// RENDER SCENE (visible entities)
// -----------------------------------------------------------------------------
struct RenderScene {
    struct DrawCall {
        MeshHandle mesh;
        u32 submeshIndex;
        MaterialHandle material;
        Mat4 modelMatrix;
        Mat4 prevModelMatrix;
        AABB bounds;
        u32 instanceCount = 1;
        bool castShadow = true;
        u8 renderLayer = 0;
    };

    std::vector<DrawCall> opaqueDraws;
    std::vector<DrawCall> transparentDraws;
    std::vector<DrawCall> shadowDraws;

    // Lights
    std::vector<u32> visibleLights; // indices into FrameData.lights

    // Clusters
    struct Cluster {
        u32 lightOffset;
        u32 lightCount;
    };
    std::vector<Cluster> clusters;
    BufferHandle clusterBuffer;
    BufferHandle clusterLightIndexBuffer;

    // Stats
    u32 drawCalls = 0;
    u32 triangles = 0;
};

// -----------------------------------------------------------------------------
// FORWARD RENDERER
// -----------------------------------------------------------------------------
class ForwardRenderer {
public:
    ForwardRenderer() = default;
    ~ForwardRenderer() = default;

    bool Initialize(IDevice* device, const ForwardRendererConfig& config = {});
    void Shutdown();

    // Main render function
    void RenderFrame(ICommandList* cmdList,
                     const FrameData& frameData,
                     const RenderScene& scene,
                     TextureHandle backBuffer,
                     TextureHandle depthBuffer);

    // Shadow map rendering
    void RenderShadowMaps(ICommandList* cmdList,
                          const FrameData& frameData,
                          const RenderScene& scene);

    // Get resources
    TextureHandle GetShadowMap() const { return shadowMap; }
    TextureHandle GetHDRColor() const { return hdrColor; }

    // Config
    void SetConfig(const ForwardRendererConfig& config) { this->config = config; }
    const ForwardRendererConfig& GetConfig() const { return config; }

    // Debug
    void SetDebugView(u32 mode) { config.debugViewMode = mode; }

private:
    // Pipeline passes
    void RenderDepthPrepass(ICommandList* cmdList,
                            const FrameData& frameData,
                            const RenderScene& scene);

    void RenderForwardOpaque(ICommandList* cmdList,
                             const FrameData& frameData,
                             const RenderScene& scene);

    void RenderForwardTransparent(ICommandList* cmdList,
                                  const FrameData& frameData,
                                  const RenderScene& scene);

    void RenderParticles(ICommandList* cmdList,
                         const FrameData& frameData,
                         const RenderScene& scene);

    void RenderPostProcess(ICommandList* cmdList,
                           const FrameData& frameData,
                           TextureHandle input,
                           TextureHandle output);

    // Compute passes
    void BuildClusterData(ICommandList* cmdList,
                          const FrameData& frameData,
                          const RenderScene& scene);

    void CullLights(ICommandList* cmdList,
                    const FrameData& frameData,
                    const RenderScene& scene);

    // Resource creation
    void CreateResources();
    void CreatePipelines();
    void CreateBindlessResources();

    // Helpers
    void UpdateFrameConstants(ICommandList* cmdList, const FrameData& frameData);
    void BindMaterial(ICommandList* cmdList, MaterialHandle material);

    // Resources
    IDevice* device = nullptr;
    ForwardRendererConfig config;

    // Frame resources (triple buffered)
    struct FrameResources {
        BufferHandle frameConstants;
        BufferHandle lightBuffer;
        BufferHandle materialBuffer;
    };
    std::array<FrameResources, 3> frameResources;
    u32 currentFrame = 0;

    // Pipeline states
    PipelineHandle depthPrepassPSO;
    PipelineHandle shadowPSO;
    PipelineHandle forwardOpaquePSO;
    PipelineHandle forwardTransparentPSO;
    PipelineHandle particlePSO;
    PipelineHandle postProcessPSO;
    PipelineHandle bloomDownsamplePSO;
    PipelineHandle bloomUpsamplePSO;
    PipelineHandle tonemapPSO;
    PipelineHandle fxaaPSO;
    PipelineHandle taaPSO;
    PipelineHandle debugPSO;

    // Root signatures
    void* globalRootSig = nullptr;
    void* materialRootSig = nullptr;
    void* computeRootSig = nullptr;
    void* shadowRootSig = nullptr;

    // Textures
    TextureHandle shadowMap;
    TextureHandle hdrColor;
    TextureHandle hdrColorPrev;
    TextureHandle depthBuffer;
    TextureHandle normalBuffer;
    TextureHandle motionVectorBuffer;
    std::array<TextureHandle, 8> bloomMips;

    // Samplers
    SamplerHandle shadowSampler;
    SamplerHandle linearClampSampler;
    SamplerHandle pointClampSampler;

    // Shaders
    ShaderHandle depthPrepassVS;
    ShaderHandle shadowVS;
    ShaderHandle forwardVS;
    ShaderHandle forwardPS;
    ShaderHandle particleVS;
    ShaderHandle particlePS;
    ShaderHandle postProcessVS;
    ShaderHandle bloomDSPS;
    ShaderHandle bloomUSPS;
    ShaderHandle tonemapPS;
    ShaderHandle fxaaPS;
    ShaderHandle taaPS;
    ShaderHandle debugPS;

    // Cluster buffers
    BufferHandle clusterGridBuffer;
    BufferHandle clusterLightIndexBuffer;
    BufferHandle lightGridBuffer;

    // Stats
    struct Stats {
        u32 drawCalls = 0;
        u32 triangles = 0;
        f32 shadowTime = 0;
        f32 opaqueTime = 0;
        f32 transparentTime = 0;
        f32 postProcessTime = 0;
    } stats;
};

} // namespace cod3::render