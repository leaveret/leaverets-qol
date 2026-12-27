#pragma once
#include <cstdint>
#include <string>

namespace lqol {

struct IconCatalogEntry {
    int id;
    const char* category;
    const char* displayName;
    const char* gameName;  // GTA VI 1.0.2.1 internal sprite name (empty for unnamed live hashes)
    uint32_t hash;         // 0 = style's own default sprite
};

// Jenkins one-at-a-time 32-bit hash (case-insensitive ASCII, matching RAGE joaat).
uint32_t joaat32(const std::string& s);

// Complete catalog of verified GTA VI (build 1.0.2.1) map blip icons (IDs 0..N).
int iconCatalogCount();
const IconCatalogEntry& iconCatalogEntry(int index);
const IconCatalogEntry* findIconById(int id);
const IconCatalogEntry* findIconByHash(uint32_t hash);

// Resolves a numeric ID string ("1"), short alias ("star"), internal name ("blip_store_gun"),
// or hex hash ("0x66DB6F9D") into a catalog ID (0..N), or -1 if it's an unlisted custom hash/name.
int findIconIdByToken(const std::string& token);

// Parses either an integer ID or string token into (outId, outRaw).
// If matched in the catalog: outId >= 0 and outRaw is cleared.
// Otherwise: outId = -1 and outRaw holds the custom raw hash/name.
bool parseIconSelector(int numericId, int* outId, std::string* outRaw);
bool parseIconSelector(const std::string& token, int* outId, std::string* outRaw);

// Resolves (iconId, iconRaw) to the runtime uint32_t sprite hash passed to SET_BLIP_SPRITE.
uint32_t resolveIconHash(int iconId, const std::string& iconRaw = "");

// Human-readable display name for UI/toasts/logs.
std::string iconDisplayName(int iconId, const std::string& iconRaw = "");

// Formats the full human-readable icon reference table saved to icons.txt.
std::string formatIconCatalogText();
bool writeIconCatalogFile(const std::string& path);

}  // namespace lqol
