#include "SoundLibrary/SoundLibraryArtwork.h"
#include "FanfareThumbsBinaryData.h"

#include <map>

namespace Fanfare {
namespace SoundLibraryArtwork {

namespace {

//==============================================================================
// Artwork table: one SVG per icon file in Source/SoundLibrary/Artwork/, pulled
// in via the generated SoundLibraryArtworkTable.inc (tools/generate_soundlibrary_
// artwork.py). All sources are 120x80 with the theme tokens #FF7700 / #FFAA33
// and stay inside the JUCE parser's subset: no <style>, no filters, no <text>,
// presentation attributes only.
struct SvgEntry {
    const char* id;
    const char* svg;
};

#include "SoundLibrary/SoundLibraryArtworkTable.inc"   // generated from Artwork/*.svg


constexpr float kSourceWidth = 120.0f;
constexpr float kSourceHeight = 80.0f;
constexpr int kMaxRasters = 128;

juce::String normaliseId(const juce::String& id) {
    if (id.isEmpty())
        return "piano_keys";
    if (id.startsWith("icon_"))
        return id.substring(5);
    return id;
}

const char* findSvgSource(const juce::String& id) {
    const auto key = normaliseId(id);
    for (const auto& e : kSvgTable)
        if (key == e.id)
            return e.svg;
    return nullptr;
}

// Parsed drawables, keyed by artwork id. Never evicted; the set is tiny.
std::map<juce::String, std::unique_ptr<juce::Drawable>>& drawableCache() {
    static std::map<juce::String, std::unique_ptr<juce::Drawable>> cache;
    return cache;
}

struct RasterEntry {
    juce::Image image;
    juce::uint32 lastUsed = 0;
};

// Rasterized, tinted artwork keyed by id + tint + pixel size.
std::map<juce::String, RasterEntry>& rasterCache() {
    static std::map<juce::String, RasterEntry> cache;
    return cache;
}

juce::uint32& useCounter() {
    static juce::uint32 counter = 0;
    return counter;
}

juce::String rasterKey(const juce::String& id, juce::Colour tint, int w, int h) {
    return id + "|" + tint.toDisplayString(false) + "|" + juce::String(w) + "x" + juce::String(h);
}

void evictIfNeeded() {
    auto& cache = rasterCache();
    if ((int)cache.size() <= kMaxRasters)
        return;

    // Drop the least recently used half.
    std::vector<std::pair<juce::uint32, juce::String>> order;
    order.reserve(cache.size());
    for (const auto& kv : cache)
        order.emplace_back(kv.second.lastUsed, kv.first);
    std::sort(order.begin(), order.end());
    for (size_t i = 0; i < order.size() / 2; ++i)
        cache.erase(order[i].second);
}

juce::Drawable* getDrawable(const juce::String& rawId) {
    const auto id = normaliseId(rawId);
    auto& cache = drawableCache();
    auto it = cache.find(id);
    if (it != cache.end())
        return it->second.get();

    const char* svg = findSvgSource(id);
    if (svg == nullptr)
        return nullptr;

    std::unique_ptr<juce::Drawable> drawable;
    if (auto xml = juce::XmlDocument::parse(juce::String::fromUTF8(svg)))
        drawable = juce::Drawable::createFromSVG(*xml);

    auto* raw = drawable.get();
    cache[id] = std::move(drawable);
    return raw;
}

// Tinted, scaled bitmap. Returns an invalid image when the id is unknown.
juce::Image getRaster(const juce::String& rawId, juce::Colour tint, int width, int height) {
    if (width <= 0 || height <= 0)
        return {};

    const auto id = normaliseId(rawId);
    const auto key = rasterKey(id, tint, width, height);
    auto& cache = rasterCache();

    auto it = cache.find(key);
    if (it != cache.end()) {
        it->second.lastUsed = ++useCounter();
        return it->second.image;
    }

    auto* source = getDrawable(id);
    if (source == nullptr)
        return {};

    std::unique_ptr<juce::Drawable> copy = source->createCopy();
    if (copy == nullptr)
        return {};

    copy->replaceColour(primaryToken(), tint);
    copy->replaceColour(secondaryToken(), tint.brighter(0.55f));

    juce::Image image(juce::Image::ARGB, width, height, true);
    {
        juce::Graphics g(image);
        g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        copy->drawWithin(g, juce::Rectangle<float>(0.0f, 0.0f, (float)width, (float)height),
                         juce::RectanglePlacement::centred, 1.0f);
    }

    evictIfNeeded();
    RasterEntry entry;
    entry.image = image;
    entry.lastUsed = ++useCounter();
    cache[key] = std::move(entry);
    return image;
}

} // namespace

//==============================================================================
void paint(juce::Graphics& g, const juce::String& artworkId,
           juce::Rectangle<float> bounds, juce::Colour accent) {
    if (bounds.isEmpty())
        return;

    // Rasterize at device resolution so HiDPI screens stay crisp.
    const float scale = juce::jmax(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int pixelW = juce::jmax(1, juce::roundToInt(bounds.getWidth() * scale));
    const int pixelH = juce::jmax(1, juce::roundToInt(bounds.getHeight() * scale));

    auto image = getRaster(artworkId, accent, pixelW, pixelH);
    if (!image.isValid())
        return;

    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);

    // Aspect-fit the 3:2 source into the card's artwork well.
    const float sourceAspect = kSourceWidth / kSourceHeight;
    float width = bounds.getWidth();
    float height = bounds.getHeight();
    if (width / height > sourceAspect)
        width = height * sourceAspect;
    else
        height = width / sourceAspect;
    g.drawImage(image, juce::Rectangle<float>(width, height).withCentre(bounds.getCentre()));
}

bool paintPackThumbnail(juce::Graphics& g, const juce::String& instrumentId,
                        juce::Rectangle<float> bounds, float cornerRadius) {
    if (bounds.isEmpty())
        return false;

    const void* data = nullptr;
    int size = 0;
    int slot = -1;

    if (instrumentId == "bank-dsoundfont-v4") {
        data = FanfareThumbsData::pack_dsoundfont_v4_jpg;
        size = FanfareThumbsData::pack_dsoundfont_v4_jpgSize;
        slot = 0;
    } else if (instrumentId == "bank-yamaha-tyros-4") {
        data = FanfareThumbsData::pack_yamaha_tyros_4_jpg;
        size = FanfareThumbsData::pack_yamaha_tyros_4_jpgSize;
        slot = 1;
    } else if (instrumentId == "sfcd-ii-synth02s") {
        data = FanfareThumbsData::pack_sfcd_synth2_jpg;
        size = FanfareThumbsData::pack_sfcd_synth2_jpgSize;
        slot = 2;
    } else if (instrumentId == "bank-essential-keys-v96") {
        data = FanfareThumbsData::pack_essential_keys_v96_jpg;
        size = FanfareThumbsData::pack_essential_keys_v96_jpgSize;
        slot = 3;
    } else if (instrumentId == "bank-fazioli-f308-v26" || instrumentId == "bank-2grands-plus-v40" ||
               instrumentId == "bank-fanfare-core-v1") {
        data = FanfareThumbsData::pack_fazioli_f308_jpg;
        size = FanfareThumbsData::pack_fazioli_f308_jpgSize;
        slot = 4;
    } else if (instrumentId == "bank-nice-instruments-v13" ||
               instrumentId == "bank-fanfare-orchestra-guitars-v1") {
        data = FanfareThumbsData::pack_nice_instruments_horns_jpg;
        size = FanfareThumbsData::pack_nice_instruments_horns_jpgSize;
        slot = 5;
    } else if (instrumentId == "bank-sgm-sal-guit-bass-v13") {
        data = FanfareThumbsData::pack_sgm_sal_guit_bass_jpg;
        size = FanfareThumbsData::pack_sgm_sal_guit_bass_jpgSize;
        slot = 6;
    } else if (instrumentId == "bank-guitars-universal-v15") {
        data = FanfareThumbsData::pack_guitars_universal_jpg;
        size = FanfareThumbsData::pack_guitars_universal_jpgSize;
        slot = 7;
    } else {
        return false;
    }

    static juce::Image decoded[8];
    if (!decoded[slot].isValid() && data != nullptr && size > 0)
        decoded[slot] = juce::ImageFileFormat::loadFrom(data, static_cast<std::size_t>(size));

    const auto& img = decoded[slot];
    if (!img.isValid())
        return false;

    juce::Graphics::ScopedSaveState state(g);
    juce::Path clip;
    clip.addRoundedRectangle(bounds, cornerRadius);
    g.reduceClipRegion(clip);
    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);

