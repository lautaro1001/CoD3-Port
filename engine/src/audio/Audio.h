#pragma once
// CoD3 Port - Audio System (miniaudio + OpenAL Soft)
// ===================================================
// Wrapper unificado: miniaudio para mixing/decoding, OpenAL para 3D positional

#include "Core.h"
#include <miniaudio.h>
#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include <vector>
#include <mutex>
#include <unordered_map>
#include <thread>
#include <atomic>

namespace cod3::audio {

// -----------------------------------------------------------------------------
// CONFIGURATION
// -----------------------------------------------------------------------------
struct AudioConfig {
    u32 sampleRate = 48000;
    u32 channels = 2;              // Stereo output
    u32 bufferSize = 4096;         // Frames per buffer
    u32 maxVoices = 256;           // Concurrent voices
    f32 masterVolume = 1.0f;
    f32 musicVolume = 0.8f;
    f32 sfxVolume = 1.0f;
    f32 voiceVolume = 1.0f;
    bool enableHRTF = true;        // OpenAL Soft HRTF
    bool enableReverb = true;      // EFX reverb
    String hrtfSpec = "default";   // HRTF dataset
};

// -----------------------------------------------------------------------------
// RESOURCE HANDLES
// -----------------------------------------------------------------------------
struct SoundHandle { u32 id = 0; constexpr explicit operator bool() const { return id != 0; } };
struct VoiceHandle { u32 id = 0; constexpr explicit operator bool() const { return id != 0; } };

inline constexpr SoundHandle INVALID_SOUND{};
inline constexpr VoiceHandle INVALID_VOICE{};

// -----------------------------------------------------------------------------
// SOUND DATA (decoded PCM)
// -----------------------------------------------------------------------------
class SoundData {
public:
    SoundData() = default;
    ~SoundData() = default;

    bool LoadFromFile(StringView path);           // WAV, OGG, MP3, FLAC via miniaudio
    bool LoadFromMemory(const u8* data, u64 size, StringView formatHint = "");

    [[nodiscard]] u32 GetSampleRate() const { return sampleRate; }
    [[nodiscard]] u32 GetChannels() const { return channels; }
    [[nodiscard]] u64 GetFrameCount() const { return frames; }
    [[nodiscard]] f32 GetDuration() const { return frames / (f32)sampleRate; }
    [[nodiscard]] const f32* GetData() const { return pcmData.data(); }
    [[nodiscard]] bool IsStreaming() const { return isStreaming; }

    // Para streaming: decodifica chunks bajo demanda
    struct StreamDecoder {
        ma_decoder decoder;
        bool valid = false;
    };
    std::unique_ptr<StreamDecoder> CreateStreamDecoder() const;

private:
    u32 sampleRate = 0;
    u32 channels = 0;
    u64 frames = 0;
    std::vector<f32> pcmData;           // Interleaved float32
    bool isStreaming = false;
    String sourcePath;
};

// -----------------------------------------------------------------------------
// SOUND INSTANCE (playback state)
// -----------------------------------------------------------------------------
struct SoundInstance {
    SoundHandle handle = INVALID_SOUND;
    VoiceHandle voice = INVALID_VOICE;

    // 3D
    Vec3 position{0.0f};
    Vec3 velocity{0.0f};
    Vec3 direction{0.0f, 0.0f, -1.0f};  // Para fuentes direccionales
    f32 innerConeAngle = 360.0f;
    f32 outerConeAngle = 360.0f;
    f32 outerConeGain = 0.0f;

    // Parámetros
    f32 volume = 1.0f;
    f32 pitch = 1.0f;
    f32 minDistance = 1.0f;
    f32 maxDistance = 100.0f;
    f32 rolloffFactor = 1.0f;           // Inverse distance model
    bool loop = false;
    bool spatial = true;                // 3D vs 2D
    bool doppler = true;

    // Estado
    bool playing = false;
    bool paused = false;
    f32 currentTime = 0.0f;

