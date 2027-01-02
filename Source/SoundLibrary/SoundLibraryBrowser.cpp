#include "SoundLibrary/SoundLibraryBrowser.h"
#include "../I18n.h"
#include "../AppSettings.h"

#include "SoundLibrary/RolandDiskExtractor.h"
#include "SoundLibrary/SoundLibraryArtwork.h"
#include "SoundLibrary/SoundLibraryDownloader.h"
#include "SoundLibrary/SoundLibraryImport.h"
#include "FanfareThumbsBinaryData.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace Fanfare {

namespace {

constexpr int kCardWidth = 410;
constexpr int kCardMaxWidth = 560;
constexpr int kCardHeight = 172;
constexpr int kCloudCardHeight = 192;
constexpr int kCardGap = 16;
constexpr int kGridPadding = 18;
constexpr int kPanelInset = 22;
constexpr int kPanelMaxWidth = 1660;
constexpr int kHeaderHeight = 56;
constexpr int kEmbeddedBarHeight = 40;
constexpr int kViewToggleLocalWidth = 108;
constexpr int kViewToggleCloudWidth = 146;
constexpr int kViewToggleQueueWidth = 108;
constexpr int kViewToggleHeight = 26;

const juce::Image& quadraCrowdBackdrop() {
    static juce::Image cached;
    if (!cached.isValid()) {
        cached = juce::ImageFileFormat::loadFrom(FanfareThumbsData::quadra_crowd_backdrop_jpg,
                                                 static_cast<size_t>(FanfareThumbsData::quadra_crowd_backdrop_jpgSize));
    }
    return cached;
}
inline bool showRolandCloudCatalog() {
    return AppSettings::getInstance().getBool("showRolandCloudCatalog", false);
}
constexpr bool kCuratedThreePackCloudOnly = true;

bool isCuratedCloudPack(const SoundInstrument& inst) {
    if (showRolandCloudCatalog() && inst.isRolandDisk())
        return true;
    if (!kCuratedThreePackCloudOnly)
        return showRolandCloudCatalog() || inst.isSoundFont() || inst.isPkCubedBank();
    return inst.id == "bank-fanfare-core-v1" ||
           inst.id == "bank-fanfare-orchestra-guitars-v1" ||
           inst.id == "pkcubed-yamaha-grand" ||
           inst.id == "pkcubed-family-upright" ||
           inst.id == "bank-nice-instruments-v13" ||
           inst.id == "bank-essential-keys-v96" ||
           inst.id == "bank-fazioli-f308-v26" ||
           inst.id == "bank-sgm-sal-guit-bass-v13" ||
           inst.id == "bank-guitars-universal-v15" ||
           inst.id == "sfcd-ii-synth02s" ||
           inst.id == "bank-yamaha-tyros-4" ||
           inst.id == "bank-dsoundfont-v4";
}

int curatedPackSortRank(const juce::String& id) {
    if (id == "bank-fanfare-core-v1")              return 0;
    if (id == "bank-fanfare-orchestra-guitars-v1") return 1;
    if (id == "pkcubed-yamaha-grand")              return 2;
    if (id == "pkcubed-family-upright")            return 3;
    if (id == "bank-essential-keys-v96")           return 4;
    if (id == "bank-fazioli-f308-v26")             return 5;
    if (id == "bank-nice-instruments-v13")         return 6;
    if (id == "bank-sgm-sal-guit-bass-v13")        return 7;
    if (id == "bank-guitars-universal-v15")        return 8;
    if (id == "sfcd-ii-synth02s")                  return 9;
    if (id == "bank-yamaha-tyros-4")               return 10;
    if (id == "bank-dsoundfont-v4")                return 11;
    return 99;
}
constexpr int kFooterHeight = 34;
constexpr int kChipHeight = 28;
constexpr int kChipGap = 6;
constexpr int kStatusRowHeight = 24;
constexpr int kRemoveButtonWidth = 64;
constexpr int kStatusSpinnerSize = 14;
constexpr int kFooterPurgeWidth = 96;
constexpr int kToastDurationMs = 4200;
constexpr int kCacheWalkIntervalMs = 1000;
constexpr int kTimerHz = 30;
constexpr int kCloudBannerHeight = 28;
constexpr int kLocalFilterCount = 3;
constexpr int kLocalFilterWidths[kLocalFilterCount] = {108, 96, 88};
constexpr int kCloudFilterCount = 3;
constexpr int kCloudFilterWidths[kCloudFilterCount] = {88, 122, 134};
constexpr int kSortButtonWidth = 140;
constexpr int kSearchClearWidth = 26;
constexpr int kSearchClearGap = 4;
constexpr int kToolbarControlHeight = 26;
constexpr int kSearchFieldHeight = 28;
constexpr int kMinSearchWidth = 180;
constexpr int kMaxSearchWidth = 400;
constexpr int kMinMatchCountWidth = 48;
constexpr int kFavoriteStarSize = 18;
constexpr int kFavoriteHitSize = 22;
constexpr int kInfoPanelWidth = 460;
constexpr juce::int64 kLargeDownloadWarningBytes = 25LL * 1024LL * 1024LL;
constexpr const char* kUserPatchIdPrefix = "userpatch:";

enum CardMenuId {
    kMenuPrimaryAction = 1,
    kMenuToggleFavorite,
    kMenuRevealInExplorer,
    kMenuRemove,
    kMenuInfo,
    kMenuCopySourceUrl
};

const juce::String dot() { return juce::String::charToString(0x00B7); }

juce::Path makeStarPath(juce::Rectangle<float> bounds) {
    juce::Path path;
    const auto centre = bounds.getCentre();
    const float outerRadius = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.48f;
    const float innerRadius = outerRadius * 0.42f;
    constexpr int kPoints = 5;
    const float step = juce::MathConstants<float>::pi / static_cast<float>(kPoints);
    float angle = -juce::MathConstants<float>::halfPi;

    for (int i = 0; i < kPoints * 2; ++i) {
        const float radius = (i % 2 == 0) ? outerRadius : innerRadius;
        const float px = centre.x + std::cos(angle) * radius;
        const float py = centre.y + std::sin(angle) * radius;
        if (i == 0)
            path.startNewSubPath(px, py);
        else
            path.lineTo(px, py);
        angle += step;
    }
    path.closeSubPath();
    return path;
}

juce::Path makeChevronDownPath(juce::Rectangle<float> bounds) {
    juce::Path path;
    path.startNewSubPath(bounds.getX(), bounds.getY());
    path.lineTo(bounds.getCentreX(), bounds.getBottom());
    path.lineTo(bounds.getRight(), bounds.getY());
    return path;
}

juce::String sourceUrlFor(const SoundInstrument& inst) {
    if (inst.attribution.sourceUrl.isNotEmpty())
        return inst.attribution.sourceUrl;
    return inst.url;
}

juce::Colour categoryTint(SoundCategory c) {
    switch (c) {
        case SoundCategory::PianoKeys: return ThemeManager::get(Theme::Role::iem);
        case SoundCategory::Bass: return ThemeManager::get(Theme::Role::foh);
        case SoundCategory::StringsOrchestral: return ThemeManager::get(Theme::Role::accent);
        case SoundCategory::BrassWinds: return ThemeManager::get(Theme::Role::midiOther);
        case SoundCategory::SynthPads: return ThemeManager::get(Theme::Role::midiPC);
        case SoundCategory::DrumsPercussion: return ThemeManager::get(Theme::Role::catMonitor);
        case SoundCategory::ChoirVox: return ThemeManager::get(Theme::Role::catReturn);
        case SoundCategory::FX: return ThemeManager::get(Theme::Role::danger);
        case SoundCategory::Count:
        default: return ThemeManager::get(Theme::Role::accent);
    }
}

const char* artworkForCategory(SoundCategory c) {
    switch (c) {
        case SoundCategory::PianoKeys: return "icon_piano_keys";
        case SoundCategory::Bass: return "icon_bass";
        case SoundCategory::StringsOrchestral: return "icon_strings";
        case SoundCategory::BrassWinds: return "icon_brass_winds";
        case SoundCategory::SynthPads: return "icon_synth_pad";
        case SoundCategory::DrumsPercussion: return "icon_drums";
        case SoundCategory::ChoirVox: return "icon_choir_vox";
        case SoundCategory::FX: return "icon_fx";
        case SoundCategory::Count:
        default: return "icon_piano_keys";
    }
}

juce::String formatBytes(juce::int64 bytes) {
    if (bytes <= 0)
        return {};
    if (bytes < 1024 * 1024)
        return juce::String(juce::roundToInt((double)bytes / 1024.0)) + " KB";
    return juce::String(juce::roundToInt((double)bytes / (1024.0 * 1024.0))) + " MB";
}

juce::String ellipsised(juce::Graphics& g, const juce::String& text, float maxWidth) {
    if (g.getCurrentFont().getStringWidthFloat(text) <= maxWidth)
        return text;
    juce::String s = text;
    while (s.length() > 3 && g.getCurrentFont().getStringWidthFloat(s + juce::String::charToString(0x2026)) > maxWidth)
        s = s.dropLastCharacters(1);
    return s + juce::String::charToString(0x2026);
}

//==============================================================================
// Card geometry, shared by paint and hit-testing.
struct CardRects {
    juce::Rectangle<int> card;
    juce::Rectangle<int> artWell;
    juce::Rectangle<int> title;
    juce::Rectangle<int> favorite;
    juce::Rectangle<int> pills;
    juce::Rectangle<int> tags;
    juce::Rectangle<int> divider;
    juce::Rectangle<int> attribution;
    juce::Rectangle<int> info;
    juce::Rectangle<int> action;
    juce::Rectangle<int> progress;
    juce::Rectangle<int> status;
    juce::Rectangle<int> description;
    juce::Rectangle<int> remove;

    static CardRects forCard(juce::Rectangle<int> card) {
        CardRects r;
        r.card = card;

        auto body = card.reduced(14, 12);
        auto leftColumn = body.removeFromLeft(124);
        r.artWell = leftColumn.removeFromTop(86);
        body.removeFromLeft(14);

        auto top = body.removeFromTop(86);
        auto titleRow = top.removeFromTop(26);
        r.favorite = titleRow.removeFromRight(kFavoriteHitSize)
                         .withSizeKeepingCentre(kFavoriteStarSize, kFavoriteStarSize);
        titleRow.removeFromRight(4);
        r.title = titleRow;

        auto metaAndActions = top;
        auto actionCol = metaAndActions.removeFromRight(108);
        metaAndActions.removeFromRight(8);

        r.pills = metaAndActions.removeFromTop(20);
        r.tags = metaAndActions.removeFromTop(18);
        r.status = metaAndActions.removeFromTop(kStatusRowHeight);

        r.action = actionCol.removeFromTop(28);
        actionCol.removeFromTop(4);
        r.remove = actionCol.removeFromTop(22).withTrimmedLeft(
            juce::jmax(0, actionCol.getWidth() - kRemoveButtonWidth));

        auto bottom = card.reduced(14, 0).withTrimmedBottom(10);
        auto footerRow = bottom.removeFromBottom(20);
        r.info = footerRow.removeFromRight(18).withSizeKeepingCentre(14, 14);
        footerRow.removeFromRight(6);
        r.attribution = footerRow;

        r.divider = juce::Rectangle<int>(card.getX() + 14, footerRow.getY() - 6, card.getWidth() - 28, 1);
        r.progress = juce::Rectangle<int>(card.getX() + 14, card.getBottom() - 7, card.getWidth() - 28, 3);
        if (card.getHeight() > kCardHeight + 10)
            r.description = juce::Rectangle<int>(card.getX() + 14, r.artWell.getBottom() + 6,
                                                card.getWidth() - 28,
                                                juce::jmax(0, r.divider.getY() - (r.artWell.getBottom() + 8)));
        return r;
    }
};

} // namespace

//==============================================================================
class SoundLibraryBrowser::Grid : public juce::Component {
public:
    explicit Grid(SoundLibraryBrowser& ownerToUse) : owner(ownerToUse) {
        setWantsKeyboardFocus(false);
    }

    int columns = 3;

    bool isCompactList() const {
        return !owner.showingCloud() && owner.localFilter == SoundLibraryBrowser::LocalFilter::UserPatches;
    }

    static constexpr int kCompactHeaderH = 24;
    static constexpr int kCompactRowH = 28;
    static constexpr int kCompactRowGap = 2;
    static constexpr int kCompactColGap = 16;

    int compactColumnsForWidth(int w) const { return (w >= 820) ? 2 : 1; }

    struct CompactRowRects {
        juce::Rectangle<int> row, accent, favorite, name, type, parents, info, remove, action;
    };

    CompactRowRects compactRects(juce::Rectangle<int> row) const {
        CompactRowRects r;
        r.row = row;
        auto inner = row;
        r.accent = inner.removeFromLeft(4);
        inner.removeFromLeft(6);
        r.favorite = inner.removeFromLeft(16).withSizeKeepingCentre(12, 12);
        inner.removeFromLeft(5);
        r.action = inner.removeFromRight(56).reduced(0, 4);
        inner.removeFromRight(4);
        r.remove = inner.removeFromRight(34).reduced(0, 4);
        inner.removeFromRight(4);
        r.info = inner.removeFromRight(16).withSizeKeepingCentre(13, 13);
        inner.removeFromRight(6);

        const int remW = juce::jmax(80, inner.getWidth());
        if (row.getWidth() < 460) {
            r.name = inner.reduced(0, 2);
            r.type = {};
            r.parents = {};
        } else {
            const int nameW = (remW * 42) / 100;
            const int typeW = (remW * 24) / 100;
            r.name = inner.removeFromLeft(nameW).reduced(0, 2);
            r.type = inner.removeFromLeft(typeW).reduced(3, 2);
            r.parents = inner.reduced(3, 2);
        }
        return r;
    }

    int activeCardHeight() const {
        return owner.showingCloud() ? kCloudCardHeight : kCardHeight;
    }

    void layOutCards(int availableWidth) {
        if (isCompactList()) {
            columns = compactColumnsForWidth(availableWidth);
            const int n = (int)owner.visibleInstruments.size();
            const int rows = juce::jmax(1, (n + columns - 1) / columns);
            const int height = kGridPadding * 2 + kCompactHeaderH +
                               rows * (kCompactRowH + kCompactRowGap);
            setSize(availableWidth, juce::jmax(height, 120));
            return;
        }
        const int cardH = activeCardHeight();
        const int usable = juce::jmax(kCardWidth, availableWidth - kGridPadding * 2);
        columns = juce::jmax(1, (usable + kCardGap) / (kCardWidth + kCardGap));
        const int rows = (int)((owner.visibleInstruments.size() + (size_t)columns - 1) / (size_t)columns);
        const int height = kGridPadding * 2 + juce::jmax(1, rows) * (cardH + kCardGap) - kCardGap;
        setSize(availableWidth, juce::jmax(height, 120));
    }

    juce::Rectangle<int> cardBounds(int index) const {
        if (index < 0)
            return {};
        if (isCompactList()) {
            const int cols = juce::jmax(1, columns);
            const int n = juce::jmax(1, (int)owner.visibleInstruments.size());
            const int rows = juce::jmax(1, (n + cols - 1) / cols);
            const int totalW = juce::jmax(200, getWidth() - kGridPadding * 2);
            const int colW = (totalW - kCompactColGap * (cols - 1)) / cols;
            const int col = index / rows;
            const int row = index % rows;
            const int x = kGridPadding + col * (colW + kCompactColGap);
            const int y = kGridPadding + kCompactHeaderH + row * (kCompactRowH + kCompactRowGap);
            return {x, y, colW, kCompactRowH};
        }
        const int cardH = activeCardHeight();
        const int col = index % columns;
        const int row = index / columns;
        const int usable = juce::jmax(kCardWidth, getWidth() - kGridPadding * 2);
        const int stretched = (usable - (columns - 1) * kCardGap) / juce::jmax(1, columns);
        const int cardW = juce::jlimit(kCardWidth, kCardMaxWidth, stretched);
        const int totalWidth = columns * cardW + (columns - 1) * kCardGap;
        const int x = (getWidth() - totalWidth) / 2 + col * (cardW + kCardGap);
        const int y = kGridPadding + row * (cardH + kCardGap);
        return {x, y, cardW, cardH};
    }

    int indexAt(juce::Point<int> p) const {
        for (int i = 0; i < (int)owner.visibleInstruments.size(); ++i)
            if (cardBounds(i).contains(p))
                return i;
        return -1;
    }

    void paint(juce::Graphics& g) override {
        const auto clip = g.getClipBounds();

        if (owner.visibleInstruments.empty()) {
            auto emptyArea = getLocalBounds().withHeight(140).translated(0, 44);
            g.setColour(ThemeManager::get(Theme::Role::textDim));
            g.setFont(BoutiqueLookAndFeel::uiFont(14.5f, true));
            g.drawText(owner.emptyStateHeadline(), emptyArea.removeFromTop(28),
                       juce::Justification::centred, true);

            const auto hint = owner.emptyStateHint();
            if (hint.isNotEmpty()) {
                g.setColour(ThemeManager::get(Theme::Role::textFaint));
                g.setFont(BoutiqueLookAndFeel::uiFont(12.0f));
                g.drawText(hint, emptyArea.removeFromTop(24),
                           juce::Justification::centred, true);
            }
            return;
        }

        if (isCompactList()) {
            const int cols = juce::jmax(1, columns);
            const int totalW = juce::jmax(200, getWidth() - kGridPadding * 2);
            const int colW = (totalW - kCompactColGap * (cols - 1)) / cols;
            for (int c = 0; c < cols; ++c) {
                const int hx = kGridPadding + c * (colW + kCompactColGap);
                const auto hdr = compactRects({hx, kGridPadding, colW, kCompactHeaderH});
                g.setColour(ThemeManager::get(Theme::Role::textFaint));
                g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.12f));
                g.drawText(TR_ID("drawtext:13471084", "NAME"), hdr.name, juce::Justification::centredLeft, false);
                g.drawText(TR_ID("drawtext:070330c5", "TYPE"), hdr.type, juce::Justification::centredLeft, false);
                g.drawText(TR_ID("drawtext:53a3480a", "PARENT SF2 / SFZ(S)"), hdr.parents, juce::Justification::centredLeft, false);
                g.setColour(ThemeManager::get(Theme::Role::hairline));
                g.fillRect(hx, kGridPadding + kCompactHeaderH - 2, colW, 1);
            }
            if (cols == 2) {
                const int divX = kGridPadding + colW + kCompactColGap / 2;
                g.setColour(ThemeManager::get(Theme::Role::hairline).withAlpha(0.6f));
                g.fillRect(divX, kGridPadding, 1, getHeight() - kGridPadding * 2);
            }

