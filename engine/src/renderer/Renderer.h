#pragma once
// CoD3 Port - Renderer Abstraction (DirectX 12 / Vulkan)
// ======================================================
// Interfaz común para backends de renderizado

#include "Core.h"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#if COD3_HAS_VULKAN
#include <vulkan/vulkan.h>
#endif

namespace cod3::render {

// -----------------------------------------------------------------------------
// ENUMS & FLAGS
// -----------------------------------------------------------------------------
enum class BackendType : u8 {
    None = 0,
    DirectX12 = 1,
    Vulkan = 2,
};

enum class Format : u16 {
    Unknown = 0,

    // 8-bit
    R8_UNorm,
    R8_SNorm,
    R8_UInt,
    R8_SInt,

    // 16-bit
    R16_UNorm,
    R16_SNorm,
    R16_UInt,
    R16_SInt,
    R16_SFloat,
    RG8_UNorm,
    RG8_SNorm,

    // 32-bit
    R32_UInt,
    R32_SInt,
    R32_SFloat,
    RG16_UNorm,
    RG16_SNorm,
    RG16_UInt,
    RG16_SInt,
    RG16_SFloat,
    RGBA8_UNorm,
    RGBA8_UNorm_SRGB,
    RGBA8_SNorm,
    RGBA8_UInt,
    RGBA8_SInt,
    BGRA8_UNorm,
    BGRA8_UNorm_SRGB,
    RGB10A2_UNorm,
    RGB10A2_UInt,

    // 64-bit
    RG32_UInt,
    RG32_SInt,
    RG32_SFloat,
    RGBA16_UNorm,
    RGBA16_SNorm,
    RGBA16_UInt,
    RGBA16_SInt,
    RGBA16_SFloat,

    // 128-bit
    RGBA32_UInt,
    RGBA32_SInt,
    RGBA32_SFloat,

    // Depth/Stencil
    D16_UNorm,
    D24_UNorm_S8_UInt,
    D32_SFloat,
    D32_SFloat_S8_UInt,

    // Compressed (BC)
    BC1_RGB_UNorm,      // DXT1
    BC1_RGB_UNorm_SRGB,
    BC1_RGBA_UNorm,     // DXT1 with 1-bit alpha
    BC1_RGBA_UNorm_SRGB,
    BC2_UNorm,          // DXT3
    BC2_UNorm_SRGB,
    BC3_UNorm,          // DXT5
    BC3_UNorm_SRGB,
    BC4_UNorm,
    BC4_SNorm,
    BC5_UNorm,
    BC5_SNorm,
    BC6H_UFloat,
    BC6H_SFloat,
    BC7_UNorm,
    BC7_UNorm_SRGB,

