#include "text_input.h"
#include "blip_preview.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

namespace lqol {
namespace {

// Virtual-key constants usable on both Linux tests and Windows builds.
constexpr uint32_t kVkBack = 0x08;
constexpr uint32_t kVkTab = 0x09;
constexpr uint32_t kVkReturn = 0x0D;
constexpr uint32_t kVkEscape = 0x1B;
constexpr uint32_t kVkPrior = 0x21;  // PageUp
constexpr uint32_t kVkNext = 0x22;   // PageDown
constexpr uint32_t kVkEnd = 0x23;
constexpr uint32_t kVkHome = 0x24;
constexpr uint32_t kVkLeft = 0x25;
constexpr uint32_t kVkUp = 0x26;
constexpr uint32_t kVkRight = 0x27;
constexpr uint32_t kVkDown = 0x28;
constexpr uint32_t kVkDelete = 0x2E;
constexpr uint32_t kVkGamepadA = 0xC3;
constexpr uint32_t kVkGamepadB = 0xC4;

bool isUtf8Continuation(unsigned char c) { return (c & 0xC0u) == 0x80u; }

bool isWordSpace(unsigned char c) {
    return c == ' ' || c == '\t' || c == '-' || c == '_' || c == '/' || c == '\\';
}

size_t wordLeftPos(const std::string& s, size_t pos) {
    size_t p = std::min(pos, s.size());
    while (p > 0) {
        const size_t prev = TextEditBuffer::prevCodepoint(s, p);
        if (!isWordSpace(static_cast<unsigned char>(s[prev]))) break;
        p = prev;
    }
    while (p > 0) {
        const size_t prev = TextEditBuffer::prevCodepoint(s, p);
        if (isWordSpace(static_cast<unsigned char>(s[prev]))) break;
        p = prev;
    }
    return p;
}

size_t wordRightPos(const std::string& s, size_t pos) {
    size_t p = std::min(pos, s.size());
    while (p < s.size() && !isWordSpace(static_cast<unsigned char>(s[p]))) {
        p = TextEditBuffer::nextCodepoint(s, p);
    }
    while (p < s.size() && isWordSpace(static_cast<unsigned char>(s[p]))) {
        p = TextEditBuffer::nextCodepoint(s, p);
    }
    return p;
}

std::string sanitizeSingleLineUtf8(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(in[i]);
        if (c == '\r' || c == '\n') break;
        if (c == '\t') {
            out.push_back(' ');
            continue;
        }
        if (c < 0x20u || c == 0x7Fu) continue;
        out.push_back(static_cast<char>(c));
    }
    return out;
}

std::string toLowerAsciiStr(const std::string& s) {
    std::string out = s;
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return out;
}

bool parseAllDigits(const std::string& s, int* out) {
    if (s.empty()) return false;
    int v = 0;
    for (char c : s) {
        if (c < '0' || c > '9') return false;
        if (v > 10000) return false;
        v = v * 10 + (c - '0');
    }
    if (out) *out = v;
    return true;
}

std::string filterHexChars(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (char c : in) {
        if (c == '#' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
            out.push_back(char((c >= 'a' && c <= 'f') ? (c - 32) : c));
        }
    }
    return out;
}

}  // namespace

// ============================================================================================
//  TextEditBuffer
// ============================================================================================
size_t TextEditBuffer::prevCodepoint(const std::string& s, size_t bytePos) {
    size_t p = std::min(bytePos, s.size());
    if (p == 0) return 0;
    --p;
    while (p > 0 && isUtf8Continuation(static_cast<unsigned char>(s[p]))) --p;
    return p;
}

size_t TextEditBuffer::nextCodepoint(const std::string& s, size_t bytePos) {
    size_t p = std::min(bytePos, s.size());
    if (p >= s.size()) return s.size();
    ++p;
    while (p < s.size() && isUtf8Continuation(static_cast<unsigned char>(s[p]))) ++p;
    return p;
}

size_t TextEditBuffer::codepointCount(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) {
        if (!isUtf8Continuation(c)) ++n;
    }
    return n;
}

std::string TextEditBuffer::encodeUtf8(uint32_t cp) {
    if (cp < 0x20u || cp == 0x7Fu || cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) return {};
    std::string out;
    if (cp < 0x80u) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800u) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp < 0x10000u) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
    return out;
}

