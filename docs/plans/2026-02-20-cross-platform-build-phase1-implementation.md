# Cross-Platform Build Phase 1 Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Make `cplayer` build and run in development mode on macOS, Windows, and Linux with Vulkan + SDL3 + FFmpeg, without packaging work.

**Architecture:** Keep one shared source tree and one `build.zig`, then add target-aware dependency discovery and platform-specific link resolution. Add minimal platform macros consumed by C runtime setup to gate Vulkan portability flags/extensions. Validate with compile matrix plus local smoke checks.

**Tech Stack:** Zig build system, C/C++, SDL3, Vulkan, FFmpeg, shell scripts, GitHub Actions CI

---

### Task 1: Add build options and OS detection in `build.zig`

**Files:**
- Modify: `build.zig`

**Step 1: Write the failing test**

Create a temporary negative check by running existing build with explicit option that does not yet exist.

**Step 2: Run test to verify it fails**

Run: `zig build -Duse-system-deps=true`
Expected: FAIL with unknown option or no-op behavior that proves option wiring is missing.

**Step 3: Write minimal implementation**

In `build.zig`, add options:
- `use-system-deps` (bool, default true)
- `sdl3-prefix` (string optional)
- `vulkan-prefix` (string optional)
- `ffmpeg-prefix` (string optional)

Add OS detection from target metadata and route to platform-specific dependency setup function stubs.

**Step 4: Run test to verify it passes**

Run: `zig build -Duse-system-deps=true`
Expected: PASS option parsing and proceed to normal dependency resolution.

**Step 5: Commit**

```bash
git add build.zig
git commit -m "build: add cross-platform build options and OS routing"
```

### Task 2: Implement deterministic dependency discovery order

**Files:**
- Modify: `build.zig`

**Step 1: Write the failing test**

Use a command with intentionally missing prefix to force a clear error path.

**Step 2: Run test to verify it fails**

Run: `zig build -Dsdl3-prefix=/tmp/does-not-exist`
Expected: FAIL with clear path-not-found or missing headers/libs message.

**Step 3: Write minimal implementation**

Implement dependency resolution order in `build.zig`:
1. Explicit prefix
2. Platform defaults
3. `pkg-config` (Linux first)
4. Hard fail with actionable message

Remove hardcoded `/opt/homebrew/include` as unconditional include path.

**Step 4: Run test to verify it passes**

Run: `zig build`
Expected: PASS on configured local host.

Run: `zig build -Dsdl3-prefix=/tmp/does-not-exist`
Expected: FAIL with explicit install guidance.

**Step 5: Commit**

```bash
git add build.zig
git commit -m "build: add ordered dependency discovery with explicit diagnostics"
```

### Task 3: Add platform macros and Vulkan portability gating

**Files:**
- Modify: `build.zig`
- Modify: `src/app/app.c`

**Step 1: Write the failing test**

Target non-macOS build path where portability extension should not be unconditional.

**Step 2: Run test to verify it fails**

Run: `zig build -Dtarget=x86_64-linux`
Expected: FAIL now or remain brittle due unconditional portability usage.

**Step 3: Write minimal implementation**

In `build.zig`, define one platform macro per target (`CPLAYER_PLATFORM_MACOS`, `CPLAYER_PLATFORM_WINDOWS`, `CPLAYER_PLATFORM_LINUX`).

In `src/app/app.c`:
- Only set `VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR` on macOS.
- Only request `VK_KHR_portability_subset` device extension on macOS.
- Keep `VK_KHR_SWAPCHAIN_EXTENSION_NAME` everywhere.

**Step 4: Run test to verify it passes**

Run: `zig build`
Expected: PASS on local host.

Run: `zig build -Dtarget=x86_64-linux`
Expected: Configure/compile succeeds as far as host toolchain allows (or fails with expected missing sysroot only, not Vulkan extension logic errors).

**Step 5: Commit**

```bash
git add build.zig src/app/app.c
git commit -m "vulkan: gate portability flags and extensions by platform"
```

### Task 4: Add `zig build doctor` diagnostics step

**Files:**
- Modify: `build.zig`

**Step 1: Write the failing test**

Run the step before implementing it.