            for (int i = 0; i < (int)owner.visibleInstruments.size(); ++i) {
                auto bounds = cardBounds(i);
                if (!bounds.intersects(clip))
                    continue;
                paintCompactRow(g, *owner.visibleInstruments[(size_t)i], bounds, i == hoverIndex, i / cols);
            }
            return;
        }

        for (int i = 0; i < (int)owner.visibleInstruments.size(); ++i) {
            auto bounds = cardBounds(i);
            if (!bounds.intersects(clip))
                continue; // virtualized: only visible cards cost paint time
            paintCard(g, *owner.visibleInstruments[(size_t)i], bounds, i == hoverIndex);
        }
    }

    void paintCompactRow(juce::Graphics& g, const SoundInstrument& inst,
                         juce::Rectangle<int> bounds, bool hovered, int rowIdx) {
        const auto state = owner.stateFor(inst);
        const auto tint = categoryTint(inst.category);
        const auto r = compactRects(bounds);
        const auto bg = state.active ? tint.withAlpha(0.14f)
                        : hovered    ? ThemeManager::get(Theme::Role::raised)
                                     : (rowIdx % 2 == 0 ? ThemeManager::get(Theme::Role::panelAlt)
                                                        : ThemeManager::get(Theme::Role::panel));
        g.setColour(bg);
        g.fillRoundedRectangle(bounds.toFloat(), 3.0f);
        g.setColour(tint.withAlpha(0.92f));
        g.fillRect(r.accent);

        {
            const auto starCol = state.favorite ? juce::Colour(0xFFE8C882)
                                                : ((hovered && hoverFavorite) ? ThemeManager::get(Theme::Role::text)
                                                                              : ThemeManager::get(Theme::Role::textFaint));
            g.setColour(starCol);
            const auto starPath = makeStarPath(r.favorite.toFloat());
            if (state.favorite)
                g.fillPath(starPath);
            else
                g.strokePath(starPath, juce::PathStrokeType(1.1f));
        }

        g.setColour(ThemeManager::get(Theme::Role::text));
        g.setFont(BoutiqueLookAndFeel::uiFont(12.5f, state.active));
        g.drawText(ellipsised(g, inst.name, (float)r.name.getWidth()), r.name,
                   juce::Justification::centredLeft, false);

        const juce::String typeText =
            (inst.hardware.startsWith("USER ") && inst.hardware.endsWith("-PART")
                 ? (inst.hardware.fromFirstOccurrenceOf("USER ", false, false) + " ")
                 : juce::String("1-PART ")) + dot() + " " +
            soundCategoryLabel(inst.category).toUpperCase();
        g.setColour(tint);
        g.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
        g.drawText(ellipsised(g, typeText, (float)r.type.getWidth()), r.type,
                   juce::Justification::centredLeft, false);

        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(BoutiqueLookAndFeel::uiFont(11.5f));
        g.drawText(ellipsised(g, inst.subToneName, (float)r.parents.getWidth()), r.parents,
                   juce::Justification::centredLeft, false);

        {
            const bool infoHovered = hovered && hoverInfo;
            g.setColour(infoHovered ? tint : ThemeManager::get(Theme::Role::border));
            g.drawEllipse(r.info.toFloat().reduced(0.5f), 1.0f);
            g.setColour(infoHovered ? tint : ThemeManager::get(Theme::Role::textFaint));
            g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
            g.drawText("i", r.info, juce::Justification::centred, false);
        }

        {
            const bool rmHovered = hovered && hoverRemove;
            g.setColour(rmHovered ? ThemeManager::get(Theme::Role::danger)
                                  : ThemeManager::get(Theme::Role::textFaint));
            g.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.08f));
            g.drawText(TR_ID("drawtext:3be187f8", "DEL"), r.remove, juce::Justification::centred, false);
        }

        {
            const bool actHovered = hovered && hoverAction;
            g.setColour(state.active ? tint
                                     : (actHovered ? ThemeManager::get(Theme::Role::raised).brighter(0.1f)
                                                   : ThemeManager::get(Theme::Role::sunken)));
            g.fillRoundedRectangle(r.action.toFloat(), 3.0f);
            g.setColour(state.active ? ThemeManager::get(Theme::Role::textOnAccent)
                                     : ThemeManager::get(Theme::Role::text));
            g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.10f));
            g.drawText(state.active ? TR("ACTIVE") : TR("LOAD"), r.action,
                       juce::Justification::centred, false);
        }
    }

    void paintCard(juce::Graphics& g, const SoundInstrument& inst,
                   juce::Rectangle<int> bounds, bool hovered) {
        const auto state = owner.stateFor(inst);
        const auto tint = categoryTint(inst.category);
        const auto rects = CardRects::forCard(bounds);
        const auto r = bounds.toFloat();
        const bool dark = ThemeManager::getInstance().active().dark;
        const auto panelCol = hovered ? ThemeManager::get(Theme::Role::raised)
                                      : ThemeManager::get(Theme::Role::panelAlt);
        const auto borderCol = ThemeManager::get(Theme::Role::border);
        const auto textCol = ThemeManager::get(Theme::Role::text);
        const auto dimCol = ThemeManager::get(Theme::Role::textDim);
        const auto faintCol = ThemeManager::get(Theme::Role::textFaint);

        // --- body -----------------------------------------------------------
        if (hovered || state.active) {
            g.setColour(juce::Colours::black.withAlpha(dark ? 0.45f : 0.18f));
            g.fillRoundedRectangle(r.translated(0.0f, 3.0f), 9.0f);
        }
        g.setColour(panelCol);
        g.fillRoundedRectangle(r, 8.0f);

        // Category tint stripe along the top edge.
        {
            juce::Path stripe;
            stripe.addRoundedRectangle(r.getX() + 1.0f, r.getY(), r.getWidth() - 2.0f, 3.0f, 1.5f);
            g.setColour(tint.withAlpha(state.unavailable ? 0.35f : 0.9f));
            g.fillPath(stripe);
        }

        if (state.active) {
            g.setColour(tint.withAlpha(0.30f));
            g.drawRoundedRectangle(r.expanded(1.5f), 9.5f, 1.5f);
            g.setColour(tint);
            g.drawRoundedRectangle(r.reduced(0.75f), 8.0f, 1.5f);
        } else if (hovered) {
            g.setColour(tint.withAlpha(0.55f));
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
        } else {
            g.setColour(borderCol);
            g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
        }

        // --- artwork well ---------------------------------------------------
        const auto well = rects.artWell.toFloat();
        g.setColour(ThemeManager::get(Theme::Role::sunken));
        g.fillRoundedRectangle(well, 6.0f);
        const bool paintedPhoto =
            SoundLibraryArtwork::paintPackThumbnail(g, inst.id, well, 6.0f);
        if (!paintedPhoto) {
            // Soft accent glow behind the vector art.
            juce::ColourGradient glow(tint.withAlpha(dark ? 0.16f : 0.12f), well.getCentreX(),
                                      well.getY(), tint.withAlpha(0.0f), well.getCentreX(),
                                      well.getBottom(), true);
            g.setGradientFill(glow);
            g.fillRoundedRectangle(well, 6.0f);
            SoundLibraryArtwork::paint(g, inst.artworkId, well.reduced(8.0f, 6.0f), tint);
        }
        g.setColour(borderCol.withAlpha(0.72f));
        g.drawRoundedRectangle(well.reduced(0.5f), 6.0f, 1.0f);

        {
            // A small source badge marks the container family without naming a
            // format in text: floppy for archive disks, chip for SoundFonts.
            const char* badge = inst.isRolandDisk() ? "icon_badge_roland" : "icon_badge_sf2";
            auto chip = juce::Rectangle<float>(well.getRight() - 30.0f, well.getBottom() - 26.0f, 24.0f, 16.0f);
            g.setColour(ThemeManager::get(Theme::Role::sunken).withAlpha(0.85f));
            g.fillRoundedRectangle(chip, 3.0f);
            SoundLibraryArtwork::paint(g, badge, chip.reduced(2.0f), tint.withAlpha(0.85f));
        }

        // --- title ----------------------------------------------------------
        g.setColour(textCol);
        g.setFont(BoutiqueLookAndFeel::uiFont(15.0f, true));
        g.drawFittedText(inst.name, rects.title, juce::Justification::centredLeft, 2, 0.90f);

        // --- favorite star --------------------------------------------------
        {
            const auto starBounds = rects.favorite.toFloat().reduced(1.0f);
            const auto starPath = makeStarPath(starBounds);
            const auto starCol = ThemeManager::get(Theme::Role::warn);
            const bool starHovered = hovered && hoverFavorite;

            if (state.favorite) {
                g.setColour(starHovered ? starCol.brighter(0.18f) : starCol);
                g.fillPath(starPath);
                g.setColour(starCol.darker(0.18f));
                g.strokePath(starPath, juce::PathStrokeType(0.8f));
            } else {
                if (starHovered) {
                    g.setColour(starCol.withAlpha(0.22f));
                    g.fillPath(starPath);
                }
                g.setColour(starHovered ? starCol : (hovered ? dimCol : borderCol));
                g.strokePath(starPath, juce::PathStrokeType(starHovered ? 1.3f : 1.1f));
            }
        }

        // --- pills ----------------------------------------------------------
        {
            auto pills = rects.pills;
            const auto catText = soundCategoryShort(inst.category);
            g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.12f));
            const int catWidth = juce::roundToInt(g.getCurrentFont().getStringWidthFloat(catText)) + 16;
            auto catPill = pills.removeFromLeft(catWidth).toFloat().withTrimmedBottom(4.0f);
            g.setColour(tint.withAlpha(dark ? 0.20f : 0.16f));
            g.fillRoundedRectangle(catPill, 3.0f);
            g.setColour(tint.brighter(dark ? 0.05f : 0.0f));
            g.drawText(catText, catPill.toNearestInt(), juce::Justification::centred, false);

            if (inst.hardware.isNotEmpty()) {
                pills.removeFromLeft(6);
                g.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
                const auto hw = inst.hardware.toUpperCase();
                const bool isRecommended = (hw == "RECOMMENDED");
                const int hwWidth = juce::roundToInt(g.getCurrentFont().getStringWidthFloat(hw)) + 16;
                auto hwChip = pills.removeFromLeft(hwWidth).toFloat().withTrimmedBottom(4.0f);
                if (isRecommended) {
                    const auto recCol = juce::Colour(0xFFFF9800);
                    g.setColour(recCol.withAlpha(dark ? 0.28f : 0.20f));
                    g.fillRoundedRectangle(hwChip, 3.0f);
                    g.setColour(recCol);
                    g.drawRoundedRectangle(hwChip.reduced(0.5f), 3.0f, 1.0f);
                    g.setColour(recCol.brighter(0.25f));
                } else {
                    g.setColour(borderCol);
                    g.drawRoundedRectangle(hwChip.reduced(0.5f), 3.0f, 1.0f);
                    g.setColour(faintCol);
                }
                g.drawText(hw, hwChip.toNearestInt(), juce::Justification::centred, false);
            }

            const bool isNonCommercial = inst.attribution.license.containsIgnoreCase("non-commercial") ||
                                         inst.attribution.license.containsIgnoreCase("-NC");
            if (isNonCommercial && pills.getWidth() >= 68) {
                pills.removeFromLeft(6);
                g.setFont(BoutiqueLookAndFeel::condensedFont(9.0f, 0.08f));
                const juce::String ncLabel = pills.getWidth() >= 106 ? "NON-COMMERCIAL" : "NC ONLY";
                const int ncWidth = juce::jmin(pills.getWidth(),
                                               juce::roundToInt(g.getCurrentFont().getStringWidthFloat(ncLabel)) + 12);
                auto ncChip = pills.removeFromLeft(ncWidth).toFloat().withTrimmedBottom(4.0f);
                const auto warnCol = ThemeManager::get(Theme::Role::warn);
                g.setColour(warnCol.withAlpha(dark ? 0.16f : 0.12f));
                g.fillRoundedRectangle(ncChip, 3.0f);
                g.setColour(warnCol.withAlpha(0.75f));
                g.drawRoundedRectangle(ncChip.reduced(0.5f), 3.0f, 1.0f);
                g.setColour(warnCol.brighter(dark ? 0.20f : 0.0f));
                g.drawText(ncLabel, ncChip.toNearestInt(), juce::Justification::centred, false);
            }
        }

        // --- tags -----------------------------------------------------------
        {
            juce::StringArray tags;
            for (int i = 0; i < inst.tags.size() && tags.size() < 3; ++i)
                tags.add(inst.tags[i].toLowerCase());
            g.setColour(faintCol);
            g.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
            g.drawText(ellipsised(g, tags.joinIntoString(" " + dot() + " "), (float)rects.tags.getWidth()),
                       rects.tags, juce::Justification::centredLeft, false);
        }

        // --- status row -----------------------------------------------------
        {
            auto statusArea = rects.status;
            if (state.busy) {
                paintSpinner(g, statusArea.removeFromLeft(kStatusSpinnerSize).toFloat(), tint, 1.8f);
                statusArea.removeFromLeft(6);
            }
            const auto statusInk = state.failed ? ThemeManager::get(Theme::Role::danger)
                                   : state.busy ? textCol
                                                : dimCol;
            g.setColour(statusInk);
            g.setFont(BoutiqueLookAndFeel::uiFont(10.5f));
            g.drawFittedText(state.detail, statusArea, juce::Justification::centredLeft, 2, 0.90f);
        }

        if (!rects.description.isEmpty()) {
            const auto desc = packDescriptionFor(inst);
            if (desc.isNotEmpty()) {
                g.setColour(dimCol);
                g.setFont(BoutiqueLookAndFeel::uiFont(11.0f));
                g.drawFittedText(desc, rects.description, juce::Justification::topLeft, 4, 0.90f);
            }
        }

        if (state.busy || state.paused) {
            const auto abortRect = rects.remove.toFloat();
            const bool abortHovered = hovered && hoverRemove;
            const auto danger = ThemeManager::get(Theme::Role::danger);
            g.setColour(abortHovered ? danger.withAlpha(0.14f) : juce::Colours::transparentBlack);
            g.fillRoundedRectangle(abortRect, 3.0f);
            g.setColour(abortHovered ? danger : borderCol);
            g.drawRoundedRectangle(abortRect.reduced(0.5f), 3.0f, 1.0f);
            g.setColour(abortHovered ? danger : faintCol);
            g.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.10f));
            g.drawText(TR_ID("drawtext:67baaa50", "ABORT"), rects.remove, juce::Justification::centred, false);
        } else if (state.installed) {
            const auto removeRect = rects.remove.toFloat();
            const bool removeHovered = hovered && hoverRemove;
            const auto danger = ThemeManager::get(Theme::Role::danger);
            g.setColour(removeHovered ? danger.withAlpha(0.14f) : juce::Colours::transparentBlack);
            g.fillRoundedRectangle(removeRect, 3.0f);
            g.setColour(removeHovered ? danger : borderCol);
            g.drawRoundedRectangle(removeRect.reduced(0.5f), 3.0f, 1.0f);
            g.setColour(removeHovered ? danger : faintCol);
            g.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.10f));
            g.drawText(TR_ID("drawtext:df152aae", "DELETE"), rects.remove, juce::Justification::centred, false);
        }

        // --- divider --------------------------------------------------------
        g.setColour(ThemeManager::get(Theme::Role::hairline));
        g.fillRect(rects.divider);

        // --- attribution / error --------------------------------------------
        if (state.failed && state.error.isNotEmpty()) {
            g.setColour(ThemeManager::get(Theme::Role::danger));
            g.setFont(BoutiqueLookAndFeel::uiFont(10.5f));
            g.drawText(ellipsised(g, state.error, (float)rects.attribution.getWidth()),
                       rects.attribution, juce::Justification::centredLeft, false);
        } else {
            juce::String credit = inst.attribution.source;
            if (credit.isEmpty())
                credit = inst.attribution.author;
            if (owner.showingCloud() && inst.attribution.license.isNotEmpty()) {
                const auto shortLic = inst.attribution.license.upToFirstOccurrenceOf(" (", false, false);
                if (shortLic.isNotEmpty() && !shortLic.startsWithIgnoreCase("Freely distributable"))
                    credit = credit.isNotEmpty() ? (credit + " " + dot() + " " + shortLic) : shortLic;
            }
            g.setColour(faintCol);
            g.setFont(BoutiqueLookAndFeel::uiFont(10.5f));
            g.drawText(ellipsised(g, credit, (float)rects.attribution.getWidth()), rects.attribution,
                       juce::Justification::centredLeft, false);
        }

        // --- info glyph -----------------------------------------------------
        {
            const auto infoRect = rects.info.toFloat();
            const bool infoHovered = hovered && hoverInfo;
            g.setColour(infoHovered ? tint : borderCol);
            g.drawEllipse(infoRect.reduced(0.5f), 1.0f);
            g.setColour(infoHovered ? tint : faintCol);
            g.setFont(BoutiqueLookAndFeel::monoFont(9.0f, true));
            g.drawText("i", infoRect.toNearestInt(), juce::Justification::centred, false);
        }

        // --- action button --------------------------------------------------
        {
            const auto buttonRect = rects.action.toFloat();
            juce::String label;
            juce::Colour fill = juce::Colours::transparentBlack;
            juce::Colour outline = juce::Colours::transparentBlack;
            juce::Colour ink = textCol;

            if (state.busy) {
                label = (hovered && hoverAction) ? "PAUSE"
                        : (state.shortLabel.isNotEmpty() ? state.shortLabel : "PAUSE");
                fill = ThemeManager::get(Theme::Role::sunken);
                outline = tint.withAlpha(0.55f);
                ink = textCol;
            } else if (state.paused) {
                label = "RESUME";
                fill = tint;
                ink = ThemeManager::get(Theme::Role::textOnAccent);
            } else if (state.active) {
                label = "ACTIVE";
                fill = tint;
                ink = ThemeManager::get(Theme::Role::textOnAccent);
            } else if (state.playReady) {
                label = TR("PLAY");
                fill = tint;
                ink = ThemeManager::get(Theme::Role::textOnAccent);
            } else if (state.installed) {
                label = TR("LOAD");
                outline = hovered && hoverAction ? tint : ThemeManager::get(Theme::Role::borderStrong);
                ink = hovered && hoverAction ? tint : textCol;
            } else if (state.failed) {
                label = "RETRY";
                outline = ThemeManager::get(Theme::Role::danger);
                ink = ThemeManager::get(Theme::Role::danger);
            } else if (state.unavailable) {
                label = "MIRROR PENDING";
                outline = borderCol.withAlpha(0.7f);
                ink = faintCol;
            } else {
                label = "DOWNLOAD";
                fill = tint;
                ink = ThemeManager::get(Theme::Role::textOnAccent);
            }

            if (fill.isTransparent() == false) {
                g.setColour(fill);
                g.fillRoundedRectangle(buttonRect, 4.0f);
            } else if (!outline.isTransparent()) {
                g.setColour(outline);
                g.drawRoundedRectangle(buttonRect.reduced(0.5f), 4.0f, 1.0f);
            }

            if (state.busy && state.progress > 0.0f) {
                auto progressRect = buttonRect.reduced(1.0f);
                progressRect.setWidth(progressRect.getWidth() * juce::jlimit(0.0f, 1.0f, state.progress));
                g.setColour(tint.withAlpha(0.30f));
                g.fillRoundedRectangle(progressRect, 3.5f);
            }

            g.setColour(ink);
            g.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.10f));
            g.drawText(label, rects.action, juce::Justification::centred, false);
        }

        // --- card progress rail ---------------------------------------------
        if (state.busy) {
            paintProgressBar(g, rects.progress.toFloat(),
                             state.progress > 0.0f ? state.progress
                                                   : SoundLibraryTaskProgress::indeterminate,
                             tint);
        }
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const int index = indexAt(e.getPosition());
        const bool infoNow = index >= 0 && infoBounds(index).contains(e.getPosition());
        const bool actionNow = index >= 0 && actionBounds(index).contains(e.getPosition());
        const bool removeNow = index >= 0 && removeBounds(index).contains(e.getPosition());
        const bool favoriteNow = index >= 0 && favoriteBounds(index).contains(e.getPosition());

        if (index != hoverIndex || infoNow != hoverInfo || actionNow != hoverAction ||
            removeNow != hoverRemove || favoriteNow != hoverFavorite) {
            hoverIndex = index;
            hoverInfo = infoNow;
            hoverAction = actionNow;
            hoverRemove = removeNow;
            hoverFavorite = favoriteNow;
            repaint();
        }

        setMouseCursor(actionNow || infoNow || removeNow || favoriteNow
                           ? juce::MouseCursor::PointingHandCursor
                           : juce::MouseCursor::NormalCursor);
    }

    void mouseExit(const juce::MouseEvent&) override {
        if (hoverIndex != -1 || hoverInfo || hoverAction || hoverRemove || hoverFavorite) {
            hoverIndex = -1;
            hoverInfo = false;
            hoverAction = false;
            hoverRemove = false;
            hoverFavorite = false;
            repaint();
        }
        setMouseCursor(juce::MouseCursor::NormalCursor);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (!e.mods.isPopupMenu())
            return;
        const int index = indexAt(e.getPosition());
        if (index < 0 || index >= (int)owner.visibleInstruments.size())
            return;

        const auto& inst = *owner.visibleInstruments[(size_t)index];
        owner.showCardContextMenu(inst, localAreaToGlobal(juce::Rectangle<int>(e.x, e.y, 1, 1)));
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (e.mods.isPopupMenu())
            return;

        const int index = indexAt(e.getPosition());
        if (index < 0 || index >= (int)owner.visibleInstruments.size())
            return;

        const auto& inst = *owner.visibleInstruments[(size_t)index];
        if (favoriteBounds(index).contains(e.getPosition()))
            owner.toggleFavorite(inst);
        else if (infoBounds(index).contains(e.getPosition()))
            owner.showInfoPopover(inst, localAreaToGlobal(infoBounds(index)));
        else if (removeBounds(index).contains(e.getPosition())) {
            const auto st = owner.stateFor(inst);
            if (st.busy || st.paused) {
                SoundLibraryDownloadManager::getInstance().cancel(inst.id);
                owner.showToast("Aborted " + inst.name, false);
                if (owner.grid != nullptr)
                    owner.grid->repaint();
            } else if (st.installed) {
                owner.requestRemove(inst);
            }
        } else if (isCompactList() || actionBounds(index).contains(e.getPosition()))
            owner.handleCardAction(inst, e.mods.isShiftDown());
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (!isCompactList() || e.mods.isPopupMenu())
            return;
        const int index = indexAt(e.getPosition());
        if (index < 0 || index >= (int)owner.visibleInstruments.size())
            return;
        owner.handleCardAction(*owner.visibleInstruments[(size_t)index], e.mods.isShiftDown());
    }

    juce::Rectangle<int> actionBounds(int index) const {
        return isCompactList() ? compactRects(cardBounds(index)).action
                               : CardRects::forCard(cardBounds(index)).action;
    }
    juce::Rectangle<int> infoBounds(int index) const {
        return isCompactList() ? compactRects(cardBounds(index)).info
                               : CardRects::forCard(cardBounds(index)).info;
    }
    juce::Rectangle<int> removeBounds(int index) const {
        return isCompactList() ? compactRects(cardBounds(index)).remove
                               : CardRects::forCard(cardBounds(index)).remove;
    }
    juce::Rectangle<int> favoriteBounds(int index) const {
        return (isCompactList() ? compactRects(cardBounds(index)).favorite
                                : CardRects::forCard(cardBounds(index)).favorite)
            .expanded(3);
    }

    int hoverIndex = -1;
    bool hoverInfo = false;
    bool hoverAction = false;
    bool hoverRemove = false;
    bool hoverFavorite = false;

