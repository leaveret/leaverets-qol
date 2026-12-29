#pragma once
#include "json.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lqol {

// Verified GTA VI (build 1.0.2.1) HUD Visibility Tree & Clock Data Model RVAs.
// Every HUD element has its own HudVisNode (sizeof 0x40) inside g_HudVisibilityTree (0x078AEED0):
//   +0x00 uint32_t committedState
//   +0x04 uint32_t evaluatedState  (0x1=visible, 0x2=hidden, 0x4=revealed, 0x8=dynamic-hidden)
//   +0x08 uint32_t defaultState
//   +0x0C int32_t  componentId     (0..124; e.g. 116 = minimap_clock, 62 = health, 5 = pocket_cash)
constexpr uint64_t kHudCtxMgrPtrRva = 0x0A02D008ull;
constexpr uint64_t kClockDataModelPtrRva = 0x074F8B18ull;
constexpr uint64_t kUpdateRevealClockRva = 0x023B1790ull;   // void (*)(void* clockDataModel)

constexpr uint64_t kHudVisUpdateFnRva = 0x0008EE80ull;      // void (*)(HudVisNode* node, void* ctx, bool recurse)
constexpr uint64_t kHudVisEvalCallSiteRva = 0x0008EE95ull;  // E8 56 B2 D4 04 -> call 0x04DDA0F0
constexpr uint64_t kHudVisEvalTargetRva = 0x04DDA0F0ull;    // void (*)(HudVisNode* node, void* ctx)

constexpr int32_t kHudCompCount = 125;                      // valid componentId range: 1..124 (0 = ROOT, 125 = COUNT)
constexpr int32_t kHudCompIdMinimapClock = 116;
constexpr int32_t kHudCompIdCornerClock = 76;
constexpr int32_t kHudCompIdMapClock = 117;
constexpr uint8_t kHudRuleParentUnblockFlag = 0x80u;        // upgrade parent container only if currently hidden (& 0x0A)

constexpr uint32_t kHudCtxHideAllHash = 0x85FE15E5u;        // Global HUD suppress context (cutscenes, menus, etc.)
constexpr uint32_t kHudCtxHideMinimapHash = 0xE3EEEB5Eu;    // Minimap suppress context

// Exact 26 bytes at 0x0008EE80..0x0008EE99 (ends with the 5-byte call at 0x0008EE95).
constexpr std::array<uint8_t, 26> kHudVisEvalSignature = {
    0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC3, 0x48,
    0x89, 0xD6, 0x48, 0x89, 0xCF, 0x80, 0xF3, 0x01, 0xE8, 0x56, 0xB2, 0xD4, 0x04,
};

constexpr std::array<uint8_t, 5> kHudVisEvalOrigCall = {
    0xE8, 0x56, 0xB2, 0xD4, 0x04,
};

constexpr std::array<uint8_t, 16> kUpdateRevealClockSignature = {
    0x56, 0x57, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x8D,
    0x7C, 0x24, 0x28, 0x48, 0x89, 0xCE, 0x48, 0x89,
};

struct HudCtxTableEntry {
    uint32_t hash = 0;
    uint32_t refCount = 0;
};

struct HudElementCatalogEntry {
    int32_t id = 0;
    int32_t parentId = 0;
    uint8_t targetState = 0x4u;
    const char* category = "";
    const char* key = "";
    const char* displayName = "";
    const char* slotName = "";
    const char* notes = "";
};

// Feature configuration: <plugins>/LeaveretsQoL/permanent_hud_elements/config.json
struct PermanentHudConfig {
    std::vector<int32_t> elementIds = {kHudCompIdMinimapClock, kHudCompIdMapClock};

    JsonValue toJson() const;
    bool fromJson(const JsonValue& root, std::string* warn = nullptr, bool* outMissingKeys = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& text, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool loadFromFile(const std::string& path, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool saveToFile(const std::string& path) const;
};

// Pure portable catalog, parsing, override-table, and signature helpers (unit-tested on Linux).
int hudElementCatalogCount();
const HudElementCatalogEntry& hudElementCatalogEntry(int index);
const HudElementCatalogEntry* findHudElementById(int32_t id);
const HudElementCatalogEntry* findHudElementByKey(const std::string& key);
const char* hudOfficialSlotName(int32_t id);
bool hudSlotInVisibilityTree(int32_t id);
int32_t hudContainerParentForId(int32_t id);
bool parseHudElementSelector(const JsonValue& val, int32_t* outId);
std::string formatHudElementsCatalogText();
bool writeHudElementsCatalogFile(const std::string& path);

void computeHudOverrideTable(const std::vector<int32_t>& elementIds,
                             std::array<uint8_t, kHudCompCount>* outTable,
                             bool* outIncludesClock = nullptr);
bool matchesHudVisEvalSignature(const uint8_t* bytes, size_t len);
bool matchesUpdateRevealClockSignature(const uint8_t* bytes, size_t len);
bool isHudCtxActiveInSortedTable(const HudCtxTableEntry* entries, size_t count, uint32_t hash);

#ifdef _WIN32
class PermanentHudController {
public:
    // Verifies exact bytes and installs the 5-byte call-site hook at 0x0008EE95.
    // Never called if permanent_hud_elements is false at startup.
    bool install(uintptr_t gameBase, std::string* outStatus = nullptr);
    void uninstall();

    bool isInstalled() const { return m_installed; }
    void applySettings(bool enabled, const PermanentHudConfig& cfg);
    bool takeFirstSeenLog(std::string* out);

    // Call periodically from scriptMain (e.g. every ~250 ms) once the world is ready.
    // Updates the live enable gate (auto-hiding when HUD/minimap is suppressed) and refreshes
    // g_ClockDataModel + 0xA0 whenever minimap_clock (#116) is selected.
    void sync(bool enabled, bool allowInCurrentUi);

private:
    bool isHudSuppressedSafe() const;
    void refreshClockSnapshotSafe();

    bool m_installed = false;
    bool m_clockRefreshVerified = false;
    bool m_includesClock = false;
    bool m_hasSelectedElements = false;
    uintptr_t m_hudCtxMgrPtrAddr = 0;
    uintptr_t m_clockModelPtrAddr = 0;
    uintptr_t m_updateClockFnAddr = 0;
    uintptr_t m_callSiteAddr = 0;
    void* m_stubPage = nullptr;
};
#endif

}  // namespace lqol
