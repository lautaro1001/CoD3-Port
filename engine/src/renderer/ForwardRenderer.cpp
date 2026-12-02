// CoD3 Port - Forward+ Renderer Implementation
// =============================================

#include "ForwardRenderer.h"
#include "dx12/DeviceDX12.h"
#include "dx12/DeviceDX12.cpp.h" // For internal types
#include <algorithm>
#include <cmath>

namespace cod3::render {

// -----------------------------------------------------------------------------
// INITIALIZATION
// -----------------------------------------------------------------------------
bool ForwardRenderer::Initialize(IDevice* dev, const ForwardRendererConfig& cfg) {
    device = dev;
    config = cfg;

    const auto& caps = device->GetCaps();
    log::Info("Initializing Forward+ Renderer");
    log::Info("  Max lights: {}", config.maxLights);
    log::Info("  Shadows: {} ({})", config.enableShadows ? "ON" : "OFF",
              config.enableShadows ? std::to_string(config.shadowMapResolution) : "");
    log::Info("  Clustered: {}", config.enableClusteredLighting ? "ON" : "OFF");
    log::Info("  Post-process: Bloom={}, Tonemap={}, FXAA={}, TAA={}",
              config.enableBloom, config.enableTonemap, config.enableFXAA, config.enableTAA);

    CreateResources();
    CreatePipelines();
    CreateBindlessResources();

    return true;
}

void ForwardRenderer::Shutdown() {
    // Resources released via unique_ptr in Device
    log::Info("Forward+ Renderer shutdown");
}

void ForwardRenderer::CreateResources() {
    // Frame constants (triple buffered)
    for (u32 i = 0; i < 3; ++i) {
        BufferDesc cbDesc;
        cbDesc.size = sizeof(FrameData);
        cbDesc.usage = ResourceUsage::Dynamic;
        cbDesc.debugName = fmt::format("FrameConstants[{}]", i);
        frameResources[i].frameConstants = device->CreateBuffer(cbDesc);

        cbDesc.size = sizeof(FrameData::LightData) * config.maxLights;
        cbDesc.debugName = fmt::format("LightBuffer[{}]", i);
        frameResources[i].lightBuffer = device->CreateBuffer(cbDesc);

        cbDesc.size = 1024 * 256; // Material buffer
        cbDesc.debugName = fmt::format("MaterialBuffer[{}]", i);
        frameResources[i].materialBuffer = device->CreateBuffer(cbDesc);
    }

    // Shadow map
    if (config.enableShadows) {
        TextureDesc shadowDesc;
        shadowDesc.format = Format::D32_SFloat;
        shadowDesc.width = config.shadowMapResolution;
        shadowDesc.height = config.shadowMapResolution;
        shadowDesc.arraySize = config.cascadeCount;
        shadowDesc.usage = ResourceUsage::DepthStencil | ResourceUsage::ShaderResource;
        shadowDesc.initialState = ResourceState::DepthWrite;
        shadowDesc.debugName = "ShadowMap";
        shadowMap = device->CreateTexture(shadowDesc);
    }

    // HDR render targets (double buffered for TAA)
    TextureDesc hdrDesc;
    hdrDesc.format = Format::RGBA16_SFloat;
    hdrDesc.usage = ResourceUsage::RenderTarget | ResourceUsage::ShaderResource;
    hdrDesc.initialState = ResourceState::RenderTarget;
    hdrDesc.debugName = "HDRColor";
    hdrColor = device->CreateTexture(hdrDesc);
    hdrColorPrev = device->CreateTexture(hdrDesc);

    // Depth buffer
    TextureDesc depthDesc;
    depthDesc.format = Format::D32_SFloat;
    depthDesc.usage = ResourceUsage::DepthStencil | ResourceUsage::ShaderResource;
    depthDesc.initialState = ResourceState::DepthWrite;
    depthDesc.debugName = "DepthBuffer";
    depthBuffer = device->CreateTexture(depthDesc);

    // Normal buffer (for SSAO, SSR)
    TextureDesc normalDesc;
    normalDesc.format = Format::RGBA16_SFloat;
    normalDesc.usage = ResourceUsage::RenderTarget | ResourceUsage::ShaderResource;
    normalDesc.initialState = ResourceState::RenderTarget;
    normalDesc.debugName = "NormalBuffer";
    normalBuffer = device->CreateTexture(normalDesc);

    // Motion vectors
    TextureDesc mvDesc;
    mvDesc.format = Format::RG16_SFloat;
    mvDesc.usage = ResourceUsage::RenderTarget | ResourceUsage::ShaderResource;
    mvDesc.initialState = ResourceState::RenderTarget;
    mvDesc.debugName = "MotionVectors";
    motionVectorBuffer = device->CreateTexture(mvDesc);

    // Bloom mip chain
    for (u32 i = 0; i < 8; ++i) {
        TextureDesc bloomDesc;
        bloomDesc.format = Format::RGBA16_SFloat;
        bloomDesc.width = std::max<u32>(1, 1920 >> (i + 1));
        bloomDesc.height = std::max<u32>(1, 1080 >> (i + 1));
        bloomDesc.usage = ResourceUsage::RenderTarget | ResourceUsage::ShaderResource | ResourceUsage::UnorderedAccess;
        bloomDesc.initialState = ResourceState::ShaderResource;
        bloomDesc.debugName = fmt::format("BloomMip[{}]", i);
        bloomMips[i] = device->CreateTexture(bloomDesc);
    }

    // Cluster buffers
    BufferDesc clusterDesc;
    clusterDesc.size = 64 * 64 * 24 * sizeof(u32) * 2; // Cluster grid + light indices
    clusterDesc.usage = ResourceUsage::ShaderResource | ResourceUsage::UnorderedAccess;
    clusterDesc.debugName = "ClusterGrid";
    clusterGridBuffer = device->CreateBuffer(clusterDesc);

    clusterDesc.size = config.maxLights * sizeof(u32);
    clusterDesc.debugName = "ClusterLightIndices";
    clusterLightIndexBuffer = device->CreateBuffer(clusterDesc);

    // Light grid (for clustered forward)
    clusterDesc.size = 64 * 64 * 24 * sizeof(u32);
    clusterDesc.debugName = "LightGrid";
    lightGridBuffer = device->CreateBuffer(clusterDesc);

    // Samplers
    SamplerDesc shadowSamplerDesc;
    shadowSamplerDesc.minFilter = Filter::ComparisonLinear;
    shadowSamplerDesc.magFilter = Filter::ComparisonLinear;
    shadowSamplerDesc.mipFilter = Filter::ComparisonLinear;
    shadowSamplerDesc.addressU = AddressMode::Clamp;
    shadowSamplerDesc.addressV = AddressMode::Clamp;
    shadowSamplerDesc.addressW = AddressMode::Clamp;
    shadowSamplerDesc.comparisonFunc = ComparisonFunc::Less;
    shadowSamplerDesc.maxAnisotropy = 1;
    shadowSampler = device->CreateSampler(shadowSamplerDesc);

    SamplerDesc linearClampDesc;
    linearClampDesc.addressU = AddressMode::Clamp;
    linearClampDesc.addressV = AddressMode::Clamp;
    linearClampDesc.addressW = AddressMode::Clamp;
    linearClampSampler = device->CreateSampler(linearClampDesc);

    SamplerDesc pointClampDesc;
    pointClampDesc.minFilter = Filter::Point;
    pointClampDesc.magFilter = Filter::Point;
    pointClampDesc.mipFilter = Filter::Point;
    pointClampDesc.addressU = AddressMode::Clamp;
    pointClampDesc.addressV = AddressMode::Clamp;
    pointClampSampler = device->CreateSampler(pointClampDesc);
}

void ForwardRenderer::CreatePipelines() {
    // Load shaders (in real implementation, load from .dxil files)
    // For now, assume they're loaded via device->CreateShader()

    // Depth Prepass PSO
    PipelineStateDesc depthDesc;
    depthDesc.debugName = "DepthPrepass";
    depthDesc.topology = PrimitiveTopology::TriangleList;
    depthDesc.rtvFormats = {};
    depthDesc.dsvFormat = Format::D32_SFloat;
    depthDesc.depthEnable = true;
    depthDesc.depthWriteEnable = true;
    depthDesc.depthFunc = ComparisonFunc::Less;
    depthDesc.cullMode = CullMode::Back;
    depthDesc.fillMode = FillMode::Solid;
    depthPrepassPSO = device->CreatePipelineState(depthDesc);

    // Shadow PSO
    PipelineStateDesc shadowDesc = depthDesc;
    shadowDesc.debugName = "ShadowMap";
    shadowDesc.cullMode = CullMode::Front; // Front face culling for shadows
    shadowPSO = device->CreatePipelineState(shadowDesc);

    // Forward Opaque PSO
    PipelineStateDesc forwardDesc;
    forwardDesc.debugName = "ForwardOpaque";
    forwardDesc.topology = PrimitiveTopology::TriangleList;
    forwardDesc.rtvFormats = {Format::RGBA16_SFloat, Format::RGBA16_SFloat, Format::RG16_SFloat};
    forwardDesc.dsvFormat = Format::D32_SFloat;
    forwardDesc.depthEnable = true;
    forwardDesc.depthWriteEnable = true;
    forwardDesc.depthFunc = ComparisonFunc::Equal; // Equal for depth prepass
    forwardDesc.cullMode = CullMode::Back;
    forwardDesc.fillMode = FillMode::Solid;
    forwardDesc.renderTargets[0].blendEnable = false;
    forwardDesc.renderTargets[1].blendEnable = false;
    forwardDesc.renderTargets[2].blendEnable = false;
    forwardOpaquePSO = device->CreatePipelineState(forwardDesc);

    // Forward Transparent PSO
    PipelineStateDesc transDesc = forwardDesc;
    transDesc.debugName = "ForwardTransparent";
    transDesc.depthWriteEnable = false;
    transDesc.depthFunc = ComparisonFunc::LessEqual;
    transDesc.renderTargets[0].blendEnable = true;
    transDesc.renderTargets[0].srcBlend = BlendFactor::SrcAlpha;
    transDesc.renderTargets[0].destBlend = BlendFactor::InvSrcAlpha;
    transDesc.renderTargets[0].blendOp = BlendOp::Add;
    forwardTransparentPSO = device->CreatePipelineState(transDesc);

    // Particle PSO
    PipelineStateDesc particleDesc = transDesc;
    particleDesc.debugName = "Particles";
    particleDesc.renderTargets[0].srcBlend = BlendFactor::SrcAlpha;
    particleDesc.renderTargets[0].destBlend = BlendFactor::One; // Additive
    particlePSO = device->CreatePipelineState(particleDesc);

    // Post-process PSO (fullscreen triangle)
    PipelineStateDesc postDesc;
    postDesc.debugName = "PostProcess";
    postDesc.topology = PrimitiveTopology::TriangleList;
    postDesc.rtvFormats = {Format::RGBA8_UNorm_SRGB};
    postDesc.dsvFormat = Format::Unknown;
    postDesc.depthEnable = false;
    postDesc.cullMode = CullMode::None;
    postDesc.inputLayout.clear(); // No vertex input
    postProcessPSO = device->CreatePipelineState(postDesc);

    // Bloom downsample
    PipelineStateDesc bloomDownDesc = postDesc;
    bloomDownDesc.debugName = "BloomDownsample";
    bloomDownDesc.rtvFormats = {Format::RGBA16_SFloat};
    bloomDownsamplePSO = device->CreatePipelineState(bloomDownDesc);

    // Bloom upsample
    PipelineStateDesc bloomUpDesc = postDesc;
    bloomUpDesc.debugName = "BloomUpsample";
    bloomUpDesc.rtvFormats = {Format::RGBA16_SFloat};
    bloomUpsamplePSO = device->CreatePipelineState(bloomUpDesc);

    // Tonemap
    PipelineStateDesc tonemapDesc = postDesc;
    tonemapDesc.debugName = "Tonemap";
    tonemapDesc.rtvFormats = {Format::RGBA8_UNorm_SRGB};
    tonemapPSO = device->CreatePipelineState(tonemapDesc);

    // FXAA
    PipelineStateDesc fxaaDesc = postDesc;
    fxaaDesc.debugName = "FXAA";
    fxaaPSO = device->CreatePipelineState(fxaaDesc);

    // TAA
    PipelineStateDesc taaDesc = postDesc;
    taaDesc.debugName = "TAA";
    taaPSO = device->CreatePipelineState(taaDesc);

    // Debug
    PipelineStateDesc debugDesc = postDesc;
    debugDesc.debugName = "DebugView";
    debugPSO = device->CreatePipelineState(debugDesc);

    // Root signatures
    // Global root signature (per-frame data)
    dx12::RootSignatureBuilder globalBuilder;
    globalBuilder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_NONE);
    globalBuilder.AddCBV(0, D3D12_SHADER_VISIBILITY_ALL);        // Frame constants
    globalBuilder.AddCBV(1, D3D12_SHADER_VISIBILITY_ALL);        // Light buffer
    globalBuilder.AddDescriptorTable(0, 16, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_SHADER_VISIBILITY_PIXEL); // Textures
    globalBuilder.AddDescriptorTable(16, 16, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_SHADER_VISIBILITY_PIXEL); // Shadow maps
    globalBuilder.AddStaticSampler(0, CD3DX12_STATIC_SAMPLER_DESC(0, D3D12_FILTER_COMPARISON_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP));
    globalBuilder.AddStaticSampler(1, CD3DX12_STATIC_SAMPLER_DESC(1));
    globalRootSig = globalBuilder.Build(device->GetDevice());

