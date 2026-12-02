// CoD3 Port - Entry Point (WinMain)
// =================================

#include "Core.h"
#include "PlatformWin32.h"
#include "renderer/Renderer.h"
#include "renderer/dx12/DeviceDX12.h"

using namespace cod3;
using namespace cod3::platform::win32;
using namespace cod3::render;

// -----------------------------------------------------------------------------
// ENGINE CORE CLASS
// -----------------------------------------------------------------------------
class Engine {
public:
    Engine() = default;
    ~Engine() { Shutdown(); }

    bool Initialize() {
        log::Init("CoD3Port");
        log::Info("=== CoD3 Port v{} ===", VERSION_STRING);
        log::Info("Build: {}", BUILD_DATE);

        // Platform
        Window::Config winConfig;
        winConfig.title = "CoD3 Port";
        winConfig.width = 1920;
        winConfig.height = 1080;
        winConfig.fullscreen = false;
        winConfig.vsync = true;
        winConfig.resizable = true;

        if (!m_window.Create(winConfig)) {
            return false;
        }

        m_window.onResize = [this](u32 w, u32 h) {
            if (m_device) m_device->Resize(w, h);
        };
        m_window.onClose = [this]() {
            m_running = false;
        };

        // Renderer
        DeviceCreateInfo deviceInfo;
        deviceInfo.preferredBackend = BackendType::DirectX12;
        deviceInfo.enableDebugLayer = true;
        deviceInfo.window = winConfig;
        deviceInfo.window.handle = (void*)m_window.GetHandle();

        m_device = dx12::CreateDeviceDX12(deviceInfo);
        if (!m_device) {
            log::Error("Failed to create render device");
            return false;
        }

        log::Info("Renderer: {} ({})", m_device->GetCaps().adapterName,
                  m_device->GetBackendType() == BackendType::DirectX12 ? "DirectX 12" : "Unknown");

        // Crear recursos básicos
        CreateBasicResources();

        m_running = true;
        return true;
    }

    void Run() {
        HighResTimer timer;
        f64 lastTime = timer.ElapsedSeconds();
        f64 accumulator = 0.0;
        constexpr f64 fixedDt = 1.0 / 60.0;  // 60 Hz fixed timestep

        log::Info("Starting main loop...");

        while (m_running) {
            f64 currentTime = timer.ElapsedSeconds();
            f64 frameTime = currentTime - lastTime;
            lastTime = currentTime;

            // Clamp frame time (evitar spiral of death)
            if (frameTime > 0.25) frameTime = 0.25;

            accumulator += frameTime;

            // Input
            m_window.PollEvents();
            m_window.UpdateInput();

            // Fixed timestep updates
            while (accumulator >= fixedDt) {
                Update((f32)fixedDt);
                accumulator -= fixedDt;
            }

            // Render
            Render((f32)frameTime);

            // Present
            m_device->Present(m_window.IsFullscreen() ? 0 : 1, 0);
        }

        log::Info("Main loop ended");
    }

    void Shutdown() {
        m_running = false;

        // Wait for GPU
        if (m_device) m_device->WaitForIdle();

        m_basicResources.reset();
        m_device.reset();
        m_window.Destroy();

        log::Shutdown();
    }

private:
    void CreateBasicResources() {
        // Pipeline state básica para triángulo de prueba
        PipelineStateDesc psoDesc;
        psoDesc.debugName = "BasicTrianglePSO";
        psoDesc.topology = PrimitiveTopology::TriangleList;
        psoDesc.rtvFormats = {Format::RGBA8_UNorm_SRGB};
        psoDesc.dsvFormat = Format::D32_SFloat;

        // Input layout: position + color
        psoDesc.inputLayout = {
            {"POSITION", 0, Format::RG32_SFloat, 0, 0, false, 0},
            {"COLOR", 0, Format::RGBA8_UNorm, 0, 8, false, 0},
        };

        // Shaders (inline bytecode - en realidad se cargarían de archivos .dxil)
        // VS: vs_6_0, PS: ps_6_0
        // TODO: Cargar shaders compilados

        m_basicPSO = m_device->CreatePipelineState(psoDesc);

        // Vertex buffer para triángulo
        struct Vertex { Vec2 pos; Color32 color; };
        Vertex vertices[] = {
            {{-0.5f, -0.5f}, Color32::Red()},
            {{ 0.5f, -0.5f}, Color32::Green()},
            {{ 0.0f,  0.5f}, Color32::Blue()},
        };

        BufferDesc vbDesc;
        vbDesc.size = sizeof(vertices);
        vbDesc.usage = ResourceUsage::Immutable;
        vbDesc.initialData = vertices;
        vbDesc.initialDataSize = sizeof(vertices);
        vbDesc.debugName = "TriangleVB";

        m_triangleVB = m_device->CreateBuffer(vbDesc);
    }

