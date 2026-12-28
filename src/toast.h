#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lqol {

struct ToastEntry {
    std::string text;
    int count = 1;
    double shownMs = 0.0;
    double lifeMs = 4500.0;
    bool highlight = false;
};

struct ToastRenderItem {
    std::string displayText;
    float alpha = 1.0f;
    bool highlight = false;
};

// Pure portable notification queue (unit-tested on Linux).
// Mirrors Kerosene's bottom-left upward stack in the top-left corner:
//   - Newest toast appears at index 0 (top), pushing older toasts downward.
//   - Lifetime advances only via active foreground frame dt (clamped <= 80 ms/frame),
//     so loading hitches, deferred overlay startup, and Alt-Tab never eat a toast's time.
//   - Identical active messages deduplicate with a "(xN)" counter and refresh cleanly.
class ToastQueue {
public:
    static constexpr size_t kMaxQueued = 12;
    static constexpr size_t kMaxVisible = 4;
    static constexpr double kMaxFrameDtMs = 80.0;
    static constexpr double kFadeInMs = 180.0;
    static constexpr double kFadeOutMs = 350.0;

    static double defaultLifeMs(const std::string& text, bool highlight) {
        const double base = std::clamp(4500.0 + 35.0 * double(text.size()), 4500.0, 9000.0);
        return highlight ? std::max(base, 7000.0) : base;
    }

    void push(const std::string& text, double minLifeMs = 0.0, bool highlight = false) {
        if (text.empty()) return;
        const double life = std::max(defaultLifeMs(text, highlight), minLifeMs);

        for (size_t i = 0; i < m_items.size(); ++i) {
            if (m_items[i].text == text) {
                ToastEntry updated = std::move(m_items[i]);
                m_items.erase(m_items.begin() + std::ptrdiff_t(i));
                ++updated.count;
                updated.shownMs = 0.0;
                updated.lifeMs = std::max(updated.lifeMs, life);
                updated.highlight = updated.highlight || highlight;
                m_items.push_back(std::move(updated));  // move to newest (top)
                return;
            }
        }

        ToastEntry entry{};
        entry.text = text;
        entry.count = 1;
        entry.shownMs = 0.0;
        entry.lifeMs = life;
        entry.highlight = highlight;
        m_items.push_back(std::move(entry));
        if (m_items.size() > kMaxQueued) {
            m_items.erase(m_items.begin());
        }
    }

    void clear() { m_items.clear(); }
    bool empty() const { return m_items.empty(); }
    size_t size() const { return m_items.size(); }

    // Advances timers only on the newest kMaxVisible toasts while the game is actively visible
    // in the foreground, and returns items ordered NEWEST FIRST (top -> downward stack).
    std::vector<ToastRenderItem> tickAndLayout(double rawDtMs, bool foregroundVisible) {
        std::vector<ToastRenderItem> out;
        if (m_items.empty()) return out;

        const double dt = (foregroundVisible && rawDtMs > 0.0) ? std::min(rawDtMs, kMaxFrameDtMs) : 0.0;
        const size_t firstVis = (m_items.size() > kMaxVisible) ? (m_items.size() - kMaxVisible) : 0;
        if (dt > 0.0) {
            for (size_t i = firstVis; i < m_items.size(); ++i) {
                m_items[i].shownMs += dt;
            }
            m_items.erase(std::remove_if(m_items.begin(), m_items.end(),
                                         [](const ToastEntry& t) { return t.shownMs >= t.lifeMs; }),
                          m_items.end());
        }
        if (m_items.empty()) return out;

        const size_t from = (m_items.size() > kMaxVisible) ? (m_items.size() - kMaxVisible) : 0;
        out.reserve(m_items.size() - from);
        // Newest first -> index 0 draws at top-left, older items stack downward below it.
        for (size_t i = m_items.size(); i-- > from;) {
            const ToastEntry& t = m_items[i];
            const double left = std::max(0.0, t.lifeMs - t.shownMs);
            const float fadeIn = float(std::min(1.0, (t.shownMs + 0.1) / kFadeInMs));
            const float fadeOut = float(std::min(1.0, left / kFadeOutMs));
            const float alpha = std::min(fadeIn, fadeOut);
            if (alpha <= 0.01f) continue;

            std::string label = t.text;
            if (t.count > 1) {
                label += "  (x" + std::to_string(t.count) + ")";
            }
            out.push_back(ToastRenderItem{std::move(label), alpha, t.highlight});
        }
        return out;
    }

private:
    std::vector<ToastEntry> m_items;  // oldest first; newest at back
};

}  // namespace lqol
