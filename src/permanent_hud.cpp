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

// Verified GTA VI (build 1.0.2.1) eUiVisibilitySlot names (107/125 exact case-sensitive JOAAT32 matches
// against g_UiVisibilitySlotEnumValues at RVA 0x062EBB70 and data.rpf/data/ui/ui_content.rpf XMLs).
// nullptr means the enum hash in 1.0.2.1 has not yet been resolved to a literal string.
constexpr const char* kOfficialSlotNames[kHudCompCount] = {
    "UI_VISIBILITY_SLOT_ROOT",                                     // 0
    "UI_VISIBILITY_SLOT_ACTIVE_WEAPON",                            // 1
    "UI_VISIBILITY_SLOT_AMMO",                                     // 2
    "UI_VISIBILITY_SLOT_CASH_PARENT",                              // 3
    "UI_VISIBILITY_SLOT_CASH_TOPMOST_PARENT",                      // 4
    "UI_VISIBILITY_SLOT_CASH",                                     // 5
    "UI_VISIBILITY_SLOT_CASH_TOPMOST",                             // 6
    "UI_VISIBILITY_SLOT_CASH_BANKED",                              // 7
    "UI_VISIBILITY_SLOT_CASH_BANKED_TOPMOST",                      // 8
    "UI_VISIBILITY_SLOT_CASH_LOOTED",                              // 9
    "UI_VISIBILITY_SLOT_CASH_LOOTED_TOPMOST",                      // 10
    "UI_VISIBILITY_SLOT_CASH_TRACK_TOKEN",                         // 11
    "UI_VISIBILITY_SLOT_CASH_TRACK_TOKEN_TOPMOST",                 // 12
    "UI_VISIBILITY_SLOT_CASH_STASH",                               // 13
    "UI_VISIBILITY_SLOT_CASH_STASH_TOPMOST",                       // 14
    "UI_VISIBILITY_SLOT_CASH_STRIPCLUB",                           // 15
    "UI_VISIBILITY_SLOT_CASH_STRIPCLUB_TOPMOST",                   // 16
    "UI_VISIBILITY_SLOT_CASH_ROBBERY",                             // 17
    "UI_VISIBILITY_SLOT_CASH_ROBBERY_TOPMOST",                     // 18
    "UI_VISIBILITY_SLOT_CASH_NIGHTCLUB",                           // 19
    "UI_VISIBILITY_SLOT_CASH_NIGHTCLUB_TOPMOST",                   // 20
    "UI_VISIBILITY_SLOT_CASH_SOCIAL_MEDIA",                        // 21
    "UI_VISIBILITY_SLOT_CASH_SOCIAL_MEDIA_TOPMOST",                // 22
    "UI_VISIBILITY_SLOT_FEED_CINEMATIC_TICKER",                    // 23
    "UI_VISIBILITY_SLOT_FEED_HELP",                                // 24
    "UI_VISIBILITY_SLOT_FEED_LOCATION",                            // 25
    "UI_VISIBILITY_SLOT_FEED_MISSION",                             // 26
    "UI_VISIBILITY_SLOT_FEED_SUBTITLES",                           // 27
    "UI_VISIBILITY_SLOT_FEED_TICKER",                              // 28
    "UI_VISIBILITY_SLOT_FEED_TOAST",                               // 29
    "UI_VISIBILITY_SLOT_FEED_TRANSACTION",                         // 30
    "UI_VISIBILITY_SLOT_FEED_TRANSPORTATION",                      // 31
    "UI_VISIBILITY_SLOT_FEED_SCORETIMER_MESSAGE",                  // 32
    "UI_VISIBILITY_SLOT_FEED_AREA_NAME",                           // 33
    "UI_VISIBILITY_SLOT_RADAR",                                    // 34
    "UI_VISIBILITY_SLOT_POINTS_OF_INTEREST",                       // 35
    "UI_VISIBILITY_SLOT_RETICLE",                                  // 36
    "UI_VISIBILITY_SLOT_WANTED",                                   // 37
    "UI_VISIBILITY_SLOT_WEAPON_AND_AMMO",                          // 38
    "UI_VISIBILITY_SLOT_SCORETIMER",                               // 39
    nullptr,                                                       // 40 (0x11C4E7B6, container -> 41)
    nullptr,                                                       // 41 (0xF86C2286, child of 40)
    "UI_VISIBILITY_SLOT_OBJECTIVE",                                // 42
    "UI_VISIBILITY_SLOT_OBJECTIVE_MAP",                            // 43
    "UI_VISIBILITY_SLOT_CACHED_OBJECTIVE",                         // 44
    "UI_VISIBILITY_SLOT_FEED_LHM_TOAST",                           // 45
    "UI_VISIBILITY_SLOT_QUICK_SELECT",                             // 46
    "UI_VISIBILITY_SLOT_FEED_SHARD",                               // 47
    "UI_VISIBILITY_SLOT_FEED_RETICLE",                             // 48
    "UI_VISIBILITY_SLOT_TOP_RIGHT_SCORES_STACK",                   // 49
    "UI_VISIBILITY_SLOT_PLAYER_CAMERA_MODE_UI",                    // 50
    "UI_VISIBILITY_SLOT_HELPER_TEXT",                              // 51
    "UI_VISIBILITY_SLOT_FEED_MISSION_NAME",                        // 52
    "UI_VISIBILITY_SLOT_TOP_DRAW_CASH",                            // 53
    "UI_VISIBILITY_SLOT_MP_GENERIC_HUD",                           // 54
    "UI_VISIBILITY_SLOT_HUD_MODULAR_BOTTOM_RIGHT_TIMERS",          // 55
    "UI_VISIBILITY_SLOT_MINI_SCOREBOARD",                          // 56
    "UI_VISIBILITY_SLOT_RADAR_FORCESHOW_WARNING",                  // 57
    nullptr,                                                       // 58 (0x809B91A5, unused in tree)
    "UI_VISIBILITY_SLOT_PLAYER_STATUS",                            // 59
    "UI_VISIBILITY_SLOT_PLAYER_SPECIAL_ABILITY",                   // 60
    "UI_VISIBILITY_SLOT_CELLPHONE",                                // 61
    "UI_VISIBILITY_SLOT_PLAYER_HEALTH",                            // 62
    "UI_VISIBILITY_SLOT_PLAYER_STAMINA",                           // 63
    "UI_VISIBILITY_SLOT_PLAYER_ARMOR",                             // 64
    "UI_VISIBILITY_SLOT_NOTIFICATION_CENTER",                      // 65
    "UI_VISIBILITY_SLOT_NOTIFICATION_CENTER_SIMPLE",               // 66
    nullptr,                                                       // 67 (0x2B9CDE9D, unused in tree)
    "UI_VISIBILITY_SLOT_PLAYER_VEHICLE",                           // 68
    "UI_VISIBILITY_SLOT_CHARACTER_SWITCH",                         // 69
    nullptr,                                                       // 70 (0xF667CA72, unused in tree)
    "UI_VISIBILITY_SLOT_RACE_COUNTDOWN",                           // 71
    nullptr,                                                       // 72 (0xFB0A4026, unused in tree)
    nullptr,                                                       // 73 (0xC68B08DE, unused in tree)
    nullptr,                                                       // 74 (0x41C39386, unused in tree)
    nullptr,                                                       // 75 (0x538F270B, unused in tree)
    "UI_VISIBILITY_SLOT_NOTIFICATION_BAR",                         // 76
    "UI_VISIBILITY_SLOT_IN_WORLD_INPUT_HINTS",                     // 77
    "UI_VISIBILITY_SLOT_IN_WORLD_INPUT_HINTS_AND_PROMPT_PICKER",   // 78
    "UI_VISIBILITY_SLOT_QUICK_NAV_PROMPT",                         // 79
    "UI_VISIBILITY_SLOT_WASTED_BUSTED_FAILED",                     // 80
    "UI_VISIBILITY_SLOT_WASTED_BUSTED_FAILED_UNDER_FADE",          // 81
    "UI_VISIBILITY_SLOT_FEED_TASK",                                // 82
    nullptr,                                                       // 83 (0xA3AF1A5F)
    "UI_VISIBILITY_SLOT_PLAYER_VEHICLE_FUEL",                      // 84
    "UI_VISIBILITY_SLOT_HUD_MODULAR",                              // 85
    "UI_VISIBILITY_SLOT_HUD_MODULAR_TOP_CENTRAL_ELEMENTS",         // 86
    "UI_VISIBILITY_SLOT_PLAYER_OXYGEN",                            // 87
    "UI_VISIBILITY_SLOT_COMPASS",                                  // 88
    "UI_VISIBILITY_SLOT_CENTRAL_FEED_MESSAGE",                     // 89
    nullptr,                                                       // 90 (0x7DC9413A, unused in tree)
    nullptr,                                                       // 91 (0x7569F654, unused in tree)
    "UI_VISIBILITY_SLOT_DIRECTION_INDICATOR",                      // 92
    "UI_VISIBILITY_SLOT_PLAYER_MENU",                              // 93
    nullptr,                                                       // 94 (0x9B7C658A, unused in tree)
    nullptr,                                                       // 95 (0x2F2ED8B2, unused in tree)
    "UI_VISIBILITY_SLOT_PLAYER_HEAT_INFO",                         // 96
    nullptr,                                                       // 97 (0x5098A0AF)
    "UI_VISIBILITY_SLOT_THREAT_RING",                              // 98
    "UI_VISIBILITY_SLOT_HUD_MICROGAMES",                           // 99
    "UI_VISIBILITY_SLOT_CCTV_INDICATOR",                           // 100
    "UI_VISIBILITY_SLOT_MISSION_COMPLETE_STINGER",                 // 101
    nullptr,                                                       // 102 (0x73FE80A4, unused in tree)
    "UI_VISIBILITY_SLOT_PARACHUTE_INDICATOR",                      // 103
    nullptr,                                                       // 104 (0x1604AE55, unused in tree)
    nullptr,                                                       // 105 (0x54D09F1A, unused in tree)
    "UI_VISIBILITY_SLOT_ACTIVITY_HUB_STAT_INFO_PANEL",             // 106
    "UI_VISIBILITY_SLOT_PICKER_STAT_INFO_PANEL",                   // 107
    "UI_VISIBILITY_SLOT_END_SCREEN_HELP_TEXT",                     // 108
    "UI_VISIBILITY_SLOT_HUD_STAT_INFO_PANEL",                      // 109
    "UI_VISIBILITY_SLOT_BUSY_SPINNER",                             // 110
    "UI_VISIBILITY_SLOT_HUD_POI_TOOLTIP_CARD",                     // 111
    "UI_VISIBILITY_SLOT_STICKY_TOOLTIP_CARD",                      // 112
    "UI_VISIBILITY_SLOT_FEED_MISSION_SPACER",                      // 113
    "UI_VISIBILITY_SLOT_AI_ASSISTANT",                             // 114
    "UI_VISIBILITY_SLOT_SOCIAL_MEDIA_LIVE_STREAM",                 // 115
    "UI_VISIBILITY_SLOT_RADAR_CLOCK",                              // 116
    "UI_VISIBILITY_SLOT_MAP_CLOCK",                                // 117
    "UI_VISIBILITY_SLOT_MAP_WANTED",                               // 118
    "UI_VISIBILITY_SLOT_MAP_PLAYER_HEAT_INFO",                     // 119
    "UI_VISIBILITY_SLOT_MAP_CASH",                                 // 120
    "UI_VISIBILITY_SLOT_MAP_CASH_BANKED",                          // 121
    "UI_VISIBILITY_SLOT_MAP_CASH_LOOTED",                          // 122
    "UI_VISIBILITY_SLOT_PERSISTENT_CENTER_DOT",                    // 123
    "UI_VISIBILITY_SLOT_ARCADE_MENUS",                             // 124
};

