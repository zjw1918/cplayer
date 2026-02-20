# Linux dev setup

## Install (Ubuntu/Debian)

```bash
sudo apt update
sudo apt install -y zig pkg-config shaderc libsdl3-dev libvulkan-dev ffmpeg libavformat-dev libavcodec-dev libswscale-dev libswresample-dev libavutil-dev
```

## Verify

```bash
zig build doctor
zig build
zig build run -- <file>
```

If your distro does not provide one of these packages, install the equivalent `-dev` package names and rerun `zig build doctor`.
