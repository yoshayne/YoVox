# VERSIONS.md — verified toolchain versions

Checked per `CLAUDE.md` §0 before starting M1. Re-check (do not rely on memory) at the start of any session where these might be stale, and update this file.

| Tool | Verified version | Source | Checked |
|---|---|---|---|
| JUCE | **9.0.7** (tag `9.0.7`) | https://github.com/juce-framework/JUCE/releases/latest | 2026-12-14 |
| CMake (latest stable) | 4.5.1 | https://github.com/Kitware/CMake/releases/latest | 2026-12-14 |
| CMake (minimum required by JUCE) | 3.22 | JUCE `README.md` at tag `9.0.7` | 2026-12-14 |
| pluginval | v1.0.4 | https://github.com/Tracktion/pluginval/releases/latest | 2026-12-14 |
| VST3 SDK | Bundled with JUCE 9.0.7 (no separate copy added) | JUCE repository | 2026-12-14 |

**Re-checked 2026-12-16 (start of M7):** JUCE 9.0.7, CMake 4.5.1 and pluginval v1.0.4 are still the latest stable releases (pluginval v2.0.0 is a beta, not used). No pin changes.

**Re-checked 2026-12-17 (start of M12):** release tags read with `git ls-remote --tags`: JUCE 9.0.7, CMake v4.5.1 and pluginval v1.0.4 are still the newest stable versions. No pin changes.

## CMake policy for this project

We pin CMake's `cmake_minimum_required` to **3.22** (JUCE's stated floor) so the project builds on whatever recent CMake a developer or CI runner has, rather than forcing everyone onto 4.5.1. `macos-latest` and `windows-latest` GitHub Actions runner images both ship CMake well above 3.22, so no explicit CMake install step is needed in CI for now; if a runner image ever regresses below 3.22, add an explicit install step then.

## JUCE pin

`CMakeLists.txt` uses `FetchContent` to pull JUCE at tag `9.0.7` exactly (not a floating branch), so builds are reproducible. Bump this tag deliberately in a future milestone, re-reading `BREAKING_CHANGES.md` for the new tag first.

### JUCE 9.x breaking changes reviewed (tags 9.0.0–9.0.7)

Read `BREAKING_CHANGES.md` at tag `9.0.7`. Nothing in the 9.x line affects APVTS, `juce::dsp`, the VST3/AU wrappers, or `FetchContent` usage. Relevant notes for this project:

- **Linux:** `libxi-dev` is now required to build JUCE (unless `JUCE_USE_XINPUT=0`). OpenGL on Linux now uses EGL, so `libegl-dev` is needed if OpenGL is used. We don't currently target Linux plugin builds, but Linux may be used for local dev/CI tooling, so this is noted for later.
- **Windows:** multi-touch is now off by default; not relevant until/unless we add touch UI.
- **9.0.5:** Projucer's default macOS/iOS deployment targets rose to macOS 12.0 / iOS 15.0. We don't use the Projucer (CMake-only), but we set our own macOS deployment target explicitly in `CMakeLists.txt` regardless.
- Nothing requires any code changes for M1.

## VST3 SDK license

We use the VST3 SDK bundled inside the JUCE 9.0.7 checkout — no second copy is added. Steinberg's VST3 SDK is dual-licensed (GPLv3, or Steinberg's proprietary VST3 license via Steinberg's licensing portal); JUCE's own VST3 wrapper code is MIT. Per `CLAUDE.md` §1.1 we keep all our own dependencies MIT/BSD/ISC/Apache/zlib — this doesn't change VST3 SDK terms, which are Steinberg's and apply however the plugin is built. **No action needed to build and test privately**; before any commercial VST3 distribution, confirm the chosen Steinberg licensing path (this is listed in `CLAUDE.md`'s Open Questions / JUCE license tier item and needs Shayne's confirmation, not an engineering decision).

## JUCE license tier — NOT YET CONFIRMED