private:
    SoundLibraryBrowser& owner;
};

//==============================================================================
namespace {

constexpr int kToneRowHeight = 18;

// Attribution + licence inspector shown from the "i" glyph.
class InfoPanel : public juce::Component {
public:
    explicit InfoPanel(const SoundInstrument& instrument) : inst(instrument) {
        setSize(kInfoPanelWidth, 0);
        rebuild();
    }

    void paint(juce::Graphics& g) override {
        auto bounds = getLocalBounds().toFloat();
        g.setColour(ThemeManager::get(Theme::Role::panel));
        g.fillRoundedRectangle(bounds, 6.0f);
        g.setColour(ThemeManager::get(Theme::Role::borderStrong));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 6.0f, 1.0f);

        const auto tint = categoryTint(inst.category);
        auto area = getLocalBounds().reduced(16, 14);

        g.setColour(textColour());
        g.setFont(BoutiqueLookAndFeel::uiFont(15.0f, true));
        g.drawText(ellipsised(g, inst.name, (float)area.getWidth()), area.removeFromTop(22),
                   juce::Justification::centredLeft, false);

        g.setColour(tint);
        g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.12f));
        juce::String subtitle = soundCategoryLabel(inst.category).toUpperCase();
        if (inst.hardware.isNotEmpty())
            subtitle << "   " << dot() << "   " << inst.hardware.toUpperCase();
        g.drawText(subtitle, area.removeFromTop(16), juce::Justification::centredLeft, false);

        area.removeFromTop(6);
        g.setColour(ThemeManager::get(Theme::Role::hairline));
        g.fillRect(area.removeFromTop(1));
        area.removeFromTop(10);

        paintRow(g, area, "MEDIA", inst.attribution.mediaTitle);
        paintRow(g, area, "SOURCE", inst.attribution.source);
        paintRow(g, area, "AUTHOR", inst.attribution.author);
        paintRow(g, area, "LICENCE", inst.attribution.license);

        if (inst.attribution.licenseTerms.isNotEmpty()) {
            g.setColour(ThemeManager::get(Theme::Role::textFaint));
            g.setFont(BoutiqueLookAndFeel::uiFont(10.5f));
            auto terms = area.removeFromTop(48);
            g.drawFittedText(inst.attribution.licenseTerms, terms, juce::Justification::topLeft, 3);
            area.removeFromTop(4);
        }

        if (inst.attribution.sourceUrl.isNotEmpty()) {
            urlRect = area.removeFromTop(18);
            g.setColour(tint);
            g.setFont(BoutiqueLookAndFeel::monoFont(10.0f));
            g.drawText(ellipsised(g, inst.attribution.sourceUrl, (float)urlRect.getWidth()), urlRect,
                       juce::Justification::centredLeft, false);
            g.drawHorizontalLine(urlRect.getBottom() - 3, (float)urlRect.getX(),
                                 (float)urlRect.getX() +
                                     juce::jmin((float)urlRect.getWidth(),
                                                g.getCurrentFont().getStringWidthFloat(inst.attribution.sourceUrl)));
        }

        if (inst.subToneName.isNotEmpty()) {
            g.setColour(ThemeManager::get(Theme::Role::textFaint));
            g.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
            g.drawText(TR_ID("drawtext:9c60b3c9", "TONE   ") + inst.subToneName, area.removeFromTop(kToneRowHeight),
                       juce::Justification::centredLeft, false);
        }

        // Honest status for the archived Roland disks: the transfer and checksum
        // are live, the tone map is not decoded yet.
        if (showsPendingNote()) {
            auto note = area.removeFromTop(30);
            g.setColour(ThemeManager::get(Theme::Role::warn));
            g.setFont(BoutiqueLookAndFeel::uiFont(10.5f));
            g.drawFittedText("Archival disk: download and checksum are live, tone-map "
                             "decoding for this disk family is still pending.",
                             note, juce::Justification::topLeft, 2);
        }
    }

    void mouseUp(const juce::MouseEvent& e) override {
        if (urlRect.contains(e.getPosition()) && inst.attribution.sourceUrl.isNotEmpty())
            juce::URL(inst.attribution.sourceUrl).launchInDefaultBrowser();
    }

    void mouseMove(const juce::MouseEvent& e) override {
        setMouseCursor(urlRect.contains(e.getPosition()) ? juce::MouseCursor::PointingHandCursor
                                                         : juce::MouseCursor::NormalCursor);
    }

    void resized() override {}

private:
    static juce::Colour textColour() { return ThemeManager::get(Theme::Role::text); }

    void paintRow(juce::Graphics& g, juce::Rectangle<int>& area, const juce::String& label,
                  const juce::String& value) {
        if (value.isEmpty())
            return;
        auto row = area.removeFromTop(17);
        auto labelArea = row.removeFromLeft(64);
        g.setColour(ThemeManager::get(Theme::Role::textFaint));
        g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.10f));
        g.drawText(label, labelArea, juce::Justification::centredLeft, false);
        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(BoutiqueLookAndFeel::uiFont(11.0f));
        g.drawText(ellipsised(g, value, (float)row.getWidth()), row, juce::Justification::centredLeft,
                   false);
    }

    void rebuild() {
        const int rows = 4;
        int height = 14 + 22 + 16 + 6 + 1 + 10 + rows * 17;
        if (inst.attribution.licenseTerms.isNotEmpty())
            height += 52;
        if (inst.attribution.sourceUrl.isNotEmpty())
            height += 18;
        if (inst.subToneName.isNotEmpty())
            height += kToneRowHeight;
        if (showsPendingNote())
            height += 32;
        height += 16;
        setSize(kInfoPanelWidth, height);
    }

    bool showsPendingNote() const { return inst.isRolandDisk() && inst.hasRemoteSource(); }

    SoundInstrument inst;
    juce::Rectangle<int> urlRect;
};

} // namespace

//==============================================================================
SoundLibraryBrowser::SoundLibraryBrowser(Actions actionsToUse, Mode modeToUse)
    : mode(modeToUse), actions(std::move(actionsToUse)) {
    setWantsKeyboardFocus(true);
    setOpaque(false);

    search.setTextToShowWhenEmpty(TR("Search instruments, authors, tags, hardware..."),
                                  ThemeManager::get(Theme::Role::textFaint));
    search.setFont(BoutiqueLookAndFeel::uiFont(12.5f));
    search.setColour(juce::TextEditor::backgroundColourId, ThemeManager::get(Theme::Role::sunken));
    search.setColour(juce::TextEditor::outlineColourId, ThemeManager::get(Theme::Role::border));
    search.setColour(juce::TextEditor::focusedOutlineColourId, ThemeManager::get(Theme::Role::accent));
    search.setColour(juce::TextEditor::textColourId, ThemeManager::get(Theme::Role::text));
    search.setColour(juce::TextEditor::highlightColourId,
                     ThemeManager::get(Theme::Role::accent).withAlpha(0.28f));
    search.setColour(juce::CaretComponent::caretColourId, ThemeManager::get(Theme::Role::accent));
    search.setIndents(10, 6);
    search.onTextChange = [this] {
        if (!hasSearchText())
            hoverSearchClear = false;
        rebuildVisibleList();
    };
    search.onEscapeKey = [this] { closeOverlay(); };
    addAndMakeVisible(search);

    viewport.setScrollBarsShown(true, false, true, false);
    viewport.setScrollBarThickness(12);
    viewport.getVerticalScrollBar().setAutoHide(false);
    addAndMakeVisible(viewport);

    grid = std::make_unique<Grid>(*this);
    viewport.setViewedComponent(grid.get(), false);

    {
        SoundLibraryQueuePanel::Actions qActions;
        qActions.onPlay = [this](const juce::String& id) {
            if (const auto* inst = SoundLibraryCatalog::getInstance().findById(id))
                handleCardAction(*inst, false);
        };
        qActions.onRetry = [this](const juce::String& id) {
            if (const auto* inst = SoundLibraryCatalog::getInstance().findById(id)) {
                SoundLibraryDownloadManager::getInstance().enqueue(*inst);
                if (queuePanel != nullptr)
                    queuePanel->refreshJobs();
            }
        };
        queuePanel = std::make_unique<SoundLibraryQueuePanel>(std::move(qActions));
        addChildComponent(queuePanel.get());
    }

    busyOverlay.onCancel = [this] {
        if (activeTask != nullptr)
            activeTask->requestCancel();
    };
    addChildComponent(busyOverlay);

    ThemeManager::getInstance().addChangeListener(this);

    SoundLibraryCatalog::getInstance().load();
    SoundLibraryStore::getInstance().refresh();
    refreshLibrary();
    lastKnownInstalledCount = SoundLibraryStore::getInstance().installedCount();
    lastKnownActiveCount = SoundLibraryDownloadManager::getInstance().activeCount();

    startTimerHz(kTimerHz);
}

SoundLibraryBrowser::~SoundLibraryBrowser() {
    stopTimer();
    activeTask.reset();
    ThemeManager::getInstance().removeChangeListener(this);

    if (grid != nullptr)
        viewport.setViewedComponent(nullptr, false);
}

void SoundLibraryBrowser::setActiveInstrument(const juce::String& id) {
    activeInstrumentId = id;
    if (grid != nullptr)
        grid->repaint();
}

void SoundLibraryBrowser::setLoadHandler(
    std::function<juce::String(const SoundInstrument&, const SoundLibraryPatch&)> handler) {
    actions.onLoadPatch = std::move(handler);
}

void SoundLibraryBrowser::setSearchText(const juce::String& text) {
    search.setText(text, juce::dontSendNotification);
    rebuildVisibleList();
}

void SoundLibraryBrowser::parentHierarchyChanged() { grabKeyboardFocus(); }

bool SoundLibraryBrowser::showingCloud() const {
    return mode == Mode::CloudCatalog || (mode == Mode::EmbeddedLocal && embeddedCloudView);
}

void SoundLibraryBrowser::setBrowseCloud(bool cloud) {
    setEmbeddedView(cloud, false);
}

void SoundLibraryBrowser::setEmbeddedView(bool cloud, bool queue) {
    if (mode != Mode::EmbeddedLocal)
        return;
    if (embeddedCloudView == cloud && showingQueueView == queue)
        return;
    embeddedCloudView = cloud;
    showingQueueView = queue;
    viewport.setViewPosition(0, 0);
    resized();
    if (showingQueueView && queuePanel != nullptr)
        queuePanel->refreshJobs();
    else
        rebuildVisibleList();
    repaint();
    if (onViewTabChanged)
        onViewTabChanged();
}

bool SoundLibraryBrowser::isUserPatchId(const juce::String& id) const {
    return id.startsWith(kUserPatchIdPrefix);
}

