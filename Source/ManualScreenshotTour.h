#pragma once

#include "I18n.h"
#include <JuceHeader.h>

namespace Fanfare::ManualScreenshotTour {

struct Options {
  bool enabled = false;
  juce::File outputRoot;
  juce::StringArray languages;
  juce::StringArray screens;
  int width = 1440;
  int height = 860;
};

inline bool isScreenshotCommandLine(const juce::String &commandLine) {
  auto tokens = juce::StringArray::fromTokens(commandLine, true);
  for (const auto &raw : tokens) {
    const auto t = raw.unquoted();
    if (t.equalsIgnoreCase("--capture-screenshots") ||
        t.startsWithIgnoreCase("--capture-screenshots="))
      return true;
  }
  return false;
}

inline Options parseCommandLine(const juce::String &commandLine) {
  Options opts;
  auto tokens = juce::StringArray::fromTokens(commandLine, true);
  juce::String singleLang;

  for (int i = 0; i < tokens.size(); ++i) {
    const auto t = tokens[i].unquoted();
    if (t.startsWithIgnoreCase("--capture-screenshots=")) {
      opts.enabled = true;
      opts.outputRoot = juce::File(t.fromFirstOccurrenceOf("=", false, false).unquoted());
    } else if (t.equalsIgnoreCase("--capture-screenshots")) {
      opts.enabled = true;
      if (i + 1 < tokens.size() && !tokens[i + 1].unquoted().startsWith("--"))
        opts.outputRoot = juce::File(tokens[++i].unquoted());
    } else if (t.startsWithIgnoreCase("--capture-langs=")) {
      const auto raw = t.fromFirstOccurrenceOf("=", false, false).trim().toLowerCase();
      if (raw != "all" && raw.isNotEmpty())
        opts.languages.addTokens(raw, ",", "");
    } else if (t.equalsIgnoreCase("--capture-langs") && i + 1 < tokens.size()) {
      const auto raw = tokens[++i].unquoted().trim().toLowerCase();
      if (raw != "all" && raw.isNotEmpty())
        opts.languages.addTokens(raw, ",", "");
    } else if (t.startsWithIgnoreCase("--capture-screens=")) {
      const auto raw = t.fromFirstOccurrenceOf("=", false, false).trim().toLowerCase();
      if (raw != "all" && raw.isNotEmpty())
        opts.screens.addTokens(raw, ",", "");
    } else if (t.equalsIgnoreCase("--capture-screens") && i + 1 < tokens.size()) {
      const auto raw = tokens[++i].unquoted().trim().toLowerCase();
      if (raw != "all" && raw.isNotEmpty())
        opts.screens.addTokens(raw, ",", "");
    } else if (t.startsWithIgnoreCase("--lang=")) {
      singleLang = t.fromFirstOccurrenceOf("=", false, false).trim().toLowerCase();
    } else if (t.equalsIgnoreCase("--lang") && i + 1 < tokens.size()) {
      singleLang = tokens[++i].unquoted().trim().toLowerCase();
    }
  }

  if (opts.enabled && opts.outputRoot == juce::File())
    opts.outputRoot = juce::File::getCurrentWorkingDirectory().getChildFile("docs/screenshots");

  if (opts.languages.isEmpty()) {
    if (singleLang.isNotEmpty() && I18n::isSupportedCode(singleLang)) {
      opts.languages.add(singleLang);
    } else {
      for (const auto &info : I18n::supportedLanguages())
        opts.languages.add(info.code);
    }
  }

  opts.languages.trim();
  opts.languages.removeEmptyStrings();
  opts.languages.removeDuplicates(true);

  opts.screens.trim();
  opts.screens.removeEmptyStrings();
  opts.screens.removeDuplicates(true);

  return opts;
}

} // namespace Fanfare::ManualScreenshotTour
