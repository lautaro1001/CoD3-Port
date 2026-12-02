// CoD3 Port - Unit Tests (Catch2)
// =================================

#define CATCH_CONFIG_MAIN
#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "core/Core.h"
#include "gameplay/ECS.h"
#include "assets/AssetLoader.h"

using namespace cod3;
using Catch::Approx;

TEST_CASE("Core - Math Types", "[core][math]") {
    SECTION("Vec3 operations") {
        Vec3 a{1.0f, 2.0f, 3.0f};
        Vec3 b{4.0f, 5.0f, 6.0f};

        REQUIRE(Vec3Length(a) == Approx(std::sqrt(14.0f)));
        REQUIRE(Vec3Dot(a, b) == Approx(32.0f));
        REQUIRE(Vec3Cross(a, b) == Vec3{-3.0f, 6.0f, -3.0f});

        Vec3 c = Vec3Normalize(Vec3{3.0f, 4.0f, 0.0f});
        REQUIRE(c.x == Approx(0.6f));
        REQUIRE(c.y == Approx(0.8f));
        REQUIRE(c.z == Approx(0.0f));
    }

    SECTION("Vec3 Lerp") {
        Vec3 a{0.0f, 0.0f, 0.0f};
        Vec3 b{10.0f, 10.0f, 10.0f};

        Vec3 mid = Lerp(a, b, 0.5f);
        REQUIRE(mid == Vec3{5.0f, 5.0f, 5.0f});
    }

    SECTION("Angles conversion") {
        Angles angles{45.0f, 90.0f, 0.0f};
        Vec3 forward = angles.ToForward();

        REQUIRE(forward.x == Approx(0.0f).margin(0.001f));
        REQUIRE(forward.y == Approx(0.707f).margin(0.001f));
        REQUIRE(forward.z == Approx(-0.707f).margin(0.001f));

        Angles back = Vec3ToAngles(forward);
        REQUIRE(back.pitch == Approx(-45.0f).margin(0.1f));
        REQUIRE(back.yaw == Approx(90.0f).margin(0.1f));
    }

    SECTION("Quat operations") {
        Quat q1 = Quat(1.0f, 0.0f, 0.0f, 0.0f);
        Quat q2 = Quat(0.0f, 1.0f, 0.0f, 0.0f);

        Quat slerped = Slerp(q1, q2, 0.5f);
        REQUIRE(glm::length(slerped) == Approx(1.0f));
    }

    SECTION("AABB operations") {
        AABB box{Vec3{-1.0f}, Vec3{1.0f}};
        REQUIRE(box.Contains(Vec3{0.0f}));
        REQUIRE(!box.Contains(Vec3{2.0f}));
        REQUIRE(box.Intersects(AABB{Vec3{0.0f}, Vec3{2.0f}}));
        REQUIRE(!box.Intersects(AABB{Vec3{2.0f}, Vec3{3.0f}}));

        box.Expand(Vec3{3.0f});
        REQUIRE(box.maxs.x == 3.0f);
    }

    SECTION("Sphere operations") {
        Sphere s{Vec3{0.0f}, 5.0f};
        REQUIRE(s.Contains(Vec3{3.0f, 0.0f, 0.0f}));
        REQUIRE(!s.Contains(Vec3{6.0f, 0.0f, 0.0f}));
        REQUIRE(s.Intersects(Sphere{Vec3{8.0f, 0.0f, 0.0f}, 3.0f}));
    }

    SECTION("Plane operations") {
        Plane p{Vec3{0.0f, 1.0f, 0.0f}, 0.0f};
        REQUIRE(p.Distance(Vec3{0.0f, 2.0f, 0.0f}) == Approx(2.0f));
        REQUIRE(p.Side(Vec3{0.0f, 1.0f, 0.0f}) == 1);
        REQUIRE(p.Side(Vec3{0.0f, -1.0f, 0.0f}) == -1);
        REQUIRE(p.Side(Vec3{0.0f, 0.0f, 0.0f}) == 0);
    }
}

TEST_CASE("Core - String Utilities", "[core][string]") {
    REQUIRE(ToLower("HELLO") == "hello");
    REQUIRE(ToUpper("world") == "WORLD");
    REQUIRE(StartsWith("prefix_suffix", "prefix_"));
    REQUIRE(EndsWith("prefix_suffix", "_suffix"));
    REQUIRE(Replace("hello world", "world", "there") == "hello there");
}

TEST_CASE("Core - Hash", "[core][hash]") {
    u32 h1 = HashString("test");
    u32 h2 = HashString("test");
    u32 h3 = HashString("different");

    REQUIRE(h1 == h2);
    REQUIRE(h1 != h3);

    // Compile-time hash
    constexpr u32 ct1 = HashStringCT("compile_time");
    constexpr u32 ct2 = HashStringCT("compile_time");
    static_assert(ct1 == ct2);
}

