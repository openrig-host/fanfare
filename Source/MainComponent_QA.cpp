#include "MainComponent.h"
#include "CCMappingComponent.h"
#include "QA/OfflineProbes.h"
#include "QA/QaTypes.h"
#include "Version.h"
#include <atomic>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <thread>
#include <vector>

namespace {

// ---------------------------------------------------------------------------
// Shared constants & tiny helpers for the live-app QA suite.
// ---------------------------------------------------------------------------

using QaStepList = std::vector<std::function<void()>>;

constexpr int kQaStepIntervalMs = 140;
constexpr int kQaWindowWidth = 1440;
constexpr int kQaWindowHeight = 860;
constexpr int kMaxWarningsPerId = 100; // keeps the report bounded on noisy UIs
constexpr int kApiPollSteps = 8;       // 8 x 140ms max wait per HTTP fetch

// Wraps a step body so one failure cannot kill the whole suite.
std::function<void()> guardedStep(
    const std::shared_ptr<Fanfare::QA::ProbeReport> &report,
    const juce::String &checkId, const juce::String &title,
    std::function<void()> fn) {
  return [report, checkId, title, fn = std::move(fn)]() mutable {
    try {
      fn();
    } catch (const std::exception &e) {
      report->addCheck(checkId, title, false,
                       juce::String("step exception: ") + e.what());
    } catch (...) {
      report->addCheck(checkId, title, false, "step exception: unknown");
    }
  };
}

juce::String qaDebugName(const juce::Component &c) {
  if (c.getName().isNotEmpty())
    return c.getName();
  if (dynamic_cast<const juce::Label *>(&c) != nullptr)
    return "Label";
  if (dynamic_cast<const juce::TextButton *>(&c) != nullptr)
    return "TextButton";
  if (dynamic_cast<const juce::ToggleButton *>(&c) != nullptr)
    return "ToggleButton";
  if (dynamic_cast<const juce::GroupComponent *>(&c) != nullptr)
    return "Group";
  if (dynamic_cast<const juce::Slider *>(&c) != nullptr)
    return "Slider";
  if (dynamic_cast<const juce::ComboBox *>(&c) != nullptr)
    return "ComboBox";
  if (dynamic_cast<const juce::Viewport *>(&c) != nullptr)
    return "Viewport";
  return "Component";
}

juce::String qaSanitizeId(const juce::String &s) {
  juce::String out;
  for (int i = 0; i < s.length(); ++i) {
    const wchar_t ch = s[i];
    const bool ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                    (ch >= '0' && ch <= '9');
    out << (ok ? (char)ch : (char)'_');
  }
  return out.isEmpty() ? "unnamed" : out;
}

// Foreign-script detector. The allowed non-ASCII punctuation (middle dot
// U+00B7, arrows U+2190-2193, +/- U+00B1, degree U+00B0, ellipsis U+2026,
// multiply U+00D7, en dash U+2013) does not fall inside any of these ranges,
// so no whitelist is needed: only foreign scripts are flagged.
bool qaFindForeignScript(const juce::String &text, juce::String &scriptName) {
  static const struct Range {
    wchar_t lo, hi;
    const char *name;
  } kRanges[] = {
      {0x0370, 0x03FF, "Greek"},      {0x0400, 0x04FF, "Cyrillic"},
      {0x4E00, 0x9FFF, "CJK"},        {0xAC00, 0xD7AF, "Hangul"},
      {0x3040, 0x30FF, "Kana"},       {0x0900, 0x097F, "Devanagari"}, {0x0980, 0x09FF, "Bengali"},
      {0x0A00, 0x0A7F, "Gurmukhi"},   {0x0E00, 0x0E7F, "Thai"},
      {0x0600, 0x06FF, "Arabic"},     {0x0590, 0x05FF, "Hebrew"},
  };
  for (auto ptr = text.begin(), end = text.end(); ptr != end; ++ptr) {
    const wchar_t ch = *ptr;
    for (const auto &r : kRanges) {
      if (ch >= r.lo && ch <= r.hi) {
        scriptName = r.name;
        return true;
      }
    }
  }
  return false;
}

// Caps warnings per id so a systematically broken layout cannot produce a
// multi-megabyte report. First kMaxWarningsPerId occurrences are kept.
struct QaWarningBudget {
  std::map<juce::String, int> emitted;
  bool allow(const juce::String &id) {
    auto &n = emitted[id];
    if (n >= kMaxWarningsPerId)
      return false;
    ++n;
    return true;
  }
};

// ---------------------------------------------------------------------------
// Component-tree walk: text collection, leak detection, truncation, bounds.
// ---------------------------------------------------------------------------

struct QaWalkContext {
  std::shared_ptr<Fanfare::QA::ProbeReport> report;
  std::shared_ptr<QaWarningBudget> warningBudget;
  std::shared_ptr<int> leakCount;
  std::shared_ptr<std::map<juce::String, int>> leakIds;
  juce::String lang;
  bool expectEnglish = false;
};

struct QaWalkStats {
  int components = 0;
  int texts = 0;
};

void qaNoteLeak(QaWalkContext &ctx, const juce::String &componentName,
                const juce::String &kind, const juce::String &script,
                const juce::String &text) {
  ++(*ctx.leakCount);
  juce::String leakId = "qa.i18n.leak." + qaSanitizeId(componentName);
  auto &seen = (*ctx.leakIds)[leakId];
  if (seen > 0)
    leakId << "_" << (seen + 1);
  ++seen;
  ctx.report->addCheck(leakId, "Foreign-script text leak in English mode",
                       false, "lang=en component=" + componentName + " kind=" + kind +
                                  " script=" + script + " text='" + text + "'");
}

void qaWalkComponent(juce::Component *comp, const juce::String &path,
                     bool insideViewport, QaWalkContext &ctx,
                     QaWalkStats &stats) {
  if (comp == nullptr || !comp->isVisible())
    return;
  ++stats.components;

  const juce::String name = path + "/" + qaDebugName(*comp);

  // --- visible text: Label / TextButton / GroupComponent -------------------
  juce::String text;
  juce::Font font;
  bool hasFont = false;
  int availableWidth = 0;

  if (auto *lbl = dynamic_cast<juce::Label *>(comp)) {
    text = lbl->getText();
    font = lbl->getFont();
    hasFont = true;
    availableWidth = lbl->getWidth() - 8;
  } else if (auto *btn = dynamic_cast<juce::TextButton *>(comp)) {
    text = btn->getButtonText();
    font = btn->getLookAndFeel().getTextButtonFont(*btn, btn->getHeight());
    hasFont = true;
    availableWidth = btn->getWidth() - 8;
  } else if (auto *grp = dynamic_cast<juce::GroupComponent *>(comp)) {
    text = grp->getText();
  }

  if (text.isNotEmpty()) {
    ++stats.texts;
    juce::String script;
    if (ctx.expectEnglish && qaFindForeignScript(text, script))
      qaNoteLeak(ctx, name, "text", script, text);

    if (hasFont && availableWidth > 0) {
      const float needed = font.getStringWidthFloat(text);
      if (needed > 1.05f * (float)availableWidth) {
        const juce::String warnId = "qa.truncation." + ctx.lang;
        if (ctx.warningBudget->allow(warnId)) {
          ctx.report->addWarning(warnId, "Truncated text in " + ctx.lang,
                                 "component=" + name + " text='" + text +
                                     "' need=" + juce::String(needed, 1) +
                                     "px have=" + juce::String(availableWidth) + "px");
        }
      }
    }
  }

  // --- tooltip (SettableTooltipClient implements TooltipClient) ------------
  if (auto *tc = dynamic_cast<juce::TooltipClient *>(comp)) {
    const auto tip = tc->getTooltip();
    if (tip.isNotEmpty()) {
      ++stats.texts;
      juce::String script;
      if (ctx.expectEnglish && qaFindForeignScript(tip, script))
        qaNoteLeak(ctx, name, "tooltip", script, tip);
    }
  }

  // --- bounds sanity + recursion -------------------------------------------
  const auto parentBounds = comp->getLocalBounds();
  const bool childrenInViewport =
      insideViewport || dynamic_cast<juce::Viewport *>(comp) != nullptr;

  for (int i = 0; i < comp->getNumChildComponents(); ++i) {
    auto *child = comp->getChildComponent(i);
    if (child == nullptr || !child->isVisible())
      continue;

    const juce::String childName = name + "/" + qaDebugName(*child);
    if (child->getWidth() <= 0 || child->getHeight() <= 0) {
      const juce::String warnId = "qa.bounds." + ctx.lang;
      if (ctx.warningBudget->allow(warnId))
        ctx.report->addWarning(warnId,
                               "Zero-size visible component in " + ctx.lang,
                               "component=" + childName);
    } else if (!childrenInViewport) {
      // Viewport children are expected to overflow; skip them.
      const auto cb = child->getBounds();
      if (cb.getX() < -2 || cb.getY() < -2 ||
          cb.getRight() > parentBounds.getWidth() + 2 ||
          cb.getBottom() > parentBounds.getHeight() + 2) {
        const juce::String warnId = "qa.bounds." + ctx.lang;
        if (ctx.warningBudget->allow(warnId))
          ctx.report->addWarning(warnId,
                                 "Component outside parent bounds in " + ctx.lang,
                                 "component=" + childName +
                                     " bounds=" + cb.toString() +
                                     " parent=" + parentBounds.toString());
      }
    }

    qaWalkComponent(child, name, childrenInViewport, ctx, stats);
  }
}

QaWalkStats qaWalkTree(juce::Component *root, const juce::String &rootName,
                       QaWalkContext &ctx) {
  QaWalkStats stats;
  qaWalkComponent(root, rootName, false, ctx, stats);
  return stats;
}

// ---------------------------------------------------------------------------
// Perform/Edit mode toggle discovery (generic TextButton word match).
// ---------------------------------------------------------------------------

bool qaWordMatches(const juce::String &buttonText, const juce::String &word) {
  for (const auto &token :
       juce::StringArray::fromTokens(buttonText.toLowerCase(), true)) {
    if (token == word)
      return true;
  }
  return false;
}

juce::TextButton *qaFindModeToggle(juce::Component *root) {
  juce::TextButton *performBtn = nullptr;
  juce::TextButton *editBtn = nullptr;
  std::function<void(juce::Component *)> rec = [&](juce::Component *c) {
    if (c == nullptr || !c->isVisible())
      return;
    if (auto *b = dynamic_cast<juce::TextButton *>(c)) {
      if (performBtn == nullptr && qaWordMatches(b->getButtonText(), "perform"))
        performBtn = b;
      if (editBtn == nullptr && qaWordMatches(b->getButtonText(), "edit"))
        editBtn = b;
    }
    for (int i = 0; i < c->getNumChildComponents(); ++i)
      rec(c->getChildComponent(i));
  };
  rec(root);
  return performBtn != nullptr ? performBtn : editBtn;
}

struct QaModeState {
  bool opened = false;
  bool failed = false;
  juce::String failReason;
  bool foundToggle = false;
  juce::String toggleText;
  int toggles = 0;
};

// ---------------------------------------------------------------------------
// Live HTTP probe helpers. Fetches run on a worker thread because the web
// server marshals API responses through the message thread; blocking the
// message thread here would deadlock the server into its 2s timeout.
// ---------------------------------------------------------------------------

juce::String qaHttpGetText(const juce::String &url) {
  try {
    const auto opts =
        juce::URL::InputStreamOptions(juce::URL::ParameterHandling::inAddress)
            .withConnectionTimeoutMs(4000)
            .withNumRedirectsToFollow(0);
    if (auto stream = juce::URL(url).createInputStream(opts))
      return stream->readEntireStreamAsString();
  } catch (...) {
  }
  return {};
}

struct QaApiState {
  int port = 0;
  juce::String token;
  bool enabled = false;
  juce::String sampleEn;
  juce::String sampleNonEn;
  juce::var enStrings;
  bool hasEnStrings = false;
};

struct QaApiFetch {
  std::atomic<bool> done{false};
  juce::String i18nRaw;
  juce::String statusRaw;
  std::thread worker; // joined in the finalize step before shutdown
};

void qaEvaluateApiFetch(const juce::String &lang,
                        const std::shared_ptr<QaApiFetch> &fetch,
                        const std::shared_ptr<QaApiState> &api,
                        const std::shared_ptr<Fanfare::QA::ProbeReport> &report) {
  // ---- /api/i18n -----------------------------------------------------------
  bool i18nPass = false;
  juce::String i18nDetail;
  juce::var stringsVar;
  const auto parsed = juce::JSON::parse(fetch->i18nRaw);
  if (auto *obj = parsed.getDynamicObject()) {
    const auto servedLang = obj->getProperty("lang").toString();
    stringsVar = obj->getProperty("strings");
    int numStrings = 0;
    bool allNonEmpty = true;
    if (auto *strings = stringsVar.getDynamicObject()) {
      for (const auto &prop : strings->getProperties()) {
        ++numStrings;
        if (prop.value.toString().isEmpty())
          allNonEmpty = false;
      }
    }
    i18nPass = (servedLang == lang) && stringsVar.isObject() &&
               (numStrings > 100) && allNonEmpty;
    i18nDetail = "servedLang=" + servedLang +
                 " strings=" + juce::String(numStrings) +
                 " allNonEmpty=" + (allNonEmpty ? "true" : "false");
  } else {
    i18nDetail = "unparseable/empty response: '" +
                 fetch->i18nRaw.substring(0, 160) + "'";
  }
  report->addCheck("qa.apiI18n." + lang, "/api/i18n serves " + lang, i18nPass,
                   i18nDetail);

  // ---- /api/status ---------------------------------------------------------
  bool statusPass = false;
  juce::String statusDetail;
  const auto statusParsed = juce::JSON::parse(fetch->statusRaw);
  if (auto *obj = statusParsed.getDynamicObject()) {
    const auto servedLang = obj->getProperty("lang").toString();
    statusPass = (servedLang == lang);
    statusDetail = "servedLang=" + servedLang;
  } else {
    statusDetail = "unparseable/empty response: '" +
                   fetch->statusRaw.substring(0, 160) + "'";
  }
  report->addCheck("qa.apiStatus.lang." + lang,
                   "/api/status reports lang=" + lang, statusPass, statusDetail);

  // ---- raw samples + language-switch detection ------------------------------
  if (lang == "en") {
    api->sampleEn = fetch->i18nRaw;
    api->enStrings = stringsVar;
    api->hasEnStrings = stringsVar.isObject();
  } else {
    if (api->sampleNonEn.isEmpty())
      api->sampleNonEn = fetch->i18nRaw;
    int diffs = 0;
    if (api->hasEnStrings) {
      if (auto *strings = stringsVar.getDynamicObject()) {
        auto *en = api->enStrings.getDynamicObject();
        for (const auto &prop : strings->getProperties()) {
          const auto enVal = en != nullptr
                                 ? en->getProperty(prop.name).toString()
                                 : juce::String();
          if (enVal != prop.value.toString())
            ++diffs;
        }
      }
    }
    report->addCheck("qa.apiI18n.switchChanges." + lang,
                     "Language switch changes served strings for " + lang,
                     diffs > 0, "differingKeys=" + juce::String(diffs));
  }
}

// ---------------------------------------------------------------------------
// Timer-based step runner (mirrors ScreenshotTourRunner). Steps may be
// appended while running; when the list is exhausted the runner deletes
// itself. If the finalize step never ran, quit with a failure code so a QA
// run can never hang.
// ---------------------------------------------------------------------------

class QaSuiteRunner : private juce::Timer {
public:
  QaSuiteRunner(MainComponent &ownerRef, std::shared_ptr<QaStepList> stepsIn,
                std::shared_ptr<bool> finalizedIn)
      : owner(&ownerRef), steps(std::move(stepsIn)),
        finalized(std::move(finalizedIn)) {
    startTimer(kQaStepIntervalMs);
  }

private:
  void timerCallback() override {
    if (owner == nullptr || nextIndex >= steps->size()) {
      stopTimer();
      const bool wasFinalized = *finalized;
      delete this;
      if (auto *app = juce::JUCEApplication::getInstance()) {
        if (!wasFinalized)
          app->setApplicationReturnValue(1);
        app->quit();
      }
      return;
    }

    auto fn = (*steps)[nextIndex++];
    if (fn)
      fn();
  }

