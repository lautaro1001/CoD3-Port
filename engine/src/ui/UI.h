#pragma once
// CoD3 Port - UI System (Dear ImGui + Custom Game UI)
// ===================================================
// Debug UI con ImGui + Sistema de UI de juego propio (menús, HUD)

#include "Core.h"
#include <imgui.h>
#include <imgui_impl_win32.h>
#include <imgui_impl_dx12.h>
#include <vector>
#include <functional>
#include <unordered_map>

namespace cod3::ui {

// -----------------------------------------------------------------------------
// IMGUI WRAPPER (Debug UI)
// -----------------------------------------------------------------------------
class ImGuiWrapper {
public:
    struct Config {
        String iniFilename = "imgui.ini";
        bool docking = true;
        bool viewports = true;
        bool gamepadNavigation = true;
    };

    static ImGuiWrapper& Instance() {
        static ImGuiWrapper instance;
        return instance;
    }

    bool Initialize(void* hwnd, render::IDevice* device, render::ICommandList* cmdList, const Config& cfg = {});
    void Shutdown();

    void NewFrame(float dt);
    void Render(render::ICommandList* cmdList);

    // Acceso a ImGui context
    ImGuiContext* GetContext() { return ctx; }

    // Helpers
    void ShowDemoWindow(bool* open = nullptr);
    void ShowMetricsWindow(bool* open = nullptr);
    void ShowStyleEditor(ImGuiStyle* style = nullptr);

    // Input capture state
    [[nodiscard]] bool WantCaptureMouse() const { return ImGui::GetIO().WantCaptureMouse; }
    [[nodiscard]] bool WantCaptureKeyboard() const { return ImGui::GetIO().WantCaptureKeyboard; }
    [[nodiscard]] bool WantTextInput() const { return ImGui::GetIO().WantTextInput; }

private:
    ImGuiContext* ctx = nullptr;
    Config config;
    bool initialized = false;
};

// -----------------------------------------------------------------------------
// GAME UI SYSTEM (menús, HUD, widgets)
// -----------------------------------------------------------------------------

// Resolución de referencia para UI escalable
inline constexpr f32 UI_REFERENCE_WIDTH = 1920.0f;
inline constexpr f32 UI_REFERENCE_HEIGHT = 1080.0f;

struct UIRect {
    f32 x = 0, y = 0, w = 0, h = 0;
    [[nodiscard]] Vec2 GetMin() const { return Vec2(x, y); }
    [[nodiscard]] Vec2 GetMax() const { return Vec2(x + w, y + h); }
    [[nodiscard]] Vec2 GetCenter() const { return Vec2(x + w * 0.5f, y + h * 0.5f); }
    [[nodiscard]] bool Contains(Vec2 p) const { return p.x >= x && p.x <= x + w && p.y >= y && p.y <= y + h; }
};

struct UIColor {
    u8 r = 255, g = 255, b = 255, a = 255;
    constexpr UIColor() = default;
    constexpr UIColor(u32 rgba) : r(rgba >> 24), g((rgba >> 16) & 0xFF), b((rgba >> 8) & 0xFF), a(rgba & 0xFF) {}
    constexpr UIColor(u8 r_, u8 g_, u8 b_, u8 a_ = 255) : r(r_), g(g_), b(b_), a(a_) {}
    [[nodiscard]] Vec4 ToVec4() const { return Vec4(r/255.0f, g/255.0f, b/255.0f, a/255.0f); }
    [[nodiscard]] u32 ToRGBA() const { return (u32(r)<<24)|(u32(g)<<16)|(u32(b)<<8)|u32(a); }

