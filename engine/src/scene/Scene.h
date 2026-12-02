#pragma once
// CoD3 Port - Scene & Level Management
// =====================================
// Gestión de escenas, streaming, save/load, transiciones

#include "Core.h"
#include "gameplay/ECS.h"
#include "assets/AssetLoader.h"
#include <unordered_map>
#include <functional>

namespace cod3::scene {

// -----------------------------------------------------------------------------
// SCENE TYPES
// -----------------------------------------------------------------------------
enum class SceneType : u8 {
    MainMenu = 0,
    Campaign = 1,
    Multiplayer = 2,
    Cinematic = 3,
    Editor = 4,
};

struct SceneConfig {
    String name;
    SceneType type = SceneType::Multiplayer;
    String mapName;           // Para niveles de juego
    String scriptEntry;       // Script de inicialización
    bool additive = false;    // Carga aditiva (streaming)
    bool persistent = false;  // No descargar al cambiar escena
    u32 priority = 0;         // Para rendering order
};

// -----------------------------------------------------------------------------
// SCENE BASE CLASS
// -----------------------------------------------------------------------------
class IScene {
public:
    virtual ~IScene() = default;

    // Lifecycle
    virtual bool OnLoad(SceneContext& ctx) = 0;
    virtual void OnUnload(SceneContext& ctx) = 0;
    virtual void OnActivate(SceneContext& ctx) {}
    virtual void OnDeactivate(SceneContext& ctx) {}

    // Update
    virtual void OnFixedUpdate(SceneContext& ctx, float dt, u32 tick) {}
    virtual void OnVariableUpdate(SceneContext& ctx, float dt, float time, u32 frame) {}
    virtual void OnPreRender(SceneContext& ctx) {}
    virtual void OnPostRender(SceneContext& ctx) {}

    // Events
    virtual void OnEntityCreated(gameplay::Entity entity) {}
    virtual void OnEntityDestroyed(gameplay::Entity entity) {}
    virtual void OnPlayerConnect(u32 clientId) {}
    virtual void OnPlayerDisconnect(u32 clientId) {}

    // Serialization
    virtual void Serialize(BitWriter& writer) const {}
    virtual void Deserialize(BitReader& reader) {}

    [[nodiscard]] virtual SceneType GetType() const = 0;
    [[nodiscard]] virtual const String& GetName() const = 0;
};

// Context pasado a escenas
struct SceneContext {
    gameplay::World& world;
    assets::AssetManager& assets;
    render::IDevice* device;
    ui::UIManager& ui;
    network::Server* server = nullptr;
    network::Client* client = nullptr;
    scripting::ScriptManager& scripts;
    physics::PhysicsSystem& physics;
    audio::AudioEngine& audio;
    f32 deltaTime = 0.0f;
    f32 time = 0.0f;
    u32 frame = 0;
    u32 tick = 0;
};

// -----------------------------------------------------------------------------
// SCENE MANAGER
// -----------------------------------------------------------------------------
class SceneManager {
public:
    static SceneManager& Instance() {
        static SceneManager instance;
        return instance;
    }

    bool Initialize(SceneContext& ctx);
    void Shutdown();

    // Scene loading
    bool LoadScene(StringView sceneName, bool additive = false);
    bool LoadSceneByType(SceneType type, StringView mapName = "", bool additive = false);
    void UnloadScene(StringView sceneName);
    void UnloadAllScenes();

    // Transiciones
    void QueueSceneChange(StringView newScene, bool additive = false);
    void UpdateTransitions(SceneContext& ctx);

    // Active scenes
    IScene* GetActiveScene(SceneType type) const;
    std::vector<IScene*> GetActiveScenes() const;
    [[nodiscard]] bool HasScene(StringView name) const;

    // Scene registry
    void RegisterScene(StringView name, std::unique_ptr<IScene> scene);
    IScene* GetScene(StringView name) const;

    // Scene streaming (para mundos grandes)
    void EnableStreaming(bool enable);
    void SetStreamingCenter(const Vec3& center);
    void UpdateStreaming(SceneContext& ctx);

    // Save/Load game state
    bool SaveGame(StringView slotName) const;
    bool LoadGame(StringView slotName);
    bool DeleteSave(StringView slotName);
    std::vector<String> ListSaves() const;

private:
    SceneContext* ctx = nullptr;

    struct LoadedScene {
        std::unique_ptr<IScene> scene;
        bool active = true;
        bool pendingUnload = false;
    };
    std::unordered_map<String, LoadedScene> scenes;
    std::vector<String> loadOrder;  // Para orden de init/update

    // Transitions
    struct PendingTransition {
        String newScene;
        bool additive = false;
        bool unloadCurrent = true;
    };
    std::optional<PendingTransition> pendingTransition;

    // Streaming
    bool streamingEnabled = false;
    Vec3 streamingCenter{0, 0, 0};
    f32 streamingRadius = 500.0f;
    std::unordered_map<String, bool> streamedScenes;  // sceneName -> loaded

    // Save system
    String savesPath = "saves/";
    u32 saveVersion = 1;

    void ProcessTransition(SceneContext& ctx);
    void ActivateScene(LoadedScene& ls, SceneContext& ctx);
    void DeactivateScene(LoadedScene& ls, SceneContext& ctx);
    void SerializeWorld(BitWriter& writer) const;
    void DeserializeWorld(BitReader& reader);
};

// -----------------------------------------------------------------------------
// BUILT-IN SCENES
// -----------------------------------------------------------------------------

// Main Menu Scene
class MainMenuScene : public IScene {
public:
    [[nodiscard]] SceneType GetType() const override { return SceneType::MainMenu; }
    [[nodiscard]] const String& GetName() const override { return name; }