    // Material root signature (per-draw)
    dx12::RootSignatureBuilder matBuilder;
    matBuilder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_NONE);
    matBuilder.AddCBV(0, D3D12_SHADER_VISIBILITY_PIXEL); // Material constants
    materialRootSig = matBuilder.Build(device->GetDevice());

    // Shadow root signature
    dx12::RootSignatureBuilder shadowBuilder;
    shadowBuilder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_NONE);
    shadowBuilder.AddCBV(0, D3D12_SHADER_VISIBILITY_VERTEX); // Frame constants
    shadowBuilder.AddCBV(1, D3D12_SHADER_VISIBILITY_VERTEX); // Light constants
    shadowRootSig = shadowBuilder.Build(device->GetDevice());

    // Compute root signature
    dx12::RootSignatureBuilder computeBuilder;
    computeBuilder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_NONE);
    computeBuilder.AddCBV(0, D3D12_SHADER_VISIBILITY_ALL);
    computeBuilder.AddDescriptorTable(0, 16, D3D12_DESCRIPTOR_RANGE_TYPE_UAV, D3D12_SHADER_VISIBILITY_ALL);
    computeRootSig = computeBuilder.Build(device->GetDevice());
}

void ForwardRenderer::CreateBindlessResources() {
    // Descriptor handles will be allocated during render
}