    // Packed
    B5G6R5_UNorm,
    B5G5R5A1_UNorm,
};

enum class ResourceUsage : u8 {
    Immutable = 0,      // GPU read-only, CPU write-once (upload heap)
    Dynamic = 1,        // GPU read, CPU write frequent (upload heap + readback)
    Staging = 2,        // CPU read/write (readback heap)
    RenderTarget = 4,   // Render target
    DepthStencil = 8,   // Depth/stencil
    ShaderResource = 16,// SRV
    UnorderedAccess = 32,// UAV
    IndirectArg = 64,   // Indirect args buffer
};

ENUM_CLASS_FLAGS(ResourceUsage)

enum class ResourceState : u16 {
    Common = 0,
    VertexBuffer = 1,
    IndexBuffer = 2,
    ConstantBuffer = 4,
    ShaderResource = 8,
    StreamOutput = 16,
    RenderTarget = 32,
    DepthRead = 64,
    DepthWrite = 128,
    UnorderedAccess = 256,
    IndirectArg = 512,
    CopySrc = 1024,
    CopyDest = 2048,
    ResolveSrc = 4096,
    ResolveDest = 8192,
    Present = 16384,
    GenericRead = ShaderResource | VertexBuffer | IndexBuffer | ConstantBuffer,
    ShaderResourcePixel = ShaderResource,
    ShaderResourceNonPixel = ShaderResource,
};

ENUM_CLASS_FLAGS(ResourceState)

enum class Filter : u8 {
    Point,
    Linear,
    Anisotropic,
    ComparisonPoint,
    ComparisonLinear,
    ComparisonAnisotropic,
    MinimumPoint,
    MinimumLinear,
    MinimumAnisotropic,
    MaximumPoint,
    MaximumLinear,
    MaximumAnisotropic,
};

enum class AddressMode : u8 {
    Wrap,
    Mirror,
    Clamp,
    Border,
    MirrorOnce,
};

enum class ComparisonFunc : u8 {
    Never,
    Less,
    Equal,
    LessEqual,
    Greater,
    NotEqual,
    GreaterEqual,
    Always,
};

enum class BlendOp : u8 {
    Add,
    Subtract,
    RevSubtract,
    Min,
    Max,
};

enum class BlendFactor : u8 {
    Zero,
    One,
    SrcColor,
    InvSrcColor,
    SrcAlpha,
    InvSrcAlpha,
    DestAlpha,
    InvDestAlpha,
    DestColor,
    InvDestColor,
    SrcAlphaSat,
    BlendFactor,
    InvBlendFactor,
    Src1Color,
    InvSrc1Color,
    Src1Alpha,
    InvSrc1Alpha,
};

enum class LogicOp : u8 {
    Clear,
    Set,
    Copy,
    CopyInverted,
    Noop,
    Invert,
    And,
    Nand,
    Or,
    Nor,
    Xor,
    Equiv,
    AndReverse,
    AndInverted,
    OrReverse,
    OrInverted,
};

enum class StencilOp : u8 {
    Keep,
    Zero,
    Replace,
    IncrSat,
    DecrSat,
    Invert,
    Incr,
    Decr,
};

enum class FillMode : u8 {
    Wireframe,
    Solid,
};

enum class CullMode : u8 {
    None,
    Front,
    Back,
};

enum class FrontFace : u8 {
    Clockwise,
    CounterClockwise,
};

enum class PrimitiveTopology : u8 {
    PointList,
    LineList,
    LineStrip,
    TriangleList,
    TriangleStrip,
    TriangleFan,
    LineListAdj,
    LineStripAdj,
    TriangleListAdj,
    TriangleStripAdj,
    PatchList1,
    PatchList2,
    PatchList3,
    // ... hasta 32
};

// -----------------------------------------------------------------------------
// DESCRIPTORS / STRUCTS
// -----------------------------------------------------------------------------
struct Viewport {
    f32 x = 0, y = 0, width = 0, height = 0;
    f32 minDepth = 0, maxDepth = 1;
};

struct Rect {
    i32 left = 0, top = 0, right = 0, bottom = 0;
};

struct BufferDesc {
    u64 size = 0;
    ResourceUsage usage = ResourceUsage::Immutable;
    u32 stride = 0;              // Para structured buffers
    u32 alignment = 16;
    const void* initialData = nullptr;
    u64 initialDataSize = 0;
    String debugName;
};

struct TextureDesc {
    Format format = Format::RGBA8_UNorm;
    u32 width = 1, height = 1, depth = 1;
    u32 mipLevels = 1;
    u32 arraySize = 1;
    u32 sampleCount = 1;
    ResourceUsage usage = ResourceUsage::ShaderResource;
    ResourceState initialState = ResourceState::ShaderResource;
    bool isCube = false;
    const void* initialData = nullptr;
    String debugName;
};

struct SamplerDesc {
    Filter minFilter = Filter::Linear;
    Filter magFilter = Filter::Linear;
    Filter mipFilter = Filter::Linear;
    AddressMode addressU = AddressMode::Wrap;
    AddressMode addressV = AddressMode::Wrap;
    AddressMode addressW = AddressMode::Wrap;
    f32 mipLodBias = 0.0f;
    u32 maxAnisotropy = 1;
    ComparisonFunc comparisonFunc = ComparisonFunc::Never;
    Color32 borderColor = Color32::Black();
    f32 minLod = 0.0f;
    f32 maxLod = FLT_MAX;
};

struct ShaderBytecode {
    const void* data = nullptr;
    u64 size = 0;
};

struct InputElementDesc {
    String semanticName;
    u32 semanticIndex = 0;
    Format format = Format::Unknown;
    u32 inputSlot = 0;
    u32 alignedByteOffset = 0xFFFFFFFF;  // D3D12_APPEND_ALIGNED_ELEMENT
    bool perInstance = false;
    u32 instanceDataStepRate = 0;
};

struct PipelineStateDesc {
    ShaderBytecode vs, ps, gs, hs, ds, cs;
    std::vector<InputElementDesc> inputLayout;
    PrimitiveTopology topology = PrimitiveTopology::TriangleList;

