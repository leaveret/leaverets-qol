#pragma once
#include <string>

namespace lqol {

constexpr const char* kModVersion = "2.5.0";

struct SemVer {
    int major = 0;
    int minor = 0;
    int patch = 0;
};

// Pure portable helpers (unit-tested on Linux).
bool parseSemVer(const std::string& raw, SemVer* out);
bool isNewerVersion(const std::string& current, const std::string& latest);
std::string normalizeVersionTag(const std::string& raw);
bool extractLatestReleaseTag(const std::string& githubJson, std::string* outTag);

#ifdef _WIN32
class UpdateChecker {
public:
    using LogFn = void (*)(const std::string&);

    // Starts a single detached background HTTPS check against GitHub Releases latest.
    // Never blocks the caller and loads winhttp.dll dynamically (zero static DLL import).
    void startAsync(const std::string& currentVersion, LogFn logFn);
    void shutdown();

    // Returns true if a newer release tag has already been discovered.
    bool hasUpdateAvailable(std::string* outTag = nullptr) const;
    // Returns true once if an update was discovered and not yet announced to the user.
    bool consumeUpdateAvailable(std::string* outTag);
};
#endif

}  // namespace lqol