    static constexpr UIColor White() { return UIColor(0xFFFFFFFF); }
    static constexpr UIColor Black() { return UIColor(0x000000FF); }
    static constexpr UIColor Red() { return UIColor(0xFF0000FF); }
    static constexpr UIColor Green() { return UIColor(0x00FF00FF); }
    static constexpr UIColor Blue() { return UIColor(0x0000FFFF); }
    static constexpr UIColor Yellow() { return UIColor(0xFFFF00FF); }
    static constexpr UIColor Transparent() { return UIColor(0x00000000); }
};

enum class UIHorizontalAlign { Left, Center, Right };
enum class UIVerticalAlign { Top, Middle, Bottom };

struct UIStyle {
    UIColor color = UIColor::White();
    UIColor hoverColor = UIColor(0xCCCCCCFF);
    UIColor pressedColor = UIColor(0x999999FF);
    UIColor disabledColor = UIColor(0x666666FF);
    UIColor borderColor = UIColor(0x444444FF);
    f32 borderWidth = 1.0f;
    f32 cornerRadius = 0.0f;
    f32 padding = 8.0f;
    f32 fontSize = 18.0f;
    String fontFamily = "default";
    UIHorizontalAlign hAlign = UIHorizontalAlign::Center;
    UIVerticalAlign vAlign = UIVerticalAlign::Middle;
};

// Base widget
class UIWidget {
public:
    virtual ~UIWidget() = default;
    virtual void Update(float dt, const platform::win32::InputState& input) {}
    virtual void Render(render::ICommandList* cmdList, const UIRect& rect) = 0;
    virtual void OnEvent(StringView event, void* data) {}

    UIRect rect;
    UIStyle style;
    bool visible = true;
    bool enabled = true;
    String id;
    std::vector<std::unique_ptr<UIWidget>> children;

    void AddChild(std::unique_ptr<UIWidget> child) {
        children.push_back(std::move(child));
    }

    template<typename T, typename... Args>
    T* AddChild(Args&&... args) {
        auto child = std::make_unique<T>(std::forward<Args>(args)...);
        T* ptr = child.get();
        children.push_back(std::move(child));
        return ptr;
    }

    UIWidget* FindChild(StringView id) {
        for (auto& c : children) if (c->id == id) return c.get();
        return nullptr;
    }
};

// Panel (contenedor con layout)
class UIPanel : public UIWidget {
public:
    enum class Layout { None, Horizontal, Vertical, Grid, Flow } layout = Layout::Vertical;
    f32 spacing = 8.0f;
    UIRect padding = {8, 8, 8, 8};

    void Render(render::ICommandList* cmdList, const UIRect& parentRect) override;
    void LayoutChildren(const UIRect& parentRect);
};

// Text
class UIText : public UIWidget {
public:
    String text;
    bool wordWrap = true;
    f32 maxWidth = 0;

    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
    void SetText(StringView t) { text = t; }
};

// Button
class UIButton : public UIWidget {
public:
    String text;
    std::function<void()> onClick;
    std::function<void()> onHover;
    std::function<void()> onPress;
    std::function<void()> onRelease;

    TextureHandle icon = render::INVALID_TEXTURE;
    bool toggle = false;
    bool toggled = false;

    void Update(float dt, const platform::win32::InputState& input) override;
    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
};

// Image
class UIImage : public UIWidget {
public:
    TextureHandle texture = render::INVALID_TEXTURE;
    UIRect uvRect = {0, 0, 1, 1};
    UIColor tint = UIColor::White();
    bool preserveAspect = true;

    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
};

// Progress Bar
class UIProgressBar : public UIWidget {
public:
    f32 value = 0.0f;  // 0..1
    f32 minValue = 0.0f;
    f32 maxValue = 1.0f;
    UIColor fillColor = UIColor::Blue();
    UIColor bgColor = UIColor(0x333333FF);
    bool showText = true;
    String format = "{:.0f}%";

    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
};

// Slider
class UISlider : public UIWidget {
public:
    f32* valuePtr = nullptr;
    f32 minValue = 0.0f;
    f32 maxValue = 1.0f;
    String label;
    std::function<void(f32)> onChange;

    void Update(float dt, const platform::win32::InputState& input) override;
    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
};

// Checkbox
class UICheckbox : public UIWidget {
public:
    bool* valuePtr = nullptr;
    String label;
    std::function<void(bool)> onChange;

    void Update(float dt, const platform::win32::InputState& input) override;
    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
};

// Combo Box / Dropdown
class UIComboBox : public UIWidget {
public:
    int* valuePtr = nullptr;
    std::vector<String> items;
    String label;
    bool open = false;
    std::function<void(int)> onChange;

    void Update(float dt, const platform::win32::InputState& input) override;
    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
};

// Input Text
class UITextInput : public UIWidget {
public:
    String* valuePtr = nullptr;
    String placeholder;
    u32 maxLength = 256;
    bool password = false;
    std::function<void(StringView)> onChange;
    std::function<void(StringView)> onEnter;

