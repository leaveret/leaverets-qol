#include "config.h"
#include "icons.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

namespace lqol {
namespace {

bool isAbsolutePath(const std::string& p) {
    return (p.size() >= 2 && p[1] == ':') || (p.size() >= 2 && (p[0] == '\\' || p[0] == '/'));
}

std::string ensureTrailingSep(const std::string& dir, char sep) {
    if (dir.empty()) return "";
    const char back = dir.back();
    if (back == '\\' || back == '/') return dir;
    return dir + sep;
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

// ============================================================================================
//  MainConfig (LeaveretsQoL/LeaveretsQoL.json)
// ============================================================================================
JsonValue MainConfig::toJson() const {
    JsonValue root = JsonValue::makeObject();
    root.set("mod", JsonValue::makeString("leaveret's QoL"));

    JsonValue gen = JsonValue::makeObject();
    gen.set("notifications", JsonValue::makeBool(general.notifications));
    gen.set("hot_reload_config", JsonValue::makeBool(general.hotReloadConfig));
    gen.set("check_for_updates", JsonValue::makeBool(general.checkForUpdates));
    root.set("general", std::move(gen));

    JsonValue feat = JsonValue::makeObject();
    feat.set("custom_markers", JsonValue::makeBool(features.customMarkers));
    feat.set("unlimited_map_zoom", JsonValue::makeBool(features.unlimitedMapZoom));
    feat.set("default_2d_map", JsonValue::makeBool(features.default2DMap));
    feat.set("above_normal_priority", JsonValue::makeBool(features.aboveNormalPriority));
    feat.set("background_eco", JsonValue::makeBool(features.backgroundEco));
    feat.set("responsive_minimap", JsonValue::makeBool(features.responsiveMinimap));
    feat.set("permanent_hud_elements", JsonValue::makeBool(features.permanentHudElements));
    feat.set("reduce_ui_blur", JsonValue::makeBool(features.reduceUiBlur));
    feat.set("hud_reveal_toggle", JsonValue::makeBool(features.hudRevealToggle));
    root.set("features", std::move(feat));
    return root;
}

bool MainConfig::fromJson(const JsonValue& root, std::string* warn, bool* outMissingKeys) {
    if (outMissingKeys) *outMissingKeys = false;
    if (!root.isObject()) {
        if (warn) *warn = "main config root is not a JSON object";
        return false;
    }

    bool missing = false;
    auto checkKey = [&](const JsonValue* obj, const char* key) {
        if (!obj || !obj->isObject() || !obj->find(key)) missing = true;
    };

    const JsonValue* gen = root.find("general");
    if (gen && gen->isObject()) {
        checkKey(gen, "notifications");
        checkKey(gen, "hot_reload_config");
        checkKey(gen, "check_for_updates");
        general.notifications = gen->getBool("notifications", general.notifications);
        general.hotReloadConfig = gen->getBool("hot_reload_config", general.hotReloadConfig);
        general.checkForUpdates = gen->getBool("check_for_updates", general.checkForUpdates);
    } else {
        missing = true;
    }

    const JsonValue* feat = root.find("features");
    if (feat && feat->isObject()) {
        checkKey(feat, "custom_markers");
        checkKey(feat, "unlimited_map_zoom");
        checkKey(feat, "default_2d_map");
        checkKey(feat, "above_normal_priority");
        checkKey(feat, "background_eco");
        checkKey(feat, "responsive_minimap");
        checkKey(feat, "permanent_hud_elements");
        checkKey(feat, "reduce_ui_blur");
        checkKey(feat, "hud_reveal_toggle");
        features.customMarkers = feat->getBool("custom_markers", features.customMarkers);
        features.unlimitedMapZoom = feat->getBool("unlimited_map_zoom", features.unlimitedMapZoom);
        features.default2DMap = feat->getBool("default_2d_map", features.default2DMap);
        features.aboveNormalPriority = feat->getBool("above_normal_priority", features.aboveNormalPriority);
        features.backgroundEco = feat->getBool("background_eco", features.backgroundEco);
        features.responsiveMinimap = feat->getBool("responsive_minimap", features.responsiveMinimap);
        features.permanentHudElements = feat->getBool("permanent_hud_elements", features.permanentHudElements);
        features.reduceUiBlur = feat->getBool("reduce_ui_blur", features.reduceUiBlur);
        features.hudRevealToggle = feat->getBool("hud_reveal_toggle", features.hudRevealToggle);
    } else {
        missing = true;
    }
    if (outMissingKeys) *outMissingKeys = missing;
    return true;
}

std::string MainConfig::serialize() const {
    auto b = [](bool v) { return v ? "true" : "false"; };
    std::ostringstream out;
    out << "// leaveret's QoL - Main Configuration (supports // comments and live hot-reload)\n"
        << "{\n"
        << "  \"mod\": \"leaveret's QoL\",\n"
        << "  \"general\": {\n"
        << "    // Show top-left in-game status notifications.\n"
        << "    \"notifications\": " << b(general.notifications) << ",\n"
        << "    // Automatically reload config files ~1.5 s after saving.\n"
        << "    \"hot_reload_config\": " << b(general.hotReloadConfig) << ",\n"
        << "    // Check GitHub Releases once on startup and notify if a newer version exists.\n"
        << "    \"check_for_updates\": " << b(general.checkForUpdates) << "\n"
        << "  },\n"
        << "  \"features\": {\n"
        << "    // Startup-disabled hook features install zero hooks/patches (enabling later requires a restart).\n"
        << "    // Unlimited persistent map markers, Pause Map filter row, and Ctrl+K editor.\n"
        << "    \"custom_markers\": " << b(features.customMarkers) << ",\n"
        << "    // Expand Pause Map zoom-out, zoom-in (outdoors/interiors), and 3D far-clip.\n"
        << "    \"unlimited_map_zoom\": " << b(features.unlimitedMapZoom) << ",\n"
        << "    // Open the Pause Map natively in 2D top-down view (V still switches to 3D).\n"
        << "    \"default_2d_map\": " << b(features.default2DMap) << ",\n"
        << "    // Raise active game/host CPU priority to Above Normal (never downgrades High/Realtime).\n"
        << "    \"above_normal_priority\": " << b(features.aboveNormalPriority) << ",\n"
        << "    // Cut FPS/CPU load and mute/dim audio in memory while Alt-Tabbed out (live toggleable).\n"
        << "    \"background_eco\": " << b(features.backgroundEco) << ",\n"
        << "    // Speed up minimap rotation to match camera turns (configurable 0.0 stock to 1.0 instant).\n"
        << "    \"responsive_minimap\": " << b(features.responsiveMinimap) << ",\n"
        << "    // Keep chosen native HUD elements permanently visible (default: minimap_clock, map_clock; see permanent_hud_elements\\elements.txt).\n"
        << "    \"permanent_hud_elements\": " << b(features.permanentHudElements) << ",\n"
        << "    // Tone down heavy scene blur during Weapon Wheel, Radio Wheel, Character Switch, and HUD wheels (Pause Menu untouched).\n"
        << "    \"reduce_ui_blur\": " << b(features.reduceUiBlur) << ",\n"
        << "    // Turn HUD Reveal (Z) into a clean on/off toggle instead of auto-fading after a few seconds (Hold Z still expands the map).\n"
        << "    \"hud_reveal_toggle\": " << b(features.hudRevealToggle) << "\n"
        << "  }\n"
        << "}\n";
    return out.str();
}

bool MainConfig::deserialize(const std::string& text, std::string* err, bool* outMissingKeys) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    bool missing = false;
    if (!fromJson(root, err, &missing)) return false;
    const bool hasComments = (text.find("//") != std::string::npos || text.find("/*") != std::string::npos);
    if (outMissingKeys) *outMissingKeys = missing || !hasComments;
    return true;
}

bool MainConfig::loadFromFile(const std::string& path, std::string* err, bool* outMissingKeys) {
    std::string text;
    if (!readFileText(path, &text, err)) return false;
    return deserialize(text, err, outMissingKeys);
}

bool MainConfig::saveToFile(const std::string& path) const {
    return writeFileText(path, serialize());
}

// ============================================================================================
//  MapMarkersConfig (LeaveretsQoL/custom_markers/config.json)
// ============================================================================================
JsonValue MapMarkersConfig::toJson() const {
    JsonValue root = JsonValue::makeObject();

    JsonValue keys = JsonValue::makeObject();
    keys.set("pin_or_remove", JsonValue::makeString(formatKeyCombo(pinOrRemoveKey)));
    keys.set("cycle_color", JsonValue::makeString(formatKeyCombo(cycleColorKey)));
    keys.set("rename_marker", JsonValue::makeString(formatKeyCombo(renameMarkerKey)));
    keys.set("undo_last", JsonValue::makeString(formatKeyCombo(undoLastKey)));
    keys.set("clear_all", JsonValue::makeString(formatKeyCombo(clearAllKey)));
    root.set("keys", std::move(keys));

    JsonValue behavior = JsonValue::makeObject();
    behavior.set("pin_player_when_no_waypoint", JsonValue::makeBool(pinPlayerWhenNoWaypoint));
    behavior.set("clear_waypoint_after_pin", JsonValue::makeBool(clearWaypointAfterPin));
    behavior.set("remove_radius_meters", JsonValue::makeNumber(removeRadiusMeters));
    behavior.set("max_markers", JsonValue::makeInt(maxMarkers));
    root.set("behavior", std::move(behavior));

    JsonValue appearance = JsonValue::makeObject();
    appearance.set("pause_map_filter_row", JsonValue::makeBool(pauseMapFilterRow));
    appearance.set("filter_row_label", JsonValue::makeString(filterRowLabel));
    appearance.set("default_style", JsonValue::makeString(defaultStyle));
    if (blipIconId >= 0) {
        appearance.set("blip_icon", JsonValue::makeInt(blipIconId));
    } else {
        appearance.set("blip_icon", JsonValue::makeString(blipIconRaw));
    }
    appearance.set("marker_label", JsonValue::makeString(markerLabel));
    appearance.set("minimap_range_meters", JsonValue::makeNumber(minimapRangeMeters));
    appearance.set("native_range", JsonValue::makeString(nativeRange));
    appearance.set("default_color", colorToJson(defaultColor));
    root.set("appearance", std::move(appearance));

    JsonValue storage = JsonValue::makeObject();
    storage.set("data_file", JsonValue::makeString(dataFile));
    root.set("storage", std::move(storage));
    return root;
}

bool MapMarkersConfig::fromJson(const JsonValue& root, std::string* warn, bool* outMissingKeys) {
    if (outMissingKeys) *outMissingKeys = false;
    if (!root.isObject()) {
        if (warn) *warn = "custom_markers config root is not a JSON object";
        return false;
    }

    bool missing = false;
    auto checkKey = [&](const JsonValue* obj, const char* key) {
        if (!obj || !obj->isObject() || !obj->find(key)) missing = true;
    };

    auto readKey = [&](const JsonValue* obj, const char* field, KeyCombo& dst) {
        checkKey(obj, field);
        if (!obj || !obj->isObject()) return;
        if (const JsonValue* kv = obj->find(field); kv && kv->isString()) {
            KeyCombo parsed{};
            if (parseKeyCombo(kv->asString(), &parsed)) {
                dst = parsed;
            } else if (warn) {
                *warn = std::string("invalid keybind for ") + field + ": " + kv->asString();
            }
        }
    };

    if (const JsonValue* keys = root.find("keys"); keys && keys->isObject()) {
        readKey(keys, "pin_or_remove", pinOrRemoveKey);
        readKey(keys, "cycle_color", cycleColorKey);
        readKey(keys, "rename_marker", renameMarkerKey);
        readKey(keys, "undo_last", undoLastKey);
        readKey(keys, "clear_all", clearAllKey);
    } else {
        missing = true;
    }

    if (const JsonValue* beh = root.find("behavior"); beh && beh->isObject()) {
        checkKey(beh, "pin_player_when_no_waypoint");
        checkKey(beh, "clear_waypoint_after_pin");
        checkKey(beh, "remove_radius_meters");
        checkKey(beh, "max_markers");
        pinPlayerWhenNoWaypoint = beh->getBool("pin_player_when_no_waypoint", pinPlayerWhenNoWaypoint);
        clearWaypointAfterPin = beh->getBool("clear_waypoint_after_pin", clearWaypointAfterPin);
        const double rawRad = beh->getNumber("remove_radius_meters", removeRadiusMeters);
        removeRadiusMeters = float(std::clamp(rawRad, 1.0, 500.0));
        maxMarkers = std::max(0, int(beh->getInt("max_markers", maxMarkers)));
    } else {
        missing = true;
    }

    if (const JsonValue* app = root.find("appearance"); app && app->isObject()) {
        checkKey(app, "pause_map_filter_row");
        checkKey(app, "filter_row_label");
        checkKey(app, "default_style");
        checkKey(app, "blip_icon");
        checkKey(app, "marker_label");
        checkKey(app, "minimap_range_meters");
        checkKey(app, "native_range");
        checkKey(app, "default_color");
        pauseMapFilterRow = app->getBool("pause_map_filter_row", pauseMapFilterRow);
        const std::string frl = app->getString("filter_row_label", filterRowLabel);
        if (!frl.empty()) filterRowLabel = frl;
        defaultStyle = app->getString("default_style", defaultStyle);
        if (const JsonValue* iconVal = app->find("blip_icon")) {
            if (iconVal->isNumber()) {
                if (!parseIconSelector(int(iconVal->asInt(97)), &blipIconId, &blipIconRaw) && warn) {
                    *warn = "unknown blip_icon id; keeping default";
                }
            } else if (iconVal->isString()) {
                const std::string& tok = iconVal->asString();
                if (!parseIconSelector(tok, &blipIconId, &blipIconRaw) && warn) {
                    *warn = "unknown blip_icon value: " + tok;
                }
            }
        }
        markerLabel = app->getString("marker_label", markerLabel);
        const double rawRange = app->getNumber("minimap_range_meters", minimapRangeMeters);
        minimapRangeMeters = (rawRange < 0.0) ? -1.0f : float(std::clamp(rawRange, 0.0, 5000.0));
        nativeRange = app->getString("native_range", nativeRange);
        if (const JsonValue* colVal = app->find("default_color")) {
            if (!parseColorJson(*colVal, &defaultColor) && warn) {
                *warn = "unknown default_color value; keeping default";
            }
        }
    } else {
        missing = true;
    }

    if (const JsonValue* st = root.find("storage"); st && st->isObject()) {
        checkKey(st, "data_file");
        const std::string df = st->getString("data_file", dataFile);
        if (!df.empty()) dataFile = df;
    } else {
        missing = true;
    }
    if (outMissingKeys) *outMissingKeys = missing;
    return true;
}

std::string MapMarkersConfig::serialize() const {
    auto b = [](bool v) { return v ? "true" : "false"; };
    auto js = [](const std::string& s) { return JsonValue::makeString(s).dump(0); };
    auto jn = [](double n) { return JsonValue::makeNumber(n).dump(0); };
    const std::string iconJson =
        (blipIconId >= 0) ? JsonValue::makeInt(blipIconId).dump(0) : js(blipIconRaw);

    std::ostringstream out;
    out << "// leaveret's QoL - Custom Markers Configuration (live hot-reloads on save)\n"
        << "{\n"
        << "  // Hotkeys (leave \"\" to unbind). Modifiers: Ctrl+, Shift+, Alt+.\n"
        << "  \"keys\": {\n"
        << "    // Remove targeted Custom Marker (if waypoint is on one), else pin a new marker.\n"
        << "    \"pin_or_remove\": " << js(formatKeyCombo(pinOrRemoveKey)) << ",\n"
        << "    // Cycle active color for newly placed markers.\n"
        << "    \"cycle_color\": " << js(formatKeyCombo(cycleColorKey)) << ",\n"
        << "    // Open the in-game marker editor (Name, Color, Icon) when waypoint targets a Custom Marker.\n"
        << "    \"rename_marker\": " << js(formatKeyCombo(renameMarkerKey)) << ",\n"
        << "    \"undo_last\": " << js(formatKeyCombo(undoLastKey)) << ",\n"
        << "    \"clear_all\": " << js(formatKeyCombo(clearAllKey)) << "\n"
        << "  },\n"
        << "  \"behavior\": {\n"
        << "    // Pin player position when pressing pin_or_remove without a map waypoint.\n"
        << "    \"pin_player_when_no_waypoint\": " << b(pinPlayerWhenNoWaypoint) << ",\n"
        << "    // Clear the GPS waypoint immediately after pinning.\n"
        << "    \"clear_waypoint_after_pin\": " << b(clearWaypointAfterPin) << ",\n"
        << "    // Fallback match radius (meters) when targeting an existing marker with a waypoint.\n"
        << "    \"remove_radius_meters\": " << jn(removeRadiusMeters) << ",\n"
        << "    // 0 = unlimited markers.\n"
        << "    \"max_markers\": " << maxMarkers << "\n"
        << "  },\n"
        << "  \"appearance\": {\n"
        << "    // Add a dedicated filter row to the Pause Map's left filter list (VISE).\n"
        << "    \"pause_map_filter_row\": " << b(pauseMapFilterRow) << ",\n"
        << "    \"filter_row_label\": " << js(filterRowLabel) << ",\n"
        << "    \"default_style\": " << js(defaultStyle) << ",\n"
        << "    // Default icon ID (0..262, see icons.txt; default 97 = Marker: Diamond) or custom blip_* name / 0xXXXXXXXX hash.\n"
        << "    \"blip_icon\": " << iconJson << ",\n"
        << "    \"marker_label\": " << js(markerLabel) << ",\n"
        << "    // Minimap visibility: -1 = native culling, 0 = Pause Map only, >0 = custom meter radius.\n"
        << "    \"minimap_range_meters\": " << jn(minimapRangeMeters) << ",\n"
        << "    // Optional native range when minimap_range_meters is -1: \"\", \"short\", \"medium\", \"long\", \"pause_only\", \"always\".\n"
        << "    \"native_range\": " << js(nativeRange) << ",\n"
        << "    // Preset color ID (0..11, see colors.txt; default 11 = Black) or custom \"#RRGGBB\" hex.\n"
        << "    \"default_color\": " << colorToJson(defaultColor).dump(0) << "\n"
        << "  },\n"
        << "  \"storage\": {\n"
        << "    \"data_file\": " << js(dataFile) << "\n"
        << "  }\n"
        << "}\n";
    return out.str();
}

bool MapMarkersConfig::deserialize(const std::string& text, std::string* err,
                                   bool* outMissingKeys, bool* outUpgradedDefaults) {
    if (outUpgradedDefaults) *outUpgradedDefaults = false;
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    bool missing = false;
    if (!fromJson(root, err, &missing)) return false;

    const bool hasComments = (text.find("//") != std::string::npos || text.find("/*") != std::string::npos);
    // Pre-v2.7.0 configs never contained the updated default comments ("default 97" / "default 11").
    // Upgrade untouched old defaults (blip_icon: 1 -> 97, default_color: 1 -> 11) once while preserving
    // any user-customized values and never overriding intentional post-v2.7.0 edits back to 1.
    const bool isPre270Config = (text.find("default 97") == std::string::npos &&
                                 text.find("default 11") == std::string::npos);
    bool upgradedDefaults = false;
    if (isPre270Config) {
        if (blipIconId == 1 && blipIconRaw.empty()) {
            blipIconId = 97;
            upgradedDefaults = true;
        }
        if (!defaultColor.isCustomRgb && defaultColor.rawModHash == 0 && defaultColor.presetId == 1) {
            defaultColor = ColorValue{};  // 11 = Black
            upgradedDefaults = true;
        }
    }
    const bool staleIconComment = (text.find("(0..94,") != std::string::npos);
    if (outUpgradedDefaults) *outUpgradedDefaults = upgradedDefaults;
    if (outMissingKeys) *outMissingKeys = missing || !hasComments || upgradedDefaults || staleIconComment;
    return true;
}

bool MapMarkersConfig::loadFromFile(const std::string& path, std::string* err,
                                    bool* outMissingKeys, bool* outUpgradedDefaults) {
    std::string text;
    if (!readFileText(path, &text, err)) return false;
    return deserialize(text, err, outMissingKeys, outUpgradedDefaults);
}

bool MapMarkersConfig::saveToFile(const std::string& path) const {
    return writeFileText(path, serialize());
}

// ============================================================================================
//  MapZoomConfig (LeaveretsQoL/unlimited_map_zoom/config.json)
// ============================================================================================
JsonValue MapZoomConfig::toJson() const {
    JsonValue root = JsonValue::makeObject();
    root.set("min_zoom", JsonValue::makeNumber(minZoom));
    root.set("max_zoom", JsonValue::makeNumber(maxZoom));
    root.set("max_zoom_interior", JsonValue::makeNumber(maxZoomInterior));
    root.set("far_clip", JsonValue::makeNumber(farClip));
    return root;
}

bool MapZoomConfig::fromJson(const JsonValue& root, std::string* warn, bool* outMissingKeys) {
    if (outMissingKeys) *outMissingKeys = false;
    if (!root.isObject()) {
        if (warn) *warn = "unlimited_map_zoom config root is not a JSON object";
        return false;
    }
    bool missing = !root.find("min_zoom") || !root.find("max_zoom") ||
                   !root.find("max_zoom_interior") || !root.find("far_clip");
    const float rawMin = float(root.getNumber("min_zoom", minZoom));
    const float rawMax = float(root.getNumber("max_zoom", maxZoom));
    const float rawInt = float(root.getNumber("max_zoom_interior", maxZoomInterior));
    const float rawFar = float(root.getNumber("far_clip", farClip));
    const MapZoomLimits s = sanitizeMapZoomLimits(rawMin, rawMax, rawInt, rawFar);
    minZoom = s.minZoom;
    maxZoom = s.maxZoom;
    maxZoomInterior = s.maxZoomInterior;
    farClip = s.farClip;
    if (outMissingKeys) *outMissingKeys = missing;
    return true;
}

std::string MapZoomConfig::serialize() const {
    auto jn = [](double n) { return JsonValue::makeNumber(n).dump(0); };
    std::ostringstream out;
    out << "// leaveret's QoL - Unlimited Map Zoom Configuration (live hot-reloads on save)\n"
        << "{\n"
        << "  // How far OUT you can zoom on the Pause Map (smaller = further out; stock is 0.04).\n"
        << "  \"min_zoom\": " << jn(minZoom) << ",\n"
        << "  // How far IN you can zoom outdoors (larger = closer in; stock is 1.2).\n"
        << "  \"max_zoom\": " << jn(maxZoom) << ",\n"
        << "  // How far IN you can zoom inside interiors (stock is 6.5).\n"
        << "  \"max_zoom_interior\": " << jn(maxZoomInterior) << ",\n"
        << "  // 3D Pause Map far-clip distance in meters (stock is 30000; prevents clipping below 0.033).\n"
        << "  \"far_clip\": " << jn(farClip) << "\n"
        << "}\n";
    return out.str();
}

bool MapZoomConfig::deserialize(const std::string& text, std::string* err, bool* outMissingKeys) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    bool missing = false;
    if (!fromJson(root, err, &missing)) return false;
    const bool hasComments = (text.find("//") != std::string::npos || text.find("/*") != std::string::npos);
    if (outMissingKeys) *outMissingKeys = missing || !hasComments;
    return true;
}

bool MapZoomConfig::loadFromFile(const std::string& path, std::string* err, bool* outMissingKeys) {
    std::string text;
    if (!readFileText(path, &text, err)) return false;
    return deserialize(text, err, outMissingKeys);
}

bool MapZoomConfig::saveToFile(const std::string& path) const {
    return writeFileText(path, serialize());
}

// ============================================================================================
//  ModPaths
// ============================================================================================
ModPaths ModPaths::fromBaseDir(const std::string& baseDir, char sep) {
    ModPaths p{};
    const std::string base = ensureTrailingSep(baseDir, sep);
    p.rootDir = base + "LeaveretsQoL" + sep;
    p.mainConfigPath = p.rootDir + "LeaveretsQoL.json";
    p.markersDir = p.rootDir + "custom_markers" + sep;
    p.markersConfigPath = p.markersDir + "config.json";
    p.iconsCatalogPath = p.markersDir + "icons.txt";
    p.colorsCatalogPath = p.markersDir + "colors.txt";
    p.mapZoomDir = p.rootDir + "unlimited_map_zoom" + sep;
    p.mapZoomConfigPath = p.mapZoomDir + "config.json";
    p.bgEcoDir = p.rootDir + "background_eco" + sep;
    p.bgEcoConfigPath = p.bgEcoDir + "config.json";
    p.responsiveMinimapDir = p.rootDir + "responsive_minimap" + sep;
    p.responsiveMinimapConfigPath = p.responsiveMinimapDir + "config.json";
    p.permanentHudDir = p.rootDir + "permanent_hud_elements" + sep;
    p.permanentHudConfigPath = p.permanentHudDir + "config.json";
    p.permanentHudCatalogPath = p.permanentHudDir + "elements.txt";
    p.reduceUiBlurDir = p.rootDir + "reduce_ui_blur" + sep;
    p.reduceUiBlurConfigPath = p.reduceUiBlurDir + "config.json";
    return p;
}

std::string ModPaths::resolveMarkersDataPath(const std::string& dataFile, char sep) const {
    if (dataFile.empty()) return ensureTrailingSep(markersDir, sep) + "markers.json";
    if (isAbsolutePath(dataFile)) return dataFile;
    return ensureTrailingSep(markersDir, sep) + dataFile;
}

}  // namespace lqol
