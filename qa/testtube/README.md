# Fanfare TestTube Integration

This directory holds Fanfare-owned TestTube manifests and verification policies. TestTube's generic CLI lives in `https://github.com/openrig-host/TestTube`.

## Local Execution

```powershell
# Out-of-tree build of the headless selftest target
cmake -S . -B ..\fanfare-testtube-build -G "Visual Studio 18 2026" -DJUCE_ROOT=C:/JUCE
cmake --build ..\fanfare-testtube-build --config Release --target selftest -- /m

# Run TestTube checks (replace path with your TestTube checkout)
$env:PYTHONPATH = "y:\Antigravity\TestTube\src"
python -m testtube doctor `
  --project . `
  --manifest qa/testtube/manifest.json `
  --build-dir ..\fanfare-testtube-build `
  --config Release

python -m testtube check `
  --project . `
  --manifest qa/testtube/manifest.json `
  --policy qa/testtube/policy.json `
  --tier pr `
  --build-dir ..\fanfare-testtube-build `
  --config Release
```

Passing this PR gate covers only the listed headless CTest targets. It does not replace `tools/run_release_qa.py` or real-rig stage verification required by `Source/docs/specs/current/platform/release-policy.md`.
