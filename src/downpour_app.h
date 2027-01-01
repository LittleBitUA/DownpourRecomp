// downpour - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <string_view>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/logging.h>
#include <rex/rex_app.h>
#include <rex/runtime.h>

#include "downpour_iso_installer.h"
#include "downpour_title_update_installer.h"

// === DPOUR MIGRATION 2026-07-24: native-render Phase 1b overlay registration ===
#include <rex/ui/window.h>
#include <rex/ui/windowed_app_context.h>
#ifndef DPOUR_NO_NATIVE_RENDER
#include "downpour_native_overlay.h"
#endif

// dpour-fork 2026-09-02: the dof-scale experiment (scaling UE3 DoF blur
// kernels for upscaled resolutions by patching guest memory) is REMOVED by
// owner decision - the cells it patched turned out to hold FName metadata,
// not float defaults, so it never changed the picture.

class DownpourApp : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<DownpourApp>(new DownpourApp(ctx, "downpour",
        PPCImageConfig));
  }

  // Gate the runtime launch behind Title Update 1: if the user has not yet
  // staged default.xexp next to the game files, open the installer wizard and
  // pause path finalization until they finish. Mirrors the Skate 3 / EA
  // installer pattern (see mchughalex/skate3recomp/src/skate3_app_common.cpp).
  // Honors a DOWNPOUR_INSTALL_TU env override for headless installs.
  // PR #27 (Alexbeav): first-run install chain. Game data missing -> the disc
  // image (ISO) wizard extracts the user's own dump; TU1 missing -> the TU
  // wizard (unchanged). DOWNPOUR_INSTALL_ISO / DOWNPOUR_INSTALL_TU env
  // overrides serve headless installs.
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults,
      std::function<void(rex::PathConfig)> resume) override {
    rex::PathConfig runtime_paths = defaults;
    const auto& game_root = runtime_paths.game_data_root;

    if (!downpour::IsGameDataInstalled(game_root)) {
      if (const char* iso = std::getenv("DOWNPOUR_INSTALL_ISO");
          iso != nullptr && *iso != '\0') {
        std::string error;
        REXLOG_INFO("Installing game data from DOWNPOUR_INSTALL_ISO={}", iso);
        if (!downpour::InstallGameDataFromIso(iso, game_root, nullptr, nullptr,
                                              error)) {
          REXLOG_ERROR("Automated game data installation failed: {}", error);
        }
      }
    }
    if (!downpour::IsGameDataInstalled(game_root)) {
      REXLOG_INFO(
          "Silent Hill: Downpour game data not found at {}; launching the "
          "disc image installer.",
          game_root.string());
      downpour::ShowIsoInstallWizard(imgui_drawer(), std::move(runtime_paths),
                                     std::move(resume));
      return std::nullopt;
    }

    if (!downpour::IsTitleUpdateInstalled(game_root)) {
      if (const char* tu = std::getenv("DOWNPOUR_INSTALL_TU");
          tu != nullptr && *tu != '\0') {
        std::string error;
        REXLOG_INFO("Installing title update from DOWNPOUR_INSTALL_TU={}", tu);
        const bool ok =
            std::string_view(tu) == "download"
                ? downpour::TryDownloadAndStageTitleUpdate(game_root, error)
                : downpour::StageTitleUpdateFromFile(tu, game_root, error);
        if (!ok) {
          REXLOG_ERROR("Automated title update installation failed: {}", error);
        }
      }
    }
    if (downpour::IsTitleUpdateInstalled(game_root)) {
      return runtime_paths;
    }
    REXLOG_INFO(
        "Silent Hill: Downpour Title Update 1 not staged at {}; launching the "
        "title update installer.",
        game_root.string());
    downpour::ShowTitleUpdateInstallWizard(
        imgui_drawer(), std::move(runtime_paths), std::move(resume));
    return std::nullopt;
  }

  // Portable layout: keep user data (saves + per-content profiles) and the
  // runtime PSO/texture cache right next to the executable rather than under
  // %Documents%/downpour. This makes the distribution a true drop-anywhere
  // archive — no leftovers in user profile, easy to back up / move / delete.
  // Cvar overrides (`user_data_root`, `cache_path`) in downpour.toml still
  // win; this only changes the *default* when neither cvar is set.
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const auto exe_folder = rex::filesystem::GetExecutableFolder();
    const auto default_user_folder = rex::filesystem::GetUserFolder() / "downpour";