std::string TextEditBuffer::trimUtf8(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

void TextEditBuffer::reset(const std::string& initial, bool preselectAll) {
    value = sanitizeSingleLineUtf8(initial);
    while (codepointCount(value) > kMaxCodepoints || value.size() > kMaxUtf8Bytes) {
        value.resize(prevCodepoint(value, value.size()));
    }
    caret = value.size();
    selectAll = preselectAll && !value.empty();
}

bool TextEditBuffer::insertUtf8(const std::string& rawText) {
    std::string t = sanitizeSingleLineUtf8(rawText);
    if (t.empty()) return false;

    if (selectAll) {
        value.clear();
        caret = 0;
        selectAll = false;
    }

    const size_t curCps = codepointCount(value);
    const size_t roomCps = (curCps < kMaxCodepoints) ? (kMaxCodepoints - curCps) : 0;
    const size_t roomBytes = (value.size() < kMaxUtf8Bytes) ? (kMaxUtf8Bytes - value.size()) : 0;
    if (roomCps == 0 || roomBytes == 0) return false;

    size_t cut = 0;
    size_t addedCps = 0;
    while (cut < t.size() && addedCps < roomCps) {
        const size_t nxt = nextCodepoint(t, cut);
        if (nxt > roomBytes) break;
        cut = nxt;
        ++addedCps;
    }
    if (cut == 0) return false;
    t.resize(cut);

    if (caret > value.size()) caret = value.size();
    value.insert(caret, t);
    caret += t.size();
    return true;
}

TextEditAction TextEditBuffer::handleChar(uint32_t codepoint) {
    const std::string utf8 = encodeUtf8(codepoint);
    if (utf8.empty()) return TextEditAction::None;
    return insertUtf8(utf8) ? TextEditAction::Changed : TextEditAction::None;
}

TextEditAction TextEditBuffer::handleKey(uint32_t vk, bool ctrl, bool /*shift*/, bool alt,
                                         const std::string& clipboardText, std::string* outCopyText) {
    if (caret > value.size()) caret = value.size();
    if (vk == kVkReturn || vk == kVkGamepadA) return TextEditAction::Submit;
    if (vk == kVkEscape || vk == kVkGamepadB) return TextEditAction::Cancel;

    switch (vk) {
        case kVkBack:
            if (selectAll) {
                selectAll = false;
                if (value.empty()) return TextEditAction::None;
                value.clear();
                caret = 0;
                return TextEditAction::Changed;
            }
            if (caret == 0 || value.empty()) return TextEditAction::None;
            {
                const size_t from = ctrl ? wordLeftPos(value, caret) : prevCodepoint(value, caret);
                value.erase(from, caret - from);
                caret = from;
                return TextEditAction::Changed;
            }
        case kVkDelete:
            if (selectAll) {
                selectAll = false;
                if (value.empty()) return TextEditAction::None;
                value.clear();
                caret = 0;
                return TextEditAction::Changed;
            }
            if (caret >= value.size()) return TextEditAction::None;
            {
                const size_t to = ctrl ? wordRightPos(value, caret) : nextCodepoint(value, caret);
                value.erase(caret, to - caret);
                return TextEditAction::Changed;
            }
        case kVkLeft:
            if (selectAll) {
                selectAll = false;
                caret = 0;
                return TextEditAction::None;
            }
            caret = ctrl ? wordLeftPos(value, caret) : prevCodepoint(value, caret);
            return TextEditAction::None;
        case kVkRight:
            if (selectAll) {
                selectAll = false;
                caret = value.size();
                return TextEditAction::None;
            }
            caret = ctrl ? wordRightPos(value, caret) : nextCodepoint(value, caret);
            return TextEditAction::None;
        case kVkHome:
            selectAll = false;
            caret = 0;
            return TextEditAction::None;
        case kVkEnd:
            selectAll = false;
            caret = value.size();
            return TextEditAction::None;
        default:
            break;
    }

    // Ctrl shortcuts (skip Ctrl+Alt / AltGr which types characters on international layouts).
    if (ctrl && !alt) {
        switch (vk) {
            case 'A':
                selectAll = !value.empty();
                return TextEditAction::None;
            case 'C':
                if (outCopyText && !value.empty()) *outCopyText = value;
                return TextEditAction::None;
            case 'X':
                if (outCopyText && !value.empty()) *outCopyText = value;
                selectAll = false;
                if (value.empty()) return TextEditAction::None;
                value.clear();
                caret = 0;
                return TextEditAction::Changed;
            case 'V':
                return insertUtf8(clipboardText) ? TextEditAction::Changed : TextEditAction::None;
            default:
                break;
        }
    }
    return TextEditAction::None;
}

// ============================================================================================
//  MarkerEditorState (Name + Color Presets + Custom #RRGGBB + Icon Picker with Live Filter)
// ============================================================================================
void MarkerEditorState::reset(uint64_t id, const std::string& initialLabel, int initialIconId,
                              const std::string& initialIconRaw, const ColorValue& initialColor) {
    markerId = id;
    row = MarkerEditorRow::Name;
    nameBuf.reset(initialLabel, true);
    color = initialColor;
    hexBuf.reset(colorHexString(color), false);
    hexValid = true;
    iconId = (initialIconId >= 0 && findIconById(initialIconId)) ? initialIconId : 97;
    iconRaw = (initialIconId < 0) ? initialIconRaw : "";
    iconSearchBuf.reset("", false);
    rebuildIconFilter(false);
}

void MarkerEditorState::rebuildIconFilter(bool snapSelection) {
    filteredIcons.clear();
    const std::string q = toLowerAsciiStr(TextEditBuffer::trimUtf8(iconSearchBuf.value));
    const int total = iconCatalogCount();
    int exactNum = -1;
    const bool isNum = parseAllDigits(q, &exactNum);

    for (int i = 0; i < total; ++i) {
        const IconCatalogEntry& e = iconCatalogEntry(i);
        if (q.empty()) {
            filteredIcons.push_back(e.id);
            continue;
        }
        char idStr[16];
        std::snprintf(idStr, sizeof idStr, "%d", e.id);
        const std::string dispLow = toLowerAsciiStr(e.displayName);
        const std::string catLow = toLowerAsciiStr(e.category);
        const std::string intLow = toLowerAsciiStr(e.gameName ? e.gameName : "");
        if ((isNum && e.id == exactNum) ||
            std::string(idStr).find(q) != std::string::npos ||
            dispLow.find(q) != std::string::npos ||
            catLow.find(q) != std::string::npos ||
            intLow.find(q) != std::string::npos) {
            filteredIcons.push_back(e.id);
        }
    }

    if (snapSelection && !filteredIcons.empty()) {
        if (isNum && findIconById(exactNum)) {
            iconId = exactNum;
            iconRaw.clear();
        } else if (selectedFilteredIndex() < 0) {
            iconId = filteredIcons.front();
            iconRaw.clear();
        }
    }
}

int MarkerEditorState::selectedFilteredIndex() const {
    for (size_t i = 0; i < filteredIcons.size(); ++i) {
        if (filteredIcons[i] == iconId) return int(i);
    }
    return -1;
}

void MarkerEditorState::stepColorPreset(int delta) {
    const int n = colorCatalogCount();
    if (n <= 0) return;
    int cur = (color.presetId >= 0 && color.presetId < n) ? color.presetId : 1;
    cur = (cur + delta) % n;
    if (cur < 0) cur += n;
    color = ColorValue{};
    color.presetId = cur;
    hexBuf.reset(colorHexString(color), false);
    hexValid = true;
}

void MarkerEditorState::stepIcon(int delta) {
    if (filteredIcons.empty()) return;
    const int n = int(filteredIcons.size());
    int idx = selectedFilteredIndex();
    if (idx < 0) idx = 0;
    idx = (idx + delta) % n;
    if (idx < 0) idx += n;
    iconId = filteredIcons[size_t(idx)];
    iconRaw.clear();
}

void MarkerEditorState::syncColorFromHex() {
    std::string s = TextEditBuffer::trimUtf8(hexBuf.value);
    if (!s.empty() && s[0] != '#') s = "#" + s;
    ColorValue parsed{};
    if (s.size() == 7 && parseColorValue(s, &parsed)) {
        color = parsed;
        hexValid = true;
    } else if (s.size() == 4 && parseColorValue(s, &parsed)) {
        color = parsed;
        hexValid = true;
    } else {
        hexValid = false;
    }
}

TextEditAction MarkerEditorState::handleKey(uint32_t vk, bool ctrl, bool shift, bool alt,
                                            const std::string& typedUtf8,
                                            const std::string& clipboardText,
                                            std::string* outCopyText) {
    // Submit / Cancel work consistently from ANY row.
    if (vk == kVkReturn || vk == kVkGamepadA) return TextEditAction::Submit;
    if (vk == kVkEscape || vk == kVkGamepadB) return TextEditAction::Cancel;

    // Row navigation: Up / Down or Tab / Shift+Tab.
    if (vk == kVkUp || (vk == kVkTab && shift)) {
        const int next = (int(row) + 3) % 4;
        row = static_cast<MarkerEditorRow>(next);
        nameBuf.selectAll = false;
        hexBuf.selectAll = (row == MarkerEditorRow::ColorHex);
        return TextEditAction::None;
    }
    if (vk == kVkDown || (vk == kVkTab && !shift)) {
        const int next = (int(row) + 1) % 4;
        row = static_cast<MarkerEditorRow>(next);
        nameBuf.selectAll = false;
        hexBuf.selectAll = (row == MarkerEditorRow::ColorHex);
        return TextEditAction::None;
    }

    switch (row) {
        case MarkerEditorRow::Name: {
            const TextEditAction act = nameBuf.handleKey(vk, ctrl, shift, alt, clipboardText, outCopyText);
            if (act == TextEditAction::None && !typedUtf8.empty()) {
                return nameBuf.insertUtf8(typedUtf8) ? TextEditAction::Changed : TextEditAction::None;
            }
            return act;
        }

        case MarkerEditorRow::ColorPreset: {
            if (vk == kVkLeft) {
                stepColorPreset(-1);
                return TextEditAction::Changed;
            }
            if (vk == kVkRight) {
                stepColorPreset(1);
                return TextEditAction::Changed;
            }
            if (vk == kVkHome) {
                color = ColorValue{};
                color.presetId = 0;
                hexBuf.reset(colorHexString(color), false);
                hexValid = true;
                return TextEditAction::Changed;
            }
            if (vk == kVkEnd) {
                color = ColorValue{};
                color.presetId = colorCatalogCount() - 1;
                hexBuf.reset(colorHexString(color), false);
                hexValid = true;
                return TextEditAction::Changed;
            }
            // Typing '#' jumps directly into Custom Hex row!
            if (typedUtf8 == "#") {
                row = MarkerEditorRow::ColorHex;
                hexBuf.reset("#", false);
                hexValid = false;
                return TextEditAction::Changed;
            }
            return TextEditAction::None;
        }

        case MarkerEditorRow::ColorHex: {
            std::string hexPaste = (ctrl && !alt && vk == 'V') ? filterHexChars(clipboardText) : "";
            const TextEditAction act = hexBuf.handleKey(vk, ctrl, shift, alt, hexPaste, outCopyText);
            if (act == TextEditAction::Changed) {
                if (hexBuf.value.size() > 7) {
                    hexBuf.value.resize(7);
                    hexBuf.caret = std::min(hexBuf.caret, hexBuf.value.size());
                }
                syncColorFromHex();
                return TextEditAction::Changed;
            }
            if (act == TextEditAction::None && !typedUtf8.empty()) {
                const std::string filt = filterHexChars(typedUtf8);
                if (!filt.empty()) {
                    if (hexBuf.selectAll || hexBuf.value.size() < 7) {
                        if (hexBuf.insertUtf8(filt)) {
                            if (hexBuf.value.size() > 7) {
                                hexBuf.value.resize(7);
                                hexBuf.caret = std::min(hexBuf.caret, hexBuf.value.size());
                            }
                            syncColorFromHex();
                            return TextEditAction::Changed;
                        }
                    }
                }
            }
            return TextEditAction::None;
        }

        case MarkerEditorRow::Icon: {
            if (vk == kVkLeft) {
                stepIcon(shift ? -10 : -1);
                return TextEditAction::Changed;
            }
            if (vk == kVkRight) {
                stepIcon(shift ? 10 : 1);
                return TextEditAction::Changed;
            }
            if (vk == kVkPrior) {
                stepIcon(-10);
                return TextEditAction::Changed;
            }
            if (vk == kVkNext) {
                stepIcon(10);
                return TextEditAction::Changed;
            }
            if (vk == kVkHome && !filteredIcons.empty()) {
                iconId = filteredIcons.front();
                iconRaw.clear();
                return TextEditAction::Changed;
            }
            if (vk == kVkEnd && !filteredIcons.empty()) {
                iconId = filteredIcons.back();
                iconRaw.clear();
                return TextEditAction::Changed;
            }
            if (vk == kVkBack || vk == kVkDelete) {
                const TextEditAction act = iconSearchBuf.handleKey(vk, ctrl, shift, alt, "", nullptr);
                if (act == TextEditAction::Changed) {
                    rebuildIconFilter(true);
                    return TextEditAction::Changed;
                }
                return TextEditAction::None;
            }
            if (!ctrl && !typedUtf8.empty()) {
                if (iconSearchBuf.value.size() < 24 && iconSearchBuf.insertUtf8(typedUtf8)) {
                    rebuildIconFilter(true);
                    return TextEditAction::Changed;
                }
            }
            return TextEditAction::None;
        }
    }
    return TextEditAction::None;
}

MarkerEditResult MarkerEditorState::buildResult() const {
    MarkerEditResult r{};
    r.markerId = markerId;
    r.label = TextEditBuffer::trimUtf8(nameBuf.value);
    r.iconId = iconId;
    r.iconRaw = iconRaw;
    r.color = color;
    return r;
}

// ============================================================================================
//  Windows Overlay + Input Guard + Game-Picture Texture Probe
// ============================================================================================
#ifdef _WIN32
namespace {

using DrawRectFn = void (*)(float x, float y, float w, float h, uint32_t rgba);
using DrawTextFn = void (*)(const char* utf8, float x, float y, float size, uint32_t rgba, int align);
using GetTextWidthFn = float (*)(const char* utf8, float size);
using DrawPolyFn = void (*)(const float* xy, int n, uint32_t rgba);
using DrawLineFn = void (*)(float x1, float y1, float x2, float y2, float width, uint32_t rgba);
using DrawBlurFn = void (*)(float x, float y, float w, float h, float strength, uint32_t tint);
using CreateTextureFn = int (*)(const char* utf8Path);
using CreateTextureFromPixelsFn = int (*)(const uint32_t* bgra, int width, int height);
using SetTexturePixelsFn = BOOL (*)(int texture, const uint32_t* bgra, int width, int height);
using DrawImageFn = void (*)(int texture, float x, float y, float w, float h, float opacity);
using DrawImageAddFn = void (*)(int texture, float x, float y, float w, float h, uint32_t tint);
using KeyToTextFn = int (*)(DWORD vk, char* out, int outSize);
using BlockGameInputFn = void (*)(uint32_t what);

constexpr uint32_t kVhBlockKeyboard = 1u;
constexpr uint32_t kVhBlockPadNav = 2u;
constexpr uint32_t kVhBlockMouse = 4u;

DrawRectFn g_drawRect = nullptr;
DrawTextFn g_drawText = nullptr;
GetTextWidthFn g_getTextWidth = nullptr;
DrawPolyFn g_drawPoly = nullptr;
DrawLineFn g_drawLine = nullptr;
DrawBlurFn g_drawBlur = nullptr;
CreateTextureFn g_createTexture = nullptr;
CreateTextureFromPixelsFn g_createTextureFromPixels = nullptr;
SetTexturePixelsFn g_setTexturePixels = nullptr;
DrawImageFn g_drawImage = nullptr;
DrawImageAddFn g_drawImageAdd = nullptr;
KeyToTextFn g_keyToText = nullptr;
BlockGameInputFn g_blockGameInput = nullptr;

// Dynamic single-slot pixel texture for crisp color-tinted icon previews (game blips.ztd or 64x64 SDF silhouettes).
BlipPreviewProvider g_blipPreview;
int g_previewTexId = -1;
int g_previewTexIconId = -999;
uint32_t g_previewTexRgb = 0xFFFFFFFFu;
uint32_t g_previewTexGen = 0xFFFFFFFFu;
bool g_previewTexFromGame = false;
std::string g_previewTexInternalName;
std::vector<uint32_t> g_previewBgra;

// Cache for optional ViceHook `game-picture:<blip_name>` live textures.
// Values: >=0 valid texture id, -1 unavailable, -2 store opening (retry later).
std::unordered_map<int, int> g_iconTexCache;

constexpr uint64_t kHeartbeatTimeoutMs = 1500;
constexpr uint64_t kLingerTimeoutMs = 1200;
constexpr uint64_t kDedupWindowMs = 280;
constexpr uint64_t kRepeatDelayMs = 420;
constexpr uint64_t kRepeatRateMs = 45;
const wchar_t kGuardPropName[] = L"LeaveretsQoL.TextGuard.WndProcForwarder.1";

struct QueuedInputEvent {
    uint32_t code = 0;
    bool ctrl = false;
    bool shift = false;
    bool alt = false;
    bool fromWindow = false;
    std::string text;
};

std::string translateVkToUtf8(uint32_t vk, bool shift, bool ctrl, bool alt);

struct GuardFwd {
    volatile uint64_t fn;
    uint64_t orig;
    uint64_t callWindowProc;
    uint64_t pad;
    uint8_t code[64];
};

std::mutex g_evMutex;
std::vector<QueuedInputEvent> g_evQueue;
std::vector<std::pair<HWND, GuardFwd*>> g_guards;

std::atomic<int> g_guardMode{0};
std::atomic<uint64_t> g_heartbeatMs{0};
std::atomic<uint64_t> g_lingerStartMs{0};
std::atomic<bool> g_cancelRequested{false};
std::atomic<bool> g_ateKey[256];
std::atomic<bool> g_ateRaw[256];
std::atomic<bool> g_keyDown[256];

int g_winPendingDedup[256] = {};
uint64_t g_winLastMs[256] = {};
int g_vhPendingDedup[256] = {};
uint64_t g_vhLastMs[256] = {};
int g_statWinEv = 0;
int g_statVhEv = 0;
int g_statDedup = 0;

void clearEvents() {
    std::lock_guard<std::mutex> lock(g_evMutex);
    g_evQueue.clear();
    std::memset(g_winPendingDedup, 0, sizeof g_winPendingDedup);
    std::memset(g_winLastMs, 0, sizeof g_winLastMs);
    std::memset(g_vhPendingDedup, 0, sizeof g_vhPendingDedup);
    std::memset(g_vhLastMs, 0, sizeof g_vhLastMs);
}

void enqueuePressDedup(uint32_t vk, bool ctrl, bool shift, bool alt, std::string text, bool fromWindow) {
    if (vk == 0 || vk >= 256) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard<std::mutex> lock(g_evMutex);
    if (fromWindow) {
        if (g_vhPendingDedup[vk] > 0 && now >= g_vhLastMs[vk] && (now - g_vhLastMs[vk]) <= kDedupWindowMs) {
            --g_vhPendingDedup[vk];
            ++g_statDedup;
            return;
        }
        g_vhPendingDedup[vk] = 0;
        if (g_winPendingDedup[vk] < 8) ++g_winPendingDedup[vk];
        g_winLastMs[vk] = now;
        ++g_statWinEv;
    } else {
        if (g_winPendingDedup[vk] > 0 && now >= g_winLastMs[vk] && (now - g_winLastMs[vk]) <= kDedupWindowMs) {
            --g_winPendingDedup[vk];
            ++g_statDedup;
            return;
        }
        g_winPendingDedup[vk] = 0;
        if (g_vhPendingDedup[vk] < 8) ++g_vhPendingDedup[vk];
        g_vhLastMs[vk] = now;
        ++g_statVhEv;
    }
    if (g_evQueue.size() < 256) {
        g_evQueue.push_back(QueuedInputEvent{vk, ctrl, shift, alt, fromWindow, std::move(text)});
    }
}

void clearAteArrays() {
    for (int i = 0; i < 256; ++i) {
        g_ateKey[i].store(false, std::memory_order_relaxed);
        g_ateRaw[i].store(false, std::memory_order_relaxed);
    }
}

void clearKeyDownArray() {
    for (int i = 0; i < 256; ++i) {
        g_keyDown[i].store(false, std::memory_order_relaxed);
    }
}

void setTrackedKey(uint32_t vk, bool down) {
    if (vk >= 256) return;
    g_keyDown[vk].store(down, std::memory_order_relaxed);
    if (!down) {
        if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL) {
            g_keyDown[VK_CONTROL].store(false, std::memory_order_relaxed);
            g_keyDown[VK_LCONTROL].store(false, std::memory_order_relaxed);
            g_keyDown[VK_RCONTROL].store(false, std::memory_order_relaxed);
        } else if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT) {
            g_keyDown[VK_SHIFT].store(false, std::memory_order_relaxed);
            g_keyDown[VK_LSHIFT].store(false, std::memory_order_relaxed);
            g_keyDown[VK_RSHIFT].store(false, std::memory_order_relaxed);
        } else if (vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) {
            g_keyDown[VK_MENU].store(false, std::memory_order_relaxed);
            g_keyDown[VK_LMENU].store(false, std::memory_order_relaxed);
            g_keyDown[VK_RMENU].store(false, std::memory_order_relaxed);
        }
    }
}

