# CoD3 Port - Arquitectura de Networking
=========================================

Documentación del sistema de red cliente-servidor con predicción y reconciliación,
basado en el modelo de Quake 3 / CoD pero modernizado.

---

## 1. Modelo de Arquitectura
=============================

### Cliente-Servidor Autoritario
```
┌─────────────────────────────────────────────────────────────────┐
│                        SERVIDOR (Authoritative)                 │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐             │
│  │ Game Logic  │  │ Physics     │  │ Net Send    │             │
│  │ (Simulation)│←→│ (Jolt)      │←→│ (Snapshot)  │             │
│  └─────────────┘  └─────────────┘  └─────────────┘             │
│         ▲                              │                         │
│         │ Input (UDP)                  │ Snapshot (UDP)         │
│         ▼                              ▼                         │
└─────────────────────────────────────────────────────────────────┘
                              │
                              ▼
┌─────────────────────────────────────────────────────────────────┐
│                        CLIENTE (Predictivo)                     │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐             │
│  │ Input       │→ │ Prediction  │→ │ Render      │             │
│  │ Sampling    │  │ (Local Sim) │  │ (Interpol.) │             │
│  └─────────────┘  └─────────────┘  └─────────────┘             │
│         ▲                              │                         │
│         │ Input (UDP)                  │ Snapshot (UDP)         │
└─────────────────────────────────────────────────────────────────┘
```

### Principios Clave
1. **Servidor autoritario**: Toda lógica de juego, física, damage, spawns
2. **Cliente predice**: Movimiento local inmediato (sin lag percibido)
3. **Reconciliación**: Servidor corrige cliente si diverge
4. **Interpolación**: Entidades remotas suavizadas entre snapshots
5. **Lag compensation**: Servidor rebobina para hitscan

---

## 2. Protocolo UDP
===================

### Estructura de Paquete
```cpp
struct PacketHeader {
    uint32  sequence;          // Sequence number (wrapping)
    uint32  ack;               // Último sequence recibido
    uint32  ackBitfield;       // 32 bits para ACKs anteriores
    uint16  commandCount;      // Número de comandos en paquete
    uint8   flags;             // Flags: reliable, fragment, etc.
};

struct UserCommand {
    uint32  sequence;          // Command sequence
    float3  viewAngles;        // Pitch, yaw, roll
    int8    forwardMove;       // -127 a 127
    int8    rightMove;
    int8    upMove;
    uint32  buttons;           // Bitmask: attack, jump, use, etc.
    uint32  weapon;            // Weapon index
    uint32  serverTime;        // Cliente timestamp
    // Datos adicionales: melee charge, lean, etc.
};
```

### Tipos de Paquetes
| Tipo | Dirección | Descripción |
|------|-----------|-------------|
| `CLIENT_COMMAND` | C→S | User commands (input) |
| `SERVER_SNAPSHOT` | S→C | Estado del mundo (entidades) |
| `CLIENT_ACK` | C→S | Acknowledgment de snapshots |
| `RELIABLE_CMD` | Bidireccional | Comandos confiables (chat, votes) |
| `FRAGMENT` | Bidireccional | Paquetes grandes fragmentados |
| `HEARTBEAT` | Bidireccional | Keep-alive, RTT measurement |

### Tasa de Envío (Tickrate)
| Modo | Server Tick | Client Send Rate | Snapshot Rate |
|------|-------------|------------------|---------------|
| LAN/Competitivo | 60 Hz | 60 Hz | 60 Hz |
| Online estándar | 30 Hz | 30 Hz | 20-30 Hz |
| Alto ping (>150ms) | 20 Hz | 20 Hz | 15-20 Hz |

---

## 3. Predicción del Cliente
=============================

### Bucle de Predicción
```cpp
void ClientFrame(float dt) {
    // 1. Sample input
    UserCommand cmd = SampleInput();
    cmd.sequence = ++localSequence;
    cmd.serverTime = serverTimeBase + localFrame * dt;
    
    // 2. Predicción local
    predictedState = MovePlayer(predictedState, cmd, dt);
    
    // 3. Guardar en buffer de comandos no confirmados
    unackedCommands.push_back({cmd, predictedState});
    
    // 4. Enviar al servidor (UDP)
    SendPacket(CLIENT_COMMAND, cmd);
    
    // 5. Interpolar entidades remotas
    InterpolateEntities(renderTime);
}
```

### Movimiento Predicho
- **Solo movimiento local**: Posición, velocidad, angles
- **NO predecir**: Damage, inventory, spawns, physics de otros
- **Determinismo**: Misma simulación en cliente y servidor (fixed timestep)

### Buffer de Comandos No Confirmados
```cpp
struct UnackedCommand {
    UserCommand command;
    PlayerState predictedState;  // Estado resultante
    float sendTime;
    bool acked = false;
};
std::deque<UnackedCommand> unackedCommands;  // Max ~128
```

---

