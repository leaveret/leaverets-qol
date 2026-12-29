#include "colors.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace lqol {
namespace {

const ColorCatalogEntry kColorCatalog[] = {
    {0, "default", "Style Default", 0x00000000u, false, 0x000000u},
    {1, "gold", "Gold", 0x1AD05544u, false, 0x000000u},
    {2, "pink", "Pink", 0x550E9B04u, false, 0x000000u},
    {3, "red", "Red", 0x4A03AC42u, false, 0x000000u},
    {4, "green", "Green", 0x0493C56Cu, false, 0x000000u},
    {5, "light_blue", "Light Blue", 0xBAA4FFB4u, false, 0x000000u},
    {6, "yellow", "Yellow", 0x020EAFA0u, false, 0x000000u},
    {7, "orange", "Orange", 0x5496DDC0u, false, 0x000000u},
    {8, "purple", "Purple", 0x3B249995u, false, 0x000000u},
    {9, "white", "White", 0x3E772F40u, false, 0x000000u},
    {10, "grey", "Grey", 0x4BDC0561u, false, 0x000000u},
    {11, "black", "Black", 0x00000000u, true, 0x000000u},
};

constexpr int kColorCatalogCount = int(sizeof(kColorCatalog) / sizeof(kColorCatalog[0]));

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

bool parseHex32(const std::string& s, uint32_t* out) {
    if (s.size() <= 2 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    char* end = nullptr;
    const unsigned long v = std::strtoul(s.c_str() + 2, &end, 16);
    if (!end || *end != '\0') return false;
    *out = uint32_t(v);
    return true;
}

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

bool parseHashRgb(const std::string& s, uint32_t* outRgb) {
    if (s.empty() || s[0] != '#') return false;
    const std::string hex = s.substr(1);
    if (hex.size() == 6) {
        uint32_t v = 0;
        for (char c : hex) {
            const int d = hexDigit(c);
            if (d < 0) return false;
            v = (v << 4) | uint32_t(d);
        }
        *outRgb = v & 0xFFFFFFu;
        return true;
    }
    if (hex.size() == 3) {
        const int r = hexDigit(hex[0]);
        const int g = hexDigit(hex[1]);
        const int b = hexDigit(hex[2]);
        if (r < 0 || g < 0 || b < 0) return false;
        *outRgb = (uint32_t(r * 17) << 16) | (uint32_t(g * 17) << 8) | uint32_t(b * 17);
        return true;
    }
    return false;
}

}  // namespace

int colorCatalogCount() { return kColorCatalogCount; }

const ColorCatalogEntry& colorCatalogEntry(int index) {
    const int i = (index < 0 || index >= kColorCatalogCount) ? 0 : index;
    return kColorCatalog[i];
}

const ColorCatalogEntry* findColorById(int id) {
    if (id < 0 || id >= kColorCatalogCount) return nullptr;
    return &kColorCatalog[id];
}

bool parseColorValue(int numericId, ColorValue* out) {
    if (!findColorById(numericId)) return false;
    if (out) {
        *out = ColorValue{};
        out->presetId = numericId;
    }
    return true;
}

bool parseColorValue(const std::string& token, ColorValue* out) {
    const std::string s = toLowerAscii(trimAscii(token));
    if (s.empty() || s == "default" || s == "none") {
        return parseColorValue(0, out);
    }

    int num = -1;
    if (parseDecInt(s, &num)) {
        return parseColorValue(num, out);
    }

    uint32_t rgb = 0;
    if (parseHashRgb(s, &rgb)) {
        if (out) {
            *out = ColorValue{};
            out->presetId = -1;
            out->isCustomRgb = true;
            out->customRgb = rgb;
        }
        return true;
    }

    uint32_t modHash = 0;
    if (parseHex32(s, &modHash)) {
        for (int i = 1; i < kColorCatalogCount; ++i) {
            if (!kColorCatalog[i].useCustomRgb && kColorCatalog[i].modifierHash == modHash) {
                return parseColorValue(kColorCatalog[i].id, out);
            }
        }
        if (out) {
            *out = ColorValue{};
            out->presetId = -1;
            out->rawModHash = modHash;
        }
        return true;
    }

    for (int i = 0; i < kColorCatalogCount; ++i) {
        if (s == kColorCatalog[i].configName) {
            return parseColorValue(kColorCatalog[i].id, out);
        }
    }
    if (s == "blue" || s == "cyan" || s == "lightblue") return parseColorValue(5, out);
    if (s == "gray") return parseColorValue(10, out);
    return false;
}

bool parseColorJson(const JsonValue& val, ColorValue* out) {
    if (val.isNumber()) return parseColorValue(int(val.asInt(11)), out);
    if (val.isString()) return parseColorValue(val.asString(), out);
    return false;
}

JsonValue colorToJson(const ColorValue& c) {
    if (c.presetId >= 0) {
        return JsonValue::makeInt(c.presetId);
    }
    char buf[16];
    if (c.isCustomRgb) {
        std::snprintf(buf, sizeof buf, "#%06X", c.customRgb & 0xFFFFFFu);
        return JsonValue::makeString(buf);
    }
    std::snprintf(buf, sizeof buf, "0x%08X", c.rawModHash);
    return JsonValue::makeString(buf);
}

std::string colorDisplayName(const ColorValue& c) {
    if (c.presetId >= 0) {
        if (const ColorCatalogEntry* e = findColorById(c.presetId)) return e->displayName;
    }
    char buf[16];
    if (c.isCustomRgb) {
        std::snprintf(buf, sizeof buf, "#%06X", c.customRgb & 0xFFFFFFu);
        return buf;
    }
    if (c.rawModHash != 0) {
        std::snprintf(buf, sizeof buf, "0x%08X", c.rawModHash);
        return buf;
    }
    return "Default";
}

uint32_t colorPreviewRgb(const ColorValue& c) {
    if (c.isCustomRgb) return c.customRgb & 0xFFFFFFu;
    // Exact RGB values verified from GTA VI 1.0.2.1 data.rpf/data/ui/loose/main_colortable.#mt
    // paired with each native blip color modifier in blip_data.#mt.
    switch (c.presetId) {
        case 0: return 0xD8D8E4u;   // Style Default (neutral silver-white)
        case 1: return 0xFAB708u;   // Gold       (0x1AD05544 -> 0x0D8AEFC0)
        case 2: return 0xFF74A6u;   // Pink       (0x550E9B04 -> 0x291B1928)
        case 3: return 0xD8303Au;   // Red        (0x4A03AC42 -> 0x1A1DCD60)
        case 4: return 0x49AC59u;   // Green      (0x0493C56C -> 0x2FBAB0C6)
        case 5: return 0x5DD5F0u;   // Light Blue (0xBAA4FFB4 -> 0xAED66C03)
        case 6: return 0xFFD464u;   // Yellow     (0x020EAFA0 -> 0x96085F9C)
        case 7: return 0xAB5215u;   // Orange     (0x5496DDC0 -> 0xEAA02504)
        case 8: return 0xAA81DEu;   // Purple     (0x3B249995 -> 0x144407A5)
        case 9: return 0xFFFFFFu;   // White      (0x3E772F40 -> 0xF33DD293)
        case 10: return 0x888888u;  // Grey       (0x4BDC0561 -> 0xA095ABAB)
        case 11: return 0x101014u;  // Black      (custom RGB #000000)
        default: return 0xFAB708u;
    }
}

std::string colorHexString(const ColorValue& c) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "#%06X", colorPreviewRgb(c) & 0xFFFFFFu);
    return buf;
}

