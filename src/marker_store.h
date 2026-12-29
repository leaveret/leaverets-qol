#pragma once
#include "colors.h"
#include "config.h"
#include "icons.h"

#include <cstdint>
#include <string>
#include <vector>

namespace lqol {

// Verified GTA VI 1.0.2.1 runtime style & modifier hashes (from game_ui_styles.luau dump).
constexpr uint32_t kStylePlayerMarker = 0x25ED0947u;  // BLIP_STYLE_PLAYER_MARKER (built-in game Marker!)
constexpr uint32_t kStyleSafehouse = 0xFA79D23Fu;     // BLIP_STYLE_SAFEHOUSE
constexpr uint32_t kStyleStore = 0xFF09764Cu;         // BLIP_STYLE_STORE
constexpr uint32_t kStyleActivity = 0xC277C3A0u;      // BLIP_STYLE_ACTIVITY
constexpr uint32_t kStyleFriendly = 0xFAAB68A9u;      // BLIP_STYLE_FRIENDLY
constexpr uint32_t kStyleObjective = 0x1857A152u;     // BLIP_STYLE_OBJECTIVE
constexpr uint32_t kStyleWaypoint = 0x85C4987Bu;      // BLIP_STYLE_WAYPOINT

constexpr uint32_t kModPauseMapOnly = 0xB170E8AFu;    // BLIP_MODIFIER_PAUSE_MAP_ONLY
constexpr uint32_t kModShortRange = 0x52521B55u;      // BLIP_MODIFIER_SHORT_RANGE
constexpr uint32_t kModMediumRange = 0x9048DBB1u;     // BLIP_MODIFIER_MEDIUM_RANGE
constexpr uint32_t kModLongRange = 0x707A120Fu;       // BLIP_MODIFIER_LONG_RANGE
constexpr uint32_t kModRadarEdgeAlways = 0x32850803u; // BLIP_MODIFIER_RADAR_EDGE_ALWAYS

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct MarkerEntry {
    uint64_t id = 0;
    std::string label = "Custom Marker";
    Vec3 pos{};
    std::string style = "player_marker";
    int iconId = 97;           // numeric ID from icons.txt (-1 = use iconRaw; default 97 = Marker: Diamond)
    std::string iconRaw;       // optional custom 0xXXXXXXXX / blip_* when iconId == -1
    ColorValue color{};        // preset ID 0..11 (1=Gold .. 11=Black) or custom #RRGGBB
    int liveBlipId = 0;         // runtime only, not persisted
    bool minimapHidden = false; // runtime only: tracks dynamic BLIP_MODIFIER_PAUSE_MAP_ONLY state
};

struct BlipCreateSpec {
    Vec3 pos{};
    uint32_t styleHash = 0;        // verified 1.0.2.1 blip_style_* hash
    uint32_t spriteHash = 0;       // 0 = style's own sprite
    uint32_t colorModHash = 0;     // 0 = style's own color or custom RGB
    bool useCustomRgb = false;     // true for Black (#000000) and custom #RRGGBB via VISE map_style_add
    uint32_t customRgb = 0;        // 0xRRGGBB when useCustomRgb is true
    uint32_t rangeModHash = 0;     // 0 = style's own range; or BLIP_MODIFIER_* range/pause_only
    std::string label = "Custom Marker";   // per-marker hover label shown on pause map
    bool useFilterRow = true;              // register under Pause Map's custom filter row
    std::string filterRowLabel = "Custom Markers";
};

// Verified GTA VI 1.0.2.1 blip style and range modifier helpers (accept names or raw 0xXXXXXXXX hashes).
uint32_t resolveStyleHash(const std::string& styleName);
uint32_t resolveRangeModifierHash(const std::string& rangeName);

class IMapBackend {
public:
    virtual ~IMapBackend() = default;

    virtual bool isWorldReady() const = 0;
    virtual bool getWaypoint(Vec3* out) const = 0;
    virtual bool isWaypointTargetingBlip(int blipId) const = 0;
    virtual void clearWaypoint() const = 0;
    virtual bool getPlayerPos(Vec3* out) const = 0;
    virtual int createBlip(const BlipCreateSpec& spec) const = 0;
    virtual bool blipExists(int blipId) const = 0;
    virtual void removeBlip(int blipId) const = 0;
    virtual bool addBlipModifier(int blipId, uint32_t modifierHash) const = 0;
    virtual bool removeBlipModifier(int blipId, uint32_t modifierHash) const = 0;
};

class MarkerManager {
public:
    void setActiveColorFromConfig(const ColorValue& color);
    const ColorValue& activeColor() const { return m_activeColor; }
    std::string activeColorDisplayName() const;

    bool loadMarkers(const std::string& path, std::string* err = nullptr);
    bool saveMarkers(const std::string& path) const;
    std::string serializeMarkers() const;
    bool deserializeMarkers(const std::string& text, std::string* err = nullptr);

    // Actions triggered by hotkeys on the script fiber.
    std::string onPinOrRemove(const IMapBackend& backend, bool featureEnabled, const MapMarkersConfig& cfg, const std::string& savePath);
    std::string onCycleColor();
    std::string onUndoLast(const IMapBackend& backend, const std::string& savePath);
    std::string onClearAll(const IMapBackend& backend, const std::string& savePath);

    // Finds the Custom Marker currently selected by the player's map waypoint (exact GPS blip match
    // or within remove_radius_meters). Used by Ctrl+K in-game marker editor.
    bool findSelectedMarker(const IMapBackend& backend, const MapMarkersConfig& cfg,
                            MarkerEntry* outEntry) const;
    std::string applyMarkerEdit(const IMapBackend& backend, const MapMarkersConfig& cfg,
                                uint64_t markerId, const std::string& newLabel,
                                int newIconId, const std::string& newIconRaw,
                                const ColorValue& newColor, const std::string& savePath);

    // Ensures all persisted markers exist as live blips when enabled (heals after save loads/cutscenes),
    // or removes live blips when disabled (without deleting persisted markers).
    int syncBlips(const IMapBackend& backend, bool enabled, const MapMarkersConfig& cfg);
    int rebuildLiveBlips(const IMapBackend& backend, bool enabled, const MapMarkersConfig& cfg,
                         bool adoptConfigStyle = false, int prevDefaultIconId = -2,
                         const std::string& prevDefaultIconRaw = "",
                         bool hasPrevDefaultColor = false, const ColorValue& prevDefaultColor = ColorValue{});
    void cleanupLiveBlips(const IMapBackend& backend);

    // Enforces custom minimap_range_meters (>0: dynamic toggle of BLIP_MODIFIER_PAUSE_MAP_ONLY by 2D distance).
    void updateMinimapVisibility(const IMapBackend& backend, bool enabled, const MapMarkersConfig& cfg);

    size_t count() const { return m_markers.size(); }
    const std::vector<MarkerEntry>& markers() const { return m_markers; }

private:
    std::vector<MarkerEntry> m_markers;
    uint64_t m_nextId = 1;
    ColorValue m_activeColor{};

    int findNearestIndex2D(Vec3 pt, float maxRadius) const;
    BlipCreateSpec buildSpec(const MarkerEntry& m, const MapMarkersConfig& cfg, bool* outInitialHidden = nullptr) const;
    int spawnLiveBlip(const IMapBackend& backend, MarkerEntry& m, const MapMarkersConfig& cfg) const;
};

}  // namespace lqol
