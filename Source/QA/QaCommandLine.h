#pragma once

#include <JuceHeader.h>

namespace Fanfare::QA {

struct QaCommandLineOptions {
  bool enabled = false;
  juce::File reportFile;
};

inline bool isQaCommandLine(const juce::String &commandLine) {
  auto tokens = juce::StringArray::fromTokens(commandLine, true);
  for (const auto &raw : tokens) {
    const auto t = raw.unquoted();
    if (t.equalsIgnoreCase("--run-qa-suite") ||
        t.startsWithIgnoreCase("--run-qa-suite="))
      return true;
  }
  return false;
}

inline QaCommandLineOptions parseQaCommandLine(const juce::String &commandLine) {
  QaCommandLineOptions opts;
  auto tokens = juce::StringArray::fromTokens(commandLine, true);
  for (int i = 0; i < tokens.size(); ++i) {
    const auto t = tokens[i].unquoted();
    if (t.startsWithIgnoreCase("--run-qa-suite=")) {
      opts.enabled = true;
      opts.reportFile =
          juce::File(t.fromFirstOccurrenceOf("=", false, false).unquoted());
    } else if (t.equalsIgnoreCase("--run-qa-suite")) {
      opts.enabled = true;
      if (i + 1 < tokens.size() && !tokens[i + 1].unquoted().startsWith("--"))
        opts.reportFile = juce::File(tokens[++i].unquoted());
    }
  }
  if (opts.enabled && opts.reportFile == juce::File())
    opts.reportFile = juce::File::getCurrentWorkingDirectory()
                          .getChildFile("qa-report-app.json");
  return opts;
}

} // namespace Fanfare::QA
