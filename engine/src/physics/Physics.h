#pragma once
// CoD3 Port - Physics Integration (Jolt Physics)
// ==============================================
// Wrapper sobre Jolt Physics con API estilo CoD

#include "Core.h"
#include "gameplay/ECS.h"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/ConvexHullShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/HeightFieldShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Character/CharacterSettings.h>

namespace cod3::physics {

// -----------------------------------------------------------------------------
// CONFIGURATION
// -----------------------------------------------------------------------------
struct PhysicsConfig {
    uint32 maxBodies = 10000;
    uint32 maxBodyPairs = 10000;
    uint32 maxContactConstraints = 10000;
    uint32 maxBroadPhaseLayers = 16;
    float gravity = -9.81f;
    uint32 numThreads = 0;  // 0 = auto
    bool enableValidation = false;
};

// -----------------------------------------------------------------------------
// LAYER / FILTER SYSTEM
// -----------------------------------------------------------------------------
enum class PhysicsLayer : uint16 {
    Static          = 0,  // Mundo estático
    Dynamic         = 1,  // Objetos dinámicos
    Player          = 2,  // Jugadores
    Vehicle         = 3,  // Vehículos
    Projectile      = 4,  // Proyectiles
    Ragdoll         = 5,  // Ragdolls
    Trigger         = 6,  // Triggers
    Debris          = 7,  // Escombros
    Water           = 8,  // Agua
    Climable        = 9,  // Escalable
    // Custom layers 10-15
};

struct CollisionFilter {
    using Mask = uint16_t;
    Mask layer = 0;
    Mask collidesWith = 0xFFFF;

    static CollisionFilter Default(PhysicsLayer layer) {
        CollisionFilter f;
        f.layer = static_cast<Mask>(layer);
        f.collidesWith = 0xFFFF;
        return f;
    }

    static CollisionFilter Player() {
        CollisionFilter f;
        f.layer = static_cast<Mask>(PhysicsLayer::Player);
        f.collidesWith = static_cast<Mask>(PhysicsLayer::Static) |
                         static_cast<Mask>(PhysicsLayer::Dynamic) |
                         static_cast<Mask>(PhysicsLayer::Vehicle) |
                         static_cast<Mask>(PhysicsLayer::Ragdoll);
        return f;
    }

    static CollisionFilter Projectile() {
        CollisionFilter f;
        f.layer = static_cast<Mask>(PhysicsLayer::Projectile);
        f.collidesWith = static_cast<Mask>(PhysicsLayer::Static) |
                         static_cast<Mask>(PhysicsLayer::Dynamic) |
                         static_cast<Mask>(PhysicsLayer::Player) |
                         static_cast<Mask>(PhysicsLayer::Vehicle) |
                         static_cast<Mask>(PhysicsLayer::Ragdoll);
        return f;
    }

    static CollisionFilter Trigger() {
        CollisionFilter f;
        f.layer = static_cast<Mask>(PhysicsLayer::Trigger);
        f.collidesWith = 0xFFFF;
        return f;
    }
};

// -----------------------------------------------------------------------------
// PHYSICS SYSTEM (Singleton)
// -----------------------------------------------------------------------------
class PhysicsSystem {
public:
    static PhysicsSystem& Instance() {
        static PhysicsSystem instance;
        return instance;
    }

    bool Initialize(const PhysicsConfig& config = {});
    void Shutdown();

    // Simulation
    void Step(float dt, int collisionSteps = 1, int velocitySteps = 2);

    // Body creation
    JPH::BodyID CreateRigidBody(const JPH::BodyCreationSettings& settings);
    JPH::BodyID CreateBox(const Vec3& halfExtents, const Vec3& position, const Quat& rotation,
                          JPH::EMotionType type, const CollisionFilter& filter);
    JPH::BodyID CreateSphere(float radius, const Vec3& position, const Quat& rotation,
                             JPH::EMotionType type, const CollisionFilter& filter);
    JPH::BodyID CreateCapsule(float radius, float height, const Vec3& position, const Quat& rotation,
                              JPH::EMotionType type, const CollisionFilter& filter);
    JPH::BodyID CreateConvexHull(const Vec3* vertices, uint32 count, const Vec3& position,
                                 const Quat& rotation, JPH::EMotionType type,
                                 const CollisionFilter& filter);
    JPH::BodyID CreateTriangleMesh(const Vec3* vertices, uint32 vertexCount,
                                   const uint32* indices, uint32 indexCount,
                                   const Vec3& position, const Quat& rotation,
                                   const CollisionFilter& filter);
    JPH::BodyID CreateHeightfield(const float* heightSamples, uint32 width, uint32 depth,
                                  float scaleX, float scaleY, float scaleZ,
                                  const Vec3& position, const CollisionFilter& filter);

    // Body management
    void DestroyBody(JPH::BodyID bodyID);
    void SetBodyPosition(JPH::BodyID bodyID, const Vec3& position, const Quat& rotation);
    void SetBodyVelocity(JPH::BodyID bodyID, const Vec3& linear, const Vec3& angular);
    void AddBodyForce(JPH::BodyID bodyID, const Vec3& force);
    void AddBodyImpulse(JPH::BodyID bodyID, const Vec3& impulse);
    void SetBodyActive(JPH::BodyID bodyID, bool active);

    // Queries
    struct RayCastResult {
        bool hit = false;
        JPH::BodyID bodyID = JPH::BodyID();
        Vec3 position;
        Vec3 normal;
        float fraction = 1.0f;  // 0..1 along ray
    };

