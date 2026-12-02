// CoD3 Port - Gameplay Systems Implementation
// ============================================

#include "ECS.h"
#include "Physics.h"
#include "Core.h"
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <algorithm>
#include <cmath>

namespace cod3::gameplay {

// -----------------------------------------------------------------------------
// CHARACTER MOVEMENT SYSTEM
// -----------------------------------------------------------------------------
void CharacterMovementSystem(SystemContext& ctx) {
    const f32 dt = ctx.dt;
    const f32 time = ctx.time;

    ctx.world.Each<Transform, CharacterController, RigidBody>([&](Entity entity,
                                                                  Transform& transform,
                                                                  CharacterController& controller,
                                                                  RigidBody& rigidBody) {
        // Solo para entidades con PlayerInput (jugador local)
        auto* input = ctx.world.Get<PlayerInput>(entity);
        if (!input) return;

        // Obtener character controller de Jolt
        auto* physicsSystem = physics::PhysicsSystem::Instance().GetJoltSystem();
        auto* bodyInterface = &physicsSystem->GetBodyInterface();
        JPH::BodyID bodyID = rigidBody.bodyID; // Asumimos que se almacena en RigidBody

        if (!bodyInterface->IsValid(bodyID)) return;

        // Estado actual
        Vec3 velocity = FromJolt(bodyInterface->GetLinearVelocity(bodyID));
        bool onGround = controller.isGrounded;

        // Input de movimiento
        Vec2 moveInput = input->moveInput;
        Vec3 moveDir = Vec3(moveInput.x, 0, moveInput.y);
        f32 moveSpeed = controller.walkSpeed;

        if (input->sprint && onGround) moveSpeed = controller.sprintSpeed;
        else if (input->crouch) moveSpeed = controller.crouchSpeed;
        else if (input->prone) moveSpeed = controller.proneSpeed;

        // Rotar dirección según cámara
        Angles viewAngles = input->lookInput; // Asumimos que viene del input
        Mat3 viewRot = viewAngles.ToMat3();
        Vec3 worldMoveDir = viewRot * moveDir;
        worldMoveDir.y = 0;
        worldMoveDir = Vec3Normalize(worldMoveDir);

        // Velocidad objetivo
        Vec3 targetVelocity = worldMoveDir * moveSpeed;

        // Aplicar aceleración
        Vec3 currentVelocity = Vec3(velocity.x, 0, velocity.z);
        Vec3 velocityChange = (targetVelocity - currentVelocity) * controller.acceleration * dt;
        velocityChange = Vec3Clamp(velocityChange, -moveSpeed * dt, moveSpeed * dt);

        Vec3 newVelocity = Vec3(velocity.x + velocityChange.x, velocity.y, velocity.z + velocityChange.z);

        // Salto
        if (input->jump) {
            controller.jumpBufferTime = 0.1f; // Buffer de 100ms
        }
        controller.jumpBufferTime -= dt;

        if (controller.jumpBufferTime > 0 && onGround) {
            newVelocity.y = controller.jumpVelocity;
            controller.jumpBufferTime = 0;
            controller.coyoteTime = 0;
            onGround = false;
        } else if (!onGround) {
            controller.coyoteTime += dt;
        }

        // Gravedad
        if (!onGround) {
            newVelocity.y += controller.gravity * dt;
        }

        // Coyote time (permitir salto justo después de caer)
        if (!onGround && controller.coyoteTime > 0.1f) {
            controller.coyoteTime = 0.1f;
        }

        // Aplicar velocidad
        bodyInterface->SetLinearVelocity(bodyID, ToJolt(newVelocity));

        // Actualizar transform para render
        Vec3 pos = FromJolt(bodyInterface->GetPosition(bodyID));
        transform.position = pos;

        // Actualizar estado
        controller.velocity = newVelocity;
        controller.isGrounded = onGround;
    });
}

// -----------------------------------------------------------------------------
// ANIMATION SYSTEM
// -----------------------------------------------------------------------------
void AnimationSystem(SystemContext& ctx) {
    const f32 dt = ctx.dt;

    ctx.world.Each<Animator, SkinnedMesh>([&](Entity entity,
                                               Animator& animator,
                                               SkinnedMesh& skinnedMesh) {
        for (auto& layer : animator.layers) {
            if (!animator.stateNameToIndex.contains(layer.currentState)) continue;

            layer.currentTime += dt * layer.playbackSpeed;

            // Handle transitions
            if (layer.transitionTime > 0) {
                layer.transitionTime -= dt;
                if (layer.transitionTime <= 0) {
                    layer.currentState = layer.nextState;
                    layer.currentTime = 0;
                    layer.transitionTime = 0;
                }
            }

            // Loop handling
            // TODO: Get animation duration from asset
            // if (layer.currentTime > animDuration) {
            //     if (layer.loop) layer.currentTime = fmod(layer.currentTime, animDuration);
            //     else layer.currentTime = animDuration;
            // }
        }

        // Update bone matrices (GPU skinning)
        // This would sample animation tracks and compute bone matrices
        // For now, just update the buffer
        if (!skinnedMesh.boneMatrices.empty()) {
            // skinnedMesh.jointBuffer->UpdateData(skinnedMesh.boneMatrices.data(),
            //                                     skinnedMesh.boneMatrices.size() * sizeof(Mat4));
        }
    });
}

// -----------------------------------------------------------------------------
// PHYSICS SYSTEM (Jolt integration)
// -----------------------------------------------------------------------------
void PhysicsSystem(SystemContext& ctx) {
    const f32 dt = ctx.dt;

    auto& physics = physics::PhysicsSystem::Instance();
    physics.Step(dt);

    // Sync Jolt -> ECS transforms
    physics::ecs::SyncJoltToTransform(ctx.world, physics.GetBodyInterface());
}

// -----------------------------------------------------------------------------
// AI SYSTEM
// -----------------------------------------------------------------------------
void AISystem(SystemContext& ctx) {
    const f32 dt = ctx.dt;

    ctx.world.Each<AIComponent, Transform>([&](Entity entity,
                                                AIComponent& ai,
                                                Transform& transform) {
        // Simple state machine
        switch (ai.state) {
            case AIComponent::State::Idle: {
                // Check for targets
                // For now, just patrol
                if (ai.target == INVALID_ENTITY) {
                    // Wander
                    ai.state = AIComponent::State::Patrol;
                }
                break;
            }
            case AIComponent::State::Patrol: {
                // Move to patrol point
                if (ai.target == INVALID_ENTITY) {
                    // Pick random point near home
                    Vec3 patrolPos = ai.homePosition +
                        Vec3(RandomFloat(-ai.patrolRadius, ai.patrolRadius),
                             0,
                             RandomFloat(-ai.patrolRadius, ai.patrolRadius));
                    ai.target = CreatePatrolTarget(patrolPos); // Helper
                }
                break;
            }
            case AIComponent::State::Chase: {
                if (ai.target != INVALID_ENTITY) {
                    auto* targetTransform = ctx.world.Get<Transform>(ai.target);
                    if (targetTransform) {
                        Vec3 toTarget = targetTransform->position - transform.position;
                        f32 dist = Vec3Length(toTarget);

                        if (dist < ai.attackRange) {
                            ai.state = AIComponent::State::Attack;
                        } else {
                            // Move towards target
                            Vec3 dir = Vec3Normalize(toTarget);
                            // Apply movement via CharacterController or NavAgent
                        }
                    }
                }
                break;
            }
            case AIComponent::State::Attack: {
                // Attack logic
                break;
            }
            case AIComponent::State::Flee: {
                // Flee from threat
                break;
            }
            case AIComponent::State::Dead: {
                break;
            }
        }

        // Update detection
        // Check for players in detection range
        ctx.world.Each<PlayerState, Transform>([&](Entity playerEntity,
                                                    PlayerState& playerState,
                                                    Transform& playerTransform) {
            Vec3 toPlayer = playerTransform.position - transform.position;
            f32 dist = Vec3Length(toPlayer);

            if (dist < ai.detectionRange) {
                // Check line of sight
                // Raycast to player
                bool hasLOS = true; // physics::Raycast(...)

                if (hasLOS) {
                    ai.lastSeenTargetPos = playerTransform.position;
                    ai.lastSeenTargetTime = ctx.time;
                    ai.target = playerEntity;

                    if (ai.state == AIComponent::State::Idle ||
                        ai.state == AIComponent::State::Patrol) {
                        ai.state = AIComponent::State::Chase;
                    }
                }
            }
        });
    });
}

// -----------------------------------------------------------------------------
// WEAPON SYSTEM
// -----------------------------------------------------------------------------
void WeaponSystem(SystemContext& ctx) {
    const f32 dt = ctx.dt;

    ctx.world.Each<Weapon, Inventory>([&](Entity entity,
                                          Weapon& weapon,
                                          Inventory& inventory) {
        // Update weapon timers
        if (weapon.nextFireTime > 0) weapon.nextFireTime -= dt;
        if (weapon.reloadEndTime > 0) {
            weapon.reloadEndTime -= dt;
            if (weapon.reloadEndTime <= 0) {
                weapon.isReloading = false;
                weapon.ammoInClip = weapon.clipSize;
            }
        }

        // Handle input (only for player)
        auto* input = ctx.world.Get<PlayerInput>(entity);
        if (!input) return;

        // Fire
        if (input->attack && weapon.nextFireTime <= 0 && !weapon.isReloading) {
            if (weapon.ammoInClip > 0) {
                // Fire!
                weapon.ammoInClip--;
                weapon.nextFireTime = 60.0f / weapon.fireRate;

                // Apply recoil
                // Spawn projectile / raycast
                // Play sound/effects
            } else {
                // Dry fire
                weapon.nextFireTime = 0.2f;
            }
        }

        // Alt fire
        if (input->altAttack) {
            // Aim down sights, grenade, etc.
        }

        // Reload
        if (input->reload && !weapon.isReloading && weapon.ammoInClip < weapon.clipSize) {
            weapon.isReloading = true;
            weapon.reloadEndTime = weapon.reloadTime;
        }

        // Weapon switch
        if (input->weaponSlot != inventory.currentWeapon) {
            // Switch weapon
            inventory.previousWeapon = inventory.currentWeapon;
            inventory.currentWeapon = input->weaponSlot;
        }
    });
}

// -----------------------------------------------------------------------------
// HEALTH SYSTEM
// -----------------------------------------------------------------------------
void HealthSystem(SystemContext& ctx) {
    const f32 dt = ctx.dt;

    ctx.world.Each<Health>([&](Entity entity, Health& health) {
        if (health.isDead) return;

        // Regeneration
        if (health.regenRate > 0 && health.current < health.max) {
            if (ctx.time - health.lastDamageTime > health.regenDelay) {
                health.current = std::min(health.max, health.current + health.regenRate * dt);
            }
        }

        // Death check
        if (health.current <= 0) {
            health.isDead = true;
            health.current = 0;

            // Trigger death event
            // ctx.world.Get<AIComponent>(entity)->state = AIComponent::State::Dead;
        }
    });
}

// -----------------------------------------------------------------------------
// NETWORK SYSTEM
// -----------------------------------------------------------------------------
void NetworkSystem(SystemContext& ctx) {
    // Server side
    if (ctx.server) {
        ctx.server->Update(dt);
    }

    // Client side
    if (ctx.client) {
        ctx.client->Update(dt);
    }
}

// -----------------------------------------------------------------------------
// AUDIO SYSTEM
// -----------------------------------------------------------------------------
void AudioSystem(SystemContext& ctx) {
    // Update audio listener from player camera
    ctx.world.Each<Transform, PlayerState>([&](Entity entity,
                                                Transform& transform,
                                                PlayerState& playerState) {
        // Update audio listener
        // audio::AudioEngine::Instance().Update(dt, listener);
    });

    // Update 3D audio sources
    ctx.world.Each<AudioSource, Transform>([&](Entity entity,
                                                AudioSource& source,
                                                Transform& transform) {
        if (source.spatial && source.isPlaying) {
            // audio::AudioEngine::Instance().SetPosition(source.voice, transform.position);
        }
    });
}

// -----------------------------------------------------------------------------
// RENDER SUBMIT SYSTEM
// -----------------------------------------------------------------------------
void RenderSubmitSystem(SystemContext& ctx) {
    // Build render scene from ECS
    render::RenderScene renderScene;

    // Opaque meshes
    ctx.world.Each<Transform, MeshReference, MaterialOverride>([&](Entity entity,
                                                                   Transform& transform,
                                                                   MeshReference& meshRef,
                                                                   MaterialOverride& matOverride) {
        render::RenderScene::DrawCall draw;
        draw.mesh = meshRef.mesh;
        draw.submeshIndex = meshRef.submeshIndex;
        draw.material = matOverride.material;
        draw.modelMatrix = transform.ToMatrix();
        draw.castShadow = meshRef.castShadow;
        draw.renderLayer = 0;

        // Add to appropriate list based on material transparency
        // For now, all opaque
        renderScene.opaqueDraws.push_back(draw);
    });

    // Skinned meshes
    ctx.world.Each<Transform, SkinnedMesh, MaterialOverride>([&](Entity entity,
                                                                 Transform& transform,
                                                                 SkinnedMesh& skinnedMesh,
                                                                 MaterialOverride& matOverride) {
        render::RenderScene::DrawCall draw;
        draw.mesh = skinnedMesh.mesh;
        draw.material = matOverride.material;
        draw.modelMatrix = transform.ToMatrix();
        draw.castShadow = true;
        renderScene.opaqueDraws.push_back(draw);
    });

    // Submit to renderer
    // renderer::ForwardRenderer::Instance().SubmitScene(renderScene);
}

// -----------------------------------------------------------------------------
// HELPER FUNCTIONS
// -----------------------------------------------------------------------------
Entity CreatePatrolTarget(const Vec3& pos) {
    // Create a simple entity for patrol target
    // This would be a dummy entity with just Transform
    return INVALID_ENTITY;
}

f32 RandomFloat(f32 min, f32 max) {
    static std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<f32> dist(min, max);
    return dist(rng);
}

Vec3 Vec3Clamp(const Vec3& v, f32 min, f32 max) {
    return Vec3(std::clamp(v.x, min, max),
                std::clamp(v.y, min, max),
                std::clamp(v.z, min, max));
}

} // namespace cod3::gameplay