**Step 2: Run test to verify it fails**

Run: `zig build doctor`
Expected: FAIL with unknown step.

**Step 3: Write minimal implementation**

Add `doctor` step that prints resolved paths/settings for SDL3/Vulkan/FFmpeg and exits non-zero when key deps are missing.

**Step 4: Run test to verify it passes**

Run: `zig build doctor`
Expected: PASS with dependency status report on configured machine.

**Step 5: Commit**

```bash
git add build.zig
git commit -m "build: add doctor step for dependency diagnostics"
```

### Task 5: Add cross-platform dependency setup docs and scripts

**Files:**
- Modify: `scripts/setup_deps.sh`
- Create: `docs/platforms/macos-dev.md`
- Create: `docs/platforms/linux-dev.md`
- Create: `docs/platforms/windows-dev.md`

**Step 1: Write the failing test**

Attempt to follow docs path that does not exist yet.

**Step 2: Run test to verify it fails**

Run: `ls docs/platforms`
Expected: FAIL or missing target docs.

**Step 3: Write minimal implementation**

Add platform docs with exact install commands and verification commands:
- `zig build doctor`
- `zig build`
- `zig build run -- <file>`

Keep `scripts/setup_deps.sh` focused on project local deps (ImGui) and add notes linking to platform dependency docs.

**Step 4: Run test to verify it passes**

Run: `ls docs/platforms`
Expected: PASS with 3 platform docs visible.

Run: `zig build doctor`
Expected: outputs next steps that align with docs.

**Step 5: Commit**

```bash
git add scripts/setup_deps.sh docs/platforms/macos-dev.md docs/platforms/linux-dev.md docs/platforms/windows-dev.md
git commit -m "docs: add three-platform development setup guides"
```

### Task 6: Add CI compile matrix for macOS/Linux/Windows

**Files:**
- Create: `.github/workflows/build-matrix.yml`

**Step 1: Write the failing test**

Validate that no CI workflow currently enforces the matrix.

**Step 2: Run test to verify it fails**

Run: `ls .github/workflows`
Expected: Missing or incomplete workflow for three-platform compile matrix.

**Step 3: Write minimal implementation**

Create workflow with matrix `{macos-latest, ubuntu-latest, windows-latest}`:
- install Zig
- install platform deps
- run `zig build`

Avoid runtime playback in CI for Phase 1.

**Step 4: Run test to verify it passes**

Run local lint check if available (or commit and observe CI).
Expected: workflow syntax valid and matrix jobs trigger.

**Step 5: Commit**

```bash
git add .github/workflows/build-matrix.yml
git commit -m "ci: add macOS Linux Windows compile matrix"
```

### Task 7: Execute platform validation checklist and capture results

**Files:**
- Create: `docs/plans/2026-02-20-cross-platform-build-phase1-validation.md`

**Step 1: Write the failing test**

Run validation before documenting results file.

**Step 2: Run test to verify it fails**

Run: `ls docs/plans/2026-02-20-cross-platform-build-phase1-validation.md`
Expected: missing file.

**Step 3: Write minimal implementation**

Create validation log template with sections per OS:
- Environment
- Build command/output status
- Run smoke status
- Known issues

Fill in confirmed local results and leave explicit TODO markers for unavailable environments.

**Step 4: Run test to verify it passes**

Run: `zig build`
Expected: PASS on current host.

Run: `zig build run -- <sample-file>`
Expected: window opens and playback starts.

**Step 5: Commit**

```bash
git add docs/plans/2026-02-20-cross-platform-build-phase1-validation.md
git commit -m "docs: record phase1 cross-platform build validation"
```

## Final Verification Gate

Run:
- `zig build doctor`
- `zig build`
- `zig build -Doptimize=ReleaseSafe`
- `zig build run -- <sample-file>`

Expected:
- Doctor reports resolved dependencies or actionable missing-dependency errors.
- Build succeeds on configured host.
- Runtime smoke behaves correctly.

## Notes on YAGNI and Scope Control

- Do not add packaging/signing/notarization steps in this plan.
- Do not introduce alternate render backends.
- Do not add native audio backends.
- Keep changes minimal and focused on build portability foundations.