#if defined(__linux__)
    // Distro packages live under a read-only prefix (/usr/bin, /opt, ...).
    // Keep the portable layout when the executable directory is writable, but
    // fall back to XDG user/cache directories for system-wide installs.
    auto directory_writable = [](const std::filesystem::path& directory) {
      const auto probe_path = directory / ".downpour-write-test";
      std::error_code ec;
      std::ofstream probe(probe_path, std::ios::binary | std::ios::trunc);
      const bool writable = probe.good();
      probe.close();
      if (writable) {
        std::filesystem::remove(probe_path, ec);
      }
      return writable;
    };
    const bool exe_writable = !exe_folder.empty() && directory_writable(exe_folder);
    if (!paths.game_data_root.empty() && paths.game_data_root.is_relative() &&
        !exe_folder.empty()) {
      // A portable downpour.toml contains game_data_root = "assets" relative
      // to the installation directory; don't depend on the process CWD (which
      // a .desktop launcher or terminal in another directory won't set).
      paths.game_data_root = exe_folder / paths.game_data_root;
    }
    if (paths.game_data_root.empty() && !exe_folder.empty()) {
      paths.game_data_root =
          exe_writable ? (exe_folder / "assets") : (default_user_folder / "assets");
      REXLOG_INFO("No game_data_root configured; defaulting to {}",
                  paths.game_data_root.string());
    }
#endif
    if (exe_folder.empty()) {
      return;  // Defensive: keep SDK defaults if we can't resolve.
    }
    const bool user_was_default = paths.user_data_root == default_user_folder;
    if (!user_was_default) {
      return;  // Explicit user_data_root cvar / config wins.
    }

#if defined(__linux__)
    if (exe_writable) {
      paths.user_data_root = exe_folder / "user";
      const auto old_user_cache = default_user_folder / "cache";
      if (paths.cache_root == old_user_cache || paths.cache_root.empty()) {
        paths.cache_root = exe_folder / "cache";
      }
    } else {
      paths.user_data_root = default_user_folder;
      const auto old_user_cache = default_user_folder / "cache";
      if (paths.cache_root == old_user_cache || paths.cache_root.empty()) {
        std::filesystem::path cache_base;
        if (const char* xdg_cache_home = std::getenv("XDG_CACHE_HOME");
            xdg_cache_home && *xdg_cache_home) {
          cache_base = xdg_cache_home;
        } else if (const char* home = std::getenv("HOME"); home && *home) {
          cache_base = std::filesystem::path(home) / ".cache";
        }
        paths.cache_root = cache_base.empty() ? (default_user_folder / "cache")
                                              : (cache_base / "downpour");
      }
      REXLOG_INFO("Executable directory is not writable; using XDG paths for user/cache data");
    }
#else
    // Portable layout: keep user data (saves + per-content profiles) and the
    // runtime PSO/texture cache right next to the executable rather than under
    // %Documents%/downpour.
    paths.user_data_root = exe_folder / "user";
    // SDK derives default cache_root = user_data_root/cache when no cvar.
    // If the resolved cache still lives under the old %Documents% path,
    // redirect it too so they stay together.
    const auto old_user_cache = default_user_folder / "cache";
    if (paths.cache_root == old_user_cache || paths.cache_root.empty()) {
      paths.cache_root = exe_folder / "cache";
    }
#endif
  }

  // Custom window title — overrides the default "downpour <build-stamp>" form
  // so end users see the marketing title in the OS task bar / alt-tab list,
  // not the internal SDK identifier. NVIDIA ShadowPlay / OBS / streaming tools
  // also use the window title to label captures, which is why we want it
  // clean and stable rather than version-stamped per build.
  std::string GetWindowTitle() const override {
    return "Silent Hill: Downpour v1.1.8 | \xc2\xabLittle Bit\xc2\xbb";
  }

  // === DPOUR MIGRATION 2026-07-24: native-render Phase 1b ===
  // Runs on the UI thread once the presenter + ImGui are set up. We piggyback
  // on it to register the native-D3D12 overlay drawer (no-op unless the env var
  // DPOUR_NR_OVERLAY is set). Revert: delete this override.
  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    (void)drawer;
    // Runtime/graphics_system are not wired yet at OnCreateDialogs time (the SDK
    // moves config.graphics into the runtime later, and calls window
    // SetPresenter right after this). Defer to the UI thread and retry each tick
    // until runtime()->graphics_system() is live, then register once.
    ScheduleNativeOverlayRegistration(0);
  }

  void ScheduleNativeOverlayRegistration(int attempt) {
    rex::ui::Window* w = window();
    if (w == nullptr) {
      return;
    }
    w->app_context().CallInUIThreadDeferred([this, attempt]() {
      rex::Runtime* rt = runtime();
      rex::system::IGraphicsSystem* gs = rt ? rt->graphics_system() : nullptr;
#ifdef DPOUR_NO_NATIVE_RENDER
      (void)gs;
      (void)attempt;
#else
      if (!dpour_nr::MaybeRegisterNativeOverlay(gs) && attempt < 1200) {
        ScheduleNativeOverlayRegistration(attempt + 1);  // not ready — next tick
      }
#endif
    });
  }

  // SDK v0.8.1.19+ handles Win32 MMCSS + high_resolution_timer automatically
  // (cvars win32_mmcss / win32_high_resolution_timer, both default true).
  // Override hooks here only if you need Downpour-specific behavior:
  // void OnPostInitLogging() override {}
  // void OnPreSetup(rex::RuntimeConfig& config) override {}
  // void OnLoadXexImage(std::string& xex_image) override {}
  // void OnPostSetup() override {}
  // void OnShutdown() override {}
};
