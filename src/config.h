#pragma once
#include "background_eco.h"
#include "colors.h"
#include "json.h"
#include "keys.h"
#include "map_zoom.h"
#include "permanent_hud.h"
#include "reduce_ui_blur.h"
#include "responsive_minimap.h"

#include <string>

namespace lqol {

struct GeneralConfig {
    bool notifications = true;
    bool hotReloadConfig = true;
    bool checkForUpdates = true;
};

struct FeatureToggles {
    bool customMarkers = true;
    bool unlimitedMapZoom = true;
    bool default2DMap = true;
    bool aboveNormalPriority = true;
    bool backgroundEco = true;
    bool responsiveMinimap = true;
    bool permanentHudElements = true;
    bool reduceUiBlur = true;
    bool hudRevealToggle = true;
};

// Main mod configuration: <plugins>/LeaveretsQoL/LeaveretsQoL.json
struct MainConfig {
    GeneralConfig general;
    FeatureToggles features;

    JsonValue toJson() const;
    bool fromJson(const JsonValue& root, std::string* warn = nullptr, bool* outMissingKeys = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& text, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool loadFromFile(const std::string& path, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool saveToFile(const std::string& path) const;
};

// Feature configuration: <plugins>/LeaveretsQoL/custom_markers/config.json
struct MapMarkersConfig {
    KeyCombo pinOrRemoveKey{'K', false, false, false};
    KeyCombo cycleColorKey{'K', false, true, false};   // Shift+K
    KeyCombo renameMarkerKey{'K', true, false, false}; // Ctrl+K (when a Custom Marker is selected via waypoint)
    KeyCombo undoLastKey{};                            // unbound by default (select any marker with waypoint + K to remove it)
    KeyCombo clearAllKey{};                            // unbound by default for safety
    bool pinPlayerWhenNoWaypoint = true;
    bool clearWaypointAfterPin = true;
    float removeRadiusMeters = 5.0f;
    bool pauseMapFilterRow = true;
    std::string filterRowLabel = "Custom Markers";
    std::string defaultStyle = "player_marker";
    // Numeric icon ID from LeaveretsQoL/custom_markers/icons.txt (97 = Marker: Diamond, 0 = Destination/Default).
    // If set to an unlisted custom 0xXXXXXXXX hash or blip_* name, blipIconId is -1 and blipIconRaw holds it.
    int blipIconId = 97;
    std::string blipIconRaw;
    std::string markerLabel = "Custom Marker";
    // Minimap/HUD visibility range in meters:
    //   -1 = use style's native culling (recommended with player_marker)
    //    0 = Pause Map only (BLIP_MODIFIER_PAUSE_MAP_ONLY, never shown on minimap/HUD)
    //   >0 = custom distance in meters (toggles BLIP_MODIFIER_PAUSE_MAP_ONLY dynamically)
    float minimapRangeMeters = -1.0f;
    // Optional native range modifier when minimap_range_meters < 0:
    //   "" (style default), "short", "medium", "long", "pause_only", "always", or 0xXXXXXXXX
    std::string nativeRange = "";
    // Color ID (0..11 from colors.txt, e.g. 1 = Gold, 11 = Black) or custom "#RRGGBB" hex (e.g. "#111111").
    ColorValue defaultColor{};
    int maxMarkers = 0;  // 0 = unlimited
    std::string dataFile = "markers.json";

    JsonValue toJson() const;
    bool fromJson(const JsonValue& root, std::string* warn = nullptr, bool* outMissingKeys = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& text, std::string* err = nullptr,
                     bool* outMissingKeys = nullptr, bool* outUpgradedDefaults = nullptr);
    bool loadFromFile(const std::string& path, std::string* err = nullptr,
                      bool* outMissingKeys = nullptr, bool* outUpgradedDefaults = nullptr);
    bool saveToFile(const std::string& path) const;
};

// Feature configuration: <plugins>/LeaveretsQoL/unlimited_map_zoom/config.json
struct MapZoomConfig {
    float minZoom = 0.015f;         // how far OUT you can zoom (stock is 0.04; far-clip patch prevents vanishing below 0.033)
    float maxZoom = 25.0f;         // how far IN you can zoom outdoors (stock is 1.2)
    float maxZoomInterior = 13.0f; // how far IN you can zoom inside interiors (stock is 6.5)
    float farClip = 500000.0f;     // Pause Map 3D camera far-clip plane in meters (stock is 30000)

    MapZoomLimits toLimits() const {
        return sanitizeMapZoomLimits(minZoom, maxZoom, maxZoomInterior, farClip);
    }
    JsonValue toJson() const;
    bool fromJson(const JsonValue& root, std::string* warn = nullptr, bool* outMissingKeys = nullptr);
    std::string serialize() const;
    bool deserialize(const std::string& text, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool loadFromFile(const std::string& path, std::string* err = nullptr, bool* outMissingKeys = nullptr);
    bool saveToFile(const std::string& path) const;
};

// Centralized directory & file layout under <baseDir>/LeaveretsQoL/
struct ModPaths {
    std::string rootDir;              // <baseDir>LeaveretsQoL/
    std::string mainConfigPath;       // <baseDir>LeaveretsQoL/LeaveretsQoL.json
    std::string markersDir;           // <baseDir>LeaveretsQoL/custom_markers/
    std::string markersConfigPath;    // <baseDir>LeaveretsQoL/custom_markers/config.json
    std::string iconsCatalogPath;     // <baseDir>LeaveretsQoL/custom_markers/icons.txt
    std::string colorsCatalogPath;    // <baseDir>LeaveretsQoL/custom_markers/colors.txt
    std::string mapZoomDir;           // <baseDir>LeaveretsQoL/unlimited_map_zoom/
    std::string mapZoomConfigPath;    // <baseDir>LeaveretsQoL/unlimited_map_zoom/config.json
    std::string bgEcoDir;             // <baseDir>LeaveretsQoL/background_eco/
    std::string bgEcoConfigPath;      // <baseDir>LeaveretsQoL/background_eco/config.json
    std::string responsiveMinimapDir;        // <baseDir>LeaveretsQoL/responsive_minimap/
    std::string responsiveMinimapConfigPath; // <baseDir>LeaveretsQoL/responsive_minimap/config.json
    std::string permanentHudDir;             // <baseDir>LeaveretsQoL/permanent_hud_elements/
    std::string permanentHudConfigPath;      // <baseDir>LeaveretsQoL/permanent_hud_elements/config.json
    std::string permanentHudCatalogPath;     // <baseDir>LeaveretsQoL/permanent_hud_elements/elements.txt
    std::string reduceUiBlurDir;             // <baseDir>LeaveretsQoL/reduce_ui_blur/
    std::string reduceUiBlurConfigPath;      // <baseDir>LeaveretsQoL/reduce_ui_blur/config.json

    static ModPaths fromBaseDir(const std::string& baseDir, char sep = '\\');
    std::string resolveMarkersDataPath(const std::string& dataFile, char sep = '\\') const;
};

}  // namespace lqol