//==============================================================================
void SoundLibraryBrowser::refreshLibrary() {
    auto& store = SoundLibraryStore::getInstance();
    store.refresh();

    const auto root = store.libraryRoot();
    if (favorites.root() != root)
        favorites.load(root);

    auto& patchStore = UserSoundPatchStore::getInstance();
    patchStore.refresh(root);

    const auto resolveBankLabel = [&store](const UserSoundPatch& patch) -> juce::String {
        if (patch.bankName.isNotEmpty())
            return patch.bankName;
        const auto target = juce::File(patch.sf2Path).getFullPathName().replaceCharacter('\\', '/');
        for (const auto& rec : store.installed()) {
            const auto recPath = juce::File(rec.primaryFile).getFullPathName().replaceCharacter('\\', '/');
            if (recPath.equalsIgnoreCase(target) && rec.name.isNotEmpty())
                return rec.name;
        }
        const auto fileStem = juce::URL::removeEscapeChars(juce::File(patch.sf2Path).getFileNameWithoutExtension());
        return fileStem.isNotEmpty() ? fileStem : juce::String("SoundFont Bank");
    };

    userPatchInstruments.clear();
    userPatchesById.clear();
    for (const auto& patch : patchStore.patches()) {
        const auto bankLabel = juce::URL::removeEscapeChars(resolveBankLabel(patch));
        auto auxLabel = [](const juce::String& name, const juce::String& path) {
            if (name.isNotEmpty())
                return juce::URL::removeEscapeChars(name);
            return juce::URL::removeEscapeChars(juce::File(path).getFileNameWithoutExtension());
        };

        juce::StringArray parentBanks;
        parentBanks.add(bankLabel);
        juce::StringArray partSummaries;
        partSummaries.add("Part A: " + bankLabel + " (" + juce::String(patch.bank) + ":" +
                          juce::String(patch.preset) + ")");
        juce::StringArray tuneSummaries;
        tuneSummaries.add("A: " + juce::String(juce::roundToInt(patch.coarseTune)) + "st/" +
                          juce::String(juce::roundToInt(patch.fineTune)) + "ct");

        if (patch.partBEnabled) {
            const auto bLbl = auxLabel(patch.partBBankName, patch.partBSf2Path);
            parentBanks.addIfNotAlreadyThere(bLbl);
            partSummaries.add("Part B: " + bLbl + " (" + juce::String(patch.partBBank) + ":" +
                              juce::String(patch.partBPreset) + ")");
            tuneSummaries.add("B: " + juce::String(juce::roundToInt(patch.partBCoarseTune)) + "st/" +
                              juce::String(juce::roundToInt(patch.partBFineTune)) + "ct");
        }
        if (patch.partC.enabled) {
            const auto cLbl = auxLabel(patch.partC.bankName, patch.partC.sf2Path);
            parentBanks.addIfNotAlreadyThere(cLbl);
            partSummaries.add("Part C: " + cLbl + " (" + juce::String(patch.partC.bank) + ":" +
                              juce::String(patch.partC.preset) + ")");
            tuneSummaries.add("C: " + juce::String(juce::roundToInt(patch.partC.coarseTune)) + "st/" +
                              juce::String(juce::roundToInt(patch.partC.fineTune)) + "ct");
        }
        if (patch.partD.enabled) {
            const auto dLbl = auxLabel(patch.partD.bankName, patch.partD.sf2Path);
            parentBanks.addIfNotAlreadyThere(dLbl);
            partSummaries.add("Part D: " + dLbl + " (" + juce::String(patch.partD.bank) + ":" +
                              juce::String(patch.partD.preset) + ")");
            tuneSummaries.add("D: " + juce::String(juce::roundToInt(patch.partD.coarseTune)) + "st/" +
                              juce::String(juce::roundToInt(patch.partD.fineTune)) + "ct");
        }

        const int numParts = patch.activePartCount();
        const auto joinedBanks = parentBanks.joinIntoString(" + ");

        SoundInstrument inst;
        inst.id = kUserPatchIdPrefix + patch.id;
        inst.name = patch.name;
        inst.description = patch.description;
        inst.format = "sf2";
        inst.category = soundCategoryFromToken(patch.categoryToken);
        inst.artworkId = artworkForCategory(inst.category);
        inst.hardware = numParts > 1 ? ("USER " + juce::String(numParts) + "-PART") : "USER PATCH";
        inst.bankIndex = patch.bank;
        inst.presetIndex = patch.preset;
        inst.subToneName = joinedBanks;
        inst.attribution.mediaTitle = partSummaries[0];
        if (partSummaries.size() > 1) {
            juce::StringArray extraParts;
            for (int i = 1; i < partSummaries.size(); ++i)
                extraParts.add(partSummaries[i]);
            inst.attribution.author = extraParts.joinIntoString("  |  ");
            inst.attribution.source = juce::String(numParts) + "-Layer Patch " + dot() + " " + joinedBanks;
            inst.attribution.licenseTerms = tuneSummaries.joinIntoString("  |  ");
        } else {
            inst.attribution.source = "User Patch " + dot() + " " + bankLabel;
        }
        inst.tags.add("user patch");
        if (numParts > 1)
            inst.tags.add(juce::String(numParts) + "-part");
        inst.searchHaystack =
            (inst.name + " " + soundCategoryLabel(inst.category) + " user patch " + joinedBanks)
                .toLowerCase();
        userPatchesById[inst.id] = patch;
        userPatchInstruments.push_back(std::move(inst));
    }

    // Instruments that are installed but not part of the bundled catalog are
    // user imports; surface them alongside the curated set.
    importedInstruments.clear();
    auto& catalog = SoundLibraryCatalog::getInstance();
    for (const auto& record : store.installed()) {
        if (catalog.findById(record.id) != nullptr)
            continue;

        SoundInstrument inst;
        inst.id = record.id;
        inst.name = record.name;
        inst.format = record.format;
        inst.category = soundCategoryFromToken(record.categoryToken);
        inst.artworkId = artworkForCategory(inst.category);
        inst.hardware = "LOCAL";
        inst.tags.add("imported");
        inst.subToneName = record.name;
        inst.attribution.source = record.attribution.source;
        inst.attribution.author = record.attribution.author;
        inst.attribution.license = record.attribution.license;
        inst.attribution.licenseTerms = record.attribution.licenseTerms;
        inst.attribution.sourceUrl = record.attribution.sourceUrl;
        inst.attribution.mediaTitle = record.attribution.mediaTitle;
        inst.searchHaystack =
            (inst.name + " " + soundCategoryLabel(inst.category) + " " + inst.attribution.source +
             " imported local disk")
                .toLowerCase();
        importedInstruments.push_back(std::move(inst));
    }

    rebuildVisibleList();
}

void SoundLibraryBrowser::rebuildVisibleList() {
    auto& catalog = SoundLibraryCatalog::getInstance();
    auto& store = SoundLibraryStore::getInstance();
    auto& manager = SoundLibraryDownloadManager::getInstance();

    std::vector<SoundCategory> categories;
    if (selectedCategory >= 0 && selectedCategory < (int)SoundCategory::Count)
        categories.push_back((SoundCategory)selectedCategory);

    if (!showingCloud()) {
        auto matchesLocalExtra = [&categories, this](const SoundInstrument& extra) {
            if (!categories.empty() &&
                std::find(categories.begin(), categories.end(), extra.category) == categories.end())
                return false;
            return SoundLibraryCatalog::fuzzyScore(extra.searchHaystack, search.getText()) > 0;
        };

        if (localFilter == LocalFilter::UserPatches) {
            visibleInstruments.clear();
            for (const auto& patchInst : userPatchInstruments) {
                if (matchesLocalExtra(patchInst))
                    visibleInstruments.push_back(&patchInst);
            }
        } else {
            auto downloaded = [&store](const SoundInstrument& inst) { return store.isInstalled(inst.id); };
            visibleInstruments.clear();

            for (const auto& patchInst : userPatchInstruments) {
                if (matchesLocalExtra(patchInst))
                    visibleInstruments.push_back(&patchInst);
            }

            auto catalogMatches =
                catalog.query(categories, search.getText(), downloaded, SoundCacheFilter::DownloadedOnly);
            visibleInstruments.insert(visibleInstruments.end(),
                                      catalogMatches.begin(), catalogMatches.end());

            for (const auto& extra : importedInstruments) {
                if (matchesLocalExtra(extra))
                    visibleInstruments.push_back(&extra);
            }

            if (localFilter == LocalFilter::FavoritesOnly) {
                visibleInstruments.erase(
                    std::remove_if(visibleInstruments.begin(), visibleInstruments.end(),
                                   [this](const SoundInstrument* inst) {
                                       return inst == nullptr || !favorites.isFavorite(inst->id);
                                   }),
                    visibleInstruments.end());
            }
        }
    } else {
        if (kCuratedThreePackCloudOnly) {
            // Always show all 3 curated packs in Download Sounds: uninstalled packs
            // offer DOWNLOAD; installed packs offer PLAY and DELETE right on the card.
            visibleInstruments =
                catalog.query(categories, search.getText(), nullptr, SoundCacheFilter::All);
            visibleInstruments.erase(
                std::remove_if(visibleInstruments.begin(), visibleInstruments.end(),
                               [](const SoundInstrument* inst) {
                                   return inst == nullptr || !isCuratedCloudPack(*inst);
                               }),
                visibleInstruments.end());
        } else {
            auto excludeFromCloud = [&store, &manager, this](const SoundInstrument& inst) {
                if (sessionCompletedCloudIds.count(inst.id) > 0 && store.isInstalled(inst.id))
                    return false;
                return store.isInstalled(inst.id) && !manager.isBusy(inst.id);
            };
            visibleInstruments =
                catalog.query(categories, search.getText(), excludeFromCloud, SoundCacheFilter::CloudOnly);

            visibleInstruments.erase(
                std::remove_if(visibleInstruments.begin(), visibleInstruments.end(),
                               [](const SoundInstrument* inst) {
                                   return inst == nullptr || !isCuratedCloudPack(*inst);
                               }),
                visibleInstruments.end());

            if (cloudSourceFilter != CloudSourceFilter::AllCloud) {
                visibleInstruments.erase(
                    std::remove_if(visibleInstruments.begin(), visibleInstruments.end(),
                                   [this](const SoundInstrument* inst) {
                                       if (inst == nullptr)
                                           return true;
                                       if (showRolandCloudCatalog()) {
                                           if (cloudSourceFilter == CloudSourceFilter::RolandSSeries)
                                               return !inst->isRolandDisk();
                                           if (cloudSourceFilter == CloudSourceFilter::LargeSoundFonts)
                                               return !inst->isSoundFont();
                                       } else {
                                           const bool isBigGm = inst->expectedBytes >= 200LL * 1024LL * 1024LL &&
                                                                inst->tags.contains("gm");
                                           if (cloudSourceFilter == CloudSourceFilter::RolandSSeries)
                                               return !isBigGm;
                                           if (cloudSourceFilter == CloudSourceFilter::LargeSoundFonts)
                                               return isBigGm;
                                       }
                                       return false;
                                   }),
                    visibleInstruments.end());
            }
        }
    }

    applySort();

    updateCategoryCounts();

    if (grid != nullptr) {
        grid->layOutCards(viewport.getWidth() > 0 ? viewport.getMaximumVisibleWidth()
                                                  : juce::jmax(320, getWidth() - 120));
        grid->repaint();
    }
    repaint();
}

juce::String SoundLibraryBrowser::categoryChipLabel(int chipIndex) const {
    if (chipIndex == 0)
        return TR("ALL") + " (" + juce::String(totalCategoryCount) + ")";
    const int c = chipIndex - 1;
    if (c < 0 || c >= (int)SoundCategory::Count)
        return {};
    const int n = categoryCounts[(std::size_t)c];
    auto base = TR(soundCategoryLabel(static_cast<SoundCategory>(c)));
    return n > 0 ? (base + " (" + juce::String(n) + ")") : base;
}

void SoundLibraryBrowser::updateCategoryCounts() {
    categoryCounts.fill(0);
    totalCategoryCount = 0;

    auto& store = SoundLibraryStore::getInstance();
    auto& catalog = SoundLibraryCatalog::getInstance();
    auto& manager = SoundLibraryDownloadManager::getInstance();
    const std::vector<SoundCategory> allCats;
    const auto q = search.getText();

    auto countItem = [this](const SoundInstrument& inst) {
        const int idx = static_cast<int>(inst.category);
        if (idx >= 0 && idx < (int)SoundCategory::Count)
            ++categoryCounts[(std::size_t)idx];
        ++totalCategoryCount;
    };

    if (!showingCloud()) {
        auto matchesSearch = [&q](const SoundInstrument& inst) {
            return SoundLibraryCatalog::fuzzyScore(inst.searchHaystack, q) > 0;
        };
        if (localFilter == LocalFilter::UserPatches) {
            for (const auto& p : userPatchInstruments)
                if (matchesSearch(p))
                    countItem(p);
        } else {
            auto downloaded = [&store](const SoundInstrument& inst) { return store.isInstalled(inst.id); };
            for (const auto* inst : catalog.query(allCats, q, downloaded, SoundCacheFilter::DownloadedOnly))
                if (inst && (localFilter != LocalFilter::FavoritesOnly || favorites.isFavorite(inst->id)))
                    countItem(*inst);
            for (const auto& extra : importedInstruments)
                if (matchesSearch(extra) && (localFilter != LocalFilter::FavoritesOnly || favorites.isFavorite(extra.id)))
                    countItem(extra);
            for (const auto& p : userPatchInstruments)
                if (matchesSearch(p) && (localFilter != LocalFilter::FavoritesOnly || favorites.isFavorite(p.id)))
                    countItem(p);
        }
    } else {
        if (kCuratedThreePackCloudOnly) {
            for (const auto* inst : catalog.query(allCats, q, nullptr, SoundCacheFilter::All)) {
                if (inst != nullptr && isCuratedCloudPack(*inst))
                    countItem(*inst);
            }
        } else {
            auto excludeFromCloud = [&store, &manager, this](const SoundInstrument& inst) {
                if (sessionCompletedCloudIds.count(inst.id) > 0 && store.isInstalled(inst.id))
                    return false;
                return store.isInstalled(inst.id) && !manager.isBusy(inst.id);
            };
            for (const auto* inst : catalog.query(allCats, q, excludeFromCloud, SoundCacheFilter::CloudOnly)) {
                if (inst != nullptr && isCuratedCloudPack(*inst))
                    countItem(*inst);
            }
        }
    }
}

void SoundLibraryBrowser::applySort() {
    std::map<juce::String, juce::int64> installedBytesById;
    if (sortMode == SortMode::Installed || sortMode == SortMode::Size) {
        for (const auto& record : SoundLibraryStore::getInstance().installed())
            installedBytesById[record.id] = record.bytes;
    }

    auto compareName = [](const SoundInstrument* a, const SoundInstrument* b) {
        const int cmp = a->name.compareIgnoreCase(b->name);
        return cmp != 0 ? cmp < 0 : a->id < b->id;
    };

    std::stable_sort(visibleInstruments.begin(), visibleInstruments.end(),
                     [this, &installedBytesById, &compareName](const SoundInstrument* a,
                                                               const SoundInstrument* b) {
                         if (a == nullptr || b == nullptr)
                             return a != nullptr;

                         if (!showingCloud() && sortMode == SortMode::Name) {
                             const bool aFanfareGrand = a->name.equalsIgnoreCase("Fanfare Grand (Chateau Piano)");
                             const bool bFanfareGrand = b->name.equalsIgnoreCase("Fanfare Grand (Chateau Piano)");
                             if (aFanfareGrand != bFanfareGrand)
                                 return aFanfareGrand;
                             const int ca = static_cast<int>(a->category);
                             const int cb = static_cast<int>(b->category);
                             if (ca != cb)
                                 return ca < cb;
                         }

                         if (showingCloud() && kCuratedThreePackCloudOnly && sortMode == SortMode::Name) {
                             const int ra = curatedPackSortRank(a->id);
                             const int rb = curatedPackSortRank(b->id);
                             if (ra != rb)
                                 return ra < rb;
                         }

                         switch (sortMode) {
                             case SortMode::Installed: {
                                 const bool aInst = installedBytesById.count(a->id) > 0;
                                 const bool bInst = installedBytesById.count(b->id) > 0;
                                 if (aInst != bInst)
                                     return aInst;
                                 return compareName(a, b);
                             }
                             case SortMode::Size: {
                                 const auto aIt = installedBytesById.find(a->id);
                                 const auto bIt = installedBytesById.find(b->id);
                                 const juce::int64 aBytes =
                                     aIt != installedBytesById.end() ? aIt->second : a->expectedBytes;
                                 const juce::int64 bBytes =
                                     bIt != installedBytesById.end() ? bIt->second : b->expectedBytes;
                                 if (aBytes != bBytes)
                                     return aBytes > bBytes;
                                 return compareName(a, b);
                             }
                             case SortMode::Hardware: {
                                 const bool aHasHw = a->hardware.isNotEmpty();
                                 const bool bHasHw = b->hardware.isNotEmpty();
                                 if (aHasHw != bHasHw)
                                     return aHasHw;
                                 const int hwCmp = a->hardware.compareIgnoreCase(b->hardware);
                                 if (hwCmp != 0)
                                     return hwCmp < 0;
                                 return compareName(a, b);
                             }
                             case SortMode::Name:
                             case SortMode::Count:
                             default:
                                 return compareName(a, b);
                         }
                     });
}

SoundLibraryBrowser::CardState SoundLibraryBrowser::stateFor(const SoundInstrument& inst) const {
    CardState state;

    if (isUserPatchId(inst.id)) {
        state.installed = true;
        state.favorite = favorites.isFavorite(inst.id);
        const auto it = userPatchesById.find(inst.id);
        if (it != userPatchesById.end()) {
            const auto& patch = it->second;
            state.active = activeInstrumentId.isNotEmpty() &&
                           (activeInstrumentId == inst.id || activeInstrumentId == patch.id);
            state.detail = state.active
                               ? juce::String("Loaded in the engine")
                               : ("User patch " + dot() + " Bank " + juce::String(patch.bank) +
                                  " Preset " + juce::String(patch.preset));
        } else {
            state.active = activeInstrumentId.isNotEmpty() && activeInstrumentId == inst.id;
            state.detail = "User patch";
        }
        return state;
    }

    auto& store = SoundLibraryStore::getInstance();
    auto& manager = SoundLibraryDownloadManager::getInstance();

    state.installed = store.isInstalled(inst.id);
    state.active = activeInstrumentId.isNotEmpty() && activeInstrumentId == inst.id;
    state.playReady = showingCloud() && state.installed;
    state.unavailable = inst.isUnavailable() && !state.installed;
    state.favorite = favorites.isFavorite(inst.id);

    const auto snapshot = manager.snapshot(inst.id);
    if (snapshot.isActive()) {
        state.busy = true;
        state.progress = snapshot.fraction;
        state.detail = snapshot.detail.isNotEmpty() ? snapshot.detail : "Working";
        switch (snapshot.stage) {
            case SoundDownloadStage::Queued: state.shortLabel = "QUEUED"; break;
            case SoundDownloadStage::Transferring:
                state.shortLabel = snapshot.fraction > 0.0f
                                       ? juce::String(juce::roundToInt(snapshot.fraction * 100.0f)) + "%"
                                       : juce::String("CONNECTING");
                break;
            case SoundDownloadStage::Verifying: state.shortLabel = "VERIFYING"; break;
            case SoundDownloadStage::Extracting: state.shortLabel = "INSTALLING"; break;
            default: state.shortLabel = "WORKING"; break;
        }
        if (snapshot.bytesTotal > 0 && snapshot.stage == SoundDownloadStage::Transferring)
            state.detail = formatBytes(snapshot.bytesDone) + " of " + formatBytes(snapshot.bytesTotal) +
                           " " + dot() + " " + snapshot.detail;
    } else if (snapshot.stage == SoundDownloadStage::Failed) {
        state.failed = true;
        state.error = snapshot.error.isNotEmpty() ? snapshot.error : "Transfer failed";
        state.detail = "Failed - click RETRY";
    } else if (snapshot.stage == SoundDownloadStage::Cancelled) {
        const auto pausedBytes = manager.pausedPartBytes(inst.id);
        if (pausedBytes > 0) {
            state.paused = true;
            state.progress = snapshot.fraction;
            state.detail = snapshot.detail.isNotEmpty()
                               ? (snapshot.detail + " " + dot() + " " + formatBytes(pausedBytes) + " saved")
                               : ("Paused " + dot() + " " + formatBytes(pausedBytes) + " saved");
        } else {
            state.detail = "Cancelled";
        }
    }

    if (state.installed) {
        if (const auto record = store.findInstalled(inst.id)) {
            state.bytes = record->bytes;
            state.sharedBank = record->sharedBank;
            state.detail = "Ready " + dot() + " " + formatBytes(record->bytes) +
                           (record->sharedBank ? " " + dot() + " shared bank" : juce::String());
        }
        if (state.active)
            state.detail = "Loaded in the engine";
    } else if (!state.busy && !state.failed && state.detail.isEmpty()) {
        state.detail = state.unavailable ? juce::String("No public mirror yet")
                       : inst.expectedBytes > 0 ? formatBytes(inst.expectedBytes) + " download"
                                                : juce::String("Not downloaded");
    }

    return state;
}

