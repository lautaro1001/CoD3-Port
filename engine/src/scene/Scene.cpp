// CoD3 Port - Scene Manager Implementation
// =========================================

#include "Scene.h"
#include "assets/AssetLoader.h"
#include "renderer/ForwardRenderer.h"
#include <fstream>

namespace cod3::scene {

// -----------------------------------------------------------------------------
// SCENE MANAGER
// -----------------------------------------------------------------------------
bool SceneManager::Initialize(SceneContext& ctx) {
    this->ctx = &ctx;
    savesPath = ctx.world.GetContext<platform::win32::FileSystem>()->GetUserDataDirectory() + "/saves/";
    platform::win32::FileSystem::CreateDirectories(savesPath);
    log::Info("SceneManager initialized");
    return true;
}

void SceneManager::Shutdown() {
    UnloadAllScenes();
    ctx = nullptr;
}

void SceneManager::RegisterScene(StringView name, std::unique_ptr<IScene> scene) {
    String sname = name;
    scenes[sname] = {std::move(scene), true, false};
    loadOrder.push_back(sname);
    log::Info("Registered scene: {}", sname);
}

IScene* SceneManager::GetScene(StringView name) const {
    auto it = scenes.find(name);
    return it != scenes.end() ? it->second.scene.get() : nullptr;
}

bool SceneManager::LoadScene(StringView sceneName, bool additive) {
    auto it = scenes.find(sceneName);
    if (it == scenes.end()) {
        log::Error("Scene not registered: {}", sceneName);
        return false;
    }

    // If not additive, unload current scenes of same type
    if (!additive) {
        for (auto& [name, loaded] : scenes) {
            if (loaded.active && loaded.scene->GetType() == it->second.scene->GetType()) {
                QueueSceneChange(name, false);
            }
        }
    }

    QueueSceneChange(sceneName, additive);
    return true;
}

bool SceneManager::LoadSceneByType(SceneType type, StringView mapName, bool additive) {
    // Find scene of this type
    for (auto& [name, loaded] : scenes) {
        if (loaded.scene->GetType() == type) {
            if (type == SceneType::Campaign || type == SceneType::Multiplayer) {
                // Need to set map name
                if (auto* campaign = dynamic_cast<CampaignScene*>(loaded.scene.get())) {
                    campaign->currentMap = mapName;
                } else if (auto* mp = dynamic_cast<MultiplayerScene*>(loaded.scene.get())) {
                    mp->currentMap = mapName;
                }
            }
            return LoadScene(name, additive);
        }
    }
    return false;
}

void SceneManager::UnloadScene(StringView sceneName) {
    auto it = scenes.find(sceneName);
    if (it != scenes.end()) {
        it->second.pendingUnload = true;
    }
}

void SceneManager::UnloadAllScenes() {
    for (auto& [name, loaded] : scenes) {
        if (loaded.active) {
            loaded.pendingUnload = true;
        }
    }
}

void SceneManager::QueueSceneChange(StringView newScene, bool additive) {
    pendingTransition = PendingTransition{std::string(newScene), additive, true};
}

void SceneManager::ProcessTransition(SceneContext& ctx) {
    if (!pendingTransition.has_value()) return;

    auto& trans = pendingTransition.value();

    // Unload current scenes if not additive
    if (trans.unloadCurrent) {
        for (auto& [name, loaded] : scenes) {
            if (loaded.active) {
                DeactivateScene(loaded, ctx);
                loaded.scene->OnUnload(ctx);
                loaded.active = false;
            }
        }
    }

    // Load new scene
    auto it = scenes.find(trans.newScene);
    if (it != scenes.end()) {
        ActivateScene(it->second, ctx);
        it->second.scene->OnLoad(ctx);
        it->second.active = true;
    }

    pendingTransition.reset();
}

void SceneManager::ActivateScene(LoadedScene& ls, SceneContext& ctx) {
    ls.scene->OnActivate(ctx);
}

void SceneManager::DeactivateScene(LoadedScene& ls, SceneContext& ctx) {
    ls.scene->OnDeactivate(ctx);
}

void SceneManager::UpdateTransitions(SceneContext& ctx) {
    if (pendingTransition.has_value()) {
        ProcessTransition(ctx);
    }
}

void SceneManager::UpdateStreaming(SceneContext& ctx) {
    if (!streamingEnabled) return;

    // Get camera position from player
    Vec3 cameraPos = ctx.world.GetContext<render::ForwardRenderer>()->GetCameraPosition();

    for (auto& [name, loaded] : streamedScenes) {
        // Check distance
        // This would need scene bounds info
    }
}

IScene* SceneManager::GetActiveScene(SceneType type) const {
    for (const auto& [name, loaded] : scenes) {
        if (loaded.active && loaded.scene->GetType() == type) {
            return loaded.scene.get();
        }
    }
    return nullptr;
}

std::vector<IScene*> SceneManager::GetActiveScenes() const {
    std::vector<IScene*> result;
    for (const auto& [name, loaded] : scenes) {
        if (loaded.active) {
            result.push_back(loaded.scene.get());
        }
    }
    return result;
}

bool SceneManager::HasScene(StringView name) const {
    return scenes.find(name) != scenes.end();
}

// -----------------------------------------------------------------------------
// SAVE/LOAD SYSTEM
// -----------------------------------------------------------------------------
bool SceneManager::SaveGame(StringView slotName) const {
    String filePath = savesPath + std::string(slotName) + ".save";

    // Serialize all active scenes
    BitWriter writer;
    SerializeWorld(writer);

    // Write to file
    std::ofstream file(filePath, std::ios::binary);
    if (!file) {
        log::Error("Failed to open save file: {}", filePath);
        return false;
    }

    const auto& buffer = writer.GetBuffer();
    file.write(reinterpret_cast<const char*>(buffer.data()), buffer.size());
    return true;
}

bool SceneManager::LoadGame(StringView slotName) {
    String filePath = savesPath + std::string(slotName) + ".save";

    std::ifstream file(filePath, std::ios::binary);
    if (!file) {
        log::Error("Failed to open save file: {}", filePath);
        return false;
    }

    // Read file
    file.seekg(0, std::ios::end);
    size_t size = file.tellg();
    file.seekg(0, std::ios::beg);

    std::vector<u8> buffer(size);
    file.read(reinterpret_cast<char*>(buffer.data()), size);

    BitReader reader(buffer.data(), buffer.size());
    DeserializeWorld(reader);

    return true;
}

bool SceneManager::DeleteSave(StringView slotName) {
    String filePath = savesPath + std::string(slotName) + ".save";
    return std::filesystem::remove(filePath);
}

std::vector<String> SceneManager::ListSaves() const {
    std::vector<String> saves;
    for (const auto& entry : std::filesystem::directory_iterator(savesPath)) {
        if (entry.path().extension() == ".save") {
            saves.push_back(entry.path().stem().string());
        }
    }
    return saves;
}

void SceneManager::SerializeWorld(BitWriter& writer) const {
    writer.WriteUInt(1, 32); // Version

    // Save active scenes
    u32 activeCount = 0;
    for (const auto& [name, loaded] : scenes) {
        if (loaded.active) activeCount++;
    }
    writer.WriteUInt(activeCount, 32);

    for (const auto& [name, loaded] : scenes) {
        if (!loaded.active) continue;
        writer.WriteString(name);
        loaded.scene->Serialize(writer);
    }

    // Save ECS world state
    // This would serialize all entities and components
}

void SceneManager::DeserializeWorld(BitReader& reader) {
    u32 version;
    reader.ReadUInt(version, 32);

    u32 activeCount;
    reader.ReadUInt(activeCount, 32);

    for (u32 i = 0; i < activeCount; ++i) {
        String sceneName;
        reader.ReadString(sceneName);
        // Scene would be loaded and then deserialized
    }
}

// -----------------------------------------------------------------------------
// BUILT-IN SCENES IMPLEMENTATION
// -----------------------------------------------------------------------------

// MainMenuScene
bool MainMenuScene::OnLoad(SceneContext& ctx) {
    log::Info("Loading MainMenuScene");

    // Create UI
    menuPanel = std::make_unique<ui::UIPanel>();
    menuPanel->layout = ui::UIPanel::Layout::Vertical;
    menuPanel->spacing = 20;
    menuPanel->rect = {400, 200, 1120, 680};

    // Title
    auto* title = menuPanel->AddChild<ui::UIText>();
    title->text = "CALL OF DUTY 3";
    title->style.fontSize = 48;
    title->style.color = ui::UIColor::White();
    title->style.hAlign = ui::UIHorizontalAlign::Center;

    // Subtitle
    auto* subtitle = menuPanel->AddChild<ui::UIText>();
    subtitle->text = "Native Windows 10 Port";
    subtitle->style.fontSize = 18;
    subtitle->style.color = ui::UIColor(0xAAAAAAFF);
    subtitle->style.hAlign = ui::UIHorizontalAlign::Center;

    // Buttons
    auto* btnCampaign = menuPanel->AddChild<ui::UIButton>();
    btnCampaign->text = "CAMPAIGN";
    btnCampaign->style.fontSize = 24;
    btnCampaign->onClick = [this, &ctx]() {
        ctx.sceneManager->LoadSceneByType(SceneType::Campaign, "sp_mission_1");
    };

    auto* btnMultiplayer = menuPanel->AddChild<ui::UIButton>();
    btnMultiplayer->text = "MULTIPLAYER";
    btnMultiplayer->style.fontSize = 24;
    btnMultiplayer->onClick = [this, &ctx]() {
        ctx.sceneManager->LoadSceneByType(SceneType::Multiplayer, "mp_bocage");
    };

    auto* btnOptions = menuPanel->AddChild<ui::UIButton>();
    btnOptions->text = "OPTIONS";
    btnOptions->style.fontSize = 24;
    btnOptions->onClick = [this, &ctx]() {
        ctx.sceneManager->LoadScene("Options");
    };

    auto* btnQuit = menuPanel->AddChild<ui::UIButton>();
    btnQuit->text = "QUIT";
    btnQuit->style.fontSize = 24;
    btnQuit->onClick = []() {
        PostQuitMessage(0);
    };

    // Set as UI root
    ctx.ui.SetRoot(std::move(menuPanel));

    return true;
}

void MainMenuScene::OnUnload(SceneContext& ctx) {
    ctx.ui.SetRoot(nullptr);
}

void MainMenuScene::OnActivate(SceneContext& ctx) {
    ctx.ui.SetRoot(std::move(menuPanel));
    ctx.ui.GetRoot()->layout = ui::UIPanel::Layout::Vertical;
}

void MainMenuScene::OnVariableUpdate(SceneContext& ctx, float dt, float time, u32 frame) {
    // Animate background, etc.
}

// CampaignScene
bool CampaignScene::OnLoad(SceneContext& ctx) {
    log::Info("Loading Campaign: {}", currentMap);

    // Load level
    assets::LevelLoadInfo levelInfo;
    if (!assets::LevelLoader::LoadLevel(currentMap, levelInfo)) {
        log::Error("Failed to load campaign map: {}", currentMap);
        return false;
    }

    // Instantiate level
    assets::LevelLoader::InstantiateLevel(ctx.world, levelInfo, ctx.assets, ctx.device);

    // Load last checkpoint
    LoadLastCheckpoint(ctx);

    return true;
}

void CampaignScene::OnUnload(SceneContext& ctx) {
    // Save checkpoint before unloading
    // ...
}

void CampaignScene::OnFixedUpdate(SceneContext& ctx, float dt, u32 tick) {
    if (!missionActive) return;

    // Check mission objectives
    // Check player death
    // Update mission timer
    missionTime += dt;
}

void CampaignScene::OnEntityCreated(gameplay::Entity entity) {
    // Track important entities
}

void CampaignScene::OnPlayerConnect(u32 clientId) {
    // Spawn player at checkpoint
}

void CampaignScene::SetCheckpoint(StringView name) {
    // Save current state as checkpoint
}

void CampaignScene::LoadLastCheckpoint(SceneContext& ctx) {
    if (auto checkpoint = LoadCheckpoint(lastCheckpoint)) {
        // Restore player state
        // Restore entity states
    }
}

void CampaignScene::SaveCheckpoint(const CheckpointData& data) {
    checkpoints[data.name] = data;
    lastCheckpoint = data.name;
}

std::optional<CampaignScene::CheckpointData> CampaignScene::LoadCheckpoint(StringView name) {
    auto it = checkpoints.find(name);
    if (it != checkpoints.end()) {
        return it->second;
    }
    return std::nullopt;
}

// MultiplayerScene
bool MultiplayerScene::OnLoad(SceneContext& ctx) {
    log::Info("Loading Multiplayer: {} ({})", currentMap, gameType);

    // Load level
    assets::LevelLoadInfo levelInfo;
    if (!assets::LevelLoader::LoadLevel(currentMap, levelInfo)) {
        return false;
    }

    assets::LevelLoader::InstantiateLevel(ctx.world, levelInfo, ctx.assets, ctx.device);

    // Start match
    StartMatch();

    return true;
}

void MultiplayerScene::OnUnload(SceneContext& ctx) {
    EndMatch(0);
}

void MultiplayerScene::OnFixedUpdate(SceneContext& ctx, float dt, u32 tick) {
    if (matchState == MatchState::InProgress) {
        matchTimeRemaining -= dt;
        if (matchTimeRemaining <= 0) {
            EndMatch(0); // Tie or determine winner
        }
    }
}

void MultiplayerScene::OnPlayerConnect(u32 clientId) {
    // Spawn player
    if (matchState == MatchState::InProgress) {
        // Respawn logic
    }
}

void MultiplayerScene::OnPlayerDisconnect(u32 clientId) {
    // Handle disconnect
}

void MultiplayerScene::StartMatch() {
    matchState = MatchState::Starting;
    matchTimeRemaining = timeLimit > 0 ? static_cast<f32>(timeLimit) : 600.0f; // 10 min default

    // Countdown then start
    // ...
    matchState = MatchState::InProgress;
}

void MultiplayerScene::EndMatch(u32 winningTeam) {
    matchState = MatchState::Ended;
    // Show scoreboard, etc.
}

void MultiplayerScene::SetMatchTime(f32 seconds) {
    matchTimeRemaining = seconds;
}

} // namespace cod3::scene