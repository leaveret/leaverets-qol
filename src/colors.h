#pragma once
#include "json.h"

#include <cstdint>
#include <string>

namespace lqol {

struct ColorCatalogEntry {
    int id;                  // 0 = Style Default, 1..11 = presets
    const char* configName;  // "default", "gold", ..., "black"
    const char* displayName; // "Style Default", "Gold", ..., "Black"
    uint32_t modifierHash;   // verified 1.0.2.1 BLIP_ADD_MODIFIER hash (0 if RGB or style default)
    bool useCustomRgb;       // true for presets rendered via VISE map_style_add sprite_color
    uint32_t customRgb;      // 0xRRGGBB when useCustomRgb is true
};

struct ColorValue {
    int presetId = 11;        // 0..11 (default 11 = Black), or -1 if custom #RRGGBB / raw 0xXXXXXXXX modifier
    bool isCustomRgb = false; // true when presetId == -1 and using custom 0xRRGGBB
    uint32_t customRgb = 0;   // 0xRRGGBB
    uint32_t rawModHash = 0;  // non-zero when presetId == -1 and using raw modifier hash

    bool operator==(const ColorValue& o) const {
        return presetId == o.presetId && isCustomRgb == o.isCustomRgb &&
               customRgb == o.customRgb && rawModHash == o.rawModHash;
    }
    bool operator!=(const ColorValue& o) const { return !(*this == o); }
};

int colorCatalogCount();
const ColorCatalogEntry& colorCatalogEntry(int index);
const ColorCatalogEntry* findColorById(int id);

bool parseColorValue(int numericId, ColorValue* out);
bool parseColorValue(const std::string& token, ColorValue* out);
bool parseColorJson(const JsonValue& val, ColorValue* out);
JsonValue colorToJson(const ColorValue& c);

std::string colorDisplayName(const ColorValue& c);
uint32_t colorPreviewRgb(const ColorValue& c);
std::string colorHexString(const ColorValue& c);
ColorValue nextCycleColor(const ColorValue& cur);

// Resolves a ColorValue into either a native BLIP_ADD_MODIFIER hash OR a VISE RGB style tint.
void resolveColorForBlip(const ColorValue& c, uint32_t* outModHash, bool* outUseRgb, uint32_t* outRgb);

std::string formatColorCatalogText();
bool writeColorCatalogFile(const std::string& path);

}  // namespace lqol