constexpr HudElementCatalogEntry kCatalog[] = {
    // Clocks & Navigation
    {116, 0,  0x1u, "Clocks & Navigation", "minimap_clock",       "Minimap Clock",                 "UI_VISIBILITY_SLOT_RADAR_CLOCK",            "Clock above the minimap (hides automatically when Dynamic Minimap is hidden)"},
    {76,  0,  0x4u, "Clocks & Navigation", "corner_clock",        "Bottom-Right Clock / Bar",      "UI_VISIBILITY_SLOT_NOTIFICATION_BAR",       "Standalone bottom-right clock & notification bar (visible even when HUD/minimap is hidden)"},
    {34,  0,  0x4u, "Clocks & Navigation", "minimap",             "Minimap / Radar",               "UI_VISIBILITY_SLOT_RADAR",                  "Keeps the minimap permanently visible even with Dynamic Minimap enabled"},
    {88,  0,  0x4u, "Clocks & Navigation", "compass",             "Top Compass",                   "UI_VISIBILITY_SLOT_COMPASS",                "Top-center compass bar"},
    {92,  0,  0x4u, "Clocks & Navigation", "direction_indicator", "Direction Indicator",           "UI_VISIBILITY_SLOT_DIRECTION_INDICATOR",    "Directional objective/waypoint indicator"},
    {33,  0,  0x4u, "Clocks & Navigation", "area_name",           "Area Name",                     "UI_VISIBILITY_SLOT_FEED_AREA_NAME",         "District / area name banner"},
    {25,  0,  0x4u, "Clocks & Navigation", "location_feed",       "Location Feed",                 "UI_VISIBILITY_SLOT_FEED_LOCATION",          "Street / location readout"},

    // Player Status
    {62,  59, 0x4u, "Player Status",       "health",              "Health Bar",                    "UI_VISIBILITY_SLOT_PLAYER_HEALTH",          "Top-left player health bar"},
    {63,  59, 0x4u, "Player Status",       "stamina",             "Stamina Bar",                   "UI_VISIBILITY_SLOT_PLAYER_STAMINA",         "Top-left player stamina bar"},
    {60,  59, 0x4u, "Player Status",       "focus",               "Focus / Special Bar",           "UI_VISIBILITY_SLOT_PLAYER_SPECIAL_ABILITY", "Top-left player focus / special ability bar"},
    {64,  59, 0x4u, "Player Status",       "armor",               "Armor Bar",                     "UI_VISIBILITY_SLOT_PLAYER_ARMOR",           "Top-left player body armor bar"},
    {87,  0,  0x4u, "Player Status",       "oxygen",              "Oxygen / Lung Capacity",        "UI_VISIBILITY_SLOT_PLAYER_OXYGEN",          "Underwater breath / lung capacity bar"},
    {69,  0,  0x4u, "Player Status",       "character_switch",    "Character Switch / Profile",    "UI_VISIBILITY_SLOT_CHARACTER_SWITCH",       "Character switch, relationship & criminal profile readout (alias: character_profile)"},

    // Cash & Currencies
    {5,   3,  0x4u, "Cash & Currencies",   "pocket_cash",         "Pocket Cash",                   "UI_VISIBILITY_SLOT_CASH",                   "Top-right cash on hand"},
    {7,   3,  0x4u, "Cash & Currencies",   "buckme_cash",         "BuckMe / Banked Cash",          "UI_VISIBILITY_SLOT_CASH_BANKED",            "Top-right BuckMe banked account balance"},
    {9,   3,  0x4u, "Cash & Currencies",   "looted_cash",         "Looted Cash",                   "UI_VISIBILITY_SLOT_CASH_LOOTED",            "Top-right looted cash readout"},
    {13,  3,  0x4u, "Cash & Currencies",   "stash_cash",          "Stash Cash",                    "UI_VISIBILITY_SLOT_CASH_STASH",             "Top-right safehouse stash cash balance"},
    {11,  3,  0x4u, "Cash & Currencies",   "track_token_cash",    "Track Tokens",                  "UI_VISIBILITY_SLOT_CASH_TRACK_TOKEN",       "Top-right race/track token counter"},
    {15,  3,  0x4u, "Cash & Currencies",   "stripclub_cash",      "Strip Club Cash",               "UI_VISIBILITY_SLOT_CASH_STRIPCLUB",         "Top-right strip club balance"},
    {17,  3,  0x4u, "Cash & Currencies",   "robbery_cash",        "Robbery Cash",                  "UI_VISIBILITY_SLOT_CASH_ROBBERY",           "Top-right robbery loot counter"},
    {19,  3,  0x4u, "Cash & Currencies",   "nightclub_cash",      "Nightclub Cash",                "UI_VISIBILITY_SLOT_CASH_NIGHTCLUB",         "Top-right nightclub vinyl/record balance (alias: record_currency)"},
    {21,  3,  0x4u, "Cash & Currencies",   "social_media_cash",   "Social Media Followers",        "UI_VISIBILITY_SLOT_CASH_SOCIAL_MEDIA",      "Top-right social media gold heart counter (alias: heart_currency)"},

    // Combat & Wanted
    {1,   38, 0x4u, "Combat & Wanted",     "weapon",              "Equipped Weapon",               "UI_VISIBILITY_SLOT_ACTIVE_WEAPON",          "Current or last equipped weapon display"},
    {2,   38, 0x4u, "Combat & Wanted",     "ammo",                "Weapon Ammo",                   "UI_VISIBILITY_SLOT_AMMO",                   "Current or last equipped weapon ammo counter"},
    {36,  0,  0x4u, "Combat & Wanted",     "reticle",             "Weapon Reticle",                "UI_VISIBILITY_SLOT_RETICLE",                "Weapon aiming reticle / crosshair"},
    {123, 0,  0x4u, "Combat & Wanted",     "center_dot",          "Persistent Center Dot",         "UI_VISIBILITY_SLOT_PERSISTENT_CENTER_DOT",  "Permanent center-screen aim dot"},
    {37,  0,  0x4u, "Combat & Wanted",     "wanted",              "Wanted Stars",                  "UI_VISIBILITY_SLOT_WANTED",                 "Police wanted stars readout"},
    {96,  0,  0x4u, "Combat & Wanted",     "heat_info",           "Player Heat Info",              "UI_VISIBILITY_SLOT_PLAYER_HEAT_INFO",       "Law enforcement heat status indicators"},
    {98,  0,  0x4u, "Combat & Wanted",     "threat_ring",         "Threat Ring",                   "UI_VISIBILITY_SLOT_THREAT_RING",            "Directional threat / alert ring"},

    // Vehicle & Transport
    {31,  68, 0x4u, "Vehicle & Transport", "vehicle_info",        "Vehicle Status & Name",         "UI_VISIBILITY_SLOT_FEED_TRANSPORTATION",    "Vehicle name, fuel, engine damage, and nitro boost readout"},
    {84,  0,  0x4u, "Vehicle & Transport", "vehicle_fuel",        "Vehicle Fuel Gauge",            "UI_VISIBILITY_SLOT_PLAYER_VEHICLE_FUEL",    "Standalone vehicle fuel readout"},
    {103, 0,  0x4u, "Vehicle & Transport", "parachute",           "Parachute Indicator",           "UI_VISIBILITY_SLOT_PARACHUTE_INDICATOR",    "Parachute HUD icon"},

    // Feeds & Misc
    {42,  0,  0x4u, "Feeds & Misc",        "objective",           "Mission Objective",             "UI_VISIBILITY_SLOT_OBJECTIVE",              "Active mission objective text"},
    {61,  0,  0x4u, "Feeds & Misc",        "cellphone",           "Cellphone HUD",                 "UI_VISIBILITY_SLOT_CELLPHONE",              "In-world cellphone HUD slot"},
    {100, 0,  0x4u, "Feeds & Misc",        "cctv_indicator",      "CCTV Indicator",                "UI_VISIBILITY_SLOT_CCTV_INDICATOR",         "Security camera / CCTV detection indicator"},
    {114, 0,  0x4u, "Feeds & Misc",        "ai_assistant",        "AI Assistant HUD",              "UI_VISIBILITY_SLOT_AI_ASSISTANT",           "In-game AI assistant indicator"},
    {115, 0,  0x4u, "Feeds & Misc",        "live_stream",         "Social Media Live Stream",      "UI_VISIBILITY_SLOT_SOCIAL_MEDIA_LIVE_STREAM","Social media live stream overlay slot"},
    {117, 0,  0x4u, "Feeds & Misc",        "map_clock",           "Pause Map Clock",               "UI_VISIBILITY_SLOT_MAP_CLOCK",              "Clock readout on the Pause Map"},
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

const char* hudOfficialSlotName(int32_t id) {
    if (id < 0 || id >= kHudCompCount) return nullptr;
    return kOfficialSlotNames[id];
}

bool hudSlotInVisibilityTree(int32_t id) {
    if (id < 0 || id >= kHudCompCount) return false;
    // The 14 enum IDs verified absent from data.rpf/data/ui/loose/visibilityConditions.#mt in build 1.0.2.1.
    switch (id) {
        case 58: case 67: case 70: case 72: case 73: case 74: case 75:
        case 90: case 91: case 94: case 95: case 102: case 104: case 105:
            return false;
        default:
            return true;
    }
}

const HudElementCatalogEntry* findHudElementByKey(const std::string& key) {
    const std::string norm = normalizeToken(key);
    if (norm.empty()) return nullptr;
    for (const auto& e : kCatalog) {
        if (norm == e.key) return &e;
    }
    // Backward-compatible v2.6.0 keys and helpful aliases.
    if (norm == "clock" || norm == "hud_clock" || norm == "time" || norm == "radar_clock") return findHudElementById(116);
    if (norm == "bottom_right_clock" || norm == "standalone_clock" || norm == "notification_bar") return findHudElementById(76);
    if (norm == "character_profile" || norm == "profile" || norm == "relationship" || norm == "criminal_profile") return findHudElementById(69);
    if (norm == "radar") return findHudElementById(34);
    if (norm == "cash" || norm == "money") return findHudElementById(5);
    if (norm == "banked_cash" || norm == "cash_banked") return findHudElementById(7);
    if (norm == "record_currency" || norm == "cash_nightclub") return findHudElementById(19);
    if (norm == "heart_currency" || norm == "cash_social_media") return findHudElementById(21);
    if (norm == "vehicle" || norm == "car" || norm == "car_info" || norm == "feed_transportation") return findHudElementById(31);
    if (norm == "lung" || norm == "breath" || norm == "lung_capacity" || norm == "player_oxygen") return findHudElementById(87);
    if (norm == "player_armor" || norm == "body_armor") return findHudElementById(64);
    if (norm == "aim_dot" || norm == "persistent_center_dot") return findHudElementById(123);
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
        const std::string norm = normalizeToken(raw);
        if (!norm.empty()) {
            // Also accept any verified official UI_VISIBILITY_SLOT_* name (with or without prefix).
            const std::string stripped = (norm.rfind("ui_visibility_slot_", 0) == 0)
                                             ? norm.substr(19)
                                             : norm;
            for (int32_t id = 1; id < kHudCompCount; ++id) {
                if (!kOfficialSlotNames[id]) continue;
                const std::string slotNorm = normalizeToken(kOfficialSlotNames[id]);
                if (norm == slotNorm ||
                    (slotNorm.size() > 19 && stripped == slotNorm.substr(19))) {
                    *outId = id;
                    return true;
                }
            }
            // Also accept numeric string like "116".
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
        << "# Add any key name (quoted), official UI_VISIBILITY_SLOT_* name, or numeric ID (1..124)\n"
        << "# to the \"elements\" list in:\n"
        << "#   LeaveretsQoL\\permanent_hud_elements\\config.json\n"
        << "#\n"
        << "# Example:\n"
        << "#   \"elements\": [\"minimap_clock\", \"compass\", \"health\", \"armor\"]\n"
        << "#   \"elements\": [116, 88, 62, \"UI_VISIBILITY_SLOT_PLAYER_OXYGEN\"]\n"
        << "#\n"
        << "# Changes hot-reload live ~1.5 seconds after saving config.json.\n"
        << "#\n"
        << "# ======================================================================================\n"
        << "# PART 1: Recommended / Common HUD Elements\n"
        << "# ======================================================================================\n"
        << "#  ID | Key Name            | Element                    | Notes\n"
        << "# ----+---------------------+----------------------------+------------------------------------------------------------\n";

    const char* lastCat = nullptr;
    char line[512];
    for (const auto& e : kCatalog) {
        if (!lastCat || std::strcmp(lastCat, e.category) != 0) {
            lastCat = e.category;
            out << "\n# === " << e.category << " ===\n";
        }
        std::snprintf(line, sizeof line, "  %3d | %-19s | %-26s | %s\n",
                      e.id, e.key, e.displayName, e.notes);
        out << line;
    }

    out << "\n# ======================================================================================\n"
        << "# PART 2: Complete Verified GTA VI (1.0.2.1) UI_VISIBILITY_SLOT_* Table (IDs 1..124)\n"
        << "# ======================================================================================\n"
        << "# Extracted from g_UiVisibilitySlotEnumValues (RVA 0x062EBB70) & ui_content.rpf.\n"
        << "# Any verified slot name below can be pasted directly into config.json (case-insensitive).\n"
        << "#\n"
        << "#  ID | Parent | Tree   | Official Game Slot\n"
        << "# ----+--------+--------+--------------------------------------------------------------\n";

    for (int32_t id = 1; id < kHudCompCount; ++id) {
        const int32_t parent = hudContainerParentForId(id);
        const char* tree = hudSlotInVisibilityTree(id) ? "active" : "unused";
        const char* slot = kOfficialSlotNames[id] ? kOfficialSlotNames[id] : "(unnamed enum hash)";
        std::snprintf(line, sizeof line, "  %3d |   %3d  | %-6s | %s\n", id, parent, tree, slot);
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
        if (id == kHudCompIdMinimapClock || id == kHudCompIdCornerClock || id == kHudCompIdMapClock) hasClock = true;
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
        << "  // Default: [\"minimap_clock\", \"map_clock\"] (minimap clock in gameplay + clock on the Pause Map).\n"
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
        const char* label = e ? e->key : (hudOfficialSlotName(id) ? hudOfficialSlotName(id) : "custom");
        char buf[224];
        std::snprintf(buf, sizeof buf,
                      "Permanent HUD Elements: active (first applied #%d %s: stock state=0x%X -> 0x%X)",
                      id, label,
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
