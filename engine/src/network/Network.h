#pragma once
// CoD3 Port - Networking System (ENet + Prediction/Reconciliation)
// ================================================================
// Cliente-servidor autoritario con predicción cliente y lag compensation

#include "Core.h"
#include <enet/enet.h>
#include <vector>
#include <deque>
#include <unordered_map>
#include <functional>
#include <mutex>

namespace cod3::network {

// -----------------------------------------------------------------------------
// CONFIGURATION
// -----------------------------------------------------------------------------
struct NetworkConfig {
    // Connection
    u16 serverPort = 28960;           // Puerto CoD clásico
    u16 clientPort = 0;               // 0 = auto
    String serverAddress = "127.0.0.1";
    u32 maxClients = 64;
    u32 channelCount = 4;             // 0=reliable, 1=unreliable, 2=commands, 3=voice

    // Tickrate
    u32 serverTickRate = 30;          // Hz
    u32 clientSendRate = 30;          // Hz
    u32 snapshotRate = 20;            // Hz

    // Buffers
    u32 maxPacketSize = 1400;         // MTU-safe
    u32 commandBufferSize = 128;      // Comandos sin ack
    u32 snapshotHistorySize = 64;     // Para interpolación/rewind

    // Timeouts
    u32 disconnectTimeout = 10000;    // ms
    u32 heartbeatInterval = 1000;     // ms

    // Prediction/Reconciliation
    f32 positionErrorThreshold = 0.1f;
    f32 velocityErrorThreshold = 1.0f;
    u32 interpolationDelay = 100;     // ms
    bool enableLagCompensation = true;

    // Bandwidth
    u32 maxBandwidthIn = 256 * 1024;  // bytes/s
    u32 maxBandwidthOut = 256 * 1024;
};

// -----------------------------------------------------------------------------
// PACKET TYPES
// -----------------------------------------------------------------------------
enum class PacketType : u8 {
    // Connection
    Connect = 1,
    ConnectAccept = 2,
    ConnectReject = 3,
    Disconnect = 4,
    Heartbeat = 5,

    // Gameplay
    ClientCommand = 10,       // Input del cliente
    ServerSnapshot = 11,      // Estado del mundo
    ClientAck = 12,           // ACK de snapshots
    ServerCorrection = 13,    // Reconciliación

    // Reliable
    ReliableCommand = 20,     // Chat, votes, admin
    ReliableAck = 21,

    // Fragmented
    FragmentStart = 30,
    FragmentData = 31,
    FragmentEnd = 32,
};

// -----------------------------------------------------------------------------
// USER COMMAND (input del cliente)
// -----------------------------------------------------------------------------
struct UserCommand {
    u32 sequence = 0;                   // Sequence number
    u32 serverTime = 0;                 // Timestamp estimado servidor

    // Movement
    Angles viewAngles{0, 0, 0};         // Pitch, yaw, roll
    i8 forwardMove = 0;                 // -127..127
    i8 rightMove = 0;
    i8 upMove = 0;

    // Buttons (bitmask)
    u32 buttons = 0;
    enum Button : u32 {
        Attack       = 1 << 0,
        AltAttack    = 1 << 1,
        Jump         = 1 << 2,
        Crouch       = 1 << 3,
        Prone        = 1 << 4,
        Use          = 1 << 5,
        Reload       = 1 << 6,
        Sprint       = 1 << 7,
        LeanLeft     = 1 << 8,
        LeanRight    = 1 << 9,
        Melee        = 1 << 10,
        Grenade      = 1 << 11,
        WeaponNext   = 1 << 12,
        WeaponPrev   = 1 << 13,
        Weapon1      = 1 << 14,
        Weapon2      = 1 << 15,
        Weapon3      = 1 << 16,
        Weapon4      = 1 << 17,
        Weapon5      = 1 << 18,
        Weapon6      = 1 << 19,
        Scoreboard   = 1 << 20,
        Chat         = 1 << 21,
        Voice        = 1 << 22,
    };

    u32 weapon = 0;                     // Slot de arma
    u32 clientTime = 0;                 // Timestamp cliente local
};

// -----------------------------------------------------------------------------
// ENTITY SNAPSHOT (estado de entidad para red)
// -----------------------------------------------------------------------------
struct EntitySnapshot {
    u32 entityId = 0;                   // Network ID único
    u16 entityType = 0;                 // Tipo para delta compression

