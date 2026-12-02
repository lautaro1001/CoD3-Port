#pragma once
// CoD3 Port - Entity Component System (ECS)
// =========================================
// Wrapper sobre entt con API estilo CoD y utilidades

#include "Core.h"
#include <entt/entt.hpp>

namespace cod3::gameplay {

// -----------------------------------------------------------------------------
// TYPE ALIASES
// -----------------------------------------------------------------------------
using Registry = entt::registry;
using Entity = entt::entity;
using EntityHandle = cod3::EntityHandle;  // Wrapper tipado

static constexpr Entity INVALID_ENTITY = entt::null;

// -----------------------------------------------------------------------------
// COMPONENT BASE (para reflection/serialization)
// -----------------------------------------------------------------------------
struct ComponentBase {
    virtual ~ComponentBase() = default;
    virtual void Serialize(BitWriter&) const {}
    virtual void Deserialize(BitReader&) {}
    virtual ComponentBase* Clone() const = 0;
};

template<typename Derived>
struct Component : ComponentBase {
    ComponentBase* Clone() const override {
        return new Derived(static_cast<const Derived&>(*this));
    }
};

// -----------------------------------------------------------------------------
// CORE COMPONENTS (siempre presentes)
// -----------------------------------------------------------------------------

// Transform - posición, rotación, escala en mundo
struct Transform : Component<Transform> {
    Vec3 position{0.0f};
    Quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    Vec3 scale{1.0f};

    [[nodiscard]] Mat4 ToMatrix() const {
        return glm::translate(Mat4(1.0f), position) *
               glm::mat4_cast(rotation) *
               glm::scale(Mat4(1.0f), scale);
    }

    [[nodiscard]] Mat4 ToMatrixNoScale() const {
        return glm::translate(Mat4(1.0f), position) *
               glm::mat4_cast(rotation);
    }
};

// Name - identificación legible
struct Name : Component<Name> {
    String value;
    Name() = default;
    explicit Name(StringView n) : value(n) {}
};

// Active - habilitado/deshabilitado
struct Active : Component<Active> {
    bool value = true;
};

// Parent/Children - jerarquía
struct Parent : Component<Parent> {
    Entity entity = INVALID_ENTITY;
};

struct Children : Component<Children> {
    std::vector<Entity> entities;

    void Add(Entity child) { entities.push_back(child); }
    void Remove(Entity child) {
        entities.erase(std::remove(entities.begin(), entities.end(), child), entities.end());
    }
};

// -----------------------------------------------------------------------------
// RENDER COMPONENTS
// -----------------------------------------------------------------------------

// MeshReference - referencia a asset de modelo
struct MeshReference : Component<MeshReference> {
    MeshHandle mesh = INVALID_MESH;
    uint32 submeshIndex = 0;  // Para modelos con múltiples superficies
    bool castShadow = true;
    bool receiveShadow = true;
    bool motionBlur = true;
};

// MaterialOverride - override de material por instancia
struct MaterialOverride : Component<MaterialOverride> {
    MaterialHandle material = INVALID_MATERIAL;
    // Parámetros de override (se mezclan con material base)
    Color32 colorTint = Color32::White();
    float roughness = -1.0f;      // -1 = usar material
    float metallic = -1.0f;
    float alphaRef = -1.0f;
};

// SkinnedMesh - referencia a modelo con skinning
struct SkinnedMesh : Component<SkinnedMesh> {
    MeshHandle mesh = INVALID_MESH;
    std::vector<Mat4> boneMatrices;  // Actualizado por AnimationSystem
    uint32 maxBones = 128;
};

// -----------------------------------------------------------------------------
// PHYSICS COMPONENTS
// -----------------------------------------------------------------------------

enum class ColliderType : u8 {
    None = 0,
    Sphere,
    Box,
    Capsule,
    Cylinder,
    ConvexHull,
    TriangleMesh,
    Heightfield,
};

struct Collider : Component<Collider> {
    ColliderType type = ColliderType::None;
    Vec3 center{0.0f};           // Offset local
    Vec3 halfExtents{0.5f};      // Para box
    float radius = 0.5f;         // Para sphere/capsule/cylinder
    float height = 1.0f;         // Para capsule/cylinder
    bool isTrigger = false;
    uint32 collisionLayer = 0;   // Layer bitmask
    uint32 collisionMask = 0xFFFFFFFF;
};

struct RigidBody : Component<RigidBody> {
    enum class Type : u8 { Static, Kinematic, Dynamic } type = Type::Dynamic;
    float mass = 1.0f;
    float linearDamping = 0.05f;
    float angularDamping = 0.05f;
    bool useGravity = true;
    bool isSleeping = false;
    bool canSleep = true;
    // Constraints
    bool lockTranslationX = false;
    bool lockTranslationY = false;
    bool lockTranslationZ = false;
    bool lockRotationX = false;
    bool lockRotationY = false;
    bool lockRotationZ = false;
};

struct CharacterController : Component<CharacterController> {
    float stepHeight = 0.2f;
    float slopeLimit = 45.0f;  // grados
    float jumpHeight = 1.5f;
    float gravity = -9.81f;
    float airControl = 0.3f;
    bool isGrounded = false;
    Vec3 velocity{0.0f};
    // Estado interno
    float coyoteTime = 0.0f;
    float jumpBufferTime = 0.0f;
};

// -----------------------------------------------------------------------------
// GAMEPLAY COMPONENTS
// -----------------------------------------------------------------------------

struct Health : Component<Health> {
    float current = 100.0f;
    float max = 100.0f;
    float regenRate = 0.0f;
    float regenDelay = 5.0f;
    float lastDamageTime = 0.0f;
    bool isDead = false;