bool isModHeldTracked(int vkGeneric, int vkLeft, int vkRight) {
    return g_keyDown[vkGeneric].load(std::memory_order_relaxed) ||
           g_keyDown[vkLeft].load(std::memory_order_relaxed) ||
           g_keyDown[vkRight].load(std::memory_order_relaxed);
}

bool isRepeatableEditorVk(uint32_t vk, bool ctrl) {
    if (vk == VK_BACK || vk == VK_DELETE || vk == VK_LEFT || vk == VK_RIGHT ||
        vk == VK_PRIOR || vk == VK_NEXT) {
        return true;
    }
    if (ctrl || vk == VK_RETURN || vk == VK_ESCAPE || vk == VK_UP || vk == VK_DOWN ||
        vk == VK_TAB || vk == VK_HOME || vk == VK_END) {
        return false;
    }
    if (vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT || vk == VK_CONTROL || vk == VK_LCONTROL ||
        vk == VK_RCONTROL || vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU) {
        return false;
    }
    return vk >= 0x20 && vk < 0xF0;
}

GuardFwd* findGuard(HWND h) {
    for (auto& p : g_guards) {
        if (p.first == h) return p.second;
    }
    return nullptr;
}

LRESULT CALLBACK guardWndProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    GuardFwd* f = static_cast<GuardFwd*>(GetPropW(h, kGuardPropName));
    const int mode = g_guardMode.load(std::memory_order_acquire);

    if (mode == 1) {
        const uint64_t hb = g_heartbeatMs.load(std::memory_order_acquire);
        const uint64_t now = GetTickCount64();
        if (hb == 0 || (now > hb && (now - hb) > kHeartbeatTimeoutMs)) {
            g_guardMode.store(0, std::memory_order_release);
            g_cancelRequested.store(true, std::memory_order_release);
            clearAteArrays();
            return f ? CallWindowProcW(reinterpret_cast<WNDPROC>(f->orig), h, m, wp, lp)
                     : DefWindowProcW(h, m, wp, lp);
        }
    } else if (mode == 2) {
        const uint64_t ls = g_lingerStartMs.load(std::memory_order_acquire);
        const uint64_t now = GetTickCount64();
        if (ls == 0 || (now > ls && (now - ls) > kLingerTimeoutMs)) {
            g_guardMode.store(0, std::memory_order_release);
            clearAteArrays();
            return f ? CallWindowProcW(reinterpret_cast<WNDPROC>(f->orig), h, m, wp, lp)
                     : DefWindowProcW(h, m, wp, lp);
        }
    }

    const int vk = int(wp & 0xFF);
    if (m == WM_KEYDOWN || m == WM_SYSKEYDOWN) {
        setTrackedKey(uint32_t(vk), true);
    } else if (m == WM_KEYUP || m == WM_SYSKEYUP) {
        setTrackedKey(uint32_t(vk), false);
    } else if (m == WM_KILLFOCUS) {
        clearKeyDownArray();
    }

    if (mode == 0) {
        return f ? CallWindowProcW(reinterpret_cast<WNDPROC>(f->orig), h, m, wp, lp)
                 : DefWindowProcW(h, m, wp, lp);
    }

    switch (m) {
        case WM_KILLFOCUS:
            g_guardMode.store(0, std::memory_order_release);
            g_cancelRequested.store(true, std::memory_order_release);
            clearAteArrays();
            break;

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            if (m == WM_SYSKEYDOWN && wp == VK_F4) break;
            if (mode == 1) {
                g_ateKey[vk].store(true, std::memory_order_relaxed);
                const bool isRepeat = (lp & (1LL << 30)) != 0;
                if (!isRepeat) {
                    const bool ctrl = isModHeldTracked(VK_CONTROL, VK_LCONTROL, VK_RCONTROL);
                    const bool shift = isModHeldTracked(VK_SHIFT, VK_LSHIFT, VK_RSHIFT);
                    const bool alt = isModHeldTracked(VK_MENU, VK_LMENU, VK_RMENU);
                    std::string typed = translateVkToUtf8(uint32_t(vk), shift, ctrl, alt);
                    enqueuePressDedup(uint32_t(vk), ctrl, shift, alt, std::move(typed), true);
                }
                return 0;
            }
            if (mode == 2 && g_ateKey[vk].load(std::memory_order_relaxed)) return 0;
            break;

        case WM_KEYUP:
        case WM_SYSKEYUP:
            if (g_ateKey[vk].exchange(false, std::memory_order_acq_rel)) return 0;
            break;

        case WM_CHAR:
        case WM_SYSCHAR:
        case WM_DEADCHAR:
        case WM_SYSDEADCHAR:
        case WM_UNICHAR:
            return 0;

        case WM_INPUT: {
            RAWINPUT ri{};
            UINT sz = sizeof ri;
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &sz, sizeof(RAWINPUTHEADER)) !=
                    UINT(-1) &&
                ri.header.dwType == RIM_TYPEKEYBOARD) {
                const int rvk = ri.data.keyboard.VKey & 0xFF;
                const bool up = (ri.data.keyboard.Flags & RI_KEY_BREAK) != 0;
                bool swallow = false;
                if (up) {
                    if (rvk < 255) setTrackedKey(uint32_t(rvk), false);
                    swallow = g_ateRaw[rvk].exchange(false, std::memory_order_acq_rel);
                } else if (mode == 1) {
                    swallow = true;
                    g_ateRaw[rvk].store(true, std::memory_order_relaxed);
                } else {
                    swallow = g_ateRaw[rvk].load(std::memory_order_relaxed);
                }
                if (swallow) return DefWindowProcW(h, m, wp, lp);
            }
            break;
        }
        default:
            break;
    }

    return f ? CallWindowProcW(reinterpret_cast<WNDPROC>(f->orig), h, m, wp, lp)
             : DefWindowProcW(h, m, wp, lp);
}

