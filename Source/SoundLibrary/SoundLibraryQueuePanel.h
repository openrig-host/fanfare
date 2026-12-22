#pragma once

#include <JuceHeader.h>
#include "../I18n.h"
#include "BoutiqueLookAndFeel.h"
#include "SoundLibrary/SoundLibraryDownloader.h"
#include "SoundLibrary/SoundLibraryStore.h"
#include "ThemeManager.h"

#include <functional>
#include <vector>

namespace Fanfare {

class SoundLibraryQueuePanel : public juce::Component {
public:
    struct Actions {
        std::function<void(const juce::String& id)> onPlay;
        std::function<void(const juce::String& id)> onRetry;
    };

    explicit SoundLibraryQueuePanel(Actions actionsToUse) : actions(std::move(actionsToUse)) {
        viewport.setScrollBarsShown(true, false);
        viewport.setScrollBarThickness(10);
        addAndMakeVisible(viewport);

        listComp = std::make_unique<ListComponent>(*this);
        viewport.setViewedComponent(listComp.get(), false);
    }

    ~SoundLibraryQueuePanel() override {
        if (listComp != nullptr)
            viewport.setViewedComponent(nullptr, false);
    }

    void refreshJobs() {
        jobs = SoundLibraryDownloadManager::getInstance().allJobs();
        if (listComp != nullptr) {
            listComp->updateSize(viewport.getMaximumVisibleWidth());
            listComp->repaint();
        }
        repaint();
    }

    void paint(juce::Graphics& g) override {
        const auto text = ThemeManager::get(Theme::Role::text);
        const auto faint = ThemeManager::get(Theme::Role::textFaint);
        const auto accent = ThemeManager::get(Theme::Role::accent);
        const auto danger = ThemeManager::get(Theme::Role::danger);

        g.fillAll(ThemeManager::get(Theme::Role::panel));

        auto top = topBarBounds.reduced(18, 0);
        g.setColour(ThemeManager::get(Theme::Role::hairline));
        g.fillRect(topBarBounds.getX(), topBarBounds.getBottom() - 1, topBarBounds.getWidth(), 1);

        int active = 0, finished = 0;
        for (const auto& j : jobs) {
            if (j.snapshot.isActive())
                ++active;
            else if (j.snapshot.isFinished())
                ++finished;
        }

        g.setColour(text);
        g.setFont(BoutiqueLookAndFeel::condensedFont(13.0f, 0.10f));
        const juce::String heading =
            "DOWNLOAD QUEUE  " + juce::String::charToString(0x00B7) + "  " +
            juce::String(active) + " ACTIVE  " + juce::String::charToString(0x00B7) + "  " +
            juce::String((int)jobs.size()) + " TOTAL";
        g.drawText(heading, top.withTrimmedRight(240), juce::Justification::centredLeft, false);

        auto paintTopBtn = [&](juce::Rectangle<int> r, const juce::String& label, bool enabled,
                               bool hovered, juce::Colour col) {
            if (r.isEmpty())
                return;
            g.setColour(enabled && hovered ? col.withAlpha(0.14f) : juce::Colours::transparentBlack);
            g.fillRoundedRectangle(r.toFloat(), 4.0f);
            g.setColour(enabled ? (hovered ? col : ThemeManager::get(Theme::Role::border))
                                : ThemeManager::get(Theme::Role::hairline));
            g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 4.0f, 1.0f);
            g.setColour(enabled ? (hovered ? col : text) : faint);
            g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.08f));
            g.drawText(label, r, juce::Justification::centred, false);
        };

        paintTopBtn(clearFinishedBounds, "CLEAR FINISHED", finished > 0, hoverClear, accent);
        paintTopBtn(cancelAllBounds, "CANCEL ALL", active > 0, hoverCancelAll, danger);
    }

    void resized() override {
        auto area = getLocalBounds();
        topBarBounds = area.removeFromTop(kTopBarHeight);
        auto right = topBarBounds.reduced(18, 0);
        cancelAllBounds = right.removeFromRight(104).withSizeKeepingCentre(104, 26);
        right.removeFromRight(8);
        clearFinishedBounds = right.removeFromRight(122).withSizeKeepingCentre(122, 26);

        viewport.setBounds(area);
        if (listComp != nullptr) {
            listComp->updateSize(juce::jmax(320, viewport.getMaximumVisibleWidth()));
            listComp->repaint();
        }
    }

    void mouseMove(const juce::MouseEvent& e) override {
        const auto p = e.getPosition();
        const bool newClear = clearFinishedBounds.contains(p);
        const bool newCancelAll = cancelAllBounds.contains(p);
        if (newClear != hoverClear || newCancelAll != hoverCancelAll) {
            hoverClear = newClear;
            hoverCancelAll = newCancelAll;
            repaint(topBarBounds);
        }
        setMouseCursor((newClear || newCancelAll) ? juce::MouseCursor::PointingHandCursor
                                                  : juce::MouseCursor::NormalCursor);
    }

    void mouseExit(const juce::MouseEvent&) override {
        hoverClear = hoverCancelAll = false;
        repaint(topBarBounds);
    }

    void mouseDown(const juce::MouseEvent& e) override {
        const auto p = e.getPosition();
        if (clearFinishedBounds.contains(p)) {
            SoundLibraryDownloadManager::getInstance().clearFinished();
            refreshJobs();
            return;
        }
        if (cancelAllBounds.contains(p)) {
            SoundLibraryDownloadManager::getInstance().cancelAll();
            refreshJobs();
        }
    }

