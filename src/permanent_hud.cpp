#include "permanent_hud.h"
#include "responsive_minimap.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace lqol {
namespace {

constexpr HudElementCatalogEntry kCatalog[] = {
    {116, 0,  0x1u, "minimap_clock",     "Minimap Clock",                   "Clock above the minimap (hides automatically when Dynamic Minimap is hidden)"},
    {76,  0,  0x4u, "corner_clock",      "Bottom-Right Clock",              "Standalone bottom-right clock (stays visible even when the minimap and other HUD elements are hidden)"},
    {69,  0,  0x4u, "character_profile", "Relationship & Criminal Profile", "Relationship status and criminal profile readout"},
    {34,  0,  0x4u, "minimap",           "Minimap",                         "Keeps the minimap permanently visible even with Dynamic Minimap enabled"},
    {88,  0,  0x4u, "compass",           "Top Compass",                     "Top-center compass bar"},
    {62,  59, 0x4u, "health",            "Health Bar",                      "Top-left player health bar"},
    {63,  59, 0x4u, "stamina",           "Stamina Bar",                     "Top-left player stamina bar"},
    {60,  59, 0x4u, "focus",             "Focus Bar",                       "Top-left player focus / special bar"},
    {5,   3,  0x4u, "pocket_cash",       "Pocket Cash",                     "Top-right cash on hand"},
    {7,   3,  0x4u, "buckme_cash",       "BuckMe Cash",                     "Top-right BuckMe account balance"},
    {9,   3,  0x4u, "stash_cash",        "Stash Cash",                      "Top-right stash cash balance"},
    {19,  3,  0x4u, "record_currency",   "Record Currency Icon",            "Extra top-right vinyl/record currency counter under cash"},
    {21,  3,  0x4u, "heart_currency",    "Heart Currency Icon",             "Extra top-right gold heart counter under cash"},
    {1,   38, 0x4u, "weapon",            "Equipped Weapon",                 "Current or last equipped weapon display"},
    {2,   38, 0x4u, "ammo",              "Weapon Ammo",                     "Current or last equipped weapon ammo counter"},
    {31,  68, 0x4u, "vehicle_info",      "Vehicle Status & Name",           "Vehicle name, fuel, engine damage, and nitro boost readout"},
    {103, 0,  0x4u, "parachute",         "Parachute Icon",                  "Parachute HUD icon"},
};

std::string normalizeToken(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char ch : raw) {
        if (std::isspace(ch) || ch == '-') {
            if (!out.empty() && out.back() != '_') out.push_back('_');
        } else {
            out.push_back(char(std::tolower(ch)));
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

bool readFileText(const std::string& path, std::string* out, std::string* err) {
    std::ifstream f(path, std::ios::in | std::ios::binary);
    if (!f) {
        if (err) *err = "file not found";
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    *out = ss.str();
    return true;
}

bool writeFileText(const std::string& path, const std::string& body) {
    std::ofstream f(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!f) return false;
    f.write(body.data(), static_cast<std::streamsize>(body.size()));
    return f.good();
}

}  // namespace

int hudElementCatalogCount() {
    return int(sizeof(kCatalog) / sizeof(kCatalog[0]));
}

const HudElementCatalogEntry& hudElementCatalogEntry(int index) {
    return kCatalog[index];
}

const HudElementCatalogEntry* findHudElementById(int32_t id) {
    for (const auto& e : kCatalog) {
        if (e.id == id) return &e;
    }
    return nullptr;
}

const HudElementCatalogEntry* findHudElementByKey(const std::string& key) {
    const std::string norm = normalizeToken(key);
    if (norm.empty()) return nullptr;
    for (const auto& e : kCatalog) {
        if (norm == e.key) return &e;
    }
    // Helpful aliases.
    if (norm == "clock" || norm == "hud_clock" || norm == "time") return findHudElementById(116);
    if (norm == "bottom_right_clock" || norm == "standalone_clock") return findHudElementById(76);
    if (norm == "profile" || norm == "relationship" || norm == "criminal_profile") return findHudElementById(69);
    if (norm == "radar") return findHudElementById(34);
    if (norm == "cash" || norm == "money") return findHudElementById(5);
    if (norm == "vehicle" || norm == "car" || norm == "car_info") return findHudElementById(31);
    return nullptr;
}

bool parseHudElementSelector(const JsonValue& val, int32_t* outId) {
    if (!outId) return false;
    if (val.isNumber()) {
        const int64_t n = val.asInt(-1);
        if (n >= 1 && n < kHudCompCount) {
            *outId = int32_t(n);
            return true;
        }
        return false;
    }
    if (val.isString()) {
        const std::string& raw = val.asString();
        if (const HudElementCatalogEntry* e = findHudElementByKey(raw)) {
            *outId = e->id;
            return true;
        }
        // Also accept numeric string like "116".
        const std::string norm = normalizeToken(raw);
        if (!norm.empty()) {
            char* end = nullptr;
            const long parsed = std::strtol(norm.c_str(), &end, 10);
            if (end && *end == '\0' && parsed >= 1 && parsed < kHudCompCount) {
                *outId = int32_t(parsed);
                return true;
            }
        }
    }
    return false;
}

std::string formatHudElementsCatalogText() {
    std::ostringstream out;
    out << "# leaveret's QoL - Permanent HUD Elements Reference (GTA VI build 1.0.2.1)\n"
        << "#\n"
        << "# Add any key name (quoted) or numeric ID from this table to the \"elements\" list in:\n"
        << "#   LeaveretsQoL\\permanent_hud_elements\\config.json\n"
        << "#\n"
        << "# Example:\n"
        << "#   \"elements\": [\"minimap_clock\", \"compass\", \"health\"]\n"
        << "#   \"elements\": [116, 88, 62]\n"
        << "#\n"
        << "# Changes hot-reload live ~1.5 seconds after saving config.json.\n"
        << "# Advanced users can also try any raw component ID from 1 to 124.\n"
        << "#\n"
        << "#  ID | Key Name          | Element                         | Notes\n"
        << "# ----+-------------------+---------------------------------+-------------------------------------------------------------------\n";

    char line[320];
    for (const auto& e : kCatalog) {
        std::snprintf(line, sizeof line, "  %3d | %-17s | %-31s | %s\n",
                      e.id, e.key, e.displayName, e.notes);
        out << line;
    }
    return out.str();
}

bool writeHudElementsCatalogFile(const std::string& path) {
    return writeFileText(path, formatHudElementsCatalogText());
}

int32_t hudContainerParentForId(int32_t id) {
    // Verified 1.0.2.1 non-root container hierarchy in g_HudVisibilityTree (0x078AEED0):
    //   3  -> odd currency readouts (5, 7, 9, 11, 13, 15, 17, 19, 21)
    //   4  -> paired even currency slots (6, 8, 10, 12, 14, 16, 18, 20, 22)
    //   38 -> weapon & ammo (1, 2)
    //   40 -> 41
    //   42 -> 44
    //   59 -> player meters (60, 62, 63, 64)
    //   68 -> vehicle readout (31)
    //   78 -> 77
    if (id == 1 || id == 2) return 38;
    if (id >= 5 && id <= 21 && (id & 1) != 0) return 3;
    if (id >= 6 && id <= 22 && (id & 1) == 0) return 4;
    if (id == 31) return 68;
    if (id == 41) return 40;
    if (id == 44) return 42;
    if (id == 60 || id == 62 || id == 63 || id == 64) return 59;
    if (id == 77) return 78;
    return 0;
}

void computeHudOverrideTable(const std::vector<int32_t>& elementIds,
                             std::array<uint8_t, kHudCompCount>* outTable,
                             bool* outIncludesClock) {
    if (outTable) outTable->fill(0);
    bool hasClock = false;
    for (int32_t id : elementIds) {
        if (id <= 0 || id >= kHudCompCount) continue;
        if (id == kHudCompIdMinimapClock || id == kHudCompIdCornerClock) hasClock = true;
        if (!outTable) continue;

        uint8_t targetState = 0x4u;
        int32_t parentId = hudContainerParentForId(id);
        if (const HudElementCatalogEntry* e = findHudElementById(id)) {
            targetState = e->targetState;
            if (e->parentId > 0) parentId = e->parentId;
        }
        (*outTable)[size_t(id)] = targetState;
        // Unblock non-root container parents (3, 4, 38, 40, 42, 59, 68, 78) only when hidden,
        // without overriding an explicit direct rule on that same ID. Never touch ROOT (0).
        if (parentId > 0 && parentId < kHudCompCount && (*outTable)[size_t(parentId)] == 0) {
            (*outTable)[size_t(parentId)] = uint8_t(kHudRuleParentUnblockFlag | 0x4u);
        }
    }
    if (outIncludesClock) *outIncludesClock = hasClock;
}

JsonValue PermanentHudConfig::toJson() const {
    JsonValue root = JsonValue::makeObject();
    JsonValue arr = JsonValue::makeArray();
    for (int32_t id : elementIds) {
        if (const HudElementCatalogEntry* e = findHudElementById(id)) {
            arr.push(JsonValue::makeString(e->key));
        } else {
            arr.push(JsonValue::makeInt(id));
        }
    }
    root.set("elements", std::move(arr));
    return root;
}

bool PermanentHudConfig::fromJson(const JsonValue& root, std::string* warn, bool* outMissingKeys) {
    if (outMissingKeys) *outMissingKeys = false;
    if (!root.isObject()) {
        if (warn) *warn = "permanent_hud_elements config root is not a JSON object";
        return false;
    }
    const JsonValue* arr = root.find("elements");
    if (!arr || !arr->isArray()) {
        if (outMissingKeys) *outMissingKeys = true;
        return true;
    }
    std::vector<int32_t> parsed;
    for (const JsonValue& item : arr->asArray()) {
        int32_t id = -1;
        if (parseHudElementSelector(item, &id)) {
            if (std::find(parsed.begin(), parsed.end(), id) == parsed.end()) {
                parsed.push_back(id);
            }
        } else if (warn) {
            *warn = "skipped unrecognized entry in permanent_hud_elements.elements";
        }
    }
    elementIds = std::move(parsed);
    return true;
}

std::string PermanentHudConfig::serialize() const {
    std::ostringstream out;
    out << "// leaveret's QoL - Permanent HUD Elements Configuration (live hot-reloads on save)\n"
        << "{\n"
        << "  // HUD elements to keep permanently visible during normal gameplay.\n"
        << "  // Accepts key names or numeric IDs from elements.txt (e.g. \"minimap_clock\", 116, \"compass\", \"health\").\n"
        << "  // Default: [\"minimap_clock\"] (keeps only the minimap clock visible whenever the minimap is shown).\n"
        << "  \"elements\": [";
    if (!elementIds.empty()) {
        out << "\n";
        for (size_t i = 0; i < elementIds.size(); ++i) {
            const int32_t id = elementIds[i];
            out << "    ";
            if (const HudElementCatalogEntry* e = findHudElementById(id)) {
                out << JsonValue::makeString(e->key).dump(0);
            } else {
                out << id;
            }
            if (i + 1 < elementIds.size()) out << ",";
            out << "\n";
        }
        out << "  ";
    }
    out << "]\n"
        << "}\n";
    return out.str();
}

bool PermanentHudConfig::deserialize(const std::string& text, std::string* err, bool* outMissingKeys) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    bool missing = false;
    if (!fromJson(root, err, &missing)) return false;
    const bool hasComments = (text.find("//") != std::string::npos || text.find("/*") != std::string::npos);
    if (outMissingKeys) *outMissingKeys = missing || !hasComments;
    return true;
}

bool PermanentHudConfig::loadFromFile(const std::string& path, std::string* err, bool* outMissingKeys) {
    std::string text;
    if (!readFileText(path, &text, err)) return false;
    return deserialize(text, err, outMissingKeys);
}

bool PermanentHudConfig::saveToFile(const std::string& path) const {
    return writeFileText(path, serialize());
}

bool matchesHudVisEvalSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kHudVisEvalSignature.size()) return false;
    return std::memcmp(bytes, kHudVisEvalSignature.data(), kHudVisEvalSignature.size()) == 0;
}