void put64(uint8_t*& p, uint64_t v) {
    std::memcpy(p, &v, 8);
    p += 8;
}
void putBytes(uint8_t*& p, std::initializer_list<uint8_t> bs) {
    for (uint8_t b : bs) *p++ = b;
}

GuardFwd* allocateGuardThunk() {
    auto* f = static_cast<GuardFwd*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!f) return nullptr;
    f->fn = 0;
    f->orig = 0;
    f->callWindowProc = reinterpret_cast<uint64_t>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "CallWindowProcW"));
    uint8_t* p = f->code;
    putBytes(p, {0x48, 0xA1}); put64(p, reinterpret_cast<uint64_t>(&f->fn));
    putBytes(p, {0x48, 0x85, 0xC0});
    putBytes(p, {0x74, 0x02});
    putBytes(p, {0xFF, 0xE0});
    putBytes(p, {0x48, 0x83, 0xEC, 0x38});
    putBytes(p, {0x4C, 0x89, 0x4C, 0x24, 0x20});
    putBytes(p, {0x4D, 0x89, 0xC1});
    putBytes(p, {0x49, 0x89, 0xD0});
    putBytes(p, {0x48, 0x89, 0xCA});
    putBytes(p, {0x48, 0xA1}); put64(p, reinterpret_cast<uint64_t>(&f->orig));
    putBytes(p, {0x48, 0x89, 0xC1});
    putBytes(p, {0x48, 0xA1}); put64(p, reinterpret_cast<uint64_t>(&f->callWindowProc));
    putBytes(p, {0xFF, 0xD0});
    putBytes(p, {0x48, 0x83, 0xC4, 0x38});
    putBytes(p, {0xC3});
    FlushInstructionCache(GetCurrentProcess(), f, 4096);
    return f;
}

HWND findActiveGameWindow() {
    HWND fg = GetForegroundWindow();
    if (!fg) return nullptr;
    DWORD pid = 0;
    const DWORD tid = GetWindowThreadProcessId(fg, &pid);
    if (pid != GetCurrentProcessId()) return nullptr;
    GUITHREADINFO gi{};
    gi.cbSize = sizeof gi;
    if (GetGUIThreadInfo(tid, &gi) && gi.hwndFocus) {
        DWORD fpid = 0;
        GetWindowThreadProcessId(gi.hwndFocus, &fpid);
        if (fpid == GetCurrentProcessId()) return gi.hwndFocus;
    }
    return fg;
}

bool attachGuardToWindow(HWND w) {
    if (!w) return false;
    if (findGuard(w)) return true;
    GuardFwd* f = static_cast<GuardFwd*>(GetPropW(w, kGuardPropName));
    if (!f) {
        f = allocateGuardThunk();
        if (!f || !f->callWindowProc) return false;
        const LONG_PTR prev = SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(f->code));
        if (!prev) return false;
        f->orig = static_cast<uint64_t>(prev);
        SetPropW(w, kGuardPropName, f);
    }
    g_guards.push_back({w, f});
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&f->fn), reinterpret_cast<LONG64>(&guardWndProc));
    return true;
}

std::string readClipboardUtf8() {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h))) {
            std::wstring line;
            for (size_t i = 0; w[i] && w[i] != L'\r' && w[i] != L'\n' && i < 1024; ++i) {
                if (w[i] == L'\t') line.push_back(L' ');
                else if (w[i] >= 32 && w[i] != 127) line.push_back(w[i]);
            }
            if (!line.empty()) {
                const int n = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), int(line.size()), nullptr, 0, nullptr, nullptr);
                if (n > 0) {
                    out.resize(size_t(n));
                    WideCharToMultiByte(CP_UTF8, 0, line.c_str(), int(line.size()), &out[0], n, nullptr, nullptr);
                }
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return TextEditBuffer::trimUtf8(out);
}

void writeClipboardUtf8(const std::string& s) {
    if (s.empty() || !OpenClipboard(nullptr)) return;
    EmptyClipboard();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), nullptr, 0);
    if (n > 0) {
        if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, size_t(n + 1) * sizeof(wchar_t))) {
            if (auto* p = static_cast<wchar_t*>(GlobalLock(g))) {
                MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), p, n);
                p[n] = L'\0';
                GlobalUnlock(g);
                if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
            } else {
                GlobalFree(g);
            }
        }
    }
    CloseClipboard();
}

bool isModifierOrControlVk(uint32_t vk) {
    switch (vk) {
        case VK_SHIFT:
        case VK_LSHIFT:
        case VK_RSHIFT:
        case VK_CONTROL:
        case VK_LCONTROL:
        case VK_RCONTROL:
        case VK_MENU:
        case VK_LMENU:
        case VK_RMENU:
        case VK_LWIN:
        case VK_RWIN:
        case VK_CAPITAL:
        case VK_NUMLOCK:
        case VK_SCROLL:
        case VK_TAB:
        case VK_BACK:
        case VK_DELETE:
        case VK_RETURN:
        case VK_ESCAPE:
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
        case VK_HOME:
        case VK_END:
        case VK_PRIOR:
        case VK_NEXT:
        case VK_INSERT:
            return true;
        default:
            return (vk >= VK_F1 && vk <= VK_F24) || (vk >= 0xC3 && vk <= 0xDA);
    }
}

std::string translateVkToUtf8(uint32_t vk, bool shift, bool ctrl, bool alt) {
    if (isModifierOrControlVk(vk)) return {};
    if (ctrl && !alt) return {};

    if (g_keyToText) {
        char buf[16] = {};
        const int n = g_keyToText(DWORD(vk), buf, int(sizeof buf));
        if (n > 0 && n < int(sizeof buf)) {
            std::string s(buf, size_t(n));
            bool ok = true;
            for (unsigned char c : s) {
                if (c < 0x20 || c == 0x7F) {
                    ok = false;
                    break;
                }
            }
            if (ok && !s.empty()) return s;
        }
    }

    BYTE ks[256] = {};
    GetKeyboardState(ks);
    if (shift) ks[VK_SHIFT] = 0x80;
    if (ctrl) ks[VK_CONTROL] = 0x80;
    if (alt) ks[VK_MENU] = 0x80;
    HWND fg = GetForegroundWindow();
    const DWORD tid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    HKL layout = GetKeyboardLayout(tid);
    const UINT sc = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, layout);
    wchar_t wbuf[8] = {};
    const int wn = ToUnicodeEx(vk, sc, ks, wbuf, 8, 0, layout);
    if (wn > 0) {
        const int n = WideCharToMultiByte(CP_UTF8, 0, wbuf, wn, nullptr, 0, nullptr, nullptr);
        if (n > 0) {
            std::string s(size_t(n), '\0');
            WideCharToMultiByte(CP_UTF8, 0, wbuf, wn, &s[0], n, nullptr, nullptr);
            bool ok = true;
            for (unsigned char c : s) {
                if (c < 0x20 || c == 0x7F) {
                    ok = false;
                    break;
                }
            }
            if (ok && !s.empty()) return s;
        }
    }
    return {};
}

float measureText(const std::string& s, float size) {
    if (s.empty()) return 0.0f;
    if (g_getTextWidth) {
        const float w = g_getTextWidth(s.c_str(), size);
        if (w > 0.0f) return w;
    }
    return float(TextEditBuffer::codepointCount(s)) * size * 0.42f;
}

void drawCenteredText(const std::string& s, float x, float cy, float size, uint32_t rgba, int align) {
    if (!g_drawText || s.empty()) return;
    g_drawText(s.c_str(), x, cy - size * 0.74f, size, rgba, align);
}

std::string clipTextToWidth(const std::string& s, float size, float maxW) {
    if (s.empty() || measureText(s, size) <= maxW) return s;
    std::string out = s;
    while (!out.empty() && measureText(out + "...", size) > maxW) {
        out.resize(TextEditBuffer::prevCodepoint(out, out.size()));
    }
    return out + "...";
}

