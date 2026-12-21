#pragma once

#include <JuceHeader.h>
#include "../../../I18n.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <map>
#include <set>
#include <vector>

#include "../../../BoutiqueLookAndFeel.h"
#include "../../../ThemeManager.h"
#include "../../../SoundLibrary/SoundLibraryCatalog.h"
#include "../../../SoundLibrary/SoundLibraryStore.h"
#include "../../../SoundLibrary/SoundLibraryUserPatches.h"
#include "QuadraCuratedLibrary.h"

namespace Fanfare {

struct QuickSf2Preset {
    int bank = 0;
    int program = 0;
    juce::String name;
};

/** Ultra-fast RIFF header scanner: skips over the massive `sdta` sample data
    chunk via file seek and reads ONLY the `pdta/phdr` preset table in < 2 ms. */
inline std::vector<QuickSf2Preset> readSf2PresetsFast(const juce::File& file) {
    std::vector<QuickSf2Preset> out;
    if (!file.existsAsFile())
        return out;

    if (file.hasFileExtension(".sfz")) {
        out.push_back({0, 0, juce::URL::removeEscapeChars(file.getFileNameWithoutExtension())});
        return out;
    }

    juce::FileInputStream in(file);
    if (!in.openedOk() || in.getTotalLength() < 12)
        return out;

    char riffId[4] = {};
    in.read(riffId, 4);
    if (std::memcmp(riffId, "RIFF", 4) != 0)
        return out;
    in.readInt(); // file size
    char sfbkId[4] = {};
    in.read(sfbkId, 4);
    if (std::memcmp(sfbkId, "sfbk", 4) != 0)
        return out;

    const juce::int64 totalLen = in.getTotalLength();
    while (!in.isExhausted() && in.getPosition() + 8 <= totalLen) {
        char chunkId[4] = {};
        if (in.read(chunkId, 4) != 4)
            break;
        const auto chunkSize = static_cast<juce::uint32>(in.readInt());
        const juce::int64 chunkStart = in.getPosition();
        const juce::int64 nextPos = chunkStart + static_cast<juce::int64>(chunkSize) + (chunkSize & 1u);

        if (std::memcmp(chunkId, "LIST", 4) == 0 && chunkSize >= 4) {
            char listType[4] = {};
            if (in.read(listType, 4) == 4 && std::memcmp(listType, "pdta", 4) == 0) {
                while (in.getPosition() + 8 <= nextPos) {
                    char subId[4] = {};
                    if (in.read(subId, 4) != 4)
                        break;
                    const auto subSize = static_cast<juce::uint32>(in.readInt());
                    const juce::int64 subStart = in.getPosition();
                    const juce::int64 subNext = subStart + static_cast<juce::int64>(subSize) + (subSize & 1u);
                    if (std::memcmp(subId, "phdr", 4) == 0 && subSize >= 38) {
                        constexpr int kMaxPhdrCount = 65536;
                        const int rawCount = static_cast<int>(juce::jmin<juce::uint32>(subSize / 38u, kMaxPhdrCount));
                        const int count = juce::jlimit(0, kMaxPhdrCount, rawCount);
                        out.reserve(static_cast<size_t>(juce::jmax(0, count - 1)));
                        for (int i = 0; i < count; ++i) {
                            char rec[38] = {};
                            if (in.read(rec, 38) != 38)
                                break;
                            char nameBuf[21] = {};
                            std::memcpy(nameBuf, rec, 20);
                            nameBuf[20] = '\0';
                            const juce::String pName = juce::String::fromUTF8(nameBuf).trim();
                            if (i == count - 1 && pName.equalsIgnoreCase("EOP"))
                                break;
                            const int prog = static_cast<int>(static_cast<uint8_t>(rec[20]) |
                                                              (static_cast<uint8_t>(rec[21]) << 8));
                            const int bank = static_cast<int>(static_cast<uint8_t>(rec[22]) |
                                                              (static_cast<uint8_t>(rec[23]) << 8));
                            out.push_back({bank, prog, pName.isNotEmpty() ? pName : "(unnamed)"});
                        }
                        break;
                    }
                    if (!in.setPosition(subNext))
                        break;
                }
                break;
            }
        }
        if (nextPos <= chunkStart || !in.setPosition(nextPos))
            break;
    }

    std::sort(out.begin(), out.end(), [](const QuickSf2Preset& a, const QuickSf2Preset& b) {
        if (a.bank != b.bank)
            return a.bank < b.bank;
        return a.program < b.program;
    });
    return out;
}

/** Searchable 2-column hardware popover for Quadra:
    Left column: organized packs (Featured / User Patches / SoundFont CD II / Local) + one-click Remove.
    Right column: live searchable preset list inside the selected pack (click to load & audition immediately). */
class QuadraSoundPickerPopover : public juce::Component {
public:
    struct Callbacks {
        std::function<void(const juce::File& file, int bank, int preset)> onSelectPreset;
        std::function<void(const UserSoundPatch& patch)> onSelectUserPatch;
        std::function<void()> onLoadFromDisk;
        std::function<void()> onDownloadPacks;
        std::function<void()> onLibraryChanged;
        std::function<void()> onClose;
    };