// -----------------------------------------------------------------------------
// MAIN RENDER FUNCTION
// -----------------------------------------------------------------------------
void ForwardRenderer::RenderFrame(ICommandList* cmdList,
                                  const FrameData& frameData,
                                  const RenderScene& scene,
                                  TextureHandle backBuffer,
                                  TextureHandle depthBuffer) {
    // Update frame index
    currentFrame = (currentFrame + 1) % 3;

    // 1. Update frame constants
    UpdateFrameConstants(cmdList, frameData);

    // 2. Build cluster data (compute)
    if (config.enableClusteredLighting) {
        BuildClusterData(cmdList, frameData, scene);
        CullLights(cmdList, frameData, scene);
    }

    // 3. Shadow maps
    if (config.enableShadows) {
        RenderShadowMaps(cmdList, frameData, scene);
    }

    // 4. Depth prepass
    RenderDepthPrepass(cmdList, frameData, scene);

    // 5. Forward opaque
    RenderForwardOpaque(cmdList, frameData, scene);

    // 6. Forward transparent
    RenderForwardTransparent(cmdList, frameData, scene);

    // 7. Particles
    RenderParticles(cmdList, frameData, scene);

    // 7. Post-process
    RenderPostProcess(cmdList, frameData, hdrColor, backBuffer);
}

