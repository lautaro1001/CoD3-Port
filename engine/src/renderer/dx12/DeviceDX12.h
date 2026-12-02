#pragma once
// CoD3 Port - DirectX 12 Device Implementation
// ============================================

#include "../Renderer.h"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <dxgidebug.h>
#include <pix3.h>

namespace cod3::render::dx12 {

using Microsoft::WRL::ComPtr;

// -----------------------------------------------------------------------------
// HELPER MACROS / UTILITIES
// -----------------------------------------------------------------------------
inline void ThrowIfFailed(HRESULT hr, const char* msg) {
    if (FAILED(hr)) {
        char buf[512];
        sprintf_s(buf, "%s (HRESULT: 0x%08X)", msg, hr);
        COD3_FATAL(buf);
    }
}

inline void SetName(ID3D12Object* obj, const char* name) {
    if (obj && name) {
        wchar_t wname[256];
        MultiByteToWideChar(CP_UTF8, 0, name, -1, wname, 256);
        obj->SetName(wname);
    }
}

// Convert enums to DX12
inline DXGI_FORMAT ToDXGIFormat(Format fmt) {
    switch (fmt) {
        case Format::R8_UNorm: return DXGI_FORMAT_R8_UNORM;
        case Format::R8_SNorm: return DXGI_FORMAT_R8_SNORM;
        case Format::R8_UInt: return DXGI_FORMAT_R8_UINT;
        case Format::R8_SInt: return DXGI_FORMAT_R8_SINT;

        case Format::R16_UNorm: return DXGI_FORMAT_R16_UNORM;
        case Format::R16_SNorm: return DXGI_FORMAT_R16_SNORM;
        case Format::R16_UInt: return DXGI_FORMAT_R16_UINT;
        case Format::R16_SInt: return DXGI_FORMAT_R16_SINT;
        case Format::R16_SFloat: return DXGI_FORMAT_R16_FLOAT;
        case Format::RG8_UNorm: return DXGI_FORMAT_R8G8_UNORM;
        case Format::RG8_SNorm: return DXGI_FORMAT_R8G8_SNORM;

        case Format::R32_UInt: return DXGI_FORMAT_R32_UINT;
        case Format::R32_SInt: return DXGI_FORMAT_R32_SINT;
        case Format::R32_SFloat: return DXGI_FORMAT_R32_FLOAT;
        case Format::RG16_UNorm: return DXGI_FORMAT_R16G16_UNORM;
        case Format::RG16_SNorm: return DXGI_FORMAT_R16G16_SNORM;
        case Format::RG16_UInt: return DXGI_FORMAT_R16G16_UINT;
        case Format::RG16_SInt: return DXGI_FORMAT_R16G16_SINT;
        case Format::RG16_SFloat: return DXGI_FORMAT_R16G16_FLOAT;
        case Format::RGBA8_UNorm: return DXGI_FORMAT_R8G8B8A8_UNORM;
        case Format::RGBA8_UNorm_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        case Format::RGBA8_SNorm: return DXGI_FORMAT_R8G8B8A8_SNORM;
        case Format::RGBA8_UInt: return DXGI_FORMAT_R8G8B8A8_UINT;
        case Format::RGBA8_SInt: return DXGI_FORMAT_R8G8B8A8_SINT;
        case Format::BGRA8_UNorm: return DXGI_FORMAT_B8G8R8A8_UNORM;
        case Format::BGRA8_UNorm_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
        case Format::RGB10A2_UNorm: return DXGI_FORMAT_R10G10B10A2_UNORM;
        case Format::RGB10A2_UInt: return DXGI_FORMAT_R10G10B10A2_UINT;

        case Format::RG32_UInt: return DXGI_FORMAT_R32G32_UINT;
        case Format::RG32_SInt: return DXGI_FORMAT_R32G32_SINT;
        case Format::RG32_SFloat: return DXGI_FORMAT_R32G32_FLOAT;
        case Format::RGBA16_UNorm: return DXGI_FORMAT_R16G16B16A16_UNORM;
        case Format::RGBA16_SNorm: return DXGI_FORMAT_R16G16B16A16_SNORM;
        case Format::RGBA16_UInt: return DXGI_FORMAT_R16G16B16A16_UINT;
        case Format::RGBA16_SInt: return DXGI_FORMAT_R16G16B16A16_SINT;
        case Format::RGBA16_SFloat: return DXGI_FORMAT_R16G16B16A16_FLOAT;

        case Format::RGBA32_UInt: return DXGI_FORMAT_R32G32B32A32_UINT;
        case Format::RGBA32_SInt: return DXGI_FORMAT_R32G32B32A32_SINT;
        case Format::RGBA32_SFloat: return DXGI_FORMAT_R32G32B32A32_FLOAT;

        case Format::D16_UNorm: return DXGI_FORMAT_D16_UNORM;
        case Format::D24_UNorm_S8_UInt: return DXGI_FORMAT_D24_UNORM_S8_UINT;
        case Format::D32_SFloat: return DXGI_FORMAT_D32_FLOAT;
        case Format::D32_SFloat_S8_UInt: return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;

        case Format::BC1_RGB_UNorm: return DXGI_FORMAT_BC1_UNORM;
        case Format::BC1_RGB_UNorm_SRGB: return DXGI_FORMAT_BC1_UNORM_SRGB;
        case Format::BC1_RGBA_UNorm: return DXGI_FORMAT_BC1_UNORM;
        case Format::BC1_RGBA_UNorm_SRGB: return DXGI_FORMAT_BC1_UNORM_SRGB;
        case Format::BC2_UNorm: return DXGI_FORMAT_BC2_UNORM;
        case Format::BC2_UNorm_SRGB: return DXGI_FORMAT_BC2_UNORM_SRGB;
        case Format::BC3_UNorm: return DXGI_FORMAT_BC3_UNORM;
        case Format::BC3_UNorm_SRGB: return DXGI_FORMAT_BC3_UNORM_SRGB;
        case Format::BC4_UNorm: return DXGI_FORMAT_BC4_UNORM;
        case Format::BC4_SNorm: return DXGI_FORMAT_BC4_SNORM;
        case Format::BC5_UNorm: return DXGI_FORMAT_BC5_UNORM;
        case Format::BC5_SNorm: return DXGI_FORMAT_BC5_SNORM;
        case Format::BC6H_UFloat: return DXGI_FORMAT_BC6H_UF16;
        case Format::BC6H_SFloat: return DXGI_FORMAT_BC6H_SF16;
        case Format::BC7_UNorm: return DXGI_FORMAT_BC7_UNORM;
        case Format::BC7_UNorm_SRGB: return DXGI_FORMAT_BC7_UNORM_SRGB;

        case Format::B5G6R5_UNorm: return DXGI_FORMAT_B5G6R5_UNORM;
        case Format::B5G5R5A1_UNorm: return DXGI_FORMAT_B5G5R5A1_UNORM;

        default: return DXGI_FORMAT_UNKNOWN;
    }
}

inline D3D12_RESOURCE_STATES ToD3D12ResourceState(ResourceState state) {
    D3D12_RESOURCE_STATES result = D3D12_RESOURCE_STATE_COMMON;
    if (HasFlag(state, ResourceState::VertexBuffer)) result |= D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
    if (HasFlag(state, ResourceState::IndexBuffer)) result |= D3D12_RESOURCE_STATE_INDEX_BUFFER;
    if (HasFlag(state, ResourceState::ConstantBuffer)) result |= D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
    if (HasFlag(state, ResourceState::ShaderResource)) result |= D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
    if (HasFlag(state, ResourceState::StreamOutput)) result |= D3D12_RESOURCE_STATE_STREAM_OUTPUT;
    if (HasFlag(state, ResourceState::RenderTarget)) result |= D3D12_RESOURCE_STATE_RENDER_TARGET;
    if (HasFlag(state, ResourceState::DepthRead)) result |= D3D12_RESOURCE_STATE_DEPTH_READ;
    if (HasFlag(state, ResourceState::DepthWrite)) result |= D3D12_RESOURCE_STATE_DEPTH_WRITE;
    if (HasFlag(state, ResourceState::UnorderedAccess)) result |= D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
    if (HasFlag(state, ResourceState::IndirectArg)) result |= D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT;
    if (HasFlag(state, ResourceState::CopySrc)) result |= D3D12_RESOURCE_STATE_COPY_SOURCE;
    if (HasFlag(state, ResourceState::CopyDest)) result |= D3D12_RESOURCE_STATE_COPY_DEST;
    if (HasFlag(state, ResourceState::ResolveSrc)) result |= D3D12_RESOURCE_STATE_RESOLVE_SOURCE;
    if (HasFlag(state, ResourceState::ResolveDest)) result |= D3D12_RESOURCE_STATE_RESOLVE_DEST;
    if (HasFlag(state, ResourceState::Present)) result |= D3D12_RESOURCE_STATE_PRESENT;
    if (HasFlag(state, ResourceState::GenericRead)) result |= D3D12_RESOURCE_STATE_GENERIC_READ;
    return result;
}

inline D3D12_RESOURCE_FLAGS ToD3D12ResourceFlags(ResourceUsage usage) {
    D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE;
    if (HasFlag(usage, ResourceUsage::RenderTarget)) flags |= D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (HasFlag(usage, ResourceUsage::DepthStencil)) flags |= D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    if (HasFlag(usage, ResourceUsage::UnorderedAccess)) flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (HasFlag(usage, ResourceUsage::ShaderResource) == 0 && !HasFlag(usage, ResourceUsage::RenderTarget)) {
        flags |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;
    }
    return flags;
}

inline D3D12_HEAP_TYPE ToD3D12HeapType(ResourceUsage usage) {
    if (HasFlag(usage, ResourceUsage::Staging)) return D3D12_HEAP_TYPE_READBACK;
    if (HasFlag(usage, ResourceUsage::Dynamic) || HasFlag(usage, ResourceUsage::Immutable)) {
        // Para upload inicial usamos UPLOAD heap, luego copy a DEFAULT
        return D3D12_HEAP_TYPE_UPLOAD;
    }
    return D3D12_HEAP_TYPE_DEFAULT;
}

inline D3D12_PRIMITIVE_TOPOLOGY_TYPE ToD3D12PrimType(PrimitiveTopology topo) {
    switch (topo) {
        case PrimitiveTopology::PointList: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
        case PrimitiveTopology::LineList:
        case PrimitiveTopology::LineStrip:
        case PrimitiveTopology::LineListAdj:
        case PrimitiveTopology::LineStripAdj: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
        case PrimitiveTopology::TriangleList:
        case PrimitiveTopology::TriangleStrip:
        case PrimitiveTopology::TriangleFan:
        case PrimitiveTopology::TriangleListAdj:
        case PrimitiveTopology::TriangleStripAdj: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        case PrimitiveTopology::PatchList1:
        case PrimitiveTopology::PatchList2:
        case PrimitiveTopology::PatchList3:
        // ... hasta 32
        default: return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    }
}

inline D3D12_PRIMITIVE_TOPOLOGY ToD3D12Topology(PrimitiveTopology topo) {
    switch (topo) {
        case PrimitiveTopology::PointList: return D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
        case PrimitiveTopology::LineList: return D3D_PRIMITIVE_TOPOLOGY_LINELIST;
        case PrimitiveTopology::LineStrip: return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP;
        case PrimitiveTopology::TriangleList: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
        case PrimitiveTopology::TriangleStrip: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
        case PrimitiveTopology::TriangleFan: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLEFAN;
        case PrimitiveTopology::LineListAdj: return D3D_PRIMITIVE_TOPOLOGY_LINELIST_ADJ;
        case PrimitiveTopology::LineStripAdj: return D3D_PRIMITIVE_TOPOLOGY_LINESTRIP_ADJ;
        case PrimitiveTopology::TriangleListAdj: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST_ADJ;
        case PrimitiveTopology::TriangleStripAdj: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP_ADJ;
        default: return D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
    }
}

// -----------------------------------------------------------------------------
// DESCRIPTOR HEAP MANAGER
// -----------------------------------------------------------------------------
class DescriptorHeap {
public:
    DescriptorHeap() = default;
    ~DescriptorHeap() = default;