    // Transform
    Vec3 origin{0, 0, 0};
    Angles angles{0, 0, 0};
    Vec3 velocity{0, 0, 0};

    // State
    u32 eFlags = 0;                     // Entity flags
    u16 animState = 0;                  // Animation state
    u8 stance = 0;                      // Stand/crouch/prone
    u8 health = 100;
    u8 team = 0;

    // Delta compression: solo campos que cambiaron
    u32 changedFields = 0;
    enum Field : u32 {
        Origin       = 1 << 0,
        Angles       = 1 << 1,
        Velocity     = 1 << 2,
        EFlags       = 1 << 3,
        AnimState    = 1 << 4,
        Stance       = 1 << 5,
        Health       = 1 << 6,
        Team         = 1 << 7,
    };
};

// -----------------------------------------------------------------------------
// SNAPSHOT (estado del mundo en un tick)
// -----------------------------------------------------------------------------
struct Snapshot {
    u32 sequence = 0;                   // Sequence number
    u32 serverTime = 0;                 // Timestamp servidor
    u32 clientSequence = 0;             // Último comando cliente procesado

    std::vector<EntitySnapshot> entities;
    std::vector<u32> deletedEntities;   // IDs de entidades eliminadas

    // Eventos discretos (sonidos, impacts, etc.)
    struct GameEvent {
        u8 type = 0;
        Vec3 position;
        u32 entityId = 0;
        u32 data = 0;
    };
    std::vector<GameEvent> events;
};

// -----------------------------------------------------------------------------
// BIT WRITER/READER (serialización eficiente)
// -----------------------------------------------------------------------------
class BitWriter {
public:
    BitWriter(u32 capacity = 2048) { buffer.reserve(capacity); }

    void WriteBits(u64 value, u32 numBits);
    void WriteBool(bool v) { WriteBits(v, 1); }
    void WriteUInt(u32 v, u32 bits) { WriteBits(v, bits); }
    void WriteInt(i32 v, u32 bits) { WriteBits(static_cast<u32>(v), bits); }
    void WriteFloat(f32 v) { WriteBits(*reinterpret_cast<u32*>(&v), 32); }
    void WriteVector3(const Vec3& v) { WriteFloat(v.x); WriteFloat(v.y); WriteFloat(v.z); }
    void WriteAngles(const Angles& a) { WriteAngle(a.pitch); WriteAngle(a.yaw); WriteAngle(a.roll); }

    void WriteAngle(f32 angle) {
        // Quantize -180..180 a 16 bits
        u16 q = static_cast<u16>((angle + 180.0f) * 65535.0f / 360.0f);
        WriteBits(q, 16);
    }

    void WriteNormalized(f32 v, f32 min, f32 max, u32 bits) {
        u32 q = static_cast<u32>((v - min) / (max - min) * ((1u << bits) - 1));
        WriteBits(q, bits);
    }

    void WriteBytes(const void* data, u32 size) {
        const u8* bytes = static_cast<const u8*>(data);
        for (u32 i = 0; i < size; ++i) WriteBits(bytes[i], 8);
    }

    void WriteString(StringView s) {
        u32 len = static_cast<u32>(s.size());
        WriteBits(len, 16);
        WriteBytes(s.data(), len);
    }

    [[nodiscard]] const std::vector<u8>& GetBuffer() const { return buffer; }
    [[nodiscard]] u32 GetBitLength() const { return bitPos; }
    [[nodiscard]] u32 GetByteLength() const { return (bitPos + 7) / 8; }

private:
    std::vector<u8> buffer;
    u32 bitPos = 0;
};

class BitReader {
public:
    BitReader(const u8* data, u32 size) : buffer(data), size(size) {}

    bool ReadBits(u64& out, u32 numBits);
    bool ReadBool() { u64 v; return ReadBits(v, 1) && (out = v, true); }
    bool ReadUInt(u32& out, u32 bits) { return ReadBits(out, bits); }
    bool ReadInt(i32& out, u32 bits) { u64 v; if (!ReadBits(v, bits)) return false; out = static_cast<i32>(v); return true; }
    bool ReadFloat(f32& out) { u64 v; if (!ReadBits(v, 32)) return false; out = *reinterpret_cast<f32*>(&v); return true; }
    bool ReadVector3(Vec3& out) { return ReadFloat(out.x) && ReadFloat(out.y) && ReadFloat(out.z); }
    bool ReadAngles(Angles& out) { return ReadAngle(out.pitch) && ReadAngle(out.yaw) && ReadAngle(out.roll); }

