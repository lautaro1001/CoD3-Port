#pragma once
// CoD3 Port - Scripting System (Lua via sol2)
// ===========================================
// Reemplazo del VM GSC bytecode con Lua 5.4 + JIT opcional

#include "Core.h"
#include <sol/sol.hpp>
#include <unordered_map>
#include <filesystem>
#include <functional>

namespace cod3::scripting {

// -----------------------------------------------------------------------------
// CONFIGURATION
// -----------------------------------------------------------------------------
struct ScriptConfig {
    String scriptsPath = "scripts/";        // Directorio base
    bool enableJIT = true;                  // LuaJIT si disponible
    bool sandbox = true;                    // Restringir APIs peligrosas
    u32 maxMemoryMB = 64;                   // Límite memoria por VM
    u32 instructionLimit = 1000000;         // Instrucciones por frame
    bool debugMode = false;                 // Debug hooks
    bool hotReload = true;                  // Recarga en caliente
};

// -----------------------------------------------------------------------------
// SCRIPT VM (wrapper sobre sol::state)
// -----------------------------------------------------------------------------
class ScriptVM {
public:
    ScriptVM();
    ~ScriptVM();

    bool Initialize(const ScriptConfig& config);
    void Shutdown();

    // Ejecución
    bool ExecuteFile(StringView path);
    bool ExecuteString(StringView code, StringView chunkName = "chunk");

    // Funciones
    template<typename... Args>
    bool CallFunction(StringView name, Args&&... args) {
        try {
            auto func = lua[name];
            if (!func.valid()) return false;
            func(std::forward<Args>(args)...);
            return true;
        } catch (const sol::error& e) {
            log::Error("Lua call '{}' failed: {}", name, e.what());
            return false;
        }
    }

    template<typename Ret, typename... Args>
    std::optional<Ret> CallFunctionRet(StringView name, Args&&... args) {
        try {
            auto func = lua[name];
            if (!func.valid()) return std::nullopt;
            return func(std::forward<Args>(args)...);
        } catch (const sol::error& e) {
            log::Error("Lua call '{}' failed: {}", name, e.what());
            return std::nullopt;
        }
    }

    // Globals
    template<typename T>
    void SetGlobal(StringView name, T&& value) {
        lua[name] = std::forward<T>(value);
    }

    template<typename T>
    std::optional<T> GetGlobal(StringView name) const {
        try {
            return lua[name].get<T>();
        } catch (...) {
            return std::nullopt;
        }
    }

    // Tables
    sol::table CreateTable() { return lua.create_table(); }
    sol::table GetTable(StringView name) { return lua[name]; }

    // Coroutines (para wait, waittill estilo GSC)
    struct Coroutine {
        sol::thread thread;
        sol::protected_function func;
        bool alive = true;
    };
    std::shared_ptr<Coroutine> CreateCoroutine(sol::protected_function func);
    bool ResumeCoroutine(std::shared_ptr<Coroutine> co, std::optional<f32> dt = std::nullopt);

    // Event system (notify/waittill)
    void Notify(StringView eventName, sol::variadic_args args);
    void WaitForEvent(std::shared_ptr<Coroutine> co, StringView eventName);
    void EndOn(StringView eventName, std::shared_ptr<Coroutine> co);

    // Module loading
    bool LoadModule(StringView name);  // require("name")
    void RegisterModule(StringView name, sol::table module);

    // Access to raw state
    sol::state& GetState() { return lua; }
    const sol::state& GetState() const { return lua; }

    // Debug
    void SetDebugHook(std::function<void(sol::protected_function, sol::stack::record)> hook);

private:
    ScriptConfig config;
    sol::state lua;
    std::unordered_map<String, sol::table> loadedModules;

    // Event system
    struct EventListener {
        std::shared_ptr<Coroutine> co;
        String eventName;
    };
    std::vector<EventListener> eventListeners;

    // Sandbox
    void SetupSandbox();
    void SetupStdLibs();
    void SetupGameAPI();
    static void MemoryAllocHook(void* ud, void* ptr, size_t osize, size_t nsize);
};

// -----------------------------------------------------------------------------
// GAME API BINDINGS (expuesto a Lua)
// -----------------------------------------------------------------------------
namespace api {

// Entity handle para Lua
struct LuaEntity {
    gameplay::Entity entity = gameplay::INVALID_ENTITY;
    gameplay::World* world = nullptr;

