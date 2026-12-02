# CoD3 Port - Arquitectura del Renderer
========================================

Documentación de la arquitectura del renderer moderno (DirectX 12 / Vulkan)
diseñado para replicar y extender el pipeline visual de CoD3 PS2.

---

## 1. Visión General
====================

### Objetivos
- **Paridad visual** con CoD3 PS2 original (lighting, alpha test, fog, etc.)
- **Performance moderna**: 60+ FPS @ 4K en GPU mid-range
- **Extensibilidad**: PBR, deferred, ray tracing opcional
- **Multi-backend**: DX12 (primario) + Vulkan (opcional)

### Pipeline Seleccionado: **Forward+ con Tile/Cluster Culling**
```
┌─────────────────────────────────────────────────────────────────┐
│                      FRAME GRAPH (Render Graph)                 │
├─────────────────────────────────────────────────────────────────┤
│  1. SHADOW PASS          │  Depth-only, cascaded shadow maps   │
│  2. DEPTH PREPASS        │  Z-prepass (early-z, occlusion)     │
│  3. FORWARD+ OPAQUE      │  Clustered forward, material sort   │
│  4. FORWARD+ TRANSPARENT │  Depth-sorted, OIT o alpha-to-cov   │
│  5. PARTICLES            │  GPU compute simulate + render      │
│  6. POST PROCESS         │  Bloom, Tonemap, FXAA, TAA, Motion  │
│  7. UI                   │  Dear ImGui + game UI               │
└─────────────────────────────────────────────────────────────────┘
```

### Por qué Forward+ (no Deferred)
- **CoD3 era forward**: Lighting simple (pocos lights, vertex/pixel lighting)
- **Alpha test masivo**: Foliage, grates, decals - deferred es doloroso
- **Menos bandwidth**: No G-buffer fat (solo depth prepass)
- **MSAA nativo**: Forward soporta MSAA; deferred requiere resolve manual
- **VR/Forward rendering**: Compatible con single-pass stereo

---

## 2. Backend Abstraction (Renderer.h)
======================================

### Interfaces Principales
```cpp
// Device - Factory + capacidades
class IDevice {
    CreateBuffer(), CreateTexture(), CreatePipelineState()...
    ExecuteCommandLists(), Present(), WaitForIdle()...
};

// Resources - Opacos, backend-specific
class IBuffer    { Map(), Unmap(), UpdateData()... };
class ITexture   { GetFormat(), GetWidth()... };
class ISampler   { ... };
class IPipelineState { ... };
class IShader    { GetBytecode()... };

// CommandList - Recording
class ICommandList {
    ResourceBarrier(), SetPipelineState(), Set*Root*()...
    DrawInstanced(), DrawIndexedInstanced(), Dispatch()...
    OMSetRenderTargets(), Clear*(), RSSetViewports()...
    BeginEvent(), EndEvent(), SetMarker() // PIX
};
```

### Resource Usage Flags
```cpp
enum class ResourceUsage : u8 {
    Immutable      = 0,  // GPU read-only, upload once
    Dynamic        = 1,  // CPU write frequent (dynamic VB/IB, CB)
    Staging        = 2,  // CPU readback
    RenderTarget   = 4,  // RTV
    DepthStencil   = 8,  // DSV
    ShaderResource = 16, // SRV
    UnorderedAccess= 32, // UAV
    IndirectArg    = 64, // DrawIndirect args
};
```

### Resource States (para barriers)
```cpp
enum class ResourceState : u16 {
    Common, VertexBuffer, IndexBuffer, ConstantBuffer,
    ShaderResource, StreamOutput, RenderTarget,
    DepthRead, DepthWrite, UnorderedAccess,
    IndirectArg, CopySrc, CopyDest, ResolveSrc, ResolveDest, Present,
    GenericRead = ShaderResource|VertexBuffer|IndexBuffer|ConstantBuffer,
};
```

---

## 3. DirectX 12 Implementation (dx12/)
========================================

### Arquitectura Clave

#### Descriptor Heaps
```
CBV_SRV_UAV Heap (Shader Visible)  : 4096 descriptors  [Tier 1+]
SAMPLER Heap (Shader Visible)      : 256 descriptors
RTV Heap (CPU Only)                : 32 descriptors  (back buffers + RTs)
DSV Heap (CPU Only)                : 8 descriptors   (depth buffers)
```