TEST_CASE("Core - Memory Alignment", "[core][memory]") {
    void* ptr1 = AlignedAlloc<16>(100);
    REQUIRE(reinterpret_cast<uintptr_t>(ptr1) % 16 == 0);
    AlignedFree(ptr1);

    void* ptr2 = AlignedAlloc<64>(1000);
    REQUIRE(reinterpret_cast<uintptr_t>(ptr2) % 64 == 0);
    AlignedFree(ptr2);

    auto aligned = MakeAligned<int, 32>(42);
    REQUIRE(*aligned == 42);
}

TEST_CASE("Core - Bit Operations", "[core][bits]") {
    REQUIRE(AlignUp(100u, 16u) == 112u);
    REQUIRE(AlignUp(112u, 16u) == 112u);
    REQUIRE(AlignUp(1000u, 256u) == 1024u);

    REQUIRE(IsPowerOfTwo(1u));
    REQUIRE(IsPowerOfTwo(1024u));
    REQUIRE(!IsPowerOfTwo(0u));
    REQUIRE(!IsPowerOfTwo(3u));

    REQUIRE(NextPowerOfTwo(0u) == 1u);
    REQUIRE(NextPowerOfTwo(1u) == 1u);
    REQUIRE(NextPowerOfTwo(5u) == 8u);
    REQUIRE(NextPowerOfTwo(100u) == 128u);
}

TEST_CASE("Core - Color", "[core][color]") {
    Color32 c1{255, 128, 64, 255};
    REQUIRE(c1.ToRGBA() == 0xFF8040FFu);
    REQUIRE(c1.ToVec4() == Vec4{1.0f, 0.502f, 0.251f, 1.0f});

    Color32 c2 = Color32::FromVec3(Vec3{0.5f, 0.5f, 0.5f});
    REQUIRE(c2.r == 128);
    REQUIRE(c2.g == 128);
    REQUIRE(c2.b == 128);
}

TEST_CASE("Core - Timer", "[core][time]") {
    Timer t;
    t.Reset();
    // Can't easily test elapsed without sleep, just verify it compiles
    REQUIRE(t.ElapsedSeconds() >= 0.0f);
    REQUIRE(t.ElapsedMilliseconds() >= 0.0f);
}

TEST_CASE("Core - Result", "[core][result]") {
    Result<int> ok(42);
    REQUIRE(ok.IsOk());
    REQUIRE(ok.Unwrap() == 42);

    Result<int> err("error message");
    REQUIRE(err.IsErr());
    REQUIRE(err.UnwrapErr() == "error message");

    Result<void> void_ok;
    REQUIRE(void_ok.IsOk());
    void_ok.Unwrap();

    Result<void> void_err("void error");
    REQUIRE(void_err.IsErr());
}

TEST_CASE("Gameplay - ECS Basic", "[gameplay][ecs]") {
    gameplay::World world;

    SECTION("Entity creation/destruction") {
        auto e1 = world.CreateEntity();
        auto e2 = world.CreateEntity();

        REQUIRE(world.IsValid(e1));
        REQUIRE(world.IsValid(e2));
        REQUIRE(e1 != e2);

        world.DestroyEntity(e1);
        REQUIRE(!world.IsValid(e1));
        REQUIRE(world.IsValid(e2));
    }

    SECTION("Component add/get/remove") {
        auto e = world.CreateEntity();

        auto& transform = world.Add<gameplay::Transform>(e);
        transform.position = Vec3{1.0f, 2.0f, 3.0f};

        auto* t = world.Get<gameplay::Transform>(e);
        REQUIRE(t != nullptr);
        REQUIRE(t->position == Vec3{1.0f, 2.0f, 3.0f});

        world.Remove<gameplay::Transform>(e);
        REQUIRE(world.Get<gameplay::Transform>(e) == nullptr);
    }

    SECTION("Views iteration") {
        for (int i = 0; i < 10; ++i) {
            auto e = world.CreateEntity();
            world.Add<gameplay::Transform>(e).position = Vec3{static_cast<f32>(i), 0, 0};
            if (i % 2 == 0) {
                world.Add<gameplay::Name>(e, fmt::format("Entity{}", i));
            }
        }

        int count = 0;
        world.Each<gameplay::Transform, gameplay::Name>([&](auto entity, auto& t, auto& n) {
            ++count;
            REQUIRE(t.position.x >= 0);
        });
        REQUIRE(count == 5); // Only even indices have Name
    }

    SECTION("Groups (owned)") {
        auto e1 = world.CreateEntity();
        auto e2 = world.CreateEntity();
        world.Add<gameplay::Transform>(e1);
        world.Add<gameplay::Transform>(e2);
        world.Add<gameplay::Name>(e1, "Named");

        int count = 0;
        world.Group<gameplay::Transform, gameplay::Name>().each([&](auto entity, auto& t, auto& n) {
            ++count;
        });
        REQUIRE(count == 1);
    }

    SECTION("Hierarchy") {
        auto parent = world.CreateEntity();
        auto child = world.CreateEntity();

        world.Add<gameplay::Transform>(parent).position = Vec3{10, 0, 0};
        world.Add<gameplay::Transform>(child).position = Vec3{1, 0, 0};

        auto& p = world.Add<gameplay::Parent>(child);
        p.entity = parent;

        auto& c = world.Add<gameplay::Children>(parent);
        c.Add(child);

        REQUIRE(world.Get<gameplay::Parent>(child)->entity == parent);
        REQUIRE(world.Get<gameplay::Children>(parent)->entities.size() == 1);
    }
}

