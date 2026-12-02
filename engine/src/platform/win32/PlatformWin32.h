#pragma once
// CoD3 Port - Win32 Platform Layer
// ================================
// Ventana, input, timing, file I/O, threading

#include "Core.h"
#include <windows.h>
#include <windowsx.h>
#include <xinput.h>
#include <shellapi.h>
#include <shlobj.h>
#include <vector>
#include <mutex>
#include <thread>
#include <queue>
#include <future>

#pragma comment(lib, "xinput.lib")

namespace cod3::platform::win32 {

// -----------------------------------------------------------------------------
// WINDOW
// -----------------------------------------------------------------------------
class Window {
public:
    struct Config {
        String title = "CoD3 Port";
        u32 width = 1920;
        u32 height = 1080;
        bool fullscreen = false;
        bool vsync = true;
        bool resizable = true;
        bool decorated = true;
        bool maximized = false;
        bool minimized = false;
        bool focused = true;
        HICON icon = nullptr;
        HCURSOR cursor = LoadCursor(nullptr, IDC_ARROW);
    };

    Window() = default;
    ~Window() { Destroy(); }

    bool Create(const Config& config) {
        m_config = config;

        // Registrar clase de ventana
        WNDCLASSEXW wc = {};
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
        wc.lpfnWndProc = WindowProc;
        wc.cbClsExtra = 0;
        wc.cbWndExtra = 0;
        wc.hInstance = GetModuleHandle(nullptr);
        wc.hIcon = config.icon;
        wc.hCursor = config.cursor;
        wc.hbrBackground = nullptr;
        wc.lpszMenuName = nullptr;
        wc.lpszClassName = L"CoD3PortWindowClass";
        wc.hIconSm = config.icon;

        if (!RegisterClassExW(&wc)) {
            log::Error("RegisterClassEx failed: {}", GetLastError());
            return false;
        }

        // Calcular tamaño de ventana para client area deseado
        DWORD style = WS_OVERLAPPEDWINDOW;
        if (!config.decorated) style = WS_POPUP;
        if (!config.resizable) style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);

        RECT rect = {0, 0, (LONG)config.width, (LONG)config.height};
        AdjustWindowRectEx(&rect, style, FALSE, 0);

        int windowWidth = rect.right - rect.left;
        int windowHeight = rect.bottom - rect.top;

        int x = (GetSystemMetrics(SM_CXSCREEN) - windowWidth) / 2;
        int y = (GetSystemMetrics(SM_CYSCREEN) - windowHeight) / 2;

        m_hwnd = CreateWindowExW(
            0, wc.lpszClassName,
            ToWide(config.title).c_str(),
            style,
            x, y, windowWidth, windowHeight,
            nullptr, nullptr, wc.hInstance, this
        );

        if (!m_hwnd) {
            log::Error("CreateWindowEx failed: {}", GetLastError());
            return false;
        }

        // High DPI awareness
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

        // Raw input para mouse/teclado
        RegisterRawInput();

        // XInput
        XInputEnable(TRUE);

        ShowWindow(m_hwnd, config.maximized ? SW_MAXIMIZE : (config.minimized ? SW_MINIMIZE : SW_SHOW));
        UpdateWindow(m_hwnd);

        log::Info("Window created: {}x{}", config.width, config.height);
        return true;
    }

    void Destroy() {
        if (m_hwnd) {
            DestroyWindow(m_hwnd);
            m_hwnd = nullptr;
        }
        UnregisterClassW(L"CoD3PortWindowClass", GetModuleHandle(nullptr));
    }

