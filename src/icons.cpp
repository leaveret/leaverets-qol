#include "icons.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace lqol {
namespace {

// Verified GTA VI (build 1.0.2.1) map blip icons:
//   - ID 0: Style's own default icon (no SET_BLIP_SPRITE override)
//   - IDs 1..56: Named icons verified in Kerosene / VISE 1.0.2.1 runtime dumps
//   - IDs 57..94: Additional live 1.0.2.1 runtime map icons observed in VISE game_ui_icons.luau
const IconCatalogEntry kIconCatalog[] = {
    // Style default
    {0, "Default", "Destination / Waypoint (Default)", "(style default)", 0x00000000u},

    // General & Pins
    {1, "General & Pins", "Wanted Star", "blip_wanted_star", 0x17CE5DE0u},
    {2, "General & Pins", "Secret", "blip_secret", 0x541FD688u},
    {3, "General & Pins", "Objective", "blip_objective", 0xDDFBA6ABu},
    {4, "General & Pins", "Target", "blip_npc_target", 0xBC57CCC5u},
    {5, "General & Pins", "Skull", "blip_emoji_skull", 0x75AA4B2Eu},
    {6, "General & Pins", "Dead / X", "blip_player_dead", 0x5306BA0Eu},
    {7, "General & Pins", "Lock", "blip_lock", 0x13184D2Bu},
    {8, "General & Pins", "Cash", "blip_cash", 0x84B5D2CCu},
    {9, "General & Pins", "Unknown Mission (?)", "blip_mission_unknown", 0x84BA40CCu},
    {10, "General & Pins", "Stranger", "blip_stranger_woken_up", 0xE103B763u},

    // Home & Safehouse
    {11, "Home & Safehouse", "House / Safehouse", "blip_house", 0x9386A142u},
    {12, "Home & Safehouse", "Garage", "blip_garage", 0x79B23F08u},
    {13, "Home & Safehouse", "Bed", "blip_ambient_bed", 0xB70DBA22u},
    {14, "Home & Safehouse", "Wardrobe", "blip_ambient_wardrobe", 0x0985827Fu},
    {15, "Home & Safehouse", "Fridge", "blip_ambient_fridge", 0x0688B84Fu},
    {16, "Home & Safehouse", "Bath", "blip_ambient_bath", 0x06A194F4u},

    // Shops & Services
    {17, "Shops & Services", "Bank", "blip_location_bank", 0x8A7166BCu},
    {18, "Shops & Services", "ATM", "blip_ambient_atm", 0xB3A91E6Du},
    {19, "Shops & Services", "Gun Store", "blip_store_gun", 0x66DB6F9Du},
    {20, "Shops & Services", "Gun Range", "blip_store_gun_range", 0x018AF01Du},
    {21, "Shops & Services", "Clothes Store", "blip_store_clothes", 0x3B82B0C7u},
    {22, "Shops & Services", "Shoe Store", "blip_store_shoe", 0x65FAEDADu},
    {23, "Shops & Services", "Barber", "blip_store_barber", 0x93B89D7Cu},
    {24, "Shops & Services", "Tattoo", "blip_store_tattoo", 0xB634C66Cu},
    {25, "Shops & Services", "Jewelry Store", "blip_store_jewelry", 0x9AF6BE37u},
    {26, "Shops & Services", "Pawn Shop", "blip_store_pawn", 0x6A1DF6ABu},
    {27, "Shops & Services", "Electronics Store", "blip_store_electronics", 0x51B0943Eu},
    {28, "Shops & Services", "Convenience Store", "blip_store_convenience", 0x48B01986u},
    {29, "Shops & Services", "Liquor Store", "blip_store_liquor", 0xD78F60F5u},
    {30, "Shops & Services", "Gas Station", "blip_store_gas_station", 0x6A226E4Eu},
    {31, "Shops & Services", "Bar", "blip_store_bar", 0x7602FCD1u},
    {32, "Shops & Services", "Nightclub", "blip_location_nightclub", 0xB33783B6u},
    {33, "Shops & Services", "Food / Restaurant", "blip_store_food", 0x881D1193u},
    {34, "Shops & Services", "Ice Cream", "blip_store_ice_cream", 0xD64E1F39u},
    {35, "Shops & Services", "Car Rental", "blip_location_car_rental", 0x9FB3E473u},
    {36, "Shops & Services", "Bus Stop", "blip_ambient_bus_stop", 0x99514BBEu},
    {37, "Shops & Services", "Train Station", "blip_location_train_station", 0xC55BD936u},

    // Vehicles & Transport
    {38, "Vehicles & Transport", "Car", "blip_car", 0x682549AAu},
    {39, "Vehicles & Transport", "Motorcycle", "blip_motorcycle", 0xAC87DCA2u},
    {40, "Vehicles & Transport", "Van", "blip_van", 0xE3C9FC15u},
    {41, "Vehicles & Transport", "Taxi", "blip_taxi", 0xB937A2EFu},
    {42, "Vehicles & Transport", "Boat", "blip_boat", 0x525CC367u},
    {43, "Vehicles & Transport", "Plane", "blip_plane", 0x41A03275u},
    {44, "Vehicles & Transport", "Large X (Destroyed Veh)", "blip_vehicle_destroyed", 0x18A11429u},

    // Activities, Gangs & Combat
    {45, "Activities, Gangs & Combat", "Golf", "blip_activity_golf", 0x2466D4D8u},
    {46, "Activities, Gangs & Combat", "Stunt Jump", "blip_ambient_stunt_jumps", 0xE0269791u},
    {47, "Activities, Gangs & Combat", "Pistol", "blip_weapon_pistol", 0xEF7FA428u},
    {48, "Activities, Gangs & Combat", "Person (NPC)", "blip_npc", 0xD13F4C9Cu},
    {49, "Activities, Gangs & Combat", "Person (Large)", "blip_npc_large", 0x5F2E9CF3u},
    {50, "Activities, Gangs & Combat", "Gang Hideout", "blip_location_gang_hideout", 0x944E8C34u},
    {51, "Activities, Gangs & Combat", "Gang: Kingfishers", "blip_gang_kingfishers", 0x647E18D2u},
    {52, "Activities, Gangs & Combat", "Gang: Kolts", "blip_gang_kolts", 0xE6AEA634u},
    {53, "Activities, Gangs & Combat", "Gang: M7", "blip_gang_m7", 0x35FE788Au},
    {54, "Activities, Gangs & Combat", "Mission: Hunter", "blip_mission_hunter", 0x338A29B8u},
    {55, "Activities, Gangs & Combat", "Mission: Kyle", "blip_mission_kyle", 0xEAF3DB8Eu},
    {56, "Activities, Gangs & Combat", "Mission: Moses", "blip_mission_moses", 0x1BB6695Du},

    // Extra Verified Live 1.0.2.1 Icons (real internal names verified directly from GTA VI blips.ztd)
    {57, "Activities, Gangs & Combat", "Dirt Racing", "blip_activity_dirt_racing", 0x05EAE21Eu},
    {58, "Activities, Gangs & Combat", "Mudclub: Billy", "blip_activity_mudclub_billy", 0x306259FBu},
    {59, "Activities, Gangs & Combat", "Drone Racing", "blip_activity_racing_drone", 0x56798970u},
    {60, "Activities, Gangs & Combat", "Mudclub Challenge", "blip_activity_mudclub_challenge", 0x65AC0C8Eu},
    {61, "Activities, Gangs & Combat", "Track Racing", "blip_activity_racing_track", 0x6CC96B2Bu},
    {62, "Activities, Gangs & Combat", "Racing Challenge", "blip_activity_racing_challenge", 0x7FEC961Bu},
    {63, "Activities, Gangs & Combat", "Mudclub Score", "blip_activity_mudclub_score", 0x9BC02FAAu},
    {64, "Activities, Gangs & Combat", "Offroad Racing", "blip_activity_racing_offroad", 0x9F8843E2u},
    {65, "Activities, Gangs & Combat", "Mudclub Swamp Run", "blip_activity_mudclub_swamprun", 0xAE979184u},
    {66, "Activities, Gangs & Combat", "Mudclub", "blip_activity_mudclub", 0xD244B25Du},
    {67, "Activities, Gangs & Combat", "Mudclub Hill Climb", "blip_activity_mudclub_hillclimb", 0xEA1316FDu},
    {68, "Shops & Services", "Thrift Clothes Store", "blip_store_clothes_thrift", 0x31E11456u},
    {69, "Shops & Services", "Pay 'n' Spray", "blip_store_paynspray", 0x40523E2Eu},
    {70, "Shops & Services", "Takeaway Food", "blip_store_food_takeaway", 0x849B1D6Fu},
    {71, "Shops & Services", "Car Mod Shop (Standard)", "blip_store_mod_car_standard", 0x97BD3C29u},
    {72, "Shops & Services", "Souvenir Clothes", "blip_store_clothes_souvenir", 0xB6F0D362u},
    {73, "Shops & Services", "Sports Clothes", "blip_store_clothes_sports", 0xF33EC03Au},
    {74, "Shops & Services", "Ambient: Souvenir Clothes", "blip_ambient_store_clothes_souvenir", 0x40694D7Fu},
    {75, "Shops & Services", "Ambient: Food Store", "blip_ambient_store_food", 0x8BFD1C07u},
    {76, "Shops & Services", "EV Charge Station", "blip_ambient_charge_station", 0x9E25E68Du},
    {77, "Shops & Services", "Bar / Tankard", "blip_ambient_bar_tankard", 0xA0363997u},
    {78, "Shops & Services", "Store Kiosk", "blip_ambient_store_kiosk", 0xFBE40359u},
    {79, "Activities, Gangs & Combat", "Gang: La Polilla Negra", "blip_gang_pollilanegra", 0xD313BF42u},
    {80, "Activities, Gangs & Combat", "Mission: Cash Pocket", "blip_mission_cash_pocket", 0x5AFD2337u},
    {81, "Activities, Gangs & Combat", "Meditation (Activity)", "blip_activity_meditation", 0xE0A3A8AAu},
    {82, "Shops & Services", "Car Mod Shop (Offroad)", "blip_store_mod_car_offroad", 0x0F7779E7u},
    {83, "Shops & Services", "Nightclub: N1N", "blip_location_nightclub_n1n", 0x202EDEDFu},
    {84, "General & Pins", "Tip: Car", "blip_tips_car", 0x3F11EF08u},
    {85, "General & Pins", "Tip: Drugs", "blip_tips_drugs", 0x46D5D7ECu},
    {86, "Shops & Services", "Car Mod Shop (Race)", "blip_store_mod_car_race", 0x483BBFABu},
    {87, "Shops & Services", "Bike Mod Shop (Offroad)", "blip_store_mod_bike_offroad", 0x4FDC4A20u},
    {88, "Activities, Gangs & Combat", "Fishing", "blip_ambient_activity_fishing", 0x59DE5C6Cu},
    {89, "Shops & Services", "Bar: Rusty Anchor", "blip_location_bar_rusty_anchor", 0x5EB74940u},
    {90, "Shops & Services", "Car Mod Shop (Vintage)", "blip_store_mod_car_vintage", 0x81D65F88u},
    {91, "Activities, Gangs & Combat", "Mission: Meditation", "blip_mission_meditation", 0xA298613Fu},
    {92, "Shops & Services", "Strip Club: Delights", "blip_location_strip_club_delights", 0xE23EAEDCu},
    {93, "General & Pins", "Underwater Collectible", "blip_ambient_collectible_underwater", 0xF0FEEE5Cu},
    {94, "General & Pins", "AI Assistant", "blip_ambient_ai_assistant", 0xF375E1F2u},
};

constexpr int kIconCount = int(sizeof(kIconCatalog) / sizeof(kIconCatalog[0]));

std::string toLowerAscii(const std::string& s) {
    std::string r = s;
    for (char& c : r) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return r;
}

std::string trimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

bool parseHex32(const std::string& s, uint32_t* out) {
    if (s.size() <= 2 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    char* end = nullptr;
    const unsigned long v = std::strtoul(s.c_str() + 2, &end, 16);
    if (!end || *end != '\0') return false;
    *out = uint32_t(v);
    return true;
}

bool parseDecInt(const std::string& s, int* out) {
    if (s.empty()) return false;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
    }
    char* end = nullptr;
    const long v = std::strtol(s.c_str(), &end, 10);
    if (!end || *end != '\0') return false;
    *out = int(v);
    return true;
}

}  // namespace

