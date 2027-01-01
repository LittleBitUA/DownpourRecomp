# AGENTS.md

This repo is the **host app shell + build/codegen metadata** for a static
recompilation of *Silent Hill: Downpour* (Xbox 360). It does not contain the
recompiled game code or the runtime: both come from the external
[LittleBitUA/rexglue-sdk-dpour](https://github.com/LittleBitUA/rexglue-sdk-dpour)
fork (`dpour-main` branch). Runtime/gameplay fixes usually belong there, not
here.

## Layout and ownership

- `src/main.cpp` — entrypoint (`REX_DEFINE_APP`), optional DirectX Agility SDK exports.
- `src/downpour_app.h` — `DownpourApp`: first-run install gate, portable
  `user/` + `cache/` paths next to the exe, window title/version.
- `src/downpour_iso_installer.*` — first-run ISO → `assets/` extraction wizard.
- `src/downpour_title_update_installer.*` — TU1 (`default.xexp`) staging/download;
  contains pinned payload sizes and SHA-256 hashes.
- `downpour_manifest.toml` — ReXGlue codegen entrypoint. It targets the merged
  TU1 XEX `assets/default.tu1.xex`, **not** `assets/default.xex` as the README
  build snippet suggests. The base XEX is kept for installer verification.
- `downpour_config.toml` — hand-maintained codegen metadata: extra function
  entries (tail targets, missed vtable/indirect-call targets) and switch tables.
  When new guest code crashes with "unregistered function/call/branch", the fix
  is usually adding/promoting an address here and regenerating, not editing
  `generated/` (which is gitignored and derived from game code).
- `xenia_patches.toml` — reference patch list; not referenced by CMake/codegen.
- `docs/` — release history and investigation write-ups (technical context for
  rendering/audio fixes); `docs/CHANGELOG.md` is the full release log.

## Build and verification

There is no test, lint, or CI suite in this repo. Verification is a successful
Windows build plus in-game testing. Build prerequisites and the canonical
sequence are in README ("Building from source"): Windows 10/11, VS 2022 C++
workload, CMake ≥ 3.25, Ninja, Clang on PATH, and the user's own game files.

```bash
git clone https://github.com/LittleBitUA/rexglue-sdk-dpour.git
# place legally-owned game dump under assets/ (gitignored)
rexglue codegen --manifest downpour_manifest.toml   # before CMake
cmake -G Ninja -B out/build/win-amd64 -DCMAKE_BUILD_TYPE=RelWithDebInfo \
      -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
      -DREXSDK_DIR=<path-to-rexglue-sdk-dpour>
ninja -C out/build/win-amd64 downpour
```

`CMakeLists.txt` includes `generated/rexglue.cmake` and
`generated/default/downpour_init.h`, so configure fails until codegen has
produced `generated/` (and the SDK is available). `CMakePresets.json` provides
platform presets (`win-amd64-release`, `linux-amd64-*`, etc.) using
`clang`/`clang-20`; the release target is Windows. `downpour.exe` and
`rexruntimerd.dll` are a matched pair — deploy together.

Headless installer env vars: `DOWNPOUR_INSTALL_ISO=<iso>` and
`DOWNPOUR_INSTALL_TU=<file-or-"download">`.

## Non-obvious constraints

- **Never commit game content or derivatives:** no XEX/ISO/DLC, `assets/`,
  `generated/`, captures/screenshots/video of the game, or game-linked binaries.
  `.gitignore` enforces most of this; keep it that way.
- **CPU baseline is x86-64 + SSSE3, no AVX2** (issue #11).
  `DPOUR_ENABLE_X86_64_V3` defaults OFF. If you touch `-march`, also update the
  Snappy feature-detection cache overrides in `CMakeLists.txt` — Snappy uses its
  own detection and ignores directory compile options, so mismatched settings
  reintroduce illegal AVX2/BMI2 instructions.
- **DirectX Agility SDK exports are debug-only.** Release builds must not
  define `DPOUR_AGILITY_SDK`; exporting them without the bundled `D3D12\` folder
  breaks boot on Windows 10/older Windows 11 (issue #29). Enable locally with
  `-DDPOUR_AGILITY_SDK=1` and put `D3D12Core.dll` (and optionally the debug
  layer) beside the exe.
- **Native render is retired.** `DPOUR_NO_NATIVE_RENDER=1` is defined globally;
  the native overlay sources/docs are archived, and all hooks are compiled out.
  Do not re-enable or delete the guards without owner direction.
- Version string lives in `DownpourApp::GetWindowTitle()` in
  `src/downpour_app.h`; keep it in sync with README/release notes when bumping.