void drawTextField(const TextEditBuffer& buf, const char* placeholder, bool focused,
                   float ix, float iy, float iw, float ih, float textSize, uint64_t nowMs,
                   uint32_t borderColor) {
    g_drawRect(ix - 0.0010f, iy - 0.0018f, iw + 0.0020f, ih + 0.0036f, borderColor);
    g_drawRect(ix, iy, iw, ih, focused ? 0x1E1E2EFFu : 0x161622FFu);

    const float tx = ix + 0.007f;
    const float textCy = iy + ih * 0.5f;
    const float maxTextW = iw - 0.014f;

    std::string shown = buf.value;
    size_t shownCaret = std::min(buf.caret, shown.size());
    while (!shown.empty() && measureText(shown, textSize) > maxTextW) {
        if (shownCaret > shown.size() / 2) {
            const size_t cut = TextEditBuffer::nextCodepoint(shown, 0);
            shown.erase(0, cut);
            shownCaret = (shownCaret >= cut) ? (shownCaret - cut) : 0;
        } else {
            const size_t cut = TextEditBuffer::prevCodepoint(shown, shown.size());
            shown.erase(cut);
            if (shownCaret > shown.size()) shownCaret = shown.size();
        }
    }

    if (focused && buf.selectAll && !shown.empty()) {
        const float selW = std::min(maxTextW, measureText(shown, textSize) + 0.004f);
        g_drawRect(tx - 0.002f, iy + 0.005f, selW, ih - 0.010f, 0xE6B84C66u);
    }

    if (!shown.empty()) {
        drawCenteredText(shown, tx, textCy, textSize, 0xFFFFFFFFu, 0);
    } else if (placeholder && *placeholder) {
        drawCenteredText(placeholder, tx, textCy, textSize, 0x6E6E84FFu, 0);
    }

    const bool showCaret = focused && (((nowMs / 500) % 2) == 0);
    if (showCaret && !buf.selectAll) {
        const std::string before = shown.substr(0, std::min(shownCaret, shown.size()));
        const float cx = tx + std::min(maxTextW, measureText(before, textSize));
        g_drawRect(cx, iy + 0.006f, 0.0015f, ih - 0.012f, 0xE6B84CFFu);
    }
}

float windowAspectRatio() {
    HWND fg = GetForegroundWindow();
    if (fg) {
        RECT r{};
        if (GetClientRect(fg, &r) && r.right > r.left && r.bottom > r.top) {
            const float a = float(r.right - r.left) / float(r.bottom - r.top);
            if (a > 0.5f && a < 5.0f) return a;
        }
    }
    return 16.0f / 9.0f;
}

// Attempts to load a live GTA VI blip icon via ViceHook's `game-picture:<blip_name>` store.
// Returns texture id >= 0 if ready, -2 if still opening, -1 if unavailable.
int tryGetLiveBlipTexture(int iconId) {
    if (!g_createTexture || (!g_drawImage && !g_drawImageAdd)) return -1;
    const IconCatalogEntry* ic = findIconById(iconId);
    if (!ic || !ic->gameName || !ic->gameName[0] || ic->gameName[0] == '(') return -1;

    auto it = g_iconTexCache.find(iconId);
    if (it != g_iconTexCache.end() && it->second != -2) {
        return it->second;
    }
    const std::string req = std::string("game-picture:") + ic->gameName;
    const int tex = g_createTexture(req.c_str());
    g_iconTexCache[iconId] = tex;
    return tex;
}

void drawVectorIconFallback(int iconId, float cx, float cy, float radiusY, float aspect, uint32_t rgba, uint32_t outlineRgba) {
    const float rx = radiusY / aspect;
    const float ry = radiusY;

    auto drawStar = [&](float rScale, uint32_t col) {
        if (!g_drawPoly) return false;
        float pts[20];
        constexpr float kPi = 3.14159265f;
        for (int i = 0; i < 10; ++i) {
            const float ang = -kPi * 0.5f + float(i) * (kPi / 5.0f);
            const float mult = (i % 2 == 0) ? 1.0f : 0.44f;
            pts[i * 2 + 0] = cx + std::cos(ang) * rx * mult * rScale;
            pts[i * 2 + 1] = cy + std::sin(ang) * ry * mult * rScale;
        }
        g_drawPoly(pts, 10, col);
        return true;
    };

    auto drawDiamond = [&](float rScale, uint32_t col) {
        if (!g_drawPoly) return false;
        const float pts[8] = {
            cx, cy - ry * rScale,
            cx + rx * rScale, cy,
            cx, cy + ry * rScale,
            cx - rx * rScale, cy,
        };
        g_drawPoly(pts, 4, col);
        return true;
    };

    auto drawHouse = [&](float rScale, uint32_t col) {
        if (!g_drawPoly) return false;
        const float pts[14] = {
            cx, cy - ry * rScale,
            cx + rx * rScale, cy - ry * 0.10f * rScale,
            cx + rx * 0.70f * rScale, cy - ry * 0.10f * rScale,
            cx + rx * 0.70f * rScale, cy + ry * 0.85f * rScale,
            cx - rx * 0.70f * rScale, cy + ry * 0.85f * rScale,
            cx - rx * 0.70f * rScale, cy - ry * 0.10f * rScale,
            cx - rx * rScale, cy - ry * 0.10f * rScale,
        };
        g_drawPoly(pts, 7, col);
        return true;
    };

    auto drawCirclePoly = [&](float rScale, uint32_t col) {
        if (!g_drawPoly) return false;
        float pts[32];
        constexpr float kTwoPi = 6.2831853f;
        for (int i = 0; i < 16; ++i) {
            const float ang = float(i) * (kTwoPi / 16.0f);
            pts[i * 2 + 0] = cx + std::cos(ang) * rx * rScale;
            pts[i * 2 + 1] = cy + std::sin(ang) * ry * rScale;
        }
        g_drawPoly(pts, 16, col);
        return true;
    };

    if (iconId == 1) {  // Wanted Star
        if (drawStar(1.12f, outlineRgba) && drawStar(0.95f, rgba)) return;
    } else if (iconId == 0) {  // Destination / Waypoint diamond
        if (drawDiamond(1.08f, outlineRgba) && drawDiamond(0.90f, rgba)) {
            drawDiamond(0.32f, 0x12141CFFu);
            return;
        }
    } else if (iconId == 4) {  // Target crosshair
        if (drawCirclePoly(1.05f, outlineRgba) && drawCirclePoly(0.88f, rgba)) {
            drawCirclePoly(0.55f, 0x12141CFFu);
            drawCirclePoly(0.26f, rgba);
            if (g_drawLine) {
                g_drawLine(cx - rx * 1.15f, cy, cx + rx * 1.15f, cy, 0.003f, rgba);
                g_drawLine(cx, cy - ry * 1.15f, cx, cy + ry * 1.15f, 0.003f, rgba);
            }
            return;
        }
    } else if (iconId == 6 || iconId == 44) {  // X / Large X
        if (g_drawLine) {
            const float s = (iconId == 44) ? 0.95f : 0.72f;
            const float w = (iconId == 44) ? 0.011f : 0.007f;
            g_drawLine(cx - rx * s, cy - ry * s, cx + rx * s, cy + ry * s, w + 0.004f, outlineRgba);
            g_drawLine(cx + rx * s, cy - ry * s, cx - rx * s, cy + ry * s, w + 0.004f, outlineRgba);
            g_drawLine(cx - rx * s, cy - ry * s, cx + rx * s, cy + ry * s, w, rgba);
            g_drawLine(cx + rx * s, cy - ry * s, cx - rx * s, cy + ry * s, w, rgba);
            return;
        }
    } else if (iconId == 11 || iconId == 12) {  // House / Garage
        if (drawHouse(1.08f, outlineRgba) && drawHouse(0.92f, rgba)) return;
    }

    // Universal crisp tinted badge + icon glyph/ID for all other icons.
    if (!drawCirclePoly(1.04f, outlineRgba) || !drawCirclePoly(0.90f, rgba)) {
        g_drawRect(cx - rx, cy - ry, rx * 2.0f, ry * 2.0f, outlineRgba);
        g_drawRect(cx - rx * 0.88f, cy - ry * 0.88f, rx * 1.76f, ry * 1.76f, rgba);
    }

    // Pick contrasting inner glyph color based on badge luminance.
    const uint32_t r = (rgba >> 24) & 0xFFu;
    const uint32_t g = (rgba >> 16) & 0xFFu;
    const uint32_t b = (rgba >> 8) & 0xFFu;
    const uint32_t lum = (r * 299u + g * 587u + b * 114u) / 1000u;
    const uint32_t glyphCol = (lum > 140u) ? 0x10121AFFu : 0xFFFFFFFFu;

    const char* glyph = nullptr;
    switch (iconId) {
        case 2: glyph = "S"; break;
        case 3: glyph = "•"; break;
        case 5: glyph = "☠"; break;
        case 7: glyph = "L"; break;
        case 8: case 17: case 18: glyph = "$"; break;
        case 9: glyph = "?"; break;
        case 19: case 20: case 47: glyph = "G"; break;
        case 30: glyph = "F"; break;
        case 38: case 39: case 40: case 41: glyph = "V"; break;
        case 42: glyph = "B"; break;
        case 43: glyph = "P"; break;
        default: break;
    }
    char numBuf[12];
    if (!glyph) {
        std::snprintf(numBuf, sizeof numBuf, "#%d", iconId);
        glyph = numBuf;
    }
    drawCenteredText(glyph, cx, cy, (glyph == numBuf) ? 0.0175f : 0.024f, glyphCol, 1);
}