    QuadraSoundPickerPopover(int partIdx, const juce::File& currentFile, int currentBank,
                             int currentPreset, Callbacks cbs)
        : partIndex(partIdx), activeFile(currentFile), activeBank(currentBank),
          activePreset(currentPreset), callbacks(std::move(cbs)) {
        setWantsKeyboardFocus(true);

        searchBox.setTextToShowWhenEmpty("Search presets or patches...",
                                         ThemeManager::get(Theme::Role::textDim));
        searchBox.setFont(BoutiqueLookAndFeel::uiFont(12.5f));
        searchBox.setColour(juce::TextEditor::backgroundColourId, juce::Colour(0xFF0E131A));
        searchBox.setColour(juce::TextEditor::outlineColourId, juce::Colour(0xFF2B3542));
        searchBox.setColour(juce::TextEditor::focusedOutlineColourId, juce::Colour(0xFF64D8FF));
        searchBox.setColour(juce::TextEditor::textColourId, ThemeManager::get(Theme::Role::text));
        searchBox.onTextChange = [this] { rebuildRightList(); };
        searchBox.onEscapeKey = [this] {
            if (searchBox.getText().isNotEmpty())
                searchBox.clear();
            else if (callbacks.onClose)
                callbacks.onClose();
        };
        addAndMakeVisible(searchBox);

        diskBtn.setButtonText(TR_ID("button:18f7daa3", "Load .SF2 / .SFZ..."));
        diskBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF1F2732));
        diskBtn.onClick = [this] {
            if (callbacks.onLoadFromDisk)
                callbacks.onLoadFromDisk();
            if (callbacks.onClose)
                callbacks.onClose();
        };
        addAndMakeVisible(diskBtn);

        downloadBtn.setButtonText(TR_ID("button:0bf8905d", "Download Packs..."));
        downloadBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFFB35300));
        downloadBtn.onClick = [this] {
            if (callbacks.onDownloadPacks)
                callbacks.onDownloadPacks();
            if (callbacks.onClose)
                callbacks.onClose();
        };
        addAndMakeVisible(downloadBtn);

        doneBtn.setButtonText("Done");
        doneBtn.setColour(juce::TextButton::buttonColourId, juce::Colour(0xFF28557A));
        doneBtn.onClick = [this] {
            if (callbacks.onClose)
                callbacks.onClose();
        };
        addAndMakeVisible(doneBtn);

        hoverNoteLbl.setJustificationType(juce::Justification::centredLeft);
        hoverNoteLbl.setFont(BoutiqueLookAndFeel::uiFont(11.0f));
        hoverNoteLbl.setColour(juce::Label::textColourId, ThemeManager::get(Theme::Role::textDim));
        addAndMakeVisible(hoverNoteLbl);

        leftList = std::make_unique<LeftSourceList>(*this);
        leftViewport.setViewedComponent(leftList.get(), false);
        leftViewport.setScrollBarsShown(true, false);
        addAndMakeVisible(leftViewport);

        rightList = std::make_unique<RightPresetList>(*this);
        rightViewport.setViewedComponent(rightList.get(), false);
        rightViewport.setScrollBarsShown(true, false);
        addAndMakeVisible(rightViewport);

        reloadSources();
    }

    void focusSearch() { searchBox.grabKeyboardFocus(); }

    void paint(juce::Graphics& g) override {
        const auto r = getLocalBounds().toFloat();
        g.setColour(juce::Colour(0xFF131820));
        g.fillRoundedRectangle(r, 8.0f);
        g.setColour(juce::Colour(0xFF64D8FF).withAlpha(0.55f));
        g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.4f);

        // Header bar
        auto hdr = getLocalBounds().reduced(12, 8).removeFromTop(20);
        static constexpr const char* kLetters[4] = {"A", "B", "C", "D"};
        g.setColour(juce::Colour(0xFFE8C882));
        g.setFont(BoutiqueLookAndFeel::condensedFont(13.5f, 0.08f));
        g.drawText("PART " + juce::String(kLetters[juce::jlimit(0, 3, partIndex)]) +
                       "  -  SELECT PACK & PRESET",
                   hdr, juce::Justification::centredLeft, false);

        g.setColour(ThemeManager::get(Theme::Role::textDim));
        g.setFont(BoutiqueLookAndFeel::monoFont(9.5f));
        g.drawText(TR_ID("drawtext:7a7bf359", "Click any preset to audition live  |  X removes unused packs"),
                   hdr, juce::Justification::centredRight, false);

        // Column divider
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawVerticalLine(leftViewport.getRight() + 4, (float)leftViewport.getY(),
                           (float)leftViewport.getBottom());
    }

    void resized() override {
        auto b = getLocalBounds().reduced(12, 10);
        b.removeFromTop(22); // header title
        b.removeFromTop(4);

        searchBox.setBounds(b.removeFromTop(28));
        b.removeFromTop(8);

        auto footer = b.removeFromBottom(28);
        diskBtn.setBounds(footer.removeFromLeft(134));
        footer.removeFromLeft(6);
        downloadBtn.setBounds(footer.removeFromLeft(134));
        doneBtn.setBounds(footer.removeFromRight(76));
        footer.removeFromRight(10);
        hoverNoteLbl.setBounds(footer);
        b.removeFromBottom(8);

        const int leftW = juce::jlimit(196, 224, (b.getWidth() * 21) / 100);
        leftViewport.setBounds(b.removeFromLeft(leftW));
        b.removeFromLeft(9);
        rightViewport.setBounds(b);

        if (leftList != nullptr)
            leftList->setSize(juce::jmax(100, leftViewport.getMaximumVisibleWidth()),
                              leftList->preferredHeight());
        if (rightList != nullptr)
            rightList->setSize(juce::jmax(100, rightViewport.getMaximumVisibleWidth()),
                               rightList->preferredHeight());
    }

    bool keyPressed(const juce::KeyPress& key) override {
        if (key == juce::KeyPress::escapeKey) {
            if (callbacks.onClose)
                callbacks.onClose();
            return true;
        }
        return false;
    }