    // Métodos
    bool IsValid() const;
    template<typename T> T* GetComponent() const;
    template<typename T> T* AddComponent();
    template<typename T> void RemoveComponent();
    Vec3 GetOrigin() const;
    void SetOrigin(const Vec3& pos);
    Angles GetAngles() const;
    void SetAngles(const Angles& ang);
    Vec3 GetVelocity() const;
    void SetVelocity(const Vec3& vel);
    String GetClassname() const;
    void SetClassname(StringView name);
    u32 GetHealth() const;
    void SetHealth(u32 hp);
    void Damage(u32 amount, LuaEntity attacker = {});
    void Kill(LuaEntity attacker = {});
    bool IsAlive() const;
    u32 GetTeam() const;
    void SetTeam(u32 team);
    bool IsEnemy(const LuaEntity& other) const;
    bool IsPlayer() const;
    u32 GetClientNum() const;
};

// Player API
struct LuaPlayer {
    gameplay::Entity entity;
    gameplay::World* world;

    void GiveWeapon(StringView weaponName, int ammo = -1);
    void TakeWeapon(StringView weaponName);
    void SwitchWeapon(StringView weaponName);
    LuaEntity GetCurrentWeapon() const;
    void SetAmmo(StringView weaponName, int clip, int reserve);
    int GetAmmo(StringView weaponName) const;
    void GiveAmmo(StringView weaponName, int amount);
    void SetHealth(u32 hp);
    void SetArmor(u32 armor);
    void Freeze(bool freeze);
    void SetOrigin(const Vec3& pos);
    void SetAngles(const Angles& ang);
    void SetVelocity(const Vec3& vel);
    void Print(StringView message);
    void iPrintLn(StringView message);
    void iPrintLnBold(StringView message);
    void PlaySound(StringView alias, f32 volume = 1.0f);
    void PlayLocalSound(StringView alias);
};

// Level/Map API
struct LuaLevel {
    gameplay::World* world;

    LuaEntity SpawnEntity(StringView classname, const Vec3& origin, const Angles& angles = {});
    void RemoveEntity(LuaEntity ent);
    LuaEntity GetEntity(u32 id) const;
    std::vector<LuaEntity> GetEntitiesByClass(StringView classname) const;
    std::vector<LuaEntity> GetEntitiesInRadius(const Vec3& origin, f32 radius) const;
    void SetDvar(StringView name, StringView value);
    String GetDvar(StringView name) const;
    void MapRestart();
    void ChangeMap(StringView mapName);
    u32 GetTime() const;              // Milliseconds
    f32 GetFrameTime() const;         // Seconds
};

// Utility API
struct LuaUtil {
    static f32 RandomFloat(f32 min, f32 max);
    static i32 RandomInt(i32 min, i32 max);
    static f32 Distance(const Vec3& a, const Vec3& b);
    static f32 Distance2D(const Vec3& a, const Vec3& b);
    static Vec3 VectorAdd(const Vec3& a, const Vec3& b);
    static Vec3 VectorSub(const Vec3& a, const Vec3& b);
    static Vec3 VectorScale(const Vec3& v, f32 scale);
    static Vec3 VectorNormalize(const Vec3& v);
    static f32 VectorDot(const Vec3& a, const Vec3& b);
    static Vec3 VectorCross(const Vec3& a, const Vec3& b);
    static Angles VectorToAngles(const Vec3& v);
    static Vec3 AnglesToForward(const Angles& a);
    static Vec3 AnglesToRight(const Angles& a);
    static Vec3 AnglesToUp(const Angles& a);
    static Vec3 Lerp(const Vec3& a, const Vec3& b, f32 t);
    static Angles Slerp(const Angles& a, const Angles& b, f32 t);
};

// Time API
struct LuaTime {
    static u32 GetTime();           // Server time ms
    static f32 GetFrameTime();      // Frame time seconds
    static f32 GetRealTime();       // Real time seconds
};

// Game API
struct LuaGame {
    static void SendServerCommand(u32 clientNum, StringView command);
    static void KickClient(u32 clientNum, StringView reason);
    static void BanClient(u32 clientNum, StringView reason);
    static u32 GetPlayerCount();
    static std::vector<LuaPlayer> GetPlayers();
    static bool IsDedicated();
    static String GetMapName();
    static String GetGameType();
};

// -----------------------------------------------------------------------------
// GSC COMPATIBILITY LAYER
// -----------------------------------------------------------------------------
// Funciones estilo GSC para facilitar port de scripts
namespace gsc {

// wait( frames )
void Wait(std::shared_ptr<ScriptVM::Coroutine> co, u32 frames = 1);

// wait( seconds )
void WaitFloat(std::shared_ptr<ScriptVM::Coroutine> co, f32 seconds);

// waittill( event )
void WaitTill(std::shared_ptr<ScriptVM::Coroutine> co, StringView event);

// notify( event, ...args )
void Notify(StringView event, sol::variadic_args args);

// endon( event )
void EndOn(StringView event, std::shared_ptr<ScriptVM::Coroutine> co);

// thread function()
std::shared_ptr<ScriptVM::Coroutine> Thread(sol::protected_function func);

// self, level, game, players
extern thread_local LuaEntity* g_self;
extern thread_local LuaLevel* g_level;
extern thread_local LuaGame* g_game;
extern thread_local std::vector<LuaPlayer>* g_players;

// Entity methods (estilo GSC)
void SetOrigin(LuaEntity* ent, const Vec3& pos);
Vec3 GetOrigin(LuaEntity* ent);
void SetAngles(LuaEntity* ent, const Angles& ang);
Angles GetAngles(LuaEntity* ent);
void Delete(LuaEntity* ent);
bool IsDefined(LuaEntity* ent);
String GetClassname(LuaEntity* ent);
void SetModel(LuaEntity* ent, StringView model);
void LinkTo(LuaEntity* ent, LuaEntity* parent);
void Unlink(LuaEntity* ent);
void PlaySound(LuaEntity* ent, StringView alias);
void StopSound(LuaEntity* ent, StringView alias);
void Trigger(LuaEntity* ent, StringView triggerName);

// Player methods
void GiveWeapon(LuaPlayer* player, StringView weapon, int ammo = -1);
void TakeWeapon(LuaPlayer* player, StringView weapon);
void SwitchWeapon(LuaPlayer* player, StringView weapon);
void SetClientDvar(LuaPlayer* player, StringView dvar, StringView value);
String GetClientDvar(LuaPlayer* player, StringView dvar);
void Print(LuaPlayer* player, StringView msg);
void iPrintLn(LuaPlayer* player, StringView msg);
void iPrintLnBold(LuaPlayer* player, StringView msg);

// Math
f32 Distance(const Vec3& a, const Vec3& b);
f32 Distance2D(const Vec3& a, const Vec3& b);
Vec3 AnglesToForward(const Angles& a);
Vec3 AnglesToRight(const Angles& a);
Vec3 AnglesToUp(const Angles& a);
Angles VectorToAngles(const Vec3& v);

// Time
u32 GetTime();
f32 GetFrameTime();

// Random
f32 RandomFloat(f32 min, f32 max);
i32 RandomInt(i32 min, i32 max);

// Debug
void Print(StringView msg);
void Error(StringView msg);
void Assert(bool condition, StringView msg);

} // namespace gsc

} // namespace api

// -----------------------------------------------------------------------------
// SCRIPT MANAGER (gestor de VMs por contexto)
// -----------------------------------------------------------------------------
class ScriptManager {
public:
    static ScriptManager& Instance() {
        static ScriptManager instance;
        return instance;
    }

