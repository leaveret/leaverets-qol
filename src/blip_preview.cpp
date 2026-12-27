#include "blip_preview.h"
#include "json.h"
#include "ttpf.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <cwctype>
#endif

namespace lqol {
namespace {

constexpr int kFallbackSize = 64;
constexpr float kPi = 3.14159265358979323846f;

// Signed distance helpers in normalized [-1, +1] icon coordinates (y down).
inline float sdCircle(float px, float py, float cx, float cy, float r) {
    const float dx = px - cx, dy = py - cy;
    return std::sqrt(dx * dx + dy * dy) - r;
}

inline float sdBox(float px, float py, float cx, float cy, float hx, float hy) {
    const float dx = std::fabs(px - cx) - hx;
    const float dy = std::fabs(py - cy) - hy;
    const float ox = std::max(dx, 0.0f), oy = std::max(dy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f);
}

inline float sdRoundBox(float px, float py, float cx, float cy, float hx, float hy, float r) {
    return sdBox(px, py, cx, cy, std::max(0.0f, hx - r), std::max(0.0f, hy - r)) - r;
}

inline float sdSegment(float px, float py, float ax, float ay, float bx, float by, float r) {
    const float pax = px - ax, pay = py - ay;
    const float bax = bx - ax, bay = by - ay;
    const float denom = bax * bax + bay * bay;
    const float h = (denom > 1e-6f) ? std::clamp((pax * bax + pay * bay) / denom, 0.0f, 1.0f) : 0.0f;
    const float dx = pax - bax * h, dy = pay - bay * h;
    return std::sqrt(dx * dx + dy * dy) - r;
}

inline float sdTriangle(float px, float py, float ax, float ay, float bx, float by, float cx, float cy) {
    const float e0x = bx - ax, e0y = by - ay;
    const float e1x = cx - bx, e1y = cy - by;
    const float e2x = ax - cx, e2y = ay - cy;
    const float v0x = px - ax, v0y = py - ay;
    const float v1x = px - bx, v1y = py - by;
    const float v2x = px - cx, v2y = py - cy;
    auto proj = [](float vx, float vy, float ex, float ey) {
        const float t = std::clamp((vx * ex + vy * ey) / std::max(1e-6f, ex * ex + ey * ey), 0.0f, 1.0f);
        const float dx = vx - ex * t, dy = vy - ey * t;
        return dx * dx + dy * dy;
    };
    const float d2 = std::min({proj(v0x, v0y, e0x, e0y), proj(v1x, v1y, e1x, e1y), proj(v2x, v2y, e2x, e2y)});
    const float c0 = v0x * e0y - v0y * e0x;
    const float c1 = v1x * e1y - v1y * e1x;
    const float c2 = v2x * e2y - v2y * e2x;
    const bool inside = (c0 >= 0.0f && c1 >= 0.0f && c2 >= 0.0f) ||
                        (c0 <= 0.0f && c1 <= 0.0f && c2 <= 0.0f);
    return inside ? -std::sqrt(d2) : std::sqrt(d2);
}

inline float sdRing(float px, float py, float cx, float cy, float r, float halfThick) {
    return std::fabs(sdCircle(px, py, cx, cy, r)) - halfThick;
}

inline float sdStar5(float px, float py, float cx, float cy, float rOuter, float rInner) {
    float vx[10], vy[10];
    for (int i = 0; i < 10; ++i) {
        const float ang = -kPi * 0.5f + float(i) * (kPi / 5.0f);
        const float r = (i % 2 == 0) ? rOuter : rInner;
        vx[i] = cx + r * std::cos(ang);
        vy[i] = cy + r * std::sin(ang);
    }
    bool inside = false;
    float minD2 = 1e9f;
    for (int i = 0, j = 9; i < 10; j = i++) {
        if (((vy[i] > py) != (vy[j] > py)) &&
            (px < (vx[j] - vx[i]) * (py - vy[i]) / (vy[j] - vy[i]) + vx[i])) {
            inside = !inside;
        }
        const float ex = vx[j] - vx[i], ey = vy[j] - vy[i];
        const float wx = px - vx[i], wy = py - vy[i];
        const float t = std::clamp((wx * ex + wy * ey) / std::max(1e-6f, ex * ex + ey * ey), 0.0f, 1.0f);
        const float dx = wx - ex * t, dy = wy - ey * t;
        minD2 = std::min(minD2, dx * dx + dy * dy);
    }
    return inside ? -std::sqrt(minD2) : std::sqrt(minD2);
}

inline float sdUnion(float a, float b) { return std::min(a, b); }
inline float sdSub(float a, float b) { return std::max(a, -b); }

// Evaluates signed distance (< 0 inside) for each GTA VI catalog icon in [-1, +1] space.
float evalIconSdf(int iconId, float x, float y) {
    switch (iconId) {
        case 0: {  // Destination / Waypoint Pin
            float head = sdCircle(x, y, 0.0f, -0.22f, 0.46f);
            float tip = sdTriangle(x, y, -0.40f, -0.04f, 0.40f, -0.04f, 0.0f, 0.78f);
            float pin = sdUnion(head, tip);
            return sdSub(pin, sdCircle(x, y, 0.0f, -0.22f, 0.17f));
        }
        case 1:  // Wanted Star
            return sdStar5(x, y, 0.0f, 0.04f, 0.80f, 0.34f);

        case 2: {  // Secret (4-point diamond sparkle)
            float d1 = sdTriangle(x, y, 0.0f, -0.80f, 0.28f, 0.0f, -0.28f, 0.0f);
            float d2 = sdTriangle(x, y, 0.0f, 0.80f, -0.28f, 0.0f, 0.28f, 0.0f);
            float d3 = sdTriangle(x, y, -0.80f, 0.0f, 0.0f, -0.28f, 0.0f, 0.28f);
            float d4 = sdTriangle(x, y, 0.80f, 0.0f, 0.0f, 0.28f, 0.0f, -0.28f);
            return std::min({d1, d2, d3, d4});
        }
        case 3:  // Objective (ring + center dot)
            return sdUnion(sdRing(x, y, 0.0f, 0.0f, 0.62f, 0.13f), sdCircle(x, y, 0.0f, 0.0f, 0.24f));

        case 4:  // Target (crosshair)
        case 20: {  // Gun Range
            float d = sdRing(x, y, 0.0f, 0.0f, 0.56f, 0.10f);
            d = sdUnion(d, sdSegment(x, y, 0.0f, -0.82f, 0.0f, -0.32f, 0.08f));
            d = sdUnion(d, sdSegment(x, y, 0.0f, 0.32f, 0.0f, 0.82f, 0.08f));
            d = sdUnion(d, sdSegment(x, y, -0.82f, 0.0f, -0.32f, 0.0f, 0.08f));
            d = sdUnion(d, sdSegment(x, y, 0.32f, 0.0f, 0.82f, 0.0f, 0.08f));
            return sdUnion(d, sdCircle(x, y, 0.0f, 0.0f, 0.12f));
        }
        case 5: {  // Skull
            float cranium = sdCircle(x, y, 0.0f, -0.14f, 0.56f);
            float jaw = sdRoundBox(x, y, 0.0f, 0.42f, 0.30f, 0.28f, 0.10f);
            float d = sdUnion(cranium, jaw);
            d = sdSub(d, sdCircle(x, y, -0.22f, -0.08f, 0.14f));
            d = sdSub(d, sdCircle(x, y, 0.22f, -0.08f, 0.14f));
            d = sdSub(d, sdTriangle(x, y, 0.0f, 0.05f, -0.08f, 0.22f, 0.08f, 0.22f));
            d = sdSub(d, sdBox(x, y, -0.11f, 0.58f, 0.03f, 0.14f));
            d = sdSub(d, sdBox(x, y, 0.11f, 0.58f, 0.03f, 0.14f));
            return d;
        }
        case 6:  // Dead / X
            return sdUnion(sdSegment(x, y, -0.56f, -0.56f, 0.56f, 0.56f, 0.14f),
                           sdSegment(x, y, 0.56f, -0.56f, -0.56f, 0.56f, 0.14f));

        case 44:  // Large X (Destroyed Veh)
            return sdUnion(sdSegment(x, y, -0.70f, -0.70f, 0.70f, 0.70f, 0.18f),
                           sdSegment(x, y, 0.70f, -0.70f, -0.70f, 0.70f, 0.18f));

        case 7: {  // Lock
            float body = sdRoundBox(x, y, 0.0f, 0.24f, 0.52f, 0.44f, 0.10f);
            float shackle = sdRing(x, y, 0.0f, -0.26f, 0.32f, 0.10f);
            shackle = std::max(shackle, y + 0.14f);
            float d = sdUnion(body, shackle);
            return sdSub(d, sdCircle(x, y, 0.0f, 0.24f, 0.12f));
        }
        case 8:   // Cash ($)
        case 18: {  // ATM ($)
            float bar = sdBox(x, y, 0.0f, 0.0f, 0.08f, 0.78f);
            float top = sdRing(x, y, 0.0f, -0.24f, 0.26f, 0.10f);
            top = sdSub(top, sdBox(x, y, 0.32f, -0.10f, 0.24f, 0.14f));
            float bot = sdRing(x, y, 0.0f, 0.24f, 0.26f, 0.10f);
            bot = sdSub(bot, sdBox(x, y, -0.32f, 0.10f, 0.24f, 0.14f));
            return std::min({bar, top, bot});
        }
        case 9:    // Unknown Mission (?)
        case 10: { // Stranger (?)
            float arc = sdRing(x, y, 0.0f, -0.32f, 0.30f, 0.11f);
            arc = sdSub(arc, sdBox(x, y, -0.25f, -0.08f, 0.25f, 0.24f));
            float stem = sdSegment(x, y, 0.24f, -0.14f, 0.0f, 0.20f, 0.11f);
            float dot = sdCircle(x, y, 0.0f, 0.58f, 0.12f);
            return std::min({arc, stem, dot});
        }
        case 11: {  // House / Safehouse
            float roof = sdTriangle(x, y, 0.0f, -0.76f, -0.78f, -0.04f, 0.78f, -0.04f);
            float wall = sdBox(x, y, 0.0f, 0.34f, 0.54f, 0.40f);
            float d = sdUnion(roof, wall);
            return sdSub(d, sdBox(x, y, 0.0f, 0.48f, 0.16f, 0.28f));
        }
        case 12: {  // Garage
            float roof = sdTriangle(x, y, 0.0f, -0.72f, -0.80f, -0.14f, 0.80f, -0.14f);
            float wall = sdBox(x, y, 0.0f, 0.30f, 0.68f, 0.44f);
            float d = sdUnion(roof, wall);
            d = sdSub(d, sdBox(x, y, 0.0f, 0.36f, 0.44f, 0.36f));
            d = sdUnion(d, sdBox(x, y, 0.0f, 0.20f, 0.40f, 0.05f));
            d = sdUnion(d, sdBox(x, y, 0.0f, 0.42f, 0.40f, 0.05f));
            return d;
        }
        case 13: {  // Bed
            float d = sdBox(x, y, 0.0f, 0.20f, 0.76f, 0.18f);
            d = sdUnion(d, sdBox(x, y, -0.66f, -0.02f, 0.10f, 0.46f));
            d = sdUnion(d, sdBox(x, y, 0.66f, 0.26f, 0.10f, 0.22f));
            d = sdUnion(d, sdRoundBox(x, y, -0.34f, -0.04f, 0.20f, 0.12f, 0.06f));
            return d;
        }
        case 14:   // Wardrobe
        case 21: { // Clothes Store (Coat Hanger)
            float hook = sdRing(x, y, 0.0f, -0.46f, 0.16f, 0.06f);
            hook = sdSub(hook, sdBox(x, y, -0.16f, -0.36f, 0.14f, 0.12f));
            float left = sdSegment(x, y, 0.0f, -0.26f, -0.74f, 0.28f, 0.08f);
            float right = sdSegment(x, y, 0.0f, -0.26f, 0.74f, 0.28f, 0.08f);
            float base = sdSegment(x, y, -0.74f, 0.28f, 0.74f, 0.28f, 0.08f);
            return std::min({hook, left, right, base});
        }
        case 15: {  // Fridge
            float body = sdRoundBox(x, y, 0.0f, 0.0f, 0.44f, 0.76f, 0.10f);
            float d = sdSub(body, sdBox(x, y, 0.0f, -0.18f, 0.46f, 0.03f));
            d = sdSub(d, sdBox(x, y, 0.24f, -0.44f, 0.04f, 0.12f));
            d = sdSub(d, sdBox(x, y, 0.24f, 0.14f, 0.04f, 0.18f));
            return d;
        }
        case 16: {  // Bath
            float tub = sdRoundBox(x, y, 0.0f, 0.24f, 0.72f, 0.30f, 0.16f);
            float rim = sdBox(x, y, 0.0f, -0.04f, 0.80f, 0.06f);
            float pipe = sdSegment(x, y, -0.58f, -0.06f, -0.58f, -0.56f, 0.06f);
            float head = sdSegment(x, y, -0.58f, -0.56f, -0.36f, -0.56f, 0.06f);
            return std::min({tub, rim, pipe, head});
        }
        case 17: {  // Bank (Classical Temple)
            float roof = sdTriangle(x, y, 0.0f, -0.76f, -0.78f, -0.30f, 0.78f, -0.30f);
            float base = sdBox(x, y, 0.0f, 0.62f, 0.76f, 0.12f);
            float c1 = sdBox(x, y, -0.46f, 0.12f, 0.10f, 0.38f);
            float c2 = sdBox(x, y, 0.0f, 0.12f, 0.10f, 0.38f);
            float c3 = sdBox(x, y, 0.46f, 0.12f, 0.10f, 0.38f);
            return std::min({roof, base, c1, c2, c3});
        }
        case 19:   // Gun Store
        case 47: { // Pistol
            float slide = sdRoundBox(x, y, 0.06f, -0.22f, 0.72f, 0.16f, 0.04f);
            float grip = sdSegment(x, y, -0.42f, -0.06f, -0.58f, 0.56f, 0.16f);
            float guard = sdRing(x, y, -0.14f, 0.08f, 0.14f, 0.04f);
            return std::min({slide, grip, guard});
        }
        case 22: {  // Shoe Store
            float sole = sdRoundBox(x, y, 0.04f, 0.32f, 0.72f, 0.16f, 0.08f);
            float upper = sdRoundBox(x, y, -0.24f, 0.02f, 0.38f, 0.28f, 0.10f);
            float toe = sdCircle(x, y, 0.46f, 0.22f, 0.22f);
            return std::min({sole, upper, toe});
        }
        case 23: {  // Barber (Scissors)
            float b1 = sdSegment(x, y, -0.44f, 0.34f, 0.62f, -0.60f, 0.08f);
            float b2 = sdSegment(x, y, 0.44f, 0.34f, -0.62f, -0.60f, 0.08f);
            float r1 = sdRing(x, y, -0.46f, 0.48f, 0.22f, 0.07f);
            float r2 = sdRing(x, y, 0.46f, 0.48f, 0.22f, 0.07f);
            return std::min({b1, b2, r1, r2});
        }
        case 24: {  // Tattoo (Needle / Pen)
            float shaft = sdSegment(x, y, -0.52f, 0.52f, 0.56f, -0.56f, 0.14f);
            float tip = sdTriangle(x, y, -0.76f, 0.76f, -0.42f, 0.62f, -0.62f, 0.42f);
            return sdUnion(shaft, tip);
        }
        case 25: {  // Jewelry (Cut Diamond)
            float top = sdBox(x, y, 0.0f, -0.30f, 0.56f, 0.22f);
            top = sdSub(top, sdTriangle(x, y, -0.82f, -0.58f, -0.36f, -0.58f, -0.82f, -0.06f));
            top = sdSub(top, sdTriangle(x, y, 0.82f, -0.58f, 0.36f, -0.58f, 0.82f, -0.06f));
            float bot = sdTriangle(x, y, -0.74f, -0.10f, 0.74f, -0.10f, 0.0f, 0.76f);
            return sdUnion(top, bot);
        }
        case 26: {  // Pawn Shop (3 Balls)
            return std::min({sdCircle(x, y, -0.36f, -0.24f, 0.28f),
                             sdCircle(x, y, 0.36f, -0.24f, 0.28f),
                             sdCircle(x, y, 0.0f, 0.32f, 0.28f)});
        }
        case 27: {  // Electronics (Lightning Bolt)
            float t1 = sdTriangle(x, y, 0.24f, -0.80f, -0.46f, 0.08f, 0.10f, 0.08f);
            float t2 = sdTriangle(x, y, -0.24f, 0.80f, 0.46f, -0.08f, -0.10f, -0.08f);
            return sdUnion(t1, t2);
        }
        case 28:   // Convenience Store (Shopping Bag)
        case 68: case 69: case 70: case 71: case 72: case 73:
        case 74: case 75: case 76: case 77: case 78: {
            float bag = sdRoundBox(x, y, 0.0f, 0.16f, 0.56f, 0.54f, 0.10f);
            float handle = sdRing(x, y, 0.0f, -0.38f, 0.26f, 0.08f);
            handle = std::max(handle, y + 0.32f);
            return sdUnion(bag, handle);
        }
        case 29: {  // Liquor Store (Bottle)
            float body = sdRoundBox(x, y, 0.0f, 0.24f, 0.28f, 0.50f, 0.10f);
            float neck = sdBox(x, y, 0.0f, -0.42f, 0.11f, 0.30f);
            return sdUnion(body, neck);
        }
        case 30: {  // Gas Station (Fuel Pump)
            float pump = sdRoundBox(x, y, -0.14f, 0.04f, 0.38f, 0.68f, 0.08f);
            pump = sdSub(pump, sdBox(x, y, -0.14f, -0.26f, 0.22f, 0.16f));
            float hose = sdSegment(x, y, 0.24f, -0.24f, 0.56f, -0.24f, 0.07f);
            float hose2 = sdSegment(x, y, 0.56f, -0.24f, 0.56f, 0.44f, 0.07f);
            return std::min({pump, hose, hose2});
        }
        case 31: {  // Bar (Martini Glass)
            float cup = sdTriangle(x, y, -0.66f, -0.62f, 0.66f, -0.62f, 0.0f, 0.10f);
            float stem = sdBox(x, y, 0.0f, 0.38f, 0.07f, 0.32f);
            float foot = sdBox(x, y, 0.0f, 0.68f, 0.38f, 0.07f);
            return std::min({cup, stem, foot});
        }
        case 32: {  // Nightclub (Music Note)
            float h1 = sdCircle(x, y, -0.34f, 0.46f, 0.22f);
            float h2 = sdCircle(x, y, 0.36f, 0.32f, 0.22f);
            float s1 = sdBox(x, y, -0.18f, -0.02f, 0.07f, 0.50f);
            float s2 = sdBox(x, y, 0.52f, -0.16f, 0.07f, 0.50f);
            float beam = sdSegment(x, y, -0.18f, -0.50f, 0.52f, -0.64f, 0.10f);
            return std::min({h1, h2, s1, s2, beam});
        }
        case 33: {  // Food / Restaurant (Fork & Knife)
            float fork = sdBox(x, y, -0.32f, 0.18f, 0.07f, 0.58f);
            float t1 = sdBox(x, y, -0.48f, -0.46f, 0.045f, 0.28f);
            float t2 = sdBox(x, y, -0.32f, -0.46f, 0.045f, 0.28f);
            float t3 = sdBox(x, y, -0.16f, -0.46f, 0.045f, 0.28f);
            float fbar = sdBox(x, y, -0.32f, -0.18f, 0.20f, 0.07f);
            float knife = sdBox(x, y, 0.32f, 0.26f, 0.07f, 0.50f);
            float blade = sdRoundBox(x, y, 0.30f, -0.34f, 0.14f, 0.40f, 0.08f);
            return std::min({fork, t1, t2, t3, fbar, knife, blade});
        }
        case 34: {  // Ice Cream Cone
            float cone = sdTriangle(x, y, -0.36f, -0.04f, 0.36f, -0.04f, 0.0f, 0.78f);
            float scoop = sdCircle(x, y, 0.0f, -0.28f, 0.38f);
            return sdUnion(cone, scoop);
        }
        case 35:   // Car Rental
        case 38:   // Car
        case 41: { // Taxi
            float lower = sdRoundBox(x, y, 0.0f, 0.16f, 0.76f, 0.22f, 0.08f);
            float cabin = sdRoundBox(x, y, 0.0f, -0.14f, 0.46f, 0.22f, 0.10f);
            float d = sdUnion(lower, cabin);
            if (iconId == 41) d = sdUnion(d, sdBox(x, y, 0.0f, -0.44f, 0.18f, 0.09f));  // taxi roof sign
            d = sdSub(d, sdCircle(x, y, -0.44f, 0.38f, 0.17f));
            d = sdSub(d, sdCircle(x, y, 0.44f, 0.38f, 0.17f));
            d = sdUnion(d, sdRing(x, y, -0.44f, 0.38f, 0.14f, 0.06f));
            d = sdUnion(d, sdRing(x, y, 0.44f, 0.38f, 0.14f, 0.06f));
            return d;
        }
        case 39: {  // Motorcycle
            float w1 = sdRing(x, y, -0.52f, 0.32f, 0.26f, 0.09f);
            float w2 = sdRing(x, y, 0.52f, 0.32f, 0.26f, 0.09f);
            float frame = sdSegment(x, y, -0.52f, 0.32f, 0.14f, -0.16f, 0.09f);
            float fork = sdSegment(x, y, 0.52f, 0.32f, 0.24f, -0.40f, 0.08f);
            float seat = sdSegment(x, y, -0.34f, -0.06f, 0.12f, -0.06f, 0.09f);
            return std::min({w1, w2, frame, fork, seat});
        }
        case 40: {  // Van
            float body = sdRoundBox(x, y, 0.0f, 0.04f, 0.76f, 0.36f, 0.10f);
            float d = sdSub(body, sdBox(x, y, 0.36f, -0.10f, 0.24f, 0.12f));
            d = sdSub(d, sdCircle(x, y, -0.44f, 0.40f, 0.17f));
            d = sdSub(d, sdCircle(x, y, 0.44f, 0.40f, 0.17f));
            d = sdUnion(d, sdRing(x, y, -0.44f, 0.40f, 0.14f, 0.06f));
            d = sdUnion(d, sdRing(x, y, 0.44f, 0.40f, 0.14f, 0.06f));
            return d;
        }
        case 36:   // Bus Stop
        case 37: { // Train Station
            float body = sdRoundBox(x, y, 0.0f, -0.02f, 0.56f, 0.66f, 0.12f);
            float d = sdSub(body, sdBox(x, y, 0.0f, -0.24f, 0.40f, 0.20f));
            d = sdSub(d, sdCircle(x, y, -0.28f, 0.34f, 0.09f));
            d = sdSub(d, sdCircle(x, y, 0.28f, 0.34f, 0.09f));
            return d;
        }
        case 42: {  // Boat
            float hull = sdTriangle(x, y, -0.78f, 0.16f, 0.78f, 0.16f, 0.44f, 0.54f);
            float hull2 = sdTriangle(x, y, -0.78f, 0.16f, 0.44f, 0.54f, -0.48f, 0.54f);
            float sail = sdTriangle(x, y, -0.06f, -0.72f, -0.06f, 0.06f, 0.56f, 0.06f);
            float sail2 = sdTriangle(x, y, -0.16f, -0.50f, -0.16f, 0.06f, -0.54f, 0.06f);
            return std::min({hull, hull2, sail, sail2});
        }
        case 43: {  // Plane (crisp top-down airplane matching GTA VI minimap plane blip!)
            float fuse = sdRoundBox(x, y, 0.0f, 0.0f, 0.11f, 0.78f, 0.10f);
            float wingL = sdTriangle(x, y, -0.08f, -0.26f, -0.08f, 0.08f, -0.82f, 0.24f);
            float wingL2 = sdTriangle(x, y, -0.08f, -0.26f, -0.82f, 0.24f, -0.82f, 0.06f);
            float wingR = sdTriangle(x, y, 0.08f, -0.26f, 0.08f, 0.08f, 0.82f, 0.24f);
            float wingR2 = sdTriangle(x, y, 0.08f, -0.26f, 0.82f, 0.24f, 0.82f, 0.06f);
            float tailL = sdTriangle(x, y, -0.06f, 0.46f, -0.06f, 0.70f, -0.40f, 0.76f);
            float tailL2 = sdTriangle(x, y, -0.06f, 0.46f, -0.40f, 0.76f, -0.40f, 0.62f);
            float tailR = sdTriangle(x, y, 0.06f, 0.46f, 0.06f, 0.70f, 0.40f, 0.76f);
            float tailR2 = sdTriangle(x, y, 0.06f, 0.46f, 0.40f, 0.76f, 0.40f, 0.62f);
            return std::min({fuse, wingL, wingL2, wingR, wingR2, tailL, tailL2, tailR, tailR2});
        }
        case 45: {  // Golf (Flag + Hole)
            float pole = sdBox(x, y, -0.14f, -0.04f, 0.06f, 0.68f);
            float flag = sdTriangle(x, y, -0.10f, -0.72f, -0.10f, -0.22f, 0.56f, -0.47f);
            float hole = sdRoundBox(x, y, -0.14f, 0.66f, 0.36f, 0.11f, 0.10f);
            return std::min({pole, flag, hole});
        }
        case 46: {  // Stunt Jump (Ramp + Arrow)
            float ramp = sdTriangle(x, y, -0.74f, 0.56f, 0.68f, 0.56f, 0.68f, -0.18f);
            float arrow = sdSegment(x, y, -0.46f, 0.02f, 0.26f, -0.58f, 0.08f);
            float head = sdTriangle(x, y, 0.42f, -0.72f, 0.06f, -0.66f, 0.34f, -0.36f);
            return std::min({ramp, arrow, head});
        }
        case 48:   // Person (NPC)
        case 49: { // Person (Large)
            const float sc = (iconId == 49) ? 1.12f : 0.92f;
            float head = sdCircle(x, y, 0.0f, -0.38f * sc, 0.24f * sc);
            float body = sdRoundBox(x, y, 0.0f, 0.28f * sc, 0.42f * sc, 0.34f * sc, 0.22f * sc);
            return sdUnion(head, body);
        }
        case 50: case 51: case 52: case 53: case 79: {  // Gang Shield / Crest
            float top = sdRoundBox(x, y, 0.0f, -0.22f, 0.60f, 0.38f, 0.10f);
            float bot = sdTriangle(x, y, -0.60f, 0.06f, 0.60f, 0.06f, 0.0f, 0.80f);
            float shield = sdUnion(top, bot);
            return sdSub(shield, sdStar5(x, y, 0.0f, 0.0f, 0.28f, 0.12f));
        }
        default: {  // Extra icons (54..94): clean category-coded emblem
            if (iconId >= 54 && iconId <= 56) {  // Story Mission Diamond
                float t1 = sdTriangle(x, y, 0.0f, -0.74f, -0.64f, 0.0f, 0.64f, 0.0f);
                float t2 = sdTriangle(x, y, 0.0f, 0.74f, -0.64f, 0.0f, 0.64f, 0.0f);
                return sdSub(sdUnion(t1, t2), sdCircle(x, y, 0.0f, 0.0f, 0.22f));
            }
            if (iconId >= 57 && iconId <= 67) {  // Extra Activity Icons (flag emblem)
                float pole = sdBox(x, y, -0.34f, 0.0f, 0.07f, 0.72f);
                float flag = sdRoundBox(x, y, 0.14f, -0.34f, 0.44f, 0.30f, 0.06f);
                return sdUnion(pole, flag);
            }
            // Extra Map / Mission Icons (rounded pin emblem)
            float ring = sdRing(x, y, 0.0f, 0.0f, 0.56f, 0.14f);
            float dot = sdCircle(x, y, 0.0f, 0.0f, 0.20f);
            return sdUnion(ring, dot);
        }
    }
}

}  // namespace

namespace {

inline uint16_t rdU16(const uint8_t* p) {
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
inline uint32_t rdU32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline uint64_t rdU64(const uint8_t* p) {
    return uint64_t(rdU32(p)) | (uint64_t(rdU32(p + 4)) << 32);
}
inline bool rscVirtOff(uint64_t q, size_t* out) {
    if (q < 0x50000000ull || q >= 0x58000000ull) return false;
    *out = size_t(q - 0x50000000ull);
    return true;
}
inline bool rscPhysOff(uint64_t q, size_t* out) {
    if (q < 0x60000000ull || q >= 0x70000000ull) return false;
    *out = size_t(q - 0x60000000ull);
    return true;
}
inline bool isZlibHeader(const uint8_t* p, size_t rem) {
    if (rem < 2) return false;
    const unsigned cmf = p[0], flg = p[1];
    return (cmf & 15u) == 8u && (cmf >> 4) <= 7u && ((cmf << 8) | flg) % 31u == 0u && (flg & 0x20u) == 0u;
}
bool dxgiLayout(uint32_t dxgi, bool* outIsBc, size_t* outBpe) {
    switch (dxgi) {
        case 28: case 29: case 87: case 91:
            *outIsBc = false; *outBpe = 4; return true;
        case 70: case 71: case 72:
            *outIsBc = true; *outBpe = 8; return true;
        case 76: case 77: case 78:
            *outIsBc = true; *outBpe = 16; return true;
        case 79: case 80: case 81:
            *outIsBc = true; *outBpe = 8; return true;
        case 97: case 98: case 99:
            *outIsBc = true; *outBpe = 16; return true;
        default:
            return false;
    }
}
size_t padded4kbBytes(uint32_t w, uint32_t h, bool isBc, size_t bpe) {
    const size_t ew = std::max<size_t>(1, isBc ? ((w + 3u) / 4u) : w);
    const size_t eh = std::max<size_t>(1, isBc ? ((h + 3u) / 4u) : h);
    size_t tw = 64, th = 64;
    if (bpe == 16) { tw = 16; th = 16; }
    else if (bpe == 8) { tw = 32; th = 16; }
    else if (bpe == 4) { tw = 32; th = 32; }
    else if (bpe == 2) { tw = 64; th = 32; }
    const size_t pw = ((ew + tw - 1) / tw) * tw;
    const size_t ph = ((eh + th - 1) / th) * th;
    return pw * ph * bpe;
}

bool findNextZlibNear(const uint8_t* raw, size_t len, size_t start, size_t* outPos) {
    const size_t limit = std::min(len, start + 4096u);
    for (size_t i = start; i + 2 <= limit; ++i) {
        if (isZlibHeader(raw + i, len - i)) {
            *outPos = i;
            return true;
        }
    }
    return false;
}

}  // namespace

std::vector<uint8_t> deswizzle4kbD(const uint8_t* raw, size_t rawLen, uint32_t w, uint32_t h,
                                    bool isBc, size_t bpe) {
    const size_t ew = std::max<size_t>(1, isBc ? ((w + 3u) / 4u) : w);
    const size_t eh = std::max<size_t>(1, isBc ? ((h + 3u) / 4u) : h);
    size_t tw = 64, th = 64;
    if (bpe == 16) { tw = 16; th = 16; }
    else if (bpe == 8) { tw = 32; th = 16; }
    else if (bpe == 4) { tw = 32; th = 32; }
    else if (bpe == 2) { tw = 64; th = 32; }
    const size_t pw = ((ew + tw - 1) / tw) * tw;
    const size_t ph = ((eh + th - 1) / th) * th;
    const size_t needed = pw * ph * bpe;
    const size_t linLen = ew * eh * bpe;
    std::vector<uint8_t> out(linLen, 0u);
    if (!raw || rawLen < needed) {
        if (raw && rawLen > 0) std::memcpy(out.data(), raw, std::min(rawLen, linLen));
        return out;
    }

    const size_t tilesX = pw / tw;
    const size_t elemsPerTile = tw * th;
    for (size_t y = 0; y < eh; ++y) {
        const size_t ty = y / th;
        const size_t ly = y % th;
        for (size_t x = 0; x < ew; ++x) {
            const size_t tx = x / tw;
            const size_t lx = x % tw;
            const size_t tIdx = ty * tilesX + tx;
            size_t m = 0;
            if (bpe == 16) {
                m = (ly & 3u) | ((lx & 3u) << 2) | (((ly >> 2) & 1u) << 4) | (((lx >> 2) & 1u) << 5) |
                    (((ly >> 3) & 1u) << 6) | (((lx >> 3) & 1u) << 7);
            } else if (bpe == 8) {
                m = (lx & 1u) | ((ly & 3u) << 1) | (((lx >> 1) & 3u) << 3) | (((ly >> 2) & 1u) << 5) |
                    (((lx >> 3) & 1u) << 6) | (((ly >> 3) & 1u) << 7) | (((lx >> 4) & 1u) << 8);
            } else if (bpe == 4) {
                m = (lx & 3u) | ((ly & 3u) << 2) | (((lx >> 2) & 1u) << 4) | (((ly >> 2) & 1u) << 5) |
                    (((ly >> 3) & 1u) << 6) | (((lx >> 3) & 1u) << 7) | (((ly >> 4) & 1u) << 8) |
                    (((lx >> 4) & 1u) << 9);
            } else if (bpe == 2) {
                m = (lx & 7u) | ((ly & 7u) << 3) | (((lx >> 3) & 1u) << 6) | (((ly >> 3) & 1u) << 7) |
                    (((lx >> 4) & 1u) << 8) | (((ly >> 4) & 1u) << 9) | (((lx >> 5) & 1u) << 10);
            } else {
                m = (ly & 7u) | (((lx >> 1) & 1u) << 3) | ((lx & 1u) << 4) | (((lx >> 2) & 1u) << 5) |
                    (((ly >> 3) & 1u) << 6) | (((lx >> 3) & 1u) << 7) | (((lx >> 4) & 1u) << 8) |
                    (((ly >> 4) & 1u) << 9) | (((lx >> 5) & 1u) << 10) | (((ly >> 5) & 1u) << 11);
            }
            const size_t srcOff = (tIdx * elemsPerTile + m) * bpe;
            const size_t dstOff = (y * ew + x) * bpe;
            std::memcpy(out.data() + dstOff, raw + srcOff, bpe);
        }
    }
    return out;
}

bool parseBlipsZtdBuffer(const uint8_t* raw, size_t len,
                         std::unordered_map<uint32_t, IconImage>* outByHash,
                         std::string* outDiag) {
    if (!raw || len < 0x40 || !outByHash) {
        if (outDiag) *outDiag = "buffer too small";
        return false;
    }
    outByHash->clear();

    // Skip optional 16-byte RSC header ("RSC7"/"RSC8"/"RSC9").
    size_t startOff = 0;
    if (raw[0] == 'R' && raw[1] == 'S' && raw[2] == 'C' && len > 0x12) {
        startOff = 16;
    }

    std::vector<uint8_t> v, p;
    std::string zerr;
    if (isZlibHeader(raw + startOff, len - startOff)) {
        size_t pos = startOff;
        size_t consumed = 0;
        std::vector<uint8_t> chunk;
        if (!ttpf::inflateZlibStream(raw + pos, len - pos, &chunk, 16u * 1024u * 1024u, &consumed, &zerr)) {
            if (outDiag) *outDiag = "zlib v0 failed: " + zerr;
            return false;
        }
        v.insert(v.end(), chunk.begin(), chunk.end());
        pos += consumed;
        if (v.size() < 0x40) {
            if (outDiag) *outDiag = "virtual chunk < 0x40";
            return false;
        }
        size_t bmapOff = 0;
        if (!rscVirtOff(rdU64(v.data() + 8), &bmapOff)) {
            if (outDiag) *outDiag = "missing RSC9 BlockMap pointer";
            return false;
        }
        int vRead = 1;
        while (v.size() <= bmapOff + 16 && vRead < 32 && pos < len) {
            size_t zPos = 0;
            if (!findNextZlibNear(raw, len, pos, &zPos)) break;
            if (!ttpf::inflateZlibStream(raw + zPos, len - zPos, &chunk, 16u * 1024u * 1024u, &consumed, &zerr)) break;
            v.insert(v.end(), chunk.begin(), chunk.end());
            pos = zPos + consumed;
            ++vRead;
        }
        const int vCnt = (bmapOff + 10 <= v.size()) ? std::clamp(int(v[bmapOff + 8]), 1, 32) : vRead;
        const int pCnt = (bmapOff + 10 <= v.size()) ? std::clamp(int(v[bmapOff + 9]), 0, 64) : 1;
        for (int i = vRead; i < vCnt && pos < len; ++i) {
            size_t zPos = 0;
            if (!findNextZlibNear(raw, len, pos, &zPos)) break;
            if (!ttpf::inflateZlibStream(raw + zPos, len - zPos, &chunk, 16u * 1024u * 1024u, &consumed, &zerr)) break;
            v.insert(v.end(), chunk.begin(), chunk.end());
            pos = zPos + consumed;
        }
        for (int i = 0; i < pCnt && pos < len; ++i) {
            size_t zPos = 0;
            if (!findNextZlibNear(raw, len, pos, &zPos)) break;
            if (!ttpf::inflateZlibStream(raw + zPos, len - zPos, &chunk, 64u * 1024u * 1024u, &consumed, &zerr)) break;
            p.insert(p.end(), chunk.begin(), chunk.end());
            pos = zPos + consumed;
        }
    } else {
        if (outDiag) {
            char hdr[96];
            std::snprintf(hdr, sizeof hdr, "non-zlib header %02X %02X %02X %02X %02X %02X %02X %02X (len=%zu)",
                          raw[0], raw[1], raw[2], raw[3], raw[4], raw[5], raw[6], raw[7], len);
            *outDiag = hdr;
        }
        return false;
    }

    if (v.size() < 0x3A || p.empty()) {
        if (outDiag) {
            char b[96];
            std::snprintf(b, sizeof b, "empty v=%zu or p=%zu", v.size(), p.size());
            *outDiag = b;
        }
        return false;
    }

    size_t harr = 0, tarr = 0;
    if (!rscVirtOff(rdU64(v.data() + 0x20), &harr) || !rscVirtOff(rdU64(v.data() + 0x30), &tarr)) {
        if (outDiag) *outDiag = "invalid pgDictionary hashes/textures ptr";
        return false;
    }
    const uint16_t hcnt = rdU16(v.data() + 0x28);
    const uint16_t tcnt = rdU16(v.data() + 0x38);
    if (tcnt == 0 || tcnt > 4096 || hcnt != tcnt || harr + size_t(hcnt) * 4 > v.size() ||
        tarr + size_t(tcnt) * 8 > v.size()) {
        if (outDiag) {
            char b[96];
            std::snprintf(b, sizeof b, "bad dict counts h=%u t=%u v=%zu", hcnt, tcnt, v.size());
            *outDiag = b;
        }
        return false;
    }

    struct RawTex {
        uint32_t hash;
        size_t poff;
        uint32_t w, h, dxgi;
        uint8_t swiz, mips;
        std::string name;
    };
    std::vector<RawTex> list;
    list.reserve(tcnt);
    std::vector<size_t> poffs;
    poffs.reserve(tcnt);

    for (uint16_t ti = 0; ti < tcnt; ++ti) {
        size_t tp = 0;
        if (!rscVirtOff(rdU64(v.data() + tarr + size_t(ti) * 8), &tp) || tp + 0x48 > v.size()) continue;
        size_t poff = 0;
        if (!rscPhysOff(rdU64(v.data() + tp + 0x18), &poff) || poff >= p.size()) continue;
        const uint32_t w = rdU16(v.data() + tp + 0x38);
        const uint32_t h = rdU16(v.data() + tp + 0x3A);
        const uint32_t dxgi = v[tp + 0x3F];
        const uint8_t swiz = v[tp + 0x40];
        const uint8_t mips = v[tp + 0x42];
        bool isBc = false;
        size_t bpe = 0;
        if (w < 4 || w > 1024 || h < 4 || h > 1024 || !dxgiLayout(dxgi, &isBc, &bpe)) continue;

        std::string name;
        size_t no = 0;
        if (rscVirtOff(rdU64(v.data() + tp + 0x30), &no)) {
            if (no + 8 < v.size() && rdU64(v.data() + no) == 0) no += 8;
            size_t end = no;
            while (end < v.size() && end - no < 128 && v[end] >= 0x20 && v[end] < 0x7F) ++end;
            if (end > no && end < v.size() && v[end] == 0) {
                name.assign(reinterpret_cast<const char*>(v.data() + no), end - no);
            }
        }
        const uint32_t hash = rdU32(v.data() + harr + size_t(ti) * 4);
        list.push_back(RawTex{hash, poff, w, h, dxgi, swiz, mips, std::move(name)});
        poffs.push_back(poff);
    }

    std::sort(poffs.begin(), poffs.end());
    poffs.erase(std::unique(poffs.begin(), poffs.end()), poffs.end());
    std::unordered_map<size_t, size_t> nextPoff;
    for (size_t i = 0; i + 1 < poffs.size(); ++i) nextPoff[poffs[i]] = poffs[i + 1];

    int decoded = 0;
    for (auto& rt : list) {
        bool isBc = false;
        size_t bpe = 0;
        if (!dxgiLayout(rt.dxgi, &isBc, &bpe)) continue;
        const size_t allocEnd = nextPoff.count(rt.poff) ? nextPoff[rt.poff] : p.size();
        const size_t allocSz = (allocEnd > rt.poff) ? (allocEnd - rt.poff) : 0;
        const size_t mip0Sz = padded4kbBytes(rt.w, rt.h, isBc, bpe);
        const size_t mip0Off = (rt.mips > 1 && allocSz >= mip0Sz) ? (rt.poff + allocSz - mip0Sz) : rt.poff;
        if (mip0Off >= p.size()) continue;
        const size_t avail = std::min(p.size() - mip0Off, mip0Sz);

        std::vector<uint8_t> linear;
        if (rt.swiz == 0) {
            const size_t ew = std::max<size_t>(1, isBc ? ((rt.w + 3u) / 4u) : rt.w);
            const size_t eh = std::max<size_t>(1, isBc ? ((rt.h + 3u) / 4u) : rt.h);
            const size_t need = ew * eh * bpe;
            linear.assign(need, 0u);
            std::memcpy(linear.data(), p.data() + mip0Off, std::min(avail, need));
        } else {
            linear = deswizzle4kbD(p.data() + mip0Off, avail, rt.w, rt.h, isBc, bpe);
        }

        IconImage img;
        img.width = int(rt.w);
        img.height = int(rt.h);
        img.fromGameStore = true;
        img.internalName = std::move(rt.name);
        if (ttpf::decodeLinearDxgi(linear.data(), linear.size(), rt.w, rt.h, rt.dxgi, &img.bgra, nullptr)) {
            (*outByHash)[rt.hash] = std::move(img);
            ++decoded;
        }
    }

    if (outDiag) {
        char b[128];
        std::snprintf(b, sizeof b, "decoded %d/%u textures (v=%zu B, p=%zu B)", decoded, unsigned(tcnt), v.size(), p.size());
        *outDiag = b;
    }
    return decoded > 0;
}

IconImage renderFallbackIcon64(int iconId) {
    IconImage img;
    img.width = kFallbackSize;
    img.height = kFallbackSize;
    img.bgra.assign(size_t(kFallbackSize * kFallbackSize), 0u);
    img.fromGameStore = false;

    const float invHalf = 2.0f / float(kFallbackSize);
    for (int y = 0; y < kFallbackSize; ++y) {
        for (int x = 0; x < kFallbackSize; ++x) {
            int hits = 0;
            for (int sy = 0; sy < 4; ++sy) {
                for (int sx = 0; sx < 4; ++sx) {
                    const float nx = (float(x) + (float(sx) + 0.5f) * 0.25f) * invHalf - 1.0f;
                    const float ny = (float(y) + (float(sy) + 0.5f) * 0.25f) * invHalf - 1.0f;
                    if (evalIconSdf(iconId, nx, ny) <= 0.0f) ++hits;
                }
            }
            const uint32_t a = uint32_t((hits * 255 + 8) / 16);
            img.bgra[size_t(y * kFallbackSize + x)] = (a << 24) | 0x00FFFFFFu;
        }
    }
    return img;
}

void tintIconToBgra(const IconImage& src, uint32_t rgb, std::vector<uint32_t>* outPremulBgra) {
    if (!outPremulBgra || src.width <= 0 || src.height <= 0 ||
        src.bgra.size() < size_t(src.width) * size_t(src.height)) {
        return;
    }
    const int w = src.width;
    const int h = src.height;
    outPremulBgra->assign(size_t(w * h), 0u);

    // Detect if a real game blip texture is already multi-colored (e.g. colored gang/mission emblem)
    // vs a white/grayscale tintable mask.
    bool preserveColors = false;
    if (src.fromGameStore) {
        int coloredPx = 0;
        int visiblePx = 0;
        for (int i = 0; i < w * h; ++i) {
            const uint32_t px = src.bgra[size_t(i)];
            const uint32_t a = (px >> 24) & 0xFFu;
            if (a < 100u) continue;
            ++visiblePx;
            const int r = int((px >> 16) & 0xFFu);
            const int g = int((px >> 8) & 0xFFu);
            const int b = int(px & 0xFFu);
            const int mx = std::max({r, g, b});
            const int mn = std::min({r, g, b});
            if (mx - mn > 36) ++coloredPx;
        }
        if (visiblePx > 0 && coloredPx * 8 >= visiblePx) {
            preserveColors = true;
        }
    }

    const uint32_t tr = (rgb >> 16) & 0xFFu;
    const uint32_t tg = (rgb >> 8) & 0xFFu;
    const uint32_t tb = rgb & 0xFFu;
    const uint32_t lum = (tr * 299u + tg * 587u + tb * 114u) / 1000u;

    // Contrasting halo: dark border for normal/bright colors, bright silver border for very dark/black colors.
    const uint32_t orC = (!preserveColors && lum < 55u) ? 0xDCu : 0x0Au;
    const uint32_t ogC = (!preserveColors && lum < 55u) ? 0xE0u : 0x0Bu;
    const uint32_t obC = (!preserveColors && lum < 55u) ? 0xECu : 0x12u;
    const int rad = preserveColors ? 0 : std::max(1, std::min(2, w / 32));

    std::vector<uint8_t> halo;
    if (rad > 0) {
        halo.assign(size_t(w * h), 0);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                uint32_t maxA = 0;
                const int y0 = std::max(0, y - rad), y1 = std::min(h - 1, y + rad);
                const int x0 = std::max(0, x - rad), x1 = std::min(w - 1, x + rad);
                for (int yy = y0; yy <= y1; ++yy) {
                    for (int xx = x0; xx <= x1; ++xx) {
                        const uint32_t a = (src.bgra[size_t(yy * w + xx)] >> 24) & 0xFFu;
                        if (a > maxA) maxA = a;
                    }
                }
                halo[size_t(y * w + x)] = uint8_t(maxA);
            }
        }
    }