private:
    enum class SourceKind { Header, CuratedWorkstation, Bank, UserPatchesBucket, Cd2FolderToggle };

    struct SourceRow {
        SourceKind kind = SourceKind::Bank;
        juce::String label;
        juce::String subLabel;
        juce::File file;
        juce::String recordId;
        bool isFeatured = false;
        bool isCd2 = false;
    };

    static juce::String formatBankSize(juce::int64 bytes) {
        constexpr double kKiB = 1024.0;
        constexpr double kMiB = kKiB * 1024.0;
        if (bytes <= 0)
            return {};
        if (bytes < static_cast<juce::int64>(kMiB))
            return juce::String(juce::jmax(1, juce::roundToInt(static_cast<double>(bytes) / kKiB))) + " KB";
        return juce::String(juce::roundToInt(static_cast<double>(bytes) / kMiB)) + " MB";
    }

    static juce::String cleanDisplayName(const juce::String& raw) {
        auto s = juce::URL::removeEscapeChars(raw);
        s = s.replace("27s20", "'s ").replace("%20", " ").replaceCharacter('_', ' ').trim();
        return s;
    }

    static bool isFeaturedPack(const juce::String& id, const juce::String& lowerName) {
        if (id == "bank-essential-keys-v96" || id == "bank-fazioli-f308-v26" ||
            id == "bank-dsoundfont-v4" || id == "bank-yamaha-tyros-4" || id == "sfcd-ii-synth02s")
            return true;
        return lowerName.contains("essential keys") || lowerName.contains("2grands") ||
               lowerName.contains("fazioli") || lowerName.contains("dsoundfont") ||
               lowerName.contains("tyros 4") || lowerName.contains("nice-keys") ||
               lowerName.contains("chateau grand") || lowerName.contains("synth bank 2");
    }

    void reloadSources() {
        sourceRows.clear();
        auto& store = SoundLibraryStore::getInstance();
        store.refresh();
        const auto records = store.installed();
        auto& catalog = SoundLibraryCatalog::getInstance();

        std::map<juce::String, juce::String> sharedNames;
        for (const auto& bank : catalog.sf2Banks()) {
            if (const auto* rep = catalog.findById(bank.representativeId)) {
                const auto k = SoundLibraryStore::sharedBankKey(*rep).toLowerCase();
                if (k.isNotEmpty() && bank.name.isNotEmpty())
                    sharedNames[k] = bank.name;
            }
        }

        std::vector<SourceRow> featured, cd2, localOthers;
        std::set<juce::String> seenPaths;
        curatedTwoGrandsFile = juce::File();
        curatedNiceInstFile = juce::File();
        for (const auto& rec : records) {
            const juce::File f(rec.primaryFile);
            if (!f.existsAsFile() || (!f.hasFileExtension(".sf2") && !f.hasFileExtension(".sfz")))
                continue;
            const auto pathKey = f.getFullPathName().toLowerCase();
            if (seenPaths.count(pathKey) > 0)
                continue;
            seenPaths.insert(pathKey);
            if (!curatedTwoGrandsFile.existsAsFile() && fileMatchesCuratedPack(f, CuratedPack::TwoGrands))
                curatedTwoGrandsFile = f;
            if (!curatedNiceInstFile.existsAsFile() && fileMatchesCuratedPack(f, CuratedPack::NiceInstruments))
                curatedNiceInstFile = f;

            juce::String label;
            if (rec.sharedBank) {
                const auto stem = f.getFileNameWithoutExtension().toLowerCase();
                const auto it = sharedNames.find(stem);
                label = (it != sharedNames.end())
                            ? it->second
                            : rec.attribution.mediaTitle.upToLastOccurrenceOf(".", false, false);
                if (label.isEmpty())
                    label = rec.name;
            } else {
                label = rec.name;
            }
            label = cleanDisplayName(label);
            if (label.isEmpty())
                label = cleanDisplayName(f.getFileNameWithoutExtension());

            SourceRow row;
            row.kind = SourceKind::Bank;
            row.label = label;
            row.subLabel = formatBankSize(f.getSize());
            row.file = f;
            row.recordId = rec.id;

            const auto lower = label.toLowerCase();
            row.isCd2 = lower.contains("soundfont cd ii") && !lower.contains("synth bank 2");
            row.isFeatured = !row.isCd2 && isFeaturedPack(rec.id, lower);

            if (row.isFeatured)
                featured.push_back(std::move(row));
            else if (row.isCd2)
                cd2.push_back(std::move(row));
            else
                localOthers.push_back(std::move(row));
        }

        auto byName = [](const SourceRow& a, const SourceRow& b) {
            return a.label.compareIgnoreCase(b.label) < 0;
        };
        std::sort(featured.begin(), featured.end(), byName);
        std::sort(cd2.begin(), cd2.end(), byName);
        std::sort(localOthers.begin(), localOthers.end(), byName);

        // Unified Curated Workstation view (all 8 groups open across 3 columns)
        const int curatedPacksInstalled =
            (curatedTwoGrandsFile.existsAsFile() ? 1 : 0) +
            (curatedNiceInstFile.existsAsFile() ? 1 : 0);
        if (curatedPacksInstalled > 0) {
            sourceRows.push_back({SourceKind::Header, "WORKSTATION", {}, {}, {}, false, false});
            sourceRows.push_back({SourceKind::CuratedWorkstation,
                                  "Curated Library",
                                  juce::String(curatedPacksInstalled) + "/2 packs",
                                  {}, {}, true, false});
        }

        if (!featured.empty()) {
            sourceRows.push_back({SourceKind::Header, "FEATURED PACKS", {}, {}, {}, false, false});
            for (auto& r : featured)
                sourceRows.push_back(std::move(r));
        }

        // Saved User Patches bucket
        auto& upStore = UserSoundPatchStore::getInstance();
        upStore.refresh(store.libraryRoot());
        cachedUserPatches = upStore.patches();
        if (!cachedUserPatches.empty()) {
            sourceRows.push_back({SourceKind::Header, "MY SAVED PATCHES", {}, {}, {}, false, false});
            sourceRows.push_back({SourceKind::UserPatchesBucket,
                                  "User Patches (" + juce::String((int)cachedUserPatches.size()) + ")",
                                  {}, {}, {}, false, false});
        }

        if (!localOthers.empty()) {
            sourceRows.push_back({SourceKind::Header, "OTHER LOCAL BANKS", {}, {}, {}, false, false});
            for (auto& r : localOthers)
                sourceRows.push_back(std::move(r));
        }

        if (!cd2.empty()) {
            sourceRows.push_back({SourceKind::Cd2FolderToggle,
                                  juce::String(cd2Expanded ? "v  " : ">  ") + "SoundFont CD II (" +
                                      juce::String((int)cd2.size()) + " banks)",
                                  {}, {}, {}, false, true});
            if (cd2Expanded) {
                for (auto& r : cd2)
                    sourceRows.push_back(std::move(r));
            }
        }

        // Default to Curated Library whenever installed; otherwise currently loaded bank
        int pickIdx = -1;
        for (int i = 0; i < (int)sourceRows.size(); ++i) {
            if (sourceRows[(size_t)i].kind == SourceKind::CuratedWorkstation) {
                pickIdx = i;
                break;
            }
        }
        if (pickIdx < 0 && activeFile.existsAsFile()) {
            for (int i = 0; i < (int)sourceRows.size(); ++i) {
                if (sourceRows[(size_t)i].kind == SourceKind::Bank &&
                    sourceRows[(size_t)i].file == activeFile) {
                    pickIdx = i;
                    break;
                }
            }
        }
        if (pickIdx < 0) {
            for (int i = 0; i < (int)sourceRows.size(); ++i) {
                if (sourceRows[(size_t)i].kind == SourceKind::Bank ||
                    sourceRows[(size_t)i].kind == SourceKind::UserPatchesBucket) {
                    pickIdx = i;
                    break;
                }
            }
        }
        selectSourceRow(pickIdx);
        if (leftList != nullptr) {
            leftList->setSize(juce::jmax(100, leftViewport.getMaximumVisibleWidth()),
                              leftList->preferredHeight());
            leftList->repaint();
        }
    }

    void selectSourceRow(int idx) {
        if (idx < 0 || idx >= (int)sourceRows.size()) {
            selectedSourceIdx = -1;
            loadedPresetsForSource.clear();
            rebuildRightList();
            return;
        }
        const auto& row = sourceRows[(size_t)idx];
        if (row.kind == SourceKind::Cd2FolderToggle) {
            cd2Expanded = !cd2Expanded;
            reloadSources();
            return;
        }
        if (row.kind == SourceKind::Header)
            return;

        selectedSourceIdx = idx;
        if (row.kind == SourceKind::Bank) {
            const auto key = row.file.getFullPathName().toLowerCase();
            auto it = presetCache.find(key);
            if (it == presetCache.end())
                it = presetCache.emplace(key, readSf2PresetsFast(row.file)).first;
            loadedPresetsForSource = it->second;
        } else {
            loadedPresetsForSource.clear();
        }
        rebuildRightList();
        if (leftList != nullptr)
            leftList->repaint();
    }

    juce::File fileForCuratedPack(CuratedPack pack) const {
        return (pack == CuratedPack::TwoGrands) ? curatedTwoGrandsFile : curatedNiceInstFile;
    }

    struct CuratedColumnCell {
        bool isHeader = false;
        int groupIndex = 0;
        const CuratedQuadraPreset* preset = nullptr;
    };

    void rebuildRightList() {
        filteredPresets.clear();
        filteredUserPatches.clear();
        for (auto& col : curatedColumns)
            col.clear();
        const auto q = searchBox.getText().trim().toLowerCase();

        const bool hasSel = (selectedSourceIdx >= 0 && selectedSourceIdx < (int)sourceRows.size());
        const auto kind = hasSel ? sourceRows[(size_t)selectedSourceIdx].kind : SourceKind::Bank;

        if (kind == SourceKind::CuratedWorkstation) {
            const auto& all = curatedQuadraPresets();
            for (int g = 0; g < (int)kCuratedQuadraGroups.size(); ++g) {
                std::vector<const CuratedQuadraPreset*> matches;
                const auto grpTitle = juce::String(kCuratedQuadraGroups[(size_t)g].title).toLowerCase();
                for (const auto& item : all) {
                    if (item.group != g)
                        continue;
                    if (q.isEmpty() ||
                        juce::String(item.name).toLowerCase().contains(q) ||
                        juce::String(item.note).toLowerCase().contains(q) ||
                        grpTitle.contains(q)) {
                        matches.push_back(&item);
                    }
                }
                if (matches.empty())
                    continue;
                auto& col = curatedColumns[(size_t)juce::jlimit(0, 2, kCuratedQuadraGroups[(size_t)g].column)];
                col.push_back({true, g, nullptr});
                for (const auto* m : matches)
                    col.push_back({false, g, m});
            }
        } else if (kind == SourceKind::UserPatchesBucket) {
            for (const auto& up : cachedUserPatches) {
                if (q.isEmpty() || up.name.toLowerCase().contains(q) ||
                    up.bankName.toLowerCase().contains(q))
                    filteredUserPatches.push_back(up);
            }
        } else {
            for (const auto& pr : loadedPresetsForSource) {
                const auto entry = juce::String(pr.bank) + ":" + juce::String(pr.program) + " " + pr.name;
                if (q.isEmpty() || entry.toLowerCase().contains(q))
                    filteredPresets.push_back(pr);
            }
        }

        if (rightList != nullptr) {
            rightList->setSize(juce::jmax(100, rightViewport.getMaximumVisibleWidth()),
                               rightList->preferredHeight());
            rightList->repaint();
        }
    }

    void confirmDeleteBank(int rowIdx) {
        if (rowIdx < 0 || rowIdx >= (int)sourceRows.size())
            return;
        const auto row = sourceRows[(size_t)rowIdx];
        if (row.kind != SourceKind::Bank || !row.file.existsAsFile())
            return;

        auto& upStore = UserSoundPatchStore::getInstance();
        const auto dependents = upStore.patchesForFile(row.file.getFullPathName());
        juce::String msg = "Remove \"" + row.label + "\" (" + row.subLabel + ") from your local library?\n"
                           "This deletes the .sf2 file from disk (you can re-download it anytime).";
        if (!dependents.empty()) {
            msg << "\n\nWarning: " << juce::String((int)dependents.size())
                << " saved User Patch" << (dependents.size() == 1 ? "" : "es")
                << " use this bank and will also be removed.";
        }

        auto* alert = new juce::AlertWindow("Remove Sample Bank?", msg, juce::MessageBoxIconType::WarningIcon);
        alert->addButton("Remove Bank", 1);
        alert->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));

        juce::Component::SafePointer<QuadraSoundPickerPopover> safe(this);
        alert->enterModalState(
            true,
            juce::ModalCallbackFunction::create([safe, alert, row](int res) {
                std::unique_ptr<juce::AlertWindow> guard(alert);
                if (safe == nullptr || res != 1)
                    return;
                auto& store = SoundLibraryStore::getInstance();
                const auto targetNorm = row.file.getFullPathName().replaceCharacter('\\', '/');
                for (const auto& rec : store.installed()) {
                    const auto rp = juce::File(rec.primaryFile).getFullPathName().replaceCharacter('\\', '/');
                    if (rp.equalsIgnoreCase(targetNorm))
                        store.removeInstalled(rec.id);
                }
                if (row.file.existsAsFile())
                    row.file.deleteFile();
                UserSoundPatchStore::getInstance().removePatchesForFile(row.file.getFullPathName());
                safe->presetCache.erase(row.file.getFullPathName().toLowerCase());
                safe->reloadSources();
                if (safe->callbacks.onLibraryChanged)
                    safe->callbacks.onLibraryChanged();
            }));
    }

    struct LeftSourceList : public juce::Component {
        explicit LeftSourceList(QuadraSoundPickerPopover& o) : owner(o) {}
        static constexpr int kRowH = 26;
        int hoverRow = -1;
        bool hoverDel = false;

        int preferredHeight() const { return juce::jmax(120, (int)owner.sourceRows.size() * kRowH + 8); }

        juce::Rectangle<int> delRectForRow(int i) const {
            return {getWidth() - 24, i * kRowH + 4, 18, kRowH - 8};
        }

        void paint(juce::Graphics& g) override {
            g.fillAll(juce::Colour(0xFF0E131A));
            for (int i = 0; i < (int)owner.sourceRows.size(); ++i) {
                const auto& r = owner.sourceRows[(size_t)i];
                const auto box = juce::Rectangle<int>(2, i * kRowH + 2, getWidth() - 4, kRowH - 2);
                if (r.kind == SourceKind::Header) {
                    g.setColour(juce::Colour(0xFFE8C882).withAlpha(0.85f));
                    g.setFont(BoutiqueLookAndFeel::monoFont(8.8f, true));
                    g.drawText(r.label, box.reduced(6, 0), juce::Justification::centredLeft, false);
                    continue;
                }
                const bool sel = (i == owner.selectedSourceIdx);
                const bool hov = (i == hoverRow);
                if (sel) {
                    g.setColour(juce::Colour(0xFF1F384C));
                    g.fillRoundedRectangle(box.toFloat(), 4.0f);
                    g.setColour(juce::Colour(0xFF64D8FF).withAlpha(0.65f));
                    g.drawRoundedRectangle(box.toFloat().reduced(0.5f), 4.0f, 1.0f);
                } else if (hov) {
                    g.setColour(juce::Colours::white.withAlpha(0.06f));
                    g.fillRoundedRectangle(box.toFloat(), 4.0f);
                }

                const bool showDel = (r.kind == SourceKind::Bank && (hov || sel));
                auto textArea = box.reduced(8, 0).withTrimmedRight(showDel ? 22 : 0);
                if (r.subLabel.isNotEmpty() && !showDel) {
                    g.setColour(ThemeManager::get(Theme::Role::textDim));
                    g.setFont(BoutiqueLookAndFeel::monoFont(8.5f));
                    g.drawText(r.subLabel, textArea.removeFromRight(46),
                               juce::Justification::centredRight, false);
                }
                g.setColour(r.kind == SourceKind::Cd2FolderToggle
                                ? juce::Colour(0xFFE8C882)
                                : (sel ? juce::Colour(0xFF9BE8FF) : ThemeManager::get(Theme::Role::text)));
                g.setFont(BoutiqueLookAndFeel::uiFont(11.5f, sel));
                g.drawText(r.label, textArea, juce::Justification::centredLeft, true);

                if (showDel) {
                    const auto dr = delRectForRow(i).toFloat();
                    g.setColour(hoverDel && hov ? ThemeManager::get(Theme::Role::danger)
                                                : ThemeManager::get(Theme::Role::textDim));
                    g.setFont(BoutiqueLookAndFeel::monoFont(10.5f, true));
                    g.drawText("x", dr, juce::Justification::centred, false);
                }
            }
        }

        void mouseMove(const juce::MouseEvent& e) override {
            const int r = e.y / kRowH;
            const bool hd = (r >= 0 && r < (int)owner.sourceRows.size() &&
                             owner.sourceRows[(size_t)r].kind == SourceKind::Bank &&
                             delRectForRow(r).contains(e.getPosition()));
            if (r != hoverRow || hd != hoverDel) {
                hoverRow = r;
                hoverDel = hd;
                repaint();
            }
        }

        void mouseExit(const juce::MouseEvent&) override {
            hoverRow = -1;
            hoverDel = false;
            repaint();
        }

        void mouseDown(const juce::MouseEvent& e) override {
            const int r = e.y / kRowH;
            if (r < 0 || r >= (int)owner.sourceRows.size())
                return;
            if (owner.sourceRows[(size_t)r].kind == SourceKind::Bank &&
                (delRectForRow(r).contains(e.getPosition()) || e.mods.isPopupMenu())) {
                owner.confirmDeleteBank(r);
                return;
            }
            owner.selectSourceRow(r);
        }

        QuadraSoundPickerPopover& owner;
    };

    struct RightPresetList : public juce::Component {
        explicit RightPresetList(QuadraSoundPickerPopover& o) : owner(o) {}
        static constexpr int kRowH = 20;
        static constexpr int kColGap = 8;
        int hoverCol = -1;
        int hoverRow = -1;

        SourceKind currentKind() const {
            if (owner.selectedSourceIdx >= 0 &&
                owner.selectedSourceIdx < (int)owner.sourceRows.size())
                return owner.sourceRows[(size_t)owner.selectedSourceIdx].kind;
            return SourceKind::Bank;
        }

        int columnCount() const {
            if (currentKind() == SourceKind::CuratedWorkstation)
                return 3;
            const int w = getWidth();
            if (w >= 860) return 3;
            if (w >= 460) return 2;
            return 1;
        }

        int flatItemCount() const {
            const auto k = currentKind();
            if (k == SourceKind::UserPatchesBucket)
                return (int)owner.filteredUserPatches.size();
            if (k == SourceKind::Bank)
                return (int)owner.filteredPresets.size();
            return 0;
        }

        int flatRowsPerCol(int cols) const {
            const int n = flatItemCount();
            return cols > 0 ? (n + cols - 1) / cols : n;
        }

        int preferredHeight() const {
            if (currentKind() == SourceKind::CuratedWorkstation) {
                int maxRows = 0;
                for (const auto& c : owner.curatedColumns)
                    maxRows = juce::jmax(maxRows, (int)c.size());
                return juce::jmax(160, maxRows * kRowH + 10);
            }
            const int cols = columnCount();
            return juce::jmax(160, flatRowsPerCol(cols) * kRowH + 10);
        }

        void paint(juce::Graphics& g) override {
            g.fillAll(juce::Colour(0xFF0E131A));
            const auto kind = currentKind();
            const int cols = columnCount();
            const int colW = juce::jmax(120, (getWidth() - kColGap * (cols - 1) - 4) / cols);

            if (kind == SourceKind::CuratedWorkstation) {
                bool any = false;
                for (int c = 0; c < 3; ++c) {
                    const auto& cells = owner.curatedColumns[(size_t)c];
                    if (!cells.empty())
                        any = true;
                    const int x0 = 2 + c * (colW + kColGap);
                    if (c > 0) {
                        g.setColour(juce::Colours::white.withAlpha(0.05f));
                        g.drawVerticalLine(x0 - kColGap / 2, 4.0f, (float)getHeight() - 4.0f);
                    }
                    for (int r = 0; r < (int)cells.size(); ++r) {
                        const auto& cell = cells[(size_t)r];
                        const auto box = juce::Rectangle<int>(x0, r * kRowH + 2, colW, kRowH - 1);
                        if (cell.isHeader) {
                            const auto& grp = kCuratedQuadraGroups[(size_t)cell.groupIndex];
                            const auto accent = juce::Colour(grp.accentArgb);
                            g.setColour(accent.withAlpha(0.14f));
                            g.fillRoundedRectangle(box.toFloat().reduced(0.0f, 1.0f), 3.0f);
                            g.setColour(accent);
                            g.setFont(BoutiqueLookAndFeel::monoFont(8.8f, true));
                            g.drawText(grp.title, box.reduced(6, 0), juce::Justification::centredLeft, false);
                            continue;
                        }
                        if (cell.preset == nullptr)
                            continue;
                        const auto& pr = *cell.preset;
                        const auto packFile = owner.fileForCuratedPack(pr.pack);
                        const bool installed = packFile.existsAsFile();
                        const bool isActive = installed &&
                                              packFile == owner.activeFile &&
                                              pr.bank == owner.activeBank &&
                                              pr.program == owner.activePreset;
                        const bool isHov = (c == hoverCol && r == hoverRow);

                        if (isActive) {
                            g.setColour(juce::Colour(0xFF28557A).withAlpha(0.85f));
                            g.fillRoundedRectangle(box.toFloat(), 3.0f);
                            g.setColour(juce::Colour(0xFF64D8FF).withAlpha(0.65f));
                            g.drawRoundedRectangle(box.toFloat().reduced(0.5f), 3.0f, 0.9f);
                        } else if (isHov) {
                            g.setColour(juce::Colours::white.withAlpha(installed ? 0.08f : 0.04f));
                            g.fillRoundedRectangle(box.toFloat(), 3.0f);
                        }

                        auto inner = box.reduced(6, 0);
                        if (pr.isStar) {
                            const auto dotRect = inner.removeFromLeft(10).withSizeKeepingCentre(5, 5).toFloat();
                            g.setColour(installed ? juce::Colour(0xFFFFAA33) : juce::Colour(0xFF6A6E75));
                            g.fillEllipse(dotRect);
                        } else {
                            inner.removeFromLeft(10);
                        }

                        if (!installed) {
                            g.setColour(ThemeManager::get(Theme::Role::textDim).withAlpha(0.65f));
                            g.setFont(BoutiqueLookAndFeel::monoFont(8.0f));
                            g.drawText(TR_ID("drawtext:596e5dc3", "GET PACK"), inner.removeFromRight(48),
                                       juce::Justification::centredRight, false);
                        }

                        g.setColour(isActive ? juce::Colours::white
                                             : (installed ? ThemeManager::get(Theme::Role::text)
                                                          : ThemeManager::get(Theme::Role::textDim).withAlpha(0.55f)));
                        g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, isActive || pr.isStar));
                        g.drawText(pr.name, inner, juce::Justification::centredLeft, true);
                    }
                }
                if (!any) {
                    g.setColour(ThemeManager::get(Theme::Role::textDim));
                    g.setFont(BoutiqueLookAndFeel::uiFont(12.0f));
                    g.drawText(TR_ID("drawtext:3b156d01", "No curated presets match."), getLocalBounds().reduced(12),
                               juce::Justification::centred, false);
                }
                return;
            }

            const int n = flatItemCount();
            if (n == 0) {
                g.setColour(ThemeManager::get(Theme::Role::textDim));
                g.setFont(BoutiqueLookAndFeel::uiFont(12.0f));
                g.drawText(TR_ID("drawtext:28e7b73f", "No presets match."), getLocalBounds().reduced(12),
                           juce::Justification::centred, false);
                return;
            }

            const bool isUserBucket = (kind == SourceKind::UserPatchesBucket);
            const int rowsPerCol = juce::jmax(1, flatRowsPerCol(cols));

            for (int c = 1; c < cols; ++c) {
                const int divX = 2 + c * (colW + kColGap) - kColGap / 2;
                g.setColour(juce::Colours::white.withAlpha(0.05f));
                g.drawVerticalLine(divX, 4.0f, (float)getHeight() - 4.0f);
            }

            for (int i = 0; i < n; ++i) {
                const int c = i / rowsPerCol;
                const int r = i % rowsPerCol;
                const int x0 = 2 + c * (colW + kColGap);
                const auto box = juce::Rectangle<int>(x0, r * kRowH + 2, colW, kRowH - 1);

                bool isActive = false;
                if (!isUserBucket && owner.selectedSourceIdx >= 0) {
                    const auto& pr = owner.filteredPresets[(size_t)i];
                    isActive = (owner.sourceRows[(size_t)owner.selectedSourceIdx].file == owner.activeFile &&
                                pr.bank == owner.activeBank && pr.program == owner.activePreset);
                }
                if (isActive) {
                    g.setColour(juce::Colour(0xFF28557A).withAlpha(0.80f));
                    g.fillRoundedRectangle(box.toFloat(), 3.0f);
                } else if (c == hoverCol && r == hoverRow) {
                    g.setColour(juce::Colours::white.withAlpha(0.07f));
                    g.fillRoundedRectangle(box.toFloat(), 3.0f);
                }

                auto inner = box.reduced(6, 0);
                if (isUserBucket) {
                    const auto& up = owner.filteredUserPatches[(size_t)i];
                    g.setColour(ThemeManager::get(Theme::Role::text));
                    g.setFont(BoutiqueLookAndFeel::uiFont(11.0f));
                    g.drawText(up.name, inner, juce::Justification::centredLeft, true);
                } else {
                    const auto& pr = owner.filteredPresets[(size_t)i];
                    g.setColour(juce::Colour(0xFF64D8FF).withAlpha(0.75f));
                    g.setFont(BoutiqueLookAndFeel::monoFont(8.8f));
                    g.drawText(juce::String(pr.bank) + ":" + juce::String(pr.program),
                               inner.removeFromLeft(36), juce::Justification::centredLeft, false);
                    g.setColour(isActive ? juce::Colours::white : ThemeManager::get(Theme::Role::text));
                    g.setFont(BoutiqueLookAndFeel::uiFont(11.0f, isActive));
                    g.drawText(pr.name, inner, juce::Justification::centredLeft, true);
                }
            }
        }

        void hitTestCell(juce::Point<int> pos, int& outCol, int& outRow) const {
            if (pos.x < 2 || pos.y < 2) {
                outCol = -1;
                outRow = -1;
                return;
            }
            const int cols = columnCount();
            const int colW = juce::jmax(120, (getWidth() - kColGap * (cols - 1) - 4) / cols);
            const int stepX = colW + kColGap;
            const int c = (pos.x - 2) / juce::jmax(1, stepX);
            if (c < 0 || c >= cols) {
                outCol = -1;
                outRow = -1;
                return;
            }
            outCol = c;
            outRow = (pos.y - 2) / kRowH;
            if (outRow < 0) {
                outCol = -1;
                outRow = -1;
            }
        }

        void mouseMove(const juce::MouseEvent& e) override {
            int c = -1, r = -1;
            hitTestCell(e.getPosition(), c, r);
            if (c != hoverCol || r != hoverRow) {
                hoverCol = c;
                hoverRow = r;
                if (currentKind() == SourceKind::CuratedWorkstation &&
                    c >= 0 && c < 3 && r >= 0 && r < (int)owner.curatedColumns[(size_t)c].size()) {
                    const auto& cell = owner.curatedColumns[(size_t)c][(size_t)r];
                    if (!cell.isHeader && cell.preset != nullptr)
                        owner.hoverNoteLbl.setText(cell.preset->note, juce::dontSendNotification);
                    else
                        owner.hoverNoteLbl.setText({}, juce::dontSendNotification);
                } else {
                    owner.hoverNoteLbl.setText({}, juce::dontSendNotification);
                }
                repaint();
            }
        }

        void mouseExit(const juce::MouseEvent&) override {
            hoverCol = -1;
            hoverRow = -1;
            owner.hoverNoteLbl.setText({}, juce::dontSendNotification);
            repaint();
        }

        void mouseDown(const juce::MouseEvent& e) override {
            int c = -1, r = -1;
            hitTestCell(e.getPosition(), c, r);
            const auto kind = currentKind();

            if (kind == SourceKind::CuratedWorkstation) {
                if (c < 0 || c >= 3 || r < 0 || r >= (int)owner.curatedColumns[(size_t)c].size())
                    return;
                const auto& cell = owner.curatedColumns[(size_t)c][(size_t)r];
                if (cell.isHeader || cell.preset == nullptr)
                    return;
                const auto& pr = *cell.preset;
                const auto packFile = owner.fileForCuratedPack(pr.pack);
                if (!packFile.existsAsFile()) {
                    if (owner.callbacks.onDownloadPacks)
                        owner.callbacks.onDownloadPacks();
                    if (owner.callbacks.onClose)
                        owner.callbacks.onClose();
                    return;
                }
                owner.activeFile = packFile;
                owner.activeBank = pr.bank;
                owner.activePreset = pr.program;
                if (owner.callbacks.onSelectPreset)
                    owner.callbacks.onSelectPreset(packFile, pr.bank, pr.program);
                repaint();
                return;
            }

            const int cols = columnCount();
            const int rowsPerCol = juce::jmax(1, flatRowsPerCol(cols));
            const int idx = c * rowsPerCol + r;
            if (idx < 0 || idx >= flatItemCount())
                return;
            if (owner.selectedSourceIdx < 0 || owner.selectedSourceIdx >= (int)owner.sourceRows.size())
                return;
            const auto& src = owner.sourceRows[(size_t)owner.selectedSourceIdx];
            if (src.kind == SourceKind::UserPatchesBucket) {
                if (owner.callbacks.onSelectUserPatch)
                    owner.callbacks.onSelectUserPatch(owner.filteredUserPatches[(size_t)idx]);
                if (owner.callbacks.onClose)
                    owner.callbacks.onClose();
                return;
            }
            const auto& pr = owner.filteredPresets[(size_t)idx];
            owner.activeFile = src.file;
            owner.activeBank = pr.bank;
            owner.activePreset = pr.program;
            if (owner.callbacks.onSelectPreset)
                owner.callbacks.onSelectPreset(src.file, pr.bank, pr.program);
            repaint();
        }

        QuadraSoundPickerPopover& owner;
    };

    int partIndex = 0;
    juce::File activeFile;
    int activeBank = 0;
    int activePreset = 0;
    Callbacks callbacks;

    bool cd2Expanded = false;
    int selectedSourceIdx = -1;
    std::vector<SourceRow> sourceRows;
    std::vector<UserSoundPatch> cachedUserPatches;
    std::vector<QuickSf2Preset> loadedPresetsForSource;
    std::vector<QuickSf2Preset> filteredPresets;
    std::vector<UserSoundPatch> filteredUserPatches;
    std::array<std::vector<CuratedColumnCell>, 3> curatedColumns;
    juce::File curatedTwoGrandsFile, curatedNiceInstFile;
    std::map<juce::String, std::vector<QuickSf2Preset>> presetCache;

    juce::TextEditor searchBox;
    juce::Label hoverNoteLbl;
    juce::Viewport leftViewport, rightViewport;
    std::unique_ptr<LeftSourceList> leftList;
    std::unique_ptr<RightPresetList> rightList;
    juce::TextButton diskBtn, downloadBtn, doneBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(QuadraSoundPickerPopover)
};

} // namespace Fanfare
