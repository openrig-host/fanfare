#include "ConfigModalOverlay.h"
#include "I18n.h"
#include "BoutiqueLookAndFeel.h"
#include "ButtonRoles.h"
#include "HelpLauncher.h"
#include "ThemeManager.h"
#include "Version.h"

ConfigModalOverlay::ConfigModalOverlay(Actions a) : actions(std::move(a)) {
  // Title is drawn as an engraved header in ModalFrame::paintOverlayScrimAndPanel
  titleLabel.setVisible(false);

  infoLabel.setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
  infoLabel.setFont(BoutiqueLookAndFeel::monoFont(11.5f, true));
  infoLabel.setJustificationType(juce::Justification::centredLeft);
  addAndMakeVisible(infoLabel);

  themeLabel.setText(TR("THEME"), juce::dontSendNotification);
  themeLabel.setFont(BoutiqueLookAndFeel::condensedFont(12.0f, 0.08f));
  themeLabel.setJustificationType(juce::Justification::centredLeft);
  addAndMakeVisible(themeLabel);

  themeCombo.addItemList(ThemeManager::getInstance().getThemeNames(), 1);
  themeCombo.setSelectedItemIndex(ThemeManager::getInstance().getCurrentIndex(),
                                  juce::dontSendNotification);
  themeCombo.onChange = [this] {
    ThemeManager::getInstance().setCurrentByIndex(themeCombo.getSelectedItemIndex());
    lookAndFeelChanged();
    themeCombo.sendLookAndFeelChange();
    repaint();
  };
  addAndMakeVisible(themeCombo);

  uiScaleLabel.setText(TR("UI SCALE"), juce::dontSendNotification);
  uiScaleLabel.setFont(BoutiqueLookAndFeel::condensedFont(12.0f, 0.08f));
  uiScaleLabel.setJustificationType(juce::Justification::centredLeft);
  addAndMakeVisible(uiScaleLabel);
  uiScaleCombo.addItem(TR_ID("menu:0eb5d2e3", "100% (Default)"), 100);
  uiScaleCombo.addItem(TR_ID("menu:b583cb40", "115%"), 115);
  uiScaleCombo.addItem(TR_ID("menu:f3084ad1", "125% (32\" QHD/4K)"), 125);
  uiScaleCombo.addItem(TR_ID("menu:500992ed", "140%"), 140);
  uiScaleCombo.addItem(TR_ID("menu:0a884185", "150%"), 150);
  uiScaleCombo.addItem(TR_ID("menu:d8a042cf", "165%"), 165);
  uiScaleCombo.addItem(TR_ID("menu:8be47aac", "175% (Max)"), 175);
  uiScaleCombo.setSelectedId(juce::roundToInt(ThemeManager::getInstance().getUiScale() * 100.0f),
                             juce::dontSendNotification);
  if (uiScaleCombo.getSelectedId() == 0)
    uiScaleCombo.setSelectedId(100, juce::dontSendNotification);
  uiScaleCombo.onChange = [this] {
    const int pct = uiScaleCombo.getSelectedId();
    if (pct > 0)
      ThemeManager::getInstance().setUiScale((float)pct / 100.0f);
  };
  addAndMakeVisible(uiScaleCombo);

  fontSizeLabel.setText(TR("TEXT SIZE"), juce::dontSendNotification);
  fontSizeLabel.setFont(BoutiqueLookAndFeel::condensedFont(12.0f, 0.08f));
  fontSizeLabel.setJustificationType(juce::Justification::centredLeft);
  addAndMakeVisible(fontSizeLabel);
  fontSizeCombo.addItem(TR_ID("menu:53d69bcf", "Normal (100%)"), 100);
  fontSizeCombo.addItem(TR_ID("menu:e3438185", "Large (+12%)"), 112);
  fontSizeCombo.addItem(TR_ID("menu:0a224ab1", "XL (+22%)"), 122);
  fontSizeCombo.addItem(TR_ID("menu:6905d18c", "XXL (+35%)"), 135);
  fontSizeCombo.addItem(TR_ID("menu:b4a23938", "Huge (+50%)"), 150);
  fontSizeCombo.addItem(TR_ID("menu:8c8a20fe", "Max (+60%)"), 160);
  fontSizeCombo.setSelectedId(juce::roundToInt(ThemeManager::getInstance().getFontScale() * 100.0f),
                              juce::dontSendNotification);
  if (fontSizeCombo.getSelectedId() == 0)
    fontSizeCombo.setSelectedId(100, juce::dontSendNotification);
  fontSizeCombo.onChange = [this] {
    const int pct = fontSizeCombo.getSelectedId();
    if (pct > 0)
      ThemeManager::getInstance().setFontScale((float)pct / 100.0f);
  };
  addAndMakeVisible(fontSizeCombo);

  textColorLabel.setText(TR("TEXT COLOR"), juce::dontSendNotification);
  textColorLabel.setFont(BoutiqueLookAndFeel::condensedFont(12.0f, 0.08f));
  textColorLabel.setJustificationType(juce::Justification::centredLeft);
  addAndMakeVisible(textColorLabel);
  textColorCombo.addItem(TR_ID("menu:ee680f1e", "Theme Default"), 1);
  textColorCombo.addItem(TR_ID("menu:9033f369", "Crisp White"), 2);
  textColorCombo.addItem(TR_ID("menu:c31ceb6e", "Warm Cream"), 3);
  textColorCombo.addItem(TR_ID("menu:09c1a3a8", "Stage Amber"), 4);
  textColorCombo.addItem(TR_ID("menu:39bf42fe", "Mint Green"), 5);
  textColorCombo.addItem(TR_ID("menu:746666d2", "Ice Blue"), 6);
  textColorCombo.addItem(TR_ID("menu:2d09e23a", "Custom Color..."), 7);
  {
    const auto cur = ThemeManager::getInstance().getTextColorOverride();
    int sel = 1;
    if (cur == 0xFFFFFFFFu) sel = 2;
    else if (cur == 0xFFFFF3D6u) sel = 3;
    else if (cur == 0xFFFFB03Bu) sel = 4;
    else if (cur == 0xFF7BF0B8u) sel = 5;
    else if (cur == 0xFF8FD8FFu) sel = 6;
    else if (cur != 0u) sel = 7;
    textColorCombo.setSelectedId(sel, juce::dontSendNotification);
  }
  auto pickCustomTextColor = [this] {
    auto cs = std::make_unique<juce::ColourSelector>(
        juce::ColourSelector::showColourAtTop | juce::ColourSelector::showSliders |
        juce::ColourSelector::showColourspace);
    cs->setSize(300, 320);
    const auto cur = ThemeManager::getInstance().getTextColorOverride();
    cs->setCurrentColour(cur != 0u ? juce::Colour(cur) : ThemeManager::get(Theme::Role::text));
    class TextColourListener : public juce::ChangeListener {
    public:
      void changeListenerCallback(juce::ChangeBroadcaster *src) override {
        if (auto *sel = dynamic_cast<juce::ColourSelector *>(src))
          ThemeManager::getInstance().setTextColorOverride(sel->getCurrentColour().getARGB());
      }
    };
    auto *listener = new TextColourListener();
    cs->addChangeListener(listener);
    // Attach lifetime to the selector via Component::getProperties or CallOutBox
    struct Holder : public juce::Component {
      std::unique_ptr<juce::ColourSelector> sel;
      std::unique_ptr<TextColourListener> lis;
      Holder(std::unique_ptr<juce::ColourSelector> s, std::unique_ptr<TextColourListener> l)
          : sel(std::move(s)), lis(std::move(l)) {
        addAndMakeVisible(sel.get());
        setSize(sel->getWidth(), sel->getHeight());
      }
      void resized() override { sel->setBounds(getLocalBounds()); }
      ~Holder() override { sel->removeChangeListener(lis.get()); }
    };
    auto holder = std::make_unique<Holder>(std::move(cs), std::unique_ptr<TextColourListener>(listener));
    juce::CallOutBox::launchAsynchronously(std::move(holder), textColorCustomBtn.getScreenBounds(), nullptr);
  };
  textColorCombo.onChange = [this, pickCustomTextColor] {
    const int id = textColorCombo.getSelectedId();
    if (id == 1)      ThemeManager::getInstance().setTextColorOverride(0u);
    else if (id == 2) ThemeManager::getInstance().setTextColorOverride(0xFFFFFFFFu);
    else if (id == 3) ThemeManager::getInstance().setTextColorOverride(0xFFFFF3D6u);
    else if (id == 4) ThemeManager::getInstance().setTextColorOverride(0xFFFFB03Bu);
    else if (id == 5) ThemeManager::getInstance().setTextColorOverride(0xFF7BF0B8u);
    else if (id == 6) ThemeManager::getInstance().setTextColorOverride(0xFF8FD8FFu);
    else if (id == 7) pickCustomTextColor();
  };
  addAndMakeVisible(textColorCombo);
  Fanfare::setButtonRole(textColorCustomBtn, Fanfare::ButtonRole::Standard);
  textColorCustomBtn.setTooltip(TR_ID("tooltip:85756ab3", "Pick a custom UI text color"));
  textColorCustomBtn.onClick = pickCustomTextColor;
  addAndMakeVisible(textColorCustomBtn);

  lookAndFeelChanged();

  addSettingButton(audioSettingsBtn, TR("Audio & MIDI settings"));
  Fanfare::setButtonRole(audioSettingsBtn, Fanfare::ButtonRole::Primary);
  audioSettingsBtn.setTooltip(TR_ID("tooltip:4abd0da3", "Low-latency audio driver configuration, buffer size & sample rates."));
  audioSettingsBtn.onClick = [this] { clicked(actions.onAudioSettings); };

  addSettingButton(engineTuningBtn, TR("Engine & CPU tuning"));
  engineTuningBtn.setTooltip(TR_ID("tooltip:de94d3b3", "CPU core affinity, CPU 0 sheltering, Windows power throttling & parallel DSP processing."));
  engineTuningBtn.onClick = [this] { clicked(actions.onEngineTuning); };

  addSettingButton(scanPluginsBtn, TR("Scan for plugins"));
  Fanfare::setButtonRole(scanPluginsBtn, Fanfare::ButtonRole::Primary);
  scanPluginsBtn.setTooltip(TR_ID("tooltip:6ed7b9c4", "Scans system VST3 directories to register installed instruments & effects."));
  scanPluginsBtn.onClick = [this] { clicked(actions.onScanPlugins); };

  addSettingButton(busRoutingBtn, TR("Bus routing"));
  busRoutingBtn.setTooltip(TR_ID("tooltip:a6f0b936", "Configure FOH (Front of House) and IEM (In-Ear Monitor) output channel offsets."));
  busRoutingBtn.onClick = [this] { clicked(actions.onBusRouting); };

  addSettingButton(resetAudioBtn, TR("Reset audio driver"));
  Fanfare::setButtonRole(resetAudioBtn, Fanfare::ButtonRole::Danger);
  resetAudioBtn.setTooltip(TR_ID("tooltip:2aee345a", "Re-initializes audio driver threads and clears sample-rate locks mid-gig."));
  resetAudioBtn.onClick = [this] { clicked(actions.onResetAudio); };

  addSettingButton(stressTestBtn, TR_ID("button:f5b868bf", "RUN STRESS TEST"));
  stressTestBtn.setTooltip(TR_ID("tooltip:53877afb", "Simulates rapid scene switching and max CPU load to guarantee your rig won't crash mid-solo."));
  stressTestBtn.onClick = [this] {
    clicked(actions.onStressTestToggle);
    updateStressTestButtonState();
  };

  addSettingButton(aboutBtn, TR("ABOUT FANFARE") + " (v" OPENRIG_VERSION_STRING ")");
  aboutBtn.setTooltip(TR_ID("tooltip:0c0a9e1a", "Fanfare Stage Engine philosophy, version & stage credits."));
  aboutBtn.onClick = [this] { clicked(actions.onAbout); };

  confirmOverwriteToggle.setButtonText(TR("Confirm overwrite on save"));
  confirmOverwriteToggle.setTooltip(
      TR("Ask for confirmation before overwriting an existing song file with Save (Ctrl+S)."));
  confirmOverwriteToggle.setToggleState(
      actions.isConfirmOverwriteOnSave ? actions.isConfirmOverwriteOnSave() : true,
      juce::dontSendNotification);
  confirmOverwriteToggle.onClick = [this] {
    if (actions.onSetConfirmOverwriteOnSave)
      actions.onSetConfirmOverwriteOnSave(confirmOverwriteToggle.getToggleState());
  };
  addAndMakeVisible(confirmOverwriteToggle);

  reopenLastSongToggle.setButtonText(TR("Reopen last song on startup"));
  reopenLastSongToggle.setTooltip(
      TR("ON (default): Fanfare opens the song you had loaded last time it ran, so you are "
         "gig-ready straight away.\n\n"
         "OFF: Fanfare starts with an empty rig. Useful when you rebuild your strips between "
         "shows, or when the last song is a heavy one you do not want loading on startup."));
  reopenLastSongToggle.setToggleState(
      actions.isReopenLastSongOnStartup ? actions.isReopenLastSongOnStartup() : true,
      juce::dontSendNotification);
  reopenLastSongToggle.onClick = [this] {
    if (actions.onSetReopenLastSongOnStartup)
      actions.onSetReopenLastSongOnStartup(reopenLastSongToggle.getToggleState());
  };
  addAndMakeVisible(reopenLastSongToggle);

  closeBtn.setButtonText(TR_ID("button:0e1fd637", "CLOSE"));
  Fanfare::setButtonRole(closeBtn, Fanfare::ButtonRole::Subtle);
  closeBtn.onClick = [this] {
    if (actions.onClose)
      actions.onClose();
  };
  addAndMakeVisible(closeBtn);

  Fanfare::styleHelpButton(helpBtn, "#settings", "Open the Configuration & Settings section of the User's Manual");
  addAndMakeVisible(helpBtn);

  refreshInfo();
  updateStressTestButtonState();
  setSize(396, 614);
}

