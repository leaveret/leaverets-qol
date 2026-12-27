#pragma once
#include "icons.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace lqol {

struct IconImage {
    int width = 0;
    int height = 0;
    // Straight-alpha BGRA (0xAARRGGBB as uint32_t).
    std::vector<uint32_t> bgra;
    bool fromGameStore = false;
    std::string internalName;
};

// Verified AMD RDNA2 / Xbox Scarlett SW_4KB_D deswizzle (all 5 bit depths: 8..128bpp).
std::vector<uint8_t> deswizzle4kbD(const uint8_t* raw, size_t rawLen, uint32_t w, uint32_t h,
                                    bool isBc, size_t bpe);

// Parses a GTA VI RSC9 / pgDictionary<grcTexture> .ztd buffer (compressed zlib chunks, optional
// 16-byte RSC header, or raw virtual+physical) into hash -> IconImage.
bool parseBlipsZtdBuffer(const uint8_t* raw, size_t len,
                         std::unordered_map<uint32_t, IconImage>* outByHash,
                         std::string* outDiag = nullptr);

// Renders a crisp 64x64 anti-aliased white-on-transparent silhouette for any catalog icon ID.
IconImage renderFallbackIcon64(int iconId);

// Tints a straight-alpha white/grayscale icon image to exact rgb (0xRRGGBB) with an automatic
// contrasting dark/light outline, outputting premultiplied 0xAARRGGBB for ViceHook::createTextureFromPixels.
// Multi-colored emblems keep their original RGB colors.
void tintIconToBgra(const IconImage& src, uint32_t rgb, std::vector<uint32_t>* outPremulBgra);

#ifdef _WIN32
class BlipPreviewProvider {
public:
    void init(uintptr_t gameBase, void (*logFn)(const std::string&));
    void shutdown();

    // Non-blocking: starts the background archive loader once (never blocks the script/main thread).
    void startBackgroundLoad();

    // Increments when real game icons finish loading so the overlay refreshes its preview live.
    uint32_t generation() const;

    // Returns a ready icon image for iconId (real game texture from blips.ztd once loaded,
    // otherwise the crisp 64x64 anti-aliased silhouette). Never blocks!
    IconImage getIcon(int iconId);

    // Human-readable one-line status for logs.
    std::string statusSummary() const;

private:
    uintptr_t m_gameBase = 0;
    void (*m_logFn)(const std::string&) = nullptr;
};
#endif

}  // namespace lqol
