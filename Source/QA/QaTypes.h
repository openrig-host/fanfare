#pragma once

#include <JuceHeader.h>
#include <vector>

namespace Fanfare::QA {

// One pass/fail check produced by the release QA suite.
struct CheckResult {
  juce::String id;     // stable id, e.g. "dsp.quadra.rms"
  juce::String title;  // human-readable description
  bool pass = false;
  juce::String detail; // metrics or failure reason
};

// Aggregates every check plus non-fatal warnings (truncation, bounds...).
struct ProbeReport {
  std::vector<CheckResult> checks;
  std::vector<CheckResult> warnings;

  void addCheck(const juce::String &id, const juce::String &title, bool pass,
                const juce::String &detail = {}) {
    checks.push_back({id, title, pass, detail});
  }
  void addWarning(const juce::String &id, const juce::String &title,
                  const juce::String &detail) {
    warnings.push_back({id, title, false, detail});
  }

  int numFailed() const {
    int n = 0;
    for (const auto &c : checks)
      if (!c.pass)
        ++n;
    return n;
  }

  juce::var toJson() const {
    juce::DynamicObject::Ptr root = new juce::DynamicObject();
    juce::Array<juce::var> checkArr;
    for (const auto &c : checks) {
      juce::DynamicObject::Ptr o = new juce::DynamicObject();
      o->setProperty("id", c.id);
      o->setProperty("title", c.title);
      o->setProperty("pass", c.pass);
      o->setProperty("detail", c.detail);
      checkArr.add(juce::var(o.get()));
    }
    juce::Array<juce::var> warnArr;
    for (const auto &w : warnings) {
      juce::DynamicObject::Ptr o = new juce::DynamicObject();
      o->setProperty("id", w.id);
      o->setProperty("title", w.title);
      o->setProperty("detail", w.detail);
      warnArr.add(juce::var(o.get()));
    }
    root->setProperty("checks", checkArr);
    root->setProperty("warnings", warnArr);
    root->setProperty("numChecks", (int)checks.size());
    root->setProperty("numFailed", numFailed());
    root->setProperty("numWarnings", (int)warnings.size());
    return juce::var(root.get());
  }
};

} // namespace Fanfare::QA