void drawMarkerEditorBox(const MarkerEditorState& st, uint64_t nowMs) {
    if (!g_drawRect || !g_drawText) return;

    const float aspect = windowAspectRatio();

    // Subtle full-screen dark scrim so the paused game stays visible behind the modal.
    g_drawRect(0.0f, 0.0f, 1.0f, 1.0f, 0x05060C78u);

    // Centered modal card.
    const float bw = 0.58f;
    const float bh = 0.49f;
    const float bx = 0.5f - bw * 0.5f;
    const float by = 0.22f;
    const float padX = 0.014f;

    if (g_drawBlur) {
        g_drawBlur(bx, by, bw, bh, 0.016f, 0x0A0B14CCu);
    }

    // Gold accent border + card body
    g_drawRect(bx - 0.0018f, by - 0.0030f, bw + 0.0036f, bh + 0.0060f, 0xE6B84CFFu);
    g_drawRect(bx, by, bw, bh, 0x0D0E17F6u);

    // Header bar
    const float headerH = 0.044f;
    g_drawRect(bx, by, bw, headerH, 0x141625FFu);
    g_drawRect(bx, by + headerH, bw, 0.0018f, 0xE6B84C99u);
    drawCenteredText("EDIT CUSTOM MARKER", bx + padX, by + headerH * 0.5f, 0.0175f, 0xE6B84CFFu, 0);
    drawCenteredText("GAME PAUSED", bx + bw - padX, by + headerH * 0.5f, 0.0130f, 0x62E2B6FFu, 2);

    // Split body into Left Controls (63%) and Right Live Preview (33%)
    const float bodyTop = by + headerH + 0.014f;
    const float footerH = 0.034f;
    const float bodyH = bh - headerH - footerH - 0.022f;
    const float leftX = bx + padX;
    const float leftW = bw * 0.625f;
    const float rightX = leftX + leftW + 0.014f;
    const float rightW = (bx + bw - padX) - rightX;

    // Subtle vertical divider
    g_drawRect(rightX - 0.007f, bodyTop, 0.0012f, bodyH, 0x2B2E44FFu);

    const uint32_t kFocusBorder = 0xE6B84CFFu;
    const uint32_t kIdleBorder = 0x3A3D56FFu;
    const uint32_t kFocusLabel = 0xE6B84CFFu;
    const uint32_t kIdleLabel = 0x9B9EB4FFu;

    // ---- ROW 0: NAME ----
    float y = bodyTop;
    const bool focName = (st.row == MarkerEditorRow::Name);
    drawCenteredText(focName ? "> 1. NAME" : "  1. NAME", leftX, y + 0.009f, 0.0135f,
                     focName ? kFocusLabel : kIdleLabel, 0);
    y += 0.021f;
    drawTextField(st.nameBuf, "Type marker name...", focName, leftX, y, leftW, 0.038f, 0.0180f, nowMs,
                  focName ? kFocusBorder : kIdleBorder);
    y += 0.049f;

    // ---- ROW 1: COLOR PRESETS (0..11) ----
    const bool focCol = (st.row == MarkerEditorRow::ColorPreset);
    {
        std::string colLbl = (focCol ? "> 2. COLOR   [" : "  2. COLOR   [") + colorDisplayName(st.color);
        if (st.color.presetId >= 0) {
            char nb[16];
            std::snprintf(nb, sizeof nb, " #%d", st.color.presetId);
            colLbl += nb;
        }
        colLbl += "]";
        drawCenteredText(colLbl, leftX, y + 0.009f, 0.0135f, focCol ? kFocusLabel : kIdleLabel, 0);
    }
    y += 0.022f;
    {
        const int count = colorCatalogCount();
        const float gap = 0.0045f;
        const float sw = (leftW - gap * float(count - 1)) / float(count);
        const float sh = 0.032f;
        // Row highlight frame when focused
        if (focCol) {
            g_drawRect(leftX - 0.003f, y - 0.004f, leftW + 0.006f, sh + 0.008f, 0xE6B84C28u);
        }
        for (int i = 0; i < count; ++i) {
            ColorValue pv{};
            pv.presetId = i;
            const uint32_t rgb = colorPreviewRgb(pv);
            const uint32_t fillRgba = (rgb << 8) | 0xFFu;
            const float sx = leftX + float(i) * (sw + gap);
            const bool selected = (st.color.presetId == i);
            const uint32_t rim = selected ? (focCol ? 0xFFFFFFFFu : 0xE6B84CFFu) : 0x4E526EFFu;
            const float rimPad = selected ? 0.0018f : 0.0009f;
            g_drawRect(sx - rimPad, y - rimPad * aspect, sw + rimPad * 2.0f, sh + rimPad * 2.0f * aspect, rim);
            g_drawRect(sx, y, sw, sh, fillRgba);
            if (selected) {
                const uint32_t lum = (((rgb >> 16) & 0xFFu) * 299u + ((rgb >> 8) & 0xFFu) * 587u + (rgb & 0xFFu) * 114u) / 1000u;
                const uint32_t dotCol = (lum > 140u) ? 0x10121AFFu : 0xFFFFFFFFu;
                g_drawRect(sx + sw * 0.36f, y + sh * 0.36f, sw * 0.28f, sh * 0.28f, dotCol);
            }
        }
    }
    y += 0.044f;

    // ---- ROW 2: CUSTOM HEX (#RRGGBB) ----
    const bool focHex = (st.row == MarkerEditorRow::ColorHex);
    drawCenteredText(focHex ? "> 3. CUSTOM HEX" : "  3. CUSTOM HEX", leftX, y + 0.009f, 0.0135f,
                     focHex ? kFocusLabel : kIdleLabel, 0);
    drawCenteredText(st.hexValid ? "Valid #RRGGBB" : "Type 6 hex digits", leftX + leftW, y + 0.009f, 0.0120f,
                     st.hexValid ? 0x62E2B6FFu : 0xF0A84CFFu, 2);
    y += 0.021f;
    {
        const float chipW = 0.026f;
        const float hexH = 0.034f;
        const uint32_t liveRgb = colorPreviewRgb(st.color);
        g_drawRect(leftX - 0.0009f, y - 0.0015f, chipW + 0.0018f, hexH + 0.0030f, 0x8084A0FFu);
        g_drawRect(leftX, y, chipW, hexH, (liveRgb << 8) | 0xFFu);
        const float hx = leftX + chipW + 0.007f;
        const float hw = leftW - chipW - 0.007f;
        drawTextField(st.hexBuf, "#RRGGBB (e.g. #111111)", focHex, hx, y, hw, hexH, 0.0165f, nowMs,
                      focHex ? kFocusBorder : kIdleBorder);
    }
    y += 0.046f;

    // ---- ROW 3: ICON PICKER (ALL CATALOG ICONS + LIVE FILTER) ----
    const bool focIcon = (st.row == MarkerEditorRow::Icon);
    const IconCatalogEntry* curIcon = findIconById(st.iconId);
    {
        char hdr[96];
        std::snprintf(hdr, sizeof hdr, "%s 4. ICON  (%zu / %d)",
                      focIcon ? ">" : " ", st.filteredIcons.size(), iconCatalogCount());
        drawCenteredText(hdr, leftX, y + 0.009f, 0.0135f, focIcon ? kFocusLabel : kIdleLabel, 0);
        const std::string filtHint = st.iconSearchBuf.value.empty()
                                         ? (focIcon ? "Type ID or name to filter" : "")
                                         : ("Filter: " + st.iconSearchBuf.value);
        if (!filtHint.empty()) {
            drawCenteredText(filtHint, leftX + leftW, y + 0.009f, 0.0120f,
                             st.iconSearchBuf.value.empty() ? 0x7A7E96FFu : 0x62E2B6FFu, 2);
        }
    }
    y += 0.021f;
    {
        const float listH = (by + bh - footerH - 0.010f) - y;
        g_drawRect(leftX - 0.0010f, y - 0.0018f, leftW + 0.0020f, listH + 0.0036f,
                   focIcon ? kFocusBorder : kIdleBorder);
        g_drawRect(leftX, y, leftW, listH, 0x131522FFu);

        const int totalVis = 5;
        const float rowH = listH / float(totalVis);
        if (st.filteredIcons.empty()) {
            drawCenteredText("No icons match filter (Backspace to clear)", leftX + leftW * 0.5f,
                             y + listH * 0.5f, 0.0140f, 0xF08080FFu, 1);
        } else {
            const int n = int(st.filteredIcons.size());
            int selIdx = st.selectedFilteredIndex();
            if (selIdx < 0) selIdx = 0;
            const int start = std::clamp(selIdx - totalVis / 2, 0, std::max(0, n - totalVis));
            const int end = std::min(n, start + totalVis);
            for (int r = start; r < end; ++r) {
                const int id = st.filteredIcons[size_t(r)];
                const IconCatalogEntry* e = findIconById(id);
                const float ry = y + float(r - start) * rowH;
                const bool isSel = (r == selIdx);
                if (isSel) {
                    g_drawRect(leftX + 0.002f, ry + 0.0015f, leftW - 0.004f, rowH - 0.003f,
                               focIcon ? 0xE6B84C44u : 0xFFFFFF1Au);
                }
                char line[128];
                std::snprintf(line, sizeof line, "%s#%02d  %s",
                              isSel ? "< " : "  ", id, e ? e->displayName : "Custom");
                const std::string leftTxt = clipTextToWidth(line, 0.0145f, leftW * 0.66f);
                drawCenteredText(leftTxt, leftX + 0.006f, ry + rowH * 0.5f, 0.0145f,
                                 isSel ? 0xFFFFFFFFu : 0xB0B4C8FFu, 0);
                if (e && e->category && e->category[0]) {
                    const std::string catTxt = isSel ? (std::string(e->category) + " >") : std::string(e->category);
                    drawCenteredText(clipTextToWidth(catTxt, 0.0115f, leftW * 0.31f),
                                     leftX + leftW - 0.006f, ry + rowH * 0.5f, 0.0115f,
                                     isSel ? 0xE6B84CFFu : 0x6E728AFFu, 2);
                }
            }
        }
    }

    // ---- RIGHT COLUMN: LIVE PREVIEW ----
    {
        drawCenteredText("LIVE PREVIEW", rightX + rightW * 0.5f, bodyTop + 0.009f, 0.0135f, 0x9B9EB4FFu, 1);

        const float tileY = bodyTop + 0.024f;
        const float tileW = rightW;
        const float tileH = std::min(0.20f, rightW * aspect * 0.78f);
        // Dark GTA VI map-styled preview box
        g_drawRect(rightX - 0.0010f, tileY - 0.0018f, tileW + 0.0020f, tileH + 0.0036f, 0x3D415EFFu);
        g_drawRect(rightX, tileY, tileW, tileH, 0x161A26FFu);

        // Subtle map-grid lines inside preview tile
        for (int g = 1; g < 4; ++g) {
            const float gx = rightX + tileW * (float(g) / 4.0f);
            const float gy = tileY + tileH * (float(g) / 4.0f);
            g_drawRect(gx, tileY, 0.0008f, tileH, 0xFFFFFF0Cu);
            g_drawRect(rightX, gy, tileW, 0.0014f, 0xFFFFFF0Cu);
        }

        const float cx = rightX + tileW * 0.5f;
        const float cy = tileY + tileH * 0.5f;
        const uint32_t rgb = colorPreviewRgb(st.color);
        const uint32_t rgba = (rgb << 8) | 0xFFu;
        const uint32_t rC = (rgb >> 16) & 0xFFu;
        const uint32_t gC = (rgb >> 8) & 0xFFu;
        const uint32_t bC = rgb & 0xFFu;
        const uint32_t lum = (rC * 299u + gC * 587u + bC * 114u) / 1000u;
        const uint32_t outlineRgba = (lum < 55u) ? 0xD8DCE8FFu : 0x0A0B12EEu;

        // Preferred path: render exact color-tinted icon (real game TTPF texture when matched,
        // else crisp 64x64 anti-aliased SDF silhouette) into a single dynamic ViceHook pixel texture.
        bool drewPreview = false;
        if (g_createTextureFromPixels && g_drawImage) {
            const uint32_t curGen = g_blipPreview.generation();
            if (g_previewTexId < 0 || g_previewTexIconId != st.iconId || g_previewTexRgb != rgb ||
                g_previewTexGen != curGen) {
                const IconImage img = g_blipPreview.getIcon(st.iconId);
                tintIconToBgra(img, rgb, &g_previewBgra);
                if (!g_previewBgra.empty() && img.width > 0 && img.height > 0) {
                    if (g_previewTexId < 0) {
                        g_previewTexId = g_createTextureFromPixels(g_previewBgra.data(), img.width, img.height);
                    } else if (!g_setTexturePixels ||
                               g_setTexturePixels(g_previewTexId, g_previewBgra.data(), img.width, img.height) == FALSE) {
                        g_previewTexId = g_createTextureFromPixels(g_previewBgra.data(), img.width, img.height);
                    }
                    g_previewTexIconId = st.iconId;
                    g_previewTexRgb = rgb;
                    g_previewTexGen = curGen;
                    g_previewTexFromGame = img.fromGameStore;
                    g_previewTexInternalName = img.internalName;
                }
            }
            if (g_previewTexId >= 0) {
                const float ih = tileH * 0.62f;
                const float iw = ih / aspect;
                g_drawImage(g_previewTexId, cx - iw * 0.5f, cy - ih * 0.5f, iw, ih, 1.0f);
                drewPreview = true;
            }
        }
        if (!drewPreview) {
            const int liveTex = tryGetLiveBlipTexture(st.iconId);
            if (liveTex >= 0 && g_drawImage) {
                const float ih = tileH * 0.56f;
                const float iw = ih / aspect;
                if (lum < 55u) {
                    g_drawRect(cx - iw * 0.56f, cy - ih * 0.56f, iw * 1.12f, ih * 1.12f, 0xD8DCE838u);
                    g_drawImage(liveTex, cx - iw * 0.5f, cy - ih * 0.5f, iw, ih, 0.95f);
                } else if (g_drawImageAdd) {
                    g_drawImageAdd(liveTex, cx - iw * 0.5f, cy - ih * 0.5f, iw, ih, (rgb << 8) | 0x80u);
                } else {
                    g_drawImage(liveTex, cx - iw * 0.5f, cy - ih * 0.5f, iw, ih, 1.0f);
                }
            } else {
                drawVectorIconFallback(st.iconId, cx, cy, tileH * 0.27f, aspect, rgba, outlineRgba);
            }
        }

        // Hover-card summary underneath the map preview tile
        float py = tileY + tileH + 0.018f;
        const std::string dispName = st.nameBuf.value.empty() ? "Custom Marker" : st.nameBuf.value;
        drawCenteredText(clipTextToWidth(dispName, 0.0170f, rightW - 0.008f),
                         cx, py, 0.0170f, 0xFFFFFFFFu, 1);
        py += 0.024f;

        char iconSummary[96];
        std::snprintf(iconSummary, sizeof iconSummary, "#%d · %s",
                      st.iconId, curIcon ? curIcon->displayName : "Custom");
        drawCenteredText(clipTextToWidth(iconSummary, 0.0130f, rightW - 0.008f),
                         cx, py, 0.0130f, 0xC4C8DCFFu, 1);
        py += 0.019f;

        const std::string rawGameName =
            !g_previewTexInternalName.empty()
                ? g_previewTexInternalName
                : (curIcon && curIcon->gameName && curIcon->gameName[0] ? std::string(curIcon->gameName) : std::string());
        if (!rawGameName.empty()) {
            drawCenteredText(clipTextToWidth(rawGameName, 0.0108f, rightW - 0.008f),
                             cx, py, 0.0108f, 0x7E84A0FFu, 1);
            py += 0.019f;
        } else {
            py += 0.006f;
        }

        const std::string colSummary = colorDisplayName(st.color) + " (" + colorHexString(st.color) + ")";
        drawCenteredText(clipTextToWidth(colSummary, 0.0125f, rightW - 0.008f),
                         cx, py, 0.0125f, (lum < 55u) ? 0xC4C8DCFFu : rgba, 1);
        py += 0.025f;

        // Visual SAVE / CANCEL hint badges
        const float btnW = (rightW - 0.008f) * 0.5f;
        const float btnH = 0.032f;
        g_drawRect(rightX, py, btnW, btnH, 0xE6B84C33u);
        g_drawRect(rightX, py, btnW, 0.0018f, 0xE6B84CFFu);
        drawCenteredText("ENTER: SAVE", rightX + btnW * 0.5f, py + btnH * 0.5f, 0.0120f, 0xE6B84CFFu, 1);

        const float btn2X = rightX + btnW + 0.008f;
        g_drawRect(btn2X, py, btnW, btnH, 0xFFFFFF14u);
        g_drawRect(btn2X, py, btnW, 0.0018f, 0x7A7E96FFu);
        drawCenteredText("ESC: CANCEL", btn2X + btnW * 0.5f, py + btnH * 0.5f, 0.0120f, 0xC0C4D8FFu, 1);
    }

    // Footer bar
    const float fy = by + bh - footerH;
    g_drawRect(bx, fy, bw, footerH, 0x121422FFu);
    g_drawRect(bx, fy, bw, 0.0014f, 0x2B2E44FFu);
    drawCenteredText("Up/Down or Tab: Section   |   Left/Right: Pick   |   PgUp/PgDn: +/-10   |   Enter: Save   |   Esc: Cancel",
                     bx + bw * 0.5f, fy + footerH * 0.5f, 0.0120f, 0xA8ACC2FFu, 1);
}

}  // namespace

