# Generated assets and their source files

[Current internal contracts](../README.md) · Observed on `ba11528`

Which inputs the app serves or installs, and which outputs need regenerating when the inputs change.

## Owners and callers

The generators define how editable assets become checked-in headers or installer data. The web server, template loader, library startup and CMake consume the resulting payloads.

## Observed contract

- The website-facing assets used by the Tablet HUD include editable files under `Source/Web/static` and files from the manual. The PowerShell generator creates `EmbeddedWebAssets.h`. The server can prefer files on disk, so a correct development preview can coexist with stale bytes in a shipped binary. [Web generator](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/generate_assets.ps1#L22) · [Static file and compiled fallback order](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L2346)
- The controller generator reads the top-level template JSON files in sorted order and writes an embedded UTF-8 byte array. The external-synth receive subdirectory is outside that input set. The Sound Library catalog uses a separate generator for its S-Group manifest data. [Controller inputs and output](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/generate_template_library.py#L1) · [Controller array encoding](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/generate_template_library.py#L30) · [Sound Library manifest generator](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/generate_soundlibrary_catalog.py#L1)
- Bundled presets and strips generate both `BundledAssetsData.h` and Windows installer data. Library startup can seed embedded assets. CMake also builds binary resources from its declared input files. [Bundled generator inputs and outputs](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/tools/generate_bundled_assets.py#L5) · [Startup seeding](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RigLibrary.h#L54) · [CMake binary resources](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/CMakeLists.txt#L398)

## When changing this area

Edit the authoritative input, regenerate the relevant outputs and review the input-to-payload change. Choose the check based on the consumer. The browser can load a file on disk, while the installer, fresh profile or compiled fallback can use different bytes.

## Verification

Regenerate in a clean checkout and compare against the committed outputs. When byte differences are expected, account for them, such as line endings. Check the compiled HUD fallback and a first-run seeded profile when their inputs change.

## Related contracts

[Build, tests and release](../platform/build-test-release.md) · [Application data](../platform/application-data.md) · [Stage Setup](../control/stage-setup.md) · [Tablet HUD](../control/tablet-hud.md) · [Sound Library installation](../sounds/library-install.md)