    // Rasterizer
    FillMode fillMode = FillMode::Solid;
    CullMode cullMode = CullMode::Back;
    FrontFace frontFace = FrontFace::CounterClockwise;
    i32 depthBias = 0;
    f32 depthBiasClamp = 0.0f;
    f32 slopeScaledDepthBias = 0.0f;
    bool depthClipEnable = true;
    bool multisampleEnable = false;
    bool antialiasedLineEnable = false;
    u32 forcedSampleCount = 0;
    bool conservativeRaster = false;

    // Depth/Stencil
    bool depthEnable = true;
    bool depthWriteEnable = true;
    ComparisonFunc depthFunc = ComparisonFunc::Less;
    bool stencilEnable = false;
    u8 stencilReadMask = 0xFF;
    u8 stencilWriteMask = 0xFF;
    struct StencilOpDesc {
        StencilOp failOp = StencilOp::Keep;
        StencilOp depthFailOp = StencilOp::Keep;
        StencilOp passOp = StencilOp::Keep;
        ComparisonFunc func = ComparisonFunc::Always;
    } frontFaceStencil, backFaceStencil;

    // Blend
    bool alphaToCoverageEnable = false;
    bool independentBlendEnable = false;
    struct RenderTargetBlendDesc {
        bool blendEnable = false;
        BlendFactor srcBlend = BlendFactor::One;
        BlendFactor destBlend = BlendFactor::Zero;
        BlendOp blendOp = BlendOp::Add;
        BlendFactor srcBlendAlpha = BlendFactor::One;
        BlendFactor destBlendAlpha = BlendFactor::Zero;
        BlendOp blendOpAlpha = BlendOp::Add;
        u8 renderTargetWriteMask = 0xF;
        LogicOp logicOp = LogicOp::Noop;
    } renderTargets[8] = {};

    // Formats
    std::vector<Format> rtvFormats;
    Format dsvFormat = Format::Unknown;
    u32 sampleCount = 1;
    u32 sampleQuality = 0;

    String debugName;
};

struct DrawArguments {
    u32 vertexCountPerInstance = 0;
    u32 instanceCount = 1;
    u32 startVertexLocation = 0;
    u32 startInstanceLocation = 0;
};

struct DrawIndexedArguments {
    u32 indexCountPerInstance = 0;
    u32 instanceCount = 1;
    u32 startIndexLocation = 0;
    i32 baseVertexLocation = 0;
    u32 startInstanceLocation = 0;
};

struct DispatchArguments {
    u32 threadGroupCountX = 1;
    u32 threadGroupCountY = 1;
    u32 threadGroupCountZ = 1;
};

struct IndirectArguments {
    DrawArguments draw;
    // Para draw indexed: index buffer + base vertex en root signature
};

// -----------------------------------------------------------------------------
// GPU RESOURCE HANDLES (opacos, backend-specific)
// -----------------------------------------------------------------------------
class IBuffer : public NonCopyable {
public:
    virtual ~IBuffer() = default;
    virtual BufferHandle GetHandle() const = 0;
    virtual u64 GetSize() const = 0;
    virtual void* Map(u64 offset = 0, u64 size = 0) = 0;
    virtual void Unmap() = 0;
    virtual void UpdateData(const void* data, u64 size, u64 offset = 0) = 0;
};

class ITexture : public NonCopyable {
public:
    virtual ~ITexture() = default;
    virtual TextureHandle GetHandle() const = 0;
    virtual Format GetFormat() const = 0;
    virtual u32 GetWidth() const = 0;
    virtual u32 GetHeight() const = 0;
    virtual u32 GetDepth() const = 0;
    virtual u32 GetMipLevels() const = 0;
};

class ISampler : public NonCopyable {
public:
    virtual ~ISampler() = default;
    virtual SamplerHandle GetHandle() const = 0;
};

class IPipelineState : public NonCopyable {
public:
    virtual ~IPipelineState() = default;
    virtual PipelineHandle GetHandle() const = 0;
};

class IShader : public NonCopyable {
public:
    virtual ~IShader() = default;
    virtual ShaderHandle GetHandle() const = 0;
};

// -----------------------------------------------------------------------------
// COMMAND LIST / QUEUE INTERFACE
// -----------------------------------------------------------------------------
class ICommandList : public NonCopyable {
public:
    virtual ~ICommandList() = default;