    for (int i = 0; i < w * h; ++i) {
        const uint32_t px = src.bgra[size_t(i)];
        const uint32_t fa = (px >> 24) & 0xFFu;
        const uint32_t sr = (px >> 16) & 0xFFu;
        const uint32_t sg = (px >> 8) & 0xFFu;
        const uint32_t sb = px & 0xFFu;
        const uint32_t ha = halo.empty() ? 0u : ((uint32_t(halo[size_t(i)]) * 220u) / 255u);
        if (fa == 0 && ha == 0) continue;

        const uint32_t fr = preserveColors ? sr : ((sr * tr + 127u) / 255u);
        const uint32_t fg = preserveColors ? sg : ((sg * tg + 127u) / 255u);
        const uint32_t fb = preserveColors ? sb : ((sb * tb + 127u) / 255u);

        const uint32_t invFa = 255u - fa;
        const uint32_t outA = fa + (ha * invFa + 127u) / 255u;
        const uint32_t pfr = (fr * fa + 127u) / 255u;
        const uint32_t pfg = (fg * fa + 127u) / 255u;
        const uint32_t pfb = (fb * fa + 127u) / 255u;
        const uint32_t phr = (orC * ha + 127u) / 255u;
        const uint32_t phg = (ogC * ha + 127u) / 255u;
        const uint32_t phb = (obC * ha + 127u) / 255u;

        const uint32_t pr = std::min(255u, pfr + (phr * invFa + 127u) / 255u);
        const uint32_t pg = std::min(255u, pfg + (phg * invFa + 127u) / 255u);
        const uint32_t pb = std::min(255u, pfb + (phb * invFa + 127u) / 255u);
        (*outPremulBgra)[size_t(i)] = (std::min(255u, outA) << 24) | (pr << 16) | (pg << 8) | pb;
    }
}

