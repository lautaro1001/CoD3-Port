// CoD3 Port - Renderer Implementation (DirectX 12)
// ================================================

#include "Renderer.h"
#include "dx12/DeviceDX12.h"
#include <algorithm>

namespace cod3::render {

// -----------------------------------------------------------------------------
// FACTORY FUNCTIONS
// -----------------------------------------------------------------------------
std::unique_ptr<IDevice> CreateDevice(const DeviceCreateInfo& info) {
    if (info.preferredBackend == BackendType::DirectX12) {
        return dx12::CreateDeviceDX12(info);
    }
    #if COD3_HAS_VULKAN
    if (info.preferredBackend == BackendType::Vulkan) {
        return vulkan::CreateDeviceVulkan(info);
    }
    #endif
    return nullptr;
}

BackendType GetAvailableBackends() {
    BackendType backends = BackendType::None;
    // Check DX12
    ComPtr<IDXGIFactory4> factory;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        ComPtr<IDXGIAdapter1> adapter;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 desc;
            adapter->GetDesc1(&desc);
            if (!(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                if (SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, _uuidof(ID3D12Device), nullptr))) {
                    backends = static_cast<BackendType>(static_cast<u8>(backends) | static_cast<u8>(BackendType::DirectX12));
                    break;
                }
            }
        }
    }
    #if COD3_HAS_VULKAN
    // Check Vulkan
    uint32_t count = 0;
    if (vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr) == VK_SUCCESS) {
        backends = static_cast<BackendType>(static_cast<u8>(backends) | static_cast<u8>(BackendType::Vulkan));
    }
    #endif
    return backends;
}

std::vector<String> EnumerateAdapters(BackendType backend) {
    std::vector<String> adapters;
    if (backend == BackendType::DirectX12) {
        ComPtr<IDXGIFactory4> factory;
        if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
            ComPtr<IDXGIAdapter1> adapter;
            for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
                DXGI_ADAPTER_DESC1 desc;
                adapter->GetDesc1(&desc);
                if (!(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) {
                    char name[128];
                    WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name, 128, nullptr, nullptr);
                    adapters.push_back(name);
                }
            }
        }
    }
    return adapters;
}

} // namespace cod3::render