## 4. Snapshots del Servidor
=============================

### Estructura de Snapshot
```cpp
struct Snapshot {
    uint32  sequence;              // Sequence number
    uint32  serverTime;            // Timestamp servidor
    uint32  clientSequence;        // Último comando cliente procesado
    
    // Entidades (delta-compressed contra baseline)
    std::vector<EntitySnapshot> entities;
    
    // Eventos discretos (sonidos, impacts, etc.)
    std::vector<GameEvent> events;
};

struct EntitySnapshot {
    EntityHandle handle;
    uint32  entityIndex;           // Para delta compression
    float3  origin;
    float3  velocity;
    float3  angles;
    uint32  eFlags;                // Flags de entidad
    uint16  animState;             // Animation state
    // ... solo campos que cambiaron (delta)
};
```

### Delta Compression
- **Baseline**: Snapshot completo cada N frames (ej. 30)
- **Delta**: Solo cambios desde último snapshot ACKed
- **Entidad eliminada**: Flag especial en delta

### Envio de Snapshots
```cpp
void ServerSendSnapshots() {
    for (Client& client : clients) {
        if (!client.IsActive()) continue;
        
        Snapshot snap = BuildSnapshot(client);
        
        // Delta compress contra último ACKed
        snap.DeltaCompress(client.lastAckedSnapshot);
        
        SendToClient(client, SERVER_SNAPSHOT, snap);
    }
}
```

---

## 5. Reconciliación (Server Reconciliation)
=============================================

### Cuando Llega ACK del Cliente
```cpp
void ServerOnClientAck(Client& client, uint32 ackedSequence) {
    // 1. Encontrar comando en buffer
    auto it = std::find_if(unackedCommands.begin(), unackedCommands.end(),
                           [ackedSequence](const auto& uc) { 
                               return uc.command.sequence == ackedSequence; 
                           });
    if (it == unackedCommands.end()) return;
    
    // 2. Comparar estado predicho vs autoritativo
    const auto& predicted = it->predictedState;
    const auto& authoritative = client.authoritativeState;
    
    float posError = Distance(predicted.origin, authoritative.origin);
    float velError = Distance(predicted.velocity, authoritative.velocity);
    
    // 3. Si error > umbral → corrección
    if (posError > 0.1f || velError > 1.0f) {
        // Enviar corrección al cliente
        SendCorrection(client, authoritative);
    }
    
    // 4. Limpiar comandos ACKed
    unackedCommands.erase(unackedCommands.begin(), it + 1);
}
```

### Corrección en Cliente
```cpp
void ClientOnCorrection(const PlayerState& correctState) {
    // 1. Aplicar estado correcto inmediatamente
    predictedState = correctState;
    
    // 2. Re-simular comandos no ACKed desde estado corregido
    for (auto& uc : unackedCommands) {
        predictedState = MovePlayer(predictedState, uc.command, dt);
        uc.predictedState = predictedState;
    }
    
    // 3. Suavizar visualmente (opcional)
    // interpolation hacia posición corregida en pocos frames
}
```

---

## 6. Interpolación de Entidades Remotas
=========================================

### Render Time vs Server Time
```cpp
float renderTime = serverTime - interpolationDelay;  // ej. 100ms

// Para cada entidad remota:
// Buscar 2 snapshots que encierren renderTime
Snapshot* snapA = FindSnapshotBefore(renderTime);
Snapshot* snapB = FindSnapshotAfter(renderTime);

if (snapA && snapB) {
    float t = (renderTime - snapA->serverTime) / 
              (snapB->serverTime - snapA->serverTime);
    
    // Interpolar posición, angles, animación
    entity.renderOrigin = Lerp(snapA->origin, snapB->origin, t);
    entity.renderAngles = Slerp(snapA->angles, snapB->angles, t);
}
```

### Interpolation Delay
- **100ms típico** (2-3 snapshots a 20-30 Hz)
- **Adaptativo**: Aumentar si packet loss / jitter
- **Mínimo**: 1 frame (para LAN)

---

## 7. Lag Compensation (Hitscan)
==================================

### Rewind del Servidor
```cpp
bool ServerTraceAttack(Client& attacker, const UserCommand& cmd) {
    // 1. Calcular tiempo del disparo en servidor
    float shotTime = cmd.serverTime + attacker.latency;
    
    // 2. Rewind entidades a ese tiempo
    std::vector<EntityState> rewoundStates;
    for (Entity& ent : entities) {
        if (ent == attacker) continue;
        rewoundStates.push_back(ent.GetStateAt(shotTime));
    }
    
    // 3. Trace contra estados rebobinados
    TraceResult trace = TraceRay(attacker.eyePos, attacker.viewAngles, 
                                  rewoundStates, MAX_RANGE);
    
    // 4. Restaurar entidades
    RestoreEntities();
    
    // 5. Aplicar daño si hit
    if (trace.hit && trace.entity) {
        ApplyDamage(trace.entity, attacker, cmd.weapon, trace.hitPos);
    }
    
    return trace.hit;
}
```