//==============================================================================
void SoundLibraryBrowser::paint(juce::Graphics& g) {
    if (mode == Mode::EmbeddedLocal) {
        g.setColour(ThemeManager::get(Theme::Role::panel));
        g.fillRect(panelBounds);
        g.setColour(ThemeManager::get(Theme::Role::hairline));
        g.fillRect(panelBounds.getX(), panelBounds.getY(), panelBounds.getWidth(), 1);
    } else if (mode == Mode::CloudCatalog) {
        g.fillAll(ThemeManager::get(Theme::Role::panel));
    } else {
        // ModalFrame paints the scrim, the panel face and the outer bezel.
        ModalFrame::paintOverlayScrimAndPanel(g, getLocalBounds(), panelBounds, {}, 0, true);

        // Soft vignette inside the panel for depth.
        const auto inner = panelBounds.toFloat().reduced(4.0f);
        juce::ColourGradient vignette(juce::Colours::transparentBlack, inner.getCentreX(),
                                      inner.getY(), juce::Colours::black.withAlpha(
                                                        ThemeManager::getInstance().active().dark
                                                            ? 0.22f
                                                            : 0.05f),
                                      inner.getCentreX(), inner.getBottom(), false);
        g.setGradientFill(vignette);
        g.fillRoundedRectangle(inner, 5.0f);
    }

    if (mode == Mode::EmbeddedLocal)
        paintEmbeddedTopBar(g);
    else
        paintHeader(g);

    if (!showingQueueView && ThemeManager::getInstance().active().dark) {
        const auto vpArea = viewport.getBounds();
        const auto& crowd = quadraCrowdBackdrop();
        if (!vpArea.isEmpty() && crowd.isValid()) {
            juce::Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(vpArea);
            const auto vpF = vpArea.toFloat();
            g.setOpacity(0.22f);
            g.drawImage(crowd, vpF,
                        juce::RectanglePlacement::fillDestination | juce::RectanglePlacement::yBottom);
            g.setOpacity(1.0f);
            const auto basePanel = ThemeManager::get(Theme::Role::panel);
            juce::ColourGradient topFade(basePanel.withAlpha(0.95f), vpF.getCentreX(), vpF.getY(),
                                         basePanel.withAlpha(0.28f), vpF.getCentreX(),
                                         vpF.getY() + vpF.getHeight() * 0.56f, false);
            g.setGradientFill(topFade);
            g.fillRect(vpF);
            juce::ColourGradient bottomVignette(juce::Colours::transparentBlack, vpF.getCentreX(),
                                                vpF.getY() + vpF.getHeight() * 0.68f,
                                                basePanel.withAlpha(0.84f), vpF.getCentreX(),
                                                vpF.getBottom(), false);
            g.setGradientFill(bottomVignette);
            g.fillRect(vpF);
        }
    }

    if (mode == Mode::CloudCatalog && !cloudBannerBounds.isEmpty()) {
        const auto accent = ThemeManager::get(Theme::Role::accent);
        const auto textDim = ThemeManager::get(Theme::Role::textDim);
        g.setColour(accent.withAlpha(0.10f));
        g.fillRect(cloudBannerBounds);
        g.setColour(ThemeManager::get(Theme::Role::hairline));
        g.fillRect(cloudBannerBounds.getX(), cloudBannerBounds.getBottom() - 1,
                   cloudBannerBounds.getWidth(), 1);
        g.setColour(textDim);
        g.setFont(BoutiqueLookAndFeel::uiFont(11.0f));
        g.drawText("Downloads are saved permanently in your local library for offline use, and can "
                   "be deleted anytime to free disk space.",
                   cloudBannerBounds.reduced(18, 0), juce::Justification::centredLeft, true);
    }

    paintToolbar(g);
    paintFooter(g);
}

void SoundLibraryBrowser::layoutHeader() {
    if (mode == Mode::EmbeddedLocal) {
        closeBounds = {};
        folderBounds = {};
        importBounds = {};
        getMoreBounds = {};
        return;
    }
    auto area = headerBounds.reduced(18, 0);
    area.removeFromLeft(360);
    closeBounds = area.removeFromRight(28).withSizeKeepingCentre(28, 28);
    area.removeFromRight(10);
    folderBounds = area.removeFromRight(122).withSizeKeepingCentre(122, 26);
    if (mode == Mode::LocalLibrary) {
        area.removeFromRight(8);
        importBounds = area.removeFromRight(138).withSizeKeepingCentre(138, 26);
        area.removeFromRight(8);
        getMoreBounds = area.removeFromRight(164).withSizeKeepingCentre(164, 26);
    } else {
        importBounds = {};
        getMoreBounds = {};
    }
}

void SoundLibraryBrowser::paintHeader(juce::Graphics& g) {
    auto area = headerBounds.reduced(18, 0);
    const bool dark = ThemeManager::getInstance().active().dark;
    const auto accent = ThemeManager::get(Theme::Role::accent);
    const auto text = ThemeManager::get(Theme::Role::text);
    const auto faint = ThemeManager::get(Theme::Role::textFaint);

    // Title block: small accent tick + engraved wordmark.
    auto titleArea = area.removeFromLeft(360);
    g.setColour(accent);
    g.fillRoundedRectangle(juce::Rectangle<float>(titleArea.getX(), titleArea.getCentreY() - 9.0f, 3.0f,
                                                  18.0f),
                           1.5f);
    titleArea.removeFromLeft(12);

    g.setColour(text);
    g.setFont(BoutiqueLookAndFeel::condensedFont(19.0f, 0.14f));
    auto line = titleArea.removeFromTop(titleArea.getHeight() / 2 + 2);
    g.drawText(mode == Mode::LocalLibrary ? "MY SOUND LIBRARY" : TR_ID("q:dl_sounds", "DOWNLOAD SOUNDS"), line,
               juce::Justification::bottomLeft, false);

    auto& store = SoundLibraryStore::getInstance();
    auto& catalog = SoundLibraryCatalog::getInstance();
    const int cached = store.installedCount();
    int cloudRemaining = 0;
    for (const auto& inst : catalog.instruments())
        if (!store.isInstalled(inst.id))
            ++cloudRemaining;

    g.setColour(faint);
    g.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
    if (mode == Mode::LocalLibrary) {
        g.drawText(juce::String(cached) + " LOCAL " + dot() + " " + juce::String(cloudRemaining) +
                       " AVAILABLE IN CLOUD  " + dot() + "  CATALOG v" + catalog.version(),
                   titleArea, juce::Justification::topLeft, false);
    } else {
        g.drawText(juce::String(cloudRemaining) + " NOT YET DOWNLOADED " + dot() +
                       " S-SERIES & TRACKED .SF2 BANKS  " + dot() + "  CATALOG v" +
                       catalog.version(),
                   titleArea, juce::Justification::topLeft, false);
    }

    // Right-hand actions (hit-rects are computed in layoutHeader()).
    if (mode == Mode::LocalLibrary && !getMoreBounds.isEmpty()) {
        const auto rect = getMoreBounds.toFloat();
        g.setColour(hoverGetMore ? accent.brighter(0.15f) : accent);
        g.fillRoundedRectangle(rect, 4.0f);
        g.setColour(ThemeManager::get(Theme::Role::textOnAccent));
        g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.10f));
        g.drawText(TR_ID("drawtext:936d9207", "DOWNLOAD SOUNDS..."), getMoreBounds, juce::Justification::centred, false);
    }
    if (!importBounds.isEmpty())
        paintGhostButton(g, importBounds, "IMPORT .SF2 / DISK", hoverImport, false);
    paintGhostButton(g, folderBounds, "OPEN FOLDER", hoverFolder, false);
    paintGhostButton(g, closeBounds, {}, hoverClose, true);

    // Header hairline.
    g.setColour(dark ? juce::Colour(0xFF0A0A0A) : ThemeManager::get(Theme::Role::borderStrong));
    g.fillRect(panelBounds.getX() + 4, headerBounds.getBottom() - 1, panelBounds.getWidth() - 8, 1);
}

void SoundLibraryBrowser::paintEmbeddedTopBar(juce::Graphics& g) {
    if (embeddedBarBounds.isEmpty())
        return;

    const auto accent = ThemeManager::get(Theme::Role::accent);
    const auto text = ThemeManager::get(Theme::Role::text);
    const auto faint = ThemeManager::get(Theme::Role::textFaint);
    const auto textDim = ThemeManager::get(Theme::Role::textDim);

    g.setColour(ThemeManager::get(Theme::Role::hairline));
    g.fillRect(embeddedBarBounds.getX(), embeddedBarBounds.getBottom() - 1,
               embeddedBarBounds.getWidth(), 1);

    const auto pillBounds =
        viewToggleLocalBounds.getUnion(viewToggleCloudBounds).getUnion(viewToggleQueueBounds);
    g.setColour(ThemeManager::get(Theme::Role::sunken));
    g.fillRoundedRectangle(pillBounds.toFloat(), 5.0f);
    g.setColour(ThemeManager::get(Theme::Role::border));
    g.drawRoundedRectangle(pillBounds.toFloat().reduced(0.5f), 5.0f, 1.0f);

    auto paintTab = [&](juce::Rectangle<int> bounds, const juce::String& label, bool selected,
                        bool hovered) {
        const auto r = bounds.toFloat().reduced(2.0f);
        if (selected) {
            g.setColour(accent);
            g.fillRoundedRectangle(r, 3.5f);
            g.setColour(ThemeManager::get(Theme::Role::textOnAccent));
        } else {
            if (hovered) {
                g.setColour(ThemeManager::get(Theme::Role::hairline));
                g.fillRoundedRectangle(r, 3.5f);
            }
            g.setColour(hovered ? text : textDim);
        }
        g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.08f));
        g.drawText(label, bounds, juce::Justification::centred, false);
    };

    const int activeTransfers = SoundLibraryDownloadManager::getInstance().activeCount();
    const juce::String queueLabel =
        activeTransfers > 0 ? (TR("Queue") + " (" + juce::String(activeTransfers) + ")") : TR("Queue");

    paintTab(viewToggleLocalBounds, TR_ID("q:my_lib", "MY LIBRARY"), !showingQueueView && !embeddedCloudView,
             hoverViewToggle == 0);
    paintTab(viewToggleCloudBounds, TR_ID("q:dl_sounds", "DOWNLOAD SOUNDS"), !showingQueueView && embeddedCloudView,
             hoverViewToggle == 1);
    paintTab(viewToggleQueueBounds, queueLabel, showingQueueView, hoverViewToggle == 2);

    auto statusArea = embeddedBarBounds.reduced(18, 0).withTrimmedLeft(pillBounds.getWidth() + 16);
    if (panelBounds.getWidth() >= 560 && statusArea.getWidth() > 160) {
        auto& store = SoundLibraryStore::getInstance();
        auto& catalog = SoundLibraryCatalog::getInstance();
        const int cached = store.installedCount();
        int cloudTotal = 0;
        int cloudRemaining = 0;
        for (const auto& inst : catalog.instruments()) {
            if (!isCuratedCloudPack(inst))
                continue;
            ++cloudTotal;
            if (!store.isInstalled(inst.id))
                ++cloudRemaining;
        }

        juce::String summary;
        if (showingQueueView) {
            summary = activeTransfers > 0
                          ? (juce::String(activeTransfers) + " " +
                             TR(activeTransfers == 1 ? "TRANSFER IN PROGRESS" : "TRANSFERS IN PROGRESS"))
                          : TR_ID("q:dl_queue", "DOWNLOAD QUEUE");
        } else if (embeddedCloudView) {
            if (kCuratedThreePackCloudOnly) {
                const int installedPacks = cloudTotal - cloudRemaining;
                summary = juce::String(cloudTotal) + " " + TR("COMMUNITY PACKS") + " " + dot() + " " +
                          juce::String(installedPacks) + " " + TR("INSTALLED") + " " + dot() +
                          " " + TR("MIX & LAYER UP TO 4 PARTS IN QUADRA");
            } else {
                summary = juce::String(cloudRemaining) + " " + TR("AVAILABLE TO DOWNLOAD") + " " + dot() +
                          " " + TR("MIX & LAYER UP TO 4 PARTS IN QUADRA");
            }
        } else {
            summary = juce::String(cached) + " " + TR("INSTALLED") + " " + dot() + " " +
                      juce::String((int)userPatchInstruments.size()) + " " + TR("USER PATCHES") + " " + dot() +
                      " " + juce::String(cloudRemaining) + " " + TR("TO DOWNLOAD");
        }

        g.setColour(faint);
        g.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
        g.drawText(ellipsised(g, summary, (float)statusArea.getWidth()), statusArea,
                   juce::Justification::centredRight, false);
    }
}

void SoundLibraryBrowser::paintToolbar(juce::Graphics& g) {
    const auto accent = ThemeManager::get(Theme::Role::accent);
    const auto faint = ThemeManager::get(Theme::Role::textFaint);
    const auto textDim = ThemeManager::get(Theme::Role::textDim);

    // Category chips (row-wrapped during resized()).
    for (int i = 0; i < (int)chipBounds.size(); ++i) {
        const bool selected = (i == 0 && selectedCategory < 0) ||
                              (i > 0 && selectedCategory == i - 1);
        const auto tint = i == 0 ? accent : categoryTint((SoundCategory)(i - 1));
        paintChip(g, chipBounds[(size_t)i], categoryChipLabel(i), selected, hoverChip == i, tint);
    }

    // Mode-specific filter segment.
    static const char* localNames[kLocalFilterCount] = {"USER PATCHES", "ALL LOCAL", "FAVORITES"};
    static const char* cloudNamesRoland[kCloudFilterCount] = {"ALL CLOUD", "ROLAND S-SERIES",
                                                              "LARGE .SF2 BANKS"};
    static const char* cloudNamesSf2[kCloudFilterCount] = {"ALL CLOUD", "FULL GM BANKS",
                                                           "PIANOS & CD BANKS"};
    const char* const* cloudNames = showRolandCloudCatalog() ? cloudNamesRoland : cloudNamesSf2;
    const bool isCloud = showingCloud();
    const bool hideCloudSubFilter = isCloud && kCuratedThreePackCloudOnly && !showRolandCloudCatalog();
    const int segCount = hideCloudSubFilter ? 0 : (isCloud ? kCloudFilterCount : kLocalFilterCount);
    const int selectedIdx =
        isCloud ? static_cast<int>(cloudSourceFilter) : static_cast<int>(localFilter);

    if ((int)filterBounds.size() == segCount && segCount > 0) {
        auto segment = filterBounds[0].getUnion(filterBounds[(size_t)(segCount - 1)]);
        g.setColour(ThemeManager::get(Theme::Role::sunken));
        g.fillRoundedRectangle(segment.toFloat(), 4.0f);
        g.setColour(ThemeManager::get(Theme::Role::border));
        g.drawRoundedRectangle(segment.toFloat().reduced(0.5f), 4.0f, 1.0f);

        for (int i = 0; i < segCount; ++i) {
            const bool selected = selectedIdx == i;
            const auto segTint = (!isCloud && i == static_cast<int>(LocalFilter::FavoritesOnly))
                                     ? ThemeManager::get(Theme::Role::warn)
                                     : accent;
            if (selected) {
                g.setColour(segTint.withAlpha(0.24f));
                g.fillRoundedRectangle(filterBounds[(size_t)i].toFloat().reduced(2.0f), 3.0f);
            } else if (hoverFilter == i) {
                g.setColour(ThemeManager::get(Theme::Role::hairline));
                g.fillRoundedRectangle(filterBounds[(size_t)i].toFloat().reduced(2.0f), 3.0f);
            }
            g.setColour(selected ? ThemeManager::get(Theme::Role::text) : faint);
            g.setFont(BoutiqueLookAndFeel::condensedFont(9.0f, 0.08f));
            const char* segLabel = isCloud ? cloudNames[i] : localNames[i];
            g.drawText(TR(segLabel), filterBounds[(size_t)i], juce::Justification::centred, false);
        }
    }

    paintSortButton(g);
    if (hasSearchText())
        paintSearchClearButton(g);

    // Result counter beside the search field, clamped so it never overlaps toolbar controls.
    {
        const int countLeft =
            (hasSearchText() ? searchClearBounds.getRight() : search.getRight()) + 12;
        const int rightLimit =
            (sortBounds.getWidth() > 0
                 ? sortBounds.getX()
                 : (filterBounds.empty() ? toolbarBounds.getRight() : filterBounds[0].getX())) -
            10;
        const int countWidth = rightLimit - countLeft;
        if (countWidth >= kMinMatchCountWidth) {
            auto countArea = search.getBounds().withX(countLeft).withWidth(countWidth);
            g.setColour(textDim);
            g.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
            const juce::String matchText =
                juce::String((int)visibleInstruments.size()) + " " +
                TR(visibleInstruments.size() == 1 ? "MATCH" : "MATCHES");
            g.drawText(ellipsised(g, matchText, (float)countArea.getWidth()), countArea,
                       juce::Justification::centredLeft, false);
        }
    }
}