#ifdef _WIN32
namespace {

// Verified GTA VI 1.0.2.1 mounted RPF archive table & vtable offsets (from VISE game_ui.cpp).
constexpr uint32_t kArchiveTableGlobalRva = 0x098D4B30u;
constexpr uint32_t kArchiveGetCollectionRva = 0x04EFC9F0u;
constexpr uint32_t kArchiveVtableRva = 0x062FD480u;
constexpr uint32_t kArchiveOpenRva = 0x028CD2A0u;
constexpr uint32_t kArchiveReadRva = 0x00314330u;
constexpr uint32_t kArchiveCloseRva = 0x009DF730u;
constexpr uint32_t kArchiveSizeRva = 0x00049180u;
constexpr uint32_t kArchiveNameRva = 0x055B2740u;
constexpr uint32_t kArchiveFirstBlock = 1000u;
constexpr size_t kMaxZtdBytes = 32u * 1024u * 1024u;

bool safeReadMem(uintptr_t addr, void* dst, size_t len) {
    if (addr < 0x10000 || len == 0) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    if (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof mbi) == 0) return false;
    if (mbi.State != MEM_COMMIT) return false;
    const DWORD p = mbi.Protect & 0xFFu;
    if (p != PAGE_READONLY && p != PAGE_READWRITE && p != PAGE_WRITECOPY &&
        p != PAGE_EXECUTE_READ && p != PAGE_EXECUTE_READWRITE && p != PAGE_EXECUTE_WRITECOPY) {
        return false;
    }
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    const uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
    if (addr + len > end) return false;
    __try {
        std::memcpy(dst, reinterpret_cast<const void*>(addr), len);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool matchBytes(uintptr_t addr, const uint8_t* expect, size_t n) {
    uint8_t buf[16] = {};
    if (n > sizeof buf) return false;
    return safeReadMem(addr, buf, n) && std::memcmp(buf, expect, n) == 0;
}

bool verifyArchiveSymbols(uintptr_t base) {
    if (!base) return false;
    static const uint8_t kGetColSig[] = {0x48, 0x83, 0xEC, 0x28, 0xE8};
    static const uint8_t kOpenSig[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xC7, 0xC0, 0xFF, 0xFF, 0xFF, 0xFF, 0x45, 0x84, 0xC0};
    static const uint8_t kReadSig[] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x44, 0x89, 0xCE, 0x4C, 0x89, 0xC7};
    static const uint8_t kCloseSig[] = {0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD1, 0xE8};
    static const uint8_t kSizeSig[] = {0xE9, 0x0B, 0x00, 0x00, 0x00};
    static const uint8_t kNameSig[] = {0x48, 0x8B, 0x41, 0x08, 0x0F, 0xB6, 0x50, 0x47, 0x48, 0x8B, 0x48, 0x38};
    if (!matchBytes(base + kArchiveGetCollectionRva, kGetColSig, sizeof kGetColSig)) return false;
    if (!matchBytes(base + kArchiveOpenRva, kOpenSig, sizeof kOpenSig)) return false;
    if (!matchBytes(base + kArchiveReadRva, kReadSig, sizeof kReadSig)) return false;
    if (!matchBytes(base + kArchiveCloseRva, kCloseSig, sizeof kCloseSig)) return false;
    if (!matchBytes(base + kArchiveSizeRva, kSizeSig, sizeof kSizeSig)) return false;
    if (!matchBytes(base + kArchiveNameRva, kNameSig, sizeof kNameSig)) return false;
    uintptr_t vtOpen = 0, vtRead = 0, vtClose = 0, vtSize = 0, vtName = 0;
    if (!safeReadMem(base + kArchiveVtableRva + 0x20u, &vtOpen, sizeof vtOpen) || vtOpen != base + kArchiveOpenRva) return false;
    if (!safeReadMem(base + kArchiveVtableRva + 0x50u, &vtRead, sizeof vtRead) || vtRead != base + kArchiveReadRva) return false;
    if (!safeReadMem(base + kArchiveVtableRva + 0x88u, &vtClose, sizeof vtClose) || vtClose != base + kArchiveCloseRva) return false;
    if (!safeReadMem(base + kArchiveVtableRva + 0x98u, &vtSize, sizeof vtSize) || vtSize != base + kArchiveSizeRva) return false;
    if (!safeReadMem(base + kArchiveVtableRva + 0x1F0u, &vtName, sizeof vtName) || vtName != base + kArchiveNameRva) return false;
    return true;
}

bool archiveIsListed(const void* archive) {
    if (!archive) return false;
    uintptr_t desc = 0, openNow = 0;
    if (!safeReadMem(reinterpret_cast<uintptr_t>(archive) + 8u, &desc, sizeof desc) || !desc) return false;
    if (!safeReadMem(desc + 0x58u, &openNow, sizeof openNow)) return false;
    return openNow == reinterpret_cast<uintptr_t>(archive);
}

std::string lowerAsciiStr(const char* s) {
    std::string r = s ? s : "";
    for (char& c : r) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    }
    return r;
}

