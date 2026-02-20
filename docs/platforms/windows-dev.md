# Windows dev setup

## Install (MSYS2 UCRT64)

Use the **MSYS2 UCRT64** shell for all commands below.

```bash
pacman -Syu
pacman -S --needed mingw-w64-ucrt-x86_64-zig mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-SDL3 mingw-w64-ucrt-x86_64-vulkan-loader mingw-w64-ucrt-x86_64-ffmpeg mingw-w64-ucrt-x86_64-shaderc
```

## Verify

```bash
zig build doctor -Dsdl3-prefix=/ucrt64 -Dvulkan-prefix=/ucrt64 -Dffmpeg-prefix=/ucrt64
zig build -Dsdl3-prefix=/ucrt64 -Dvulkan-prefix=/ucrt64 -Dffmpeg-prefix=/ucrt64
zig build run -- <file> -Dsdl3-prefix=/ucrt64 -Dvulkan-prefix=/ucrt64 -Dffmpeg-prefix=/ucrt64
```