void SoundLibraryBrowser::paintFooter(juce::Graphics& g) {
    const auto faint = ThemeManager::get(Theme::Role::textFaint);
    const auto accent = ThemeManager::get(Theme::Role::accent);
    auto area = footerBounds.reduced(18, 0);

    g.setColour(ThemeManager::get(Theme::Role::hairline));
    g.fillRect(footerBounds.getX() + 18, footerBounds.getY(), footerBounds.getWidth() - 36, 1);

    // Purge-cache ghost button (right edge) + library usage readout.
    paintGhostButton(g, purgeBounds, TR("PURGE CACHE"), hoverPurge, false);

    juce::int64 installedBytes = 0;
    int patchCount = 0;
    for (const auto& record : SoundLibraryStore::getInstance().installed()) {
        installedBytes += record.bytes;
        ++patchCount;
    }

    auto left = area.removeFromLeft(area.getWidth() / 2);
    g.setColour(hoverLibraryLabel ? accent : faint);
    g.setFont(BoutiqueLookAndFeel::monoFont(9.0f));
    juce::String leftText = TR("LIBRARY") + "  " + SoundLibraryStore::getInstance().libraryRoot().getFullPathName();
    if (patchCount > 0) {
        leftText << "   " << dot() << "  " << patchCount << " "
                 << TR(patchCount == 1 ? "PATCH" : "PATCHES") << "  " << dot() << "  "
                 << formatBytes(installedBytes);
        if (cachedArchiveBytes > 0)
            leftText << "  " << dot() << "  " << formatBytes(cachedArchiveBytes) << " " << TR("CACHED");
    }
    leftText << "   " << dot() << "  " << TR("click to change location");
    const auto renderedLeft = ellipsised(g, leftText, (float)left.getWidth());
    g.drawText(renderedLeft, left, juce::Justification::centredLeft, false);
    if (hoverLibraryLabel) {
        const float textW =
            juce::jmin((float)left.getWidth(), g.getCurrentFont().getStringWidthFloat(renderedLeft));
        g.setColour(accent.withAlpha(0.65f));
        g.drawHorizontalLine(left.getBottom() - 7, (float)left.getX(), (float)left.getX() + textW);
    }

    if (toastText.isNotEmpty()) {
        g.setColour(toastIsError ? ThemeManager::get(Theme::Role::danger) : accent);
        g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, true));
        auto toastArea = area.withTrimmedRight(purgeBounds.getWidth() + 8);
        g.drawText(ellipsised(g, toastText, (float)toastArea.getWidth()), toastArea,
                   juce::Justification::centredRight, false);
    } else {
        const int active = SoundLibraryDownloadManager::getInstance().activeCount();
        g.setColour(faint);
        g.setFont(BoutiqueLookAndFeel::monoFont(9.0f));
        auto statusArea = area.withTrimmedRight(purgeBounds.getWidth() + 8);
        juce::String status = juce::String((int)visibleInstruments.size()) + " SHOWN";
        if (active > 0)
            status << "  " << dot() << "  " << active << " TRANSFER" << (active == 1 ? "" : "S") << " RUNNING";
        g.drawText(status, statusArea, juce::Justification::centredRight, false);
    }
}

void SoundLibraryBrowser::paintChip(juce::Graphics& g, juce::Rectangle<int> r, const juce::String& text,
                                    bool selected, bool hovered, juce::Colour tint) const {
    const auto rect = r.toFloat();
    const bool dark = ThemeManager::getInstance().active().dark;

    if (selected) {
        g.setColour(tint.withAlpha(dark ? 0.22f : 0.16f));
        g.fillRoundedRectangle(rect, 4.0f);
        g.setColour(tint.withAlpha(0.75f));
        g.drawRoundedRectangle(rect.reduced(0.5f), 4.0f, 1.0f);
    } else {
        g.setColour(hovered ? ThemeManager::get(Theme::Role::raised)
                            : ThemeManager::get(Theme::Role::panelAlt).withAlpha(0.6f));
        g.fillRoundedRectangle(rect, 4.0f);
        g.setColour(ThemeManager::get(Theme::Role::border));
        g.drawRoundedRectangle(rect.reduced(0.5f), 4.0f, 1.0f);
    }

    g.setColour(selected ? tint.brighter(dark ? 0.25f : 0.0f)
                         : ThemeManager::get(Theme::Role::textDim));
    g.setFont(BoutiqueLookAndFeel::condensedFont(11.0f, 0.06f));
    g.drawText(text, r, juce::Justification::centred, false);
}

void SoundLibraryBrowser::paintGhostButton(juce::Graphics& g, juce::Rectangle<int> r,
                                           const juce::String& text, bool hovered,
                                           bool isClose) const {
    const auto rect = r.toFloat();
    const auto accent = ThemeManager::get(Theme::Role::accent);
    const auto border = ThemeManager::get(Theme::Role::border);
    const auto textCol = ThemeManager::get(Theme::Role::textDim);

    if (hovered) {
        g.setColour(ThemeManager::get(Theme::Role::raised));
        g.fillRoundedRectangle(rect, 4.0f);
    }
    g.setColour(hovered ? accent.withAlpha(0.7f) : border);
    g.drawRoundedRectangle(rect.reduced(0.5f), 4.0f, 1.0f);

    if (isClose) {
        // Drawn cross rather than a glyph font dependency.
        auto centre = rect.getCentre();
        const float arm = 4.5f;
        g.setColour(hovered ? accent : textCol);
        g.drawLine(centre.x - arm, centre.y - arm, centre.x + arm, centre.y + arm, 1.4f);
        g.drawLine(centre.x - arm, centre.y + arm, centre.x + arm, centre.y - arm, 1.4f);
        return;
    }

    g.setColour(hovered ? accent : textCol);
    g.setFont(BoutiqueLookAndFeel::condensedFont(10.5f, 0.10f));
    g.drawText(text, r, juce::Justification::centred, false);
}

void SoundLibraryBrowser::paintSortButton(juce::Graphics& g) const {
    if (sortBounds.isEmpty())
        return;

    const auto rect = sortBounds.toFloat();
    const auto accent = ThemeManager::get(Theme::Role::accent);
    const auto border = ThemeManager::get(Theme::Role::border);
    const auto textCol = ThemeManager::get(Theme::Role::textDim);

    g.setColour(hoverSort ? ThemeManager::get(Theme::Role::raised)
                          : ThemeManager::get(Theme::Role::sunken));
    g.fillRoundedRectangle(rect, 4.0f);
    g.setColour(hoverSort ? accent.withAlpha(0.7f) : border);
    g.drawRoundedRectangle(rect.reduced(0.5f), 4.0f, 1.0f);

    static const char* sortLabels[] = {"SORT: NAME", "SORT: INSTALLED", "SORT: SIZE",
                                       "SORT: HARDWARE"};
    const int idx = juce::jlimit(0, static_cast<int>(SortMode::Count) - 1,
                                 static_cast<int>(sortMode));

    auto inner = sortBounds.reduced(8, 0);
    auto chevronArea = inner.removeFromRight(10).withSizeKeepingCentre(8, 5).toFloat();
    g.setColour(hoverSort ? accent : textCol);
    g.setFont(BoutiqueLookAndFeel::condensedFont(9.5f, 0.08f));
    g.drawText(TR(sortLabels[idx]), inner, juce::Justification::centredLeft, false);

    g.strokePath(makeChevronDownPath(chevronArea), juce::PathStrokeType(1.3f));
}

void SoundLibraryBrowser::paintSearchClearButton(juce::Graphics& g) const {
    if (searchClearBounds.isEmpty())
        return;

    const auto rect = searchClearBounds.toFloat();
    const auto accent = ThemeManager::get(Theme::Role::accent);
    const auto border = ThemeManager::get(Theme::Role::border);
    const auto textCol = ThemeManager::get(Theme::Role::textDim);

    g.setColour(hoverSearchClear ? ThemeManager::get(Theme::Role::raised)
                                 : ThemeManager::get(Theme::Role::sunken));
    g.fillRoundedRectangle(rect, 4.0f);
    g.setColour(hoverSearchClear ? accent.withAlpha(0.7f) : border);
    g.drawRoundedRectangle(rect.reduced(0.5f), 4.0f, 1.0f);

    const auto centre = rect.getCentre();
    const float arm = 3.8f;
    g.setColour(hoverSearchClear ? accent : textCol);
    g.drawLine(centre.x - arm, centre.y - arm, centre.x + arm, centre.y + arm, 1.4f);
    g.drawLine(centre.x - arm, centre.y + arm, centre.x + arm, centre.y - arm, 1.4f);
}

//==============================================================================
void SoundLibraryBrowser::resized() {
    if (mode == Mode::CloudCatalog || mode == Mode::EmbeddedLocal) {
        panelBounds = getLocalBounds();
    } else {
        panelBounds = getLocalBounds().reduced(kPanelInset);
        if (panelBounds.getWidth() > kPanelMaxWidth)
            panelBounds = panelBounds.withSizeKeepingCentre(kPanelMaxWidth, panelBounds.getHeight());
    }

    auto content = (mode == Mode::CloudCatalog || mode == Mode::EmbeddedLocal)
                       ? panelBounds
                       : panelBounds.reduced(4);
    headerBounds = (mode == Mode::EmbeddedLocal) ? juce::Rectangle<int>()
                                                 : content.removeFromTop(kHeaderHeight);
    const bool narrowSidebar = (panelBounds.getWidth() < 560);
    const int sidePad = narrowSidebar ? 8 : 18;
    if (mode == Mode::EmbeddedLocal) {
        embeddedBarBounds = content.removeFromTop(kEmbeddedBarHeight);
        auto barLeft = embeddedBarBounds.reduced(sidePad, 0);
        const int wLocal = narrowSidebar ? 82 : kViewToggleLocalWidth;
        const int wCloud = narrowSidebar ? 112 : kViewToggleCloudWidth;
        const int wQueue = narrowSidebar ? 64 : kViewToggleQueueWidth;
        const int totalToggleWidth = wLocal + wCloud + wQueue;
        const int toggleW = juce::jmin(barLeft.getWidth(), totalToggleWidth);
        auto toggleArea = barLeft.removeFromLeft(toggleW)
                              .withSizeKeepingCentre(toggleW, kViewToggleHeight);
        viewToggleLocalBounds = toggleArea.removeFromLeft(wLocal);
        viewToggleCloudBounds = toggleArea.removeFromLeft(wCloud);
        viewToggleQueueBounds = toggleArea;
    } else {
        embeddedBarBounds = {};
        viewToggleLocalBounds = {};
        viewToggleCloudBounds = {};
        viewToggleQueueBounds = {};
    }
    if (mode == Mode::CloudCatalog)
        cloudBannerBounds = content.removeFromTop(kCloudBannerHeight);
    else
        cloudBannerBounds = {};
    footerBounds = content.removeFromBottom(kFooterHeight);
    auto footerRow = footerBounds;
    purgeBounds = footerRow.removeFromRight(kFooterPurgeWidth).reduced(0, 5).withTrimmedRight(6);
    const auto footerContent = footerBounds.reduced(18, 0);
    libraryLabelBounds = footerContent.withWidth(footerContent.getWidth() / 2);

    const auto bodyArea = content;
    if (showingQueueView) {
        toolbarBounds = {};
        chipBounds.clear();
        filterBounds.clear();
        sortBounds = {};
        searchClearBounds = {};
        search.setVisible(false);
        viewport.setVisible(false);
        if (queuePanel != nullptr) {
            queuePanel->setVisible(true);
            queuePanel->setBounds(bodyArea);
        }
        busyOverlay.setBounds(getLocalBounds());
        layoutHeader();
        return;
    }

    search.setVisible(true);
    viewport.setVisible(true);
    if (queuePanel != nullptr)
        queuePanel->setVisible(false);

    // --- category chips (wrap across as many rows as the width allows) -------
    auto chipsArea = content.reduced(sidePad, 0).withTrimmedTop(8);
    juce::StringArray labels;
    labels.add(categoryChipLabel(0));
    for (int i = 0; i < (int)SoundCategory::Count; ++i)
        labels.add(categoryChipLabel(i + 1));

    chipBounds.clear();
    const auto chipFont = BoutiqueLookAndFeel::condensedFont(narrowSidebar ? 10.0f : 11.0f, 0.06f);
    int x = chipsArea.getX();
    int y = chipsArea.getY();
    int rows = 1;
    for (int i = 0; i < labels.size(); ++i) {
        const int width = juce::roundToInt(chipFont.getStringWidthFloat(labels[i])) + (narrowSidebar ? 16 : 26);
        if (x + width > chipsArea.getRight() && x > chipsArea.getX()) {
            x = chipsArea.getX();
            y += kChipHeight + kChipGap;
            ++rows;
        }
        chipBounds.push_back({x, y, width, kChipHeight});
        x += width + kChipGap;
    }

    const int chipsHeight = rows * (kChipHeight + kChipGap);
    const int extraFilterRowH = narrowSidebar ? (kToolbarControlHeight + 6) : 0;
    const int toolbarHeight = 8 + chipsHeight + 6 + kChipHeight + extraFilterRowH + (narrowSidebar ? 12 : 28);
    toolbarBounds = content.removeFromTop(toolbarHeight);

    // --- search + sort + collection filter row -----------------------------
    auto row = toolbarBounds.reduced(sidePad, 0).withTrimmedTop(8 + chipsHeight + 6).withHeight(kChipHeight);

    const bool isCloud = showingCloud();
    const bool hideCloudSubFilter = isCloud && kCuratedThreePackCloudOnly && !showRolandCloudCatalog();
    const int segCount = hideCloudSubFilter ? 0 : (isCloud ? kCloudFilterCount : kLocalFilterCount);
    const int* segWidths = isCloud ? kCloudFilterWidths : kLocalFilterWidths;

    filterBounds.clear();
    if (narrowSidebar) {
        sortBounds = {};
        const int availableForSearch = juce::jmax(100, row.getWidth() - kSearchClearWidth - kSearchClearGap);
        auto searchRect = row.removeFromLeft(availableForSearch)
                              .withSizeKeepingCentre(availableForSearch, kSearchFieldHeight);
        search.setBounds(searchRect);
        searchClearBounds = juce::Rectangle<int>(
            searchRect.getRight() + kSearchClearGap,
            searchRect.getY() + (searchRect.getHeight() - kToolbarControlHeight) / 2, kSearchClearWidth,
            kToolbarControlHeight);

        if (segCount > 0) {
            auto segRow = toolbarBounds.reduced(sidePad, 0)
                              .withTrimmedTop(8 + chipsHeight + 6 + kChipHeight + 4)
                              .withHeight(kToolbarControlHeight);
            const int eachW = segRow.getWidth() / segCount;
            for (int i = 0; i < segCount; ++i)
                filterBounds.push_back({segRow.getX() + i * eachW, segRow.getY(), eachW - 2, segRow.getHeight()});
        }
    } else {
        if (segCount > 0) {
            int totalSegmentWidth = 4;
            for (int i = 0; i < segCount; ++i)
                totalSegmentWidth += segWidths[i];

            auto segment = row.removeFromRight(totalSegmentWidth)
                               .withSizeKeepingCentre(totalSegmentWidth, kToolbarControlHeight);
            int segX = segment.getX() + 2;
            for (int i = 0; i < segCount; ++i) {
                filterBounds.push_back({segX, segment.getY(), segWidths[i] - 2, segment.getHeight()});
                segX += segWidths[i];
            }
            row.removeFromRight(10);
        }
        sortBounds = row.removeFromRight(kSortButtonWidth)
                         .withSizeKeepingCentre(kSortButtonWidth, kToolbarControlHeight);

        row.removeFromRight(12);
        const int availableForSearch =
            juce::jmax(120, row.getWidth() - kSearchClearWidth - kSearchClearGap);
        const int searchWidth =
            juce::jlimit(juce::jmin(kMinSearchWidth, availableForSearch), kMaxSearchWidth,
                         availableForSearch);
        auto searchRect =
            row.removeFromLeft(searchWidth).withSizeKeepingCentre(searchWidth, kSearchFieldHeight);
        search.setBounds(searchRect);
        searchClearBounds = juce::Rectangle<int>(
            searchRect.getRight() + kSearchClearGap,
            searchRect.getY() + (searchRect.getHeight() - kToolbarControlHeight) / 2, kSearchClearWidth,
            kToolbarControlHeight);
    }

    viewport.setBounds(content.reduced(2, 0));
    busyOverlay.setBounds(getLocalBounds());
    layoutHeader();
    if (mode == Mode::LocalLibrary)
        updateCategoryCounts();
    else
        updateCategoryCounts();

    if (grid != nullptr) {
        const int minW = narrowSidebar ? 220 : (kCardWidth + kGridPadding * 2);
        grid->layOutCards(juce::jmax(minW, viewport.getMaximumVisibleWidth()));
        grid->setSize(grid->getWidth(), grid->getHeight());
    }
}

//==============================================================================
void SoundLibraryBrowser::mouseMove(const juce::MouseEvent& e) {
    const auto p = e.getPosition();
    int newChip = -1;
    for (int i = 0; i < (int)chipBounds.size(); ++i)
        if (chipBounds[(size_t)i].contains(p))
            newChip = i;

    int newFilter = -1;
    for (int i = 0; i < (int)filterBounds.size(); ++i)
        if (filterBounds[(size_t)i].contains(p))
            newFilter = i;

    int newViewToggle = -1;
    if (mode == Mode::EmbeddedLocal) {
        if (viewToggleLocalBounds.contains(p))
            newViewToggle = 0;
        else if (viewToggleCloudBounds.contains(p))
            newViewToggle = 1;
        else if (viewToggleQueueBounds.contains(p))
            newViewToggle = 2;
    }

    const bool newSort = sortBounds.contains(p);
    const bool newSearchClear = hasSearchText() && searchClearBounds.contains(p);
    const bool newGetMore = !getMoreBounds.isEmpty() && getMoreBounds.contains(p);
    const bool newImport = !importBounds.isEmpty() && importBounds.contains(p);
    const bool newFolder = !folderBounds.isEmpty() && folderBounds.contains(p);
    const bool newPurge = purgeBounds.contains(p);
    const bool newLibrary = libraryLabelBounds.contains(p);
    const bool newClose = !closeBounds.isEmpty() && closeBounds.contains(p);

    if (newChip != hoverChip || newFilter != hoverFilter || newViewToggle != hoverViewToggle ||
        newSort != hoverSort || newSearchClear != hoverSearchClear || newGetMore != hoverGetMore ||
        newImport != hoverImport || newFolder != hoverFolder || newPurge != hoverPurge ||
        newClose != hoverClose || newLibrary != hoverLibraryLabel) {
        hoverChip = newChip;
        hoverFilter = newFilter;
        hoverViewToggle = newViewToggle;
        hoverSort = newSort;
        hoverSearchClear = newSearchClear;
        hoverGetMore = newGetMore;
        hoverImport = newImport;
        hoverFolder = newFolder;
        hoverPurge = newPurge;
        hoverClose = newClose;
        hoverLibraryLabel = newLibrary;
        repaint();
    }

    setMouseCursor((newChip >= 0 || newFilter >= 0 || newViewToggle >= 0 || newSort ||
                    newSearchClear || newGetMore || newImport || newFolder || newPurge ||
                    newLibrary || newClose)
                       ? juce::MouseCursor::PointingHandCursor
                       : juce::MouseCursor::NormalCursor);
}

void SoundLibraryBrowser::mouseExit(const juce::MouseEvent&) {
    hoverChip = hoverFilter = hoverViewToggle = -1;
    hoverSort = hoverSearchClear = hoverGetMore = hoverImport = hoverFolder = hoverPurge =
        hoverClose = hoverLibraryLabel = false;
    repaint();
}

