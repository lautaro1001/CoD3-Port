// CoD3 Port - DirectX 12 Device Main Implementation
// =================================================

#include "DeviceDX12.h"
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <pix3.h>
#include <algorithm>

namespace cod3::render::dx12 {

// -----------------------------------------------------------------------------
// DEVICE DX12 IMPL
// -----------------------------------------------------------------------------
class DeviceDX12 : public IDevice {
public:
    DeviceDX12() = default;
    ~DeviceDX12() override {
        WaitForIdle();
        // Flush debug layer
        #ifdef _DEBUG
        if (m_debugController) {
            m_debugController->ReportLiveDeviceObjects(D3D12_RLDO_DETAIL | D3D12_RLDO_IGNORE_INTERNAL);
        }
        #endif
    }

    bool Initialize(const DeviceCreateInfo& info) {
        m_windowConfig = info.window;

        // Debug layer
        if (info.enableDebugLayer) {
            ComPtr<ID3D12Debug> debug;
            if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debug)))) {
                debug->EnableDebugLayer();
                if (info.enableGpuValidation) {
                    ComPtr<ID3D12Debug1> debug1;
                    if (SUCCEEDED(debug.As(&debug1))) {
                        debug1->SetEnableGPUBasedValidation(TRUE);
                    }
                }
                if (info.enableSyncValidation) {
                    ComPtr<ID3D12Debug1> debug1;
                    if (SUCCEEDED(debug.As(&debug1))) {
                        debug1->SetEnableSynchronizedCommandQueueValidation(TRUE);
                    }
                }
            }
        }

        // DXGI Factory
        UINT factoryFlags = 0;
        #ifdef _DEBUG
        factoryFlags |= DXGI_CREATE_FACTORY_DEBUG;
        #endif
        ThrowIfFailed(CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&m_factory)), "Create DXGI factory");

        // Seleccionar adapter
        SelectAdapter(info.adapterName);

        // Crear dispositivo
        ThrowIfFailed(D3D12CreateDevice(m_adapter.Get(), D3D_FEATURE_LEVEL_12_1, IID_PPV_ARGS(&m_device)),
                      "Create D3D12 device");

        #ifdef _DEBUG
        m_device.As(&m_debugController);
        #endif

        // Consultar capacidades
        QueryCapabilities();

        // Crear command queues
        CreateCommandQueues();

        // Crear swap chain
        CreateSwapChain();

        // Crear descriptor heaps
        CreateDescriptorHeaps();

        // Crear fences
        CreateFences();

        // Crear command allocator pools
        m_graphicsAllocPool.Initialize(m_device.Get(), D3D12_COMMAND_LIST_TYPE_DIRECT);
        m_computeAllocPool.Initialize(m_device.Get(), D3D12_COMMAND_LIST_TYPE_COMPUTE);
        m_copyAllocPool.Initialize(m_device.Get(), D3D12_COMMAND_LIST_TYPE_COPY);

        m_graphicsAllocPool.SetFence(m_frameFence.Get());
        m_computeAllocPool.SetFence(m_frameFence.Get());
        m_copyAllocPool.SetFence(m_frameFence.Get());

        // Upload buffer ring
        m_uploadRing.Initialize(m_device.Get(), 16 * 1024 * 1024, FRAME_COUNT); // 16MB por frame

        // Root signatures comunes
        CreateCommonRootSignatures();

        log::Info("DirectX 12 device initialized: {}", m_caps.adapterName);
        return true;
    }

    // IDevice interface
    const DeviceCapabilities& GetCaps() const override { return m_caps; }
    BackendType GetBackendType() const override { return BackendType::DirectX12; }

    std::unique_ptr<IBuffer> CreateBuffer(const BufferDesc& desc) override {
        auto buffer = std::make_unique<BufferDX12>();
        if (!buffer->Initialize(m_device.Get(), desc)) {
            return nullptr;
        }
        SetName(buffer->GetResource(), desc.debugName.c_str());
        return buffer;
    }

    std::unique_ptr<ITexture> CreateTexture(const TextureDesc& desc) override {
        auto texture = std::make_unique<TextureDX12>();
        if (!texture->Initialize(m_device.Get(), desc)) {
            return nullptr;
        }
        SetName(texture->GetResource(), desc.debugName.c_str());
        return texture;
    }

    std::unique_ptr<ISampler> CreateSampler(const SamplerDesc& desc) override {
        u32 index = m_samplerHeap->Allocate();
        auto cpuHandle = m_samplerHeap->GetCPUHandle(index);

        auto sampler = std::make_unique<SamplerDX12>();
        if (!sampler->Initialize(m_device.Get(), desc, index, cpuHandle)) {
            m_samplerHeap->Free(index);
            return nullptr;
        }
        return sampler;
    }

    std::unique_ptr<IPipelineState> CreatePipelineState(const PipelineStateDesc& desc) override {
        // Buscar o crear root signature
        ID3D12RootSignature* rootSig = GetOrCreateRootSignature(desc);
        if (!rootSig) return nullptr;

        auto pso = std::make_unique<PipelineStateDX12>();
        if (!pso->Initialize(m_device.Get(), desc, rootSig)) {
            return nullptr;
        }
        SetName(pso->GetPSO(), desc.debugName.c_str());
        return pso;
    }

    std::unique_ptr<IShader> CreateShader(const ShaderBytecode& bytecode, const char* entryPoint) override {
        auto shader = std::make_unique<ShaderDX12>();
        if (!shader->Initialize(m_device.Get(), bytecode, entryPoint)) {
            return nullptr;
        }
        return shader;
    }

    void* CreateRootSignature(const void* desc, u32 descSize) override {
        ComPtr<ID3D12RootSignature> rootSig;
        ThrowIfFailed(m_device->CreateRootSignature(0, desc, descSize, IID_PPV_ARGS(&rootSig)),
                      "Create root signature from blob");
        return rootSig.Detach();
    }

    void* CreateCommandSignature(const void* desc, u32 descSize) override {
        ComPtr<ID3D12CommandSignature> cmdSig;
        ThrowIfFailed(m_device->CreateCommandSignature(static_cast<const D3D12_COMMAND_SIGNATURE_DESC*>(desc),
                          m_commonRootSig.Get(), IID_PPV_ARGS(&cmdSig)),
                      "Create command signature");
        return cmdSig.Detach();
    }

    std::unique_ptr<ICommandList> CreateCommandList(bool isCompute) override {
        ID3D12CommandAllocator* allocator = isCompute ?
            m_computeAllocPool.RequestAllocator(m_currentFenceValue) :
            m_graphicsAllocPool.RequestAllocator(m_currentFenceValue);

        auto cmdList = std::make_unique<CommandListDX12>();
        if (!cmdList->Initialize(m_device.Get(), allocator, isCompute)) {
            return nullptr;
        }
        return cmdList;
    }

    void ExecuteCommandLists(std::span<ICommandList*> lists) override {
        std::vector<ID3D12CommandList*> dx12Lists;
        dx12Lists.reserve(lists.size());

        for (auto* list : lists) {
            auto* dx12List = static_cast<CommandListDX12*>(list);
            dx12List->Close();
            dx12Lists.push_back(dx12List->GetCmdList());
        }

        m_graphicsQueue->ExecuteCommandLists((UINT)dx12Lists.size(), dx12Lists.data());

        // Signal fence
        m_currentFenceValue++;
        ThrowIfFailed(m_graphicsQueue->Signal(m_frameFence.Get(), m_currentFenceValue), "Signal fence");
    }

    void WaitForIdle() override {
        if (m_currentFenceValue > 0) {
            ThrowIfFailed(m_frameFence->SetEventOnCompletion(m_currentFenceValue, m_fenceEvent), "Set fence event");
            WaitForSingleObject(m_fenceEvent, INFINITE);
        }
    }

    void Flush() override {
        // Submit any pending work
        m_currentFenceValue++;
        ThrowIfFailed(m_graphicsQueue->Signal(m_frameFence.Get(), m_currentFenceValue), "Signal fence");
        WaitForIdle();
    }

    void Present(u32 syncInterval, u32 flags) override {
        ThrowIfFailed(m_swapChain->Present(syncInterval, flags), "Present");
        MoveToNextFrame();
    }

    void Resize(u32 width, u32 height) override {
        WaitForIdle();

        for (auto& rt : m_renderTargets) rt.Reset();
        m_depthStencil.Reset();

        ThrowIfFailed(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0), "Resize swap chain");
        m_windowConfig.width = width;
        m_windowConfig.height = height;

        CreateRenderTargets();
        CreateDepthStencil();

        m_currentFrame = m_swapChain->GetCurrentBackBufferIndex();
    }

    ITexture* GetCurrentBackBuffer() override {
        return m_renderTargets[m_currentFrame].GetResource() ? &m_renderTargets[m_currentFrame] : nullptr;
    }

    u64 GetCurrentBackBufferRTV() override {
        return m_rtvHeap->GetCPUHandle(m_currentFrame).ptr;
    }

    u64 GetCurrentDepthDSV() override {
        return m_dsvHeap->GetCPUHandle(0).ptr;
    }

    u64 AllocateDescriptor(Format format, bool isUAV) override {
        u32 index = m_cbvSrvUavHeap->Allocate();
        auto cpuHandle = m_cbvSrvUavHeap->GetCPUHandle(index);
        auto gpuHandle = m_cbvSrvUavHeap->GetGPUHandle(index);

        // Crear view según formato/uso
        // TODO: Implementar SRV/UAV/CBV creation

        return gpuHandle.ptr;
    }

    void FreeDescriptor(u64 handle) override {
        // TODO: Implementar free por tipo de heap
    }

    u64 GetTimestampFrequency() const override {
        u64 freq = 0;
        m_graphicsQueue->GetTimestampFrequency(&freq);
        return freq;
    }

    void SetName(void* resource, const char* name) override {
        if (auto* obj = static_cast<ID3D12Object*>(resource)) {
            SetName(obj, name);
        }
    }