private:
    static constexpr int kTopBarHeight = 44;
    static constexpr int kRowHeight = 64;
    static constexpr int kRowGap = 8;
    static constexpr int kPad = 18;

    class ListComponent : public juce::Component {
    public:
        explicit ListComponent(SoundLibraryQueuePanel& o) : owner(o) {}

        void updateSize(int width) {
            const int n = (int)owner.jobs.size();
            const int h = n == 0 ? 220 : kPad * 2 + n * kRowHeight + juce::jmax(0, n - 1) * kRowGap;
            setSize(juce::jmax(320, width), h);
        }

        juce::Rectangle<int> rowBounds(int index) const {
            return {kPad, kPad + index * (kRowHeight + kRowGap), getWidth() - kPad * 2, kRowHeight};
        }

        juce::Rectangle<int> primaryBtnBoundsForRow(juce::Rectangle<int> r) const {
            return r.reduced(14, 12).removeFromRight(88);
        }

        juce::Rectangle<int> secondaryBtnBoundsForRow(juce::Rectangle<int> r) const {
            auto right = r.reduced(14, 12);
            right.removeFromRight(88 + 6);
            return right.removeFromRight(76);
        }

        void paint(juce::Graphics& g) override {
            const auto text = ThemeManager::get(Theme::Role::text);
            const auto dim = ThemeManager::get(Theme::Role::textDim);
            const auto faint = ThemeManager::get(Theme::Role::textFaint);
            const auto accent = ThemeManager::get(Theme::Role::accent);
            const auto danger = ThemeManager::get(Theme::Role::danger);

            if (owner.jobs.empty()) {
                auto box = getLocalBounds().reduced(24, 36);
                g.setColour(dim);
                g.setFont(BoutiqueLookAndFeel::uiFont(15.0f, true));
                g.drawText(TR_ID("drawtext:e54c5441", "No active or recent downloads"), box.removeFromTop(24),
                           juce::Justification::centred, false);
                g.setColour(faint);
                g.setFont(BoutiqueLookAndFeel::uiFont(12.0f));
                g.drawText(TR_ID("drawtext:1e4c2c7b", "Open Get More Sounds to queue SoundFont banks for offline use."),
                           box.removeFromTop(20), juce::Justification::centred, false);
                return;
            }

            auto& store = SoundLibraryStore::getInstance();
            for (int i = 0; i < (int)owner.jobs.size(); ++i) {
                const auto& job = owner.jobs[(size_t)i];
                const auto r = rowBounds(i);
                const bool hovered = (hoverRow == i);

                g.setColour(ThemeManager::get(Theme::Role::panelAlt));
                g.fillRoundedRectangle(r.toFloat(), 6.0f);
                g.setColour(hovered ? ThemeManager::get(Theme::Role::borderStrong)
                                    : ThemeManager::get(Theme::Role::border));
                g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 6.0f, 1.0f);

                auto& manager = SoundLibraryDownloadManager::getInstance();
                const auto pri = primaryBtnBoundsForRow(r);
                const auto sec = secondaryBtnBoundsForRow(r);
                const bool isPaused = job.snapshot.stage == SoundDownloadStage::Cancelled &&
                                      manager.pausedPartBytes(job.id) > 0;
                auto left = r.reduced(14, 8).withTrimmedRight(pri.getWidth() + sec.getWidth() + 26);

                g.setColour(text);
                g.setFont(BoutiqueLookAndFeel::uiFont(13.5f, true));
                g.drawText(job.name, left.removeFromTop(20), juce::Justification::centredLeft, true);

                juce::String detail = job.snapshot.detail;
                if (job.snapshot.stage == SoundDownloadStage::Transferring &&
                    job.snapshot.bytesTotal > 0) {
                    const double doneMb = (double)job.snapshot.bytesDone / (1024.0 * 1024.0);
                    const double totalMb = (double)job.snapshot.bytesTotal / (1024.0 * 1024.0);
                    detail = juce::String(doneMb, 1) + " MB of " + juce::String(totalMb, 1) +
                             " MB  (" + detail + ")";
                } else if (job.snapshot.stage == SoundDownloadStage::Failed &&
                           job.snapshot.error.isNotEmpty()) {
                    detail = "Failed: " + job.snapshot.error;
                }

                g.setColour(job.snapshot.stage == SoundDownloadStage::Failed ? danger : dim);
                g.setFont(BoutiqueLookAndFeel::uiFont(11.5f));
                g.drawText(detail, left.removeFromTop(18), juce::Justification::centredLeft, true);

                auto bar = left.removeFromBottom(4).toFloat();
                g.setColour(ThemeManager::get(Theme::Role::sunken));
                g.fillRoundedRectangle(bar, 2.0f);
                if (job.snapshot.stage == SoundDownloadStage::Complete) {
                    g.setColour(accent);
                    g.fillRoundedRectangle(bar, 2.0f);
                } else if (job.snapshot.isActive()) {
                    g.setColour(accent);
                    if (job.snapshot.fraction > 0.0f) {
                        g.fillRoundedRectangle(
                            bar.withWidth(bar.getWidth() * juce::jlimit(0.0f, 1.0f, job.snapshot.fraction)),
                            2.0f);
                    } else {
                        const float segW = bar.getWidth() * 0.25f;
                        const float phase =
                            std::fmod((float)juce::Time::getMillisecondCounter() / 1100.0f, 1.0f);
                        const float x = bar.getX() - segW + (bar.getWidth() + segW) * phase;
                        juce::Graphics::ScopedSaveState ss(g);
                        g.reduceClipRegion(bar.toNearestInt());
                        g.fillRoundedRectangle(x, bar.getY(), segW, bar.getHeight(), 2.0f);
                    }
                }

                auto paintRowBtn = [&](juce::Rectangle<int> b, const juce::String& label,
                                       juce::Colour col, bool solid, bool hot) {
                    if (solid) {
                        g.setColour(hot ? col.brighter(0.15f) : col);
                        g.fillRoundedRectangle(b.toFloat(), 4.0f);
                        g.setColour(ThemeManager::get(Theme::Role::textOnAccent));
                    } else {
                        g.setColour(hot ? col.withAlpha(0.14f) : juce::Colours::transparentBlack);
                        g.fillRoundedRectangle(b.toFloat(), 4.0f);
                        g.setColour(hot ? col : ThemeManager::get(Theme::Role::border));
                        g.drawRoundedRectangle(b.toFloat().reduced(0.5f), 4.0f, 1.0f);
                        g.setColour(hot ? col : text);
                    }
                    g.setFont(BoutiqueLookAndFeel::condensedFont(10.0f, 0.10f));
                    g.drawText(label, b, juce::Justification::centred, false);
                };

                if (job.snapshot.isActive()) {
                    paintRowBtn(sec, "PAUSE", accent, false, hovered && hoverSecondary);
                    paintRowBtn(pri, "ABORT", danger, false, hovered && hoverPrimary);
                } else if (isPaused) {
                    paintRowBtn(sec, "RESUME", accent, true, hovered && hoverSecondary);
                    paintRowBtn(pri, "ABORT", danger, false, hovered && hoverPrimary);
                } else if (job.snapshot.stage == SoundDownloadStage::Complete &&
                           store.isInstalled(job.id)) {
                    paintRowBtn(pri, "PLAY", accent, true, hovered && hoverPrimary);
                } else if (job.snapshot.stage == SoundDownloadStage::Failed ||
                           job.snapshot.stage == SoundDownloadStage::Cancelled) {
                    paintRowBtn(pri, "RETRY", accent, false, hovered && hoverPrimary);
                }
            }
        }

        void mouseMove(const juce::MouseEvent& e) override {
            const auto p = e.getPosition();
            int newRow = -1;
            bool newPri = false, newSec = false;
            for (int i = 0; i < (int)owner.jobs.size(); ++i) {
                const auto r = rowBounds(i);
                if (r.contains(p)) {
                    newRow = i;
                    newPri = primaryBtnBoundsForRow(r).contains(p);
                    newSec = secondaryBtnBoundsForRow(r).contains(p);
                    break;
                }
            }
            if (newRow != hoverRow || newPri != hoverPrimary || newSec != hoverSecondary) {
                hoverRow = newRow;
                hoverPrimary = newPri;
                hoverSecondary = newSec;
                repaint();
            }
            setMouseCursor((newPri || newSec) ? juce::MouseCursor::PointingHandCursor
                                              : juce::MouseCursor::NormalCursor);
        }

        void mouseExit(const juce::MouseEvent&) override {
            hoverRow = -1;
            hoverPrimary = hoverSecondary = false;
            repaint();
        }

        void mouseDown(const juce::MouseEvent& e) override {
            const auto p = e.getPosition();
            auto& manager = SoundLibraryDownloadManager::getInstance();
            for (int i = 0; i < (int)owner.jobs.size(); ++i) {
                const auto r = rowBounds(i);
                if (!r.contains(p))
                    continue;
                const auto& job = owner.jobs[(size_t)i];
                const bool onPri = primaryBtnBoundsForRow(r).contains(p);
                const bool onSec = secondaryBtnBoundsForRow(r).contains(p);
                const bool isPaused = job.snapshot.stage == SoundDownloadStage::Cancelled &&
                                      manager.pausedPartBytes(job.id) > 0;

                if (job.snapshot.isActive()) {
                    if (onSec) {
                        manager.pause(job.id);
                        owner.refreshJobs();
                    } else if (onPri) {
                        manager.cancel(job.id);
                        owner.refreshJobs();
                    }
                } else if (isPaused) {
                    if (onSec && owner.actions.onRetry) {
                        owner.actions.onRetry(job.id);
                    } else if (onPri) {
                        manager.cancel(job.id);
                        owner.refreshJobs();
                    }
                } else if (onPri && job.snapshot.stage == SoundDownloadStage::Complete) {
                    if (owner.actions.onPlay)
                        owner.actions.onPlay(job.id);
                } else if (onPri && (job.snapshot.stage == SoundDownloadStage::Failed ||
                                     job.snapshot.stage == SoundDownloadStage::Cancelled)) {
                    if (owner.actions.onRetry)
                        owner.actions.onRetry(job.id);
                }
                return;
            }
        }

        SoundLibraryQueuePanel& owner;
        int hoverRow = -1;
        bool hoverPrimary = false;
        bool hoverSecondary = false;
    };

    Actions actions;
    std::vector<QueuedJobSummary> jobs;
    juce::Viewport viewport;
    std::unique_ptr<ListComponent> listComp;
    juce::Rectangle<int> topBarBounds, clearFinishedBounds, cancelAllBounds;
    bool hoverClear = false, hoverCancelAll = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SoundLibraryQueuePanel)
};

} // namespace Fanfare