Per `CLAUDE.md` §0.2 and the Open Questions list: the JUCE commercial/indie/personal license tier has not been confirmed with Shayne. Development and private testing proceed under this assumption with no issue (JUCE's free "JUCE 9" personal tier covers private, non-commercial building and testing). **Do not release, sell, or distribute YoVox publicly until Shayne confirms the license tier** at https://juce.com/juce-licensing — flagged again at M12 (release engineering; was M9 before the 2026-12-16 renumbering).

## GitHub Actions

CI uses `macos-latest` (Apple Silicon) and `windows-latest` runner images (see the Mac build machine notes below) (GitHub-hosted, auto-updating) with current major versions of `actions/checkout` (v4) and `actions/upload-artifact` (v4). These aren't pinned to a specific minor/patch — GitHub's runner images and these actions are maintained as moving targets by design, and `CLAUDE.md` doesn't ask us to pin them further. If a CI run fails due to a runner-image or action change, fix it then and note it here.

### Mac build machine (2026-12-15)

On 2026-12-15 GitHub cancelled three attempts at the `macos-latest` job (Apple Silicon, macOS 26 arm64) with "The job was not acquired by Runner of type hosted even after multiple attempts". GitHub's own notice said capacity was constrained for macOS arm64 runners. With Shayne's approval, the Mac job now runs on `macos-26-intel`. That is the same macOS 26 image on Intel, listed as a standard runner in the actions/runner-images README checked that day; the `-large`/`-xlarge` labels are paid larger runners and are not used.

The plugin is still universal (`CMAKE_OSX_ARCHITECTURES "arm64;x86_64"`, cross-compiled by Xcode), and a new CI step checks with `lipo -archs` that every bundle has both slices. One limit: pluginval and the unit tests on that machine exercise only the Intel slice. Switch back to `macos-latest` once the Apple Silicon pool is reliable again. GitHub has said Intel images are being phased out, so check the runner-images README before relying on this long-term.

**2026-12-16 update.** With Shayne's go-ahead, the Mac plugin is now built on both machines: `macos-latest` (Apple Silicon) and `macos-26-intel`. Each build makes the same universal plugin. Building on both runs the unit tests and pluginval natively on each chip type, and when one pool has no free machine the other still produces a download (artifacts `YoVox-macOS-built-on-AppleSilicon` and `YoVox-macOS-built-on-Intel`).

The first two Intel runs (49612127170, 49646021251) failed only at "Run pluginval on AU". pluginval reported "No types found": macOS had not yet registered the freshly installed AU. A new step, "Register AU with macOS", restarts `AudioComponentRegistrar` and waits up to 60 s for `auval -a` to list `aufx Yvx1 Roms`, then runs Apple's `auval -v` as an extra check. The build, unit tests, universal-binary check and VST3 pluginval all passed in both of those runs.

**2026-12-16, M6 build.** At Shayne's request the Intel Mac job (`macos-26-intel`) was removed: CI now builds on `macos-latest` (Apple Silicon) and `windows-latest` only. The Mac plugin is still universal and the `lipo` check still confirms both slices, but its tests and pluginval now run on the Apple Silicon half only. The "Register AU with macOS" step stays, since it helps on any Mac. The first M6 Mac job was again cancelled for lack of an Apple Silicon machine. With Shayne's go-ahead, the workflow gained a manual option (`workflow_dispatch`, input `mac_machine`: `apple-silicon` or `intel`). `intel` builds only the Mac plugin, on `macos-26-intel` — the same universal plugin, with tests and pluginval on the Intel half. Pushes are unchanged.

**2026-12-16, M7 build.** Shayne chose the Intel Mac for builds, since it is usually free and makes the same universal plugin (Intel + Apple Silicon inside, checked by `lipo`). A manual run now defaults to `mac_machine = intel` and builds Windows as well. The trade-off: the unit tests and pluginval run on the plugin's Intel half only; the Apple Silicon half is compiled and checked to be present, but not run in CI. Pushes still use `macos-latest` + `windows-latest` (and M7 commits carry `[skip ci]`).