void ConfigModalOverlay::updateStressTestButtonState() {
  const bool running = (actions.isStressTestActive && actions.isStressTestActive());
  stressTestBtn.setToggleState(running, juce::dontSendNotification);
  if (running) {
    stressTestBtn.setButtonText(TR_ID("button:91004595", "STOP STRESS TEST"));
    Fanfare::setButtonRole(stressTestBtn, Fanfare::ButtonRole::Mute);
  } else {
    stressTestBtn.setButtonText(TR_ID("button:f5b868bf", "RUN STRESS TEST"));
    Fanfare::setButtonRole(stressTestBtn, Fanfare::ButtonRole::Standard);
  }
}

void ConfigModalOverlay::refreshInfo() {
  if (actions.getInfo)
    infoLabel.setText(actions.getInfo(), juce::dontSendNotification);
}

void ConfigModalOverlay::refreshDynamicText() {
  // Composite strings (TR() fragments concatenated with dynamic values such
  // as the version string) cannot round-trip through
  // refreshComponentTreeI18n's resolveToEnglish lookup, so rebuild them from
  // the current language here and drop the cached English source so the
  // generic tree walk re-derives it from the fresh text on the next switch.
  refreshInfo();
  aboutBtn.setButtonText(TR("ABOUT FANFARE") + " (v" OPENRIG_VERSION_STRING ")");
  infoLabel.getProperties().remove("_i18nOrigText");
  aboutBtn.getProperties().remove("_i18nOrigText");
}