    void Update(float dt, const platform::win32::InputState& input) override;
    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
};

// List View
class UIListView : public UIWidget {
public:
    struct Item {
        String id;
        String text;
        TextureHandle icon = render::INVALID_TEXTURE;
        void* userData = nullptr;
    };

    std::vector<Item> items;
    int* selectedIndex = nullptr;
    bool multiSelect = false;
    std::function<void(int)> onSelect;
    std::function<void(int)> onDoubleClick;
    f32 itemHeight = 32.0f;

    void Update(float dt, const platform::win32::InputState& input) override;
    void Render(render::ICommandList* cmdList, const UIRect& rect) override;
};

// -----------------------------------------------------------------------------
// UI MANAGER (sistema principal)
// -----------------------------------------------------------------------------
class UIManager {
public:
    static UIManager& Instance() {
        static UIManager instance;
        return instance;
    }

    bool Initialize(render::IDevice* device, render::ICommandList* uploadCmdList);
    void Shutdown();

    void Update(float dt, const platform::win32::InputState& input);
    void Render(render::ICommandList* cmdList);

    // Resolution handling
    void SetResolution(u32 width, u32 height);
    [[nodiscard]] UIRect GetScreenRect() const { return {0, 0, (f32)screenWidth, (f32)screenHeight}; }

    // Root widget
    UIPanel* GetRoot() { return root.get(); }
    void SetRoot(std::unique_ptr<UIPanel> newRoot) { root = std::move(newRoot); }

    // Focus/Input
    void SetFocus(UIWidget* widget);
    void ClearFocus();
    [[nodiscard]] UIWidget* GetFocused() const { return focusedWidget; }

    // Modal overlay
    void PushModal(UIWidget* modal);
    void PopModal();
    [[nodiscard]] bool HasModal() const { return !modals.empty(); }

    // Tooltips
    void SetTooltip(StringView text);
    void ClearTooltip();

    // Cursor
    void SetCursor(ImGuiMouseCursor cursor);
    void ResetCursor();

    // Debug
    void ToggleDebugUI() { showDebugUI = !showDebugUI; }
    [[nodiscard]] bool IsDebugUIOpen() const { return showDebugUI; }

private:
    render::IDevice* device = nullptr;
    u32 screenWidth = 1920, screenHeight = 1080;

    std::unique_ptr<UIPanel> root;
    UIWidget* focusedWidget = nullptr;
    std::vector<UIWidget*> modals;
    String tooltipText;
    bool showDebugUI = false;

    // Render resources
    render::PipelineHandle uiPipeline;
    render::BufferHandle vertexBuffer;
    render::BufferHandle indexBuffer;
    render::TextureHandle fontTexture;

    // Font atlas
    struct FontGlyph {
        u32 codepoint;
        f32 x0, y0, x1, y1;
        f32 u0, v0, u1, v1;
        f32 advanceX;
    };
    std::unordered_map<u32, FontGlyph> fontGlyphs;
    f32 fontSize = 18.0f;

    void BuildFontAtlas();
    void SubmitDrawCommands(render::ICommandList* cmdList);
};

// -----------------------------------------------------------------------------
// HUD SYSTEM (CoD-style)
// -----------------------------------------------------------------------------
class HUDSystem {
public:
    struct Config {
        bool showHealth = true;
        bool showAmmo = true;
        bool showCompass = true;
        bool showKillFeed = true;
        bool showScore = true;
        bool showTimer = true;
        bool showStance = true;
        bool showGrenadeIndicator = true;
        f32 scale = 1.0f;
    };

    HUDSystem();
    void Initialize(UIManager& ui);
    void Update(float dt, const gameplay::World& world, const gameplay::Entity player);
    void Render(UIManager& ui);

    // Elementos específicos
    void DrawHealthBar(const UIRect& rect, f32 health, f32 maxHealth);
    void DrawAmmoCounter(const UIRect& rect, int clip, int reserve, StringView weaponName);
    void DrawCompass(const UIRect& rect, const Angles& viewAngles, const Vec3& origin);
    void DrawKillFeed(const UIRect& rect);
    void DrawCrosshair(const UIRect& rect, bool hitTarget = false);
    void DrawGrenadeIndicator(const UIRect& rect, const Vec3& grenadePos, const Vec3& playerPos);
    void DrawStanceIndicator(const UIRect& rect, u8 stance);
    void DrawScoreboard(const UIRect& rect);
    void DrawTimer(const UIRect& rect, f32 timeRemaining);

