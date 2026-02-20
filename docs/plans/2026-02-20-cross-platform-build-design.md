# CPlayer Cross-Platform Build Design (Phase 1)

## 1. Scope and Goals

### In Scope
- Enable development builds on macOS, Windows, and Linux.
- Ensure local compile and run workflows are available on all three platforms.
- Keep Vulkan as the only renderer backend.
- Keep SDL3 audio output as the cross-platform audio layer.

### Out of Scope
- Packaging/distribution artifacts (`.app`, `.exe` installers, `.deb/.rpm`).
- Codesign, notarization, and release pipeline work.
- Hardware decode implementation.
- Playlist, performance monitor, and media detail features.

### Definition of Done
- `zig build` succeeds on macOS, Windows, and Linux developer setups.
- `zig build run -- <media>` launches and starts playback on each platform.
- Dependency install/build documentation exists for all platforms.
- CI covers at least compile checks for all target OSes.

## 2. Current Baseline

- Build entrypoint: `build.zig`.
- Core dependencies: SDL3, Vulkan loader, FFmpeg (`avformat`, `avcodec`, `swscale`, `swresample`, `avutil`).
- Current build has macOS-specific include path coupling (`/opt/homebrew/include`).
- Runtime currently uses SDL3 window/events + Vulkan swapchain + FFmpeg decode path.

## 3. Build System Design

### 3.1 Platform-Aware Build Configuration
- Detect target OS via Zig target metadata (`macos`, `windows`, `linux`).
- Keep source file list unified; only dependency discovery and linking differ by platform.
- Introduce build options:
  - `-Duse-system-deps=true|false` (default `true`)
  - `-Dsdl3-prefix=<path>`
  - `-Dvulkan-prefix=<path>`
  - `-Dffmpeg-prefix=<path>`

### 3.2 Dependency Discovery Order
1. Explicit `*-prefix` arguments.
2. Platform default install locations.
3. `pkg-config` (primary on Linux, optional elsewhere).
4. Hard fail with actionable install hints.

This removes single-platform assumptions while keeping deterministic failure behavior.

### 3.3 Platform Link Strategy

#### macOS
- Preserve Homebrew-friendly resolution.
- Link SDL3, Vulkan loader, FFmpeg dynamically.
- Retain MoltenVK runtime expectation for development.

#### Linux
- Prefer `pkg-config` for cflags/libs.
- Add common system libs (`pthread`, `dl`, `m`) only when needed by toolchain.

#### Windows
- Support MSYS2 and explicit prefix layouts.
- Link against import libraries for SDL3, Vulkan (`vulkan-1`), and FFmpeg.
- Document runtime DLL path requirement for development runs.

### 3.4 Diagnostics Step
- Add `zig build doctor` to report:
  - Resolved include/library locations.
  - Missing dependencies by name.
  - Platform-specific next-step suggestions.

## 4. Runtime Portability Adjustments Required for Build Success

Even though this phase centers on build enablement, two runtime portability updates are required to avoid false-positive build success.

### 4.1 Vulkan Extension Enablement by Platform
- Current code requests portability-related flags/extensions unconditionally.
- Design change:
  - Enable portability-related instance/device options only on macOS.
  - On Windows/Linux, request only required cross-platform Vulkan extensions.

### 4.2 Resize/Event Handling
- Keep generic SDL resize events as primary logic.
- Treat Metal-specific resize events as macOS supplemental events only.

## 5. Validation Matrix

### Build Validation
- macOS: `zig build`, `zig build -Doptimize=ReleaseSafe`
- Linux: `zig build`
- Windows: `zig build`

### Runtime Smoke Validation
- Start app, open media file, audio/video playback begins.
- Resize window repeatedly; playback remains responsive.
- Exit cleanly without crash.

### CI Baseline
- Run compile-only checks per target OS.
- Reserve runtime smoke tests for local/manual validation in Phase 1.

## 6. Risks and Mitigations

- Windows dependency layout variance.
  - Mitigation: explicit `*-prefix` support and MSYS2 examples.
- Linux distribution differences.
  - Mitigation: `pkg-config` first, distro-specific install docs.
- Vulkan portability mismatch.
  - Mitigation: centralize extension assembly by OS.
- Headless CI limitations.
  - Mitigation: compile checks in CI, runtime smoke outside CI.

## 7. Phase 1 Implementation Breakdown

1. Refactor `build.zig` dependency resolution and remove hardcoded Homebrew-only include path assumptions.
2. Add compile-time platform macros for C sources.
3. Gate Vulkan portability instance/device configuration by platform in `src/app/app.c`.
4. Add `zig build doctor` diagnostics step.
5. Add three-platform dependency setup and troubleshooting documentation.
6. Record platform-by-platform validation outcomes.

## 8. Success Output of This Design Phase

- Approved design for cross-platform development build enablement.
- Design document saved at `docs/plans/2026-02-20-cross-platform-build-design.md`.
- Ready to produce implementation plan for execution.
