#include "marker_store.h"
#include "json.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace lqol {
namespace {

constexpr float kRangeHysteresisMeters = 5.0f;

std::string toLower(const std::string& s) {
    std::string r = s;
    for (char& c : r) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return r;
}

bool parseHexHash(const std::string& s, uint32_t* out) {
    if (s.size() <= 2 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    char* end = nullptr;
    const unsigned long v = std::strtoul(s.c_str() + 2, &end, 16);
    if (!end || *end != '\0') return false;
    *out = uint32_t(v);
    return true;
}

float dist2D(Vec3 a, Vec3 b) {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

}  // namespace

uint32_t resolveStyleHash(const std::string& styleName) {
    const std::string s = toLower(styleName);
    uint32_t raw = 0;
    if (parseHexHash(s, &raw) && raw != 0) return raw;
    if (s.empty() || s == "player_marker" || s == "poi" || s == "pin") return kStylePlayerMarker;
    if (s == "marker" || s == "safehouse" || s == "house") return kStyleSafehouse;
    if (s == "store") return kStyleStore;
    if (s == "activity") return kStyleActivity;
    if (s == "friendly" || s == "blue_dot") return kStyleFriendly;
    if (s == "objective" || s == "dot") return kStyleObjective;
    if (s == "waypoint" || s == "destination") return kStyleWaypoint;
    if (s.rfind("blip_style_", 0) == 0) return joaat32(s);
    return kStylePlayerMarker;
}

uint32_t resolveRangeModifierHash(const std::string& rangeName) {
    const std::string s = toLower(rangeName);
    if (s.empty() || s == "default" || s == "none" || s == "native") return 0;
    uint32_t raw = 0;
    if (parseHexHash(s, &raw)) return raw;
    if (s == "pause_only" || s == "pause_map_only" || s == "map_only") return kModPauseMapOnly;
    if (s == "short" || s == "short_range") return kModShortRange;
    if (s == "medium" || s == "medium_range") return kModMediumRange;
    if (s == "long" || s == "long_range") return kModLongRange;
    if (s == "always" || s == "edge" || s == "radar_edge_always") return kModRadarEdgeAlways;
    if (s.rfind("blip_modifier_", 0) == 0 || s.rfind("auto_modifier_", 0) == 0) return joaat32(s);
    return 0;
}

void MarkerManager::setActiveColorFromConfig(const ColorValue& color) {
    m_activeColor = color;
}

std::string MarkerManager::activeColorDisplayName() const {
    return colorDisplayName(m_activeColor);
}

std::string MarkerManager::serializeMarkers() const {
    JsonValue root = JsonValue::makeObject();
    root.set("active_color", colorToJson(m_activeColor));

    JsonValue arr = JsonValue::makeArray();
    for (const MarkerEntry& m : m_markers) {
        JsonValue item = JsonValue::makeObject();
        item.set("id", JsonValue::makeInt(int64_t(m.id)));
        item.set("label", JsonValue::makeString(m.label.empty() ? "Custom Marker" : m.label));
        item.set("x", JsonValue::makeNumber(m.pos.x));
        item.set("y", JsonValue::makeNumber(m.pos.y));
        item.set("z", JsonValue::makeNumber(m.pos.z));
        item.set("style", JsonValue::makeString(m.style));
        if (m.iconId >= 0) {
            item.set("icon", JsonValue::makeInt(m.iconId));
        } else {
            item.set("icon", JsonValue::makeString(m.iconRaw));
        }
        item.set("color", colorToJson(m.color));
        arr.push(std::move(item));
    }
    root.set("markers", std::move(arr));
    return root.dump(2);
}

bool MarkerManager::deserializeMarkers(const std::string& text, std::string* err) {
    JsonValue root;
    if (!JsonValue::parse(text, &root, err)) return false;
    if (!root.isObject()) {
        if (err) *err = "markers root is not an object";
        return false;
    }

    if (const JsonValue* ac = root.find("active_color")) {
        ColorValue parsed{};
        if (parseColorJson(*ac, &parsed)) m_activeColor = parsed;
    }

    std::vector<MarkerEntry> loaded;
    uint64_t maxId = 0;
    if (const JsonValue* arr = root.find("markers"); arr && arr->isArray()) {
        for (const JsonValue& elem : arr->asArray()) {
            if (!elem.isObject()) continue;
            MarkerEntry m{};
            m.id = uint64_t(std::max<int64_t>(0, elem.getInt("id", 0)));
            m.label = elem.getString("label", "Custom Marker");
            if (m.label.empty()) m.label = "Custom Marker";
            m.pos.x = float(elem.getNumber("x", 0.0));
            m.pos.y = float(elem.getNumber("y", 0.0));
            m.pos.z = float(elem.getNumber("z", 0.0));
            if (!std::isfinite(m.pos.x) || !std::isfinite(m.pos.y) || !std::isfinite(m.pos.z)) continue;
            m.style = elem.getString("style", "player_marker");
            if (const JsonValue* iconVal = elem.find("icon")) {
                if (iconVal->isNumber()) {
                    if (!parseIconSelector(int(iconVal->asInt(97)), &m.iconId, &m.iconRaw)) {
                        m.iconId = 97;
                        m.iconRaw.clear();
                    }
                } else if (iconVal->isString()) {
                    if (!parseIconSelector(iconVal->asString(), &m.iconId, &m.iconRaw)) {
                        m.iconId = 97;
                        m.iconRaw.clear();
                    }
                }
            } else {
                m.iconId = 97;
                m.iconRaw.clear();
            }
            if (const JsonValue* colVal = elem.find("color")) {
                if (!parseColorJson(*colVal, &m.color)) m.color = ColorValue{};
            }
            if (m.id == 0) m.id = maxId + 1;
            maxId = std::max(maxId, m.id);
            loaded.push_back(std::move(m));
        }
    }
    m_markers = std::move(loaded);
    m_nextId = maxId + 1;
    return true;
}

bool MarkerManager::loadMarkers(const std::string& path, std::string* err) {
    std::ifstream f(path, std::ios::in | std::ios::binary);
    if (!f) {
        if (err) *err = "markers file not found";
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    return deserializeMarkers(ss.str(), err);
}

bool MarkerManager::saveMarkers(const std::string& path) const {
    if (path.empty()) return false;
    std::ofstream f(path, std::ios::out | std::ios::binary | std::ios::trunc);
    if (!f) return false;
    const std::string body = serializeMarkers();
    f.write(body.data(), static_cast<std::streamsize>(body.size()));
    return f.good();
}

int MarkerManager::findNearestIndex2D(Vec3 pt, float maxRadius) const {
    int best = -1;
    float bestDist = maxRadius;
    for (size_t i = 0; i < m_markers.size(); ++i) {
        const float d = dist2D(m_markers[i].pos, pt);
        if (d <= bestDist) {
            bestDist = d;
            best = int(i);
        }
    }
    return best;
}

BlipCreateSpec MarkerManager::buildSpec(const MarkerEntry& m, const MapMarkersConfig& cfg, bool* outInitialHidden) const {
    BlipCreateSpec spec{};
    spec.pos = m.pos;
    spec.styleHash = resolveStyleHash(m.style);
    spec.spriteHash = resolveIconHash(m.iconId, m.iconRaw);
    resolveColorForBlip(m.color, &spec.colorModHash, &spec.useCustomRgb, &spec.customRgb);
    spec.label = !m.label.empty() ? m.label : (cfg.markerLabel.empty() ? "Custom Marker" : cfg.markerLabel);
    spec.useFilterRow = cfg.pauseMapFilterRow;
    spec.filterRowLabel = cfg.filterRowLabel.empty() ? "Custom Markers" : cfg.filterRowLabel;

    bool initialHidden = false;
    if (cfg.minimapRangeMeters == 0.0f) {
        spec.rangeModHash = kModPauseMapOnly;
        initialHidden = true;
    } else if (cfg.minimapRangeMeters < 0.0f) {
        spec.rangeModHash = resolveRangeModifierHash(cfg.nativeRange);
        initialHidden = (spec.rangeModHash == kModPauseMapOnly);
    } else {
        spec.rangeModHash = 0;
        initialHidden = false;
    }
    if (outInitialHidden) *outInitialHidden = initialHidden;
    return spec;
}

int MarkerManager::spawnLiveBlip(const IMapBackend& backend, MarkerEntry& m, const MapMarkersConfig& cfg) const {
    bool initialHidden = false;
    const int id = backend.createBlip(buildSpec(m, cfg, &initialHidden));
    m.minimapHidden = initialHidden;
    return id;
}

std::string MarkerManager::onPinOrRemove(const IMapBackend& backend, bool featureEnabled, const MapMarkersConfig& cfg, const std::string& savePath) {
    if (!featureEnabled) return "leaveret's QoL: Custom Markers is disabled in LeaveretsQoL.json";
    if (!backend.isWorldReady()) return "leaveret's QoL: World not loaded yet";

    Vec3 target{};
    bool fromWaypoint = backend.getWaypoint(&target);
    if (!fromWaypoint) {
        if (!cfg.pinPlayerWhenNoWaypoint) {
            return "leaveret's QoL: Set a map waypoint first";
        }
        if (!backend.getPlayerPos(&target)) {
            return "leaveret's QoL: Could not read player position";
        }
    }

    // 1) If a waypoint is active and explicitly targeting one of our Custom Markers (via engine GPS slot 0
    //    blip check), delete THAT exact marker (even from the middle of the list).
    int targetIdx = -1;
    if (fromWaypoint) {
        for (size_t i = 0; i < m_markers.size(); ++i) {
            if (m_markers[i].liveBlipId != 0 && backend.isWaypointTargetingBlip(m_markers[i].liveBlipId)) {
                targetIdx = int(i);
                break;
            }
        }
    }
    // 2) Fallback: tight proximity match within remove_radius_meters (default 5 m).
    if (targetIdx < 0) {
        targetIdx = findNearestIndex2D(target, cfg.removeRadiusMeters);
    }

    if (targetIdx >= 0) {
        MarkerEntry& existing = m_markers[size_t(targetIdx)];
        const std::string removedLabel = existing.label.empty() ? "Custom Marker" : existing.label;
        if (existing.liveBlipId != 0) backend.removeBlip(existing.liveBlipId);
        m_markers.erase(m_markers.begin() + targetIdx);
        saveMarkers(savePath);
        if (fromWaypoint && cfg.clearWaypointAfterPin) backend.clearWaypoint();
        char buf[160];
        std::snprintf(buf, sizeof buf, "leaveret's QoL: Removed \"%s\" (%zu left)",
                      removedLabel.c_str(), m_markers.size());
        return buf;
    }

    if (cfg.maxMarkers > 0 && int(m_markers.size()) >= cfg.maxMarkers) {
        char buf[128];
        std::snprintf(buf, sizeof buf, "leaveret's QoL: Configured limit (%d) reached", cfg.maxMarkers);
        return buf;
    }

    MarkerEntry entry{};
    entry.id = m_nextId++;
    entry.label = cfg.markerLabel.empty() ? "Custom Marker" : cfg.markerLabel;
    entry.pos = target;
    entry.style = cfg.defaultStyle;
    entry.iconId = cfg.blipIconId;
    entry.iconRaw = cfg.blipIconRaw;
    entry.color = m_activeColor;
    entry.liveBlipId = spawnLiveBlip(backend, entry, cfg);

    m_markers.push_back(entry);
    saveMarkers(savePath);
    if (fromWaypoint && cfg.clearWaypointAfterPin) backend.clearWaypoint();
    updateMinimapVisibility(backend, featureEnabled, cfg);

    char buf[192];
    std::snprintf(buf, sizeof buf, "leaveret's QoL: Marker #%zu placed [%s]%s",
                  m_markers.size(), activeColorDisplayName().c_str(),
                  fromWaypoint ? "" : " (player pos)");
    return buf;
}

std::string MarkerManager::onCycleColor() {
    m_activeColor = nextCycleColor(m_activeColor);
    char buf[96];
    std::snprintf(buf, sizeof buf, "leaveret's QoL: Marker color -> %s", activeColorDisplayName().c_str());
    return buf;
}

std::string MarkerManager::onUndoLast(const IMapBackend& backend, const std::string& savePath) {
    if (m_markers.empty()) return "leaveret's QoL: No markers to undo";
    MarkerEntry last = m_markers.back();
    if (last.liveBlipId != 0) backend.removeBlip(last.liveBlipId);
    m_markers.pop_back();
    saveMarkers(savePath);
    char buf[128];
    std::snprintf(buf, sizeof buf, "leaveret's QoL: Undid last marker (%zu left)", m_markers.size());
    return buf;
}

std::string MarkerManager::onClearAll(const IMapBackend& backend, const std::string& savePath) {
    if (m_markers.empty()) return "leaveret's QoL: No markers to clear";
    const size_t n = m_markers.size();
    for (MarkerEntry& m : m_markers) {
        if (m.liveBlipId != 0) backend.removeBlip(m.liveBlipId);
    }
    m_markers.clear();
    saveMarkers(savePath);
    char buf[128];
    std::snprintf(buf, sizeof buf, "leaveret's QoL: Cleared %zu markers", n);
    return buf;
}

bool MarkerManager::findSelectedMarker(const IMapBackend& backend, const MapMarkersConfig& cfg,
                                       MarkerEntry* outEntry) const {
    if (!backend.isWorldReady()) return false;
    Vec3 wp{};
    if (!backend.getWaypoint(&wp)) return false;

    int targetIdx = -1;
    for (size_t i = 0; i < m_markers.size(); ++i) {
        if (m_markers[i].liveBlipId != 0 && backend.isWaypointTargetingBlip(m_markers[i].liveBlipId)) {
            targetIdx = int(i);
            break;
        }
    }
    if (targetIdx < 0) {
        targetIdx = findNearestIndex2D(wp, cfg.removeRadiusMeters);
    }
    if (targetIdx < 0) return false;

    if (outEntry) {
        *outEntry = m_markers[size_t(targetIdx)];
        if (outEntry->label.empty()) outEntry->label = "Custom Marker";
    }
    return true;
}

std::string MarkerManager::applyMarkerEdit(const IMapBackend& backend, const MapMarkersConfig& cfg,
                                           uint64_t markerId, const std::string& newLabel,
                                           int newIconId, const std::string& newIconRaw,
                                           const ColorValue& newColor, const std::string& savePath) {
    // Trim whitespace; keep existing label if blank so user can edit only icon/color cleanly.
    size_t a = 0;
    while (a < newLabel.size() && (newLabel[a] == ' ' || newLabel[a] == '\t' || newLabel[a] == '\r' || newLabel[a] == '\n')) ++a;
    size_t b = newLabel.size();
    while (b > a && (newLabel[b - 1] == ' ' || newLabel[b - 1] == '\t' || newLabel[b - 1] == '\r' || newLabel[b - 1] == '\n')) --b;
    const std::string trimmed = newLabel.substr(a, b - a);

    for (MarkerEntry& m : m_markers) {
        if (m.id != markerId) continue;
        if (!trimmed.empty()) m.label = trimmed;
        m.iconId = newIconId;
        m.iconRaw = newIconRaw;
        m.color = newColor;
        if (m.liveBlipId != 0) {
            backend.removeBlip(m.liveBlipId);
            m.liveBlipId = 0;
            m.minimapHidden = false;
        }
        if (backend.isWorldReady()) {
            m.liveBlipId = spawnLiveBlip(backend, m, cfg);
            updateMinimapVisibility(backend, true, cfg);
        }
        saveMarkers(savePath);
        if (cfg.clearWaypointAfterPin) {
            Vec3 wp{};
            if (backend.getWaypoint(&wp)) backend.clearWaypoint();
        }
        const IconCatalogEntry* ic = (m.iconId >= 0) ? findIconById(m.iconId) : nullptr;
        const std::string iconName = ic ? ic->displayName : (m.iconRaw.empty() ? "Default" : m.iconRaw);
        char buf[256];
        std::snprintf(buf, sizeof buf, "leaveret's QoL: Updated \"%s\" [%s, %s]",
                      m.label.c_str(), iconName.c_str(), colorDisplayName(m.color).c_str());
        return buf;
    }
    return "leaveret's QoL: Marker no longer exists";
}

int MarkerManager::syncBlips(const IMapBackend& backend, bool enabled, const MapMarkersConfig& cfg) {
    if (!enabled) {
        cleanupLiveBlips(backend);
        return 0;
    }
    if (!backend.isWorldReady()) return 0;

    int healed = 0;
    for (MarkerEntry& m : m_markers) {
        if (m.liveBlipId != 0 && backend.blipExists(m.liveBlipId)) continue;
        m.liveBlipId = spawnLiveBlip(backend, m, cfg);
        if (m.liveBlipId != 0) ++healed;
    }
    if (healed > 0) {
        updateMinimapVisibility(backend, enabled, cfg);
    }
    return healed;
}

int MarkerManager::rebuildLiveBlips(const IMapBackend& backend, bool enabled, const MapMarkersConfig& cfg,
                                    bool adoptConfigStyle, int prevDefaultIconId,
                                    const std::string& prevDefaultIconRaw,
                                    bool hasPrevDefaultColor, const ColorValue& prevDefaultColor) {
    cleanupLiveBlips(backend);
    if (adoptConfigStyle) {
        const bool iconChanged = (prevDefaultIconId != -2) &&
                                 (prevDefaultIconId != cfg.blipIconId || prevDefaultIconRaw != cfg.blipIconRaw);
        const bool colorChanged = hasPrevDefaultColor && (prevDefaultColor != cfg.defaultColor);
        if (colorChanged) {
            m_activeColor = cfg.defaultColor;
        }
        for (MarkerEntry& m : m_markers) {
            m.style = cfg.defaultStyle;
            if (iconChanged && m.iconId == prevDefaultIconId && m.iconRaw == prevDefaultIconRaw) {
                m.iconId = cfg.blipIconId;
                m.iconRaw = cfg.blipIconRaw;
            }
            if (colorChanged && m.color == prevDefaultColor) {
                m.color = cfg.defaultColor;
            }
        }
    }
    return syncBlips(backend, enabled, cfg);
}

void MarkerManager::cleanupLiveBlips(const IMapBackend& backend) {
    for (MarkerEntry& m : m_markers) {
        if (m.liveBlipId != 0) {
            backend.removeBlip(m.liveBlipId);
            m.liveBlipId = 0;
            m.minimapHidden = false;
        }
    }
}

void MarkerManager::updateMinimapVisibility(const IMapBackend& backend, bool enabled, const MapMarkersConfig& cfg) {
    if (!enabled || cfg.minimapRangeMeters <= 0.0f) return;
    if (!backend.isWorldReady() || m_markers.empty()) return;

    Vec3 playerPos{};
    if (!backend.getPlayerPos(&playerPos)) return;

    for (MarkerEntry& m : m_markers) {
        if (m.liveBlipId == 0) continue;
        const float d = dist2D(playerPos, m.pos);
        if (!m.minimapHidden && d > cfg.minimapRangeMeters + kRangeHysteresisMeters) {
            if (backend.addBlipModifier(m.liveBlipId, kModPauseMapOnly)) {
                m.minimapHidden = true;
            }
        } else if (m.minimapHidden && d <= cfg.minimapRangeMeters) {
            if (backend.removeBlipModifier(m.liveBlipId, kModPauseMapOnly)) {
                m.minimapHidden = false;
            }
        }
    }
}

}  // namespace lqol