private:
    static constexpr u32 FRAME_COUNT = 3;
    static constexpr u32 RTV_HEAP_SIZE = 32;
    static constexpr u32 DSV_HEAP_SIZE = 8;
    static constexpr u32 CBV_SRV_UAV_HEAP_SIZE = 4096;
    static constexpr u32 SAMPLER_HEAP_SIZE = 256;

    void SelectAdapter(const String& preferredName) {
        ComPtr<IDXGIAdapter1> bestAdapter;
        SIZE_T bestMemory = 0;

        for (UINT i = 0; m_factory->EnumAdapters1(i, &bestAdapter) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc;
            bestAdapter->GetDesc1(&desc);

            // Skip software adapter
            if (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;

            // Check D3D12 support
            if (FAILED(D3D12CreateDevice(bestAdapter.Get(), D3D_FEATURE_LEVEL_12_1, _uuidof(ID3D12Device), nullptr))) {
                continue;
            }

            // Prefer dedicated GPU with most memory
            if (desc.DedicatedVideoMemory > bestMemory) {
                bestMemory = desc.DedicatedVideoMemory;
                m_adapter = bestAdapter;
            }
        }

        if (!m_adapter) {
            COD3_FATAL("No suitable DXGI adapter found");
        }

        DXGI_ADAPTER_DESC1 desc;
        m_adapter->GetDesc1(&desc);
        m_caps.adapterName = String(desc.Description);
        m_caps.dedicatedVideoMemory = desc.DedicatedVideoMemory;
        m_caps.dedicatedSystemMemory = desc.DedicatedSystemMemory;
        m_caps.sharedSystemMemory = desc.SharedSystemMemory;
    }

    void CreateCommandQueues() {
        D3D12_COMMAND_QUEUE_DESC queueDesc = {};
        queueDesc.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE;
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        ThrowIfFailed(m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_graphicsQueue)), "Create graphics queue");
        SetName(m_graphicsQueue.Get(), "Graphics Queue");

        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;
        ThrowIfFailed(m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_computeQueue)), "Create compute queue");
        SetName(m_computeQueue.Get(), "Compute Queue");

        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_COPY;
        ThrowIfFailed(m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_copyQueue)), "Create copy queue");
        SetName(m_copyQueue.Get(), "Copy Queue");
    }

    void CreateSwapChain() {
        DXGI_SWAP_CHAIN_DESC1 swapDesc = {};
        swapDesc.Width = m_windowConfig.width;
        swapDesc.Height = m_windowConfig.height;
        swapDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        swapDesc.Stereo = false;
        swapDesc.SampleDesc.Count = m_windowConfig.msaa_samples;
        swapDesc.SampleDesc.Quality = 0;
        swapDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapDesc.BufferCount = FRAME_COUNT;
        swapDesc.Scaling = DXGI_SCALING_STRETCH;
        swapDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        swapDesc.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        swapDesc.Flags = m_windowConfig.vsync ? 0 : DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;

        ComPtr<IDXGISwapChain1> swapChain1;
        ThrowIfFailed(m_factory->CreateSwapChainForHwnd(m_graphicsQueue.Get(),
                          static_cast<HWND>(m_windowConfig.handle), // Necesita handle de ventana
                          &swapDesc, nullptr, nullptr, &swapChain1),
                      "Create swap chain");

        swapChain1.As(&m_swapChain);
        m_currentFrame = m_swapChain->GetCurrentBackBufferIndex();

        CreateRenderTargets();
        CreateDepthStencil();
    }

    void CreateRenderTargets() {
        m_rtvHeap.Initialize(m_device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV, RTV_HEAP_SIZE, false);

        for (u32 i = 0; i < FRAME_COUNT; ++i) {
            ComPtr<ID3D12Resource> rt;
            ThrowIfFailed(m_swapChain->GetBuffer(i, IID_PPV_ARGS(&rt)), "Get back buffer");

            m_renderTargets[i] = TextureDX12();
            m_renderTargets[i].InitializeFromSwapChain(rt, m_rtvHeap.GetCPUHandle(i));

            String name = Format("BackBuffer[{}]", i);
            SetName(rt.Get(), name.c_str());
        }
    }

    void CreateDepthStencil() {
        m_dsvHeap.Initialize(m_device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV, DSV_HEAP_SIZE, false);

        TextureDesc depthDesc;
        depthDesc.format = Format::D32_SFloat;
        depthDesc.width = m_windowConfig.width;
        depthDesc.height = m_windowConfig.height;
        depthDesc.usage = ResourceUsage::DepthStencil;
        depthDesc.initialState = ResourceState::DepthWrite;
        depthDesc.debugName = "DepthStencil";

        m_depthStencil = std::make_unique<TextureDX12>();
        m_depthStencil->Initialize(m_device.Get(), depthDesc);

        // Crear DSV
        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
        dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
        dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        dsvDesc.Flags = D3D12_DSV_FLAG_NONE;
        m_device->CreateDepthStencilView(m_depthStencil->GetResource(), &dsvDesc, m_dsvHeap.GetCPUHandle(0));
    }

    void CreateDescriptorHeaps() {
        m_cbvSrvUavHeap.Initialize(m_device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, CBV_SRV_UAV_HEAP_SIZE, true);
        m_samplerHeap.Initialize(m_device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, SAMPLER_HEAP_SIZE, true);
    }

    void CreateFences() {
        ThrowIfFailed(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_frameFence)), "Create fence");
        m_fenceEvent = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        m_currentFenceValue = 1;
    }

    void CreateCommonRootSignatures() {
        // Root signature básica para rendering
        RootSignatureBuilder builder;
        builder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);
        // CBV b0: Model constants
        builder.AddCBV(0, D3D12_SHADER_VISIBILITY_VERTEX);
        // CBV b1: View/Proj constants
        builder.AddCBV(1, D3D12_SHADER_VISIBILITY_ALL);
        // CBV b2: Light constants
        builder.AddCBV(2, D3D12_SHADER_VISIBILITY_PIXEL);
        // SRV t0-t15: Textures
        builder.AddDescriptorTable(0, 16, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_SHADER_VISIBILITY_PIXEL);
        // Sampler s0-s7
        builder.AddStaticSampler(0, CD3DX12_STATIC_SAMPLER_DESC(0));
        builder.AddStaticSampler(1, CD3DX12_STATIC_SAMPLER_DESC(1, D3D12_FILTER_COMPARISON_MIN_MAG_MIP_LINEAR,
                                                                 D3D12_TEXTURE_ADDRESS_MODE_CLAMP));

        m_commonRootSig = builder.Build(m_device.Get());
        SetName(m_commonRootSig.Get(), "CommonRootSig");

        // Root signature para compute
        RootSignatureBuilder computeBuilder;
        computeBuilder.SetFlags(D3D12_ROOT_SIGNATURE_FLAG_NONE);
        computeBuilder.AddCBV(0, D3D12_SHADER_VISIBILITY_ALL);
        computeBuilder.AddDescriptorTable(0, 32, D3D12_DESCRIPTOR_RANGE_TYPE_SRV, D3D12_SHADER_VISIBILITY_ALL);
        computeBuilder.AddDescriptorTable(0, 8, D3D12_DESCRIPTOR_RANGE_TYPE_UAV, D3D12_SHADER_VISIBILITY_ALL);

        m_computeRootSig = computeBuilder.Build(m_device.Get());
        SetName(m_computeRootSig.Get(), "ComputeRootSig");
    }

    ID3D12RootSignature* GetOrCreateRootSignature(const PipelineStateDesc& desc) {
        // Por ahora usar common root sig
        // TODO: Hash del desc para cachear root signatures
        return m_commonRootSig.Get();
    }

    void MoveToNextFrame() {
        m_currentFrame = m_swapChain->GetCurrentBackBufferIndex();

        // Wait for frame fence
        u64 frameFenceValue = m_frameFenceValues[m_currentFrame];
        if (frameFenceValue > 0) {
            ThrowIfFailed(m_frameFence->SetEventOnCompletion(frameFenceValue, m_fenceEvent), "Set frame fence event");
            WaitForSingleObject(m_fenceEvent, INFINITE);
        }

        m_frameFenceValues[m_currentFrame] = m_currentFenceValue;
        m_uploadRing.NextFrame();
    }

    void QueryCapabilities() {
        m_caps.backend = BackendType::DirectX12;
        m_caps.maxAnisotropy = 16;
        m_caps.maxTextureDimension2D = 16384;
        m_caps.maxTextureDimension3D = 2048;
        m_caps.maxTextureArrayLayers = 2048;
        m_caps.maxConstantBufferSize = 65536;

        // Check feature support
        D3D12_FEATURE_DATA_D3D12_OPTIONS opts = {};
        if (SUCCEEDED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS, &opts, sizeof(opts)))) {
            m_caps.rayTracing = opts.RaytracingTier >= D3D12_RAYTRACING_TIER_1_0;
            m_caps.meshShaders = opts.MeshShaderTier >= D3D12_MESH_SHADER_TIER_1;
            m_caps.samplerFeedback = opts.SamplerFeedbackTier >= D3D12_SAMPLER_FEEDBACK_TIER_1;
            m_caps.variableRateShading = opts.VariableShadingRateTier >= D3D12_VARIABLE_SHADING_RATE_TIER_1;
            m_caps.conservativeRaster = opts.ConservativeRasterizationTier >= D3D12_CONSERVATIVE_RASTERIZATION_TIER_1;
        }

        D3D12_FEATURE_DATA_D3D12_OPTIONS7 opts7 = {};
        if (SUCCEEDED(m_device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS7, &opts7, sizeof(opts7)))) {
            m_caps.meshShaders = m_caps.meshShaders || opts7.MeshShaderTier >= D3D12_MESH_SHADER_TIER_1;
        }
    }

    // Members
    ComPtr<IDXGIFactory6> m_factory;
    ComPtr<IDXGIAdapter1> m_adapter;
    ComPtr<IDXGISwapChain4> m_swapChain;
    ComPtr<ID3D12Device8> m_device;
    ComPtr<ID3D12Debug1> m_debugController;

    ComPtr<ID3D12CommandQueue> m_graphicsQueue;
    ComPtr<ID3D12CommandQueue> m_computeQueue;
    ComPtr<ID3D12CommandQueue> m_copyQueue;

    ComPtr<ID3D12Fence> m_frameFence;
    HANDLE m_fenceEvent = nullptr;
    u64 m_currentFenceValue = 0;
    u64 m_frameFenceValues[FRAME_COUNT] = {};

    DescriptorHeap m_rtvHeap;
    DescriptorHeap m_dsvHeap;
    DescriptorHeap m_cbvSrvUavHeap;
    DescriptorHeap m_samplerHeap;

    TextureDX12 m_renderTargets[FRAME_COUNT];
    std::unique_ptr<TextureDX12> m_depthStencil;

    CommandAllocatorPool m_graphicsAllocPool;
    CommandAllocatorPool m_computeAllocPool;
    CommandAllocatorPool m_copyAllocPool;

    UploadBufferRing m_uploadRing;

    ComPtr<ID3D12RootSignature> m_commonRootSig;
    ComPtr<ID3D12RootSignature> m_computeRootSig;

    u32 m_currentFrame = 0;
    DeviceCapabilities m_caps{};
    DeviceCreateInfo m_windowConfig{};
};

// Factory function
std::unique_ptr<IDevice> CreateDeviceDX12(const DeviceCreateInfo& info) {
    auto device = std::make_unique<DeviceDX12>();
    if (!device->Initialize(info)) {
        return nullptr;
    }
    return device;
}

} // namespace cod3::render::dx12