void SoundLibraryBrowser::mouseDown(const juce::MouseEvent& e) {
    const auto p = e.getPosition();

    if (mode == Mode::EmbeddedLocal) {
        if (viewToggleLocalBounds.contains(p)) {
            setEmbeddedView(false, false);
            return;
        }
        if (viewToggleCloudBounds.contains(p)) {
            setEmbeddedView(true, false);
            return;
        }
        if (viewToggleQueueBounds.contains(p)) {
            setEmbeddedView(embeddedCloudView, true);
            return;
        }
    }

    for (int i = 0; i < (int)chipBounds.size(); ++i) {
        if (!chipBounds[(size_t)i].contains(p))
            continue;
        selectedCategory = i == 0 ? -1 : i - 1;
        viewport.setViewPosition(0, 0);
        rebuildVisibleList();
        return;
    }

    for (int i = 0; i < (int)filterBounds.size(); ++i) {
        if (!filterBounds[(size_t)i].contains(p))
            continue;
        if (!showingCloud())
            localFilter = static_cast<LocalFilter>(i);
        else
            cloudSourceFilter = static_cast<CloudSourceFilter>(i);
        viewport.setViewPosition(0, 0);
        rebuildVisibleList();
        return;
    }

    if (sortBounds.contains(p)) {
        showSortMenu();
        return;
    }

    if (hasSearchText() && searchClearBounds.contains(p)) {
        clearSearch();
        return;
    }

    if (!getMoreBounds.isEmpty() && getMoreBounds.contains(p)) {
        if (actions.onOpenCloudCatalog)
            actions.onOpenCloudCatalog();
        return;
    }

    if (!importBounds.isEmpty() && importBounds.contains(p)) {
        promptImport(localAreaToGlobal(importBounds));
        return;
    }

    if (!folderBounds.isEmpty() && folderBounds.contains(p)) {
        auto root = SoundLibraryStore::getInstance().libraryRoot();
        root.createDirectory();
        root.revealToUser();
        showToast("Opened library folder", false);
        return;
    }

    if (libraryLabelBounds.contains(p)) {
        juce::PopupMenu menu;
        menu.addItem(1, TR_ID("menu:e63d45b3", "Change Sound Library location..."), true, false);
        menu.addItem(2, TR_ID("menu:b2db1168", "Reveal current library folder"), true, false);
        menu.addSeparator();
        menu.addItem(3, TR_ID("menu:8d78df37", "Show Vintage Roland S-Series Disks (Experimental)"), true, showRolandCloudCatalog());
        juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options()
                               .withTargetComponent(this)
                               .withTargetScreenArea(localAreaToGlobal(libraryLabelBounds)),
                           [safe](int result) {
                               if (safe == nullptr)
                                   return;
                               if (result == 3) {
                                   const bool next = !showRolandCloudCatalog();
                                   AppSettings::getInstance().setBool("showRolandCloudCatalog", next);
                                   safe->resized();
                                   safe->rebuildVisibleList();
                                   safe->showToast(next ? "Vintage Roland S-Series disks enabled"
                                                        : "Vintage Roland S-Series disks hidden", false);
                                   return;
                               }
                               if (result == 2) {
                                   auto root = Fanfare::SoundLibraryStore::getInstance().libraryRoot();
                                   root.createDirectory();
                                   root.revealToUser();
                                   return;
                               }
                               if (result != 1)
                                   return;
                               safe->libraryDirChooser = std::make_unique<juce::FileChooser>(
                                   "Choose where downloads and the library live",
                                   Fanfare::SoundLibraryStore::getInstance().libraryRoot());
                               safe->libraryDirChooser->launchAsync(
                                   juce::FileBrowserComponent::openMode |
                                       juce::FileBrowserComponent::canSelectDirectories,
                                   [safe](const juce::FileChooser &fc) {
                                       safe->libraryDirChooser.reset();
                                       const auto dir = fc.getResult();
                                       if (!dir.isDirectory())
                                           return;
                                        auto useDir = [safe, dir] {
                                            if (safe != nullptr)
                                                safe->applyStorageRoot(dir);
                                        };
                                       const auto freeBytes = dir.getBytesFreeOnVolume();
                                       const bool localFixed = dir.isOnHardDisk() &&
                                           !dir.isOnRemovableDrive() && !dir.isOnCDRomDrive();
                                       if (localFixed) {
                                           useDir();
                                           return;
                                       }
                                       // Removable / network storage: spell out the
                                       // gig-night failure mode before committing.
                                       juce::AlertWindow::showOkCancelBox(
                                           juce::MessageBoxIconType::WarningIcon,
                                           "Storage on a non-local drive",
                                           "That folder is on a removable or network drive.\n\n"
                                           "If that drive is not connected when you play live, "
                                           "the Sound Library (banks, downloads and compiled "
                                           "instruments) will be unavailable until it is "
                                           "reconnected.\n\nUse this location anyway?",
                                           "Use anyway", "Pick another", safe.getComponent(),
                                           juce::ModalCallbackFunction::create(
                                               [safe, useDir](int ok) {
                                                   if (ok > 0)
                                                       useDir();
                                               }));
                                   });
                           });
        return;
    }

    if (purgeBounds.contains(p)) {
        requestPurge();
        return;
    }

    if (!closeBounds.isEmpty() && closeBounds.contains(p)) {
        closeOverlay();
        return;
    }
}

bool SoundLibraryBrowser::keyPressed(const juce::KeyPress& key) {
    if (key == juce::KeyPress::escapeKey) {
        closeOverlay();
        return true;
    }
    if (key.getTextCharacter() == '/') {
        search.grabKeyboardFocus();
        return true;
    }
    return false;
}

void SoundLibraryBrowser::closeOverlay() {
    if (activeTask != nullptr) {
        showToast("Wait for the current operation to finish, or cancel it", true);
        return;
    }
    if (actions.onClose)
        actions.onClose();
}

//==============================================================================
void SoundLibraryBrowser::handleCardAction(const SoundInstrument& inst, bool removeRequest) {
    if (isUserPatchId(inst.id)) {
        if (removeRequest) {
            requestRemove(inst);
            return;
        }
        const auto it = userPatchesById.find(inst.id);
        if (it == userPatchesById.end()) {
            showToast("User patch could not be found", true);
            return;
        }
        if (actions.onLoadUserPatch) {
            const auto& patch = it->second;
            if (!juce::File(patch.sf2Path).existsAsFile()) {
                const auto pack = patch.bankName.isNotEmpty() ? patch.bankName
                                                              : juce::File(patch.sf2Path).getFileName();
                showToast(inst.name + " needs " + pack + ", which isn't installed. Get it from Download Sounds.",
                          true);
                return;
            }
            const auto status = actions.onLoadUserPatch(patch);
            if (status.isNotEmpty()) {
                activeInstrumentId = inst.id;
                showToast(status, false);
            } else {
                showToast("Could not load " + inst.name, true);
            }
        } else {
            activeInstrumentId = inst.id;
            showToast("Loaded " + inst.name, false);
        }
        if (grid != nullptr)
            grid->repaint();
        return;
    }

    auto& manager = SoundLibraryDownloadManager::getInstance();
    auto& store = SoundLibraryStore::getInstance();

    const auto state = stateFor(inst);

    if (state.busy) {
        manager.pause(inst.id);
        showToast("Paused " + inst.name + " (you can resume anytime)", false);
        if (grid != nullptr)
            grid->repaint();
        return;
    }

    if (state.installed && removeRequest) {
        requestRemove(inst);
        return;
    }

    if (state.installed) {
        SoundLibraryPatch patch;
        if (!store.loadPatch(inst, patch)) {
            showToast("Patch file is missing - removed the stale entry, download it again to repair", true);
            if (activeInstrumentId == inst.id)
                activeInstrumentId.clear();
            store.removeInstalled(inst.id);
            refreshLibrary();
            return;
        }
        if (actions.onLoadPatch) {
            const auto status = actions.onLoadPatch(inst, patch);
            if (status.isNotEmpty()) {
                activeInstrumentId = inst.id;
                showToast(status, false);
            } else {
                showToast("Could not load " + inst.name, true);
            }
        } else {
            activeInstrumentId = inst.id;
            showToast("Loaded " + inst.name, false);
        }
        if (grid != nullptr)
            grid->repaint();
        return;
    }

    if (state.unavailable) {
        showToast("No public mirror is curated for this source yet", true);
        return;
    }

    enqueueDownloadWithWarning(inst);
}

void SoundLibraryBrowser::ensureDownloadLocationConfigured(std::function<void()> onReady) {
    const auto configured =
        Fanfare::AppSettings::getInstance().getString("soundLibraryRoot", "").trim();
    if (configured.isNotEmpty()) {
        if (onReady)
            onReady();
        return;
    }

    auto defaultRoot =
        FanfareConstants::getSoundLibraryCacheDirectory().getParentDirectory();
    if (defaultRoot.getFullPathName().isEmpty())
        defaultRoot = SoundLibraryStore::getInstance().libraryRoot().getParentDirectory();

    const juce::String body =
        "SoundFont banks and sample archives can easily use 10 to 20+ GB of disk space.\n\n"
        "Where should Fanfare store your Sound Library? We recommend choosing a fast local drive "
        "with plenty of free room.\n\nDefault location:\n" +
        defaultRoot.getFullPathName();

    juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
    juce::AlertWindow::showYesNoCancelBox(
        juce::MessageBoxIconType::QuestionIcon, "Choose Sound Library Location", body,
        "Choose Folder...", "Use Default", "Cancel", this,
        juce::ModalCallbackFunction::create([safe, defaultRoot, onReady = std::move(onReady)](int result) mutable {
            if (safe == nullptr || result == 0)
                return;
            if (result == 2) {
                Fanfare::AppSettings::getInstance().setString("soundLibraryRoot",
                                                              defaultRoot.getFullPathName());
                safe->applyStorageRoot(defaultRoot);
                if (onReady)
                    onReady();
                return;
            }
            // Choose Folder...
            safe->libraryDirChooser = std::make_unique<juce::FileChooser>(
                "Choose where your Sound Library and downloads live", defaultRoot);
            safe->libraryDirChooser->launchAsync(
                juce::FileBrowserComponent::openMode |
                    juce::FileBrowserComponent::canSelectDirectories,
                [safe, onReady = std::move(onReady)](const juce::FileChooser& fc) mutable {
                    safe->libraryDirChooser.reset();
                    const auto dir = fc.getResult();
                    if (!dir.isDirectory())
                        return;
                    safe->applyStorageRoot(dir);
                    if (onReady)
                        onReady();
                });
        }));
}

void SoundLibraryBrowser::enqueueDownloadWithWarning(const SoundInstrument& inst) {
    juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
    const auto copy = inst;
    ensureDownloadLocationConfigured([safe, copy]() {
        if (safe == nullptr)
            return;

        auto& manager = SoundLibraryDownloadManager::getInstance();
        if (manager.pausedPartBytes(copy.id) > 0) {
            manager.enqueue(copy);
            safe->showToast("Resuming " + copy.name, false);
            if (safe->grid != nullptr)
                safe->grid->repaint();
            return;
        }

        const bool isLarge =
            copy.expectedBytes >= kLargeDownloadWarningBytes ||
            (copy.expectedBytes == 0 && copy.isSoundFont());

        if (!isLarge) {
            manager.enqueue(copy);
            safe->showToast("Queued " + copy.name, false);
            if (safe->grid != nullptr)
                safe->grid->repaint();
            return;
        }

        juce::String sizeDesc = copy.expectedBytes > 0
                                    ? ("This download is " + formatBytes(copy.expectedBytes) +
                                       " and may take a few minutes depending on your connection.")
                                    : juce::String("This SoundFont bank is a large download and may "
                                                   "take a few minutes depending on your connection.");
        juce::String body = sizeDesc +
                            "\n\nOnce downloaded, \"" + copy.name +
                            "\" is saved permanently in your local Sound Library and will be available "
                            "offline from then on. You can delete it anytime to free disk space.";

        juce::AlertWindow::showOkCancelBox(
            juce::MessageBoxIconType::InfoIcon, "Download " + copy.name + "?", body, "Download Now",
            "Cancel", safe.getComponent(),
            juce::ModalCallbackFunction::create([safe, copy](int result) {
                if (safe == nullptr || result <= 0)
                    return;
                SoundLibraryDownloadManager::getInstance().enqueue(copy);
                safe->showToast("Queued " + copy.name, false);
                if (safe->grid != nullptr)
                    safe->grid->repaint();
            }));
    });
}

void SoundLibraryBrowser::toggleFavorite(const SoundInstrument& inst) {
    bool savedOk = false;
    const bool nowFav = favorites.toggle(inst.id, &savedOk);
    if (!savedOk) {
        showToast("Updated favorite in session, but could not write favorites.json", true);
    } else if (nowFav) {
        showToast("Added " + inst.name + " to favorites", false);
    } else {
        showToast("Removed " + inst.name + " from favorites", false);
    }

    if (!showingCloud() && localFilter == LocalFilter::FavoritesOnly)
        rebuildVisibleList();
    else if (grid != nullptr)
        grid->repaint();
}

void SoundLibraryBrowser::showCardContextMenu(const SoundInstrument& inst,
                                              juce::Rectangle<int> anchorScreenBounds) {
    const auto state = stateFor(inst);
    juce::PopupMenu menu;

    if (state.busy) {
        menu.addItem(kMenuPrimaryAction, "Cancel Transfer");
    } else if (state.installed) {
        menu.addItem(kMenuPrimaryAction, state.active ? TR("Reload Instrument") : TR("Load"));
    } else {
        menu.addItem(kMenuPrimaryAction, state.failed ? "Retry Download" : "Download",
                     !state.unavailable, false);
    }

    menu.addSeparator();
    menu.addItem(kMenuToggleFavorite,
                 state.favorite ? "Remove from Favorites" : "Add to Favorites");

    if (state.installed) {
        menu.addItem(kMenuRevealInExplorer, "Reveal in Explorer");
        menu.addItem(kMenuRemove,
                     isUserPatchId(inst.id) ? "Delete User Patch..." : "Delete from Library...",
                     !state.busy, false);
    }

    menu.addSeparator();
    menu.addItem(kMenuInfo, "Instrument Info & License");

    if (sourceUrlFor(inst).isNotEmpty())
        menu.addItem(kMenuCopySourceUrl, "Copy Source URL");

    juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
    const auto copy = inst;
    menu.showMenuAsync(juce::PopupMenu::Options()
                           .withTargetComponent(this)
                           .withTargetScreenArea(anchorScreenBounds),
                       [safe, copy, anchorScreenBounds](int result) {
                           if (safe == nullptr || result <= 0)
                               return;
                           switch (result) {
                               case kMenuPrimaryAction:
                                   safe->handleCardAction(copy, false);
                                   break;
                               case kMenuToggleFavorite:
                                   safe->toggleFavorite(copy);
                                   break;
                               case kMenuRevealInExplorer:
                                   safe->revealInstrumentInExplorer(copy);
                                   break;
                               case kMenuRemove:
                                   safe->requestRemove(copy);
                                   break;
                               case kMenuInfo:
                                   safe->showInfoPopover(copy, anchorScreenBounds);
                                   break;
                               case kMenuCopySourceUrl:
                                   safe->copySourceUrl(copy);
                                   break;
                               default:
                                   break;
                           }
                       });
}

void SoundLibraryBrowser::revealInstrumentInExplorer(const SoundInstrument& inst) {
    if (isUserPatchId(inst.id)) {
        const auto it = userPatchesById.find(inst.id);
        if (it != userPatchesById.end()) {
            const juce::File sf2(it->second.sf2Path);
            if (sf2.existsAsFile()) {
                sf2.revealToUser();
                showToast("Revealed " + inst.name + " in Explorer", false);
                return;
            }
        }
        const auto patchesFile = UserSoundPatchStore::getInstance().patchesFile();
        if (patchesFile.existsAsFile()) {
            patchesFile.revealToUser();
            showToast("Revealed user patches in Explorer", false);
            return;
        }
    }

    auto& store = SoundLibraryStore::getInstance();
    if (const auto record = store.findInstalled(inst.id)) {
        const juce::File primary(record->primaryFile);
        if (primary.existsAsFile()) {
            primary.revealToUser();
            showToast("Revealed " + inst.name + " in Explorer", false);
            return;
        }
    }

    const auto dir = store.directoryFor(inst);
    if (dir.isDirectory()) {
        dir.revealToUser();
        showToast("Revealed " + inst.name + " folder in Explorer", false);
        return;
    }

    showToast("Could not locate files on disk for " + inst.name, true);
}

void SoundLibraryBrowser::copySourceUrl(const SoundInstrument& inst) {
    const auto url = sourceUrlFor(inst);
    if (url.isEmpty())
        return;
    juce::SystemClipboard::copyTextToClipboard(url);
    showToast("Copied source URL for " + inst.name, false);
}

void SoundLibraryBrowser::showSortMenu() {
    static const char* menuLabels[] = {"Name (A-Z)", "Installed First", "Size (Largest First)",
                                       "Hardware"};
    static const char* toastLabels[] = {"name", "installed status", "size", "hardware"};

    juce::PopupMenu menu;
    menu.addSectionHeader("Sort instruments by");
    for (int i = 0; i < static_cast<int>(SortMode::Count); ++i)
        menu.addItem(i + 1, menuLabels[i], true, static_cast<int>(sortMode) == i);

    juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options()
                           .withTargetComponent(this)
                           .withTargetScreenArea(localAreaToGlobal(sortBounds)),
                       [safe](int result) {
                           if (safe == nullptr || result <= 0)
                               return;
                           const int idx = result - 1;
                           if (idx < 0 || idx >= static_cast<int>(SortMode::Count))
                               return;
                           safe->sortMode = static_cast<SortMode>(idx);
                           safe->viewport.setViewPosition(0, 0);
                           safe->rebuildVisibleList();
                           safe->showToast(juce::String("Sorted by ") + toastLabels[idx], false);
                       });
}

void SoundLibraryBrowser::clearSearch() {
    if (!hasSearchText())
        return;
    search.setText({}, juce::dontSendNotification);
    hoverSearchClear = false;
    viewport.setViewPosition(0, 0);
    rebuildVisibleList();
    search.grabKeyboardFocus();
    showToast("Cleared search", false);
}

bool SoundLibraryBrowser::hasSearchText() const { return search.getText().isNotEmpty(); }

juce::String SoundLibraryBrowser::emptyStateHeadline() const {
    if (search.getText().trim().isNotEmpty())
        return "No instruments match your search";
    if (!showingCloud()) {
        if (localFilter == LocalFilter::FavoritesOnly)
            return "No favorites yet " + juce::String::charToString(0x2014) +
                   " click the star on any instrument";
        if (localFilter == LocalFilter::UserPatches)
            return "No user patches saved yet";
        return "Your local Sound Library is empty";
    }
    return "Everything in this view is already downloaded";
}