    bool Initialize(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type, u32 count, bool shaderVisible) {
        m_type = type;
        m_count = count;
        m_shaderVisible = shaderVisible;

        D3D12_DESCRIPTOR_HEAP_DESC desc = {};
        desc.Type = type;
        desc.NumDescriptors = count;
        desc.Flags = shaderVisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        desc.NodeMask = 0;

        HRESULT hr = device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&m_heap));
        if (FAILED(hr)) return false;

        m_handleIncrement = device->GetDescriptorHandleIncrementSize(type);
        m_cpuStart = m_heap->GetCPUDescriptorHandleForHeapStart();
        if (shaderVisible) {
            m_gpuStart = m_heap->GetGPUDescriptorHandleForHeapStart();
        }

        m_freeList.resize(count);
        for (u32 i = 0; i < count; ++i) m_freeList[i] = i;
        m_freeIndex = 0;

        return true;
    }

    u32 Allocate() {
        COD3_ASSERT(m_freeIndex < m_count, "Descriptor heap exhausted");
        u32 index = m_freeList[m_freeIndex++];
        return index;
    }

    void Free(u32 index) {
        COD3_ASSERT(m_freeIndex > 0, "Invalid free");
        m_freeList[--m_freeIndex] = index;
    }

    D3D12_CPU_DESCRIPTOR_HANDLE GetCPUHandle(u32 index) const {
        D3D12_CPU_DESCRIPTOR_HANDLE handle = m_cpuStart;
        handle.ptr += SIZE_T(index) * m_handleIncrement;
        return handle;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE GetGPUHandle(u32 index) const {
        COD3_ASSERT(m_shaderVisible, "Heap not shader visible");
        D3D12_GPU_DESCRIPTOR_HANDLE handle = m_gpuStart;
        handle.ptr += SIZE_T(index) * m_handleIncrement;
        return handle;
    }

    ID3D12DescriptorHeap* GetHeap() const { return m_heap.Get(); }

private:
    ComPtr<ID3D12DescriptorHeap> m_heap;
    D3D12_DESCRIPTOR_HEAP_TYPE m_type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    u32 m_count = 0;
    u32 m_handleIncrement = 0;
    bool m_shaderVisible = false;
    D3D12_CPU_DESCRIPTOR_HANDLE m_cpuStart{};
    D3D12_GPU_DESCRIPTOR_HANDLE m_gpuStart{};
    std::vector<u32> m_freeList;
    u32 m_freeIndex = 0;
};

