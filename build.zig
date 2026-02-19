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
            "src/player/playback_core.c",
            "src/video/video_decoder.c",
            "src/video/video_pipeline.c",
            "src/renderer/renderer.c",
            "src/audio/audio_decoder.c",
            "src/audio/audio_output.c",
            "src/ui/ui.cpp",
            "third_party/imgui/imgui.cpp",
            "third_party/imgui/imgui_draw.cpp",
            "third_party/imgui/imgui_tables.cpp",
            "third_party/imgui/imgui_widgets.cpp",
            "third_party/imgui/backends/imgui_impl_sdl3.cpp",
            "third_party/imgui/backends/imgui_impl_vulkan.cpp",
        },
    });

    exe.addIncludePath(b.path("src"));
    exe.addIncludePath(b.path("third_party/imgui"));
    exe.addIncludePath(b.path("third_party/imgui/backends"));
    exe.addSystemIncludePath(.{ .cwd_relative = "/opt/homebrew/include" });
    exe.linkLibCpp();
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

    const stress_exe = b.addExecutable(.{
        .name = "playback_core_stress",
        .root_module = b.createModule(.{
            .target = target,
            .optimize = optimize,
        }),
    });

    stress_exe.addCSourceFiles(.{
        .files = &.{
            "src/player/playback_core_stress.c",
            "src/player/playback_core.c",
            "src/player/player.c",
            "src/player/demuxer.c",
            "src/video/video_decoder.c",
            "src/video/video_pipeline.c",
            "src/audio/audio_decoder.c",
            "src/audio/audio_output.c",
        },
    });
    stress_exe.addIncludePath(b.path("src"));
    stress_exe.addSystemIncludePath(.{ .cwd_relative = "/opt/homebrew/include" });
    stress_exe.linkSystemLibrary("SDL3");
    stress_exe.linkSystemLibrary("avformat");
    stress_exe.linkSystemLibrary("avcodec");
    stress_exe.linkSystemLibrary("swscale");
    stress_exe.linkSystemLibrary("swresample");
    stress_exe.linkSystemLibrary("avutil");

    const run_step = b.step("run", "Run the app");
    const run_cmd = b.addRunArtifact(exe);
    run_step.dependOn(&run_cmd.step);
    run_cmd.step.dependOn(b.getInstallStep());

    const stress_step = b.step("stress-playback", "Run playback core stress test");
    const stress_cmd = b.addRunArtifact(stress_exe);
    stress_step.dependOn(&stress_cmd.step);

    if (b.args) |args| {
        run_cmd.addArgs(args);
        stress_cmd.addArgs(args);
    }
}
