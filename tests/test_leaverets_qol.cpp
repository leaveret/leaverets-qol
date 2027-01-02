#include "background_eco.h"
#include "blip_preview.h"
#include "update_checker.h"
#include "colors.h"
#include "config.h"
#include "hud_reveal_toggle.h"
#include "icons.h"
#include "json.h"
#include "keys.h"
#include "map_zoom.h"
#include "marker_store.h"
#include "permanent_hud.h"
#include "reduce_ui_blur.h"
#include "responsive_minimap.h"
#include "text_input.h"
#include "toast.h"
#include "ttpf.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>

using namespace lqol;

namespace {

struct MockBlip {
    Vec3 pos;
    uint32_t style = 0;
    uint32_t sprite = 0;
    uint32_t color = 0;
    bool useCustomRgb = false;
    uint32_t customRgb = 0;
    uint32_t rangeMod = 0;
    std::string label;
    bool useFilterRow = false;
    std::string filterRowLabel;
    std::set<uint32_t> modifiers;
};

class MockMapBackend final : public IMapBackend {
public:
    bool worldReady = true;
    bool hasWaypoint = false;
    Vec3 waypoint{};
    int waypointTargetBlipId = 0;
    Vec3 playerPos{100.0f, 200.0f, 25.0f};
    mutable int nextBlipId = 100;
    mutable std::map<int, MockBlip> blips;
    mutable int clearWaypointCalls = 0;

    bool isWorldReady() const override { return worldReady; }
    bool getWaypoint(Vec3* out) const override {
        if (!hasWaypoint) return false;
        *out = waypoint;
        return true;
    }
    bool isWaypointTargetingBlip(int blipId) const override {
        return hasWaypoint && waypointTargetBlipId != 0 && waypointTargetBlipId == blipId;
    }
    void clearWaypoint() const override {
        const_cast<MockMapBackend*>(this)->hasWaypoint = false;
        const_cast<MockMapBackend*>(this)->waypointTargetBlipId = 0;
        ++clearWaypointCalls;
    }
    bool getPlayerPos(Vec3* out) const override {
        if (!worldReady) return false;
        *out = playerPos;
        return true;
    }
    int createBlip(const BlipCreateSpec& spec) const override {
        const int id = nextBlipId++;
        MockBlip mb{spec.pos, spec.styleHash, spec.spriteHash, spec.colorModHash,
                    spec.useCustomRgb, spec.customRgb, spec.rangeModHash,
                    spec.label, spec.useFilterRow, spec.filterRowLabel, {}};
        if (spec.rangeModHash != 0) mb.modifiers.insert(spec.rangeModHash);
        if (spec.colorModHash != 0) mb.modifiers.insert(spec.colorModHash);
        blips[id] = std::move(mb);
        return id;
    }
    bool blipExists(int blipId) const override { return blips.find(blipId) != blips.end(); }
    void removeBlip(int blipId) const override { blips.erase(blipId); }
    bool addBlipModifier(int blipId, uint32_t modifierHash) const override {
        auto it = blips.find(blipId);
        if (it == blips.end()) return false;
        it->second.modifiers.insert(modifierHash);
        return true;
    }
    bool removeBlipModifier(int blipId, uint32_t modifierHash) const override {
        auto it = blips.find(blipId);
        if (it == blips.end()) return false;
        it->second.modifiers.erase(modifierHash);
        return true;
    }
};

void testJsonParserAndComments() {
    const std::string jsonc = R"({
        // Line comment
        "schema_version": 5,
        /* Block comment */
        "nested": {
            "flag": true,
            "items": [1, 2.5, "hello \"world\"",],
        },
    })";
    JsonValue v;
    std::string err;
    assert(JsonValue::parse(jsonc, &v, &err));
    assert(v.getInt("schema_version", 0) == 5);
    const JsonValue* nested = v.find("nested");
    assert(nested && nested->getBool("flag", false));
    const JsonValue* items = nested->find("items");
    assert(items && items->isArray() && items->asArray().size() == 3);
    assert(items->asArray()[2].asString() == "hello \"world\"");

    JsonValue reparsed;
    assert(JsonValue::parse(v.dump(2), &reparsed, &err));
    assert(reparsed.find("nested")->find("items")->asArray()[2].asString() == "hello \"world\"");
    std::printf("[PASS] testJsonParserAndComments\n");
}

void testKeyCombos() {
    KeyCombo k{}, sk{}, ak{}, csf7{}, empty{};
    assert(parseKeyCombo("K", &k));
    assert(parseKeyCombo("Shift+K", &sk));
    assert(parseKeyCombo("Alt+K", &ak));
    assert(parseKeyCombo("Ctrl+Shift+F7", &csf7));
    assert(parseKeyCombo("", &empty) && !empty.valid());

    assert(k.matches('K', false, false, false));
    assert(!k.matches('K', false, true, false));
    assert(sk.matches('K', false, true, false));
    assert(ak.matches('K', false, false, true));
    assert(csf7.matches(0x76, true, true, false));
    assert(formatKeyCombo(csf7) == "Ctrl+Shift+F7");
    std::printf("[PASS] testKeyCombos\n");
}