**Bindless Design**: Todos los recursos en CBV_SRV_UAV heap, índices en root signature.

#### Root Signatures
```cpp
// Common Graphics Root Signature (slot 0)
RootSig_Graphics:
  [0] CBV(b0)        : Model constants (per-draw)
  [1] CBV(b1)        : View/Proj constants (per-frame)
  [2] CBV(b2)        : Light constants (per-frame)
  [3] DescriptorTable(t0-t15, SRV) : Textures (bindless)
  [4] StaticSamplers(s0-s7)        : Samplers

// Compute Root Signature
RootSig_Compute:
  [0] CBV(b0)        : Dispatch constants
  [1] DescriptorTable(t0-t31, SRV) : Read-only resources
  [2] DescriptorTable(u0-u7, UAV)  : Write resources
```

#### Command Allocator Pool
- Pool por queue type (Graphics, Compute, Copy)
- Ring buffer de allocators sincronizado con fence
- `RequestAllocator(fenceValue)` devuelve allocator libre

#### Upload Buffer Ring
- Buffer UPLOAD heap grande (ej. 16MB × 3 frames)
- Suballocación lineal por frame
- Para constant buffers dinámicos, vertex data streaming

### Resource Barriers (DX12)
```cpp
// Helper para transitions
void ResourceBarrier(IResource* res, ResourceState before, ResourceState after) {
    D3D12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(
        res->GetNative(), ToD3D12(before), ToD3D12(after));
    cmdList->ResourceBarrier(1, &barrier);
    res->SetCurrentState(after);
}
```

### Pipeline State Objects (PSO)
- Creación upfront (no en frame)
- Cache por hash de `PipelineStateDesc`
- Root signature compartida cuando posible

---

## 4. Mapeo PS2 GS → DX12/Vulkan
==================================

| PS2 GS Feature | DX12 Equivalente | Notas |
|----------------|------------------|-------|
| VU1 Microcode (vertex transform) | Vertex Shader / Mesh Shader | Reimplementar skinning, transform |
| GS Packet (primitives) | DrawIndexedInstanced / Mesh Shader |  |
| Swizzled Textures | Des-swizzle CPU → BCn GPU | Preproceso en asset pipeline |
| Paletted Textures (PSMT4/8) | Shader lookup (palette texture) | Palette en t0, index en t1 |
| Alpha Test (no blend) | `clip(alpha < ref)` en PS | `AlphaToCoverage` para MSAA |
| Vertex Lighting | Pixel shader lighting | CoD3 usaba vertex lighting; modern pixel |
| Fog (GS register) | Shader uniform + computation | Linear/exp/exp2 |
| Stencil Shadows | Shadow mapping (CSM) | CoD3 no tenía sombras dinámicas |
| VU1 Skinning | GPU Skinning (vertex shader) | 4 bones max, uniform buffer |
| Post-process (GS) | Compute shaders | Bloom, tone, FXAA, TAA |

### PS2 GS Limitations → Modern Solutions
| Limitación PS2 | Solución Moderna |
|----------------|------------------|
| 4 MB VRAM | Virtual texturing, streaming |
| No programmable shaders | Full HLSL/GLSL |
| Fixed function blending | Custom blend states |
| No MSAA | MSAA 2x/4x/8x nativo |
| No depth texture | Depth buffer como SRV |
| Single render target | MRT (hasta 8) |

---

## 5. Shader System
===================

### Constant Buffers (Registers)
```hlsl
// b0 - Model (per-draw)
cbuffer ModelCB : register(b0) {
    float4x4 g_ModelMatrix;
    float4x4 g_ModelViewProjMatrix;
    float4x4 g_NormalMatrix;
    float4x4 g_PrevModelViewProj; // Motion vectors
};

// b1 - View (per-frame)
cbuffer ViewCB : register(b1) {
    float4x4 g_ViewProjMatrix;
    float3   g_CameraPosition;
    float2   g_ViewportSize;
    float    g_Time;
    uint     g_FrameIndex;
};

// b2 - Light (per-frame)
cbuffer LightCB : register(b2) {
    float4   g_LightDirection[MAX_LIGHTS];
    float4   g_LightColor[MAX_LIGHTS];
    float4   g_AmbientColor;
    float3   g_FogColor; float g_FogStart, g_FogEnd;
    uint     g_ActiveLightCount;
};

// b4 - Bones (per-skinned-draw)
cbuffer BonesCB : register(b4) {
    float4x4 g_BoneMatrices[MAX_BONES]; // 128 max
};
```