ColorValue nextCycleColor(const ColorValue& cur) {
    ColorValue next{};
    // Cycle across preset IDs 1..11 (Gold .. Black).
    if (cur.presetId >= 1 && cur.presetId < kColorCatalogCount - 1) {
        next.presetId = cur.presetId + 1;
    } else {
        next.presetId = 1;
    }
    return next;
}

void resolveColorForBlip(const ColorValue& c, uint32_t* outModHash, bool* outUseRgb, uint32_t* outRgb) {
    if (outModHash) *outModHash = 0;
    if (outUseRgb) *outUseRgb = false;
    if (outRgb) *outRgb = 0;

    if (c.presetId >= 0) {
        if (const ColorCatalogEntry* e = findColorById(c.presetId)) {
            if (e->useCustomRgb) {
                if (outUseRgb) *outUseRgb = true;
                if (outRgb) *outRgb = e->customRgb & 0xFFFFFFu;
            } else {
                if (outModHash) *outModHash = e->modifierHash;
            }
        }
        return;
    }
    if (c.isCustomRgb) {
        if (outUseRgb) *outUseRgb = true;
        if (outRgb) *outRgb = c.customRgb & 0xFFFFFFu;
    } else if (c.rawModHash != 0) {
        if (outModHash) *outModHash = c.rawModHash;
    }
}