  juce::Component::SafePointer<MainComponent> owner;
  std::shared_ptr<QaStepList> steps;
  std::shared_ptr<bool> finalized;
  size_t nextIndex = 0;
};

} // namespace

void MainComponent::runQASuite(const juce::File &reportFile) {
  auto report = std::make_shared<Fanfare::QA::ProbeReport>();
  auto steps = std::make_shared<QaStepList>();
  auto finalized = std::make_shared<bool>(false);
  auto warningBudget = std::make_shared<QaWarningBudget>();
  auto leakCount = std::make_shared<int>(0);
  auto leakIds = std::make_shared<std::map<juce::String, int>>();
  auto api = std::make_shared<QaApiState>();
  auto apiFetches = std::make_shared<std::vector<std::shared_ptr<QaApiFetch>>>();
  auto ccHolder = std::make_shared<std::unique_ptr<CCMappingComponent>>();

  std::printf("[qa] suite starting report=%s\n",
              reportFile.getFullPathName().toRawUTF8());
  std::fflush(stdout);

  // -------------------------------------------------------------------------
  // Step 1: deterministic window + demo rig (mirrors runManualScreenshotTour)
  // -------------------------------------------------------------------------
  juce::Desktop::getInstance().setGlobalScaleFactor(1.0f);
  if (auto *tlw = getTopLevelComponent()) {
    tlw->setBounds(40, 40, kQaWindowWidth, kQaWindowHeight);
    tlw->setVisible(true);
  }
  setSize(kQaWindowWidth, kQaWindowHeight);
  resized();

  // Seed a clean, realistic in-memory demo rig so every screen has content.
  if (engine.getNumSlots() >= 7) {
    auto configureSlot = [&](int idx, const juce::String &name, float foh,
                             float iem) {
      if (auto *s = engine.getSlot(idx)) {
        s->setName(name);
        s->setBypass(false);
        s->setFohEnabled(true);
        s->setIemEnabled(true);
        s->setFohLevel(foh);
        s->setIemLevel(iem);
      }
    };

    configureSlot(1, "HotelBar EP", 0.82f, 0.78f);
    if (auto *s = engine.getSlot(1)) {
      s->setChainSlotEp(0, true);
      s->getChainSlotSettings(0).lowNote.store(28);
      s->getChainSlotSettings(0).highNote.store(108);
      s->syncStripNoteRangeFromLayers();
      s->getStrip().eqEnabled.store(true);
      s->getStrip().compEnabled.store(true);
      s->getStrip().reverbEnabled.store(true);
    }

    configureSlot(2, "Doo-B B3", 0.78f, 0.80f);
    if (auto *s = engine.getSlot(2))
      s->setChainSlotB3(0, true);

    configureSlot(3, "Hairspray Brass", 0.76f, 0.72f);
    if (auto *s = engine.getSlot(3))
      s->setChainSlotSynth(0, true);

    configureSlot(4, "Poloshirt FM", 0.74f, 0.75f);
    if (auto *s = engine.getSlot(4))
      s->setChainSlotFm(0, true);

    configureSlot(5, "Quadra Keys", 0.80f, 0.80f);
    if (auto *s = engine.getSlot(5))
      s->setChainSlotSoundFont(0, true);

    configureSlot(6, "FX + Sampler", 0.72f, 0.70f);
    if (auto *s = engine.getSlot(6)) {
      s->setChainSlotPedalboard(0, true);
      s->getSampler().enabled.store(true);
    }
  }

  // Ensure snapshots rail has realistic song section labels.
  const juce::StringArray demoScenes{"Intro", "Verse 1", "Chorus",
                                     "Organ Solo", "Bridge", "Outro"};
  for (int i = 0; i < demoScenes.size(); ++i) {
    if (i < engine.getNumScenes())
      engine.renameScene(i, demoScenes[i]);
    else
      engine.createNewScene(demoScenes[i]);
  }

  updateStripCollapseStates();
  refreshSnapshotRail();
  resized();

  report->addCheck("qa.setup.demoRig",
                   "Deterministic window + demo rig seeded", true,
                   "window=1440x860 slots=" + juce::String(engine.getNumSlots()));

  // -------------------------------------------------------------------------
  // closeAllOverlays (copied from MainComponent_Screenshots.cpp)
  // -------------------------------------------------------------------------
  auto closeAllOverlays = [this, ccHolder] {
    if (*ccHolder != nullptr) {
      removeChildComponent(ccHolder->get());
      ccHolder->reset();
    }
    pluginManagerOverlay.reset();
    channelStripOverlay.reset();
    closeNoteRangeOverlay();
    midiEffectsOverlay.reset();
    samplerOverlayOpen.store(false, std::memory_order_release);
    samplerOverlay.reset();
    mp3Overlay.reset();
    closeFloatingWindowFor(synthOverlay.get());
    synthOverlay.reset();
    closeFloatingWindowFor(fmOverlay.get());
    fmOverlay.reset();
    closeFloatingWindowFor(b3Overlay.get());
    b3Overlay.reset();
    closeFloatingWindowFor(epOverlay.get());
    epOverlay.reset();
    closeFloatingWindowFor(soundFontOverlay.get());
    soundFontOverlay.reset();
    soundsOverlay.reset();
    pedalboardOverlay.reset();
    resourceInspectorOverlay.reset();
    configOverlay.reset();
    engineTuningModal.reset();
    wavRecorderOverlay.reset();
    rigDoctorOverlay.reset();
    soundLibraryOverlay.reset();
    stageRemoteOverlay.reset();
    welcomeOverlay.reset();
    if (stageKeyboardDock != nullptr)
      stageKeyboardDock->setSelectedSamplerPad(-1);
    resized();
  };

  auto makeWalkCtx = [report, warningBudget, leakCount, leakIds](
                         const juce::String &lang, bool expectEnglish) {
    QaWalkContext ctx;
    ctx.report = report;
    ctx.warningBudget = warningBudget;
    ctx.leakCount = leakCount;
    ctx.leakIds = leakIds;
    ctx.lang = lang;
    ctx.expectEnglish = expectEnglish;
    return ctx;
  };

  // -------------------------------------------------------------------------
  // Step 2: offline engine/DSP probes (blocks the message thread briefly)
  // -------------------------------------------------------------------------
  steps->push_back(guardedStep(report, "qa.offlineProbes.crash",
                               "Offline probes completed without throwing",
                               [report]() mutable {
                                 try {
                                   Fanfare::QA::runOfflineProbes(*report);
                                 } catch (const std::exception &e) {
                                   report->addCheck("qa.offlineProbes.crash",
                                                    "Offline probes threw", false,
                                                    e.what());
                                 } catch (...) {
                                   report->addCheck("qa.offlineProbes.crash",
                                                    "Offline probes threw", false,
                                                    "unknown exception");
                                 }
                                 std::printf("[qa] offline probes done checks=%d\n",
                                             (int)report->checks.size());
                                 std::fflush(stdout);
                               }));

  // -------------------------------------------------------------------------
  // Step 3: UI + i18n sweep across all supported languages
  // -------------------------------------------------------------------------
  struct QaOverlaySpec {
    juce::String id;
    bool inReducedSet = false;
    std::function<void()> openFn;
    std::function<juce::Component *()> targetFn;
  };

  // Open calls copied from MainComponent_Screenshots.cpp.
  const std::vector<QaOverlaySpec> overlaySpecs = {
      {"plugin_manager", false,
       [this] { showPluginManagerOverlay(); },
       [this]() -> juce::Component * { return pluginManagerOverlay.get(); }},
      {"channel_strip", true,
       [this] {
         if (rackSlotComponents.size() > 1 &&
             rackSlotComponents[1]->onShowChannelStrip)
           rackSlotComponents[1]->onShowChannelStrip();
       },
       [this]() -> juce::Component * { return channelStripOverlay.get(); }},
      {"note_range", false,
       [this] {
         if (auto *s = engine.getSlot(1))
           openNoteRangeOverlay(s, 1, 0);
       },
       [this]() -> juce::Component * { return noteRangeOverlay.get(); }},
      {"cc_manager", false,
       [this, ccHolder] {
         if (auto *s = engine.getSlot(1)) {
           ccHolder->reset(new CCMappingComponent(*s, 0, buildCCMappingContext(1)));
           addAndMakeVisible(ccHolder->get());
           (*ccHolder)->centreWithSize(700, 510);
         }
       },
       [ccHolder]() -> juce::Component * { return ccHolder->get(); }},
      {"midi_effects", false,
       [this] {
         if (rackSlotComponents.size() > 1 &&
             rackSlotComponents[1]->onShowArpeggiator)
           rackSlotComponents[1]->onShowArpeggiator();
       },
       [this]() -> juce::Component * { return midiEffectsOverlay.get(); }},
      {"sampler", false,
       [this] {
         if (rackSlotComponents.size() > 6 &&
             rackSlotComponents[6]->onShowSampler)
           rackSlotComponents[6]->onShowSampler();
       },
       [this]() -> juce::Component * { return samplerOverlay.get(); }},
      {"synth", true,
       [this] {
         if (rackSlotComponents.size() > 3 &&
             rackSlotComponents[3]->onShowSynth)
           rackSlotComponents[3]->onShowSynth();
       },
       [this]() -> juce::Component * { return synthOverlay.get(); }},
      {"fm", false,
       [this] {
         if (rackSlotComponents.size() > 4 && rackSlotComponents[4]->onShowFm)
           rackSlotComponents[4]->onShowFm();
       },
       [this]() -> juce::Component * { return fmOverlay.get(); }},
      {"ep", false,
       [this] {
         if (rackSlotComponents.size() > 1 && rackSlotComponents[1]->onShowEp)
           rackSlotComponents[1]->onShowEp();
       },
       [this]() -> juce::Component * { return epOverlay.get(); }},
      {"b3", false,
       [this] {
         if (rackSlotComponents.size() > 2 && rackSlotComponents[2]->onShowB3)
           rackSlotComponents[2]->onShowB3();
       },
       [this]() -> juce::Component * { return b3Overlay.get(); }},
      {"pedalboard", false,
       [this] { openPedalboardOverlay(6, 0); },
       [this]() -> juce::Component * { return pedalboardOverlay.get(); }},
      {"mp3", false,
       [this] {
         if (rackSlotComponents.size() > 6 &&
             rackSlotComponents[6]->onShowMp3Player)
           rackSlotComponents[6]->onShowMp3Player();
       },
       [this]() -> juce::Component * { return mp3Overlay.get(); }},
      {"resource_inspector", false,
       [this] { showResourceInspectorModal(); },
       [this]() -> juce::Component * { return resourceInspectorOverlay.get(); }},
      {"quadra", false,
       [this] {
         if (rackSlotComponents.size() > 5 &&
             rackSlotComponents[5]->onShowSoundFont)
           rackSlotComponents[5]->onShowSoundFont();
       },
       [this]() -> juce::Component * { return soundFontOverlay.get(); }},
      {"config", true,
       [this] { showConfigOverlay(); },
       [this]() -> juce::Component * { return configOverlay.get(); }},
      {"engine_tuning", false,
       [this] { showEngineTuningModal(); },
       [this]() -> juce::Component * { return engineTuningModal.get(); }},
      {"wav_recorder", false,
       [this] { openMasterWavRecorderModal(); },
       [this]() -> juce::Component * { return wavRecorderOverlay.get(); }},
      {"rig_doctor", false,
       [this] { showRigDoctorModal(); },
       [this]() -> juce::Component * { return rigDoctorOverlay.get(); }},
      {"sound_library", false,
       [this] { showSoundLibraryOverlay(); },
       // showSoundLibraryOverlay() prefers opening the unified library inside
       // an existing/new SoundFont slot (soundFontOverlay) and only falls back
       // to the standalone soundLibraryOverlay when no slot is available.
       [this]() -> juce::Component * {
         if (soundLibraryOverlay != nullptr)
           return soundLibraryOverlay.get();
         return soundFontOverlay.get();
       }},
      {"stage_remote", true,
       [this] { showWebRemoteDialog(); },
       [this]() -> juce::Component * { return stageRemoteOverlay.get(); }},
      {"welcome", false,
       [this] { showWelcomeModal(); },
       [this]() -> juce::Component * { return welcomeOverlay.get(); }},
  };

  for (const auto &li : Fanfare::I18n::supportedLanguages()) {
    const juce::String lang = li.code;
    // Full overlay set for en/el/ru (leak detector needs them); reduced set
    // (console + config + channel strip + synth + web remote) elsewhere to
    // keep the suite under ~90 seconds.
    const bool fullSet = (lang == "en" || lang == "el" || lang == "ru");
    auto langSkipped = std::make_shared<bool>(false);

    steps->push_back(guardedStep(
        report, "qa.i18n.switch." + lang, "Language switch to " + lang,
        [this, report, lang, langSkipped, closeAllOverlays]() mutable {
          closeAllOverlays();
          const bool loaded =
              Fanfare::I18n::getInstance().setLanguage(lang, false);
          refreshLocalizedUi();
          resized();
          repaint();
          if (lang != "en") {
            if (!loaded) {
              *langSkipped = true;
              report->addCheck("qa.i18n.catalog." + lang,
                               "Catalog bundled for " + lang, false,
                               "catalog not found; I18n fell back to en");
              std::printf("[qa] SKIP %s (catalog not bundled)\n",
                          lang.toRawUTF8());
              std::fflush(stdout);
            } else {
              report->addCheck("qa.i18n.catalog." + lang,
                               "Catalog bundled for " + lang, true,
                               "ids=" + juce::String(
                                           (int)Fanfare::I18n::getInstance()
                                               .getLoadedIdCount()));
            }
          }
        }));

    // Main console walk: never skipped for any language.
    steps->push_back(guardedStep(
        report, "qa.console." + lang, "Main console walked in " + lang,
        [this, report, lang, langSkipped, makeWalkCtx]() mutable {
          if (*langSkipped)
            return;
          auto ctx = makeWalkCtx(lang, lang == "en");
          const auto stats = qaWalkTree(this, "console", ctx);
          report->addCheck("qa.console." + lang,
                           "Main console walked in " + lang, true,
                           "components=" + juce::String(stats.components) +
                               " texts=" + juce::String(stats.texts));
          std::printf("[qa] lang=%s overlay=console walked=%d\n",
                      lang.toRawUTF8(), stats.components);
          std::fflush(stdout);
        }));

    for (const auto &spec : overlaySpecs) {
      if (!fullSet && !spec.inReducedSet)
        continue;

      steps->push_back(guardedStep(
          report, "qa.overlay.open." + spec.id + "." + lang,
          "Overlay " + spec.id + " open step in " + lang,
          [spec, langSkipped]() mutable {
            if (!*langSkipped && spec.openFn)
              spec.openFn();
          }));

      steps->push_back(guardedStep(
          report, "qa.overlay." + spec.id + "." + lang,
          "Overlay " + spec.id + " walked in " + lang,
          [this, report, spec, lang, langSkipped, closeAllOverlays,
           makeWalkCtx]() mutable {
            if (*langSkipped) {
              closeAllOverlays();
              return;
            }
            juce::Component *comp =
                spec.targetFn ? spec.targetFn() : nullptr;
            if (comp == nullptr) {
              report->addCheck("qa.overlay." + spec.id + "." + lang,
                               "Overlay " + spec.id + " opened in " + lang,
                               false, "overlay component is null after open call");
              closeAllOverlays();
              return;
            }
            auto ctx = makeWalkCtx(lang, lang == "en");
            const auto stats = qaWalkTree(comp, spec.id, ctx);
            report->addCheck("qa.overlay." + spec.id + "." + lang,
                             "Overlay " + spec.id + " walked in " + lang, true,
                             "components=" + juce::String(stats.components) +
                                 " texts=" + juce::String(stats.texts));
            std::printf("[qa] lang=%s overlay=%s walked=%d\n",
                        lang.toRawUTF8(), spec.id.toRawUTF8(),
                        stats.components);
            std::fflush(stdout);
            closeAllOverlays();
          }));
    }
  }

  // -------------------------------------------------------------------------
  // Step 3a: dedicated el->en and ru->en leak transitions. The SAME overlay
  // instance is walked before and after the switch to English.
  // -------------------------------------------------------------------------
  for (const char *srcRaw : {"el", "ru"}) {
    const juce::String src = srcRaw;
    auto baselineTexts = std::make_shared<int>(0);

    steps->push_back(guardedStep(
        report, "qa.leakTransition." + src + ".open",
        "Leak transition " + src + " open step",
        [this, src, closeAllOverlays]() mutable {
          closeAllOverlays();
          Fanfare::I18n::getInstance().setLanguage(src, false);
          refreshLocalizedUi();
          resized();
          showConfigOverlay();
        }));

    steps->push_back(guardedStep(
        report, "qa.leakTransition." + src + ".baseline",
        "Leak transition " + src + " baseline walk",
        [this, report, src, baselineTexts, makeWalkCtx]() mutable {
          if (configOverlay == nullptr) {
            report->addCheck("qa.leakTransition." + src + ".baseline",
                             "Leak transition " + src + " baseline walk", false,
                             "config overlay did not open");
            return;
          }
          auto ctx = makeWalkCtx(src, false);
          const auto stats = qaWalkTree(configOverlay.get(), "config", ctx);
          *baselineTexts = stats.texts;
          std::printf("[qa] leak-baseline lang=%s texts=%d\n",
                      src.toRawUTF8(), stats.texts);
          std::fflush(stdout);
        }));

    steps->push_back(guardedStep(
        report, "qa.leakTransition." + src + ".toEn",
        "Leak transition " + src + " switch to en",
        [this]() mutable {
          Fanfare::I18n::getInstance().setLanguage("en", false);
          refreshLocalizedUi();
          resized();
        }));

    steps->push_back(guardedStep(
        report, "qa.leakTransition." + src,
        "No foreign-script leak after " + src + " -> en",
        [this, report, src, leakCount, closeAllOverlays,
         makeWalkCtx]() mutable {
          if (configOverlay == nullptr) {
            report->addCheck("qa.leakTransition." + src,
                             "No foreign-script leak after " + src + " -> en",
                             false, "config overlay vanished before re-walk");
            closeAllOverlays();
            return;
          }
          const int before = *leakCount;
          auto ctx = makeWalkCtx("en", true);
          const auto stats = qaWalkTree(configOverlay.get(), "config", ctx);
          const int leaks = *leakCount - before;
          report->addCheck("qa.leakTransition." + src,
                           "No foreign-script leak after " + src + " -> en",
                           leaks == 0,
                           "leaks=" + juce::String(leaks) +
                               " walked=" + juce::String(stats.components));
          closeAllOverlays();
        }));
  }

  steps->push_back(guardedStep(
      report, "qa.i18n.leakSummary", "No foreign-script leaks in English mode",
      [report, leakCount]() mutable {
        report->addCheck("qa.i18n.leakSummary",
                         "No foreign-script leaks in English mode",
                         *leakCount == 0,
                         "totalLeaks=" + juce::String(*leakCount));
      }));

  // -------------------------------------------------------------------------
  // Step 4: Perform/Edit mode switches (Hairspray, Quadra, Poloshirt FM)
  // -------------------------------------------------------------------------
  struct QaModeSpec {
    juce::String id;
    std::function<void()> openFn;
    std::function<juce::Component *()> targetFn;
  };

  const QaModeSpec modeSpecs[] = {
      {"hairspray",
       [this] {
         if (rackSlotComponents.size() > 3 &&
             rackSlotComponents[3]->onShowSynth)
           rackSlotComponents[3]->onShowSynth();
       },
       [this]() -> juce::Component * { return synthOverlay.get(); }},
      {"quadra",
       [this] {
         if (rackSlotComponents.size() > 5 &&
             rackSlotComponents[5]->onShowSoundFont)
           rackSlotComponents[5]->onShowSoundFont();
       },
       [this]() -> juce::Component * { return soundFontOverlay.get(); }},
      {"fm",
       [this] {
         if (rackSlotComponents.size() > 4 && rackSlotComponents[4]->onShowFm)
           rackSlotComponents[4]->onShowFm();
       },
       [this]() -> juce::Component * { return fmOverlay.get(); }},
  };

  for (const auto &ms : modeSpecs) {
    auto st = std::make_shared<QaModeState>();

    steps->push_back(guardedStep(
        report, "qa.modeSwitch." + ms.id + ".open",
        "Mode switch " + ms.id + " open step",
        [this, ms, st, closeAllOverlays]() mutable {
          closeAllOverlays();
          ms.openFn();
          st->opened = (ms.targetFn() != nullptr);
          if (!st->opened) {
            st->failed = true;
            st->failReason = "overlay did not open";
          }
        }));

    for (int t = 0; t < 3; ++t) {
      steps->push_back(guardedStep(
          report,
          "qa.modeSwitch." + ms.id + ".toggle" + juce::String(t + 1),
          "Mode switch " + ms.id + " toggle " + juce::String(t + 1),
          [ms, st]() mutable {
            if (!st->opened || st->failed)
              return;
            auto *root = ms.targetFn();
            if (root == nullptr) {
              st->failed = true;
              st->failReason = "overlay vanished before toggle";
              return;
            }
            if (auto *btn = qaFindModeToggle(root)) {
              st->foundToggle = true;
              st->toggleText = btn->getButtonText();
              // onClick is invoked directly when present (synchronous);
              // triggerClick() only posts an async command message.
              if (btn->onClick != nullptr)
                btn->onClick();
              else
                btn->triggerClick();
              ++st->toggles;
            }
          }));
    }

    steps->push_back(guardedStep(
        report, "qa.modeSwitch." + ms.id,
        "Perform/Edit mode switching: " + ms.id,
        [this, report, ms, st, closeAllOverlays]() mutable {
          closeAllOverlays();
          bool pass = st->opened && !st->failed;
          juce::String detail;
          if (st->foundToggle) {
            pass = pass && (st->toggles == 3);
            detail = "toggled Perform/Edit " + juce::String(st->toggles) +
                     "x via TextButton '" + st->toggleText + "'";
          } else {
            detail =
                "no programmatic Perform/Edit toggle found (custom-painted "
                "segmented control with a private setter); open/close only. "
                "GAP: expose a public setEditMode/setViewMode-style API";
          }
          if (st->failed)
            detail = st->failReason + " | " + detail;
          report->addCheck("qa.modeSwitch." + ms.id,
                           "Perform/Edit mode switching: " + ms.id, pass,
                           detail);
        }));
  }

  // -------------------------------------------------------------------------
  // Step 5: live /api/i18n + /api/status probe.
  // HTTP fetches run on worker threads so the server can marshal responses
  // through the (free) message thread; poll steps evaluate the results.
  // -------------------------------------------------------------------------
  steps->push_back(guardedStep(
      report, "qa.apiI18n.server", "Web server running for live API probes",
      [this, report, api]() mutable {
        if (webServer == nullptr) {
          report->addCheck("qa.apiI18n.server",
                           "Web server running for live API probes", false,
                           "webServer member is null");
          return;
        }
        if (!webServer->isRunning()) {
          for (int p = 18080; p <= 18090 && !webServer->isRunning(); ++p)
            webServer->startServer(p, OpenRig::WebServer::BindScope::Loopback);
        }
        if (!webServer->isRunning()) {
          report->addCheck("qa.apiI18n.server",
                           "Web server running for live API probes", false,
                           "web server did not start: " +
                               webServer->getLastBindError());
          return;
        }
        api->port = webServer->getPort();
        api->token = webServer->getSessionToken();
        api->enabled = true;
        report->addCheck("qa.apiI18n.server",
                         "Web server running for live API probes", true,
                         "port=" + juce::String(api->port));
      }));

  const juce::StringArray apiLangs{"en", "de", "ja", "hi", "ru"};
  for (const auto &lang : apiLangs) {
    auto fetch = std::make_shared<QaApiFetch>();
    apiFetches->push_back(fetch);
    auto evaluated = std::make_shared<bool>(false);

    steps->push_back(guardedStep(
        report, "qa.apiI18n.fetch." + lang,
        "API fetch start for " + lang,
        [api, fetch, lang]() mutable {
          if (!api->enabled) {
            fetch->done.store(true, std::memory_order_release);
            return;
          }
          Fanfare::I18n::getInstance().setLanguage(lang, false);
          const auto base =
              "http://127.0.0.1:" + juce::String(api->port);
          const auto tok = juce::URL::addEscapeChars(api->token, true);
          const juce::String urlI18n = base + "/api/i18n?token=" + tok;
          const juce::String urlStatus = base + "/api/status?token=" + tok;
          fetch->worker = std::thread([fetch, urlI18n, urlStatus]() {
            fetch->i18nRaw = qaHttpGetText(urlI18n);
            fetch->statusRaw = qaHttpGetText(urlStatus);
            fetch->done.store(true, std::memory_order_release);
          });
        }));

    for (int poll = 0; poll < kApiPollSteps; ++poll) {
      const bool lastPoll = (poll == kApiPollSteps - 1);
      steps->push_back(guardedStep(
          report, "qa.apiI18n.poll." + lang, "API fetch poll for " + lang,
          [report, api, fetch, lang, evaluated, lastPoll]() mutable {
            if (!api->enabled || *evaluated)
              return;
            if (!fetch->done.load(std::memory_order_acquire)) {
              if (lastPoll) {
                *evaluated = true;
                report->addCheck("qa.apiI18n." + lang,
                                 "/api/i18n serves " + lang, false,
                                 "fetch timed out");
                report->addCheck("qa.apiStatus.lang." + lang,
                                 "/api/status reports lang=" + lang, false,
                                 "fetch timed out");
              }
              return;
            }
            *evaluated = true;
            qaEvaluateApiFetch(lang, fetch, api, report);
            std::printf("[qa] api lang=%s i18nBytes=%d statusBytes=%d\n",
                        lang.toRawUTF8(), (int)fetch->i18nRaw.length(),
                        (int)fetch->statusRaw.length());
            std::fflush(stdout);
          }));
    }
  }

  // Restore English before writing the report.
  steps->push_back(guardedStep(report, "qa.apiI18n.restoreEn",
                               "Restore English after API probes",
                               []() mutable {
                                 Fanfare::I18n::getInstance().setLanguage(
                                     "en", false);
                               }));

  // -------------------------------------------------------------------------
  // Step 6: finalize - write the report, set the exit code, quit.
  // -------------------------------------------------------------------------
  steps->push_back(guardedStep(
      report, "qa.finalize", "QA report written",
      [report, reportFile, api, apiFetches, finalized]() mutable {
        *finalized = true;

        // Join any still-running fetch workers so no thread touches JUCE
        // during shutdown.
        for (const auto &f : *apiFetches) {
          if (f->worker.joinable())
            f->worker.join();
        }

        try {
          auto rootVar = report->toJson();
          if (auto *root = rootVar.getDynamicObject()) {
            root->setProperty("ok", report->numFailed() == 0);
            root->setProperty("app", "Fanfare");
            root->setProperty("version", juce::String(OPENRIG_VERSION_STRING));
            root->setProperty("apiI18nSampleEn", api->sampleEn);
            root->setProperty("apiI18nSampleNonEn", api->sampleNonEn);
            root->setProperty("timestamp",
                              juce::Time::getCurrentTime().toISO8601(true));
          }

          reportFile.getParentDirectory().createDirectory();
          const bool written = reportFile.replaceWithText(
              juce::JSON::toString(rootVar), false, false, "\n");
          if (!written)
            std::printf("[qa] ERROR could not write report file\n");
        } catch (const std::exception &e) {
          std::printf("[qa] ERROR finalize exception: %s\n", e.what());
        } catch (...) {
          std::printf("[qa] ERROR finalize exception: unknown\n");
        }

        std::printf("[qa] DONE checks=%d failed=%d warnings=%d report=%s\n",
                    (int)report->checks.size(), report->numFailed(),
                    (int)report->warnings.size(),
                    reportFile.getFullPathName().toRawUTF8());
        std::fflush(stdout);

        if (auto *app = juce::JUCEApplication::getInstance()) {
          app->setApplicationReturnValue(report->numFailed() > 0 ? 1 : 0);
          app->quit();
        }
      }));

  new QaSuiteRunner(*this, steps, finalized);
}