    const float srcAspect = (float)img.getWidth() / (float)juce::jmax(1, img.getHeight());
    float drawW = bounds.getWidth();
    float drawH = bounds.getHeight();
    if (drawW / drawH > srcAspect)
        drawH = drawW / srcAspect;
    else
        drawW = drawH * srcAspect;

    g.drawImage(img, juce::Rectangle<float>(drawW, drawH).withCentre(bounds.getCentre()));
    return true;
}

juce::String svgSource(const juce::String& artworkId) {
    const char* svg = findSvgSource(artworkId);
    return svg != nullptr ? juce::String::fromUTF8(svg) : juce::String();
}

juce::StringArray allIds() {
    juce::StringArray ids;
    for (const auto& e : kSvgTable)
        ids.add(e.id);
    return ids;
}

CacheStats cacheStats() {
    CacheStats stats;
    stats.drawables = (int)drawableCache().size();
    stats.rasters = (int)rasterCache().size();
    for (const auto& kv : rasterCache())
        if (kv.second.image.isValid())
            stats.rasterBytes += (juce::int64)kv.second.image.getWidth() *
                                 (juce::int64)kv.second.image.getHeight() * 4;
    return stats;
}

void clearCache() {
    rasterCache().clear();
    drawableCache().clear();
}

} // namespace SoundLibraryArtwork
} // namespace Fanfare
