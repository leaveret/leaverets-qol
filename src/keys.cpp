#include "keys.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace lqol {
namespace {

std::string trimUpper(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && (s[b] == ' ' || s[b] == '\t' || s[b] == '\r' || s[b] == '\n')) ++b;
    while (e > b && (s[e - 1] == ' ' || s[e - 1] == '\t' || s[e - 1] == '\r' || s[e - 1] == '\n')) --e;
    std::string r = s.substr(b, e - b);
    for (char& c : r) {
        if (c >= 'a' && c <= 'z') c = char(c - 32);
    }
    return r;
}

struct NamedVk {
    const char* name;
    uint32_t vk;
};

const NamedVk kNamedKeys[] = {
    {"BACKSPACE", 0x08}, {"TAB", 0x09}, {"ENTER", 0x0D}, {"RETURN", 0x0D},
    {"PAUSE", 0x13}, {"CAPSLOCK", 0x14}, {"ESC", 0x1B}, {"ESCAPE", 0x1B},
    {"SPACE", 0x20}, {"PAGEUP", 0x21}, {"PGUP", 0x21}, {"PAGEDOWN", 0x22}, {"PGDN", 0x22},
    {"END", 0x23}, {"HOME", 0x24}, {"LEFT", 0x25}, {"UP", 0x26}, {"RIGHT", 0x27}, {"DOWN", 0x28},
    {"INSERT", 0x2D}, {"INS", 0x2D}, {"DELETE", 0x2E}, {"DEL", 0x2E},
    {"NUM0", 0x60}, {"NUM1", 0x61}, {"NUM2", 0x62}, {"NUM3", 0x63}, {"NUM4", 0x64},
    {"NUM5", 0x65}, {"NUM6", 0x66}, {"NUM7", 0x67}, {"NUM8", 0x68}, {"NUM9", 0x69},
    {"NUM*", 0x6A}, {"NUM+", 0x6B}, {"NUM-", 0x6D}, {"NUM.", 0x6E}, {"NUM/", 0x6F},
    {"F1", 0x70}, {"F2", 0x71}, {"F3", 0x72}, {"F4", 0x73}, {"F5", 0x74}, {"F6", 0x75},
    {"F7", 0x76}, {"F8", 0x77}, {"F9", 0x78}, {"F10", 0x79}, {"F11", 0x7A}, {"F12", 0x7B},
    {"NUMLOCK", 0x90}, {"SCROLLLOCK", 0x91},
    {"SEMICOLON", 0xBA}, {"PLUS", 0xBB}, {"EQUALS", 0xBB}, {"COMMA", 0xBC},
    {"MINUS", 0xBD}, {"PERIOD", 0xBE}, {"SLASH", 0xBF}, {"TILDE", 0xC0}, {"GRAVE", 0xC0},
    {"LBRACKET", 0xDB}, {"BACKSLASH", 0xDC}, {"RBRACKET", 0xDD}, {"QUOTE", 0xDE},
    {"MOUSE3", 0x04}, {"MOUSE4", 0x05}, {"MOUSE5", 0x06},
};

uint32_t parseSingleVk(const std::string& tok) {
    if (tok.size() == 1) {
        const char c = tok[0];
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return uint32_t(static_cast<unsigned char>(c));
        switch (c) {
        case ';': return 0xBA;
        case '=': return 0xBB;
        case ',': return 0xBC;
        case '-': return 0xBD;
        case '.': return 0xBE;
        case '/': return 0xBF;
        case '`': return 0xC0;
        case '[': return 0xDB;
        case '\\': return 0xDC;
        case ']': return 0xDD;
        case '\'': return 0xDE;
        default: break;
        }
    }
    if (tok.size() > 2 && tok[0] == '0' && tok[1] == 'X') {
        char* end = nullptr;
        const unsigned long v = std::strtoul(tok.c_str() + 2, &end, 16);
        if (end && *end == '\0' && v > 0 && v <= 0xFF) return uint32_t(v);
        return 0;
    }
    for (const NamedVk& nk : kNamedKeys) {
        if (tok == nk.name) return nk.vk;
    }
    return 0;
}

std::string vkToName(uint32_t vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
        return std::string(1, char(vk));
    }
    for (const NamedVk& nk : kNamedKeys) {
        if (nk.vk == vk) return nk.name;
    }
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%02X", unsigned(vk));
    return buf;
}

}  // namespace

bool parseKeyCombo(const std::string& text, KeyCombo* out) {
    *out = KeyCombo{};
    const std::string s = trimUpper(text);
    if (s.empty() || s == "NONE" || s == "OFF") return true;

    std::vector<std::string> parts;
    size_t start = 0;
    while (start <= s.size()) {
        size_t pos = s.find('+', start);
        if (pos == std::string::npos) pos = s.size();
        const std::string p = trimUpper(s.substr(start, pos - start));
        if (!p.empty()) parts.push_back(p);
        if (pos == s.size()) break;
        start = pos + 1;
    }
    if (parts.empty()) return true;

    KeyCombo res{};
    for (const std::string& p : parts) {
        if (p == "CTRL" || p == "CONTROL") res.ctrl = true;
        else if (p == "SHIFT") res.shift = true;
        else if (p == "ALT") res.alt = true;
        else {
            if (res.vk != 0) return false;  // two primary keys
            res.vk = parseSingleVk(p);
            if (res.vk == 0) return false;
        }
    }
    if (res.vk == 0) return false;
    *out = res;
    return true;
}

std::string formatKeyCombo(const KeyCombo& combo) {
    if (!combo.valid()) return "";
    std::string out;
    if (combo.ctrl) out += "Ctrl+";
    if (combo.shift) out += "Shift+";
    if (combo.alt) out += "Alt+";
    out += vkToName(combo.vk);
    return out;
}

}  // namespace lqol