// -----------------------------------------------------------------------------
// SHADOW MAPS
// -----------------------------------------------------------------------------
void ForwardRenderer::RenderShadowMaps(ICommandList* cmdList,
                                       const FrameData& frameData,
                                       const RenderScene& scene) {
    cmdList->BeginEvent("ShadowMaps");

    // Set shadow PSO
    cmdList->SetPipelineState(device->GetPipelineState(shadowPSO));
    cmdList->SetGraphicsRootSignature(shadowRootSig);

    // Bind frame constants
    auto& frameRes = frameResources[currentFrame];
    cmdList->SetGraphicsRootConstantBufferView(0, frameRes.frameConstants->GetGPUVirtualAddress());
    cmdList->SetGraphicsRootConstantBufferView(1, frameRes.lightBuffer->GetGPUVirtualAddress());

    // Render each cascade
    for (u32 cascade = 0; cascade < config.cascadeCount; ++cascade) {
        // Set render target (shadow map slice)
        TextureHandle cascadeSlice = shadowMap; // Use array slice
        cmdList->OMSetRenderTargets(0, nullptr, false,
                                    &device->GetTexture(cascadeSlice)->GetCPUDescriptorHandleForArraySlice(cascade));

        // Viewport
        Viewport vp{0, 0, (f32)config.shadowMapResolution, (f32)config.shadowMapResolution, 0, 1};
        cmdList->RSSetViewports(1, &vp);

        // Clear depth
        cmdList->ClearDepthStencilView(
            device->GetTexture(cascadeSlice)->GetCPUDescriptorHandleForArraySlice(cascade),
            1, 1.0f, 0);

        // Draw shadow casters
        for (const auto& draw : scene.shadowDraws) {
            if (!draw.castShadow) continue;

            // Set model matrix
            // cmdList->SetGraphicsRoot32BitConstants(2, 64, &draw.modelMatrix, 0);

            // Draw mesh
            // ... bind vertex/index buffers and draw
        }
    }

    cmdList->EndEvent();
}

