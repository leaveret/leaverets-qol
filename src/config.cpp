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
    root.set("general", std::move(gen));

    JsonValue feat = JsonValue::makeObject();
    feat.set("custom_markers", JsonValue::makeBool(features.customMarkers));
    feat.set("unlimited_map_zoom", JsonValue::makeBool(features.unlimitedMapZoom));
    feat.set("default_2d_map", JsonValue::makeBool(features.default2DMap));
    feat.set("above_normal_priority", JsonValue::makeBool(features.aboveNormalPriority));
    feat.set("background_eco", JsonValue::makeBool(features.backgroundEco));
    root.set("features", std::move(feat));
    return root;
}

bool MainConfig::fromJson(const JsonValue& root, std::string* warn) {
    if (!root.isObject()) {
        if (warn) *warn = "main config root is not a JSON object";
        return false;
    }

    if (const JsonValue* gen = root.find("general"); gen && gen->isObject()) {
        general.notifications = gen->getBool("notifications", general.notifications);
        general.hotReloadConfig = gen->getBool("hot_reload_config", general.hotReloadConfig);
    }
    if (const JsonValue* feat = root.find("features"); feat && feat->isObject()) {
        features.customMarkers = feat->getBool("custom_markers", features.customMarkers);
        features.unlimitedMapZoom = feat->getBool("unlimited_map_zoom", features.unlimitedMapZoom);
        features.default2DMap = feat->getBool("default_2d_map", features.default2DMap);
        features.aboveNormalPriority = feat->getBool("above_normal_priority", features.aboveNormalPriority);
        features.backgroundEco = feat->getBool("background_eco", features.backgroundEco);
    }
    return true;
}

std::string MainConfig::serialize() const { return toJson().dump(2); }

bool MainConfig::deserialize(const std::string& text, std::string* err) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    return fromJson(root, err);
}

bool MainConfig::loadFromFile(const std::string& path, std::string* err) {
    std::string text;
    if (!readFileText(path, &text, err)) return false;
    return deserialize(text, err);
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

bool MapMarkersConfig::fromJson(const JsonValue& root, std::string* warn) {
    if (!root.isObject()) {
        if (warn) *warn = "custom_markers config root is not a JSON object";
        return false;
    }

    auto readKey = [&](const JsonValue* obj, const char* field, KeyCombo& dst) {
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
    }

    if (const JsonValue* beh = root.find("behavior"); beh && beh->isObject()) {
        pinPlayerWhenNoWaypoint = beh->getBool("pin_player_when_no_waypoint", pinPlayerWhenNoWaypoint);
        clearWaypointAfterPin = beh->getBool("clear_waypoint_after_pin", clearWaypointAfterPin);
        const double rawRad = beh->getNumber("remove_radius_meters", removeRadiusMeters);
        removeRadiusMeters = float(std::clamp(rawRad, 1.0, 500.0));
        maxMarkers = std::max(0, int(beh->getInt("max_markers", maxMarkers)));
    }

    if (const JsonValue* app = root.find("appearance"); app && app->isObject()) {
        pauseMapFilterRow = app->getBool("pause_map_filter_row", pauseMapFilterRow);
        const std::string frl = app->getString("filter_row_label", filterRowLabel);
        if (!frl.empty()) filterRowLabel = frl;
        defaultStyle = app->getString("default_style", defaultStyle);
        if (const JsonValue* iconVal = app->find("blip_icon")) {
            if (iconVal->isNumber()) {
                if (!parseIconSelector(int(iconVal->asInt(1)), &blipIconId, &blipIconRaw) && warn) {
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
    }

    if (const JsonValue* st = root.find("storage"); st && st->isObject()) {
        const std::string df = st->getString("data_file", dataFile);
        if (!df.empty()) dataFile = df;
    }
    return true;
}

std::string MapMarkersConfig::serialize() const { return toJson().dump(2); }

bool MapMarkersConfig::deserialize(const std::string& text, std::string* err) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    return fromJson(root, err);
}

bool MapMarkersConfig::loadFromFile(const std::string& path, std::string* err) {
    std::string text;
    if (!readFileText(path, &text, err)) return false;
    return deserialize(text, err);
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

bool MapZoomConfig::fromJson(const JsonValue& root, std::string* warn) {
    if (!root.isObject()) {
        if (warn) *warn = "unlimited_map_zoom config root is not a JSON object";
        return false;
    }
    const float rawMin = float(root.getNumber("min_zoom", minZoom));
    const float rawMax = float(root.getNumber("max_zoom", maxZoom));
    const float rawInt = float(root.getNumber("max_zoom_interior", maxZoomInterior));
    const float rawFar = float(root.getNumber("far_clip", farClip));
    const MapZoomLimits s = sanitizeMapZoomLimits(rawMin, rawMax, rawInt, rawFar);
    minZoom = s.minZoom;
    maxZoom = s.maxZoom;
    maxZoomInterior = s.maxZoomInterior;
    farClip = s.farClip;
    return true;
}

std::string MapZoomConfig::serialize() const { return toJson().dump(2); }

bool MapZoomConfig::deserialize(const std::string& text, std::string* err) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    return fromJson(root, err);
}

bool MapZoomConfig::loadFromFile(const std::string& path, std::string* err) {
    std::string text;
    if (!readFileText(path, &text, err)) return false;
    return deserialize(text, err);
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
    return p;
}

std::string ModPaths::resolveMarkersDataPath(const std::string& dataFile, char sep) const {
    if (dataFile.empty()) return ensureTrailingSep(markersDir, sep) + "markers.json";
    if (isAbsolutePath(dataFile)) return dataFile;
    return ensureTrailingSep(markersDir, sep) + dataFile;
}

}  // namespace lqol
