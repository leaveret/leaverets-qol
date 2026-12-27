#pragma once
#include <cstdint>
#include <string>

namespace lqol {

struct KeyCombo {
    uint32_t vk = 0;  // Windows Virtual-Key code; 0 = unbound/disabled
    bool ctrl = false;
    bool shift = false;
    bool alt = false;

    bool valid() const { return vk != 0; }
    bool matches(uint32_t pressedVk, bool ctrlDown, bool shiftDown, bool altDown) const {
        return vk != 0 && vk == pressedVk && ctrl == ctrlDown && shift == shiftDown && alt == altDown;
    }
    bool operator==(const KeyCombo& o) const {
        return vk == o.vk && ctrl == o.ctrl && shift == o.shift && alt == o.alt;
    }
};

// Parses strings like "K", "Shift+K", "Alt+K", "Ctrl+Shift+F7", "Num5", "Mouse4", "0x4B", or "" (unbound).
bool parseKeyCombo(const std::string& text, KeyCombo* out);
std::string formatKeyCombo(const KeyCombo& combo);

}  // namespace lqol