    bool ReadAngle(f32& out) {
        u64 v; if (!ReadBits(v, 16)) return false;
        out = static_cast<f32>(v) * 360.0f / 65535.0f - 180.0f;
        return true;
    }

    bool ReadNormalized(f32& out, f32 min, f32 max, u32 bits) {
        u64 v; if (!ReadBits(v, bits)) return false;
        out = min + (static_cast<f32>(v) / ((1u << bits) - 1)) * (max - min);
        return true;
    }

    bool ReadBytes(void* data, u32 size) {
        u8* bytes = static_cast<u8*>(data);
        for (u32 i = 0; i < size; ++i) { u64 v; if (!ReadBits(v, 8)) return false; bytes[i] = static_cast<u8>(v); }
        return true;
    }

    bool ReadString(String& out) {
        u64 len; if (!ReadBits(len, 16)) return false;
        if (len > 1024) return false;
        out.resize(static_cast<size_t>(len));
        return ReadBytes(out.data(), static_cast<u32>(len));
    }

    [[nodiscard]] u32 GetBitsRead() const { return bitPos; }
    [[nodiscard]] u32 GetBytesRead() const { return (bitPos + 7) / 8; }
    [[nodiscard]] bool IsEOF() const { return bitPos >= size * 8; }

private:
    const u8* buffer;
    u32 size;
    u32 bitPos = 0;
};

// -----------------------------------------------------------------------------
// CLIENT STATE (por cliente en servidor)
// -----------------------------------------------------------------------------
struct ClientState {
    ENetPeer* peer = nullptr;
    u32 clientId = 0;
    bool connected = false;
    bool authenticated = false;

    // Sequencing
    u32 lastReceivedSequence = 0;
    u32 lastProcessedSequence = 0;
    u32 lastAckedSequence = 0;
    u32 ackBitfield = 0;

    // Commands
    struct UnackedCommand {
        UserCommand command;
        u32 sendTime = 0;
        bool acked = false;
    };
    std::deque<UnackedCommand> unackedCommands;

    // Snapshots
    std::deque<Snapshot> snapshotHistory;
    u32 lastSnapshotTime = 0;

    // Timing
    u32 rtt = 0;
    u32 jitter = 0;
    u32 lastHeartbeat = 0;
    f32 timeOffset = 0.0f;  // Diferencia tiempo servidor-cliente

    // Anti-cheat
    u32 commandRate = 0;
    u32 lastCommandRateCheck = 0;
    bool suspectedSpeedHack = false;

    // Entity interpolation
    struct EntityInterpState {
        EntitySnapshot from;
        EntitySnapshot to;
        bool valid = false;
    };
    std::unordered_map<u32, EntityInterpState> interpStates;
};

// -----------------------------------------------------------------------------
// SERVER
// -----------------------------------------------------------------------------
class Server {
public:
    Server() = default;
    ~Server() { Shutdown(); }

    bool Start(const NetworkConfig& config);
    void Shutdown();

    void Update(float dt);  // Llamar cada frame

    // Callbacks
    std::function<void(u32 clientId)> onClientConnect;
    std::function<void(u32 clientId, StringView reason)> onClientDisconnect;
    std::function<void(u32 clientId, const UserCommand&)> onClientCommand;
    std::function<void(u32 clientId, const BitReader&)> onReliableCommand;

    // Broadcast
    void BroadcastSnapshot(const Snapshot& snapshot);
    void SendToClient(u32 clientId, PacketType type, const BitWriter& writer, bool reliable = false);
    void KickClient(u32 clientId, StringView reason);

    // Entity management
    u32 CreateNetworkEntity(u16 type);
    void DestroyNetworkEntity(u32 entityId);
    void UpdateEntitySnapshot(u32 entityId, const EntitySnapshot& snapshot);