void testPathsAndSplitConfigsRoundTrip() {
    const ModPaths paths = ModPaths::fromBaseDir("C:\\Games\\VODKA\\plugins\\", '\\');
    assert(paths.rootDir == "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\");
    assert(paths.mainConfigPath == "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\LeaveretsQoL.json");
    assert(paths.markersDir == "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\custom_markers\\");
    assert(paths.markersConfigPath == "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\custom_markers\\config.json");
    assert(paths.iconsCatalogPath == "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\custom_markers\\icons.txt");
    assert(paths.colorsCatalogPath == "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\custom_markers\\colors.txt");
    assert(paths.mapZoomDir == "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\unlimited_map_zoom\\");
    assert(paths.mapZoomConfigPath == "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\unlimited_map_zoom\\config.json");
    assert(paths.resolveMarkersDataPath("markers.json", '\\') ==
           "C:\\Games\\VODKA\\plugins\\LeaveretsQoL\\custom_markers\\markers.json");

    MainConfig mainCfg;
    assert(mainCfg.features.customMarkers);
    assert(mainCfg.features.unlimitedMapZoom);
    assert(mainCfg.features.default2DMap);
    assert(mainCfg.features.aboveNormalPriority);
    mainCfg.general.notifications = false;
    mainCfg.features.customMarkers = false;
    mainCfg.features.unlimitedMapZoom = false;
    mainCfg.features.default2DMap = false;
    mainCfg.features.aboveNormalPriority = false;
    MainConfig mainLoaded;
    std::string err;
    assert(mainLoaded.deserialize(mainCfg.serialize(), &err));
    assert(!mainLoaded.general.notifications);
    assert(!mainLoaded.features.customMarkers);
    assert(!mainLoaded.features.unlimitedMapZoom);
    assert(!mainLoaded.features.default2DMap);
    assert(!mainLoaded.features.aboveNormalPriority);

    MapZoomConfig zcfg;
    assert(std::fabs(zcfg.minZoom - 0.015f) < 1e-4f);
    assert(std::fabs(zcfg.maxZoom - 25.0f) < 1e-4f);
    assert(std::fabs(zcfg.maxZoomInterior - 13.0f) < 1e-4f);
    assert(std::fabs(zcfg.farClip - 500000.0f) < 1.0f);
    zcfg.minZoom = 0.005f;
    zcfg.maxZoom = 250.0f;
    zcfg.maxZoomInterior = 150.0f;
    zcfg.farClip = 800000.0f;
    MapZoomConfig zloaded;
    assert(zloaded.deserialize(zcfg.serialize(), &err));
    assert(std::fabs(zloaded.minZoom - 0.005f) < 1e-4f);
    assert(std::fabs(zloaded.maxZoom - 250.0f) < 1e-4f);
    assert(std::fabs(zloaded.maxZoomInterior - 150.0f) < 1e-4f);
    assert(std::fabs(zloaded.farClip - 800000.0f) < 1.0f);

    // Map zoom sanitizer, auto far-clip scaling, and x64 hook/far-clip signature checks.
    const MapZoomLimits clamped = sanitizeMapZoomLimits(0.0f, 5000.0f, -2.0f, 100.0f);
    assert(clamped.minZoom >= 0.001f && clamped.maxZoom <= 1000.0f && clamped.maxZoomInterior >= 1.0f);
    assert(clamped.farClip >= kStockMapFarClip);
    assert(effectiveFarClipForZoom(clamped) >= 2000000.0f);
    assert(matchesUpdateViewportPrologue(kMapUpdateViewportPrologue.data(), kMapUpdateViewportPrologue.size()));
    assert(matchesSetZoomPrologue(kMapSetZoomPrologue.data(), kMapSetZoomPrologue.size()));
    assert(matchesToggleTargetsPrologue(kMapToggleTargetsPrologue.data(), kMapToggleTargetsPrologue.size()));
    assert(matchesFarClipSignature(kMapFarClipSignature.data(), kMapFarClipSignature.size()));
    assert(matchesMapOpen2DSignature(kMapOpen2DSignature.data(), kMapOpen2DSignature.size()));
    uint8_t jmp[14] = {};
    encodeAbsJmp14(jmp, 0x00007FFBF1234567ull);
    assert(jmp[0] == 0xFF && jmp[1] == 0x25 && jmp[2] == 0x00 && jmp[5] == 0x00);
    assert(jmp[6] == 0x67 && jmp[11] == 0x7F && jmp[12] == 0x00 && jmp[13] == 0x00);

    MapMarkersConfig mcfg;
    assert(mcfg.defaultStyle == "player_marker");
    assert(mcfg.blipIconId == 97);
    assert(mcfg.blipIconRaw.empty());
    assert(mcfg.defaultColor.presetId == 11);
    assert(mcfg.renameMarkerKey.matches('K', true, false, false));
    assert(mcfg.markerLabel == "Custom Marker");
    assert(mcfg.pauseMapFilterRow);
    assert(mcfg.filterRowLabel == "Custom Markers");
    assert(mcfg.minimapRangeMeters < 0.0f);
    assert(!mcfg.undoLastKey.valid());
    assert(std::fabs(mcfg.removeRadiusMeters - 5.0f) < 0.01f);

    mcfg.removeRadiusMeters = 80.0f;
    mcfg.pauseMapFilterRow = false;
    mcfg.filterRowLabel = "My Pins";
    assert(parseColorValue("#111111", &mcfg.defaultColor));
    assert(mcfg.defaultColor.isCustomRgb && mcfg.defaultColor.customRgb == 0x111111u);
    mcfg.blipIconId = 19;  // Gun Store
    mcfg.markerLabel = "Spot";
    mcfg.minimapRangeMeters = 120.0f;
    mcfg.nativeRange = "short";
    mcfg.dataFile = "my_pins.json";
    assert(parseKeyCombo("F7", &mcfg.pinOrRemoveKey));

    MapMarkersConfig mloaded;
    const std::string serializedCfg = mcfg.serialize();
    assert(serializedCfg.find("\"blip_icon\": 19") != std::string::npos);
    assert(serializedCfg.find("\"default_color\": \"#111111\"") != std::string::npos);
    assert(serializedCfg.find("\"rename_marker\": \"Ctrl+K\"") != std::string::npos);
    assert(serializedCfg.find("blip_scale") == std::string::npos);
    assert(serializedCfg.find("cycle_sprite") == std::string::npos);
    assert(mloaded.deserialize(serializedCfg, &err));
    assert(std::fabs(mloaded.removeRadiusMeters - 80.0f) < 0.01f);
    assert(!mloaded.pauseMapFilterRow);
    assert(mloaded.filterRowLabel == "My Pins");
    assert(mloaded.defaultColor.isCustomRgb && mloaded.defaultColor.customRgb == 0x111111u);
    assert(mloaded.blipIconId == 19);
    assert(mloaded.markerLabel == "Spot");
    assert(std::fabs(mloaded.minimapRangeMeters - 120.0f) < 0.01f);
    assert(mloaded.nativeRange == "short");
    assert(mloaded.pinOrRemoveKey.vk == 0x76);
    assert(mloaded.dataFile == "my_pins.json");
    std::printf("[PASS] testPathsAndSplitConfigsRoundTrip\n");
}

void testCustomMarkersAndDynamicRange() {
    MockMapBackend backend;
    MapMarkersConfig cfg;
    cfg.removeRadiusMeters = 60.0f;
    cfg.clearWaypointAfterPin = true;
    cfg.pinPlayerWhenNoWaypoint = true;
    cfg.maxMarkers = 0;

    MarkerManager mgr;
    ColorValue gold{};
    assert(parseColorValue(1, &gold));
    mgr.setActiveColorFromConfig(gold);

    // Default uses native BLIP_STYLE_PLAYER_MARKER (0x25ED0947) + icon ID 97 (Marker: Diamond) + "Custom Marker" + Pause Map filter row.
    cfg.removeRadiusMeters = 5.0f;
    for (int i = 0; i < 25; ++i) {
        backend.hasWaypoint = true;
        backend.waypoint = Vec3{float(i) * 200.0f, 0.0f, 0.0f};
        const std::string msg = mgr.onPinOrRemove(backend, true, cfg, "");
        assert(msg.find("placed") != std::string::npos);
        assert(!backend.hasWaypoint);
    }
    assert(mgr.count() == 25);
    assert(backend.blips.size() == 25);
    const MockBlip& firstBlip = backend.blips.begin()->second;
    assert(firstBlip.style == kStylePlayerMarker);
    assert(firstBlip.sprite == joaat32("blip_marker_diamond"));
    assert(firstBlip.label == "Custom Marker");
    assert(firstBlip.useFilterRow);
    assert(firstBlip.filterRowLabel == "Custom Markers");

    // Changing config.json blip_icon to ID 17 (Bank) places new markers with Bank icon,
    // and 10 m away from marker #0 adds instead of deleting (remove_radius_meters = 5).
    cfg.blipIconId = 17;
    backend.hasWaypoint = true;
    backend.waypoint = Vec3{10.0f, 0.0f, 0.0f};
    backend.waypointTargetBlipId = 0;
    const std::string addBank = mgr.onPinOrRemove(backend, true, cfg, "");
    assert(addBank.find("placed") != std::string::npos);
    assert(mgr.count() == 26);
    assert(mgr.markers().back().iconId == 17);
    assert(backend.blips[mgr.markers().back().liveBlipId].sprite == 0x8A7166BCu);
    assert(mgr.onUndoLast(backend, "").find("Undid") != std::string::npos);
    assert(mgr.count() == 25);
    cfg.blipIconId = 1;

    // Selecting a middle marker (#12) via waypoint target blip deletes THAT exact marker, not the last one!
    const int midBlipId = mgr.markers()[12].liveBlipId;
    const uint64_t midMarkerId = mgr.markers()[12].id;
    backend.hasWaypoint = true;
    backend.waypoint = Vec3{2400.0f, 0.0f, 0.0f};
    backend.waypointTargetBlipId = midBlipId;
    const std::string delMid = mgr.onPinOrRemove(backend, true, cfg, "");
    assert(delMid.find("Removed \"Custom Marker\"") != std::string::npos);
    assert(mgr.count() == 24);
    assert(backend.blips.find(midBlipId) == backend.blips.end());
    for (const auto& m : mgr.markers()) assert(m.id != midMarkerId);

    // Clicking empty ground 30 m away from marker #0 adds a new marker instead of removing marker #0.
    backend.hasWaypoint = true;
    backend.waypoint = Vec3{30.0f, 0.0f, 0.0f};
    backend.waypointTargetBlipId = 0;
    const std::string addNear = mgr.onPinOrRemove(backend, true, cfg, "");
    assert(addNear.find("placed") != std::string::npos);
    assert(mgr.count() == 25);

    // Undo that extra marker so indices [0]=(0,0), [1]=(200,0) stay clean for range tests below.
    assert(mgr.onUndoLast(backend, "").find("Undid") != std::string::npos);
    assert(mgr.count() == 24);

    // Dynamic minimap_range_meters = 100 m: marker at (0,0) is within 100 m (visible on minimap),
    // marker at (200,0) is > 105 m (gets BLIP_MODIFIER_PAUSE_MAP_ONLY).
    cfg.minimapRangeMeters = 100.0f;
    backend.playerPos = Vec3{10.0f, 0.0f, 0.0f};
    mgr.updateMinimapVisibility(backend, true, cfg);
    const int id0 = mgr.markers()[0].liveBlipId;
    const int id1 = mgr.markers()[1].liveBlipId;
    assert(backend.blips[id0].modifiers.count(kModPauseMapOnly) == 0);
    assert(backend.blips[id1].modifiers.count(kModPauseMapOnly) == 1);

    // Move player near marker #1 at (200,0) -> marker #1 appears on minimap, marker #0 hides from minimap.
    backend.playerPos = Vec3{190.0f, 0.0f, 0.0f};
    mgr.updateMinimapVisibility(backend, true, cfg);
    assert(backend.blips[id0].modifiers.count(kModPauseMapOnly) == 1);
    assert(backend.blips[id1].modifiers.count(kModPauseMapOnly) == 0);

    // Pause-map-only mode (minimap_range_meters = 0) applies BLIP_MODIFIER_PAUSE_MAP_ONLY to all markers.
    cfg.minimapRangeMeters = 0.0f;
    assert(mgr.rebuildLiveBlips(backend, true, cfg, true) == 24);
    for (const auto& kv : backend.blips) {
        assert(kv.second.modifiers.count(kModPauseMapOnly) == 1);
    }

    // Native range preset "short" applies BLIP_MODIFIER_SHORT_RANGE (0x52521B55).
    cfg.minimapRangeMeters = -1.0f;
    cfg.nativeRange = "short";
    cfg.defaultStyle = "safehouse";
    assert(mgr.rebuildLiveBlips(backend, true, cfg, true) == 24);
    assert(backend.blips.begin()->second.style == kStyleSafehouse);
    assert(backend.blips.begin()->second.modifiers.count(kModShortRange) == 1);

    // Per-marker custom label, numeric icon ID, Black (11), and #111111 hex color persistence + custom removal toast.
    MarkerManager customNamed;
    std::string err;
    assert(customNamed.deserializeMarkers(R"({
        "active_color": 11,
        "markers": [
            {"id": 1, "label": "Secret Stash", "x": 500, "y": 600, "z": 10, "style": "player_marker", "icon": 8, "color": "#111111", "scale": 1},
            {"id": 2, "label": "La Polilla Negra", "x": 900, "y": 900, "z": 10, "style": "player_marker", "icon": 79, "color": 11, "scale": 1}
        ]
    })", &err));
    assert(customNamed.count() == 2);
    assert(customNamed.activeColor().presetId == 11);
    assert(customNamed.activeColorDisplayName() == "Black");
    assert(customNamed.markers()[0].label == "Secret Stash");
    assert(customNamed.markers()[0].iconId == 8);
    assert(customNamed.markers()[0].color.isCustomRgb && customNamed.markers()[0].color.customRgb == 0x111111u);
    assert(customNamed.markers()[1].iconId == 79);
    assert(customNamed.markers()[1].color.presetId == 11);
    assert(customNamed.syncBlips(backend, true, cfg) == 2);
    const int stashBlipId = customNamed.markers()[0].liveBlipId;
    const int gangBlipId = customNamed.markers()[1].liveBlipId;
    assert(backend.blips[stashBlipId].label == "Secret Stash");
    assert(backend.blips[stashBlipId].sprite == joaat32("blip_cash"));
    assert(backend.blips[stashBlipId].useCustomRgb && backend.blips[stashBlipId].customRgb == 0x111111u);
    assert(backend.blips[gangBlipId].sprite == 0xD313BF42u);
    assert(backend.blips[gangBlipId].useCustomRgb && backend.blips[gangBlipId].customRgb == 0x000000u);

    // Cycle color wraps through all 11 presets (1=Gold .. 10=Grey .. 11=Black -> 1=Gold).
    assert(customNamed.onCycleColor().find("Gold") != std::string::npos);
    for (int step = 0; step < 9; ++step) customNamed.onCycleColor();
    assert(customNamed.onCycleColor().find("Black") != std::string::npos);
    assert(customNamed.activeColor().presetId == 11);

    // Hot-reloading config default icon (1 -> 11) updates markers that matched old default without touching custom icons!
    cfg.blipIconId = 11;
    assert(customNamed.rebuildLiveBlips(backend, true, cfg, true, 1, "") == 2);
    assert(customNamed.markers()[0].iconId == 8);   // untouched custom icon!
    assert(customNamed.markers()[1].iconId == 79);  // untouched custom icon!
    cfg.blipIconId = 1;

    // Test findSelectedMarker + applyMarkerEdit (Ctrl+K full editor flow: Name + Icon + Color).
    backend.hasWaypoint = true;
    backend.waypoint = Vec3{500.0f, 600.0f, 10.0f};
    backend.waypointTargetBlipId = customNamed.markers()[0].liveBlipId;
    MarkerEntry selEntry{};
    assert(customNamed.findSelectedMarker(backend, cfg, &selEntry));
    assert(selEntry.id == 1 && selEntry.label == "Secret Stash" && selEntry.iconId == 8);
    ColorValue cyan{};
    assert(parseColorValue(5, &cyan));
    const std::string editMsg =
        customNamed.applyMarkerEdit(backend, cfg, selEntry.id, "  Gizli Kasa  ", 19, "", cyan, "");
    assert(editMsg.find("Updated \"Gizli Kasa\"") != std::string::npos);
    assert(customNamed.markers()[0].label == "Gizli Kasa");
    assert(customNamed.markers()[0].iconId == 19);
    assert(customNamed.markers()[0].color.presetId == 5);
    assert(backend.blips[customNamed.markers()[0].liveBlipId].label == "Gizli Kasa");
    assert(backend.blips[customNamed.markers()[0].liveBlipId].sprite == findIconById(19)->hash);
    assert(backend.blips[customNamed.markers()[0].liveBlipId].color == findColorById(5)->modifierHash);
    assert(!backend.hasWaypoint);

    // Empty label falls back safely to previous label while still applying color/icon changes.
    ColorValue customHex{};
    assert(parseColorValue("#22CC88", &customHex));
    const std::string editMsg2 =
        customNamed.applyMarkerEdit(backend, cfg, selEntry.id, "   ", 44, "", customHex, "");
    assert(editMsg2.find("Updated \"Gizli Kasa\"") != std::string::npos);
    assert(customNamed.markers()[0].label == "Gizli Kasa");
    assert(customNamed.markers()[0].iconId == 44);
    assert(customNamed.markers()[0].color.isCustomRgb && customNamed.markers()[0].color.customRgb == 0x22CC88u);
    assert(backend.blips[customNamed.markers()[0].liveBlipId].useCustomRgb);
    assert(backend.blips[customNamed.markers()[0].liveBlipId].customRgb == 0x22CC88u);

    // Re-select via waypoint & remove.
    backend.hasWaypoint = true;
    backend.waypoint = Vec3{500.0f, 600.0f, 10.0f};
    backend.waypointTargetBlipId = customNamed.markers()[0].liveBlipId;
    const std::string delStash = customNamed.onPinOrRemove(backend, true, cfg, "");
    assert(delStash.find("Removed \"Gizli Kasa\"") != std::string::npos);

    // Icon & color catalog integrity checks.
    assert(iconCatalogCount() == 263);
    assert(std::string(findIconById(0)->displayName).find("Destination") != std::string::npos);
    assert(std::string(findIconById(10)->gameName) == "blip_speech_bubble");
    assert(std::string(findIconById(44)->displayName).find("Large X") != std::string::npos);
    assert(std::string(findIconById(79)->displayName).find("La Polilla Negra") != std::string::npos);
    assert(std::string(findIconById(95)->gameName) == "blip_marker_star");
    assert(std::string(findIconById(175)->gameName) == "blip_heli");
    assert(std::string(findIconById(262)->gameName) == "blip_emoji_party");
    for (int i = 0; i < iconCatalogCount(); ++i) {
        const IconCatalogEntry& e = iconCatalogEntry(i);
        assert(e.id == i);
        assert(findIconById(i) == &e);
        if (i >= 1) {
            assert(e.gameName[0] != '\0');
            assert(joaat32(e.gameName) == e.hash);
            assert(findIconByHash(e.hash) == &e);
        }
    }
    assert(formatIconCatalogText().find("blip_marker_star") != std::string::npos);
    assert(formatIconCatalogText().find("blip_emoji_party") != std::string::npos);
    assert(colorCatalogCount() == 12);
    assert(std::string(findColorById(11)->displayName) == "Black");
    assert(formatColorCatalogText().find("#111111") != std::string::npos);
    assert(formatColorCatalogText().find("#FAB708") != std::string::npos);
    ColorValue cGold{}, cBlack{}, cHex{};
    assert(parseColorValue(1, &cGold));
    assert(parseColorValue(11, &cBlack));
    assert(parseColorValue("#44AABB", &cHex));
    assert(colorPreviewRgb(cGold) == 0xFAB708u);
    assert(colorPreviewRgb(cBlack) == 0x101014u);
    assert(colorPreviewRgb(cHex) == 0x44AABBu);
    assert(colorHexString(cHex) == "#44AABB");

    // Save/load round-trip (always serializes numeric "icon", numeric/hex "color", and "label") & clear all.
    const std::string saved = mgr.serializeMarkers();
    assert(saved.find("\"label\": \"Custom Marker\"") != std::string::npos);
    assert(saved.find("\"icon\": 97") != std::string::npos);
    assert(saved.find("\"color\": 1") != std::string::npos);
    assert(saved.find("active_sprite") == std::string::npos);
    MarkerManager reloaded;
    assert(reloaded.deserializeMarkers(saved, &err));
    assert(reloaded.count() == 24);
    assert(reloaded.onClearAll(backend, "").find("Cleared 24") != std::string::npos);
    assert(reloaded.count() == 0);
    std::printf("[PASS] testCustomMarkersAndDynamicRange\n");
}

void testTextEditBuffer() {
    TextEditBuffer buf;
    buf.reset("Custom Marker", true);
    assert(buf.selectAll && buf.value == "Custom Marker");

    // Typing replaces pre-selected initial text immediately.
    assert(buf.insertUtf8("Kasa"));
    assert(!buf.selectAll && buf.value == "Kasa" && buf.caret == 4);

    // UTF-8 Turkish characters + Backspace delete whole codepoints cleanly.
    assert(buf.insertUtf8(" \xC3\x87\xC4\x9F\xC4\xB1\xC3\xB6\xC5\x9F\xC3\xBC"));  // " Çğıöşü"
    assert(TextEditBuffer::codepointCount(buf.value) == 11);
    assert(buf.handleKey(0x08, false, false, false) == TextEditAction::Changed);  // Backspace removes 'ü'
    assert(TextEditBuffer::codepointCount(buf.value) == 10);

    // Ctrl+Backspace removes the whole second word.
    assert(buf.handleKey(0x08, true, false, false) == TextEditAction::Changed);
    assert(buf.value == "Kasa ");

    // Ctrl+A + Ctrl+V replaces all with trimmed single-line clipboard text.
    assert(buf.handleKey('A', true, false, false) == TextEditAction::None && buf.selectAll);
    assert(buf.handleKey('V', true, false, false, "  Yeni Nokta\r\nIkinci Satir") == TextEditAction::Changed);
    assert(buf.value == "  Yeni Nokta");
    assert(TextEditBuffer::trimUtf8(buf.value) == "Yeni Nokta");

    // Ctrl+C copies current value; Enter submits; Esc cancels.
    std::string copied;
    assert(buf.handleKey('C', true, false, false, "", &copied) == TextEditAction::None);
    assert(copied == "  Yeni Nokta");
    assert(buf.handleKey(0x0D, false, false, false) == TextEditAction::Submit);
    assert(buf.handleKey(0x1B, false, false, false) == TextEditAction::Cancel);
    std::printf("[PASS] testTextEditBuffer\n");
}

void testMarkerEditorState() {
    ColorValue gold{};
    assert(parseColorValue(1, &gold));

    MarkerEditorState ed;
    ed.reset(42, "Old Spot", 1, "", gold);
    assert(ed.markerId == 42);
    assert(ed.row == MarkerEditorRow::Name);
    assert(ed.nameBuf.value == "Old Spot" && ed.nameBuf.selectAll);
    assert(ed.iconId == 1);
    assert(ed.filteredIcons.size() == size_t(iconCatalogCount()));

    // Row 0 (Name): typing replaces preselected text, Turkish UTF-8 works.
    assert(ed.handleKey(0, false, false, false, "Kasa \xC5\x9E") == TextEditAction::Changed);
    assert(ed.nameBuf.value == "Kasa \xC5\x9E");

    // Down moves to Row 1 (ColorPreset); Right advances Gold(1) -> Pink(2), Left x3 wraps to Black(11).
    assert(ed.handleKey(0x28, false, false, false) == TextEditAction::None);
    assert(ed.row == MarkerEditorRow::ColorPreset);
    assert(ed.handleKey(0x27, false, false, false) == TextEditAction::Changed);
    assert(!ed.color.isCustomRgb && ed.color.presetId == 2);
    assert(ed.handleKey(0x25, false, false, false) == TextEditAction::Changed);
    assert(ed.handleKey(0x25, false, false, false) == TextEditAction::Changed);
    assert(ed.handleKey(0x25, false, false, false) == TextEditAction::Changed);
    assert(!ed.color.isCustomRgb && ed.color.presetId == 11);  // Black

    // Typing '#' on ColorPreset jumps directly to Row 2 (ColorHex).
    assert(ed.handleKey(0, false, false, false, "#") == TextEditAction::Changed);
    assert(ed.row == MarkerEditorRow::ColorHex);
    assert(ed.handleKey(0, false, false, false, "ff00aa") == TextEditAction::Changed);
    assert(ed.hexValid && ed.color.isCustomRgb && ed.color.customRgb == 0xFF00AAu);

    // Tab moves to Row 3 (Icon); typing "79" jumps directly to icon #79 (La Polilla Negra).
    assert(ed.handleKey(0x09, false, false, false) == TextEditAction::None);
    assert(ed.row == MarkerEditorRow::Icon);
    assert(ed.handleKey(0, false, false, false, "79") == TextEditAction::Changed);
    assert(ed.iconId == 79);

    // Clearing search and typing "cash" filters to Cash icon (#8).
    assert(ed.handleKey(0x08, true, false, false) == TextEditAction::Changed);
    assert(ed.iconSearchBuf.value.empty());
    assert(ed.handleKey(0, false, false, false, "cash") == TextEditAction::Changed);
    assert(ed.iconId == 8);

    // Shift+Tab cycles backward to ColorHex, Esc cancels, Enter submits full MarkerEditResult.
    assert(ed.handleKey(0x09, false, true, false) == TextEditAction::None);
    assert(ed.row == MarkerEditorRow::ColorHex);
    assert(ed.handleKey(0x1B, false, false, false) == TextEditAction::Cancel);
    assert(ed.handleKey(0x0D, false, false, false) == TextEditAction::Submit);

    const MarkerEditResult res = ed.buildResult();
    assert(res.markerId == 42);
    assert(res.label == "Kasa \xC5\x9E");
    assert(res.iconId == 8);
    assert(res.color.isCustomRgb && res.color.customRgb == 0xFF00AAu);
    std::printf("[PASS] testMarkerEditorState\n");
}

void testBlipPreviewAndTtpfHash() {
    // Verify MurmurHash3_x64_128 matches GTA VI 1.0.2.1's live TxdStore key for "blips".
    assert(ttpf::name64("blips") == 0x6D1CC0F2D54799BBull);

    // Every single catalog icon (0..94) renders a non-empty 64x64 anti-aliased silhouette,
    // and Plane (#43) has solid wing + fuselage coverage with clean transparent corners.
    for (int id = 0; id < iconCatalogCount(); ++id) {
        const IconImage img = renderFallbackIcon64(id);
        assert(img.width == 64 && img.height == 64 && img.bgra.size() == 64u * 64u);
        int opaquePx = 0;
        for (uint32_t px : img.bgra) {
            if ((px >> 24) >= 128u) ++opaquePx;
        }
        assert(opaquePx > 120 && opaquePx < 3600);
    }
    const IconImage plane = renderFallbackIcon64(43);
    // Corner must be transparent; center fuselage must be opaque.
    assert((plane.bgra[0] >> 24) == 0u);
    assert((plane.bgra[32 * 64 + 32] >> 24) == 255u);

    // Tinting into white & black produces valid premultiplied BGRA pixels with contrasting halo.
    std::vector<uint32_t> whiteOut, blackOut;
    tintIconToBgra(plane, 0xF5F5F7u, &whiteOut);
    tintIconToBgra(plane, 0x000000u, &blackOut);
    assert(whiteOut.size() == 64u * 64u && blackOut.size() == 64u * 64u);
    assert((whiteOut[32 * 64 + 32] & 0x00FFFFFFu) == 0x00F5F5F7u);
    assert((blackOut[32 * 64 + 32] >> 24) == 255u);
    assert((blackOut[32 * 64 + 32] & 0x00FFFFFFu) == 0x00000000u);

    // Multi-colored real game emblems preserve their original RGB channels instead of flattening to tint.
    IconImage colored;
    colored.width = 8;
    colored.height = 8;
    colored.fromGameStore = true;
    colored.bgra.assign(64u, 0xFF10C0F0u);
    std::vector<uint32_t> coloredOut;
    tintIconToBgra(colored, 0x000000u, &coloredOut);
    assert(coloredOut[0] == 0xFF10C0F0u);

    // SW_4KB_D deswizzle round-trips a 64x64 BC7 (16x16 blocks, 16B each = 4096B) buffer deterministically,
    // and decodeLinearDxgi handles RGBA8 (DXGI 28) cleanly.
    std::vector<uint8_t> swiz(4096u, 0u);
    for (size_t i = 0; i < swiz.size(); ++i) swiz[i] = uint8_t(i & 0xFFu);
    const auto lin = deswizzle4kbD(swiz.data(), swiz.size(), 64, 64, true, 16);
    assert(lin.size() == 4096u);
    std::vector<uint8_t> rgba(4 * 4 * 4, 0xFFu);
    rgba[0] = 0xAA; rgba[1] = 0xBB; rgba[2] = 0xCC; rgba[3] = 0xFF;
    std::vector<uint32_t> bgra;
    assert(ttpf::decodeLinearDxgi(rgba.data(), rgba.size(), 4, 4, 28, &bgra));
    assert(bgra[0] == 0xFFAABBCCu);

    // Prefix-probe inflate (outConsumed == nullptr) stops cleanly at maxOut even on truncated streams.
    // Stored zlib block holding "ABCDEFGH" (8 bytes), truncated after first 4 payload bytes -> maxOut=4 succeeds!
    const uint8_t partialZlib[] = {0x78, 0x01, 0x01, 0x08, 0x00, 0xF7, 0xFF, 'A', 'B', 'C', 'D'};
    std::vector<uint8_t> prefix;
    assert(ttpf::inflateZlibStream(partialZlib, sizeof(partialZlib), &prefix, 4, nullptr, nullptr));
    assert(prefix.size() == 4 && prefix[0] == 'A' && prefix[3] == 'D');

    // Every catalog icon #1..94 has a real GTA VI internal blip_* name and hashes match joaat32.
    for (int id = 1; id < iconCatalogCount(); ++id) {
        const IconCatalogEntry* e = findIconById(id);
        assert(e && e->gameName && e->gameName[0] != '\0');
        assert(joaat32(e->gameName) == e->hash);
    }
    assert(findIconIdByToken("blip_location_bar_rusty_anchor") == 89);
    assert(findIconIdByToken("blip_gang_pollilanegra") == 79);
    std::printf("[PASS] testBlipPreviewAndTtpfHash\n");
}

void testBackgroundEcoConfigAndPacing() {
    // MainConfig & ModPaths include background_eco by default.
    const ModPaths paths = ModPaths::fromBaseDir("C:\\Game\\plugins\\", '\\');
    assert(paths.bgEcoConfigPath == "C:\\Game\\plugins\\LeaveretsQoL\\background_eco\\config.json");

    // In-memory PCM scaling helpers (used by transient WASAPI / Spatial Audio hooks).
    float fSamples[4] = {1.0f, -0.5f, 0.25f, -1.0f};
    scalePcmFloat32(fSamples, 4, 0.2f);
    assert(std::fabs(fSamples[0] - 0.2f) < 1e-5f && std::fabs(fSamples[1] + 0.1f) < 1e-5f);
    scalePcmFloat32(fSamples, 4, 0.0f);
    assert(fSamples[0] == 0.0f && fSamples[3] == 0.0f);

    int16_t iSamples[4] = {10000, -20000, 1000, -1000};
    scalePcmInt16(iSamples, 4, 0.15f);
    assert(iSamples[0] == 1500 && iSamples[1] == -3000);
    scalePcmInt16(iSamples, 4, 0.0f);
    assert(iSamples[0] == 0 && iSamples[1] == 0);

    MainConfig mc;
    assert(mc.features.backgroundEco == true);
    mc.features.backgroundEco = false;
    MainConfig mc2;
    assert(mc2.deserialize(mc.serialize()));
    assert(mc2.features.backgroundEco == false);

    // BackgroundEcoConfig defaults & JSON round-trip + clamping.
    BackgroundEcoConfig def{};
    assert(def.trigger == EcoTriggerMode::Unfocused);
    assert(def.delayMs == 0);
    assert(def.targetFps == 5);
    assert(def.audioMode == EcoAudioMode::Mute);
    assert(def.dimVolumePercent == 15);
    assert(def.lowerCpuPriority == true);
    assert(def.ecoQos == true);
    assert(def.autoPause == false);

    BackgroundEcoConfig parsed{};
    assert(parsed.deserialize(R"({
      "trigger": "minimized",
      "delay_ms": 999999,
      "target_fps": 2,
      "audio_mode": "dim",
      "dim_volume_percent": 150,
      "lower_cpu_priority": false,
      "eco_qos": false,
      "auto_pause": true
    })"));
    assert(parsed.trigger == EcoTriggerMode::Minimized);
    assert(parsed.delayMs == 30000);
    assert(parsed.targetFps == 5);
    assert(parsed.audioMode == EcoAudioMode::Dim);
    assert(parsed.dimVolumePercent == 100);
    assert(!parsed.lowerCpuPriority && !parsed.ecoQos && parsed.autoPause);

    BackgroundEcoConfig disabledFps{};
    assert(disabledFps.deserialize(R"({"target_fps": 0, "audio_mode": "none"})"));
    assert(disabledFps.targetFps == 0);
    assert(disabledFps.audioMode == EcoAudioMode::None);

    // Deficit-only sleep math never double-throttles and never exceeds 200 ms.
    assert(computeBackgroundSleepMs(16.0, 0) == 0);
    assert(computeBackgroundSleepMs(16.0, 5) == 184);
    assert(computeBackgroundSleepMs(100.0, 5) == 100);
    assert(computeBackgroundSleepMs(200.0, 5) == 0);
    assert(computeBackgroundSleepMs(260.0, 5) == 0);
    assert(computeBackgroundSleepMs(0.0, 5) == 200);
    assert(computeBackgroundSleepMs(10.0, 15) == 57);

    // Focus state machine: zero delay instant trigger, no trigger without game window, minimized mode.
    BackgroundEcoFocusState st;
    assert(!st.update(false, false, false, 1000, def));
    assert(st.update(true, false, false, 1000, def));   // unfocused -> instant active (delay 0)
    assert(!st.update(true, true, false, 1050, def));   // focused -> instant restore

    BackgroundEcoConfig delayed = def;
    delayed.delayMs = 1500;
    assert(!st.update(true, false, false, 2000, delayed));
    assert(!st.update(true, false, false, 3499, delayed));
    assert(st.update(true, false, false, 3500, delayed));
    assert(!st.update(true, true, false, 3550, delayed));

    BackgroundEcoConfig minOnly = def;
    minOnly.trigger = EcoTriggerMode::Minimized;
    assert(!st.update(true, false, false, 4000, minOnly));
    assert(st.update(true, false, true, 4000, minOnly));
    assert(!st.update(true, true, false, 4050, minOnly));
    std::printf("[PASS] testBackgroundEcoConfigAndPacing\n");
}

void testUpdateCheckerAndSemVer() {
    MainConfig mc;
    assert(mc.general.checkForUpdates == true);
    mc.general.checkForUpdates = false;
    const std::string mcText = mc.serialize();
    assert(mcText.find("//") != std::string::npos);
    MainConfig mc2;
    bool missingMain = true;
    assert(mc2.deserialize(mcText, nullptr, &missingMain));
    assert(!missingMain);
    assert(mc2.general.checkForUpdates == false);

    // Older LeaveretsQoL.json missing newly added keys sets outMissingKeys=true while preserving existing values.
    MainConfig oldMc;
    bool oldMissing = false;
    assert(oldMc.deserialize(R"({
      "general": { "notifications": false, "hot_reload_config": true },
      "features": { "custom_markers": true, "unlimited_map_zoom": false, "default_2d_map": true, "above_normal_priority": true }
    })", nullptr, &oldMissing));
    assert(oldMissing);
    assert(oldMc.general.notifications == false);
    assert(oldMc.general.checkForUpdates == true);
    assert(oldMc.features.unlimitedMapZoom == false);
    assert(oldMc.features.backgroundEco == true);
    assert(oldMc.features.responsiveMinimap == true);
    assert(oldMc.features.permanentHudElements == true);
    assert(oldMc.features.hudRevealToggle == true);

    // Commented serializers for all 3 feature configs round-trip cleanly with missingKeys=false.
    MapMarkersConfig mmc;
    MapMarkersConfig mmc2;
    bool missMmc = true;
    assert(mmc.serialize().find("//") != std::string::npos);
    assert(mmc2.deserialize(mmc.serialize(), nullptr, &missMmc) && !missMmc);

    MapZoomConfig mzc;
    MapZoomConfig mzc2;
    bool missMzc = true;
    assert(mzc.serialize().find("//") != std::string::npos);
    assert(mzc2.deserialize(mzc.serialize(), nullptr, &missMzc) && !missMzc);

    BackgroundEcoConfig bec;
    BackgroundEcoConfig bec2;
    bool missBec = true;
    assert(bec.serialize().find("//") != std::string::npos);
    assert(bec2.deserialize(bec.serialize(), nullptr, &missBec) && !missBec);
    // Plain JSON without comments triggers one-time rewrite to add comments while preserving settings.
    bool bareMissing = false;
    BackgroundEcoConfig bec3;
    assert(bec3.deserialize(bec.toJson().dump(2), nullptr, &bareMissing) && bareMissing);

    SemVer v{};
    assert(parseSemVer("v2.4.0", &v) && v.major == 2 && v.minor == 4 && v.patch == 0);
    assert(parseSemVer(" 2.10.3 ", &v) && v.major == 2 && v.minor == 10 && v.patch == 3);
    assert(!parseSemVer("not-a-version", &v));

    assert(isNewerVersion("2.4.0", "v2.4.1"));
    assert(isNewerVersion("2.4.0", "v2.10.0"));
    assert(isNewerVersion("2.4.0", "v3.0.0"));
    assert(!isNewerVersion("2.4.0", "v2.4.0"));
    assert(!isNewerVersion("2.4.0", "v2.3.9"));
    assert(!isNewerVersion("2.10.0", "v2.9.9"));

    std::string tag;
    assert(extractLatestReleaseTag(R"({"tag_name": "v2.5.0", "draft": false, "prerelease": false})", &tag));
    assert(tag == "v2.5.0");
    assert(!extractLatestReleaseTag(R"({"tag_name": "v2.6.0", "draft": true, "prerelease": false})", &tag));
    assert(!extractLatestReleaseTag(R"({"tag_name": "v2.6.0", "draft": false, "prerelease": true})", &tag));
    std::printf("[PASS] testUpdateCheckerAndSemVer\n");
}

void testResponsiveMinimapConfigAndMath() {
    const ModPaths paths = ModPaths::fromBaseDir("C:\\Game\\plugins\\", '\\');
    assert(paths.responsiveMinimapConfigPath == "C:\\Game\\plugins\\LeaveretsQoL\\responsive_minimap\\config.json");

    MainConfig mc;
    assert(mc.features.responsiveMinimap == true);
    mc.features.responsiveMinimap = false;
    MainConfig mc2;
    assert(mc2.deserialize(mc.serialize()));
    assert(mc2.features.responsiveMinimap == false);

    // ResponsiveMinimapConfig defaults, commented serialization, clamping, and bare-JSON upgrade.
    ResponsiveMinimapConfig def{};
    assert(std::fabs(def.responsiveness - 0.75f) < 1e-5f);
    const std::string ser = def.serialize();
    assert(ser.find("//") != std::string::npos);
    ResponsiveMinimapConfig rt{};
    bool miss = true;
    assert(rt.deserialize(ser, nullptr, &miss) && !miss);
    assert(std::fabs(rt.responsiveness - 0.75f) < 1e-5f);

    ResponsiveMinimapConfig clamped{};
    bool bareMiss = false;
    assert(clamped.deserialize(R"({"responsiveness": 2.5})", nullptr, &bareMiss) && bareMiss);
    assert(clamped.responsiveness == 1.0f);
    assert(clamped.deserialize(R"({"responsiveness": -1.0})"));
    assert(clamped.responsiveness == 0.0f);
    assert(sanitizeMinimapResponsiveness(std::nanf("")) == kDefaultMinimapResponsiveness);

    // Spring tuning math:
    // - Stock (0.0) passes stock spring/damping through untouched.
    const auto stock = computeResponsiveSpringParams(40.0f, 1.4f, 0.0f);
    assert(stock.springConstant == 40.0f && stock.dampingRatio == 1.4f);

    // - Already-instant snap from game (stockSpring == 0.0) stays 0.0 untouched.
    const auto gameSnap = computeResponsiveSpringParams(0.0f, 1.0f, 0.75f);
    assert(gameSnap.springConstant == 0.0f && gameSnap.dampingRatio == 1.0f);

    // - Default (0.75) scales spring constant by 100^0.75 (~31.62x) and blends damping toward 1.0.
    const auto snappy = computeResponsiveSpringParams(40.0f, 1.4f, 0.75f);
    assert(snappy.springConstant > 1200.0f && snappy.springConstant < 1300.0f);
    assert(std::fabs(snappy.dampingRatio - 1.1f) < 1e-4f);

    // - Instant (1.0) sets springConstant = 0.0f (native RAGE instant snap path).
    const auto instant = computeResponsiveSpringParams(40.0f, 1.4f, 1.0f);
    assert(instant.springConstant == 0.0f);

    // Signature and rel32 call encoder checks.
    assert(matchesMinimapSpringSignature(kMinimapSpringSignature.data(), kMinimapSpringSignature.size()));
    uint8_t badSig[22] = {};
    assert(!matchesMinimapSpringSignature(badSig, sizeof badSig));

    uint8_t call5[5] = {};
    assert(encodeRel32Call5(call5, 0x140A82304ull, 0x14548EE10ull));
    assert(std::memcmp(call5, kMinimapSpringOrigCall.data(), 5) == 0);
    assert(!encodeRel32Call5(call5, 0x140A82304ull, 0x240A82304ull));  // +4 GB out of rel32 range
    std::printf("[PASS] testResponsiveMinimapConfigAndMath\n");
}

void testPermanentHudElementsConfigAndCatalog() {
    const ModPaths paths = ModPaths::fromBaseDir("C:\\Game\\plugins\\", '\\');
    assert(paths.permanentHudConfigPath == "C:\\Game\\plugins\\LeaveretsQoL\\permanent_hud_elements\\config.json");
    assert(paths.permanentHudCatalogPath == "C:\\Game\\plugins\\LeaveretsQoL\\permanent_hud_elements\\elements.txt");

    MainConfig mc;
    assert(mc.features.permanentHudElements == true);
    mc.features.permanentHudElements = false;
    const std::string ser = mc.serialize();
    assert(ser.find("\"permanent_hud_elements\": false") != std::string::npos);
    MainConfig mc2;
    bool miss = true;
    assert(mc2.deserialize(ser, nullptr, &miss) && !miss);
    assert(mc2.features.permanentHudElements == false);

    // Catalog integrity & elements.txt formatting.
    assert(hudElementCatalogCount() == 38);
    assert(findHudElementById(116) && std::string(findHudElementById(116)->key) == "minimap_clock");
    assert(findHudElementById(76) && std::string(findHudElementById(76)->key) == "corner_clock");
    assert(findHudElementById(69) && std::string(findHudElementById(69)->key) == "character_switch");
    assert(findHudElementById(64) && std::string(findHudElementById(64)->key) == "armor");
    assert(findHudElementById(87) && std::string(findHudElementById(87)->key) == "oxygen");
    assert(findHudElementById(123) && std::string(findHudElementById(123)->key) == "center_dot");
    assert(findHudElementByKey("clock") && findHudElementByKey("clock")->id == 116);
    assert(findHudElementByKey("character_profile") && findHudElementByKey("character_profile")->id == 69);
    assert(findHudElementByKey("record_currency") && findHudElementByKey("record_currency")->id == 19);
    assert(findHudElementByKey("heart_currency") && findHudElementByKey("heart_currency")->id == 21);
    assert(findHudElementByKey("notification_bar") && findHudElementByKey("notification_bar")->id == 76);
    assert(findHudElementByKey("Health") && findHudElementByKey("Health")->id == 62);
    assert(std::string(hudOfficialSlotName(116)) == "UI_VISIBILITY_SLOT_RADAR_CLOCK");
    assert(std::string(hudOfficialSlotName(87)) == "UI_VISIBILITY_SLOT_PLAYER_OXYGEN");
    assert(!hudSlotInVisibilityTree(58) && hudSlotInVisibilityTree(116));
    const std::string catTxt = formatHudElementsCatalogText();
    assert(catTxt.find("minimap_clock") != std::string::npos);
    assert(catTxt.find("corner_clock") != std::string::npos);
    assert(catTxt.find("character_switch") != std::string::npos);
    assert(catTxt.find("vehicle_info") != std::string::npos);
    assert(catTxt.find("UI_VISIBILITY_SLOT_RADAR_CLOCK") != std::string::npos);
    assert(catTxt.find("UI_VISIBILITY_SLOT_PERSISTENT_CENTER_DOT") != std::string::npos);

    // Official UI_VISIBILITY_SLOT_* names (with or without prefix) parse cleanly too.
    int32_t parsedSlot = -1;
    assert(parseHudElementSelector(JsonValue::makeString("UI_VISIBILITY_SLOT_PLAYER_ARMOR"), &parsedSlot) && parsedSlot == 64);
    assert(parseHudElementSelector(JsonValue::makeString("player_oxygen"), &parsedSlot) && parsedSlot == 87);
    assert(parseHudElementSelector(JsonValue::makeString("UI_VISIBILITY_SLOT_QUICK_SELECT"), &parsedSlot) && parsedSlot == 46);

    // PermanentHudConfig default is ["minimap_clock", "map_clock"] and round-trips with comments cleanly.
    PermanentHudConfig def{};
    assert(def.elementIds.size() == 2 && def.elementIds[0] == 116 && def.elementIds[1] == 117);
    const std::string defSer = def.serialize();
    assert(defSer.find("//") != std::string::npos);
    assert(defSer.find("\"minimap_clock\"") != std::string::npos);
    assert(defSer.find("\"map_clock\"") != std::string::npos);
    PermanentHudConfig rt{};
    bool phMiss = true;
    assert(rt.deserialize(defSer, nullptr, &phMiss) && !phMiss);
    assert(rt.elementIds.size() == 2 && rt.elementIds[0] == 116 && rt.elementIds[1] == 117);

    // Accepts mixed names, aliases, numeric IDs, raw experimental IDs, deduplicates, and warns on junk.
    PermanentHudConfig mixed{};
    std::string warn;
    bool bareMiss = false;
    assert(mixed.deserialize(R"({"elements": ["minimap_clock", 62, "health", "pocket_cash", "41", 999, "nope"]})",
                             &warn, &bareMiss));
    assert(bareMiss);
    assert(!warn.empty());
    assert(mixed.elementIds.size() == 4);
    assert(mixed.elementIds[0] == 116 && mixed.elementIds[1] == 62 &&
           mixed.elementIds[2] == 5 && mixed.elementIds[3] == 41);

    // Override table computation:
    // - [116] only enables 116=0x1 and never touches ROOT (0).
    std::array<uint8_t, kHudCompCount> tbl{};
    bool hasClk = false;
    computeHudOverrideTable({116}, &tbl, &hasClk);
    assert(hasClk && tbl[116] == 0x1u && tbl[0] == 0 && tbl[34] == 0 && tbl[59] == 0);

    // - [62, 5] enables 62=0x4 & 5=0x4 and marks parent containers 59 & 3 with unblock flag (0x84),
    //   leaving unselected siblings (63, 60, 7, 9) untouched at 0.
    computeHudOverrideTable({62, 5}, &tbl, &hasClk);
    assert(!hasClk);
    assert(tbl[62] == 0x4u && tbl[59] == uint8_t(kHudRuleParentUnblockFlag | 0x4u));
    assert(tbl[63] == 0 && tbl[60] == 0);
    assert(tbl[5] == 0x4u && tbl[3] == uint8_t(kHudRuleParentUnblockFlag | 0x4u));
    assert(tbl[7] == 0 && tbl[9] == 0 && tbl[0] == 0);

    // - Raw numeric IDs inside non-catalog container children (64->59, 11->3, 6->4, 41->40, 44->42, 77->78)
    //   also unblock their verified container parent automatically.
    computeHudOverrideTable({64, 11, 6, 41, 44, 77}, &tbl, &hasClk);
    assert(!hasClk);
    assert(tbl[64] == 0x4u && tbl[59] == uint8_t(kHudRuleParentUnblockFlag | 0x4u));
    assert(tbl[11] == 0x4u && tbl[3] == uint8_t(kHudRuleParentUnblockFlag | 0x4u));
    assert(tbl[6] == 0x4u && tbl[4] == uint8_t(kHudRuleParentUnblockFlag | 0x4u));
    assert(tbl[41] == 0x4u && tbl[40] == uint8_t(kHudRuleParentUnblockFlag | 0x4u));
    assert(tbl[44] == 0x4u && tbl[42] == uint8_t(kHudRuleParentUnblockFlag | 0x4u));
    assert(tbl[77] == 0x4u && tbl[78] == uint8_t(kHudRuleParentUnblockFlag | 0x4u));
    assert(tbl[0] == 0);

    // Signature and rel32 call encoder checks (positive & negative).
    assert(matchesHudVisEvalSignature(kHudVisEvalSignature.data(), kHudVisEvalSignature.size()));
    assert(matchesUpdateRevealClockSignature(kUpdateRevealClockSignature.data(),
                                             kUpdateRevealClockSignature.size()));
    uint8_t bad[26] = {};
    assert(!matchesHudVisEvalSignature(bad, sizeof bad));
    assert(!matchesHudVisEvalSignature(kHudVisEvalSignature.data(), 10));
    assert(!matchesUpdateRevealClockSignature(bad, sizeof bad));

    uint8_t call5[5] = {};
    assert(encodeRel32Call5(call5, 0x14008EE95ull, 0x144DDA0F0ull));
    assert(std::memcmp(call5, kHudVisEvalOrigCall.data(), 5) == 0);

    // Sorted HUD context table binary search checks.
    const HudCtxTableEntry table[] = {
        {0x10000000u, 1u},
        {kHudCtxHideAllHash, 0u},
        {kHudCtxHideMinimapHash, 1u},
        {0xF0000000u, 0u},
    };
    assert(!isHudCtxActiveInSortedTable(table, 4, kHudCtxHideAllHash));
    assert(isHudCtxActiveInSortedTable(table, 4, kHudCtxHideMinimapHash));
    assert(!isHudCtxActiveInSortedTable(table, 4, 0x22222222u));
    assert(!isHudCtxActiveInSortedTable(nullptr, 0, kHudCtxHideAllHash));
    std::printf("[PASS] testPermanentHudElementsConfigAndCatalog\n");
}

void testToastQueueStackingAndTimer() {
    ToastQueue q;
    q.push("First");
    q.push("Second");
    q.push("Third");

    // Newest appears at index 0 (top), older items stack downward below it.
    auto laid = q.tickAndLayout(16.0, true);
    assert(laid.size() == 3);
    assert(laid[0].displayText == "Third");
    assert(laid[1].displayText == "Second");
    assert(laid[2].displayText == "First");

    // Background / Alt-Tab frames do NOT advance toast timers.
    for (int i = 0; i < 200; ++i) {
        laid = q.tickAndLayout(50.0, false);
    }
    assert(laid.size() == 3);

    // Single massive loading hitch (5000 ms) is clamped to <= 80 ms so toasts never vanish instantly.
    laid = q.tickAndLayout(5000.0, true);
    assert(laid.size() == 3);

    // Duplicate message collapses with "(x2)" counter and moves to the top.
    q.push("First");
    laid = q.tickAndLayout(16.0, true);
    assert(laid.size() == 3);
    assert(laid[0].displayText == "First  (x2)");
    assert(laid[1].displayText == "Third");
    assert(laid[2].displayText == "Second");

    // Highlighted update toast lives at least 7000 ms of active foreground frames.
    ToastQueue uq;
    uq.push("leaveret's QoL: Update available (v2.6.1)", 7000.0, true);
    for (int i = 0; i < 80; ++i) uq.tickAndLayout(80.0, true);  // 6400 ms elapsed
    auto ul = uq.tickAndLayout(16.0, true);
    assert(ul.size() == 1 && ul[0].highlight);
    for (int i = 0; i < 20; ++i) uq.tickAndLayout(80.0, true);  // > 7000 ms elapsed
    assert(uq.empty());
    std::printf("[PASS] testToastQueueStackingAndTimer\n");
}

void testReduceUiBlurConfigAndTargeting() {
    const ModPaths paths = ModPaths::fromBaseDir("C:\\Game\\plugins", '\\');
    assert(paths.reduceUiBlurConfigPath == "C:\\Game\\plugins\\LeaveretsQoL\\reduce_ui_blur\\config.json");

    // MainConfig defaults + toggle round-trip
    MainConfig mc{};
    assert(mc.features.reduceUiBlur == true);
    mc.features.reduceUiBlur = false;
    MainConfig mc2{};
    assert(mc2.deserialize(mc.serialize()));
    assert(mc2.features.reduceUiBlur == false);

    // Older MainConfig missing reduce_ui_blur triggers backfill and defaults to true
    bool missing = false;
    MainConfig oldMc{};
    assert(oldMc.deserialize(R"({"general":{"notifications":true,"hot_reload_config":true,"check_for_updates":true},"features":{"custom_markers":true,"unlimited_map_zoom":true,"default_2d_map":true,"above_normal_priority":true,"background_eco":true,"responsive_minimap":true,"permanent_hud_elements":true}})", nullptr, &missing));
    assert(missing == true);
    assert(oldMc.features.reduceUiBlur == true);

    // ReduceUiBlurConfig defaults, commented serialization, clamping, and bare-JSON upgrade
    ReduceUiBlurConfig def{};
    assert(std::fabs(def.blurStrength - 0.35f) < 1e-4f);
    assert(std::fabs(def.uiBackdropBlurStrength - 1.0f) < 1e-4f);
    const std::string ser = def.serialize();
    assert(ser.find("//") != std::string::npos);
    assert(ser.find("\"blur_strength\"") != std::string::npos);
    assert(ser.find("\"ui_backdrop_blur_strength\"") != std::string::npos);

    ReduceUiBlurConfig rt{};
    bool rtMissing = true;
    assert(rt.deserialize(ser, nullptr, &rtMissing));
    assert(!rtMissing);
    assert(std::fabs(rt.blurStrength - 0.35f) < 1e-4f);
    assert(std::fabs(rt.uiBackdropBlurStrength - 1.0f) < 1e-4f);

    ReduceUiBlurConfig clamped{};
    bool clampedMissing = false;
    assert(clamped.deserialize(R"({"blur_strength": -0.5, "ui_backdrop_blur_strength": 3.0})", nullptr, &clampedMissing));
    assert(clampedMissing == true);  // bare JSON without comments triggers commented rewrite
    assert(clamped.blurStrength == 0.0f);
    assert(clamped.uiBackdropBlurStrength == 1.0f);

    assert(sanitizeUiBlurStrength(std::numeric_limits<float>::quiet_NaN(), 0.35f) == 0.35f);
    assert(sanitizeUiBlurStrength(0.25f, 0.35f) == 0.25f);

    // Target AnimPostFX effect filter: wheels & character switch matched, Pause Menu & gameplay FX excluded
    assert(isTargetUiBlurEffect(0x9BE663D3u));  // Weapon Wheel & Radio Wheel
    assert(isTargetUiBlurEffect(0x9BF22E99u));  // Character Switch
    assert(isTargetUiBlurEffect(0xE10C9173u));  // Map Expand / HUD Reveal
    assert(isTargetUiBlurEffect(0x7C3F462Fu));
    assert(isTargetUiBlurEffect(0x455872E2u));
    assert(isTargetUiBlurEffect(0x8D3C2342u));
    assert(!isTargetUiBlurEffect(kPauseMenuEffectHash));  // HUD_PauseMenu stays stock
    assert(!isTargetUiBlurEffect(0x078DD526u));           // Player_HealthHit stays stock
    assert(!isTargetUiBlurEffect(0xB2DF0F32u));           // Vehicle_NitrousBoost stays stock
    assert(!isTargetUiBlurEffect(0x00000000u));

    // Signature matcher sanity check
    assert(matchesAnimPostFxBlurSignatures(kAnimPostFxCallSiteSignature.data(), kAnimPostFxCallSiteSignature.size(),
                                           kAnimPostFxProcessBlurSignature.data(), kAnimPostFxProcessBlurSignature.size()));
    auto badFunc = kAnimPostFxProcessBlurSignature;
    badFunc[0] ^= 0xFF;
    assert(!matchesAnimPostFxBlurSignatures(kAnimPostFxCallSiteSignature.data(), kAnimPostFxCallSiteSignature.size(),
                                            badFunc.data(), badFunc.size()));
    std::printf("[PASS] testReduceUiBlurConfigAndTargeting\n");
}

void testLegacyCustomMarkersDefaultUpgrade() {
    // 1) Pre-v2.7.0 commented config with untouched old defaults (blip_icon: 1, default_color: 1)
    //    upgrades once to 97 (Marker: Diamond) and 11 (Black), flagging rewrite.
    const std::string legacyOldDefaults = R"(// leaveret's QoL - Custom Markers Configuration (live hot-reloads on save)
{
  "keys": {
    "pin_or_remove": "K",
    "cycle_color": "Shift+K",
    "rename_marker": "Ctrl+K",
    "undo_last": "",
    "clear_all": ""
  },
  "behavior": {
    "pin_player_when_no_waypoint": true,
    "clear_waypoint_after_pin": true,
    "remove_radius_meters": 5,
    "max_markers": 0
  },
  "appearance": {
    "pause_map_filter_row": true,
    "filter_row_label": "Custom Markers",
    "default_style": "player_marker",
    // Default icon ID (0..94, see icons.txt) or custom blip_* name / 0xXXXXXXXX hash.
    "blip_icon": 1,
    "marker_label": "Custom Marker",
    "minimap_range_meters": -1,
    "native_range": "",
    // Preset color ID (0..11, see colors.txt) or custom "#RRGGBB" hex.
    "default_color": 1
  },
  "storage": {
    "data_file": "markers.json"
  }
}
)";
    MapMarkersConfig upgraded{};
    bool missing = false;
    bool didUpgrade = false;
    assert(upgraded.deserialize(legacyOldDefaults, nullptr, &missing, &didUpgrade));
    assert(didUpgrade);
    assert(missing);
    assert(upgraded.blipIconId == 97);
    assert(upgraded.blipIconRaw.empty());
    assert(!upgraded.defaultColor.isCustomRgb && upgraded.defaultColor.presetId == 11);

    // 2) Pre-v2.7.0 config with user-customized icon/color preserves user choices while refreshing comments.
    std::string legacyCustom = legacyOldDefaults;
    legacyCustom.replace(legacyCustom.find("\"blip_icon\": 1"), 14, "\"blip_icon\": 19");
    legacyCustom.replace(legacyCustom.find("\"default_color\": 1"), 18, "\"default_color\": 3");
    MapMarkersConfig keptCustom{};
    bool customMissing = false;
    bool customUpgraded = true;
    assert(keptCustom.deserialize(legacyCustom, nullptr, &customMissing, &customUpgraded));
    assert(!customUpgraded);
    assert(customMissing);  // refreshes stale (0..94, comment
    assert(keptCustom.blipIconId == 19);
    assert(!keptCustom.defaultColor.isCustomRgb && keptCustom.defaultColor.presetId == 3);

    // 3) Post-v2.7.0 config (already rewritten with "default 97" / "default 11" comments) where user
    //    intentionally picks blip_icon: 1 and default_color: 1 is NEVER overwritten.
    MapMarkersConfig explicitOne{};
    explicitOne.blipIconId = 1;
    explicitOne.defaultColor.presetId = 1;
    const std::string modernExplicit = explicitOne.serialize();
    assert(modernExplicit.find("default 97") != std::string::npos);
    assert(modernExplicit.find("default 11") != std::string::npos);
    MapMarkersConfig modernLoaded{};
    bool modernMissing = true;
    bool modernUpgraded = true;
    assert(modernLoaded.deserialize(modernExplicit, nullptr, &modernMissing, &modernUpgraded));
    assert(!modernUpgraded);
    assert(!modernMissing);
    assert(modernLoaded.blipIconId == 1);
    assert(!modernLoaded.defaultColor.isCustomRgb && modernLoaded.defaultColor.presetId == 1);

    std::printf("[PASS] testLegacyCustomMarkersDefaultUpgrade\n");
}

