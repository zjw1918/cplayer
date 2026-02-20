# Cross-platform build phase 1 validation snapshot (macOS-validated) (2026-02-20)

## Context

- Task: 7
- Worktree: `/Volumes/toshibassd/workspace/a-dev/pj-zig/cplayer/.worktrees/cross-platform-build-phase1`
- Local host OS: macOS (`darwin`)
- Scope precision: only macOS was validated locally in this report; Linux and Windows remain TODO.

## Reproducibility metadata

- Validation date: 2026-02-20
- Zig version: `0.15.2`
- OS version: macOS `26.3` (build `25D125`)
- Key dependency versions (Homebrew): `sdl3 3.4.0`, `vulkan-loader 1.4.341.0`, `molten-vk 1.4.0`, `ffmpeg 8.0.1_2`
- Dependency version query note: `pkg-config`/`pkgconf` binaries were not available in this shell; Homebrew versions are recorded instead.

## Validation matrix

| OS | Environment status | Build status | Run smoke status | Known issues |
| --- | --- | --- | --- | --- |
| macOS | Verified locally. `zig build doctor` resolved SDL3, Vulkan, and FFmpeg from `/opt/homebrew`. | PASS: `zig build`, `zig build -Doptimize=ReleaseSafe`, `zig build -Doptimize=ReleaseFast`. | SKIPPED (no local sample media file found in worktree for `zig build run -- <sample-file>`). | No build-time issues observed in this run. Runtime smoke remains TODO after sample media is available. |
| Linux | TODO: Not validated on this host. | TODO: Not validated on this host. | TODO: Not validated on this host. | Owner: TODO. Next action: run Linux validation commands on target host. Target date: TODO (YYYY-MM-DD). |
| Windows | TODO: Not validated on this host. | TODO: Not validated on this host. | TODO: Not validated on this host. | Owner: TODO. Next action: run Windows (MSYS2 UCRT64) validation commands on target host. Target date: TODO (YYYY-MM-DD). |

## Local command results

### `zig build doctor`

Status: PASS

Output:

```text
Dependency doctor target: native
[ok] SDL3: prefix include=/opt/homebrew/include lib=/opt/homebrew/lib
[ok] Vulkan: prefix include=/opt/homebrew/include lib=/opt/homebrew/lib
[ok] FFmpeg: prefix include=/opt/homebrew/include lib=/opt/homebrew/lib
All required dependencies resolved.
```

### `zig build`

Status: PASS

Output:

```text
(no stdout/stderr)
```

### `zig build -Doptimize=ReleaseSafe`

Status: PASS

Output:

```text
(no stdout/stderr)
```

### `zig build -Doptimize=ReleaseFast`

Status: PASS

Output:

```text
(no stdout/stderr)
```

## Optional runtime smoke

- `zig build run -- <sample-file>`: SKIPPED.
- Reason: no sample media file (`*.mp4`, `*.mkv`, `*.mov`) was found in this worktree.
- Reproducible fallback procedure:
  1. Generate a deterministic local sample file:
     ```bash
     ffmpeg -y -f lavfi -i testsrc2=size=1280x720:rate=30 -f lavfi -i sine=frequency=1000:sample_rate=48000 -t 10 -c:v libx264 -pix_fmt yuv420p -c:a aac /tmp/cplayer-smoke.mp4
     ```
  2. Set macOS Vulkan ICD path:
     ```bash
     export VK_ICD_FILENAMES=/opt/homebrew/share/vulkan/icd.d/MoltenVK_icd.json
     ```
  3. Run smoke test:
     ```bash
     zig build run -- /tmp/cplayer-smoke.mp4
     ```
