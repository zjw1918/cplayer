# macOS dev setup

## Install

```bash
brew update
brew install zig sdl3 molten-vk ffmpeg pkg-config shaderc
```

## Verify

```bash
zig build doctor
zig build
export VK_ICD_FILENAMES=/opt/homebrew/share/vulkan/icd.d/MoltenVK_icd.json
zig build run -- <file>
```

If `zig build doctor` reports missing dependencies, install them with Homebrew and rerun it.