uint32_t joaat32(const std::string& s) {
    uint32_t h = 0;
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c + 32);
        h += c;
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

int iconCatalogCount() { return kIconCount; }

const IconCatalogEntry& iconCatalogEntry(int index) {
    const int i = (index < 0 || index >= kIconCount) ? 0 : index;
    return kIconCatalog[i];
}

const IconCatalogEntry* findIconById(int id) {
    if (id < 0 || id >= kIconCount) return nullptr;
    if (kIconCatalog[id].id == id) return &kIconCatalog[id];
    for (int i = 0; i < kIconCount; ++i) {
        if (kIconCatalog[i].id == id) return &kIconCatalog[i];
    }
    return nullptr;
}

const IconCatalogEntry* findIconByHash(uint32_t hash) {
    for (int i = 0; i < kIconCount; ++i) {
        if (kIconCatalog[i].hash == hash) return &kIconCatalog[i];
    }
    return nullptr;
}

int findIconIdByToken(const std::string& token) {
    const std::string s = toLowerAscii(trimAscii(token));
    if (s.empty() || s == "default" || s == "none") return 0;

    int num = -1;
    if (parseDecInt(s, &num)) {
        return findIconById(num) ? num : -1;
    }

    uint32_t hexHash = 0;
    if (parseHex32(s, &hexHash)) {
        const IconCatalogEntry* e = findIconByHash(hexHash);
        return e ? e->id : -1;
    }

    // Exact internal blip_* name or joaat match against the catalog
    const uint32_t h = (s.rfind("blip_", 0) == 0) ? joaat32(s) : joaat32("blip_" + s);
    if (const IconCatalogEntry* e = findIconByHash(h)) return e->id;
    return -1;
}

