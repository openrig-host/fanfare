#include "NowPlayingCard.h"
#include "../../../I18n.h"

#include "../../../BoutiqueLookAndFeel.h"
#include "../../../SoundLibrary/SoundLibraryArtwork.h"
#include "../../../ThemeManager.h"
#include "QuadraLibraryDrawer.h"
#include "QuadraUiConstants.h"

namespace Fanfare {
namespace {

constexpr const char* kEmptyStateBlurb =
    "Select any User Patch from the library on the right, or click a tape deck above to load a sound.";
constexpr const char* kDefaultPackThumb = "bank-fanfare-core-v1";

void paintThumbnail(juce::Graphics& g, juce::Rectangle<float> box, const NowPlayingModel& model) {
    using namespace QuadraUi;
    g.setColour(Colours::kThumbWell);
    g.fillRoundedRectangle(box, Layout::kThumbCornerRadius);

    bool drew = false;
    if (model.photo.isValid()) {
        const auto img = juce::ImageCache::getFromMemory(model.photo.data, static_cast<int>(model.photo.size));
        if (img.isValid()) {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addRoundedRectangle(box, Layout::kThumbCornerRadius);
            g.reduceClipRegion(clip);
            g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
            g.drawImage(img, box, juce::RectanglePlacement::fillDestination);
            drew = true;
        }
    }
    if (!drew && model.loaded && model.packThumbnailId.isNotEmpty())
        drew = SoundLibraryArtwork::paintPackThumbnail(g, model.packThumbnailId, box, Layout::kThumbCornerRadius);
    if (!drew)
        SoundLibraryArtwork::paint(g, model.fallbackIconId, box.reduced(16.0f, 10.0f), Colours::kIconFallback);

    g.setColour(juce::Colours::white.withAlpha(0.12f));
    g.drawRoundedRectangle(box.reduced(0.5f), Layout::kThumbCornerRadius, 1.0f);
}

} // namespace

juce::String packThumbnailIdFor(const juce::String& title, const juce::String& loadedFilePath) {
    const auto path = loadedFilePath.toLowerCase();
    if (path.contains("fanfare-core"))
        return "bank-fanfare-core-v1";
    if (path.contains("fanfare-orchestra"))
        return "bank-fanfare-orchestra-guitars-v1";
    if (path.contains("bank-sgm-sal-guit-bass") || path.contains("sal-guit-bass"))
        return "bank-sgm-sal-guit-bass-v13";
    if (path.contains("bank-guitars-universal") || path.contains("guitars-universal"))
        return "bank-guitars-universal-v15";
    if (path.contains("bank-2grands") || path.contains("2grands"))
        return "bank-2grands-plus-v40";
    if (path.contains("nice-instruments") || path.contains("nice instruments"))
        return "bank-nice-instruments-v13";
    if (path.contains("essential-keys") || path.contains("essential keys"))
        return "bank-essential-keys-v96";
    if (path.contains("fazioli") || path.contains("f308"))
        return "bank-fazioli-f308-v26";
    if (path.contains("dsoundfont"))
        return "bank-dsoundfont-v4";
    if (path.contains("tyros"))
        return "bank-yamaha-tyros-4";
    if (path.contains("synth02") || path.contains("sfcd"))
        return "sfcd-ii-synth02s";

    const auto tokens = NowPlayingThumbs::wordTokens(title);
    if (tokens.contains("horn") || tokens.contains("horns") || tokens.contains("brass"))
        return "bank-nice-instruments-v13";
    if (tokens.contains("rhodes") || tokens.contains("wurli") || tokens.contains("wurlitzer") ||
        tokens.contains("ep"))
        return "bank-essential-keys-v96";
    return kDefaultPackThumb;
}

void paintNowPlayingCard(juce::Graphics& g, juce::Rectangle<int> area, const NowPlayingModel& model) {
    using namespace QuadraUi;
    if (area.isEmpty())
        return;

    const auto r = area.toFloat();
    g.setColour(Colours::kCardBackground);
    g.fillRoundedRectangle(r, Layout::kCardCornerRadius);
    g.setColour(Colours::kAccentAmber.withAlpha(0.70f));
    g.fillRoundedRectangle(r.withHeight(2.5f), 1.5f);
    g.setColour(ThemeManager::get(Theme::Role::border).withAlpha(0.7f));
    g.drawRoundedRectangle(r.reduced(0.5f), Layout::kCardCornerRadius, 1.0f);

    auto inner = area.reduced(12, 10);
    auto hdr = inner.removeFromTop(18);
    g.setColour(Colours::kAccentAmber);
    g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, true));
    g.drawText(TR_ID("drawtext:4ec54ce3", "NOW PLAYING"), hdr.removeFromLeft(96), juce::Justification::centredLeft, false);
    g.setColour(Colours::kPartCountCyan);
    g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
    g.drawText(juce::String(juce::jmax(1, model.activePartCount)) + "-PART", hdr,
               juce::Justification::centredRight, false);

    inner.removeFromTop(6);
    const int byWidth = juce::roundToInt(static_cast<float>(inner.getWidth()) * Layout::kThumbAspect);
    const int byHeight = juce::roundToInt(static_cast<float>(inner.getHeight()) * Layout::kThumbMaxHeightFraction);
    const int thumbH = juce::jmax(Layout::kThumbMinHeight, juce::jmin(byWidth, byHeight));
    paintThumbnail(g, inner.removeFromTop(thumbH).toFloat(), model);

    inner.removeFromTop(10);
    g.setColour(ThemeManager::get(Theme::Role::text));
    g.setFont(BoutiqueLookAndFeel::uiFont(16.0f, true));
    g.drawFittedText(model.title, inner.removeFromTop(38), juce::Justification::topLeft, 2, 0.88f);

    inner.removeFromTop(6);
    if (model.loaded && model.description.isNotEmpty()) {
        const int descH = juce::jmin(92, juce::jmax(48, inner.getHeight() / 2));
        g.setColour(ThemeManager::get(Theme::Role::text).withAlpha(0.88f));
        g.setFont(BoutiqueLookAndFeel::uiFont(12.0f));
        g.drawFittedText(model.description, inner.removeFromTop(descH), juce::Justification::topLeft, 5, 0.90f);
        inner.removeFromTop(6);
    }

    juce::String blurb;
    if (!model.loaded) {
        blurb = TR(kEmptyStateBlurb);
    } else {
        blurb = model.deckSummaries.joinIntoString("  |  ") + ".";
        if (!model.activeFx.isEmpty())
            blurb << "\n\n" << TR("Active FX:") << " " << model.activeFx.joinIntoString(", ") << ".";
    }
    g.setColour(ThemeManager::get(Theme::Role::textDim));
    g.setFont(BoutiqueLookAndFeel::uiFont(11.0f));
    g.drawFittedText(blurb, inner, juce::Justification::topLeft, 8, 0.90f);
}