    void PollEvents() {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    void SetTitle(StringView title) {
        m_config.title = title;
        SetWindowTextW(m_hwnd, ToWide(title).c_str());
    }

    void SetFullscreen(bool fullscreen) {
        if (m_config.fullscreen == fullscreen) return;
        m_config.fullscreen = fullscreen;

        if (fullscreen) {
            // Guardar estado windowed
            GetWindowRect(m_hwnd, &m_windowedRect);
            GetWindowPlacement(m_hwnd, &m_windowedPlacement);

            HMONITOR monitor = MonitorFromWindow(m_hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = {sizeof(mi)};
            GetMonitorInfo(monitor, &mi);

            SetWindowLongPtr(m_hwnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
            SetWindowPos(m_hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
        } else {
            SetWindowLongPtr(m_hwnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
            SetWindowPlacement(m_hwnd, &m_windowedPlacement);
            SetWindowPos(m_hwnd, nullptr,
                         m_windowedRect.left, m_windowedRect.top,
                         m_windowedRect.right - m_windowedRect.left,
                         m_windowedRect.bottom - m_windowedRect.top,
                         SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }

    [[nodiscard]] HWND GetHandle() const { return m_hwnd; }
    [[nodiscard]] u32 GetWidth() const {
        RECT rect; GetClientRect(m_hwnd, &rect);
        return rect.right - rect.left;
    }
    [[nodiscard]] u32 GetHeight() const {
        RECT rect; GetClientRect(m_hwnd, &rect);
        return rect.bottom - rect.top;
    }
    [[nodiscard]] bool IsFullscreen() const { return m_config.fullscreen; }
    [[nodiscard]] bool IsFocused() const { return m_focused; }
    [[nodiscard]] bool IsMinimized() const { return IsIconic(m_hwnd); }
    [[nodiscard]] bool IsMaximized() const { return IsZoomed(m_hwnd); }

    [[nodiscard]] Vec2 GetDpiScale() const {
        UINT dpi = GetDpiForWindow(m_hwnd);
        return Vec2(dpi / 96.0f, dpi / 96.0f);
    }

    // Callbacks
    std::function<void(u32, u32)> onResize;
    std::function<void(bool)> onFocus;
    std::function<void()> onClose;

private:
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        Window* window = nullptr;
        if (msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCT*>(lParam);
            window = static_cast<Window*>(cs->lpCreateParams);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(window));
        } else {
            window = reinterpret_cast<Window*>(GetWindowLongPtr(hwnd, GWLP_USERDATA));
        }

        if (window) return window->HandleMessage(msg, wParam, lParam);
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_SIZE: {
                u32 width = LOWORD(lParam);
                u32 height = HIWORD(lParam);
                if (width > 0 && height > 0 && wParam != SIZE_MINIMIZED) {
                    m_config.width = width;
                    m_config.height = height;
                    if (onResize) onResize(width, height);
                }
                return 0;
            }
            case WM_SETFOCUS:
                m_focused = true;
                if (onFocus) onFocus(true);
                return 0;
            case WM_KILLFOCUS:
                m_focused = false;
                if (onFocus) onFocus(false);
                return 0;
            case WM_CLOSE:
                if (onClose) onClose();
                return 0;
            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;
            case WM_DPICHANGED: {
                const RECT* suggestedRect = reinterpret_cast<RECT*>(lParam);
                SetWindowPos(m_hwnd, nullptr,
                             suggestedRect->left, suggestedRect->top,
                             suggestedRect->right - suggestedRect->left,
                             suggestedRect->bottom - suggestedRect->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
                return 0;
            }
            case WM_INPUT:
                HandleRawInput((HRAWINPUT)lParam);
                return 0;
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
                HandleKeyDown(wParam, lParam);
                return 0;
            case WM_KEYUP:
            case WM_SYSKEYUP:
                HandleKeyUp(wParam, lParam);
                return 0;
            case WM_CHAR:
                HandleChar(wParam);
                return 0;
            case WM_MOUSEMOVE:
                HandleMouseMove(lParam);
                return 0;
            case WM_LBUTTONDOWN: case WM_LBUTTONUP:
            case WM_RBUTTONDOWN: case WM_RBUTTONUP:
            case WM_MBUTTONDOWN: case WM_MBUTTONUP:
            case WM_XBUTTONDOWN: case WM_XBUTTONUP:
                HandleMouseButton(msg, wParam, lParam);
                return 0;
            case WM_MOUSEWHEEL:
                HandleMouseWheel(wParam);
                return 0;
            case WM_MOUSEHWHEEL:
                HandleMouseHWheel(wParam);
                return 0;
        }
        return DefWindowProcW(m_hwnd, msg, wParam, lParam);
    }

    void RegisterRawInput() {
        RAWINPUTDEVICE rid[2] = {};
        rid[0].usUsagePage = 0x01; // Generic desktop
        rid[0].usUsage = 0x02;     // Mouse
        rid[0].dwFlags = RIDEV_INPUTSINK;
        rid[0].hwndTarget = m_hwnd;

        rid[1].usUsagePage = 0x01;
        rid[1].usUsage = 0x06;     // Keyboard
        rid[1].dwFlags = RIDEV_INPUTSINK;
        rid[1].hwndTarget = m_hwnd;

        RegisterRawInputDevices(rid, 2, sizeof(RAWINPUTDEVICE));
    }

    void HandleRawInput(HRAWINPUT hRawInput) {
        UINT size = 0;
        GetRawInputData(hRawInput, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
        std::vector<BYTE> buffer(size);
        if (GetRawInputData(hRawInput, RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size) return;

        RAWINPUT* raw = reinterpret_cast<RAWINPUT*>(buffer.data());
        if (raw->header.dwType == RIM_TYPEMOUSE) {
            m_input.mouse_delta.x += (f32)raw->data.mouse.lLastX;
            m_input.mouse_delta.y += (f32)raw->data.mouse.lLastY;
        } else if (raw->header.dwType == RIM_TYPEKEYBOARD) {
            u32 vk = raw->data.keyboard.VKey;
            bool down = !(raw->data.keyboard.Flags & RI_KEY_BREAK);
            if (vk < 512) m_input.keys[vk] = down;
        }
    }

    void HandleKeyDown(WPARAM wParam, LPARAM) {
        u32 vk = static_cast<u32>(wParam);
        if (vk < 512) {
            m_input.keys[vk] = true;
        }
    }

    void HandleKeyUp(WPARAM wParam, LPARAM) {
        u32 vk = static_cast<u32>(wParam);
        if (vk < 512) {
            m_input.keys[vk] = false;
        }
    }

    void HandleChar(WPARAM wParam) {
        // Para input de texto
    }

    void HandleMouseMove(LPARAM lParam) {
        m_input.mouse_pos.x = (f32)GET_X_LPARAM(lParam);
        m_input.mouse_pos.y = (f32)GET_Y_LPARAM(lParam);
    }

    void HandleMouseButton(UINT msg, WPARAM wParam, LPARAM lParam) {
        bool down = (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN ||
                     msg == WM_MBUTTONDOWN || msg == WM_XBUTTONDOWN);
        int button = -1;
        switch (msg) {
            case WM_LBUTTONDOWN: case WM_LBUTTONUP: button = 0; break;
            case WM_RBUTTONDOWN: case WM_RBUTTONUP: button = 1; break;
            case WM_MBUTTONDOWN: case WM_MBUTTONUP: button = 2; break;
            case WM_XBUTTONDOWN: case WM_XBUTTONUP:
                button = (GET_XBUTTON_WPARAM(wParam) == XBUTTON1) ? 3 : 4;
                break;
        }
        if (button >= 0 && button < 8) {
            m_input.mouse_buttons[button] = down;
        }
    }

    void HandleMouseWheel(WPARAM wParam) {
        m_input.scroll_delta += (f32)GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
    }

    void HandleMouseHWheel(WPARAM wParam) {
        // Horizontal wheel
    }

    // XInput polling
    void UpdateGamepad() {
        XINPUT_STATE state;
        if (XInputGetState(0, &state) == ERROR_SUCCESS) {
            m_input.gamepad_connected = true;
            m_input.gamepad_axes[0] = state.Gamepad.sThumbLX / 32767.0f;
            m_input.gamepad_axes[1] = state.Gamepad.sThumbLY / 32767.0f;
            m_input.gamepad_axes[2] = state.Gamepad.sThumbRX / 32767.0f;
            m_input.gamepad_axes[3] = state.Gamepad.sThumbRY / 32767.0f;
            m_input.gamepad_axes[4] = state.Gamepad.bLeftTrigger / 255.0f;
            m_input.gamepad_axes[5] = state.Gamepad.bRightTrigger / 255.0f;

            WORD buttons = state.Gamepad.wButtons;
            m_input.gamepad_buttons[0] = buttons & XINPUT_GAMEPAD_DPAD_UP;
            m_input.gamepad_buttons[1] = buttons & XINPUT_GAMEPAD_DPAD_DOWN;
            m_input.gamepad_buttons[2] = buttons & XINPUT_GAMEPAD_DPAD_LEFT;
            m_input.gamepad_buttons[3] = buttons & XINPUT_GAMEPAD_DPAD_RIGHT;
            m_input.gamepad_buttons[4] = buttons & XINPUT_GAMEPAD_START;
            m_input.gamepad_buttons[5] = buttons & XINPUT_GAMEPAD_BACK;
            m_input.gamepad_buttons[6] = buttons & XINPUT_GAMEPAD_LEFT_THUMB;
            m_input.gamepad_buttons[7] = buttons & XINPUT_GAMEPAD_RIGHT_THUMB;
            m_input.gamepad_buttons[8] = buttons & XINPUT_GAMEPAD_LEFT_SHOULDER;
            m_input.gamepad_buttons[9] = buttons & XINPUT_GAMEPAD_RIGHT_SHOULDER;
            m_input.gamepad_buttons[10] = buttons & XINPUT_GAMEPAD_A;
            m_input.gamepad_buttons[11] = buttons & XINPUT_GAMEPAD_B;
            m_input.gamepad_buttons[12] = buttons & XINPUT_GAMEPAD_X;
            m_input.gamepad_buttons[13] = buttons & XINPUT_GAMEPAD_Y;
        } else {
            m_input.gamepad_connected = false;
            std::fill(std::begin(m_input.gamepad_axes), std::end(m_input.gamepad_axes), 0.0f);
            std::fill(std::begin(m_input.gamepad_buttons), std::end(m_input.gamepad_buttons), false);
        }
    }

public:
    void UpdateInput() {
        m_input.Update();
        UpdateGamepad();
    }

    [[nodiscard]] const InputState& GetInput() const { return m_input; }

private:
    Config m_config;
    HWND m_hwnd = nullptr;
    bool m_focused = false;
    RECT m_windowedRect{};
    WINDOWPLACEMENT m_windowedPlacement{};
    InputState m_input;
    std::wstring ToWide(StringView s) {
        int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
        std::wstring w(len, 0);
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), len);
        return w;
    }
};

// -----------------------------------------------------------------------------
// FILE SYSTEM
// -----------------------------------------------------------------------------
class FileSystem {
public:
    [[nodiscard]] static bool Exists(StringView path) {
        DWORD attrs = GetFileAttributesW(ToWide(path).c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
    }

    [[nodiscard]] static bool DirectoryExists(StringView path) {
        DWORD attrs = GetFileAttributesW(ToWide(path).c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
    }

    [[nodiscard]] static bool CreateDirectory(StringView path) {
        return CreateDirectoryW(ToWide(path).c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
    }

    [[nodiscard]] static bool CreateDirectories(StringView path) {
        String p = path;
        for (size_t i = 1; i < p.size(); ++i) {
            if (p[i] == '/' || p[i] == '\\') {
                String sub = p.substr(0, i);
                if (!DirectoryExists(sub)) {
                    if (!CreateDirectory(sub)) return false;
                }
            }
        }
        return CreateDirectory(p);
    }

    [[nodiscard]] static bool DeleteFile(StringView path) {
        return DeleteFileW(ToWide(path).c_str());
    }

    [[nodiscard]] static bool DeleteDirectory(StringView path, bool recursive = false) {
        if (!recursive) {
            return RemoveDirectoryW(ToWide(path).c_str());
        }
        // SHFileOperation para recursive
        SHFILEOPSTRUCTW fos = {};
        fos.wFunc = FO_DELETE;
        fos.pFrom = ToWide(path + '\0').c_str();
        fos.fFlags = FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT;
        return SHFileOperationW(&fos) == 0;
    }

    [[nodiscard]] static std::vector<String> ListFiles(StringView path, StringView pattern = "*") {
        std::vector<String> files;
        WIN32_FIND_DATAW findData;
        String searchPath = Format("{}/{}", path, pattern);
        HANDLE hFind = FindFirstFileW(ToWide(searchPath).c_str(), &findData);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (!(findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    files.push_back(ToUtf8(findData.cFileName));
                }
            } while (FindNextFileW(hFind, &findData));
            FindClose(hFind);
        }
        return files;
    }

    [[nodiscard]] static std::vector<String> ListDirectories(StringView path) {
        std::vector<String> dirs;
        WIN32_FIND_DATAW findData;
        String searchPath = Format("{}/{}", path, "*");
        HANDLE hFind = FindFirstFileW(ToWide(searchPath).c_str(), &findData);
        if (hFind != INVALID_HANDLE_VALUE) {
            do {
                if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                    String name = ToUtf8(findData.cFileName);
                    if (name != "." && name != "..") dirs.push_back(name);
                }
            } while (FindNextFileW(hFind, &findData));
            FindClose(hFind);
        }
        return dirs;
    }

    [[nodiscard]] static std::optional<String> ReadTextFile(StringView path) {
        HANDLE file = CreateFileW(ToWide(path).c_str(), GENERIC_READ, FILE_SHARE_READ,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return std::nullopt;

        LARGE_INTEGER size;
        GetFileSizeEx(file, &size);
        String content;
        content.resize(size.QuadPart);
        DWORD read;
        ReadFile(file, content.data(), (DWORD)size.QuadPart, &read, nullptr);
        CloseHandle(file);
        return content;
    }

    [[nodiscard]] static std::optional<std::vector<u8>> ReadBinaryFile(StringView path) {
        HANDLE file = CreateFileW(ToWide(path).c_str(), GENERIC_READ, FILE_SHARE_READ,
                                  nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return std::nullopt;

        LARGE_INTEGER size;
        GetFileSizeEx(file, &size);
        std::vector<u8> data(size.QuadPart);
        DWORD read;
        ReadFile(file, data.data(), (DWORD)size.QuadPart, &read, nullptr);
        CloseHandle(file);
        return data;
    }

    [[nodiscard]] static bool WriteTextFile(StringView path, StringView content) {
        HANDLE file = CreateFileW(ToWide(path).c_str(), GENERIC_WRITE, 0,
                                  nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;

        DWORD written;
        bool ok = WriteFile(file, content.data(), (DWORD)content.size(), &written, nullptr);
        CloseHandle(file);
        return ok && written == content.size();
    }

    [[nodiscard]] static bool WriteBinaryFile(StringView path, const void* data, u64 size) {
        HANDLE file = CreateFileW(ToWide(path).c_str(), GENERIC_WRITE, 0,
                                  nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;

        DWORD written;
        bool ok = WriteFile(file, data, (DWORD)size, &written, nullptr);
        CloseHandle(file);
        return ok && written == size;
    }

    [[nodiscard]] static String GetExecutablePath() {
        wchar_t buffer[MAX_PATH];
        GetModuleFileNameW(nullptr, buffer, MAX_PATH);
        return ToUtf8(buffer);
    }

    [[nodiscard]] static String GetExecutableDirectory() {
        String exePath = GetExecutablePath();
        size_t pos = exePath.find_last_of("/\\");
        return pos != String::npos ? exePath.substr(0, pos) : ".";
    }

    [[nodiscard]] static String GetWorkingDirectory() {
        wchar_t buffer[MAX_PATH];
        GetCurrentDirectoryW(MAX_PATH, buffer);
        return ToUtf8(buffer);
    }

    [[nodiscard]] static bool SetWorkingDirectory(StringView path) {
        return SetCurrentDirectoryW(ToWide(path).c_str());
    }

    [[nodiscard]] static String GetUserDataDirectory() {
        wchar_t* path = nullptr;
        SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path);
        String result = ToUtf8(path) + "/CoD3Port";
        CoTaskMemFree(path);
        CreateDirectories(result);
        return result;
    }

    [[nodiscard]] static String GetTempDirectory() {
        wchar_t buffer[MAX_PATH];
        GetTempPathW(MAX_PATH, buffer);
        return ToUtf8(buffer);
    }

private:
    static std::wstring ToWide(StringView s) {
        int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
        std::wstring w(len, 0);
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), len);
        return w;
    }

    static String ToUtf8(const wchar_t* w) {
        int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
        String s(len - 1, 0);
        WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), len, nullptr, nullptr);
        return s;
    }
};

// -----------------------------------------------------------------------------
// THREADING
// -----------------------------------------------------------------------------
class ThreadPool {
public:
    explicit ThreadPool(u32 threadCount = std::thread::hardware_concurrency()) {
        m_workers.reserve(threadCount);
        for (u32 i = 0; i < threadCount; ++i) {
            m_workers.emplace_back([this] { WorkerLoop(); });
        }
    }

    ~ThreadPool() {
        m_stop = true;
        m_cv.notify_all();
        for (auto& t : m_workers) t.join();
    }

    template<typename F, typename... Args>
    auto Enqueue(F&& f, Args&&... args) -> std::future<decltype(f(args...))> {
        using ReturnType = decltype(f(args...));
        auto task = std::make_shared<std::packaged_task<ReturnType()>>(
            std::bind(std::forward<F>(f), std::forward<Args>(args)...)
        );
        std::future<ReturnType> res = task->get_future();
        {
            std::lock_guard lock(m_mutex);
            m_tasks.emplace([task]() { (*task)(); });
        }
        m_cv.notify_one();
        return res;
    }

    void WaitAll() {
        std::unique_lock lock(m_mutex);
        m_cv.wait(lock, [this] { return m_tasks.empty() && m_activeCount == 0; });
    }

private:
    void WorkerLoop() {
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock lock(m_mutex);
                m_cv.wait(lock, [this] { return m_stop || !m_tasks.empty(); });
                if (m_stop && m_tasks.empty()) return;
                task = std::move(m_tasks.front());
                m_tasks.pop();
                m_activeCount++;
            }
            task();
            {
                std::lock_guard lock(m_mutex);
                m_activeCount--;
            }
            m_cv.notify_all();
        }
    }

    std::vector<std::thread> m_workers;
    std::queue<std::function<void()>> m_tasks;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::atomic<u32> m_activeCount{0};
    std::atomic<bool> m_stop{false};
};

// -----------------------------------------------------------------------------
// TIME
// -----------------------------------------------------------------------------
class HighResTimer {
public:
    HighResTimer() {
        QueryPerformanceFrequency(&m_frequency);
        Reset();
    }

    void Reset() {
        QueryPerformanceCounter(&m_start);
    }

    [[nodiscard]] f64 ElapsedSeconds() const {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        return (now.QuadPart - m_start.QuadPart) / (f64)m_frequency.QuadPart;
    }

    [[nodiscard]] f64 ElapsedMilliseconds() const {
        return ElapsedSeconds() * 1000.0;
    }

    [[nodiscard]] f64 ElapsedMicroseconds() const {
        return ElapsedSeconds() * 1000000.0;
    }

private:
    LARGE_INTEGER m_frequency;
    LARGE_INTEGER m_start;
};

// -----------------------------------------------------------------------------
// CONSOLE (para debug)
// -----------------------------------------------------------------------------
class Console {
public:
    static bool Alloc() {
        return AllocConsole() && freopen("CONOUT$", "w", stdout) && freopen("CONOUT$", "w", stderr);
    }

    static void Free() {
        FreeConsole();
    }

    static void SetTitle(StringView title) {
        SetConsoleTitleW(ToWide(title).c_str());
    }
};

} // namespace cod3::platform::win32