    bool OnLoad(SceneContext& ctx) override;
    void OnUnload(SceneContext& ctx) override;
    void OnActivate(SceneContext& ctx) override;
    void OnVariableUpdate(SceneContext& ctx, float dt, float time, u32 frame) override;

private:
    String name = "MainMenu";
    std::unique_ptr<ui::UIPanel> menuPanel;
};

// Campaign Scene
class CampaignScene : public IScene {
public:
    [[nodiscard]] SceneType GetType() const override { return SceneType::Campaign; }
    [[nodiscard]] const String& GetName() const override { return name; }

    bool OnLoad(SceneContext& ctx) override;
    void OnUnload(SceneContext& ctx) override;
    void OnFixedUpdate(SceneContext& ctx, float dt, u32 tick) override;
    void OnVariableUpdate(SceneContext& ctx, float dt, float time, u32 frame) override;
    void OnEntityCreated(gameplay::Entity entity) override;
    void OnPlayerConnect(u32 clientId) override;

    // Checkpoints
    void SetCheckpoint(StringView name);
    void LoadLastCheckpoint(SceneContext& ctx);
    struct CheckpointData {
        String name;
        Vec3 playerOrigin;
        Angles playerAngles;
        u32 health;
        std::vector<u32> ammo;
        String currentWeapon;
        f32 time;
        u32 tick;
        // Estado de entidades dinámicas
        std::vector<u8> entityStates;
    };
    void SaveCheckpoint(const CheckpointData& data);
    std::optional<CheckpointData> LoadCheckpoint(StringView name);

private:
    String name = "Campaign";
    String currentMap;
    std::unordered_map<String, CheckpointData> checkpoints;
    String lastCheckpoint;
    u32 currentMission = 0;
    bool missionActive = false;
};

// Multiplayer Scene
class MultiplayerScene : public IScene {
public:
    [[nodiscard]] SceneType GetType() const override { return SceneType::Multiplayer; }
    [[nodiscard]] const String& GetName() const override { return name; }

    bool OnLoad(SceneContext& ctx) override;
    void OnUnload(SceneContext& ctx) override;
    void OnFixedUpdate(SceneContext& ctx, float dt, u32 tick) override;
    void OnPlayerConnect(u32 clientId) override;
    void OnPlayerDisconnect(u32 clientId) override;

    // Match state
    enum class MatchState { Waiting, Starting, InProgress, Ending, Ended } matchState = MatchState::Waiting;
    f32 matchTimeRemaining = 0.0f;
    u32 scoreLimit = 0;
    u32 timeLimit = 0;  // seconds

    void StartMatch();
    void EndMatch(u32 winningTeam);
    void SetMatchTime(f32 seconds);

private:
    String name = "Multiplayer";
    String currentMap;
    String gameType;  // "tdm", "dom", "snd", "ctf", etc.
};

// -----------------------------------------------------------------------------
// LEVEL STREAMING (para mapas grandes)
// -----------------------------------------------------------------------------
struct StreamingSector {
    String name;
    AABB bounds;
    String sceneName;      // Scene to load when in bounds
    f32 loadDistance = 100.0f;
    f32 unloadDistance = 150.0f;
    bool loaded = false;
    u32 priority = 0;
};

class LevelStreaming {
public:
    void AddSector(const StreamingSector& sector);
    void RemoveSector(StringView name);
    void Update(const Vec3& cameraPos, SceneManager& sceneMgr, SceneContext& ctx);

    [[nodiscard]] const std::vector<StreamingSector>& GetSectors() const { return sectors; }

private:
    std::vector<StreamingSector> sectors;
    Vec3 lastCameraPos{0, 0, 0};
};

// -----------------------------------------------------------------------------
// SAVE GAME SYSTEM
// -----------------------------------------------------------------------------
struct SaveGameHeader {
    u32 version = 1;
    u32 crc32 = 0;
    u64 timestamp = 0;
    String sceneName;
    String mapName;
    u32 playtimeSeconds = 0;
    String playerName;
    u32 playerLevel = 1;
    Vec3 playerPos;
    Angles playerAngles;
    u32 health = 100;
    u32 armor = 0;
    std::vector<u32> inventory;  // Weapon hashes
    String currentWeapon;
    // Checkpoint data
    String checkpointName;
    f32 missionTime = 0.0f;
    u32 missionNumber = 0;
};

class SaveSystem {
public:
    static SaveSystem& Instance() {
        static SaveSystem instance;
        return instance;
    }

    bool Initialize(StringView savesDirectory = "saves/");
    void Shutdown();

    // Save/Load
    bool Save(StringView slotName, const SaveGameHeader& header, const BitWriter& worldData);
    bool Load(StringView slotName, SaveGameHeader& outHeader, BitReader& outWorldData);
    bool Delete(StringView slotName);
    std::vector<SaveGameHeader> ListSaves() const;

    // Auto-save
    void EnableAutoSave(bool enable, f32 intervalMinutes = 5.0f);
    void UpdateAutoSave(SceneContext& ctx);

    // Quick save/load (F5/F9)
    void QuickSave(SceneContext& ctx);
    bool QuickLoad(SceneContext& ctx);

private:
    String savesDir;
    bool autoSaveEnabled = false;
    f32 autoSaveInterval = 300.0f;  // 5 min
    f32 autoSaveTimer = 0.0f;
    SaveGameHeader lastQuickSave;
    bool hasQuickSave = false;

    String GetSlotPath(StringView slotName) const;
    u32 CalculateCRC32(const u8* data, u32 size) const;
};

} // namespace cod3::scene