// -----------------------------------------------------------------------------
// DEPTH PREPASS
// -----------------------------------------------------------------------------
void ForwardRenderer::RenderDepthPrepass(ICommandList* cmdList,
                                         const FrameData& frameData,
                                         const RenderScene& scene) {
    cmdList->BeginEvent("DepthPrepass");

    cmdList->SetPipelineState(device->GetPipelineState(depthPrepassPSO));
    cmdList->SetGraphicsRootSignature(globalRootSig);

    // Bind frame constants
    auto& frameRes = frameResources[currentFrame];
    cmdList->SetGraphicsRootConstantBufferView(0, frameRes.frameConstants->GetGPUVirtualAddress());

    // Set depth target
    cmdList->OMSetRenderTargets(0, nullptr, false,
                                &device->GetTexture(depthBuffer)->GetCPUDescriptorHandle());

    // Clear depth
    cmdList->ClearDepthStencilView(
        device->GetTexture(depthBuffer)->GetCPUDescriptorHandle(),
        1, 1.0f, 0);

    // Viewport
    Viewport vp{0, 0, frameData.viewportSize.x, frameData.viewportSize.y, 0, 1};
    cmdList->RSSetViewports(1, &vp);

    // Draw opaque
    for (const auto& draw : scene.opaqueDraws) {
        // ... draw mesh
    }

    cmdList->EndEvent();
}

