#pragma once
#include "json.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

namespace lqol {

enum class EcoTriggerMode : uint8_t {
    Unfocused = 0,
    Minimized = 1,
};

enum class EcoAudioMode : uint8_t {
    None = 0,
    Mute = 1,
    Dim = 2,
};

// Feature configuration: <plugins>/LeaveretsQoL/background_eco/config.json
struct BackgroundEcoConfig {
    EcoTriggerMode trigger = EcoTriggerMode::Unfocused;
    int delayMs = 0;               // 0..30000 ms after focus loss before eco engages
    int targetFps = 5;             // 0 = disabled; otherwise clamped to [5, 120]
    EcoAudioMode audioMode = EcoAudioMode::Mute;
    int dimVolumePercent = 15;     // 0..100 (used when audioMode == Dim)
    bool lowerCpuPriority = true;  // temporarily lower to Below Normal while in eco
    bool ecoQos = true;            // Windows 10/11 EcoQoS (ProcessPowerThrottling)
    bool autoPause = false;        // opt-in: pause world simulation while unfocused

    JsonValue toJson() const;
    bool fromJson(const JsonValue& root, std::string* warn = nullptr, bool* outMissingKeys = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& text, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool loadFromFile(const std::string& path, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool saveToFile(const std::string& path) const;
};

// Pure helpers (unit-tested on Linux).
BackgroundEcoConfig sanitizeBackgroundEcoConfig(const BackgroundEcoConfig& raw);
const char* ecoTriggerModeName(EcoTriggerMode m);
bool parseEcoTriggerMode(const std::string& s, EcoTriggerMode* out);
const char* ecoAudioModeName(EcoAudioMode m);
bool parseEcoAudioMode(const std::string& s, EcoAudioMode* out);

// Deficit-only sleep calculation in milliseconds:
// returns max(0, (1000.0 / targetFps) - elapsedMs), clamped to [0, 200] so a single frame
// can never approach GTA VI's 20 s hang watchdog or stack with a port's own FPS limiter.
int computeBackgroundSleepMs(double elapsedMs, int targetFps);

// Pure in-memory PCM attenuation helpers used by transient WASAPI / Spatial Audio hooks.
void scalePcmFloat32(float* samples, size_t count, float gain);
void scalePcmInt16(int16_t* samples, size_t count, float gain);

// Pure focus/delay state machine (unit-tested on Linux).
class BackgroundEcoFocusState {
public:
    void reset();
    bool update(bool hasGameWindow, bool isFocused, bool isMinimized, uint64_t nowMs,
                const BackgroundEcoConfig& cfg);
    bool isEcoActive() const { return m_ecoActive; }

private:
    bool m_conditionMet = false;
    bool m_ecoActive = false;
    uint64_t m_conditionSinceMs = 0;
};

#ifdef _WIN32
// Runtime controller: manages a lightweight background focus/EcoQoS thread and transient
// in-memory audio hooks (IAudioRenderClient + ISpatialAudioObjectRenderStream, never touching
// Windows Volume Mixer or Registry) plus non-stacking script-frame pacing.
class BackgroundEcoController {
public:
    using LogFn = void (*)(const std::string&);
    using StateChangeFn = void (*)(bool ecoActive, bool wantLowerCpuPriority);

    void setCallbacks(LogFn logFn, StateChangeFn stateFn);
    void configure(bool enabled, const BackgroundEcoConfig& cfg);
    void shutdown(bool allowJoin = true);

    bool isEnabled() const;
    bool isEcoActive() const;
    bool wantsLowerCpuPriority() const;
    bool wantsWorldPause() const;

    // Called once per scriptMain frame right before scriptWait(0).
    // Sleeps in <= 10 ms slices only while eco is active, targetFps > 0, and editorActive == false.
    void paceScriptFrame(bool editorActive, const std::atomic<bool>& shuttingDown);

private:
    void startWatcherLocked();
    void stopWatcher(bool allowJoin);
    void watcherLoop();

    LogFn m_logFn = nullptr;
    StateChangeFn m_stateFn = nullptr;
};
#endif

}  // namespace lqol