    // Resource barriers
    virtual void ResourceBarrier(IResource* resource, ResourceState before, ResourceState after) = 0;
    virtual void ResourceBarrier(IBuffer* buffer, ResourceState before, ResourceState after) = 0;
    virtual void ResourceBarrier(ITexture* texture, ResourceState before, ResourceState after) = 0;

    // Pipeline
    virtual void SetPipelineState(IPipelineState* pso) = 0;
    virtual void SetGraphicsRootSignature(void* rootSig) = 0;
    virtual void SetComputeRootSignature(void* rootSig) = 0;

    // Descriptors
    virtual void SetDescriptorHeaps() = 0;
    virtual void SetGraphicsRootDescriptorTable(u32 rootParamIndex, u64 gpuHandle) = 0;
    virtual void SetComputeRootDescriptorTable(u32 rootParamIndex, u64 gpuHandle) = 0;
    virtual void SetGraphicsRoot32BitConstants(u32 rootParamIndex, u32 numValues, const void* data, u32 destOffsetIn32BitValues = 0) = 0;
    virtual void SetComputeRoot32BitConstants(u32 rootParamIndex, u32 numValues, const void* data, u32 destOffsetIn32BitValues = 0) = 0;
    virtual void SetGraphicsRootConstantBufferView(u32 rootParamIndex, u64 gpuAddress) = 0;
    virtual void SetComputeRootConstantBufferView(u32 rootParamIndex, u64 gpuAddress) = 0;
    virtual void SetGraphicsRootShaderResourceView(u32 rootParamIndex, u64 gpuAddress) = 0;
    virtual void SetComputeRootShaderResourceView(u32 rootParamIndex, u64 gpuAddress) = 0;
    virtual void SetGraphicsRootUnorderedAccessView(u32 rootParamIndex, u64 gpuAddress) = 0;
    virtual void SetComputeRootUnorderedAccessView(u32 rootParamIndex, u64 gpuAddress) = 0;

    // IA
    virtual void IASetPrimitiveTopology(PrimitiveTopology topology) = 0;
    virtual void IASetVertexBuffers(u32 startSlot, std::span<D3D12_VERTEX_BUFFER_VIEW> views) = 0;
    virtual void IASetIndexBuffer(D3D12_INDEX_BUFFER_VIEW* view) = 0;

    // Draw
    virtual void DrawInstanced(const DrawArguments& args) = 0;
    virtual void DrawIndexedInstanced(const DrawIndexedArguments& args) = 0;
    virtual void Dispatch(const DispatchArguments& args) = 0;
    virtual void ExecuteIndirect(void* commandSignature, u32 maxCommandCount, IBuffer* argumentBuffer, u64 argumentBufferOffset, IBuffer* countBuffer = nullptr, u64 countBufferOffset = 0) = 0;

    // Render targets
    virtual void OMSetRenderTargets(u32 numRTVs, const u64* rtvHandles, bool rtvSingleHandleToDescriptorRange, const u64* dsvHandle = nullptr) = 0;
    virtual void ClearRenderTargetView(u64 rtvHandle, const f32 color[4], u32 numRects = 0, const Rect* rects = nullptr) = 0;
    virtual void ClearDepthStencilView(u64 dsvHandle, u32 clearFlags, f32 depth, u8 stencil, u32 numRects = 0, const Rect* rects = nullptr) = 0;

    // Viewport/Scissor
    virtual void RSSetViewports(u32 count, const Viewport* viewports) = 0;
    virtual void RSSetScissorRects(u32 count, const Rect* rects) = 0;