// -----------------------------------------------------------------------------
// COMMAND ALLOCATOR POOL
// -----------------------------------------------------------------------------
class CommandAllocatorPool {
public:
    CommandAllocatorPool() = default;
    ~CommandAllocatorPool() = default;

    bool Initialize(ID3D12Device* device, D3D12_COMMAND_LIST_TYPE type, u32 count = 8) {
        m_device = device;
        m_type = type;
        m_allocators.resize(count);
        for (u32 i = 0; i < count; ++i) {
            ThrowIfFailed(device->CreateCommandAllocator(type, IID_PPV_ARGS(&m_allocators[i])),
                          "CreateCommandAllocator");
        }
        return true;
    }

    ID3D12CommandAllocator* RequestAllocator(u64 fenceValue) {
        std::lock_guard lock(m_mutex);

        // Buscar allocator libre (fence completed)
        for (auto& entry : m_allocators) {
            if (entry.fenceValue == 0 || m_fence->GetCompletedValue() >= entry.fenceValue) {
                entry.fenceValue = fenceValue;
                ThrowIfFailed(entry.allocator->Reset(), "Reset command allocator");
                return entry.allocator.Get();
            }
        }

        // Crear nuevo si todos ocupados
        ComPtr<ID3D12CommandAllocator> newAlloc;
        ThrowIfFailed(m_device->CreateCommandAllocator(m_type, IID_PPV_ARGS(&newAlloc)), "CreateCommandAllocator");
        m_allocators.push_back({newAlloc, fenceValue});
        return newAlloc.Get();
    }