void ConfigModalOverlay::paint(juce::Graphics &g) {
  Fanfare::ModalFrame::paintOverlayScrimAndPanel(
      g, getLocalBounds(), getLocalBounds(), TR("CONFIGURATION"), 38);

  if (!infoLabel.getBounds().isEmpty()) {
    Fanfare::ModalFrame::paintRecessedWell(g, infoLabel.getBounds().toFloat().expanded(2.0f, 1.0f), 2.5f);
  }
}

void ConfigModalOverlay::resized() {
  auto full = getLocalBounds();
  auto top = full.removeFromTop(38).reduced(10, 6);
  closeBtn.setBounds(top.removeFromRight(52));
  top.removeFromRight(4);
  helpBtn.setBounds(top.removeFromRight(68));

  auto area = full.reduced(14, 10);
  infoLabel.setBounds(area.removeFromTop(62).reduced(6, 2));
  area.removeFromTop(8);

  auto themeRow = area.removeFromTop(26);
  themeLabel.setBounds(themeRow.removeFromLeft(84));
  themeCombo.setBounds(themeRow);
  area.removeFromTop(6);

  auto scaleRow = area.removeFromTop(26);
  uiScaleLabel.setBounds(scaleRow.removeFromLeft(84));
  uiScaleCombo.setBounds(scaleRow);
  area.removeFromTop(6);

  auto fontRow = area.removeFromTop(26);
  fontSizeLabel.setBounds(fontRow.removeFromLeft(84));
  fontSizeCombo.setBounds(fontRow);
  area.removeFromTop(6);

  auto colRow = area.removeFromTop(26);
  textColorLabel.setBounds(colRow.removeFromLeft(84));
  textColorCustomBtn.setBounds(colRow.removeFromRight(30));
  colRow.removeFromRight(4);
  textColorCombo.setBounds(colRow);
  area.removeFromTop(8);

  const int rowH = 34;
  audioSettingsBtn.setBounds(area.removeFromTop(rowH).reduced(0, 2));
  engineTuningBtn.setBounds(area.removeFromTop(rowH).reduced(0, 2));
  scanPluginsBtn.setBounds(area.removeFromTop(rowH).reduced(0, 2));
  busRoutingBtn.setBounds(area.removeFromTop(rowH).reduced(0, 2));
  resetAudioBtn.setBounds(area.removeFromTop(rowH).reduced(0, 2));
  stressTestBtn.setBounds(area.removeFromTop(rowH).reduced(0, 2));
  aboutBtn.setBounds(area.removeFromTop(rowH).reduced(0, 2));
  area.removeFromTop(4);
  confirmOverwriteToggle.setBounds(area.removeFromTop(26));
  reopenLastSongToggle.setBounds(area.removeFromTop(26));
}

void ConfigModalOverlay::addSettingButton(juce::TextButton &b, const juce::String &text) {
  b.setButtonText(text);
  Fanfare::setButtonRole(b, Fanfare::ButtonRole::Standard);
  addAndMakeVisible(b);
}

void ConfigModalOverlay::lookAndFeelChanged() {
  const auto& t = ThemeManager::getInstance().active();
  infoLabel.setColour(juce::Label::textColourId, t.dark ? t.textDim : t.text);
  themeLabel.setColour(juce::Label::textColourId, t.engrave);
  uiScaleLabel.setColour(juce::Label::textColourId, t.engrave);
  fontSizeLabel.setColour(juce::Label::textColourId, t.engrave);
  textColorLabel.setColour(juce::Label::textColourId, t.engrave);
}

void ConfigModalOverlay::clicked(std::function<void()> &cb) {
  if (cb)
    cb();
  refreshInfo();
}