### Texture Registers (Bindless via Descriptor Table)
```hlsl
// t0-t15 en descriptor table (root param 3)
Texture2D<float4> g_AlbedoMap        : register(t0);
Texture2D<float4> g_NormalMap        : register(t1);
Texture2D<float>  g_RoughnessMap     : register(t2);
Texture2D<float>  g_MetallicMap      : register(t3);
Texture2D<float>  g_AOMap            : register(t4);
Texture2D<float4> g_EmissiveMap      : register(t5);
// ... t6-t15 disponibles
```

### Samplers (Static en Root Signature)
```hlsl
// s0-s7 static samplers
SamplerState g_SamplerLinearWrap    : register(s0);
SamplerState g_SamplerLinearClamp   : register(s1);
SamplerState g_SamplerPointWrap     : register(s2);
SamplerState g_SamplerPointClamp    : register(s3);
SamplerState g_SamplerAnisoWrap     : register(s4);
SamplerComparisonState g_SamplerShadow : register(s5);
```

### Shader Variants (Keywords → Permutations)
| Keyword | Define | Afecta |
|---------|--------|--------|
| `SKINNED` | `SKINNED` | VS: bone matrix blending |
| `NORMAL_MAP` | `NORMAL_MAP` | PS: sample normal map |
| `ROUGHNESS_MAP` | `ROUGHNESS_MAP` | PS: sample roughness |
| `METALLIC_MAP` | `METALLIC_MAP` | PS: sample metallic |
| `ALPHA_TEST` | `ALPHA_TEST` | PS: `clip(alpha < ref)` |
| `VERTEX_COLOR` | `VERTEX_COLOR` | VS/PS: modulate color |

**Compilación**: DXC en build time → `.dxil` binarios
**Hot reload**: File watcher + recompile en dev mode

---

## 6. Lighting (CoD3 Style + Moderno)
======================================

### CoD3 Original
- **Vertex lighting** (Gouraud) en VU1
- **Lightmaps** precalculadas (lightmaps lump en BSP)
- **Dynamic lights** limitados (projected, omni)
- **No sombras dinámicas**

### Port Moderno (Forward+)
```hlsl
// En pixel shader
float3 ComputeLighting(float3 worldPos, float3 normal, float3 albedo) {
    float3 lighting = g_AmbientColor.rgb * g_AmbientColor.a * albedo;
    
    for (uint i = 0; i < g_ActiveLightCount; ++i) {
        float3 L = normalize(-g_LightDirection[i].xyz);
        float NdotL = max(0.0, dot(normal, L));
        
        // Attenuation por tipo
        float attenuation = ComputeAttenuation(worldPos, i);
        
        float3 diffuse = g_LightColor[i].rgb * g_LightColor[i].a 
                         * albedo * NdotL * attenuation;
        
        // Specular (Blinn-Phong simple)
        float3 V = normalize(g_CameraPosition - worldPos);
        float3 H = normalize(L + V);
        float NdotH = max(0.0, dot(normal, H));
        float specular = pow(NdotH, 32.0) * g_LightColor[i].a 
                         * attenuation * g_MaterialParams.y; // metallic
        
        lighting += diffuse + float3(specular);
    }
    
    // Fog
    float fogFactor = ComputeFog(worldPos);
    lighting = lerp(lighting, g_FogColor.rgb, fogFactor);
    
    return lighting;
}
```

### Tipos de Luz Soportados
| Tipo | Parámetros | Uso CoD3 |
|------|------------|----------|
| Directional | dir, color, intensity | Sol, moonlight |
| Point | pos, color, range, attenuation | Explosiones, luces |
| Spot | pos, dir, color, range, inner/outer angle | Linternas, proyectores |

### Shadow Mapping (Cascaded - CSM)
- 4 cascadas (near → far)
- PCF 3x3 o PCSS para soft shadows
- Depth bias configurable por cascada
- Culling por cascada (frustum culling)

---

## 7. Post-Processing Pipeline
================================