    [[nodiscard]] u32 GetClientCount() const;
    [[nodiscard]] const ClientState* GetClient(u32 clientId) const;
    [[nodiscard]] u32 GetTickRate() const { return config.serverTickRate; }
    [[nodiscard]] u32 GetCurrentTick() const { return currentTick; }

private:
    NetworkConfig config;
    ENetHost* host = nullptr;
    bool running = false;

    u32 currentTick = 0;
    f32 tickAccumulator = 0.0f;
    f32 tickInterval = 0.0f;

    std::unordered_map<u32, ClientState> clients;
    u32 nextClientId = 1;
    std::unordered_map<u32, EntitySnapshot> entityStates;
    u32 nextEntityId = 1;

    void ProcessEvents();
    void ProcessClientPackets();
    void RunSimulation();
    void SendSnapshots();
    void CheckTimeouts();
    void UpdateClientTiming(ClientState& client);
    void HandleClientCommand(ClientState& client, const UserCommand& cmd);
    void HandleClientAck(ClientState& client, u32 ack, u32 ackBitfield);
    void ReconcileClient(ClientState& client);
    void BuildSnapshot(ClientState& client, Snapshot& out);
};

// -----------------------------------------------------------------------------
// CLIENT
// -----------------------------------------------------------------------------
class Client {
public:
    Client() = default;
    ~Client() { Disconnect(); }

    bool Connect(const NetworkConfig& config);
    void Disconnect();
    void Update(float dt);

    // State
    enum class State { Disconnected, Connecting, Connected, Disconnecting } state = State::Disconnected;
    u32 clientId = 0;
    u32 serverSequence = 0;

    // Callbacks
    std::function<void()> onConnected;
    std::function<void(StringView reason)> onDisconnected;
    std::function<void(const Snapshot&)> onSnapshot;
    std::function<void(const BitReader&)> onReliableCommand;

    // Input
    void SendCommand(const UserCommand& cmd);

    // Reliable commands
    void SendReliableCommand(PacketType type, const BitWriter& writer);

    // Prediction
    struct PredictedState {
        Vec3 origin;
        Angles angles;
        Vec3 velocity;
        u32 commandSequence;
    };
    std::deque<PredictedState> predictedStates;

    // Interpolation
    std::deque<Snapshot> snapshotHistory;
    f32 renderTime = 0.0f;  // serverTime - interpolationDelay

    // Stats
    u32 ping = 0;
    f32 packetLoss = 0.0f;
    u32 commandsSent = 0;
    u32 snapshotsReceived = 0;

    [[nodiscard]] bool IsConnected() const { return state == State::Connected; }

private:
    NetworkConfig config;
    ENetHost* host = nullptr;
    ENetPeer* serverPeer = nullptr;

    u32 localSequence = 0;
    u32 lastSentSequence = 0;
    u32 lastAckedSequence = 0;
    f32 sendAccumulator = 0.0f;
    f32 sendInterval = 0.0f;

    struct UnackedCommand {
        UserCommand command;
        PredictedState predictedState;
        u32 sendTime = 0;
    };
    std::deque<UnackedCommand> unackedCommands;

    void ProcessEvents();
    void SendCommands();
    void ProcessSnapshots();
    void InterpolateEntities();
    void ApplyServerCorrection(const BitReader& reader);
    void UpdatePing();
};

// -----------------------------------------------------------------------------
// MASTER SERVER (lista de servidores)
// -----------------------------------------------------------------------------
struct ServerInfo {
    String name;
    String address;
    u16 port = 28960;
    String map;
    String gametype;
    u32 players = 0;
    u32 maxPlayers = 64;
    u32 ping = 0;
    u32 version = 0;
    bool passworded = false;
    bool dedicated = true;
};

class MasterClient {
public:
    bool RequestServerList(StringView masterAddress, u16 masterPort);
    void Update(float dt);

    std::function<void(const std::vector<ServerInfo>&)> onServerListReceived;
    std::function<void(StringView error)> onError;

    [[nodiscard]] const std::vector<ServerInfo>& GetServerList() const { return serverList; }

private:
    ENetHost* host = nullptr;
    ENetPeer* masterPeer = nullptr;
    std::vector<ServerInfo> serverList;
    bool waitingForList = false;
    f32 requestTime = 0.0f;
};

} // namespace cod3::network