    void Damage(float amount, Entity instigator = INVALID_ENTITY) {
        if (isDead) return;
        current = std::max(0.0f, current - amount);
        lastDamageTime = cod3::Now();
        if (current <= 0.0f) {
            isDead = true;
            current = 0.0f;
        }
    }

    void Heal(float amount) {
        if (isDead) return;
        current = std::min(max, current + amount);
    }
};

struct Team : Component<Team> {
    enum Id : u8 { None = 0, Alpha = 1, Bravo = 2, Spectator = 255 } id = None;

    [[nodiscard]] bool IsEnemy(const Team& other) const {
        return id != other.id && id != None && other.id != None && other.id != Spectator;
    }
    [[nodiscard]] bool IsFriendly(const Team& other) const {
        return id == other.id && id != None;
    }
};

struct PlayerInput : Component<PlayerInput> {
    Vec2 moveInput{0.0f};      // forward/right (-1..1)
    Vec2 lookInput{0.0f};      // pitch/yaw delta
    bool jump = false;
    bool sprint = false;
    bool crouch = false;
    bool prone = false;
    bool use = false;
    bool attack = false;
    bool altAttack = false;
    bool reload = false;
    uint32 weaponSlot = 0;
    // Network
    uint32 commandSequence = 0;
    uint32 serverTime = 0;
};

struct PlayerState : Component<PlayerState> {
    enum class Stance : u8 { Stand, Crouch, Prone } stance = Stance::Stand;
    enum class MoveType : u8 { Walk, Sprint, Swim, Fly, Noclip } moveType = MoveType::Walk;

    float eyeHeight = 1.7f;
    float crouchEyeHeight = 1.0f;
    float proneEyeHeight = 0.4f;

    float walkSpeed = 5.0f;
    float sprintSpeed = 9.0f;
    float crouchSpeed = 2.5f;
    float proneSpeed = 1.5f;

    float jumpVelocity = 8.0f;
    float gravity = -9.81f;

    // Camera
    float viewBobAmplitude = 0.02f;
    float viewBobFrequency = 10.0f;
    float viewBobTimer = 0.0f;

    // Lean
    float leanAngle = 0.0f;
    float leanSpeed = 5.0f;
};

struct Weapon : Component<Weapon> {
    String name;
    String displayName;

    // Stats
    float damage = 25.0f;
    float range = 1000.0f;
    float fireRate = 600.0f;  // RPM
    float spread = 0.0f;      // grados
    float recoil = 0.5f;      // grados por disparo
    float recoilRecovery = 10.0f;

    // Ammo
    int32 clipSize = 30;
    int32 ammoInClip = 30;
    int32 reserveAmmo = 90;
    int32 maxReserveAmmo = 300;

    // Timing
    float reloadTime = 2.5f;
    float equipTime = 0.5f;
    float unequipTime = 0.2f;

    // Effects
    String muzzleFlashEffect;
    String impactEffect;
    String tracerEffect;
    String fireSound;
    String reloadSound;
    String dryFireSound;