    // Predication
    virtual void SetPredication(IBuffer* buffer, u64 offset, bool operation) = 0;

    // PIX/Markers
    virtual void BeginEvent(const char* name) = 0;
    virtual void EndEvent() = 0;
    virtual void SetMarker(const char* name) = 0;
};

// Abstract resource for barriers
class IResource {
public:
    virtual ~IResource() = default;
    virtual void* GetNativeHandle() = 0;
};

// -----------------------------------------------------------------------------
// RENDERER DEVICE INTERFACE
// -----------------------------------------------------------------------------
struct DeviceCapabilities {
    BackendType backend = BackendType::None;
    String adapterName;
    u64 dedicatedVideoMemory = 0;
    u64 dedicatedSystemMemory = 0;
    u64 sharedSystemMemory = 0;

    // Features
    bool rayTracing = false;
    bool meshShaders = false;
    bool samplerFeedback = false;
    bool variableRateShading = false;
    bool conservativeRaster = false;
    u32 maxAnisotropy = 16;
    u32 maxTextureDimension2D = 16384;
    u32 maxTextureDimension3D = 2048;
    u32 maxTextureArrayLayers = 2048;

    // Limits
    u32 maxConstantBufferSize = 65536;
    u32 maxVertexBufferSize = 0xFFFFFFFF;
    u32 maxIndexBufferSize = 0xFFFFFFFF;
};

class IDevice : public NonCopyable {
public:
    virtual ~IDevice() = default;

    // Info
    virtual const DeviceCapabilities& GetCaps() const = 0;
    virtual BackendType GetBackendType() const = 0;

    // Resource creation
    virtual std::unique_ptr<IBuffer> CreateBuffer(const BufferDesc& desc) = 0;
    virtual std::unique_ptr<ITexture> CreateTexture(const TextureDesc& desc) = 0;
    virtual std::unique_ptr<ISampler> CreateSampler(const SamplerDesc& desc) = 0;
    virtual std::unique_ptr<IPipelineState> CreatePipelineState(const PipelineStateDesc& desc) = 0;
    virtual std::unique_ptr<IShader> CreateShader(const ShaderBytecode& bytecode, const char* entryPoint) = 0;
    virtual void* CreateRootSignature(const void* desc, u32 descSize) = 0;
    virtual void* CreateCommandSignature(const void* desc, u32 descSize) = 0;

    // Command queues
    virtual std::unique_ptr<ICommandList> CreateCommandList(bool isCompute = false) = 0;
    virtual void ExecuteCommandLists(std::span<ICommandList*> lists) = 0;
    virtual void WaitForIdle() = 0;
    virtual void Flush() = 0;

    // Swap chain / Present
    virtual void Present(u32 syncInterval = 1, u32 flags = 0) = 0;
    virtual void Resize(u32 width, u32 height) = 0;
    virtual ITexture* GetCurrentBackBuffer() = 0;
    virtual u64 GetCurrentBackBufferRTV() = 0;
    virtual u64 GetCurrentDepthDSV() = 0;

    // Descriptor allocation
    virtual u64 AllocateDescriptor(Format format, bool isUAV = false) = 0;  // Returns GPU handle
    virtual void FreeDescriptor(u64 handle) = 0;

    // Memory / Heaps
    virtual u64 GetTimestampFrequency() const = 0;

    // Debug
    virtual void SetName(void* resource, const char* name) = 0;
};

// -----------------------------------------------------------------------------
// FACTORY
// -----------------------------------------------------------------------------
struct DeviceCreateInfo {
    BackendType preferredBackend = BackendType::DirectX12;
    bool enableDebugLayer = true;
    bool enableGpuValidation = false;
    bool enableSyncValidation = false;
    String adapterName;  // Empty = auto
    WindowConfig window; // Para swap chain
};

[[nodiscard]] std::unique_ptr<IDevice> CreateDevice(const DeviceCreateInfo& info);
[[nodiscard]] BackendType GetAvailableBackends();
[[nodiscard]] std::vector<String> EnumerateAdapters(BackendType backend);

} // namespace cod3::render