    // Categoría para volume mixing
    enum class Category : u8 { Master, Music, SFX, Voice, UI } category = Category::SFX;
};

// -----------------------------------------------------------------------------
// LISTENER (oído del jugador)
// -----------------------------------------------------------------------------
struct Listener {
    Vec3 position{0.0f};
    Vec3 velocity{0.0f};
    Vec3 forward{0.0f, 0.0f, -1.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};

    // HRTF personalizado
    bool useHRTF = true;
};

// -----------------------------------------------------------------------------
// REVERB ZONE (EFX)
// -----------------------------------------------------------------------------
struct ReverbZone {
    Vec3 position{0.0f};
    f32 minDistance = 5.0f;
    f32 maxDistance = 20.0f;

    // EFX Reverb Properties (OpenAL EFX)
    struct EFXProps {
        int density = 100;
        int diffusion = 100;
        int gain = 32;
        int gainHF = 89;
        int gainLF = 100;
        float decayTime = 1.49f;
        float decayHFRatio = 0.83f;
        float decayLFRatio = 1.0f;
        int reflectionsGain = 5;
        float reflectionsDelay = 0.007f;
        int lateReverbGain = 12;
        float lateReverbDelay = 0.011f;
        int airAbsorptionGainHF = 99;
        float roomRolloffFactor = 0.0f;
        int decoupledHF = 0;
        float diffusionScale = 1.0f;
    } props;

    // Presets comunes
    static EFXProps Preset_SmallRoom();
    static EFXProps Preset_MediumRoom();
    static EFXProps Preset_LargeRoom();
    static EFXProps Preset_Hall();
    static EFXProps Preset_Cave();
    static EFXProps Preset_Outdoor();
};

// -----------------------------------------------------------------------------
// AUDIO ENGINE
// -----------------------------------------------------------------------------
class AudioEngine {
public:
    static AudioEngine& Instance() {
        static AudioEngine instance;
        return instance;
    }

    bool Initialize(const AudioConfig& config = {});
    void Shutdown();

    // Update por frame (debe llamarse desde main thread)
    void Update(float dt, const Listener& listener);

    // Resource management
    SoundHandle LoadSound(StringView path, bool streaming = false);
    SoundHandle LoadSoundFromMemory(const u8* data, u64 size, StringView formatHint = "");
    void UnloadSound(SoundHandle handle);
    const SoundData* GetSoundData(SoundHandle handle) const;

    // Playback
    VoiceHandle Play(SoundHandle sound, const SoundInstance& instance = {});
    VoiceHandle Play3D(SoundHandle sound, const Vec3& position, f32 volume = 1.0f, f32 pitch = 1.0f, bool loop = false);
    VoiceHandle Play2D(SoundHandle sound, f32 volume = 1.0f, f32 pitch = 1.0f, bool loop = false);

    // Voice control
    void Stop(VoiceHandle voice);
    void Pause(VoiceHandle voice);
    void Resume(VoiceHandle voice);
    void SetVolume(VoiceHandle voice, f32 volume);
    void SetPitch(VoiceHandle voice, f32 pitch);
    void SetPosition(VoiceHandle voice, const Vec3& position, const Vec3& velocity = {});
    void SetLoop(VoiceHandle voice, bool loop);
    void Seek(VoiceHandle voice, f32 time);

    [[nodiscard]] bool IsPlaying(VoiceHandle voice) const;
    [[nodiscard]] f32 GetTime(VoiceHandle voice) const;
    [[nodiscard]] f32 GetDuration(VoiceHandle voice) const;

    // Category volumes
    void SetCategoryVolume(SoundInstance::Category cat, f32 volume);
    [[nodiscard]] f32 GetCategoryVolume(SoundInstance::Category cat) const;

    // Reverb
    void SetGlobalReverb(const ReverbZone::EFXProps& props);
    void AddReverbZone(const ReverbZone& zone);
    void RemoveReverbZone(u32 zoneIndex);
    void ClearReverbZones();

    // Stats
    struct Stats {
        u32 activeVoices = 0;
        u32 totalVoices = 0;
        f32 cpuTime = 0.0f;
    };
    [[nodiscard]] Stats GetStats() const;