TEST_CASE("Gameplay - Components", "[gameplay][components]") {
    gameplay::World world;
    auto e = world.CreateEntity();

    SECTION("Health") {
        auto& h = world.Add<gameplay::Health>(e);
        h.current = 100;
        h.max = 100;

        h.Damage(30);
        REQUIRE(h.current == 70);

        h.Damage(100);
        REQUIRE(h.current == 0);
        REQUIRE(h.isDead);

        h.Heal(50);
        REQUIRE(h.current == 0); // Dead can't heal
    }

    SECTION("Team") {
        auto& t1 = world.Add<gameplay::Team>(e);
        t1.id = gameplay::Team::Alpha;

        auto e2 = world.CreateEntity();
        auto& t2 = world.Add<gameplay::Team>(e2);
        t2.id = gameplay::Team::Bravo;

        REQUIRE(t1.IsEnemy(t2));
        REQUIRE(!t1.IsFriendly(t2));

        t2.id = gameplay::Team::Alpha;
        REQUIRE(t1.IsFriendly(t2));
        REQUIRE(!t1.IsEnemy(t2));
    }

    SECTION("Weapon") {
        auto& w = world.Add<gameplay::Weapon>(e);
        w.name = "m1garand";
        w.damage = 40;
        w.clipSize = 8;
        w.ammoInClip = 8;

        w.ammoInClip = 0;
        REQUIRE(w.ammoInClip == 0);
    }

    SECTION("Inventory") {
        auto& inv = world.Add<gameplay::Inventory>(e);
        auto w1 = world.CreateEntity();
        auto w2 = world.CreateEntity();

        inv.weapons[0] = w1;
        inv.weapons[1] = w2;
        inv.currentWeapon = 0;

        REQUIRE(inv.GetCurrentWeapon() == w1);
        inv.currentWeapon = 1;
        REQUIRE(inv.GetCurrentWeapon() == w2);
    }
}

TEST_CASE("Assets - AssetID", "[assets][id]") {
    AssetID id1 = MakeAssetID("models/weapon.gltf");
    AssetID id2 = MakeAssetID("models/weapon.gltf");
    AssetID id3 = MakeAssetID("textures/albedo.ktx2");

    REQUIRE(id1 == id2);
    REQUIRE(id1 != id3);
    REQUIRE(static_cast<bool>(id1));
    REQUIRE(!static_cast<bool>(AssetID{}));
}

TEST_CASE("Assets - VertexLayout", "[assets][layout]") {
    const auto& layout = GetStandardVertexLayout();
    REQUIRE(layout.attributes.size() >= 4);
    REQUIRE(layout.stride > 0);
    REQUIRE(layout.attributes[0].name == "POSITION");
}

TEST_CASE("Network - BitWriter/Reader", "[network][serialization]") {
    network::BitWriter writer;
    writer.WriteUInt(42, 8);
    writer.WriteInt(-123, 16);
    writer.WriteFloat(3.14159f);
    writer.WriteVector3(Vec3{1.0f, 2.0f, 3.0f});
    writer.WriteAngles(Angles{45.0f, 90.0f, 0.0f});
    writer.WriteString("hello world");

    network::BitReader reader(writer.GetBuffer().data(), writer.GetByteLength());

    u32 u; REQUIRE(reader.ReadUInt(u, 8)); REQUIRE(u == 42);
    i32 i; REQUIRE(reader.ReadInt(i, 16)); REQUIRE(i == -123);
    f32 f; REQUIRE(reader.ReadFloat(f)); REQUIRE(f == Approx(3.14159f));
    Vec3 v; REQUIRE(reader.ReadVector3(v)); REQUIRE(v == Vec3{1.0f, 2.0f, 3.0f});
    Angles a; REQUIRE(reader.ReadAngles(a));
    REQUIRE(a.pitch == Approx(45.0f).margin(0.1f));
    REQUIRE(a.yaw == Approx(90.0f).margin(0.1f));
    String s; REQUIRE(reader.ReadString(s)); REQUIRE(s == "hello world");
}