void TextInputOverlay::init(uintptr_t gameBase, void (*logFn)(const std::string&)) {
    m_initialized = true;
    if (const HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
        g_drawRect = reinterpret_cast<DrawRectFn>(GetProcAddress(vh, "drawRect"));
        g_drawText = reinterpret_cast<DrawTextFn>(GetProcAddress(vh, "drawText"));
        g_getTextWidth = reinterpret_cast<GetTextWidthFn>(GetProcAddress(vh, "getTextWidth"));
        g_drawPoly = reinterpret_cast<DrawPolyFn>(GetProcAddress(vh, "drawPoly"));
        g_drawLine = reinterpret_cast<DrawLineFn>(GetProcAddress(vh, "drawLine"));
        g_drawBlur = reinterpret_cast<DrawBlurFn>(GetProcAddress(vh, "drawBlur"));
        g_createTexture = reinterpret_cast<CreateTextureFn>(GetProcAddress(vh, "createTexture"));
        g_createTextureFromPixels =
            reinterpret_cast<CreateTextureFromPixelsFn>(GetProcAddress(vh, "createTextureFromPixels"));
        g_setTexturePixels = reinterpret_cast<SetTexturePixelsFn>(GetProcAddress(vh, "setTexturePixels"));
        g_drawImage = reinterpret_cast<DrawImageFn>(GetProcAddress(vh, "drawImage"));
        g_drawImageAdd = reinterpret_cast<DrawImageAddFn>(GetProcAddress(vh, "drawImageAdd"));
        g_keyToText = reinterpret_cast<KeyToTextFn>(GetProcAddress(vh, "keyToText"));
        g_blockGameInput = reinterpret_cast<BlockGameInputFn>(GetProcAddress(vh, "blockGameInput"));
    }
    g_blipPreview.init(gameBase, logFn);
    g_previewTexId = -1;
    g_previewTexIconId = -999;
    g_previewTexRgb = 0xFFFFFFFFu;
    g_previewTexGen = 0xFFFFFFFFu;
    g_previewTexFromGame = false;
    g_previewTexInternalName.clear();
    g_previewBgra.clear();
}

void TextInputOverlay::shutdown() {
    m_initialized = false;
    m_active = false;
    m_keepBlockUntilMs = 0;
    m_repeatVk = 0;
    m_repeatNextMs = 0;
    g_guardMode.store(0, std::memory_order_release);
    for (auto& p : g_guards) {
        InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&p.second->fn), 0);
    }
    g_guards.clear();
    g_iconTexCache.clear();
    g_blipPreview.shutdown();
    g_previewTexId = -1;
    g_previewTexIconId = -999;
    g_previewBgra.clear();
    clearEvents();
    clearAteArrays();
    clearKeyDownArray();
}