    void Update(f32 dt) {
        const auto& input = m_window.GetInput();

        // Toggle fullscreen con F11
        if (input.KeyPressed(VK_F11)) {
            m_window.SetFullscreen(!m_window.IsFullscreen());
        }

        // Escape para salir
        if (input.KeyPressed(VK_ESCAPE)) {
            m_running = false;
        }

        // Movimiento de cámara simple (para testing)
        if (input.KeyDown('W')) m_cameraPos.y += dt * 5.0f;
        if (input.KeyDown('S')) m_cameraPos.y -= dt * 5.0f;
        if (input.KeyDown('A')) m_cameraPos.x -= dt * 5.0f;
        if (input.KeyDown('D')) m_cameraPos.x += dt * 5.0f;
    }

    void Render(f32 dt) {
        auto cmdList = m_device->CreateCommandList(false);
        if (!cmdList) return;

        // Barrier: back buffer present -> render target
        // (En implementación real, trackear estados)

        // Clear
        f32 clearColor[] = {0.1f, 0.1f, 0.15f, 1.0f};
        cmdList->ClearRenderTargetView(m_device->GetCurrentBackBufferRTV(), clearColor);
        cmdList->ClearDepthStencilView(m_device->GetCurrentDepthDSV(), 1, 1.0f, 0);

        // Viewport
        Viewport vp = {0, 0, (f32)m_window.GetWidth(), (f32)m_window.GetHeight(), 0, 1};
        cmdList->RSSetViewports(1, &vp);

        Rect scissor = {0, 0, (i32)m_window.GetWidth(), (i32)m_window.GetHeight()};
        cmdList->RSSetScissorRects(1, &scissor);

        // Draw triángulo
        if (m_basicPSO && m_triangleVB) {
            cmdList->SetPipelineState(m_basicPSO.get());

            D3D12_VERTEX_BUFFER_VIEW vbView = {};
            vbView.BufferLocation = m_triangleVB->GetResource()->GetGPUVirtualAddress();
            vbView.SizeInBytes = sizeof(Vertex) * 3;
            vbView.StrideInBytes = sizeof(Vertex);
            cmdList->IASetVertexBuffers(0, {&vbView, 1});

            cmdList->IASetPrimitiveTopology(PrimitiveTopology::TriangleList);
            cmdList->DrawInstanced({3, 1, 0, 0});
        }

        // Submit
        m_device->ExecuteCommandLists({cmdList.get()});
    }

    Window m_window;
    std::unique_ptr<IDevice> m_device;
    std::unique_ptr<IPipelineState> m_basicPSO;
    std::unique_ptr<IBuffer> m_triangleVB;
    bool m_running = false;
    Vec3 m_cameraPos{0, 0, -5};
};

// -----------------------------------------------------------------------------
// WINMAIN
// -----------------------------------------------------------------------------
int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    (void)hInstance; (void)hPrevInstance; (void)pCmdLine; (void)nCmdShow;

    // Configurar heap para debugging
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);

    // Habilitar terminación en heap corruption
    HeapSetInformation(nullptr, HeapEnableTerminationOnCorruption, nullptr, 0);

    // CoInitialize para COM (necesario para DXGI, WIC, etc.)
    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr)) {
        MessageBox(nullptr, L"Failed to initialize COM", L"Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    try {
        Engine engine;
        if (engine.Initialize()) {
            engine.Run();
        } else {
            MessageBox(nullptr, L"Failed to initialize engine", L"Error", MB_OK | MB_ICONERROR);
            return 1;
        }
    } catch (const std::exception& e) {
        MessageBoxA(nullptr, e.what(), "Exception", MB_OK | MB_ICONERROR);
        return 1;
    } catch (...) {
        MessageBox(nullptr, L"Unknown exception", L"Error", MB_OK | MB_ICONERROR);
        return 1;
    }

    CoUninitialize();
    return 0;
}