### Buffer de Historia
```cpp
struct EntityHistory {
    static constexpr int MAX_HISTORY = 128;  // ~2 segundos a 60Hz
    
    struct Record {
        float3 origin;
        float3 angles;
        uint32 time;
    };
    
    std::array<Record, MAX_HISTORY> records;
    int head = 0;
    
    void AddRecord(const Record& r) {
        records[head] = r;
        head = (head + 1) % MAX_HISTORY;
    }
    
    Record GetAtTime(uint32 targetTime) {
        // Binary search o linear desde head
    }
};
```

---

## 8. Serialización Eficiente
================================

### Bit-Packing (NetBitWriter / NetBitReader)
```cpp
class BitWriter {
    std::vector<uint8_t> buffer;
    int bitPos = 0;
    
    void WriteBits(uint64_t value, int numBits) { ... }
    void WriteBool(bool v) { WriteBits(v, 1); }
    void WriteInt(int32_t v, int bits) { ... }
    void WriteFloat(float v) { WriteBits(*(uint32_t*)&v, 32); }
    void WriteVector3(const float3& v) { 
        WriteFloat(v.x); WriteFloat(v.y); WriteFloat(v.z); 
    }
    void WriteAngle(float angle) { 
        // Quantize a 16 bits: -180..180 → 0..65535
        WriteBits((uint16_t)((angle + 180.0f) * 65535.0f / 360.0f), 16);
    }
    void WriteNormalized(float v, float min, float max, int bits) {
        uint32_t q = (uint32_t)((v - min) / (max - min) * ((1 << bits) - 1));
        WriteBits(q, bits);
    }
};
```

### Delta Compression de Snapshots
```cpp
// Solo escribir campos que cambiaron
void WriteEntityDelta(BitWriter& w, const EntityState& from, const EntityState& to) {
    uint32_t changedFlags = 0;
    if (from.origin != to.origin)       changedFlags |= 1<<0;
    if (from.angles != to.angles)       changedFlags |= 1<<1;
    if (from.velocity != to.velocity)   changedFlags |= 1<<2;
    if (from.animState != to.animState) changedFlags |= 1<<3;
    // ...
    
    w.WriteBits(changedFlags, 32);
    
    if (changedFlags & (1<<0)) w.WriteVector3(to.origin);
    if (changedFlags & (1<<1)) { w.WriteAngle(to.angles.x); ... }
    // ...
}
```

---

## 9. Seguridad Básica
======================

### Validación en Servidor
```cpp
bool ValidateUserCommand(const UserCommand& cmd, const Client& client) {
    // Rate limiting
    if (cmd.sequence <= client.lastProcessedSequence) return false;
    if (cmd.sequence > client.lastProcessedSequence + 128) return false;
    
    // Rangos válidos
    if (std::abs(cmd.forwardMove) > 127) return false;
    if (std::abs(cmd.rightMove) > 127) return false;
    if (cmd.viewAngles.x < -89 || cmd.viewAngles.x > 89) return false;
    
    // Speed hack detection (server-side)
    float maxSpeed = GetMaxSpeed(client);
    if (Length(cmd.velocity) > maxSpeed * 1.1f) {
        LogCheatAttempt(client, "Speed hack");
        return false;
    }
    
    return true;
}
```

### Anti-Cheat Básico
- **Server-side**: Validación de movimiento, damage, fire rate
- **Checksums**: Verificar archivos de assets (CRC32 de .gltf/.ktx2)
- **Heartbeat**: Detectar speedhacks (time dilation)
- **Replay**: Grabar partidas sospechosas para review

---

## 10. NAT Traversal
====================

### STUN / ICE (Opcional)
- Cliente consulta servidor STUN para obtener IP pública
- Hole punching UDP para conexiones P2P (listen server)
- Relay server (TURN) como fallback

### Master Server
- Lista de servidores (heartbeat cada 30s)
- Filtros: región, modo, ping, jugadores
- Autenticación simple (CD key hash o Steam ID)

---

## 11. Métricas y Debugging
============================

### Estadísticas por Cliente
```cpp
struct NetStats {
    float   ping;              // RTT promedio (ms)
    float   jitter;            // Variación RTT
    float   packetLoss;        // % paquetes perdidos
    float   bandwidthIn;       // KB/s recibidos
    float   bandwidthOut;      // KB/s enviados
    int     commandsPerSecond; // Tasa de comandos
    int     snapshotsPerSecond;// Tasa de snapshots
};
```

### Visualización (Debug Overlay)
- **Net graph**: Ping, loss, choke (como `net_graph 1` en CoD)
- **Entity interpolation**: Mostrar render time vs server time
- **Lag compensation**: Visualizar rewind box
- **Packet timeline**: Diagrama de secuencia

---

*Documento técnico - implementación en `engine/src/network/`*