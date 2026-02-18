const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const exe = b.addExecutable(.{
        .name = "cplayer",
        .root_module = b.createModule(.{
            .root_source_file = b.path("src/main.zig"),
            .target = target,
            .optimize = optimize,
        }),
    });

    exe.addCSourceFiles(.{
        .files = &.{
            "src/app/app.c",
            "src/player/player.c",
            "src/video/video_decoder.c",
            "src/renderer/renderer.c",
            "src/audio/audio_decoder.c",
            "src/ui/ui.c",
        },
    });
    exe.addIncludePath(b.path("src"));
    exe.addSystemIncludePath(.{ .cwd_relative = "/opt/homebrew/include" });
    exe.linkSystemLibrary("SDL3");
    exe.linkSystemLibrary("vulkan");

    b.installArtifact(exe);

    const run_step = b.step("run", "Run the app");
    const run_cmd = b.addRunArtifact(exe);
    run_step.dependOn(&run_cmd.step);
    run_cmd.step.dependOn(b.getInstallStep());

    if (b.args) |args| {
        run_cmd.addArgs(args);
    }
}
