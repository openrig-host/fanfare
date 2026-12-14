#pragma once

#include <JuceHeader.h>

// SoundLibraryArtwork.h - the vector artwork pipeline for the sound library.
//
// Every instrument silhouette is a small inline SVG (no PNG atlases, ~6 KB for
// the whole set) authored against the JUCE parser's SVG 1.1 subset: no filters,
// no <foreignObject>, no CSS blocks - presentation attributes only.
//
// Theme shading is done by token substitution rather than by shipping two
// variants: sources paint with `#FF7700` (primary) and `#FFAA33` (secondary),
// and each drawable copy has those two tokens replaced with the active theme's
// colours before it is rasterized.
//
// Caching contract (see spec 4.3):
//   * Each SVG is parsed exactly once, lazily, into a juce::Drawable.
//   * Rasterization happens once per (artwork id, tint, pixel size) and is
//     reused for every paint, so grid scrolling never re-parses or re-renders
//     vector data and HiDPI draws sample a correctly sized bitmap.

namespace Fanfare {
namespace SoundLibraryArtwork {

// Token colours used in the SVG sources.
inline juce::Colour primaryToken() { return juce::Colour(0xFFFF7700); }
inline juce::Colour secondaryToken() { return juce::Colour(0xFFFFAA33); }

// Draws artwork `artworkId` centred inside `bounds`, tinted with `accent`.
void paint(juce::Graphics& g, const juce::String& artworkId,
           juce::Rectangle<float> bounds, juce::Colour accent);

// Draws a bespoke photographic thumbnail for curated packs (`bank-dsoundfont-v4`,
// `bank-yamaha-tyros-4`, `sfcd-ii-synth02s`) clipped to a rounded rectangle.
// Returns true if a pack thumbnail was painted, false to fall back to SVG artwork.
bool paintPackThumbnail(juce::Graphics& g, const juce::String& instrumentId,
                        juce::Rectangle<float> bounds, float cornerRadius = 6.0f);

// Raw SVG source for an id; empty when the id is unknown.
juce::String svgSource(const juce::String& artworkId);
juce::StringArray allIds();

struct CacheStats {
    int drawables = 0;
    int rasters = 0;
    juce::int64 rasterBytes = 0;
};
CacheStats cacheStats();
void clearCache();

} // namespace SoundLibraryArtwork
} // namespace Fanfare