    bool Initialize(const ScriptConfig& config);
    void Shutdown();

    // VMs por contexto
    enum class Context : u8 { Server, Client, UI, Menu };

    ScriptVM* GetVM(Context ctx);
    const ScriptVM* GetVM(Context ctx) const;

    // Carga de scripts
    bool LoadScript(Context ctx, StringView path, StringView name = "");
    bool LoadScriptString(Context ctx, StringView code, StringView name);
    void UnloadScript(Context ctx, StringView name);

    // Hot reload
    void EnableHotReload(bool enable);
    void CheckHotReload();

    // Callbacks de eventos
    void OnGameInit();
    void OnGameShutdown();
    void OnMapLoad(StringView mapName);
    void OnMapUnload();
    void OnPlayerConnect(u32 clientNum);
    void OnPlayerDisconnect(u32 clientNum);
    void OnPlayerSpawn(u32 clientNum);
    void OnPlayerDeath(u32 victim, u32 attacker, u32 weapon);
    void OnFrame(float dt);

    // GSC-style globals access
    api::LuaLevel* GetLevelAPI() { return &levelAPI; }
    api::LuaGame* GetGameAPI() { return &gameAPI; }

private:
    ScriptConfig config;
    std::array<std::unique_ptr<ScriptVM>, 4> vms;
    std::unordered_map<String, std::filesystem::file_time_type> scriptTimestamps;
    bool hotReloadEnabled = true;

    api::LuaLevel levelAPI;
    api::LuaGame gameAPI;

    void SetupVM(ScriptVM& vm, Context ctx);
    void BindGameAPI(ScriptVM& vm);
    void BindGSCCompat(ScriptVM& vm);
};

// -----------------------------------------------------------------------------
// COMPILADOR GSC → LUA (transpilador básico)
// -----------------------------------------------------------------------------
class GSCToLuaTranspiler {
public:
    struct Result {
        String luaCode;
        std::vector<String> errors;
        std::vector<String> warnings;
        bool success = false;
    };

    // Transpila bytecode GSC descompilado (pseudo-código) a Lua
    static Result Transpile(StringView gscPseudoCode);

    // Transpila desde archivo .gsc descompilado
    static Result TranspileFile(StringView path);

private:
    static String ConvertFunction(StringView func);
    static String ConvertStatement(StringView stmt);
    static String ConvertExpression(StringView expr);
    static String ConvertWaitCall(StringView call);
    static String ConvertNotifyCall(StringView call);
    static String ConvertThreadCall(StringView call);
};

} // namespace cod3::scripting