    void SetFence(ID3D12Fence* fence) { m_fence = fence; }

private:
    struct Entry {
        ComPtr<ID3D12CommandAllocator> allocator;
        u64 fenceValue = 0;
    };

    ID3D12Device* m_device = nullptr;
    ID3D12Fence* m_fence = nullptr;
    D3D12_COMMAND_LIST_TYPE m_type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    std::vector<Entry> m_allocators;
    std::mutex m_mutex;
};

// -----------------------------------------------------------------------------
// UPLOAD BUFFER RING (para constant buffers dinámicos)
// -----------------------------------------------------------------------------
class UploadBufferRing {
public:
    UploadBufferRing() = default;
    ~UploadBufferRing() = default;

    bool Initialize(ID3D12Device* device, u64 sizeInBytes, u32 frameCount = 3) {
        m_device = device;
        m_frameCount = frameCount;
        m_pageSize = AlignUp(sizeInBytes, D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT);
        m_totalSize = m_pageSize * frameCount;

        // Crear buffer UPLOAD heap
        D3D12_HEAP_PROPERTIES props = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
        D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(m_totalSize);
        ThrowIfFailed(device->CreateCommittedResource(&props, D3D12_HEAP_FLAG_NONE, &desc,
                          D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&m_buffer)),
                      "Create upload buffer ring");