bool matchesUpdateRevealClockSignature(const uint8_t* bytes, size_t len) {
    if (!bytes || len < kUpdateRevealClockSignature.size()) return false;
    return std::memcmp(bytes, kUpdateRevealClockSignature.data(), kUpdateRevealClockSignature.size()) == 0;
}

bool isHudCtxActiveInSortedTable(const HudCtxTableEntry* entries, size_t count, uint32_t hash) {
    if (!entries || count == 0) return false;
    size_t lo = 0;
    size_t hi = count;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (entries[mid].hash < hash) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < count && entries[lo].hash == hash && entries[lo].refCount != 0;
}

#ifdef _WIN32
namespace {

using HudVisEvalFn = void(__fastcall*)(void* node, void* ctx);
using UpdateRevealClockFn = void(__fastcall*)(void* clockModel);

HudVisEvalFn g_origHudVisEval = nullptr;
std::atomic<bool> g_hudForceActive{false};
std::atomic<uint8_t> g_hudOverrideTable[kHudCompCount];
std::atomic<bool> g_hudSeenOnce{false};
std::atomic<bool> g_hudSeenPendingLog{false};
std::atomic<int32_t> g_hudFirstSeenId{-1};
std::atomic<uint32_t> g_hudFirstStockState{0};
std::atomic<uint32_t> g_hudFirstAppliedState{0};

bool safeReadBytesHud(uintptr_t addr, uint8_t* out, size_t len) {
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool queryHudSuppressedSeh(uintptr_t hudCtxMgrPtrAddr) {
    if (hudCtxMgrPtrAddr < 0x10000) return true;
    __try {
        const uintptr_t mgr = *reinterpret_cast<const uintptr_t*>(hudCtxMgrPtrAddr);
        if (mgr < 0x10000 || (mgr & 0x7u) != 0) return true;
        const uint8_t sorted = *reinterpret_cast<const uint8_t*>(mgr);
        const uintptr_t tblPtr = *reinterpret_cast<const uintptr_t*>(mgr + 0x08);
        const uint16_t tblCount = *reinterpret_cast<const uint16_t*>(mgr + 0x10);
        if (tblPtr < 0x10000 || tblCount == 0 || tblCount > 2048) return true;

        const auto* entries = reinterpret_cast<const HudCtxTableEntry*>(tblPtr);
        if (sorted != 0) {
            return isHudCtxActiveInSortedTable(entries, tblCount, kHudCtxHideAllHash) ||
                   isHudCtxActiveInSortedTable(entries, tblCount, kHudCtxHideMinimapHash);
        }
        for (size_t i = 0; i < tblCount; ++i) {
            if ((entries[i].hash == kHudCtxHideAllHash || entries[i].hash == kHudCtxHideMinimapHash) &&
                entries[i].refCount != 0) {
                return true;
            }
        }
        return false;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return true;
    }
}

void callRefreshClockSeh(uintptr_t clockModelPtrAddr, uintptr_t updateClockFnAddr) {
    if (clockModelPtrAddr < 0x10000 || updateClockFnAddr < 0x10000) return;
    __try {
        void* model = *reinterpret_cast<void* const*>(clockModelPtrAddr);
        if (!model || uintptr_t(model) < 0x10000) return;
        auto fn = reinterpret_cast<UpdateRevealClockFn>(updateClockFnAddr);
        fn(model);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

void __fastcall hookHudVisEval(void* node, void* ctx) {
    if (g_origHudVisEval) {
        g_origHudVisEval(node, ctx);
    }
    if (!node || !g_hudForceActive.load(std::memory_order_acquire)) return;

    const uintptr_t np = reinterpret_cast<uintptr_t>(node);
    const int32_t compId = *reinterpret_cast<const int32_t*>(np + 0x0C);
    if (compId <= 0 || compId >= kHudCompCount) return;

    const uint8_t rule = g_hudOverrideTable[compId].load(std::memory_order_relaxed);
    if (rule == 0) return;

    auto* evalState = reinterpret_cast<uint32_t*>(np + 0x04);
    const uint32_t stock = *evalState;
    if ((rule & kHudRuleParentUnblockFlag) != 0) {
        if ((stock & 0x0Au) != 0) {
            *evalState = uint32_t(rule & 0x7Fu);
        }
        return;
    }

    const uint32_t desired = uint32_t(rule);
    *evalState = desired;

    if (!g_hudSeenOnce.exchange(true, std::memory_order_acq_rel)) {
        g_hudFirstSeenId.store(compId, std::memory_order_relaxed);
        g_hudFirstStockState.store(stock, std::memory_order_relaxed);
        g_hudFirstAppliedState.store(desired, std::memory_order_relaxed);
        g_hudSeenPendingLog.store(true, std::memory_order_release);
    }
}

void* allocExecutableNearHud(uintptr_t targetAddr) {
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const uintptr_t gran = si.dwAllocationGranularity ? uintptr_t(si.dwAllocationGranularity) : 0x10000ull;
    const uintptr_t minAddr =
        (targetAddr > 0x70000000ull) ? ((targetAddr - 0x70000000ull) & ~(gran - 1)) : gran;
    const uintptr_t maxAddr = targetAddr + 0x70000000ull;

    for (uintptr_t probe = (targetAddr & ~(gran - 1)) + gran; probe < maxAddr;) {
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<void*>(probe), &mbi, sizeof mbi)) break;
        if (mbi.State == MEM_FREE && mbi.RegionSize >= 0x1000) {
            const uintptr_t aligned = (uintptr_t(mbi.BaseAddress) + gran - 1) & ~(gran - 1);
            if (aligned >= uintptr_t(mbi.BaseAddress) &&
                aligned + 0x1000 <= uintptr_t(mbi.BaseAddress) + mbi.RegionSize) {
                if (void* p = VirtualAlloc(reinterpret_cast<void*>(aligned), 0x1000,
                                           MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
                    return p;
                }
            }
        }
        const uintptr_t next = uintptr_t(mbi.BaseAddress) + mbi.RegionSize;
        if (next <= probe) break;
        probe = (next + gran - 1) & ~(gran - 1);
    }

    for (uintptr_t probe = (targetAddr & ~(gran - 1)); probe > minAddr + gran;) {
        probe -= gran;
        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<void*>(probe), &mbi, sizeof mbi)) break;
        if (mbi.State == MEM_FREE && mbi.RegionSize >= 0x1000) {
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(probe), 0x1000,
                                       MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE)) {
                return p;
            }
        }
        const uintptr_t base = uintptr_t(mbi.BaseAddress);
        if (base < probe) probe = base & ~(gran - 1);
    }
    return nullptr;
}

}  // namespace