bool archiveFullName(const void* archive, const char* entry, char* out, size_t outSize) {
    if (!archive || !entry || !out || std::strchr(entry, ':')) return false;
    const uintptr_t arch = reinterpret_cast<uintptr_t>(archive);
    uintptr_t desc = 0;
    if (!safeReadMem(arch + 8u, &desc, sizeof desc) || !desc) return false;
    uint8_t flags47 = 0;
    if (!safeReadMem(desc + 0x47u, &flags47, 1) || (flags47 & 0x80u) != 0) return false;
    uintptr_t pathPtr = 0;
    uint16_t nameAt = 0;
    uint32_t folder = 0;
    if (!safeReadMem(desc + 0x38u, &pathPtr, sizeof pathPtr) || !pathPtr) return false;
    if (!safeReadMem(desc + 0x0Eu, &nameAt, sizeof nameAt) || nameAt == 0 || nameAt > 512) return false;
    if (!safeReadMem(arch + 0x78u, &folder, sizeof folder)) return false;
    if (folder != 0 && folder != nameAt) return false;
    std::vector<char> pfx(nameAt);
    if (!safeReadMem(pathPtr, pfx.data(), nameAt) || pfx[nameAt - 1] != '/') return false;
    const size_t entryLen = std::strlen(entry);
    if (size_t(nameAt) + entryLen + 1 > outSize) return false;
    std::memcpy(out, pfx.data(), nameAt);
    std::memcpy(out + nameAt, entry, entryLen + 1);
    return true;
}