    // Eventos
    void AddKillFeedEntry(StringView killer, StringView victim, StringView weapon, bool headshot);
    void AddHitMarker(bool headshot);
    void AddDamageIndicator(Vec3 direction, f32 amount);

    Config config;

private:
    struct KillFeedEntry {
        String killer;
        String victim;
        String weapon;
        bool headshot = false;
        f32 time = 0.0f;
        f32 life = 5.0f;
    };
    std::vector<KillFeedEntry> killFeed;

    struct DamageIndicator {
        Vec3 direction;
        f32 amount;
        f32 time = 0.0f;
        f32 life = 1.0f;
    };
    std::vector<DamageIndicator> damageIndicators;

    struct HitMarker {
        f32 time = 0.0f;
        bool headshot = false;
    };
    std::optional<HitMarker> hitMarker;

    UIManager* uiManager = nullptr;
};

// -----------------------------------------------------------------------------
// MENU SYSTEM
// -----------------------------------------------------------------------------
class MenuSystem {
public:
    enum class MenuState {
        Main,
        Campaign,
        Multiplayer,
        Options,
        OptionsVideo,
        OptionsAudio,
        OptionsControls,
        OptionsGameplay,
        Pause,
        LoadGame,
        SaveGame,
        ServerBrowser,
        CreateServer,
        JoinServer,
        Lobby,
        ClassSetup,
        Prestige,
        Barracks,
        Theater,
        Credits,
    };

    MenuSystem();
    void Initialize(UIManager& ui);
    void Update(float dt);
    void Render(UIManager& ui);

    void PushMenu(MenuState state);
    void PopMenu();
    void ChangeMenu(MenuState state);
    [[nodiscard]] MenuState GetCurrentMenu() const { return menuStack.empty() ? MenuState::Main : menuStack.back(); }
    [[nodiscard]] bool IsInMenu() const { return !menuStack.empty(); }

    // Menús específicos
    void BuildMainMenu();
    void BuildPauseMenu();
    void BuildOptionsMenu();
    void BuildServerBrowser();
    void BuildLobby();
    void BuildClassSetup();

    // Callbacks
    std::function<void()> onStartCampaign;
    std::function<void()> onStartMultiplayer;
    std::function<void()> onQuitGame;
    std::function<void(u32)> onChangeResolution;
    std::function<void(bool)> onToggleFullscreen;
    std::function<void(f32)> onChangeVolume;
    std::function<void(bool)> onToggleVSync;

private:
    UIManager* uiManager = nullptr;
    std::vector<MenuState> menuStack;
    std::unique_ptr<UIPanel> currentMenuPanel;

    void ClearCurrentMenu();
};

// -----------------------------------------------------------------------------
// CONSOLE (estilo CoD ~)
// -----------------------------------------------------------------------------
class Console {
public:
    static Console& Instance() {
        static Console instance;
        return instance;
    }

    void Initialize(UIManager& ui);
    void Update(float dt);
    void Render(UIManager& ui);

    void Toggle() { open = !open; }
    [[nodiscard]] bool IsOpen() const { return open; }

    void Print(StringView text, UIColor color = UIColor::White());
    void PrintError(StringView text) { Print(text, UIColor::Red()); }
    void PrintWarning(StringView text) { Print(text, UIColor::Yellow()); }
    void PrintSuccess(StringView text) { Print(text, UIColor::Green()); }
    void Clear() { lines.clear(); }

    // Comandos
    void RegisterCommand(StringView name, StringView help, std::function<void(const std::vector<String>&)> callback);
    void Execute(StringView commandLine);

    // History
    void AddToHistory(StringView cmd);
    [[nodiscard]] const std::vector<String>& GetHistory() const { return history; }

private:
    struct Line {
        String text;
        UIColor color;
        f32 time = 0.0f;
    };

    UIManager* uiManager = nullptr;
    std::vector<Line> lines;
    std::vector<String> history;
    int historyIndex = -1;
    String inputBuffer;
    bool open = false;
    bool focused = false;
    std::unordered_map<String, std::pair<String, std::function<void(const std::vector<String>&)>>> commands;

    void DrawConsole(UIManager& ui);
    void ParseAndExecute(StringView cmdLine);
    std::vector<String> Tokenize(StringView str);
};

} // namespace cod3::ui