    // OpenAL device access (para features avanzados)
    ALCdevice* GetALCDevice() const { return alcDevice; }
    ALCcontext* GetALCContext() const { return alcContext; }

private:
    AudioEngine() = default;
    ~AudioEngine() = default;

    // miniaudio engine (para decoding/mixing 2D)
    ma_engine maEngine;
    ma_engine_config maConfig;

    // OpenAL Soft (para 3D positional + EFX)
    ALCdevice* alcDevice = nullptr;
    ALCcontext* alcContext = nullptr;

    // EFX support
    bool efxSupported = false;
    ALuint efxSlot = 0;
    ALuint efxEffect = 0;
    std::vector<ALuint> auxEffectSlots;

    // Resources
    struct SoundEntry {
        SoundHandle handle;
        std::unique_ptr<SoundData> data;
        u32 refCount = 0;
    };
    std::unordered_map<u32, SoundEntry> sounds;
    u32 nextSoundId = 1;
    mutable std::mutex soundsMutex;

    // Voices (OpenAL sources)
    struct VoiceEntry {
        VoiceHandle handle;
        ALuint source = 0;
        SoundInstance instance;
        bool allocated = false;
    };
    std::vector<VoiceEntry> voices;
    std::vector<u32> freeVoices;
    u32 nextVoiceId = 1;

    // Reverb zones
    std::vector<ReverbZone> reverbZones;
    ReverbZone::EFXProps globalReverb;

    // Category volumes
    f32 categoryVolumes[5] = {1.0f, 0.8f, 1.0f, 1.0f, 1.0f};

    // Internal
    void UpdateVoice3D(VoiceEntry& voice, const Listener& listener);
    void UpdateReverb(const Listener& listener);
    VoiceEntry* AllocateVoice();
    void FreeVoice(VoiceEntry* voice);
    void CheckALError(const char* operation) const;
};

// -----------------------------------------------------------------------------
// CONVENIENCE FUNCTIONS
// -----------------------------------------------------------------------------
inline AudioEngine& Audio() { return AudioEngine::Instance(); }

// One-liners para uso común
inline VoiceHandle PlaySound(SoundHandle sound, f32 volume = 1.0f) {
    return Audio().Play2D(sound, volume);
}

inline VoiceHandle PlaySound3D(SoundHandle sound, const Vec3& pos, f32 volume = 1.0f) {
    return Audio().Play3D(sound, pos, volume);
}

inline void StopSound(VoiceHandle voice) {
    Audio().Stop(voice);
}

// -----------------------------------------------------------------------------
// SOUND ALIAS SYSTEM (estilo CoD .snd/.csv)
// -----------------------------------------------------------------------------
struct SoundAlias {
    String name;
    String file;              // Ruta relativa a assets/audio/
    SoundInstance::Category category = SoundInstance::Category::SFX;
    f32 volMin = 1.0f, volMax = 1.0f;
    f32 pitchMin = 1.0f, pitchMax = 1.0f;
    f32 distMin = 1.0f, distMax = 100.0f;
    bool loop = false;
    bool spatial = true;
    bool streamed = false;
    u32 probability = 100;    // 0-100
    u32 limit = 0;            // Max concurrent (0 = unlimited)
    String aliasType;         // "weapon", "player", "item", "body", "local", "music", "announcer", "auto"

    // Resuelto en runtime
    SoundHandle soundHandle = INVALID_SOUND;
};

class SoundAliasManager {
public:
    bool LoadFromCSV(StringView csvPath);
    bool LoadFromDirectory(StringView dirPath);  // Carga todos los .csv

    // Playback por alias
    VoiceHandle PlayAlias(StringView aliasName, const Vec3& position = {}, f32 volumeScale = 1.0f);
    VoiceHandle PlayAlias2D(StringView aliasName, f32 volumeScale = 1.0f);

    // Acceso
    const SoundAlias* GetAlias(StringView name) const;
    void RegisterAlias(const SoundAlias& alias);
    void UnregisterAlias(StringView name);

private:
    std::unordered_map<String, SoundAlias> aliases;
    mutable std::mutex mutex;
};

} // namespace cod3::audio