juce::String SoundLibraryBrowser::emptyStateHint() const {
    if (search.getText().trim().isNotEmpty())
        return "Try a different keyword, switch category, or clear the search box.";
    if (!showingCloud()) {
        if (localFilter == LocalFilter::FavoritesOnly)
            return "Starred instruments are saved in your library folder and stay synced across "
                   "sessions.";
        if (localFilter == LocalFilter::UserPatches)
            return "Save a customized SoundFont preset as a user patch to see it here.";
        return mode == Mode::EmbeddedLocal
                   ? "Switch to GET MORE SOUNDS to download Roland S-Series and SoundFont banks, "
                     "or import your own .sf2 files."
                   : "Click GET MORE SOUNDS... to download Roland S-Series and SoundFont banks, or "
                     "Import your own .sf2 files.";
    }
    return "Switch category or source filter, or return to My Library to load or delete "
           "installed sounds.";
}

void SoundLibraryBrowser::promptImport(juce::Rectangle<int> anchorScreenBounds) {
    juce::PopupMenu menu;
    menu.addSectionHeader("Import a SoundFont or disk image into");
    menu.addItem((int)SoundCategory::MultiInstrument + 1,
                 soundCategoryLabel(SoundCategory::MultiInstrument));
    menu.addSeparator();
    for (int i = 0; i < (int)SoundCategory::Count; ++i) {
        if ((SoundCategory)i == SoundCategory::MultiInstrument)
            continue;
        menu.addItem(i + 1, soundCategoryLabel((SoundCategory)i));
    }

    juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetComponent(this).withTargetScreenArea(anchorScreenBounds),
        [safe](int result) {
            if (safe == nullptr || result <= 0)
                return;
            safe->pickDiskImageToImport((SoundCategory)(result - 1));
        });
}

//==============================================================================
void SoundLibraryBrowser::showInfoPopover(const SoundInstrument& inst,
                                          juce::Rectangle<int> anchorScreenBounds) {
    auto panel = std::make_unique<InfoPanel>(inst);
    juce::CallOutBox::launchAsynchronously(std::move(panel), anchorScreenBounds, nullptr);
}

void SoundLibraryBrowser::showToast(const juce::String& text, bool isError) {
    toastText = text;
    toastIsError = isError;
    toastExpiryMs = juce::Time::getMillisecondCounter() + kToastDurationMs;
    repaint();
}

void SoundLibraryBrowser::pickDiskImageToImport(SoundCategory category) {
    pendingImportCategory = category;

    importChooser = std::make_unique<juce::FileChooser>(
        "Select a SoundFont (.sf2) or Roland disk image",
        juce::File::getSpecialLocation(juce::File::userHomeDirectory),
        "*.sf2;*.SF2;*.img;*.IMG;*.out;*.OUT;*.iso;*.ISO;*.s50;*.S50;*.ima;*.IMA");

    juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
    importChooser->launchAsync(juce::FileBrowserComponent::openMode |
                                   juce::FileBrowserComponent::canSelectFiles,
                               [safe](const juce::FileChooser& chooser) {
                                   if (safe == nullptr)
                                       return;
                                   auto file = chooser.getResult();
                                   if (file.existsAsFile())
                                       safe->runImport(file, safe->pendingImportCategory);
                               });
}

void SoundLibraryBrowser::runImport(const juce::File& image, SoundCategory category) {
    if (activeTask != nullptr) {
        showToast("Another library operation is still running", true);
        return;
    }

    const auto inst =
        LibraryImport::makeImportedInstrument(image, category, artworkForCategory(category));
    const auto name = inst.name;

    startTask(std::make_unique<SoundLibraryBackgroundTask>(
        "Importing " + name, true, LibraryImport::makeImportWork(image, inst),
        [this, name](const juce::String& error, bool cancelled) {
            refreshLibrary();
            if (cancelled)
                showToast("Import cancelled", false);
            else if (error.isNotEmpty())
                showToast(error, true);
            else
                showToast("Imported " + name, false);
        }));
}

//==============================================================================
bool SoundLibraryBrowser::siblingTransferBusy(const SoundInstrument& inst) const {
    auto& manager = SoundLibraryDownloadManager::getInstance();
    if (manager.isBusy(inst.id))
        return true;
    if (!SoundLibraryStore::usesSharedBank(inst))
        return false;
    for (const auto& other : SoundLibraryCatalog::getInstance().instruments())
        if (other.url == inst.url && other.archiveMember == inst.archiveMember &&
            manager.isBusy(other.id))
            return true;
    return false;
}

void SoundLibraryBrowser::requestRemove(const SoundInstrument& inst) {
    if (activeTask != nullptr)
        return;

    if (isUserPatchId(inst.id)) {
        const auto it = userPatchesById.find(inst.id);
        if (it == userPatchesById.end())
            return;
        const auto patchId = it->second.id;
        const auto instId = inst.id;
        const auto patchName = inst.name;
        juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
        juce::AlertWindow::showOkCancelBox(
            juce::MessageBoxIconType::WarningIcon, "Delete User Patch?",
            "Delete \"" + patchName + "\" from your saved user patches?", "Delete", "Keep", this,
            juce::ModalCallbackFunction::create([safe, patchId, instId, patchName](int result) {
                if (safe == nullptr || result <= 0)
                    return;
                if (UserSoundPatchStore::getInstance().removePatch(patchId)) {
                    if (safe->activeInstrumentId == instId || safe->activeInstrumentId == patchId)
                        safe->activeInstrumentId.clear();
                    safe->refreshLibrary();
                    safe->showToast("Deleted user patch " + patchName, false);
                } else {
                    safe->showToast("Could not delete user patch " + patchName, true);
                }
            }));
        return;
    }

    if (siblingTransferBusy(inst)) {
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::InfoIcon, "Transfer in progress",
            "A download that shares this bank is still running. Cancel it or wait until it "
            "finishes, then remove " + inst.name + ".",
            "OK", this);
        return;
    }

    const auto formatUserPatchWarning = [](const juce::String& sf2Path) -> juce::String {
        const auto deps = UserSoundPatchStore::getInstance().patchesForFile(sf2Path);
        if (deps.empty())
            return {};
        juce::String msg = "\n\nWARNING: " + juce::String((int)deps.size()) +
                           " saved user patch" + (deps.size() == 1 ? "" : "es") +
                           " belong to this SoundFont and will also be deleted:\n";
        const int limit = juce::jmin(6, (int)deps.size());
        for (int i = 0; i < limit; ++i)
            msg << "  - " << deps[(size_t)i].name << "\n";
        if ((int)deps.size() > limit)
            msg << "  ...and " << juce::String((int)deps.size() - limit) << " more\n";
        return msg;
    };

    auto& store = SoundLibraryStore::getInstance();
    const auto record = store.findInstalled(inst.id);
    if (record && record->sharedBank) {
        const int refs = store.sharedBankReferenceCount(record->primaryFile);
        if (refs > 1) {
            const auto primaryFile = record->primaryFile;
            const auto copy = inst;
            juce::String body =
                "This deletes \"" + inst.name + "\" from your local Sound Library.\n\n" +
                "Other presets (" + juce::String(refs) + " total, " + formatBytes(record->bytes) +
                ") share the underlying bank file. You can delete just this preset entry or "
                "remove the entire shared bank from disk." +
                formatUserPatchWarning(primaryFile) +
                "\n\nCatalog sounds can be downloaded again anytime from Get More Sounds.";

            juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
            juce::AlertWindow::showYesNoCancelBox(
                juce::MessageBoxIconType::WarningIcon, "Delete " + inst.name + "?", body,
                "Delete This Preset",
                "Delete Entire Bank (" + juce::String(refs) + " presets, " +
                    formatBytes(record->bytes) + ")",
                "Keep", this,
                juce::ModalCallbackFunction::create([safe, copy, primaryFile](int result) {
                    if (safe == nullptr)
                        return;
                    if (result == 1)
                        safe->performRemove(copy);
                    else if (result == 2)
                        safe->performRemoveSharedBank(primaryFile, copy.name);
                }));
            return;
        }
    }

    juce::String body = "This deletes \"" + inst.name + "\" from your local Sound Library.";
    if (record) {
        if (record->sharedBank && record->bytes > 0) {
            body << "\n\nThis is the last preset using this SoundFont bank - deleting it "
                    "will also free "
                 << formatBytes(record->bytes) << " on disk."
                 << formatUserPatchWarning(record->primaryFile);
        } else if (record->bytes > 0) {
            body << "\n\nThis frees " << formatBytes(record->bytes) << " on disk."
                 << formatUserPatchWarning(record->primaryFile);
        }
    }
    body << "\n\nCatalog sounds can be downloaded again anytime from Download Sounds.";

    juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
    const auto copy = inst;
    juce::AlertWindow::showOkCancelBox(
        juce::MessageBoxIconType::WarningIcon, "Delete " + inst.name + "?", body, "Delete",
        "Keep", this,
        juce::ModalCallbackFunction::create([safe, copy](int result) {
            if (safe != nullptr && result > 0)
                safe->performRemove(copy);
        }));
}

void SoundLibraryBrowser::performRemove(const SoundInstrument& inst) {
    if (activeTask != nullptr)
        return;

    const auto id = inst.id;
    const auto name = inst.name;
    juce::String orphanedFile;
    if (const auto rec = SoundLibraryStore::getInstance().findInstalled(id)) {
        if (!rec->sharedBank || SoundLibraryStore::getInstance().sharedBankReferenceCount(rec->primaryFile) <= 1)
            orphanedFile = rec->primaryFile;
    }
    if (activeInstrumentId == id)
        activeInstrumentId.clear();
    sessionCompletedCloudIds.erase(id);

    startTask(std::make_unique<SoundLibraryBackgroundTask>(
        "Removing " + name, false,
        [id, orphanedFile](SoundLibraryTaskProgress& progress, const std::atomic<bool>&) -> juce::String {
            progress.set("Deleting files");
            const bool removed = SoundLibraryStore::getInstance().removeInstalled(id);
            if (removed && orphanedFile.isNotEmpty())
                UserSoundPatchStore::getInstance().removePatchesForFile(orphanedFile);
            return removed ? juce::String()
                           : juce::String("The library has no record of this download");
        },
        [this, name](const juce::String& error, bool) {
            refreshLibrary();
            if (error.isEmpty())
                showToast("Removed " + name + " from the library", false);
            else
                showToast("Could not remove " + name + ": " + error, true);
        }));
}

void SoundLibraryBrowser::performRemoveSharedBank(const juce::String& primaryFile,
                                                  const juce::String& name) {
    if (activeTask != nullptr)
        return;

    auto& store = SoundLibraryStore::getInstance();
    if (activeInstrumentId.isNotEmpty()) {
        if (const auto activeRecord = store.findInstalled(activeInstrumentId)) {
            if (activeRecord->primaryFile == primaryFile)
                activeInstrumentId.clear();
        }
    }

    auto removedCount = std::make_shared<int>(0);
    auto removedUserCount = std::make_shared<int>(0);
    startTask(std::make_unique<SoundLibraryBackgroundTask>(
        "Removing bank for " + name, false,
        [primaryFile, removedCount, removedUserCount](SoundLibraryTaskProgress& progress,
                                    const std::atomic<bool>&) -> juce::String {
            progress.set("Deleting shared bank and presets");
            *removedCount = SoundLibraryStore::getInstance().removeSharedBank(primaryFile);
            if (*removedCount > 0)
                *removedUserCount = UserSoundPatchStore::getInstance().removePatchesForFile(primaryFile);
            return *removedCount > 0 ? juce::String()
                                     : juce::String("No presets were found for that shared bank");
        },
        [this, removedCount, removedUserCount](const juce::String& error, bool) {
            auto& st = SoundLibraryStore::getInstance();
            for (auto it = sessionCompletedCloudIds.begin(); it != sessionCompletedCloudIds.end();) {
                if (!st.isInstalled(*it))
                    it = sessionCompletedCloudIds.erase(it);
                else
                    ++it;
            }
            refreshLibrary();
            if (error.isEmpty()) {
                juce::String msg = "Removed entire bank (" + juce::String(*removedCount) + " presets)";
                if (*removedUserCount > 0)
                    msg << " and " << juce::String(*removedUserCount) << " user patch"
                        << (*removedUserCount == 1 ? "" : "es");
                showToast(msg, false);
            } else {
                showToast(error, true);
            }
        }));
}

void SoundLibraryBrowser::requestPurge() {
    if (activeTask != nullptr)
        return;
    if (SoundLibraryDownloadManager::getInstance().hasActiveWork()) {
        juce::AlertWindow::showMessageBoxAsync(
            juce::MessageBoxIconType::InfoIcon, "Downloads are running",
            "Purging the cache while transfers are running would pull files out from under "
            "them. Cancel the active downloads or wait for them to finish first.",
            "OK", this);
        return;
    }
    if (cachedArchiveBytes <= 0) {
        showToast("The download cache is already empty", false);
        return;
    }

    juce::Component::SafePointer<SoundLibraryBrowser> safe(this);
    juce::AlertWindow::showOkCancelBox(
        juce::MessageBoxIconType::WarningIcon, "Purge the download cache?",
        "This deletes " + formatBytes(cachedArchiveBytes) +
            " of cached source archives. Installed instruments are not touched, but any "
            "re-download or re-install will have to fetch its archive again.",
        "Purge", "Keep", this,
        juce::ModalCallbackFunction::create([safe](int result) {
            if (safe == nullptr || result <= 0)
                return;
            auto removedCount = std::make_shared<int>(0);
            safe->startTask(std::make_unique<SoundLibraryBackgroundTask>(
                "Purging download cache", false,
                [removedCount](SoundLibraryTaskProgress& progress,
                               const std::atomic<bool>&) -> juce::String {
                    progress.set("Deleting cached archives");
                    *removedCount = SoundLibraryDownloadManager::purgeArchiveCache();
                    return {};
                },
                [safe, removedCount](const juce::String&, bool) {
                    if (safe == nullptr)
                        return;
                    safe->cachedArchiveBytes = 0;
                    safe->showToast(*removedCount > 0
                                        ? "Purged " + juce::String(*removedCount) +
                                              " cached archive files"
                                        : juce::String("No cached archives to purge"),
                                    false);
                }));
        }));
}

void SoundLibraryBrowser::applyStorageRoot(const juce::File& dir) {
    Fanfare::AppSettings::getInstance().setString("soundLibraryRoot", dir.getFullPathName());
    cachedArchiveBytes = 0;
    lastCacheWalkMs = 0;
    favorites.load(SoundLibraryStore::getInstance().libraryRoot());
    refreshLibrary();
    showToast("Library now at " + dir.getFullPathName() +
                  " - files in the previous location stay where they are",
              false);
}

void SoundLibraryBrowser::startTask(std::unique_ptr<SoundLibraryBackgroundTask> newTask) {
    activeTask = std::move(newTask);
    busyOverlay.present(activeTask->getTitle(), "Starting",
                        SoundLibraryTaskProgress::indeterminate, activeTask->isCancellable());
    busyOverlay.toFront(false);
    activeTask->start();
}

void SoundLibraryBrowser::pollTask() {
    if (activeTask == nullptr)
        return;

    const auto& progress = activeTask->getProgress();
    busyOverlay.present(activeTask->getTitle(), progress.getStage(), progress.getFraction(),
                        activeTask->isCancellable());

    if (!activeTask->isFinished())
        return;

    auto finished = std::move(activeTask);
    busyOverlay.dismiss();
    finished->deliverResult();
    finished.reset();
    if (grid != nullptr)
        grid->repaint();
    repaint();
}

//==============================================================================
void SoundLibraryBrowser::timerCallback() {
    bool needsRepaint = false;

    pollTask();

    if (toastText.isNotEmpty() && juce::Time::getMillisecondCounter() > toastExpiryMs) {
        toastText.clear();
        needsRepaint = true;
    }

    // Archive-cache footprint, once a second (a flat folder walk), so the footer
    // usage readout stays honest without re-walking on every paint.
    const auto now = juce::Time::getMillisecondCounter();
    if (now - lastCacheWalkMs > (juce::uint32)kCacheWalkIntervalMs) {
        lastCacheWalkMs = now;
        juce::int64 total = 0;
        juce::Array<juce::File> entries;
        auto dir = SoundLibraryDownloadManager::archiveCacheDirectory();
        if (dir.isDirectory()) {
            dir.findChildFiles(entries, juce::File::findFiles, false);
            for (const auto& e : entries)
                total += e.getSize();
        }
        if (total != cachedArchiveBytes) {
            cachedArchiveBytes = total;
            needsRepaint = true;
        }
    }

    auto& manager = SoundLibraryDownloadManager::getInstance();
    auto& store = SoundLibraryStore::getInstance();
    const int currentActive = manager.activeCount();
    const int currentInstalled = store.installedCount();
    if (currentActive != lastKnownActiveCount || currentInstalled != lastKnownInstalledCount) {
        lastKnownActiveCount = currentActive;
        lastKnownInstalledCount = currentInstalled;
        if (showingCloud()) {
            for (const auto* inst : visibleInstruments) {
                if (inst != nullptr && !isUserPatchId(inst->id) &&
                    store.isInstalled(inst->id) && !manager.isBusy(inst->id)) {
                    sessionCompletedCloudIds.insert(inst->id);
                }
            }
        }
        refreshLibrary();
        needsRepaint = true;
    }

    for (const auto* inst : visibleInstruments) {
        if (inst == nullptr)
            continue;
        if (manager.snapshot(inst->id).isActive())
            needsRepaint = true;
    }

    if (showingQueueView && queuePanel != nullptr && (currentActive > 0 || needsRepaint))
        queuePanel->refreshJobs();

    if (needsRepaint) {
        if (grid != nullptr)
            grid->repaint();
        repaint(footerBounds);
        repaint(embeddedBarBounds);
    }
}
void SoundLibraryBrowser::changeListenerCallback(juce::ChangeBroadcaster*) {
    search.setColour(juce::TextEditor::backgroundColourId, ThemeManager::get(Theme::Role::sunken));
    search.setColour(juce::TextEditor::outlineColourId, ThemeManager::get(Theme::Role::border));
    search.setColour(juce::TextEditor::focusedOutlineColourId, ThemeManager::get(Theme::Role::accent));
    search.setColour(juce::TextEditor::textColourId, ThemeManager::get(Theme::Role::text));
    search.setColour(juce::TextEditor::highlightColourId,
                     ThemeManager::get(Theme::Role::accent).withAlpha(0.28f));
    repaint();
    if (grid != nullptr)
        grid->repaint();
}

} // namespace Fanfare