    // State
    float nextFireTime = 0.0f;
    float reloadEndTime = 0.0f;
    bool isReloading = false;
    bool isEquipping = false;
};

struct Inventory : Component<Inventory> {
    static constexpr int MAX_WEAPONS = 8;
    std::array<Entity, MAX_WEAPONS> weapons{};
    int32 currentWeapon = 0;
    int32 previousWeapon = -1;

    [[nodiscard]] Entity GetCurrentWeapon() const {
        return (currentWeapon >= 0 && currentWeapon < MAX_WEAPONS)
            ? weapons[currentWeapon] : INVALID_ENTITY;
    }
};

struct AIComponent : Component<AIComponent> {
    enum class Type : u8 { None, Soldier, Vehicle, Turret, Civilian } type = Type::Soldier;
    enum class State : u8 { Idle, Patrol, Chase, Attack, Flee, Dead } state = State::Idle;

    Entity target = INVALID_ENTITY;
    Vec3 homePosition{0.0f};
    float patrolRadius = 50.0f;
    float detectionRange = 100.0f;
    float attackRange = 50.0f;
    float reactionTime = 0.5f;
    float lastSeenTargetTime = 0.0f;
    Vec3 lastKnownTargetPos{0.0f};

    // Behavior tree / FSM reference
    String behaviorTree;
    uint32 behaviorNode = 0;
};

struct NavigationAgent : Component<NavigationAgent> {
    float radius = 0.5f;
    float height = 1.8f;
    float maxSpeed = 5.0f;
    float acceleration = 20.0f;
    float turnSpeed = 180.0f;  // deg/s
    Vec3 destination{0.0f};
    bool hasPath = false;
    std::vector<Vec3> pathCorners;
    int currentCorner = 0;
};

struct Animator : Component<Animator> {
    struct Layer {
        uint32 currentState = 0;
        float currentTime = 0.0f;
        float playbackSpeed = 1.0f;
        bool loop = true;
        uint32 nextState = 0;
        float transitionTime = 0.0f;
        float transitionDuration = 0.2f;
    };

    std::vector<Layer> layers;
    std::unordered_map<String, uint32> stateNameToIndex;
    // Referencia a asset de animación
    // AnimationHandle animationAsset;
};

struct AudioSource : Component<AudioSource> {
    SoundHandle sound = INVALID_SOUND;
    bool playOnStart = false;
    bool loop = false;
    bool spatial = true;  // 3D positional
    float volume = 1.0f;
    float pitch = 1.0f;
    float minDistance = 1.0f;
    float maxDistance = 100.0f;
    float dopplerLevel = 1.0f;
    // State
    bool isPlaying = false;
    float currentTime = 0.0f;
};

struct LightComponent : Component<LightComponent> {
    enum class Type : u8 { Directional, Point, Spot } type = Type::Point;
    Color32 color = Color32::White();
    float intensity = 1.0f;
    float range = 10.0f;
    float innerAngle = 30.0f;  // Spot
    float outerAngle = 45.0f;  // Spot
    bool castShadows = false;
    float shadowBias = 0.005f;
    float shadowNormalBias = 0.02f;
};

// -----------------------------------------------------------------------------
// NETWORK COMPONENTS
// -----------------------------------------------------------------------------

struct NetworkIdentity : Component<NetworkIdentity> {
    uint32 netId = 0;              // Asignado por servidor
    bool isServer = false;         // Autoridad
    bool isOwner = false;          // Cliente dueño
    uint32 lastAckedSequence = 0;
    float lastUpdateTime = 0.0f;
    // Interpolación
    struct NetworkState {
        Vec3 position;
        Quat rotation;
        Vec3 velocity;
        uint32 tick;
    };
    std::array<NetworkState, 64> history;
    int historyHead = 0;
};

struct NetworkTransform : Component<NetworkTransform> {
    // Solo en entidades con NetworkIdentity
    // Cliente: interpola hacia server state
    // Servidor: envía estado
    float syncInterval = 1.0f / 20.0f;  // 20 Hz
    float lastSyncTime = 0.0f;
    bool teleport = false;  // Forzar teleport (spawn, respawn)
};

struct PlayerNetwork : Component<PlayerNetwork> {
    // Estado predicho (cliente) / autoritativo (servidor)
    UserCommand lastCommand;
    PlayerState predictedState;
    PlayerState serverState;
    std::deque<UnackedCommand> unackedCommands;
    float serverTimeOffset = 0.0f;  // Diferencia tiempo servidor-cliente
    float rtt = 0.0f;
};

// -----------------------------------------------------------------------------
// ECS WORLD / SCENE
// -----------------------------------------------------------------------------

class World {
public:
    World() = default;
    ~World() = default;