void testHudRevealToggleConfigAndSignatures() {
    // 1) MainConfig default, serialize/deserialize round-trip, and backfill for older configs.
    MainConfig mc;
    assert(mc.features.hudRevealToggle == true);
    mc.features.hudRevealToggle = false;
    const std::string ser = mc.serialize();
    assert(ser.find("\"hud_reveal_toggle\": false") != std::string::npos);
    assert(ser.find("HUD Reveal (Z)") != std::string::npos);

    MainConfig mc2;
    bool miss = true;
    assert(mc2.deserialize(ser, nullptr, &miss) && !miss);
    assert(mc2.features.hudRevealToggle == false);

    // 2) Byte signatures match verified 1.0.2.1 CHudRevealController::Update & SetState bytes.
    assert(matchesHudRevealUpdateSignature(kHudRevealUpdateSignature.data(), kHudRevealUpdateSignature.size()));
    assert(!matchesHudRevealUpdateSignature(kHudRevealUpdateSignature.data(), kHudRevealUpdateSignature.size() - 1));
    uint8_t badUpdate[16] = {};
    assert(!matchesHudRevealUpdateSignature(badUpdate, sizeof badUpdate));

    assert(matchesHudRevealSetStateSignature(kHudRevealSetStateSignature.data(), kHudRevealSetStateSignature.size()));
    assert(!matchesHudRevealSetStateSignature(kHudRevealSetStateSignature.data(), kHudRevealSetStateSignature.size() - 1));
    uint8_t badSetState[24] = {};
    assert(!matchesHudRevealSetStateSignature(badSetState, sizeof badSetState));

    assert(matchesHudRevealUpdateCallSignature(kHudRevealUpdateCallSignature.data(), kHudRevealUpdateCallSignature.size()));
    assert(matchesHudRevealTapCheckCallSignature(kHudRevealTapCheckCallSignature.data(), kHudRevealTapCheckCallSignature.size()));
    assert(matchesHudRevealSetStatePrologue(kHudRevealSetStatePrologue.data(), kHudRevealSetStatePrologue.size()));
    assert(matchesHudRevealIsInVehiclePrologue(kHudRevealIsInVehiclePrologue.data(), kHudRevealIsInVehiclePrologue.size()));

    uint8_t relCall5[5] = {};
    assert(encodeRel32Call5(relCall5, 0x140386B54ull, 0x140387D20ull));
    assert(std::memcmp(relCall5, kHudRevealUpdateOrigCall.data(), 5) == 0);
    assert(encodeRel32Call5(relCall5, 0x140387E60ull, 0x140763780ull));
    assert(std::memcmp(relCall5, kHudRevealTapCheckOrigCall.data(), 5) == 0);

    // 3) Toggle persistence state machine (Focus / Pause Menu / Map / Hold-Z auto-restore).
    HudRevealToggleLogic logic{};
    // Tap Z ON (0 -> 1): remembers desiredRevealed=true, no extra restore call.
    assert(logic.onPostUpdate(true, true, true, true, 0, 1, true) == HudRevealPostUpdateAction::None);
    assert(logic.desiredRevealed == true);

    // Focus / Pause Menu suppresses HUD (allowedBranchHit=false, ForceHide 1 -> 0): keeps desiredRevealed=true, no restore while suppressed.
    assert(logic.onPostUpdate(true, true, false, false, 1, 0, true) == HudRevealPostUpdateAction::None);
    assert(logic.desiredRevealed == true);
    assert(logic.onPostUpdate(true, true, false, false, 0, 0, true) == HudRevealPostUpdateAction::None);
    assert(logic.desiredRevealed == true);

    // Focus / Pause Menu ends (allowedBranchHit=true, curState=0): silently restores!
    assert(logic.onPostUpdate(true, true, true, false, 0, 0, true) == HudRevealPostUpdateAction::SilentRestore);
    assert(logic.desiredRevealed == true);

    // No player ped yet (loading): waits cleanly instead of calling IsPlayerInVehicle.
    assert(logic.onPostUpdate(true, true, true, false, 0, 0, false) == HudRevealPostUpdateAction::None);

    // Hold-Z expanded map (1 -> 4 -> 0): waits 1 frame after prevState==4, then restores on next frame.
    assert(logic.onPostUpdate(true, true, true, false, 1, 4, true) == HudRevealPostUpdateAction::None);
    assert(logic.onPostUpdate(true, true, true, false, 4, 0, true) == HudRevealPostUpdateAction::None);
    assert(logic.onPostUpdate(true, true, true, false, 0, 0, true) == HudRevealPostUpdateAction::SilentRestore);

    // Tap Z OFF (1 -> 0): clears desiredRevealed=false; stays hidden even after Focus/Map.
    assert(logic.onPostUpdate(true, true, true, true, 1, 0, true) == HudRevealPostUpdateAction::None);
    assert(logic.desiredRevealed == false);
    assert(logic.onPostUpdate(true, true, false, false, 0, 0, true) == HudRevealPostUpdateAction::None);
    assert(logic.onPostUpdate(true, true, true, false, 0, 0, true) == HudRevealPostUpdateAction::None);

    // Re-enable ON in vehicle (0 -> 2), then hot-reload disable clears desiredRevealed.
    assert(logic.onPostUpdate(true, true, true, true, 0, 2, true) == HudRevealPostUpdateAction::None);
    assert(logic.desiredRevealed == true);
    assert(logic.onPostUpdate(false, true, true, false, 2, 2, true) == HudRevealPostUpdateAction::None);
    assert(logic.desiredRevealed == false);

    // 4) Duration plausibility and state helpers.
    assert(isPlausibleStockHudRevealDuration(5000));
    assert(isPlausibleStockHudRevealDuration(8000));
    assert(!isPlausibleStockHudRevealDuration(0));
    assert(!isPlausibleStockHudRevealDuration(-1));
    assert(!isPlausibleStockHudRevealDuration(kHudRevealToggleDurationMs));

    assert(!isHudRevealStateRevealed(0));
    assert(isHudRevealStateRevealed(1));
    assert(isHudRevealStateRevealed(2));
    assert(!isHudRevealStateRevealed(3));
    assert(!isHudRevealStateRevealed(4));
    assert(!isHudRevealStateRevealed(5));

    std::printf("[PASS] testHudRevealToggleConfigAndSignatures\n");
}

}  // namespace

int main() {
    testJsonParserAndComments();
    testKeyCombos();
    testPathsAndSplitConfigsRoundTrip();
    testCustomMarkersAndDynamicRange();
    testTextEditBuffer();
    testMarkerEditorState();
    testBlipPreviewAndTtpfHash();
    testBackgroundEcoConfigAndPacing();
    testUpdateCheckerAndSemVer();
    testResponsiveMinimapConfigAndMath();
    testPermanentHudElementsConfigAndCatalog();
    testToastQueueStackingAndTimer();
    testReduceUiBlurConfigAndTargeting();
    testLegacyCustomMarkersDefaultUpgrade();
    testHudRevealToggleConfigAndSignatures();
    std::printf("ALL LEAVERET'S QOL UNIT TESTS PASSED!\n");
    return 0;
}