bool parseIconSelector(int numericId, int* outId, std::string* outRaw) {
    if (!findIconById(numericId)) return false;
    if (outId) *outId = numericId;
    if (outRaw) outRaw->clear();
    return true;
}

bool parseIconSelector(const std::string& token, int* outId, std::string* outRaw) {
    const std::string t = trimAscii(token);
    const int id = findIconIdByToken(t);
    if (id >= 0) {
        if (outId) *outId = id;
        if (outRaw) outRaw->clear();
        return true;
    }
    uint32_t rawHash = 0;
    const std::string low = toLowerAscii(t);
    if (parseHex32(low, &rawHash) || low.rfind("blip_", 0) == 0) {
        if (outId) *outId = -1;
        if (outRaw) *outRaw = t;
        return true;
    }
    return false;
}

uint32_t resolveIconHash(int iconId, const std::string& iconRaw) {
    if (iconId >= 0) {
        if (const IconCatalogEntry* e = findIconById(iconId)) return e->hash;
    }
    const std::string s = toLowerAscii(trimAscii(iconRaw));
    if (s.empty() || s == "default" || s == "none") return 0;
    uint32_t rawHash = 0;
    if (parseHex32(s, &rawHash)) return rawHash;
    const int id = findIconIdByToken(s);
    if (id >= 0) {
        if (const IconCatalogEntry* e = findIconById(id)) return e->hash;
    }
    if (s.rfind("blip_", 0) == 0) return joaat32(s);
    return joaat32("blip_" + s);
}