bool sehGetArchive(uintptr_t base, uint32_t index, void** outArch, bool* outMore) {
    *outArch = nullptr;
    *outMore = false;
    __try {
        void* table = *reinterpret_cast<void* const*>(base + kArchiveTableGlobalRva);
        if (!table) return true;
        const auto* bytes = static_cast<const uint8_t*>(table);
        uint32_t firstCnt = 0, laterUsed = 0, laterRoom = 0;
        std::memcpy(&firstCnt, bytes + 0x0C, 4);
        std::memcpy(&laterUsed, bytes + 0x18, 4);
        std::memcpy(&laterRoom, bytes + 0x1C, 4);
        const uint32_t laterCnt = std::min<uint32_t>(std::min(laterUsed, laterRoom), 0xFFFFu - kArchiveFirstBlock);
        firstCnt = std::min<uint32_t>(firstCnt, kArchiveFirstBlock);
        uint32_t id = 0, slot = 0;
        void* const* slots = nullptr;
        if (index < firstCnt) {
            id = index;
            slot = index;
            slots = *reinterpret_cast<void* const* const*>(bytes + 0x10);
        } else if (index - firstCnt < laterCnt) {
            slot = index - firstCnt;
            id = kArchiveFirstBlock + slot;
            slots = *reinterpret_cast<void* const* const*>(bytes + 0x20);
        } else {
            return true;
        }
        *outMore = true;
        if (!slots || !slots[slot]) return true;
        using GetColFn = void* (*)(void*, uint32_t);
        auto getCol = reinterpret_cast<GetColFn>(base + kArchiveGetCollectionRva);
        void* arch = getCol(table, id << 16);
        if (arch && *reinterpret_cast<uintptr_t*>(arch) == base + kArchiveVtableRva) {
            *outArch = arch;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool sehArchiveName(void* arch, uintptr_t base, std::string* out) {
    out->clear();
    __try {
        using NameFn = const char* (*)(void*);
        auto fn = reinterpret_cast<NameFn>(base + kArchiveNameRva);
        const char* s = fn(arch);
        if (s && s[0]) out->assign(s, strnlen(s, 255));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool sehReadArchiveFile(void* arch, uintptr_t base, const char* path, std::vector<uint8_t>* out) {
    out->clear();
    __try {
        using OpenFn = int64_t (*)(void*, const char*, bool);
        using SizeFn = int32_t (*)(void*, int64_t);
        using ReadFn = int32_t (*)(void*, int64_t, void*, int32_t);
        using CloseFn = int32_t (*)(void*, int64_t);
        auto openFn = reinterpret_cast<OpenFn>(base + kArchiveOpenRva);
        auto sizeFn = reinterpret_cast<SizeFn>(base + kArchiveSizeRva);
        auto readFn = reinterpret_cast<ReadFn>(base + kArchiveReadRva);
        auto closeFn = reinterpret_cast<CloseFn>(base + kArchiveCloseRva);

        const int64_t h = openFn(arch, path, true);
        if (h < 0) return false;
        const int32_t sz = sizeFn(arch, h);
        bool ok = false;
        if (sz > 0 && size_t(sz) <= kMaxZtdBytes) {
            out->resize(size_t(sz));
            size_t total = 0;
            while (total < size_t(sz)) {
                const int32_t want = int32_t(std::min<size_t>(262144u, size_t(sz) - total));
                const int32_t got = readFn(arch, h, out->data() + total, want);
                if (got <= 0) break;
                total += size_t(got);
            }
            if (total > 0) {
                out->resize(total);
                ok = true;
            } else {
                out->clear();
            }
        }
        closeFn(arch, h);
        return ok;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        out->clear();
        return false;
    }
}

bool readBlipsZtdFromGameArchives(uintptr_t base, std::vector<uint8_t>* outBytes,
                                  std::string* outFoundAt, void (*logFn)(const std::string&),
                                  const std::atomic<bool>& stopFlag) {
    if (!verifyArchiveSymbols(base)) {
        if (logFn) logFn("BlipPreview: archive symbol check failed; skipping RPF blips.ztd load");
        return false;
    }

    // Pass 1 (read-only metadata only, ZERO archive_open calls): collect ONLY listed UI/map/blip/data archives!
    struct CandidateArch {
        void* arch = nullptr;
        std::string name;
        int priority = 0;  // higher = try first
    };
    std::vector<CandidateArch> uiArchives;
    int scannedArchives = 0;

    for (uint32_t idx = 0; idx < 2048 && !stopFlag.load(std::memory_order_acquire); ++idx) {
        void* arch = nullptr;
        bool more = false;
        if (!sehGetArchive(base, idx, &arch, &more)) break;
        if (!more) break;
        if (!arch || !archiveIsListed(arch)) continue;
        ++scannedArchives;

        std::string aName;
        if (!sehArchiveName(arch, base, &aName) || aName.empty()) continue;
        const std::string low = lowerAsciiStr(aName.c_str());

        int prio = 0;
        if (low == "textures.rpf" || low.find("/textures.rpf") != std::string::npos ||
            low.find("\\textures.rpf") != std::string::npos) prio = 5;
        else if (low.find("blip") != std::string::npos || low.find("minimap") != std::string::npos) prio = 4;
        else if (low.find("ui_content") != std::string::npos || low.find("ui_map") != std::string::npos ||
                 low.find("pausemap") != std::string::npos || low.find("map") != std::string::npos) prio = 3;
        else if (low.find("ui") != std::string::npos || low.find("hud") != std::string::npos ||
                 low.find("scaleform") != std::string::npos) prio = 2;
        else if (low == "data.rpf" || low.find("/data.rpf") != std::string::npos ||
                 low.find("\\data.rpf") != std::string::npos) prio = 1;

        if (prio > 0) {
            uiArchives.push_back(CandidateArch{arch, std::move(aName), prio});
        }
    }

    std::sort(uiArchives.begin(), uiArchives.end(), [](const CandidateArch& a, const CandidateArch& b) {
        return a.priority > b.priority;
    });

    if (logFn) {
        std::string msg = "BlipPreview: scanned " + std::to_string(scannedArchives) +
                          " listed archives, trying " + std::to_string(uiArchives.size()) + " UI/map candidates:";
        for (size_t i = 0; i < std::min<size_t>(uiArchives.size(), 16u); ++i) {
            msg += " " + uiArchives[i].name;
        }
        logFn(msg);
    }

    static const char* const kEntryCandidates[] = {
        "blips.ztd",
        "ui/blips.ztd",
        "map/blips.ztd",
        "data/ui/blips.ztd",
        "data/ui/loose/map/blips.ztd",
    };

    // Pass 2: ONLY query the small UI/map archive set (never audio/levels/models/dstorage bulk archives).
    for (const auto& ca : uiArchives) {
        if (stopFlag.load(std::memory_order_acquire)) return false;
        if (!archiveIsListed(ca.arch)) continue;

        for (const char* cand : kEntryCandidates) {
            if (stopFlag.load(std::memory_order_acquire)) return false;
            char full[512] = {};
            if (archiveFullName(ca.arch, cand, full, sizeof full)) {
                if (sehReadArchiveFile(ca.arch, base, full, outBytes)) {
                    if (outFoundAt) *outFoundAt = ca.name + " :: " + full;
                    return true;
                }
            }
            if (sehReadArchiveFile(ca.arch, base, cand, outBytes)) {
                if (outFoundAt) *outFoundAt = ca.name + " :: " + cand;
                return true;
            }
        }
    }

    if (logFn) {
        logFn("BlipPreview: blips.ztd not found in the " + std::to_string(uiArchives.size()) + " UI/map candidates");
    }
    return false;
}

std::wstring utf8ToWideLocal(const std::string& s) {
    if (s.empty()) return {};
    const int need = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    if (need <= 0) return {};
    std::wstring out(size_t(need), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), need);
    return out;
}

std::string wideToUtf8Local(const std::wstring& w) {
    if (w.empty()) return {};
    const int need = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    if (need <= 0) return {};
    std::string out(size_t(need), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), need, nullptr, nullptr);
    return out;
}

bool fileExistsRegularW(const std::wstring& path) {
    if (path.empty()) return false;
    const DWORD attr = GetFileAttributesW(path.c_str());
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

std::wstring parentDirW(std::wstring p) {
    while (!p.empty() && (p.back() == L'\\' || p.back() == L'/')) p.pop_back();
    const size_t sep = p.find_last_of(L"\\/");
    if (sep == std::wstring::npos) return {};
    return p.substr(0, sep);
}

bool tryDirForTexturesRpf(const std::wstring& dir, const char* tag, std::wstring* outPath, std::string* outHow) {
    if (dir.empty()) return false;
    std::wstring cand = dir;
    if (cand.back() != L'\\' && cand.back() != L'/') cand.push_back(L'\\');
    cand += L"textures.rpf";
    if (fileExistsRegularW(cand)) {
        *outPath = std::move(cand);
        if (outHow) *outHow = tag;
        return true;
    }
    return false;
}

bool readUtf8FileSmallW(const std::wstring& path, std::string* out, size_t maxBytes = 256u * 1024u) {
    out->clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{};
    bool ok = false;
    if (GetFileSizeEx(h, &sz) && sz.QuadPart > 0 && size_t(sz.QuadPart) <= maxBytes) {
        out->resize(size_t(sz.QuadPart));
        DWORD got = 0;
        ok = ReadFile(h, out->data(), DWORD(out->size()), &got, nullptr) != 0 && got > 0;
        if (ok) out->resize(got);
        else out->clear();
    }
    CloseHandle(h);
    return ok;
}

bool findTexturesRpfPath(uintptr_t gameBase, std::wstring* outPath, std::string* outHow) {
    outPath->clear();

    // 1. Current working directory.
    {
        wchar_t cwd[MAX_PATH * 4] = {};
        const DWORD n = GetCurrentDirectoryW(DWORD(sizeof(cwd) / sizeof(cwd[0])), cwd);
        if (n > 0 && tryDirForTexturesRpf(std::wstring(cwd, n), "cwd", outPath, outHow)) return true;
    }

    // 2. Command line tokens (handles Vodka/Larp CLI & positional game dir arguments).
    if (const wchar_t* cmd = GetCommandLineW()) {
        std::wstring s(cmd);
        size_t i = 0;
        while (i < s.size()) {
            while (i < s.size() && (s[i] == L' ' || s[i] == L'\t')) ++i;
            if (i >= s.size()) break;
            std::wstring tok;
            if (s[i] == L'"') {
                ++i;
                const size_t start = i;
                while (i < s.size() && s[i] != L'"') ++i;
                tok = s.substr(start, i - start);
                if (i < s.size() && s[i] == L'"') ++i;
            } else {
                const size_t start = i;
                while (i < s.size() && s[i] != L' ' && s[i] != L'\t') ++i;
                tok = s.substr(start, i - start);
            }
            const size_t eq = tok.find(L'=');
            if (eq != std::wstring::npos && eq + 1 < tok.size() && tok[0] == L'-') {
                tok = tok.substr(eq + 1);
            }
            if (tok.size() >= 3 && tok[1] == L':') {
                if (tryDirForTexturesRpf(tok, "cmdline", outPath, outHow)) return true;
                if (tryDirForTexturesRpf(parentDirW(tok), "cmdline-parent", outPath, outHow)) return true;
            }
        }
    }

    // 3. Process exe directory & game image module directory.
    {
        wchar_t modPath[MAX_PATH * 4] = {};
        if (GetModuleFileNameW(nullptr, modPath, DWORD(sizeof(modPath) / sizeof(modPath[0]))) > 0) {
            const std::wstring d = parentDirW(modPath);
            if (tryDirForTexturesRpf(d, "exe-dir", outPath, outHow)) return true;
            if (tryDirForTexturesRpf(parentDirW(d), "exe-parent", outPath, outHow)) return true;
        }
        HMODULE hGame = nullptr;
        if (gameBase &&
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                   GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               reinterpret_cast<LPCWSTR>(gameBase), &hGame) &&
            hGame &&
            GetModuleFileNameW(hGame, modPath, DWORD(sizeof(modPath) / sizeof(modPath[0]))) > 0) {
            const std::wstring d = parentDirW(modPath);
            if (tryDirForTexturesRpf(d, "game-mod-dir", outPath, outHow)) return true;
        }
    }

    // 4. Vodka launcher config (%APPDATA%\app.skuza.vodka\launcher-config.json -> paths.gameDir).
    {
        wchar_t appData[MAX_PATH * 4] = {};
        const DWORD n = GetEnvironmentVariableW(L"APPDATA", appData, DWORD(sizeof(appData) / sizeof(appData[0])));
        if (n > 0) {
            std::wstring cfgPath(appData, n);
            if (cfgPath.back() != L'\\' && cfgPath.back() != L'/') cfgPath.push_back(L'\\');
            cfgPath += L"app.skuza.vodka\\launcher-config.json";
            std::string jsonText;
            JsonValue root;
            if (readUtf8FileSmallW(cfgPath, &jsonText) && JsonValue::parse(jsonText, &root)) {
                if (const JsonValue* paths = root.find("paths")) {
                    if (const JsonValue* gd = paths->find("gameDir"); gd && gd->isString()) {
                        const std::wstring wdir = utf8ToWideLocal(gd->asString());
                        if (tryDirForTexturesRpf(wdir, "vodka-config", outPath, outHow)) return true;
                    }
                }
            }
        }
    }
    return false;
}

bool probeBlipsZtdPrefix(const uint8_t* data, size_t len, uint16_t* outTexCount) {
    if (!data || len < 32 || !isZlibHeader(data, len)) return false;
    std::vector<uint8_t> head;
    if (!ttpf::inflateZlibStream(data, std::min<size_t>(len, 4096u), &head, 128u, nullptr, nullptr)) {
        return false;
    }
    if (head.size() < 0x40) return false;
    if (rdU64(head.data()) != 0) return false;
    size_t bmap = 0, harr = 0, tarr = 0;
    if (!rscVirtOff(rdU64(head.data() + 8), &bmap)) return false;
    if (!rscVirtOff(rdU64(head.data() + 0x20), &harr)) return false;
    if (!rscVirtOff(rdU64(head.data() + 0x30), &tarr)) return false;
    const uint16_t hcnt = rdU16(head.data() + 0x28);
    const uint16_t tcnt = rdU16(head.data() + 0x38);
    if (hcnt != tcnt || tcnt < 500 || tcnt > 4096) return false;
    if (outTexCount) *outTexCount = tcnt;
    return true;
}

bool readFileExactAt(HANDLE h, uint64_t off, void* dst, size_t want, size_t* outGot) {
    if (outGot) *outGot = 0;
    LARGE_INTEGER li{};
    li.QuadPart = LONGLONG(off);
    if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) return false;
    size_t total = 0;
    auto* p = static_cast<uint8_t*>(dst);
    while (total < want) {
        const DWORD chunk = DWORD(std::min<size_t>(1024u * 1024u, want - total));
        DWORD got = 0;
        if (!ReadFile(h, p + total, chunk, &got, nullptr) || got == 0) break;
        total += got;
    }
    if (outGot) *outGot = total;
    return total > 0;
}

bool readBlipsZtdFromDiskRpf(const std::wstring& rpfPath, std::vector<uint8_t>* outBytes,
                             std::string* outFoundAt, const std::atomic<bool>& stopFlag) {
    outBytes->clear();
    HANDLE h = CreateFileW(rpfPath.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER liSize{};
    if (!GetFileSizeEx(h, &liSize) || liSize.QuadPart <= 0x1000) {
        CloseHandle(h);
        return false;
    }
    const uint64_t fileSize = uint64_t(liSize.QuadPart);
    uint64_t foundOff = 0;
    uint16_t foundCount = 0;

    // Fast path: GTA VI 1.0.2.1 verified offset of blips.ztd inside textures.rpf (0x9049010).
    constexpr uint64_t kKnownBlipsZtdOff = 0x9049010ull;
    if (kKnownBlipsZtdOff + 4096ull < fileSize) {
        uint8_t probe[4096];
        size_t got = 0;
        if (readFileExactAt(h, kKnownBlipsZtdOff, probe, sizeof probe, &got) &&
            probeBlipsZtdPrefix(probe, got, &foundCount)) {
            foundOff = kKnownBlipsZtdOff;
        }
    }

    // Universal fallback: stream textures.rpf in 4 MB chunks checking every 0x800 page + 0x10.
    if (foundOff == 0) {
        constexpr size_t kChunk = 4u * 1024u * 1024u;
        std::vector<uint8_t> buf(kChunk + 4096u);
        for (uint64_t baseOff = 0; baseOff < fileSize && !stopFlag.load(std::memory_order_acquire);
             baseOff += kChunk) {
            const size_t want = size_t(std::min<uint64_t>(buf.size(), fileSize - baseOff));
            size_t got = 0;
            if (!readFileExactAt(h, baseOff, buf.data(), want, &got) || got < 0x40) break;
            const size_t scanLimit = std::min(got, kChunk);
            for (size_t page = 0; page + 0x40 <= scanLimit; page += 0x800u) {
                const size_t off = page + 0x10u;
                if (off + 32u > got) break;
                if (probeBlipsZtdPrefix(buf.data() + off, got - off, &foundCount)) {
                    foundOff = baseOff + off;
                    break;
                }
            }
            if (foundOff != 0) break;
        }
    }

    bool ok = false;
    if (foundOff != 0 && !stopFlag.load(std::memory_order_acquire)) {
        // blips.ztd compressed payload is ~1.1 MB; read up to 4 MB to cover all v+p zlib streams.
        const size_t readLen = size_t(std::min<uint64_t>(4u * 1024u * 1024u, fileSize - foundOff));
        outBytes->resize(readLen);
        size_t got = 0;
        if (readFileExactAt(h, foundOff, outBytes->data(), readLen, &got) && got >= 4096u) {
            outBytes->resize(got);
            ok = true;
            if (outFoundAt) {
                char loc[96];
                std::snprintf(loc, sizeof loc, "textures.rpf@0x%llX (%u tex)",
                              static_cast<unsigned long long>(foundOff), unsigned(foundCount));
                *outFoundAt = loc;
            }
        } else {
            outBytes->clear();
        }
    }
    CloseHandle(h);
    return ok;
}

std::mutex g_ztdMutex;
std::unordered_map<uint32_t, IconImage> g_ztdByHash;
std::unordered_map<int, IconImage> g_fallbackCache;
std::atomic<bool> g_workerStarted{false};
std::atomic<bool> g_workerStop{false};
std::atomic<bool> g_storeReady{false};
std::atomic<uint32_t> g_generation{0};
std::string g_statusText = "idle";
std::thread g_workerThread;

}  // namespace

void BlipPreviewProvider::init(uintptr_t gameBase, void (*logFn)(const std::string&)) {
    shutdown();
    m_gameBase = gameBase;
    m_logFn = logFn;
    g_workerStop.store(false, std::memory_order_release);
    g_workerStarted.store(false, std::memory_order_release);
    g_storeReady.store(false, std::memory_order_release);
    g_generation.store(0, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(g_ztdMutex);
        g_ztdByHash.clear();
        g_fallbackCache.clear();
        g_statusText = "loading (background)";
    }
    startBackgroundLoad();
}

void BlipPreviewProvider::shutdown() {
    g_workerStop.store(true, std::memory_order_release);
    if (g_workerThread.joinable()) {
        // Detach rather than blocking DllMain/shutdown if a game archive call is in flight.
        g_workerThread.detach();
    }
    g_storeReady.store(false, std::memory_order_release);
    std::lock_guard<std::mutex> lock(g_ztdMutex);
    g_ztdByHash.clear();
    g_fallbackCache.clear();
}

void BlipPreviewProvider::startBackgroundLoad() {
    if (g_workerStarted.exchange(true, std::memory_order_acq_rel)) return;
    const uintptr_t base = m_gameBase;
    auto logFn = m_logFn;
    if (!base) return;
    try {
        g_workerThread = std::thread([base, logFn]() {
            std::vector<uint8_t> raw;
            std::string foundAt;
            std::string parseDiag;
            bool loaded = false;

            // Primary path: direct read-only disk read of textures.rpf (zero game locks, < 150 ms).
            std::wstring rpfPath;
            std::string how;
            if (findTexturesRpfPath(base, &rpfPath, &how)) {
                if (readBlipsZtdFromDiskRpf(rpfPath, &raw, &foundAt, g_workerStop)) {
                    foundAt += " via " + how;
                    loaded = true;
                } else if (logFn && !g_workerStop.load(std::memory_order_acquire)) {
                    logFn("BlipPreview: found " + wideToUtf8Local(rpfPath) + " (" + how + ") but blips.ztd scan failed");
                }
            } else if (logFn && !g_workerStop.load(std::memory_order_acquire)) {
                logFn("BlipPreview: textures.rpf not found on disk; trying mounted archive table fallback");
            }

            // Secondary fallback: mounted RPF archive table.
            if (!loaded && !g_workerStop.load(std::memory_order_acquire)) {
                loaded = readBlipsZtdFromGameArchives(base, &raw, &foundAt, logFn, g_workerStop);
            }

            if (loaded) {
                if (g_workerStop.load(std::memory_order_acquire)) return;
                std::unordered_map<uint32_t, IconImage> parsed;
                const bool ok = parseBlipsZtdBuffer(raw.data(), raw.size(), &parsed, &parseDiag);
                int matched = 0;
                std::string name79;
                if (ok) {
                    for (int i = 1; i < iconCatalogCount(); ++i) {
                        const IconCatalogEntry& e = iconCatalogEntry(i);
                        if (e.hash != 0 && parsed.count(e.hash) != 0) ++matched;
                    }
                    auto it79 = parsed.find(0xD313BF42u);
                    if (it79 != parsed.end()) name79 = it79->second.internalName;
                }
                char buf[384];
                std::snprintf(buf, sizeof buf, "blips.ztd %s (%zu B, %s, matched=%d/%d) [%s]",
                              ok ? "ok" : "parse-fail", raw.size(), parseDiag.c_str(), matched,
                              iconCatalogCount() - 1, foundAt.c_str());
                {
                    std::lock_guard<std::mutex> lock(g_ztdMutex);
                    if (ok && !g_workerStop.load(std::memory_order_acquire)) {
                        g_ztdByHash = std::move(parsed);
                        g_storeReady.store(true, std::memory_order_release);
                        g_generation.fetch_add(1, std::memory_order_acq_rel);
                    }
                    g_statusText = buf;
                }
                if (logFn && !g_workerStop.load(std::memory_order_acquire)) {
                    logFn(std::string("BlipPreview: ") + buf);
                    if (!name79.empty()) {
                        logFn("BlipPreview: #79 (0xD313BF42) real name = \"" + name79 + "\"");
                    }
                }
            } else {
                std::lock_guard<std::mutex> lock(g_ztdMutex);
                g_statusText = "blips.ztd unavailable (using 64x64 SDF fallback)";
            }
        });
    } catch (...) {
        g_workerStarted.store(false, std::memory_order_release);
    }
}

uint32_t BlipPreviewProvider::generation() const {
    return g_generation.load(std::memory_order_acquire);
}

IconImage BlipPreviewProvider::getIcon(int iconId) {
    startBackgroundLoad();
    if (g_storeReady.load(std::memory_order_acquire)) {
        if (const IconCatalogEntry* e = findIconById(iconId)) {
            if (e->hash != 0) {
                std::lock_guard<std::mutex> lock(g_ztdMutex);
                auto zit = g_ztdByHash.find(e->hash);
                if (zit != g_ztdByHash.end()) return zit->second;
            }
        }
    }

    std::lock_guard<std::mutex> lock(g_ztdMutex);
    auto it = g_fallbackCache.find(iconId);
    if (it != g_fallbackCache.end()) return it->second;
    IconImage img = renderFallbackIcon64(iconId);
    if (g_fallbackCache.size() > 128) g_fallbackCache.clear();
    g_fallbackCache[iconId] = img;
    return img;
}

std::string BlipPreviewProvider::statusSummary() const {
    std::lock_guard<std::mutex> lock(g_ztdMutex);
    return g_statusText;
}
#endif

}  // namespace lqol