bool PermanentHudController::install(uintptr_t gameBase, std::string* outStatus) {
    if (m_installed) return true;
    if (gameBase < 0x10000) {
        if (outStatus) *outStatus = "invalid game base (getGameBase unavailable)";
        return false;
    }

    const uintptr_t fnAddr = gameBase + uintptr_t(kHudVisUpdateFnRva);
    const uintptr_t siteAddr = gameBase + uintptr_t(kHudVisEvalCallSiteRva);
    const uintptr_t targetAddr = gameBase + uintptr_t(kHudVisEvalTargetRva);
    const uintptr_t updClockAddr = gameBase + uintptr_t(kUpdateRevealClockRva);

    uint8_t sigBuf[kHudVisEvalSignature.size()] = {};
    if (!safeReadBytesHud(fnAddr, sigBuf, sizeof sigBuf) ||
        !matchesHudVisEvalSignature(sigBuf, sizeof sigBuf)) {
        if (outStatus) *outStatus = "HUD visibility call-site signature mismatch (no hook installed)";
        return false;
    }

    uint8_t clkSig[kUpdateRevealClockSignature.size()] = {};
    m_clockRefreshVerified =
        safeReadBytesHud(updClockAddr, clkSig, sizeof clkSig) &&
        matchesUpdateRevealClockSignature(clkSig, sizeof clkSig);

    void* stubPage = allocExecutableNearHud(siteAddr);
    if (!stubPage) {
        if (outStatus) *outStatus = "could not allocate near-base hook stub page";
        return false;
    }

    auto* stub = static_cast<uint8_t*>(stubPage);
    stub[0] = 0xFF;
    stub[1] = 0x25;
    stub[2] = 0x00;
    stub[3] = 0x00;
    stub[4] = 0x00;
    stub[5] = 0x00;
    const uint64_t hookPtr = reinterpret_cast<uint64_t>(&hookHudVisEval);
    std::memcpy(stub + 6, &hookPtr, 8);

    uint8_t patchCall[5] = {};
    if (!encodeRel32Call5(patchCall, uint64_t(siteAddr), uint64_t(reinterpret_cast<uintptr_t>(stubPage)))) {
        VirtualFree(stubPage, 0, MEM_RELEASE);
        if (outStatus) *outStatus = "stub page out of rel32 call range";
        return false;
    }

    g_origHudVisEval = reinterpret_cast<HudVisEvalFn>(targetAddr);
    g_hudForceActive.store(false, std::memory_order_release);
    g_hudSeenOnce.store(false, std::memory_order_release);
    g_hudSeenPendingLog.store(false, std::memory_order_release);

    DWORD oldProt = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(siteAddr), 5, PAGE_EXECUTE_READWRITE, &oldProt)) {
        VirtualFree(stubPage, 0, MEM_RELEASE);
        if (outStatus) *outStatus = "VirtualProtect failed at HUD visibility call site";
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(siteAddr), patchCall, 5);
    VirtualProtect(reinterpret_cast<void*>(siteAddr), 5, oldProt, &oldProt);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(siteAddr), 5);

    m_hudCtxMgrPtrAddr = gameBase + uintptr_t(kHudCtxMgrPtrRva);
    m_clockModelPtrAddr = gameBase + uintptr_t(kClockDataModelPtrRva);
    m_updateClockFnAddr = m_clockRefreshVerified ? updClockAddr : 0;
    m_callSiteAddr = siteAddr;
    m_stubPage = stubPage;
    m_installed = true;

    if (outStatus) {
        char buf[192];
        std::snprintf(buf, sizeof buf,
                      "installed 5-byte HUD visibility hook @+0x%llX (%s)",
                      static_cast<unsigned long long>(kHudVisEvalCallSiteRva),
                      m_clockRefreshVerified ? "live clock refresh ready" : "no clock refresh");
        *outStatus = buf;
    }
    return true;
}

