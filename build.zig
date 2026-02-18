const std = @import("std");
const builtin = @import("builtin");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const compile_shader_step = b.step("compile-shaders", "Compile Vulkan shaders to SPIR-V");

    const vert_spv = b.addSystemCommand(&.{ "glslc", "-o", "src/shaders/video.vert.spv", "src/shaders/video.vert" });
    compile_shader_step.dependOn(&vert_spv.step);

    const frag_spv = b.addSystemCommand(&.{ "glslc", "-o", "src/shaders/video.frag.spv", "src/shaders/video.frag" });
    compile_shader_step.dependOn(&frag_spv.step);

    const exe = b.addExecutable(.{
        .name = "cplayer",
        .root_module = b.createModule(.{
            .target = target,
            .optimize = optimize,
        }),
    });

    exe.addCSourceFiles(.{
        .files = &.{
            "src/main.c",
            "src/app/app.c",
            "src/player/player.c",
            "src/player/demuxer.c",
            "src/video/video_decoder.c",
            "src/video/video_pipeline.c",
            "src/renderer/renderer.c",
            "src/audio/audio_decoder.c",
            "src/audio/audio_output.c",
            "src/ui/ui.c",
        },
    });

    exe.addIncludePath(b.path("src"));
    exe.addSystemIncludePath(.{ .cwd_relative = "/opt/homebrew/include" });
    exe.linkSystemLibrary("SDL3");
    exe.linkSystemLibrary("vulkan");
    exe.linkSystemLibrary("avformat");
    exe.linkSystemLibrary("avcodec");
    exe.linkSystemLibrary("swscale");
    exe.linkSystemLibrary("swresample");
    exe.linkSystemLibrary("avutil");

    exe.step.dependOn(&vert_spv.step);
    exe.step.dependOn(&frag_spv.step);

    b.installArtifact(exe);

    const run_step = b.step("run", "Run the app");
    const run_cmd = b.addRunArtifact(exe);
    run_step.dependOn(&run_cmd.step);
    run_cmd.step.dependOn(b.getInstallStep());

    if (b.args) |args| {
        run_cmd.addArgs(args);
    }
}