// -----------------------------------------------------------------------------
// FORWARD OPAQUE
// -----------------------------------------------------------------------------
void ForwardRenderer::RenderForwardOpaque(ICommandList* cmdList,
                                          const FrameData& frameData,
                                          const RenderScene& scene) {
    cmdList->BeginEvent("ForwardOpaque");

    cmdList->SetPipelineState(device->GetPipelineState(forwardOpaquePSO));
    cmdList->SetGraphicsRootSignature(globalRootSig);

    // Bind frame constants
    auto& frameRes = frameResources[currentFrame];
    cmdList->SetGraphicsRootConstantBufferView(0, frameRes.frameConstants->GetGPUVirtualAddress());
    cmdList->SetGraphicsRootConstantBufferView(1, frameRes.lightBuffer->GetGPUVirtualAddress());

    // Bind textures (bindless)
    // cmdList->SetGraphicsRootDescriptorTable(2, ...);

    // Set render targets (HDR + Normal + Motion Vectors)
    u64 rtvs[3] = {
        device->GetTexture(hdrColor)->GetCPUDescriptorHandle(),
        device->GetTexture(normalBuffer)->GetCPUDescriptorHandle(),
        device->GetTexture(motionVectorBuffer)->GetCPUDescriptorHandle()
    };
    cmdList->OMSetRenderTargets(3, rtvs, false,
                                &device->GetTexture(depthBuffer)->GetCPUDescriptorHandle());

    // Clear
    f32 clearColor[4] = {0, 0, 0, 1};
    cmdList->ClearRenderTargetView(rtvs[0], clearColor);
    cmdList->ClearRenderTargetView(rtvs[1], clearColor);
    cmdList->ClearRenderTargetView(rtvs[2], clearColor);

    // Viewport
    Viewport vp{0, 0, frameData.viewportSize.x, frameData.viewportSize.y, 0, 1};
    cmdList->RSSetViewports(1, &vp);

    // Draw opaque meshes
    for (const auto& draw : scene.opaqueDraws) {
        // Bind material
        BindMaterial(cmdList, draw.material);

        // Set model matrix
        // cmdList->SetGraphicsRoot32BitConstants(2, 64, &draw.modelMatrix, 0);

        // Draw mesh
        stats.drawCalls++;
        stats.triangles += draw.indexCount / 3;
    }

    cmdList->EndEvent();
}

// -----------------------------------------------------------------------------
// FORWARD TRANSPARENT
// -----------------------------------------------------------------------------
void ForwardRenderer::RenderForwardTransparent(ICommandList* cmdList,
                                               const FrameData& frameData,
                                               const RenderScene& scene) {
    if (scene.transparentDraws.empty()) return;

    cmdList->BeginEvent("ForwardTransparent");

    cmdList->SetPipelineState(device->GetPipelineState(forwardTransparentPSO));
    cmdList->SetGraphicsRootSignature(globalRootSig);

    // Bind frame constants
    auto& frameRes = frameResources[currentFrame];
    cmdList->SetGraphicsRootConstantBufferView(0, frameRes.frameConstants->GetGPUVirtualAddress());
    cmdList->SetGraphicsRootConstantBufferView(1, frameRes.lightBuffer->GetGPUVirtualAddress());

    // Sort transparent draws back-to-front (CPU sort for now)
    std::vector<RenderScene::DrawCall> sortedDraws = scene.transparentDraws;
    std::sort(sortedDraws.begin(), sortedDraws.end(),
              [&frameData](const auto& a, const auto& b) {
                  f32 distA = Vec3Distance(frameData.cameraPosition, a.bounds.Center());
                  f32 distB = Vec3Distance(frameData.cameraPosition, b.bounds.Center());
                  return distA > distB;
              });

    // Set render targets
    u64 rtvs[3] = {
        device->GetTexture(hdrColor)->GetCPUDescriptorHandle(),
        device->GetTexture(normalBuffer)->GetCPUDescriptorHandle(),
        device->GetTexture(motionVectorBuffer)->GetCPUDescriptorHandle()
    };
    cmdList->OMSetRenderTargets(3, rtvs, false,
                                &device->GetTexture(depthBuffer)->GetCPUDescriptorHandle());

    // Draw transparent
    for (const auto& draw : sortedDraws) {
        BindMaterial(cmdList, draw.material);
        stats.drawCalls++;
        stats.triangles += draw.indexCount / 3;
    }

    cmdList->EndEvent();
}

// -----------------------------------------------------------------------------
// PARTICLES
// -----------------------------------------------------------------------------
void ForwardRenderer::RenderParticles(ICommandList* cmdList,
                                      const FrameData& frameData,
                                      const RenderScene& scene) {
    // Implement particle rendering
    cmdList->BeginEvent("Particles");
    cmdList->EndEvent();
}