void PermanentHudController::uninstall() {
    g_hudForceActive.store(false, std::memory_order_release);
    for (int i = 0; i < kHudCompCount; ++i) {
        g_hudOverrideTable[i].store(0, std::memory_order_relaxed);
    }
    if (!m_installed) return;

    if (m_callSiteAddr >= 0x10000) {
        DWORD oldProt = 0;
        if (VirtualProtect(reinterpret_cast<void*>(m_callSiteAddr), 5, PAGE_EXECUTE_READWRITE, &oldProt)) {
            std::memcpy(reinterpret_cast<void*>(m_callSiteAddr), kHudVisEvalOrigCall.data(), 5);
            VirtualProtect(reinterpret_cast<void*>(m_callSiteAddr), 5, oldProt, &oldProt);
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(m_callSiteAddr), 5);
        }
    }
    if (m_stubPage) {
        VirtualFree(m_stubPage, 0, MEM_RELEASE);
        m_stubPage = nullptr;
    }
    m_installed = false;
    m_clockRefreshVerified = false;
    m_includesClock = false;
    m_hasSelectedElements = false;
    m_hudCtxMgrPtrAddr = 0;
    m_clockModelPtrAddr = 0;
    m_updateClockFnAddr = 0;
    m_callSiteAddr = 0;
    g_origHudVisEval = nullptr;
}