    // Entity management
    Entity CreateEntity() { return registry.create(); }
    void DestroyEntity(Entity e) { registry.destroy(e); }
    [[nodiscard]] bool IsValid(Entity e) const { return registry.valid(e); }

    // Component access
    template<typename T>
    T& Add(Entity e) { return registry.emplace<T>(e); }

    template<typename T, typename... Args>
    T& Add(Entity e, Args&&... args) { return registry.emplace<T>(e, std::forward<Args>(args)...); }

    template<typename T>
    [[nodiscard]] T* Get(Entity e) { return registry.try_get<T>(e); }

    template<typename T>
    [[nodiscard]] const T* Get(Entity e) const { return registry.try_get<T>(e); }

    template<typename T>
    void Remove(Entity e) { registry.remove<T>(e); }

    template<typename T>
    [[nodiscard]] bool Has(Entity e) const { return registry.all_of<T>(e); }

    // Views (iteración eficiente)
    template<typename... Components>
    [[nodiscard]] auto View() { return registry.view<Components...>(); }

    template<typename... Components>
    [[nodiscard]] auto View() const { return registry.view<Components...>(); }

    // Groups (más rápido para acceso frecuente)
    template<typename Owned, typename... Components>
    [[nodiscard]] auto Group() { return registry.group<Owned>(entt::get<Components...>); }

    // Queries
    template<typename... Components>
    [[nodiscard]] bool Any() const { return registry.any_of<Components...>(); }

    template<typename... Components>
    [[nodiscard]] bool All(Entity e) const { return registry.all_of<Components...>(e); }

    // Iteración con callback
    template<typename Func>
    void Each(Func&& func) { registry.each(std::forward<Func>(func)); }

    template<typename... Components, typename Func>
    void Each(Func&& func) { registry.view<Components...>().each(std::forward<Func>(func)); }

    // Serialización de red
    void SerializeSnapshot(BitWriter& writer, uint32 lastAckedTick);
    void DeserializeSnapshot(BitReader& reader);

    // Contexto global
    template<typename T>
    void SetContext(T ctx) { registry.set<T>(std::move(ctx)); }

    template<typename T>
    [[nodiscard]] T* GetContext() { return registry.try_ctx<T>(); }

    template<typename T>
    [[nodiscard]] const T* GetContext() const { return registry.try_ctx<T>(); }

private:
    Registry registry;
};

// -----------------------------------------------------------------------------
// SYSTEMS (update functions)
// -----------------------------------------------------------------------------

struct SystemContext {
    World& world;
    float dt;
    float time;
    uint32 frame;
    uint32 tick;
};

using SystemFunc = void(*)(SystemContext&);

// Sistema de movimiento de personaje
void CharacterMovementSystem(SystemContext& ctx);

// Sistema de animación
void AnimationSystem(SystemContext& ctx);

// Sistema de física (integración Jolt)
void PhysicsSystem(SystemContext& ctx);

// Sistema de IA
void AISystem(SystemContext& ctx);

// Sistema de armas
void WeaponSystem(SystemContext& ctx);

// Sistema de salud/daño
void HealthSystem(SystemContext& ctx);

// Sistema de red (cliente/servidor)
void NetworkSystem(SystemContext& ctx);

// Sistema de audio
void AudioSystem(SystemContext& ctx);

// Sistema de render (culling, submit)
void RenderSubmitSystem(SystemContext& ctx);

// -----------------------------------------------------------------------------
// SCENE MANAGEMENT
// -----------------------------------------------------------------------------

class Scene {
public:
    World world;
    String name;
    bool isLoaded = false;

    // Cargar desde archivo (JSON, binario)
    bool Load(StringView path);
    void Save(StringView path) const;

    // Lifecycle
    void OnLoad();
    void OnUnload();
    void OnActivate();
    void OnDeactivate();

    // Fixed timestep update
    void FixedUpdate(float dt, uint32 tick);

    // Variable timestep update (render, input, audio)
    void Update(float dt, float time, uint32 frame);

    // Render submission
    void SubmitRender();
};

} // namespace cod3::gameplay