# AGENTS.md - CPlayer Development Guide

## Project Overview

This is a video player project using Zig as the build system with C/C++ core implementation.
- **Build System**: Zig
- **Languages**: Zig (entry point), C (core), C++ (utilities)
- **Dependencies**: SDL3, Vulkan, FFmpeg

## Build Commands

### Standard Build
```bash
zig build          # Build the project
zig build run      # Build and run
```

### Running
```bash
# Requires Vulkan ICD for macOS
export VK_ICD_FILENAMES=/opt/homebrew/share/vulkan/icd.d/MoltenVK_icd.json

./zig-out/bin/cplayer [video_file]
```

### Development
```bash
zig build                # Debug build
zig build -Doptimize=ReleaseSafe # Release-safe build
zig build -Doptimize=ReleaseFast # Production-oriented release build
```

## Code Style Guidelines

### General Rules

1. **No comments** - Do not add comments unless explicitly requested
2. **Be concise** - Short, direct code over verbose explanations
3. **Follow existing patterns** - Match the code style in nearby files
4. **Use existing libraries** - Don't introduce new dependencies without discussion

### Zig Style

**Imports**
- Use `@import("std")` for standard library
- Prefer `@cImport`/`@cInclude` for C interop

**Types**
- Use `c_int`, `c_uint` for C interop
- Use `u8`, `u32`, `i64` etc. for native Zig types
- Use `*anyopaque` for opaque pointers to C structs
- Use `extern struct` for C-compatible structs

**Functions**
- Use `extern fn` for C-callable functions
- Return error codes (like `c_int`) for functions that can fail
- Use `void` return type for functions that can't fail

**Naming**
- `snake_case` for functions and variables
- `PascalCase` for types
- `SCREAMING_SNAKE_CASE` for constants

**Error Handling**
- Check return values from C functions
- Use `_ =` to explicitly discard return values when intentional

**Formatting**
- 4 spaces for indentation
- No trailing commas
- One space after commas

### C/C++ Style

**Headers**
- Use include guards (`#ifndef NAME_H` / `#define NAME_H`)
- Order: project headers, SDL3, Vulkan, system includes
- Use forward declarations when possible

**Types**
- Prefer standard types: `int`, `uint32_t`, `int64_t`
- Use `size_t` for sizes
- Use `bool` / `true`/`false` for boolean values

**Naming**
- `snake_case` for functions and variables
- `PascalCase` for types/defines
- `SCREAMING_SNAKE_CASE` for macros/constants

**Error Handling**
- Return `0` for success, negative for failure
- Print errors to `stderr`
- Check all Vulkan/SDL return values

**Memory**
- Use `malloc`/`free` with proper error checking
- Zero-initialize structs with `memset` or designated initializers

## Project Structure

```
src/
├── main.zig           # Entry point
├── app/               # SDL3 + Vulkan window management
│   ├── app.h
│   └── app.c
├── player/            # Player state machine
│   ├── player.h
│   └── player.c
├── video/             # FFmpeg video decoding
│   ├── video_decoder.h
│   └── video_decoder.c
├── audio/             # FFmpeg audio decoding
│   ├── audio_decoder.h
│   └── audio_decoder.c
├── renderer/          # Vulkan rendering
│   ├── renderer.h
│   └── renderer.c
└── ui/                # ImGui overlay
    ├── ui.h
    └── ui.c
```

## Adding New Files

### Adding C Files
Add to `build.zig` in the `exe.addCSourceFiles` section:
```zig
exe.addCSourceFiles(.{
    .files = &.{
        "src/app/app.c",
        "src/player/player.c",
        // Add new file here
    },
});
```

### Adding System Libraries
```zig
exe.linkSystemLibrary("SDL3");
exe.linkSystemLibrary("vulkan");
```

## Common Issues

### Vulkan on macOS
- Requires MoltenVK: `VK_ICD_FILENAMES=/opt/homebrew/share/vulkan/icd.d/MoltenVK_icd.json`
- Must use API version 1.3+ and portability enumeration

### SDL3 API Changes
- SDL3 has different function signatures than SDL2
- Check `/opt/homebrew/include/SDL3/` for current API

## Testing

Currently there are no automated tests. The application is tested manually by running:
```bash
./zig-out/bin/cplayer [video_file]
```

## Current Progress Snapshot

- Resize/render stability improved in `app_present` with timeout-based fence/image waits and stronger Vulkan return checks.
- Swapchain resize detection expanded to include:
  - `SDL_EVENT_WINDOW_RESIZED`
  - `SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED`
  - `SDL_EVENT_WINDOW_METAL_VIEW_RESIZED`
- Added resize-active state tracking in `App` (`resize_active`, `resize_last_event_ns`) and `app_is_resize_active`.
- Video sync recovery improved by dropping stale queued video frames when they are too far behind master clock.
- Audio pause during live resize drag is now enforced via playback-core signals (not only UI event timing).
- Added main-loop heartbeat watchdog in playback core to detect UI-thread stalls and pause audio when stalled.
- Manual verification done with:
  - `zig build`
  - `zig build -Doptimize=ReleaseSafe`
  - `zig build -Doptimize=ReleaseFast`
  - runtime smoke tests with a real MP4 file.
- Memory spot checks (`/usr/bin/time -l`) show peak RSS around ~220-226 MiB for 1080x1440 playback, within expected range for current FFmpeg + Vulkan + buffered RGBA pipeline design.

## Release Draft TODO (Production)

- [ ] Create a macOS app bundle layout (`.app`) in a build/install step.
- [ ] Copy runtime dynamic libraries into bundle `Contents/Frameworks`:
  - SDL3
  - Vulkan loader
  - FFmpeg libs (`avformat`, `avcodec`, `swscale`, `swresample`, `avutil`)
- [ ] Rewrite dylib paths/install names to bundled paths (`@rpath` / `@executable_path`) and verify with `otool -L`.
- [ ] Add build target for distributable artifact (e.g. `zig build package-macos`).
- [ ] Add release smoke-test script:
  - launch with sample media
  - verify startup, decode, audio output, and clean exit.
- [ ] Add release soak-test script (5-10 min) to confirm memory plateau and no unbounded growth.
- [ ] Define and document production profile defaults (`ReleaseFast`, validation layers off unless explicitly enabled).
- [ ] Bundle/sign runtime binaries and app bundle (codesign).
- [ ] Add notarization/stapling workflow for public distribution.
- [ ] Define release checklist and versioning/tagging flow.