    RayCastResult RayCast(const Vec3& origin, const Vec3& direction, float maxDistance,
                          const CollisionFilter& filter = CollisionFilter::Default());

    struct ShapeCastResult {
        bool hit = false;
        JPH::BodyID bodyID;
        Vec3 position;
        Vec3 normal;
        float fraction = 1.0f;
    };

    ShapeCastResult ShapeCast(const JPH::Shape* shape, const Vec3& position, const Quat& rotation,
                              const Vec3& direction, float maxDistance,
                              const CollisionFilter& filter = CollisionFilter::Default());

    // Overlap queries
    struct OverlapResult {
        JPH::BodyID bodyID;
        Vec3 position;
    };

    std::vector<OverlapResult> OverlapSphere(const Vec3& center, float radius,
                                             const CollisionFilter& filter = CollisionFilter::Default());

    // Character controller
    class CharacterControllerWrapper {
    public:
        CharacterControllerWrapper(const JPH::CharacterSettings& settings);
        ~CharacterControllerWrapper();

        void SetPosition(const Vec3& pos);
        void Move(const Vec3& velocity, float dt);
        void Jump();
        bool IsOnGround() const;
        Vec3 GetPosition() const;
        Vec3 GetVelocity() const;
        void SetMaxSlope(float degrees);
        void SetMaxStepHeight(float height);

    private:
        JPH::CharacterVirtual* character = nullptr;
        JPH::CharacterVirtualSettings settings;
    };

    std::unique_ptr<CharacterControllerWrapper> CreateCharacterController(
        const Vec3& position, float height, float radius,
        const CollisionFilter& filter = CollisionFilter::Player());

    // Debug
    void DrawDebug(class ICommandList* cmdList);

    // Accessors
    JPH::PhysicsSystem* GetJoltSystem() { return physicsSystem.get(); }
    JPH::BodyInterface* GetBodyInterface() { return &physicsSystem->GetBodyInterface(); }

private:
    PhysicsSystem() = default;
    ~PhysicsSystem() = default;

    std::unique_ptr<JPH::PhysicsSystem> physicsSystem;
    std::unique_ptr<JPH::TempAllocatorImpl> tempAllocator;
    std::unique_ptr<JPH::JobSystemThreadPool> jobSystem;
    PhysicsConfig currentConfig;
    uint64_t bodyInterfaceMutex = 0;  // Para thread safety
};

// -----------------------------------------------------------------------------
// ECS INTEGRATION HELPERS
// -----------------------------------------------------------------------------
namespace ecs {

// Sincronizar Transform de ECS con Jolt Body
void SyncTransformToJolt(gameplay::World& world, JPH::BodyInterface& bodyInterface);
void SyncJoltToTransform(gameplay::World& world, JPH::BodyInterface& bodyInterface);

// Crear body desde componente Collider + RigidBody
JPH::BodyID CreateBodyFromECS(gameplay::World& world, gameplay::Entity entity,
                              const gameplay::Transform& transform,
                              const gameplay::Collider& collider,
                              const gameplay::RigidBody& rigidBody,
                              JPH::BodyInterface& bodyInterface);

// Character controller desde ECS
std::unique_ptr<PhysicsSystem::CharacterControllerWrapper> CreateCharacterFromECS(
    gameplay::World& world, gameplay::Entity entity,
    const gameplay::Transform& transform,
    const gameplay::CharacterController& controller);

// Aplicar fuerzas desde gameplay (explosiones, push, etc.)
void ApplyExplosionForce(JPH::BodyInterface& bi, const Vec3& center, float radius, float magnitude);
void ApplyRadialImpulse(JPH::BodyInterface& bi, const Vec3& center, float radius, float impulse);

} // namespace ecs

// -----------------------------------------------------------------------------
// CONVERSION HELPERS (GLM ↔ JOLT)
// -----------------------------------------------------------------------------
inline JPH::Vec3 ToJolt(const Vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
inline JPH::Quat ToJolt(const Quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w); }
inline JPH::Mat44 ToJolt(const Mat4& m) { return JPH::Mat44(m[0][0], m[0][1], m[0][2], m[0][3],
                                                            m[1][0], m[1][1], m[1][2], m[1][3],
                                                            m[2][0], m[2][1], m[2][2], m[2][3],
                                                            m[3][0], m[3][1], m[3][2], m[3][3]); }

inline Vec3 FromJolt(const JPH::Vec3& v) { return Vec3(v.GetX(), v.GetY(), v.GetZ()); }
inline Quat FromJolt(const JPH::Quat& q) { return Quat(q.GetX(), q.GetY(), q.GetZ(), q.GetW()); }
inline Mat4 FromJolt(const JPH::Mat44& m) { return Mat4(m(0,0), m(0,1), m(0,2), m(0,3),
                                                         m(1,0), m(1,1), m(1,2), m(1,3),
                                                         m(2,0), m(2,1), m(2,2), m(2,3),
                                                         m(3,0), m(3,1), m(3,2), m(3,3)); }

inline JPH::EMotionType ToJoltMotionType(gameplay::RigidBody::Type type) {
    switch (type) {
        case gameplay::RigidBody::Type::Static: return JPH::EMotionType::Static;
        case gameplay::RigidBody::Type::Kinematic: return JPH::EMotionType::Kinematic;
        case gameplay::RigidBody::Type::Dynamic: return JPH::EMotionType::Dynamic;
    }
    return JPH::EMotionType::Static;
}

inline JPH::ObjectLayer ToJoltLayer(PhysicsLayer layer) {
    return static_cast<JPH::ObjectLayer>(static_cast<uint16_t>(layer));
}

} // namespace cod3::physics