std::string iconDisplayName(int iconId, const std::string& iconRaw) {
    if (iconId >= 0) {
        if (const IconCatalogEntry* e = findIconById(iconId)) return e->displayName;
    }
    return iconRaw.empty() ? "Style Default" : iconRaw;
}

std::string formatIconCatalogText() {
    std::ostringstream ss;
    ss << "# leaveret's QoL - Supported GTA VI (build 1.0.2.1) Map Marker Icons\n";
    ss << "# ------------------------------------------------------------------\n";
    ss << "# Usage:\n";
    ss << "#   - Default icon for new markers: set \"blip_icon\" in config.json to an ID below (e.g. 1).\n";
    ss << "#   - Per-marker icon: edit \"icon\" on any marker in markers.json (hot-reloads live in ~1.5 s).\n";
    ss << "#   - ID 0 uses the blip style's own default icon.\n";
    ss << "#   - Advanced: you may also pass a raw \"0xXXXXXXXX\" sprite hash or \"blip_*\" name.\n";
    ss << "#\n";
    ss << "# ID | Name                      | Game Sprite                 | Hash\n";
    ss << "# ---+---------------------------+-----------------------------+-----------\n";

    const char* lastCat = nullptr;
    for (int i = 0; i < kIconCount; ++i) {
        const IconCatalogEntry& e = kIconCatalog[i];
        if (!lastCat || std::strcmp(lastCat, e.category) != 0) {
            lastCat = e.category;
            ss << "\n# === " << e.category << " ===\n";
        }
        char line[160];
        const char* gname = (e.gameName && e.gameName[0]) ? e.gameName : "(unnamed live 1.0.2.1)";
        std::snprintf(line, sizeof line, "  %2d | %-25s | %-27s | 0x%08X\n",
                      e.id, e.displayName, gname, e.hash);
        ss << line;
    }
    return ss.str();
}

bool writeIconCatalogFile(const std::string& path) {
    if (path.empty()) return false;
    std::ofstream f(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const std::string body = formatIconCatalogText();
    f.write(body.data(), static_cast<std::streamsize>(body.size()));
    return f.good();
}

}  // namespace lqol