### Passes (orden)
```
1. Depth Pyramid (compute)           → Para SSAO, SSR, LOD
2. SSAO (compute, optional)          → Screen-space ambient occlusion
3. Motion Vectors (graphics)         → Velocity buffer para TAA/motion blur
4. Bloom (compute, downsample/upsample) → Bright pass → blur → composite
5. Tonemap + Color Grading (graphics) → ACES + LUT
6. FXAA / TAA (graphics)             → Anti-aliasing
7. Vignette, Film Grain, Chromatic Aberration (graphics)
8. UI Overlay (graphics)             → Dear ImGui + game UI
```

### Recursos Temporales (Render Graph)
- Aliasing de memoria (reusar buffers entre passes)
- Transient heaps para UAVs temporales
- Barriers automáticos por render graph

---

## 8. Particle System (GPU Compute)
====================================

### Simulación (Compute Shader)
```hlsl
[numthreads(256,1,1)]
void ParticleSimulateCS(uint3 id : SV_DispatchThreadID, float dt) {
    Particle p = g_Particles[id.x];
    if (!p.active) return;
    
    p.position += p.velocity * dt;
    p.velocity += p.acceleration * dt;
    p.life -= dt;
    p.size = lerp(p.endSize, p.startSize, p.life / p.maxLife);
    p.color.a = p.life / p.maxLife;
    
    if (p.life <= 0) p.active = false;
    g_Particles[id.x] = p;
}
```

### Renderizado
- **Billboard**: Vertex shader expande punto a quad (geometry shader o VS instancing)
- **Sorting**: Depth sort CPU o GPU (radix sort) para transparencia
- **Blending**: Additive (fire, magic) / Alpha blend (smoke, debris)

---

## 9. Render Graph / Frame Graph
=================================

### Concepto
Declarar passes y recursos → Grafo de dependencias → Scheduler automático:
- Barriers automáticos
- Aliasing de memoria (transient resources)
- Paralelización de passes independientes
- Culling de passes no usados

### Ejemplo (pseudo)
```cpp
RenderGraph rg;

auto& shadowPass = rg.AddPass("ShadowMap", PassType::Graphics);
shadowPass.Reads({SceneDepth});
shadowPass.Writes({ShadowMaps});
shadowPass.Execute = [](CommandList* cmd) { RenderShadows(cmd); };

auto& forwardPass = rg.AddPass("ForwardOpaque", PassType::Graphics);
forwardPass.Reads({ShadowMaps, DepthPrepass});
forwardPass.Writes({HDRColor, Depth});
forwardPass.Execute = [](CommandList* cmd) { RenderForward(cmd); };

rg.Compile();
rg.Execute(cmdList);
```

---

## 10. Debugging & Profiling
=============================

### PIX / Nsight / RenderDoc
- **PIX markers**: `BeginEvent("ShadowPass")` / `EndEvent()`
- **GPU Timestamps**: `QueryTimestamp` antes/después de passes
- **Shader debugging**: DXC `-Zi -Qstrip_reflect` + PDB

### Métricas Clave
| Métrica | Target |
|---------|--------|
| Frame time (1080p) | < 16.67ms (60 FPS) |
| Frame time (4K) | < 33.33ms (30 FPS) |
| GPU memory | < 6 GB (textures + buffers) |
| Draw calls/frame | < 3000 (batched) |
| Triangle count | < 5M (visible) |
| Shader variants | < 500 (compiladas) |

### Validation Layers (Debug)
- `D3D12GetDebugInterface()->EnableDebugLayer()`
- GPU-based validation (`ID3D12Debug1::SetEnableGPUBasedValidation`)
- Synchronization validation

---

## 11. Extensibilidad Futura
============================

### Vulkan Backend
- Mismo `Renderer.h` interface
- `VulkanDevice`, `VulkanCommandList`, etc.
- SPIR-V shaders (cross-compile HLSL → SPIR-V via DXC)
- Descriptor sets → push descriptors / descriptor indexing

### Ray Tracing (DXR / VK_KHR_ray_tracing)
- Hybrid: Raster + RT shadows/reflections
- Bottom-level AS (BLAS) por mesh
- Top-level AS (TLAS) por frame
- Denoiser (SVGF / ReSTIR)

### Mesh Shaders (DX12 Mesh Shader / VK_EXT_mesh_shader)
- Amplification shader para culling
- Mesh shader para vertex processing
- Reemplaza IA + VS + GS pipeline

### Variable Rate Shading (VRS)
- Coarse shading en áreas periféricas
- Foveated rendering para VR

---

*Documento técnico - actualizar conforme evolucione la implementación*