// -----------------------------------------------------------------------------
// POST PROCESS
// -----------------------------------------------------------------------------
void ForwardRenderer::RenderPostProcess(ICommandList* cmdList,
                                        const FrameData& frameData,
                                        TextureHandle input,
                                        TextureHandle output) {
    cmdList->BeginEvent("PostProcess");

    TextureHandle currentInput = input;
    TextureHandle currentOutput = hdrColor;

    // 1. Bloom downsample chain
    if (config.enableBloom) {
        cmdList->BeginEvent("BloomDownsample");
        cmdList->SetPipelineState(device->GetPipelineState(bloomDownsamplePSO));
        cmdList->SetGraphicsRootSignature(globalRootSig);

        for (u32 i = 0; i < 6; ++i) {
            // Downsample with threshold
            // currentOutput = bloomMips[i];
            // Draw fullscreen triangle
            currentInput = currentOutput;
        }
        cmdList->EndEvent();

        cmdList->BeginEvent("BloomUpsample");
        cmdList->SetPipelineState(device->GetPipelineState(bloomUpsamplePSO));
        for (int i = 5; i >= 0; --i) {
            // Upsample and blend
        }
        cmdList->EndEvent();
    }

    // 2. Tonemap + Color grading
    if (config.enableTonemap) {
        cmdList->BeginEvent("Tonemap");
        cmdList->SetPipelineState(device->GetPipelineState(tonemapPSO));
        cmdList->SetGraphicsRootSignature(globalRootSig);

        // Bind HDR color + bloom
        // Draw fullscreen triangle to output (or intermediate)
        currentInput = currentOutput;
        cmdList->EndEvent();
    }

    // 3. TAA
    if (config.enableTAA) {
        cmdList->BeginEvent("TAA");
        cmdList->SetPipelineState(device->GetPipelineState(taaPSO));
        // Bind current + previous frame + motion vectors
        // Output to hdrColor
        cmdList->EndEvent();
    }

    // 4. FXAA
    if (config.enableFXAA) {
        cmdList->BeginEvent("FXAA");
        cmdList->SetPipelineState(device->GetPipelineState(fxaaPSO));
        // Bind input, output to final
        cmdList->EndEvent();
    }

    // 5. Final present (copy to back buffer)
    if (output.id != 0) {
        cmdList->BeginEvent("Present");
        // Blit currentInput to output
        cmdList->EndEvent();
    }

    cmdList->EndEvent();
}

// -----------------------------------------------------------------------------
// CLUSTERED LIGHTING
// -----------------------------------------------------------------------------
void ForwardRenderer::BuildClusterData(ICommandList* cmdList,
                                       const FrameData& frameData,
                                       const RenderScene& scene) {
    cmdList->BeginEvent("BuildClusters");

    cmdList->SetComputeRootSignature(computeRootSig);
    // Dispatch cluster build shader
    // Build 3D grid of clusters, assign lights to clusters

    cmdList->EndEvent();
}

void ForwardRenderer::CullLights(ICommandList* cmdList,
                                 const FrameData& frameData,
                                 const RenderScene& scene) {
    cmdList->BeginEvent("CullLights");

    cmdList->SetComputeRootSignature(computeRootSig);
    // Dispatch light culling shader
    // For each cluster, test lights against frustum

    cmdList->EndEvent();
}

// -----------------------------------------------------------------------------
// HELPERS
// -----------------------------------------------------------------------------
void ForwardRenderer::UpdateFrameConstants(ICommandList* cmdList, const FrameData& frameData) {
    auto& frameRes = frameResources[currentFrame];
    frameRes.frameConstants->UpdateData(&frameData, sizeof(FrameData));
}

void ForwardRenderer::BindMaterial(ICommandList* cmdList, MaterialHandle material) {
    // Bind material constants and textures
    cmdList->SetGraphicsRootSignature(materialRootSig);
    // cmdList->SetGraphicsRootConstantBufferView(0, materialBuffer->GetGPUVirtualAddress() + offset);
}

} // namespace cod3::render