        // Map persistente
        ThrowIfFailed(m_buffer->Map(0, nullptr, reinterpret_cast<void**>(&m_mappedPtr)), "Map upload buffer");

        m_gpuBaseAddress = m_buffer->GetGPUVirtualAddress();
        return true;
    }

    struct Allocation {
        void* cpuPtr = nullptr;
        D3D12_GPU_VIRTUAL_ADDRESS gpuAddress = 0;
        u64 offset = 0;
        u64 size = 0;
    };

    Allocation Allocate(u64 size, u64 alignment = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT) {
        u64 alignedSize = AlignUp(size, alignment);
        u64 alignedOffset = AlignUp(m_currentOffset, alignment);

        if (alignedOffset + alignedSize > m_pageSize) {
            // Avanzar frame
            m_currentFrame = (m_currentFrame + 1) % m_frameCount;
            m_currentOffset = 0;
            alignedOffset = 0;
        }

        Allocation alloc;
        alloc.cpuPtr = static_cast<u8*>(m_mappedPtr) + m_currentFrame * m_pageSize + alignedOffset;
        alloc.gpuAddress = m_gpuBaseAddress + m_currentFrame * m_pageSize + alignedOffset;
        alloc.offset = alignedOffset;
        alloc.size = alignedSize;

        m_currentOffset = alignedOffset + alignedSize;
        return alloc;
    }

    void NextFrame() {
        m_currentFrame = (m_currentFrame + 1) % m_frameCount;
        m_currentOffset = 0;
    }

    D3D12_GPU_VIRTUAL_ADDRESS GetGpuBaseAddress() const { return m_gpuBaseAddress; }
    u64 GetPageSize() const { return m_pageSize; }

private:
    ID3D12Device* m_device = nullptr;
    ComPtr<ID3D12Resource> m_buffer;
    u8* m_mappedPtr = nullptr;
    D3D12_GPU_VIRTUAL_ADDRESS m_gpuBaseAddress = 0;
    u64 m_pageSize = 0;
    u64 m_totalSize = 0;
    u32 m_frameCount = 3;
    u32 m_currentFrame = 0;
    u64 m_currentOffset = 0;
};

// -----------------------------------------------------------------------------
// ROOT SIGNATURE BUILDER
// -----------------------------------------------------------------------------
class RootSignatureBuilder {
public:
    enum class DescriptorTableType { CBV_SRV_UAV, SAMPLER };

    struct Parameter {
        D3D12_ROOT_PARAMETER_TYPE type = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        u32 shaderVisibility = D3D12_SHADER_VISIBILITY_ALL;

        // Para DESCRIPTOR_TABLE
        std::vector<D3D12_DESCRIPTOR_RANGE> ranges;

        // Para 32BIT_CONSTANTS
        u32 num32BitValues = 0;
        u32 registerSpace = 0;

        // Para CBV/SRV/UAV
        u32 registerIndex = 0;
    };

    struct StaticSampler {
        D3D12_STATIC_SAMPLER_DESC desc = {};
    };

    RootSignatureBuilder& AddDescriptorTable(u32 registerIndex, u32 count,
                                             D3D12_DESCRIPTOR_RANGE_TYPE rangeType,
                                             D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL,
                                             u32 space = 0) {
        Parameter p;
        p.type = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        p.shaderVisibility = visibility;
        p.ranges.push_back({rangeType, count, registerIndex, space, D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND});
        m_parameters.push_back(p);
        return *this;
    }