void PermanentHudController::applySettings(bool enabled, const PermanentHudConfig& cfg) {
    std::array<uint8_t, kHudCompCount> table{};
    bool hasClock = false;
    computeHudOverrideTable(cfg.elementIds, &table, &hasClock);

    m_includesClock = hasClock;
    m_hasSelectedElements = !cfg.elementIds.empty();
    for (int i = 0; i < kHudCompCount; ++i) {
        g_hudOverrideTable[i].store(table[size_t(i)], std::memory_order_relaxed);
    }
    if (!enabled || !m_hasSelectedElements) {
        g_hudForceActive.store(false, std::memory_order_release);
    }
}

bool PermanentHudController::takeFirstSeenLog(std::string* out) {
    if (!g_hudSeenPendingLog.exchange(false, std::memory_order_acq_rel)) return false;
    if (out) {
        const int32_t id = g_hudFirstSeenId.load(std::memory_order_relaxed);
        const HudElementCatalogEntry* e = findHudElementById(id);
        char buf[192];
        std::snprintf(buf, sizeof buf,
                      "Permanent HUD Elements: active (first applied #%d %s: stock state=0x%X -> 0x%X)",
                      id, e ? e->key : "custom",
                      g_hudFirstStockState.load(std::memory_order_relaxed),
                      g_hudFirstAppliedState.load(std::memory_order_relaxed));
        *out = buf;
    }
    return true;
}

bool PermanentHudController::isHudSuppressedSafe() const {
    return queryHudSuppressedSeh(m_hudCtxMgrPtrAddr);
}

void PermanentHudController::refreshClockSnapshotSafe() {
    if (m_clockRefreshVerified) {
        callRefreshClockSeh(m_clockModelPtrAddr, m_updateClockFnAddr);
    }
}

void PermanentHudController::sync(bool enabled, bool allowInCurrentUi) {
    if (!m_installed) return;
    const bool wantActive = enabled && m_hasSelectedElements && allowInCurrentUi && !isHudSuppressedSafe();
    if (wantActive && m_includesClock) {
        refreshClockSnapshotSafe();
    }
    g_hudForceActive.store(wantActive, std::memory_order_release);
}
#endif

}  // namespace lqol