std::string formatColorCatalogText() {
    std::ostringstream ss;
    ss << "# leaveret's QoL - Supported Map Marker Colors\n";
    ss << "# ---------------------------------------------\n";
    ss << "# Usage:\n";
    ss << "#   - Default color: set \"default_color\" in config.json to an ID (0..11), name (\"black\"),\n";
    ss << "#     or any custom hex RGB color (e.g. \"#111111\" dark gray, \"#00FFFF\" cyan).\n";
    ss << "#   - Per-marker color: edit \"color\" on any marker in markers.json (hot-reloads live in ~1.5 s).\n";
    ss << "#   - Shift+K cycles through preset IDs 1..11 in-game.\n";
    ss << "#   - Custom #RRGGBB hex colors & Black use VISE GameUI style tinting.\n";
    ss << "#\n";
    ss << "# ID | Name          | Alias       | Game RGB | Source\n";
    ss << "# ---+---------------+-------------+----------+----------------------------\n";
    for (int i = 0; i < kColorCatalogCount; ++i) {
        const ColorCatalogEntry& e = kColorCatalog[i];
        ColorValue cv{};
        cv.presetId = e.id;
        char rgbBuf[12];
        if (e.id == 0) {
            std::snprintf(rgbBuf, sizeof rgbBuf, "  (auto)");
        } else if (e.useCustomRgb) {
            std::snprintf(rgbBuf, sizeof rgbBuf, "#%06X", e.customRgb & 0xFFFFFFu);
        } else {
            std::snprintf(rgbBuf, sizeof rgbBuf, "#%06X", colorPreviewRgb(cv) & 0xFFFFFFu);
        }
        char src[48];
        if (e.id == 0) {
            std::snprintf(src, sizeof src, "(style default)");
        } else if (e.useCustomRgb) {
            std::snprintf(src, sizeof src, "RGB #%06X", e.customRgb & 0xFFFFFFu);
        } else {
            std::snprintf(src, sizeof src, "Native modifier 0x%08X", e.modifierHash);
        }
        char line[160];
        std::snprintf(line, sizeof line, "  %2d | %-13s | %-11s | %-8s | %s\n",
                      e.id, e.displayName, e.configName, rgbBuf, src);
        ss << line;
    }
    ss << "\n# Examples of custom hex colors:\n";
    ss << "#   \"#111111\" -> Dark Gray\n";
    ss << "#   \"#000000\" -> Pure Black (same as ID 11)\n";
    ss << "#   \"#00E5FF\" -> Neon Cyan\n";
    ss << "#   \"#FF2A85\" -> Hot Pink\n";
    return ss.str();
}

bool writeColorCatalogFile(const std::string& path) {
    if (path.empty()) return false;
    std::ofstream f(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const std::string body = formatColorCatalogText();
    f.write(body.data(), static_cast<std::streamsize>(body.size()));
    return f.good();
}

}  // namespace lqol