bool TextInputOverlay::canDraw() const {
    return g_drawRect != nullptr && g_drawText != nullptr;
}

bool TextInputOverlay::isActive() const {
    return m_active;
}

bool TextInputOverlay::isBlockingGameInput() const {
    if (m_active) return true;
    if (g_guardMode.load(std::memory_order_acquire) == 2) return true;
    const uint64_t now = GetTickCount64();
    return m_keepBlockUntilMs != 0 && now < m_keepBlockUntilMs;
}

std::string TextInputOverlay::capabilitySummary() const {
    char buf[192];
    std::snprintf(buf, sizeof buf, "overlay=%d block=%d keyToText=%d poly=%d tex=%d pixTex=%d blur=%d",
                  canDraw() ? 1 : 0, g_blockGameInput ? 1 : 0, g_keyToText ? 1 : 0,
                  g_drawPoly ? 1 : 0, g_createTexture ? 1 : 0, g_createTextureFromPixels ? 1 : 0,
                  g_drawBlur ? 1 : 0);
    return buf;
}

void TextInputOverlay::onViceHookKey(uint32_t vk, bool isUp, bool wasDown, bool isWithAlt) {
    if (!m_initialized || vk == 0 || vk >= 256) return;
    setTrackedKey(vk, !isUp);
    if (isUp) {
        if (g_guardMode.load(std::memory_order_acquire) == 2) {
            g_ateKey[vk].store(false, std::memory_order_relaxed);
            g_ateRaw[vk].store(false, std::memory_order_relaxed);
        }
        return;
    }
    if (!m_active || wasDown) return;
    const bool ctrl = isModHeldTracked(VK_CONTROL, VK_LCONTROL, VK_RCONTROL);
    const bool shift = isModHeldTracked(VK_SHIFT, VK_LSHIFT, VK_RSHIFT);
    const bool alt = isWithAlt || isModHeldTracked(VK_MENU, VK_LMENU, VK_RMENU);
    std::string typed = translateVkToUtf8(vk, shift, ctrl, alt);
    enqueuePressDedup(vk, ctrl, shift, alt, std::move(typed), false);
}

bool TextInputOverlay::openMarkerEditor(uint64_t markerId, const std::string& initialLabel,
                                        int initialIconId, const std::string& initialIconRaw,
                                        const ColorValue& initialColor) {
    if (!m_initialized || m_active || !canDraw()) return false;
    HWND w = findActiveGameWindow();
    if (!w) return false;
    attachGuardToWindow(w);

    clearEvents();
    clearAteArrays();
    setTrackedKey(VK_CONTROL, false);
    setTrackedKey(VK_SHIFT, false);
    setTrackedKey(VK_MENU, false);
    {
        std::lock_guard<std::mutex> lock(g_evMutex);
        g_statWinEv = 0;
        g_statVhEv = 0;
        g_statDedup = 0;
    }
    g_cancelRequested.store(false, std::memory_order_release);
    m_state.reset(markerId, initialLabel, initialIconId, initialIconRaw, initialColor);
    m_openedAtMs = GetTickCount64();
    m_keepBlockUntilMs = 0;
    m_repeatVk = 0;
    m_repeatNextMs = 0;
    m_active = true;

    g_heartbeatMs.store(m_openedAtMs, std::memory_order_release);
    g_guardMode.store(1, std::memory_order_release);
    if (g_blockGameInput) g_blockGameInput(kVhBlockKeyboard | kVhBlockPadNav | kVhBlockMouse);
    return true;
}

void TextInputOverlay::finishSession() {
    m_active = false;
    m_repeatVk = 0;
    m_repeatNextMs = 0;
    clearEvents();
    const uint64_t now = GetTickCount64();
    g_lingerStartMs.store(now, std::memory_order_release);
    m_keepBlockUntilMs = now + 150;
    bool anyHeld = false;
    for (int i = 0; i < 256; ++i) {
        if (g_ateKey[i].load(std::memory_order_relaxed) || g_ateRaw[i].load(std::memory_order_relaxed)) {
            anyHeld = true;
            break;
        }
    }
    g_guardMode.store(anyHeld ? 2 : 0, std::memory_order_release);
    if (g_blockGameInput) g_blockGameInput(kVhBlockKeyboard | kVhBlockPadNav);
}

void TextInputOverlay::cancel() {
    if (!m_active) return;
    finishSession();
}

TextInputOverlay::PollStatus TextInputOverlay::tick(MarkerEditResult* outResult, std::string* outDiag) {
    if (!m_initialized) return PollStatus::Idle;
    if (!m_active) {
        static uint64_t s_lastAttachMs = 0;
        const uint64_t nowIdle = GetTickCount64();
        if (nowIdle - s_lastAttachMs >= 1000) {
            s_lastAttachMs = nowIdle;
            if (HWND w = findActiveGameWindow()) attachGuardToWindow(w);
        }
        bool stillLinger = false;
        if (g_guardMode.load(std::memory_order_acquire) == 2) {
            const uint64_t ls = g_lingerStartMs.load(std::memory_order_acquire);
            if (ls == 0 || (nowIdle > ls && (nowIdle - ls) > kLingerTimeoutMs)) {
                g_guardMode.store(0, std::memory_order_release);
                clearAteArrays();
            } else {
                bool anyHeld = false;
                for (int i = 0; i < 256; ++i) {
                    const bool down = g_keyDown[i].load(std::memory_order_relaxed);
                    if (!down) {
                        g_ateKey[i].store(false, std::memory_order_relaxed);
                        g_ateRaw[i].store(false, std::memory_order_relaxed);
                    } else if (g_ateKey[i].load(std::memory_order_relaxed) ||
                               g_ateRaw[i].load(std::memory_order_relaxed)) {
                        anyHeld = true;
                    }
                }
                if (anyHeld) {
                    stillLinger = true;
                    m_keepBlockUntilMs = std::max(m_keepBlockUntilMs, nowIdle + 150);
                } else {
                    g_guardMode.store(0, std::memory_order_release);
                }
            }
        }
        if (stillLinger || (m_keepBlockUntilMs != 0 && nowIdle < m_keepBlockUntilMs)) {
            if (g_blockGameInput) g_blockGameInput(kVhBlockKeyboard | kVhBlockPadNav);
        } else {
            m_keepBlockUntilMs = 0;
        }
        return PollStatus::Idle;
    }

    const uint64_t nowMs = GetTickCount64();
    g_heartbeatMs.store(nowMs, std::memory_order_release);
    if (g_blockGameInput) g_blockGameInput(kVhBlockKeyboard | kVhBlockPadNav | kVhBlockMouse);

    auto makeDiag = [&]() -> std::string {
        std::lock_guard<std::mutex> lock(g_evMutex);
        char b[160];
        std::snprintf(b, sizeof b, "win=%d vh=%d dedup=%d pixTex=%d gameIcon=%d",
                      g_statWinEv, g_statVhEv, g_statDedup, g_previewTexId >= 0 ? 1 : 0,
                      g_previewTexFromGame ? 1 : 0);
        return b;
    };

    if (g_cancelRequested.exchange(false, std::memory_order_acq_rel) || !findActiveGameWindow()) {
        if (outDiag) *outDiag = makeDiag();
        finishSession();
        return PollStatus::Cancelled;
    }

    std::vector<QueuedInputEvent> batch;
    {
        std::lock_guard<std::mutex> lock(g_evMutex);
        batch.swap(g_evQueue);
    }

    auto dispatchKey = [&](uint32_t vk, bool ctrl, bool shift, bool alt, const std::string& preText) -> TextEditAction {
        std::string pasteStr;
        if (ctrl && !alt && vk == 'V') pasteStr = readClipboardUtf8();
        std::string copyOut;
        const TextEditAction act = m_state.handleKey(vk, ctrl, shift, alt, preText, pasteStr, &copyOut);
        if (!copyOut.empty()) writeClipboardUtf8(copyOut);
        return act;
    };

    for (const auto& ev : batch) {
        const TextEditAction act = dispatchKey(ev.code, ev.ctrl, ev.shift, ev.alt, ev.text);
        if (act == TextEditAction::Submit) {
            const MarkerEditResult res = m_state.buildResult();
            if (outDiag) *outDiag = makeDiag();
            finishSession();
            if (outResult) *outResult = res;
            return PollStatus::Submitted;
        }
        if (act == TextEditAction::Cancel) {
            if (outDiag) *outDiag = makeDiag();
            finishSession();
            return PollStatus::Cancelled;
        }
        if (isRepeatableEditorVk(ev.code, ev.ctrl)) {
            m_repeatVk = ev.code;
            m_repeatNextMs = nowMs + kRepeatDelayMs;
        } else {
            m_repeatVk = 0;
        }
    }

    if (m_repeatVk != 0) {
        if (!g_keyDown[m_repeatVk].load(std::memory_order_relaxed)) {
            m_repeatVk = 0;
        } else if (nowMs >= m_repeatNextMs) {
            const bool ctrl = isModHeldTracked(VK_CONTROL, VK_LCONTROL, VK_RCONTROL);
            const bool shift = isModHeldTracked(VK_SHIFT, VK_LSHIFT, VK_RSHIFT);
            const bool alt = isModHeldTracked(VK_MENU, VK_LMENU, VK_RMENU);
            for (int step = 0; step < 3 && nowMs >= m_repeatNextMs; ++step) {
                std::string repText = translateVkToUtf8(m_repeatVk, shift, ctrl, alt);
                dispatchKey(m_repeatVk, ctrl, shift, alt, repText);
                m_repeatNextMs += kRepeatRateMs;
            }
            if (m_repeatNextMs + 250 < nowMs) m_repeatNextMs = nowMs + kRepeatRateMs;
        }
    }

    drawMarkerEditorBox(m_state, nowMs);
    return PollStatus::Active;
}
#endif

}  // namespace lqol