void paintCollapsedLibraryRail(juce::Graphics& g, juce::Rectangle<float> rail) {
    using namespace QuadraUi;
    if (rail.isEmpty())
        return;
    g.setColour(Colours::kRailBackground);
    g.fillRoundedRectangle(rail, 5.0f);
    g.setColour(Colours::kAccentAmber.withAlpha(0.65f));
    g.fillRoundedRectangle(rail.withWidth(2.5f).reduced(0.0f, 3.0f), 1.2f);
    g.setColour(ThemeManager::get(Theme::Role::border).withAlpha(0.75f));
    g.drawRoundedRectangle(rail.reduced(0.5f), 5.0f, 1.0f);

    g.setColour(Colours::kAccentAmberBright.withAlpha(0.90f));
    const float cx = rail.getCentreX() + 0.5f;
    const float cy = rail.getY() + 18.0f;
    for (const float ox : {-3.0f, 1.5f}) {
        juce::Path chev;
        chev.startNewSubPath(cx + ox - 2.0f, cy - 4.0f);
        chev.lineTo(cx + ox + 2.0f, cy);
        chev.lineTo(cx + ox - 2.0f, cy + 4.0f);
        g.strokePath(chev, juce::PathStrokeType(1.4f));
    }

    juce::Graphics::ScopedSaveState ss(g);
    g.addTransform(juce::AffineTransform::rotation(-juce::MathConstants<float>::halfPi,
                                                   rail.getCentreX(), rail.getCentreY()));
    g.setColour(ThemeManager::get(Theme::Role::textDim).brighter(0.25f));
    g.setFont(BoutiqueLookAndFeel::monoFont(9.5f, true));
    g.drawText(TR_ID("drawtext:ea504c7a", "LIBRARY"),
               juce::Rectangle<float>(rail.getCentreX() - 48.0f, rail.getCentreY() - 10.0f, 96.0f, 20.0f),
               juce::Justification::centred, false);
}

} // namespace Fanfare
