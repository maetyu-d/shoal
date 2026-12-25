# Packaging

Follow the Release build in the README. Test the same output you distribute. Include the applicable source and license notices. The supplied package is a local Apple silicon development build. It has an ad hoc signature. It has no Developer ID signature or notarization.

## macOS

```sh
ditto desktop/Shoal_artefacts/Release/Shoal.app package/Shoal.app
codesign --force --sign - package/Shoal.app
codesign --verify --deep --strict package/Shoal.app
package/Shoal.app/Contents/MacOS/Shoal --self-test
ditto -c -k --keepParent package/Shoal.app package/Shoal-macOS.zip
```

The self-test opens an application window, runs editor checks, then quits. An interactive user session is required. Intel and universal builds require their own test runs. Shoal is distributed under AGPLv3, which is also the JUCE license it uses, so a package must include LICENSE, THIRD_PARTY.md and docs/licenses, and its source must be available at the matching tag.

## Windows x64

Use a Visual Studio x64 generator with C++20 support. Set the two dependency overrides to Windows paths, use -A x64 and build Release. Collect Shoal_artefacts/Release/Shoal.exe and Release/shoal_cli.exe. Inspect dependencies using dumpbin /dependents and provide the corresponding Microsoft runtime if needed. Run the headless suite and Shoal.exe --self-test in a clean interactive environment. This procedure is unverified.

## Linux

The headless configuration is intended for CI. Run CTest with the JSON source override or opt into fetching. No Linux binary is included.

## 0.1.1 changes

The package includes shoal_benchmark. Build it explicitly with the shoal_benchmark target. See Playback.md for the device test. The repository workflow defines Linux, Windows x64 and macOS build jobs. It has not been pushed or run on remote runners during this local session.