    RootSignatureBuilder& AddConstants(u32 registerIndex, u32 num32BitValues,
                                       D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL,
                                       u32 space = 0) {
        Parameter p;
        p.type = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        p.shaderVisibility = visibility;
        p.num32BitValues = num32BitValues;
        p.registerSpace = space;
        m_parameters.push_back(p);
        return *this;
    }

    RootSignatureBuilder& AddCBV(u32 registerIndex, D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL, u32 space = 0) {
        Parameter p;
        p.type = D3D12_ROOT_PARAMETER_TYPE_CBV;
        p.shaderVisibility = visibility;
        p.registerIndex = registerIndex;
        m_parameters.push_back(p);
        return *this;
    }

    RootSignatureBuilder& AddSRV(u32 registerIndex, D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL, u32 space = 0) {
        Parameter p;
        p.type = D3D12_ROOT_PARAMETER_TYPE_SRV;
        p.shaderVisibility = visibility;
        p.registerIndex = registerIndex;
        m_parameters.push_back(p);
        return *this;
    }

    RootSignatureBuilder& AddUAV(u32 registerIndex, D3D12_SHADER_VISIBILITY visibility = D3D12_SHADER_VISIBILITY_ALL, u32 space = 0) {
        Parameter p;
        p.type = D3D12_ROOT_PARAMETER_TYPE_UAV;
        p.shaderVisibility = visibility;
        p.registerIndex = registerIndex;
        m_parameters.push_back(p);
        return *this;
    }

    RootSignatureBuilder& AddStaticSampler(u32 registerIndex, const D3D12_STATIC_SAMPLER_DESC& desc) {
        StaticSampler s;
        s.desc = desc;
        s.desc.ShaderRegister = registerIndex;
        m_staticSamplers.push_back(s);
        return *this;
    }

    RootSignatureBuilder& SetFlags(D3D12_ROOT_SIGNATURE_FLAGS flags) {
        m_flags = flags;
        return *this;
    }

    ComPtr<ID3D12RootSignature> Build(ID3D12Device* device) {
        std::vector<D3D12_ROOT_PARAMETER> params(m_parameters.size());
        for (size_t i = 0; i < m_parameters.size(); ++i) {
            auto& p = m_parameters[i];
            params[i].ParameterType = p.type;
            params[i].ShaderVisibility = p.shaderVisibility;

            if (p.type == D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE) {
                params[i].DescriptorTable.NumDescriptorRanges = (UINT)p.ranges.size();
                params[i].DescriptorTable.pDescriptorRanges = p.ranges.data();
            } else if (p.type == D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS) {
                params[i].Constants.Num32BitValues = p.num32BitValues;
                params[i].Constants.ShaderRegister = p.registerIndex;
                params[i].Constants.RegisterSpace = p.registerSpace;
            } else {
                params[i].Descriptor.ShaderRegister = p.registerIndex;
                params[i].Descriptor.RegisterSpace = 0;
            }
        }

        D3D12_ROOT_SIGNATURE_DESC desc = {};
        desc.NumParameters = (UINT)params.size();
        desc.pParameters = params.data();
        desc.NumStaticSamplers = (UINT)m_staticSamplers.size();
        desc.pStaticSamplers = m_staticSamplers.empty() ? nullptr : reinterpret_cast<D3D12_STATIC_SAMPLER_DESC*>(m_staticSamplers.data());
        desc.Flags = m_flags;

        ComPtr<ID3DBlob> serialized, error;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &error);
        if (FAILED(hr)) {
            if (error) {
                log::Error("Root signature error: {}", static_cast<char*>(error->GetBufferPointer()));
            }
            ThrowIfFailed(hr, "Serialize root signature");
        }

        ComPtr<ID3D12RootSignature> rootSig;
        ThrowIfFailed(device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(), IID_PPV_ARGS(&rootSig)),
                      "Create root signature");

        return rootSig;
    }

private:
    std::vector<Parameter> m_parameters;
    std::vector<StaticSampler> m_staticSamplers;
    D3D12_ROOT_SIGNATURE_FLAGS m_flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
};

} // namespace cod3::render::dx12