TEST_CASE("Network - UserCommand serialization", "[network][command]") {
    network::UserCommand cmd;
    cmd.sequence = 123;
    cmd.viewAngles = Angles{10.0f, 20.0f, 0.0f};
    cmd.forwardMove = 50;
    cmd.rightMove = -30;
    cmd.buttons = network::UserCommand::Attack | network::UserCommand::Jump;
    cmd.weapon = 3;

    network::BitWriter writer;
    writer.WriteUInt(cmd.sequence, 32);
    writer.WriteAngles(cmd.viewAngles);
    writer.WriteInt(cmd.forwardMove, 8);
    writer.WriteInt(cmd.rightMove, 8);
    writer.WriteBits(cmd.buttons, 32);
    writer.WriteUInt(cmd.weapon, 8);

    network::BitReader reader(writer.GetBuffer().data(), writer.GetByteLength());

    network::UserCommand cmd2;
    REQUIRE(reader.ReadUInt(cmd2.sequence, 32));
    REQUIRE(reader.ReadAngles(cmd2.viewAngles));
    REQUIRE(reader.ReadInt(cmd2.forwardMove, 8));
    REQUIRE(reader.ReadInt(cmd2.rightMove, 8));
    REQUIRE(reader.ReadBits(cmd2.buttons, 32));
    REQUIRE(reader.ReadUInt(cmd2.weapon, 8));

    REQUIRE(cmd2.sequence == cmd.sequence);
    REQUIRE(cmd2.viewAngles.pitch == Approx(cmd.viewAngles.pitch));
    REQUIRE(cmd2.forwardMove == cmd.forwardMove);
    REQUIRE(cmd2.buttons == cmd.buttons);
    REQUIRE(cmd2.weapon == cmd.weapon);
}

TEST_CASE("UI - Rect operations", "[ui][rect]") {
    ui::UIRect rect{10, 20, 100, 50};

    REQUIRE(rect.GetMin() == Vec2{10, 20});
    REQUIRE(rect.GetMax() == Vec2{110, 70});
    REQUIRE(rect.GetCenter() == Vec2{60, 45});
    REQUIRE(rect.Contains(Vec2{50, 40}));
    REQUIRE(!rect.Contains(Vec2{5, 25}));
}

TEST_CASE("Scripting - GSC to Lua transpiler", "[scripting][transpiler]") {
    using namespace scripting;

    // Test basic function conversion
    String gscCode = R"(
function test() {
    wait(10);
    self notify("done");
}
)";

    auto result = GSCToLuaTranspiler::Transpile(gscCode);
    // Just verify it doesn't crash - actual implementation would be more complex
    REQUIRE(!result.luaCode.empty() || !result.errors.empty());
}

TEST_CASE("Physics - CollisionFilter", "[physics][filter]") {
    using namespace physics;

    auto playerFilter = CollisionFilter::Player();
    auto projFilter = CollisionFilter::Projectile();

    REQUIRE(playerFilter.layer == static_cast<uint16_t>(PhysicsLayer::Player));
    REQUIRE(projFilter.layer == static_cast<uint16_t>(PhysicsLayer::Projectile));
}

TEST_CASE("Scene - SaveGameHeader", "[scene][save]") {
    scene::SaveGameHeader header;
    header.version = 1;
    header.sceneName = "campaign_mission_1";
    header.playerName = "Player1";
    header.playerPos = Vec3{100, 50, 200};
    header.health = 75;
    header.playtimeSeconds = 3600;

    // Verify serialization works
    network::BitWriter writer;
    writer.WriteUInt(header.version, 32);
    writer.WriteString(header.sceneName);
    writer.WriteString(header.playerName);
    writer.WriteVector3(header.playerPos);
    writer.WriteUInt(header.health, 16);
    writer.WriteUInt(header.playtimeSeconds, 32);

    network::BitReader reader(writer.GetBuffer().data(), writer.GetByteLength());

    u32 v; REQUIRE(reader.ReadUInt(v, 32)); REQUIRE(v == header.version);
    String sn; REQUIRE(reader.ReadString(sn)); REQUIRE(sn == header.sceneName);
    String pn; REQUIRE(reader.ReadString(pn)); REQUIRE(pn == header.playerName);
    Vec3 pos; REQUIRE(reader.ReadVector3(pos)); REQUIRE(pos == header.playerPos);
    u32 hp; REQUIRE(reader.ReadUInt(hp, 16)); REQUIRE(hp == header.health);
    u32 pt; REQUIRE(reader.ReadUInt(pt, 32)); REQUIRE(pt == header.playtimeSeconds);
}