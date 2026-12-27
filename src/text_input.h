#pragma once
#include "colors.h"
#include "icons.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lqol {

// Portable, unit-testable UTF-8 single-line text editor state (inspired by Kerosene's ui::textInput).
enum class TextEditAction {
    None,
    Changed,
    Submit,
    Cancel,
};

struct TextEditBuffer {
    static constexpr size_t kMaxCodepoints = 64;
    static constexpr size_t kMaxUtf8Bytes = 192;

    std::string value;
    size_t caret = 0;       // byte offset into value (always on a UTF-8 boundary)
    bool selectAll = false; // starts true on open so typing immediately replaces initial name

    void reset(const std::string& initial, bool preselectAll = true);
    bool insertUtf8(const std::string& text);
    TextEditAction handleKey(uint32_t vk, bool ctrl, bool shift, bool alt,
                             const std::string& clipboardText = "",
                             std::string* outCopyText = nullptr);
    TextEditAction handleChar(uint32_t codepoint);

    static std::string trimUtf8(const std::string& s);
    static std::string encodeUtf8(uint32_t codepoint);
    static size_t prevCodepoint(const std::string& s, size_t bytePos);
    static size_t nextCodepoint(const std::string& s, size_t bytePos);
    static size_t codepointCount(const std::string& s);
};

// Portable, unit-testable full Custom Marker Editor state (Name + Color Presets + Custom #RRGGBB + Icon Picker).
enum class MarkerEditorRow : int {
    Name = 0,
    ColorPreset = 1,
    ColorHex = 2,
    Icon = 3,
};

struct MarkerEditResult {
    uint64_t markerId = 0;
    std::string label;
    int iconId = 1;
    std::string iconRaw;
    ColorValue color{};
};

struct MarkerEditorState {
    uint64_t markerId = 0;
    MarkerEditorRow row = MarkerEditorRow::Name;
    TextEditBuffer nameBuf;
    ColorValue color{};
    TextEditBuffer hexBuf;
    bool hexValid = true;
    int iconId = 1;
    std::string iconRaw;
    TextEditBuffer iconSearchBuf;
    std::vector<int> filteredIcons;

    void reset(uint64_t id, const std::string& initialLabel, int initialIconId,
               const std::string& initialIconRaw, const ColorValue& initialColor);

    void rebuildIconFilter(bool snapSelection);
    int selectedFilteredIndex() const;
    void stepColorPreset(int delta);
    void stepIcon(int delta);
    void syncColorFromHex();

    TextEditAction handleKey(uint32_t vk, bool ctrl, bool shift, bool alt,
                             const std::string& typedUtf8 = "",
                             const std::string& clipboardText = "",
                             std::string* outCopyText = nullptr);

    MarkerEditResult buildResult() const;
};

#ifdef _WIN32
// Full in-game Custom Marker Editor modal drawn via ViceHook's 2D overlay (drawRect/drawText/
// drawPoly/drawLine/drawBlur + optional game-picture:<blip_name> texture preview), with dual-source
// keyboard capture (ViceHook::onKeyboard + WndProc WM_KEYDOWN dedup), per-frame blockGameInput,
// and a 1500 ms script-tick heartbeat watchdog so it can NEVER softlock or hardlock the game.
class TextInputOverlay {
public:
    enum class PollStatus {
        Idle,
        Active,
        Submitted,
        Cancelled,
    };

    void init(uintptr_t gameBase = 0, void (*logFn)(const std::string&) = nullptr);
    void shutdown();

    bool isInitialized() const { return m_initialized; }
    bool canDraw() const;
    bool isActive() const;
    bool isBlockingGameInput() const;
    std::string capabilitySummary() const;
    void onViceHookKey(uint32_t vk, bool isUp, bool wasDown, bool isWithAlt);

    bool openMarkerEditor(uint64_t markerId, const std::string& initialLabel, int initialIconId,
                          const std::string& initialIconRaw, const ColorValue& initialColor);

    PollStatus tick(MarkerEditResult* outResult = nullptr, std::string* outDiag = nullptr);

    void cancel();

private:
    void finishSession();

    bool m_initialized = false;
    bool m_active = false;
    uint64_t m_openedAtMs = 0;
    uint64_t m_keepBlockUntilMs = 0;
    uint32_t m_repeatVk = 0;
    uint64_t m_repeatNextMs = 0;
    MarkerEditorState m_state;
};
#endif

}  // namespace lqol
