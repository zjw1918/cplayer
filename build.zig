const std = @import("std");
const builtin = @import("builtin");

const DependencyOptions = struct {
    use_system_deps: bool,
    sdl3_prefix: ?[]const u8,
    vulkan_prefix: ?[]const u8,
    ffmpeg_prefix: ?[]const u8,
};

const LinkProfile = struct {
    include_vulkan: bool,
};

const DependencyKind = enum {
    sdl3,
    vulkan,
    ffmpeg,
};

const DependencyResolution = union(enum) {
    prefix: PrefixPaths,
    pkg_config,
};

const DoctorDependencyResolution = union(enum) {
    prefix: PrefixPaths,
    pkg_config,
    missing: []const u8,
};

const DoctorStep = struct {
    step: std.Build.Step,
    target: std.Build.ResolvedTarget,
    dep_options: DependencyOptions,
    link_profile: LinkProfile,

    fn create(b: *std.Build, target: std.Build.ResolvedTarget, dep_options: DependencyOptions, link_profile: LinkProfile) *DoctorStep {
        const doctor = b.allocator.create(DoctorStep) catch @panic("OOM");
        doctor.* = .{
            .step = std.Build.Step.init(.{
                .id = .custom,
                .name = "doctor",
                .owner = b,
                .makeFn = make,
            }),
            .target = target,
            .dep_options = dep_options,
            .link_profile = link_profile,
        };
        return doctor;
    }

    fn make(step: *std.Build.Step, options: std.Build.Step.MakeOptions) !void {
        _ = options;

        const doctor: *DoctorStep = @fieldParentPtr("step", step);
        const b = step.owner;
        const target_triple = doctor.target.query.zigTriple(b.allocator) catch "requested-target";

        std.debug.print("Dependency doctor target: {s}\n", .{target_triple});

        if (!doctor.dep_options.use_system_deps) {
            std.debug.print("[missing] system dependency mode disabled\n", .{});
            std.debug.print("         hint: enable -Duse-system-deps=true\n", .{});
            try step.result_error_msgs.append(b.allocator, "Dependency doctor failed. Missing dependencies detected.");
            return error.MakeFailed;
        }

        const is_native_target = doctor.target.query.isNative();
        var has_missing = false;

        has_missing = report_doctor_dependency(
            b,
            doctor.target,
            is_native_target,
            .sdl3,
            doctor.dep_options.sdl3_prefix,
        ) or has_missing;
        if (doctor.link_profile.include_vulkan) {
            has_missing = report_doctor_dependency(
                b,
                doctor.target,
                is_native_target,
                .vulkan,
                doctor.dep_options.vulkan_prefix,
            ) or has_missing;
        }
        has_missing = report_doctor_dependency(
            b,
            doctor.target,
            is_native_target,
            .ffmpeg,
            doctor.dep_options.ffmpeg_prefix,
        ) or has_missing;

        if (has_missing) {
            try step.result_error_msgs.append(b.allocator, "Dependency doctor failed. Missing dependencies detected.");
            return error.MakeFailed;
        }

        std.debug.print("All required dependencies resolved.\n", .{});
    }
};

const PrefixPaths = struct {
    include_paths: [2][]const u8 = undefined,
    include_count: usize = 0,
    library_paths: [3][]const u8 = undefined,
    library_count: usize = 0,

    fn add_include_path(self: *PrefixPaths, path: []const u8) void {
        for (self.include_paths[0..self.include_count]) |existing| {
            if (std.mem.eql(u8, existing, path)) {
                return;
            }
        }
        if (self.include_count < self.include_paths.len) {
            self.include_paths[self.include_count] = path;
            self.include_count += 1;
        }
    }

    fn add_library_path(self: *PrefixPaths, path: []const u8) void {
        for (self.library_paths[0..self.library_count]) |existing| {
            if (std.mem.eql(u8, existing, path)) {
                return;
            }
        }
        if (self.library_count < self.library_paths.len) {
            self.library_paths[self.library_count] = path;
            self.library_count += 1;
        }
    }
};

fn link_system_libraries(exe: *std.Build.Step.Compile, target: std.Build.ResolvedTarget, link_profile: LinkProfile) void {
    const os_tag = target.result.os.tag;
    exe.linkSystemLibrary("SDL3");
    if (link_profile.include_vulkan) {
        exe.linkSystemLibrary(if (os_tag == .windows) "vulkan-1" else "vulkan");
    }
    exe.linkSystemLibrary("avformat");
    exe.linkSystemLibrary("avcodec");
    exe.linkSystemLibrary("swscale");
    exe.linkSystemLibrary("swresample");
    exe.linkSystemLibrary("avutil");
}

fn dependency_arg_name(dep: DependencyKind) []const u8 {
    return switch (dep) {
        .sdl3 => "sdl3-prefix",
        .vulkan => "vulkan-prefix",
        .ffmpeg => "ffmpeg-prefix",
    };
}

fn dependency_display_name(dep: DependencyKind) []const u8 {
    return switch (dep) {
        .sdl3 => "SDL3",
        .vulkan => "Vulkan",
        .ffmpeg => "FFmpeg",
    };
}

fn dependency_header_relpath(dep: DependencyKind) []const u8 {
    return switch (dep) {
        .sdl3 => "SDL3/SDL.h",
        .vulkan => "vulkan/vulkan.h",
        .ffmpeg => "libavcodec/avcodec.h",
    };
}

fn dependency_pkg_config_packages(dep: DependencyKind) []const []const u8 {
    return switch (dep) {
        .sdl3 => &.{"sdl3"},
        .vulkan => &.{"vulkan"},
        .ffmpeg => &.{ "libavformat", "libavcodec", "libswscale", "libswresample", "libavutil" },
    };
}

fn path_exists(path: []const u8) bool {
    std.fs.cwd().access(path, .{}) catch return false;
    return true;
}

fn detect_vulkan_sdk_windows(b: *std.Build) ?[]const u8 {
    const vk_env = std.process.getEnvVarOwned(b.allocator, "VULKAN_SDK") catch null;
    if (vk_env) |path| {
        if (path_exists(path)) {
            return path;
        }
    }

    const default_path = "C:\\VulkanSDK\\1.4.341.1";
    if (path_exists(default_path)) {
        return default_path;
    }
    return null;
}

fn detect_ffmpeg_windows() ?[]const u8 {
    const default_path = "D:\\d-sdk\\ffmpeg-n8.0-latest-win64-lgpl-shared-8.0";
    if (path_exists(default_path)) {
        return default_path;
    }
    return null;
}

fn linux_multiarch_dir(target: std.Build.ResolvedTarget, b: *std.Build) []const u8 {
    return b.fmt("{s}-linux-{s}", .{ @tagName(target.result.cpu.arch), @tagName(target.result.abi) });
}

fn resolve_prefix_paths(b: *std.Build, target: std.Build.ResolvedTarget, dep: DependencyKind, prefix: []const u8) ?PrefixPaths {
    var paths: PrefixPaths = .{};
    const os_tag = target.result.os.tag;
    const include_dir = b.fmt("{s}/include", .{prefix});
    const header_rel = dependency_header_relpath(dep);

    if (path_exists(b.fmt("{s}/{s}", .{ include_dir, header_rel }))) {
        paths.add_include_path(include_dir);
    }

    if (os_tag == .linux) {
        const include_multiarch_dir = b.fmt("{s}/{s}", .{ include_dir, linux_multiarch_dir(target, b) });
        if (path_exists(b.fmt("{s}/{s}", .{ include_multiarch_dir, header_rel }))) {
            paths.add_include_path(include_multiarch_dir);
        }

        const lib64_dir = b.fmt("{s}/lib64", .{prefix});
        if (path_exists(lib64_dir)) {
            paths.add_library_path(lib64_dir);
        }

        const lib_multiarch_dir = b.fmt("{s}/lib/{s}", .{ prefix, linux_multiarch_dir(target, b) });
        if (path_exists(lib_multiarch_dir)) {
            paths.add_library_path(lib_multiarch_dir);
        }
    }

    const lib_dir = b.fmt("{s}/lib", .{prefix});
    if (path_exists(lib_dir)) {
        paths.add_library_path(lib_dir);
    }

    if (paths.include_count == 0 or paths.library_count == 0) {
        return null;
    }

    return paths;
}

fn run_pkg_config(b: *std.Build, args: []const []const u8) ?std.process.Child.RunResult {
    return std.process.Child.run(.{
        .allocator = b.allocator,
        .argv = args,
    }) catch null;
}

fn pkg_config_has_dependency(b: *std.Build, dep: DependencyKind) bool {
    const packages = dependency_pkg_config_packages(dep);
    var argv = std.ArrayList([]const u8).initCapacity(b.allocator, 2 + packages.len) catch unreachable;
    defer argv.deinit(b.allocator);

    argv.append(b.allocator, "pkg-config") catch unreachable;
    argv.append(b.allocator, "--exists") catch unreachable;
    for (packages) |pkg| {
        argv.append(b.allocator, pkg) catch unreachable;
    }

    const result = run_pkg_config(b, argv.items) orelse return false;
    defer b.allocator.free(result.stdout);
    defer b.allocator.free(result.stderr);

    return result.term == .Exited and result.term.Exited == 0;
}

fn add_pkg_config_paths(b: *std.Build, exe: *std.Build.Step.Compile, dep: DependencyKind) void {
    const packages = dependency_pkg_config_packages(dep);
    var argv = std.ArrayList([]const u8).initCapacity(b.allocator, 3 + packages.len) catch unreachable;
    defer argv.deinit(b.allocator);

    argv.append(b.allocator, "pkg-config") catch unreachable;
    argv.append(b.allocator, "--cflags-only-I") catch unreachable;
    argv.append(b.allocator, "--libs-only-L") catch unreachable;
    for (packages) |pkg| {
        argv.append(b.allocator, pkg) catch unreachable;
    }

    const result = run_pkg_config(b, argv.items) orelse std.process.fatal(
        "Failed to run pkg-config for {s}. Install pkg-config or use -D{s}=/path/to/prefix.",
        .{ dependency_display_name(dep), dependency_arg_name(dep) },
    );
    defer b.allocator.free(result.stdout);
    defer b.allocator.free(result.stderr);

    if (result.term != .Exited or result.term.Exited != 0) {
        std.process.fatal(
            "pkg-config could not resolve {s}. Install {s} development packages or use -D{s}=/path/to/prefix.",
            .{ dependency_display_name(dep), dependency_display_name(dep), dependency_arg_name(dep) },
        );
    }

    var tokens = std.mem.tokenizeAny(u8, result.stdout, " \n\r\t");
    while (tokens.next()) |token| {
        if (std.mem.startsWith(u8, token, "-I")) {
            exe.addSystemIncludePath(.{ .cwd_relative = token[2..] });
        } else if (std.mem.startsWith(u8, token, "-L")) {
            exe.addLibraryPath(.{ .cwd_relative = token[2..] });
        }
    }
}

fn platform_default_prefixes(os_tag: std.Target.Os.Tag) []const []const u8 {
    return switch (os_tag) {
        .macos => &.{ "/opt/homebrew", "/usr/local", "/opt/local" },
        .linux => &.{ "/usr", "/usr/local" },
        else => &.{},
    };
}

fn windows_auto_detect_prefix(b: *std.Build, dep: DependencyKind) ?[]const u8 {
    return switch (dep) {
        .vulkan => detect_vulkan_sdk_windows(b),
        .ffmpeg => detect_ffmpeg_windows(),
        .sdl3 => null,
    };
}

fn third_party_prefix(dep: DependencyKind) ?[]const u8 {
    const path = switch (dep) {
        .sdl3 => "third_party/sdl",
        .vulkan => "third_party/vulkan",
        .ffmpeg => "third_party/ffmpeg",
    };
    if (path_exists(path)) {
        return path;
    }
    return null;
}

fn runtime_dependency_prefix(b: *std.Build, dep_options: DependencyOptions, dep: DependencyKind) ?[]const u8 {
    return switch (dep) {
        .sdl3 => dep_options.sdl3_prefix orelse third_party_prefix(.sdl3),
        .vulkan => dep_options.vulkan_prefix orelse windows_auto_detect_prefix(b, .vulkan) orelse third_party_prefix(.vulkan),
        .ffmpeg => dep_options.ffmpeg_prefix orelse windows_auto_detect_prefix(b, .ffmpeg) orelse third_party_prefix(.ffmpeg),
    };
}

fn install_windows_runtime_dlls(b: *std.Build, target: std.Build.ResolvedTarget, dep_options: DependencyOptions) void {
    if (target.result.os.tag != .windows) {
        return;
    }

    if (runtime_dependency_prefix(b, dep_options, .sdl3)) |sdl_prefix| {
        const sdl_dll = b.fmt("{s}/bin/SDL3.dll", .{sdl_prefix});
        if (path_exists(sdl_dll)) {
            b.getInstallStep().dependOn(&b.addInstallBinFile(.{ .cwd_relative = sdl_dll }, "SDL3.dll").step);
        }
    }

    if (runtime_dependency_prefix(b, dep_options, .ffmpeg)) |ffmpeg_prefix| {
        const ffmpeg_dlls = [_][]const u8{
            "avformat-62.dll",
            "avcodec-62.dll",
            "swscale-9.dll",
            "swresample-6.dll",
            "avutil-60.dll",
        };

        for (ffmpeg_dlls) |dll| {
            const dll_path = b.fmt("{s}/bin/{s}", .{ ffmpeg_prefix, dll });
            if (path_exists(dll_path)) {
                b.getInstallStep().dependOn(&b.addInstallBinFile(.{ .cwd_relative = dll_path }, dll).step);
            }
        }
    }
}

fn resolve_dependency(
    b: *std.Build,
    target: std.Build.ResolvedTarget,
    is_native_target: bool,
    dep: DependencyKind,
    explicit_prefix: ?[]const u8,
) DependencyResolution {
    const os_tag = target.result.os.tag;

    if (explicit_prefix) |prefix| {
        if (resolve_prefix_paths(b, target, dep, prefix)) |paths| {
            return .{ .prefix = paths };
        }

        const include_dir = b.fmt("{s}/include", .{prefix});
        const header_rel = dependency_header_relpath(dep);
        if (os_tag == .linux) {
            std.process.fatal(
                "Invalid -D{s}={s}. Expected {s} under {s} or {s}/{s}, and at least one library directory: {s}/lib, {s}/lib64, or {s}/lib/{s}. Install system development packages or use a valid -D{s} prefix.",
                .{
                    dependency_arg_name(dep),
                    prefix,
                    header_rel,
                    include_dir,
                    include_dir,
                    linux_multiarch_dir(target, b),
                    prefix,
                    prefix,
                    prefix,
                    linux_multiarch_dir(target, b),
                    dependency_arg_name(dep),
                },
            );
        }

        std.process.fatal(
            "Invalid -D{s}={s}. Expected {s} under {s} and a library directory at {s}/lib. Install system development packages or use a valid -D{s} prefix.",
            .{ dependency_arg_name(dep), prefix, header_rel, include_dir, prefix, dependency_arg_name(dep) },
        );
    }

    if (third_party_prefix(dep)) |tp| {
        if (resolve_prefix_paths(b, target, dep, tp)) |paths| {
            return .{ .prefix = paths };
        }
    }

    if (os_tag == .windows) {
        if (windows_auto_detect_prefix(b, dep)) |auto_path| {
            if (resolve_prefix_paths(b, target, dep, auto_path)) |paths| {
                return .{ .prefix = paths };
            }
        }
    }

    if (!is_native_target) {
        const target_triple = target.query.zigTriple(b.allocator) catch "requested-target";
        std.process.fatal(
            "Cross-target dependency auto-discovery is disabled for {s}. Set -D{s} to a target sysroot prefix.",
            .{ target_triple, dependency_arg_name(dep) },
        );
    }

    for (platform_default_prefixes(os_tag)) |prefix| {
        if (resolve_prefix_paths(b, target, dep, prefix)) |paths| {
            return .{ .prefix = paths };
        }
    }

    if (os_tag == .linux and pkg_config_has_dependency(b, dep)) {
        return .pkg_config;
    }

    std.process.fatal(
        "Failed to locate {s}. Tried: -D{s}, third_party, Windows auto-detect, platform defaults, then pkg-config on Linux. Use -D{s}=/path/to/prefix or install system development packages.",
        .{ dependency_display_name(dep), dependency_arg_name(dep), dependency_arg_name(dep) },
    );
}

fn resolve_dependency_for_doctor(
    b: *std.Build,
    target: std.Build.ResolvedTarget,
    is_native_target: bool,
    dep: DependencyKind,
    explicit_prefix: ?[]const u8,
) DoctorDependencyResolution {
    const os_tag = target.result.os.tag;

    if (explicit_prefix) |prefix| {
        if (resolve_prefix_paths(b, target, dep, prefix)) |paths| {
            return .{ .prefix = paths };
        }

        return .{ .missing = b.fmt(
            "Invalid -D{s}={s}. Verify include and library directories under this prefix, or install system development packages.",
            .{ dependency_arg_name(dep), prefix },
        ) };
    }

    if (third_party_prefix(dep)) |tp| {
        if (resolve_prefix_paths(b, target, dep, tp)) |paths| {
            return .{ .prefix = paths };
        }
    }

    if (os_tag == .windows) {
        if (windows_auto_detect_prefix(b, dep)) |auto_path| {
            if (resolve_prefix_paths(b, target, dep, auto_path)) |paths| {
                return .{ .prefix = paths };
            }
        }
    }

    if (!is_native_target) {
        const target_triple = target.query.zigTriple(b.allocator) catch "requested-target";
        return .{ .missing = b.fmt(
            "Cross-target auto-discovery is disabled for {s}. Set -D{s} to a target sysroot prefix.",
            .{ target_triple, dependency_arg_name(dep) },
        ) };
    }

    for (platform_default_prefixes(os_tag)) |prefix| {
        if (resolve_prefix_paths(b, target, dep, prefix)) |paths| {
            return .{ .prefix = paths };
        }
    }

    if (os_tag == .linux and pkg_config_has_dependency(b, dep)) {
        return .pkg_config;
    }

    return .{ .missing = b.fmt(
        "Not found in platform default prefixes. Install {s} development packages or pass -D{s}=/path/to/prefix.",
        .{ dependency_display_name(dep), dependency_arg_name(dep) },
    ) };
}

fn report_doctor_dependency(
    b: *std.Build,
    target: std.Build.ResolvedTarget,
    is_native_target: bool,
    dep: DependencyKind,
    explicit_prefix: ?[]const u8,
) bool {
    const resolution = resolve_dependency_for_doctor(b, target, is_native_target, dep, explicit_prefix);
    switch (resolution) {
        .prefix => |paths| {
            const include_path = paths.include_paths[0];
            const library_path = paths.library_paths[0];
            std.debug.print("[ok] {s}: prefix include={s} lib={s}\n", .{ dependency_display_name(dep), include_path, library_path });
            return false;
        },
        .pkg_config => {
            std.debug.print("[ok] {s}: pkg-config ({s})\n", .{ dependency_display_name(dep), dependency_pkg_config_packages(dep)[0] });
            return false;
        },
        .missing => |message| {
            std.debug.print("[missing] {s}\n", .{dependency_display_name(dep)});
            std.debug.print("         hint: {s}\n", .{message});
            return true;
        },
    }
}

fn apply_dependency_resolution(b: *std.Build, exe: *std.Build.Step.Compile, dep: DependencyResolution) void {
    switch (dep) {
        .prefix => |paths| {
            _ = b;
            for (paths.include_paths[0..paths.include_count]) |include_path| {
                exe.addSystemIncludePath(.{ .cwd_relative = include_path });
            }
            for (paths.library_paths[0..paths.library_count]) |library_path| {
                exe.addLibraryPath(.{ .cwd_relative = library_path });
            }
        },
        .pkg_config => {},
    }
}

fn apply_dependency_pkg_config(b: *std.Build, exe: *std.Build.Step.Compile, dep_kind: DependencyKind, dep: DependencyResolution) void {
    switch (dep) {
        .prefix => {},
        .pkg_config => add_pkg_config_paths(b, exe, dep_kind),
    }
}

fn setup_platform_dependencies(b: *std.Build, exe: *std.Build.Step.Compile, target: std.Build.ResolvedTarget, dep_options: DependencyOptions, link_profile: LinkProfile) void {
    if (!dep_options.use_system_deps) {
        std.process.fatal("-Duse-system-deps=false is not supported yet. Use -Duse-system-deps=true.", .{});
    }

    const is_native_target = target.query.isNative();
    const sdl3_resolution = resolve_dependency(b, target, is_native_target, .sdl3, dep_options.sdl3_prefix);
    const ffmpeg_resolution = resolve_dependency(b, target, is_native_target, .ffmpeg, dep_options.ffmpeg_prefix);
    const vulkan_resolution: ?DependencyResolution = if (link_profile.include_vulkan)
        resolve_dependency(b, target, is_native_target, .vulkan, dep_options.vulkan_prefix)
    else
        null;

    apply_dependency_resolution(b, exe, sdl3_resolution);
    apply_dependency_resolution(b, exe, ffmpeg_resolution);
    if (vulkan_resolution) |resolved| {
        apply_dependency_resolution(b, exe, resolved);
    }

    apply_dependency_pkg_config(b, exe, .sdl3, sdl3_resolution);
    apply_dependency_pkg_config(b, exe, .ffmpeg, ffmpeg_resolution);
    if (vulkan_resolution) |resolved| {
        apply_dependency_pkg_config(b, exe, .vulkan, resolved);
    }

    link_system_libraries(exe, target, link_profile);
}

fn add_platform_c_macros(exe: *std.Build.Step.Compile, target: std.Build.ResolvedTarget) void {
    const os_tag = target.result.os.tag;
    exe.root_module.addCMacro("CPLAYER_PLATFORM_MACOS", if (os_tag == .macos) "1" else "0");
    exe.root_module.addCMacro("CPLAYER_PLATFORM_WINDOWS", if (os_tag == .windows) "1" else "0");
    exe.root_module.addCMacro("CPLAYER_PLATFORM_LINUX", if (os_tag == .linux) "1" else "0");
}

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});
    const dep_options = DependencyOptions{
        .use_system_deps = b.option(bool, "use-system-deps", "Use system-installed SDL3, Vulkan, and FFmpeg") orelse true,
        .sdl3_prefix = b.option([]const u8, "sdl3-prefix", "Prefix path for SDL3 dependency"),
        .vulkan_prefix = b.option([]const u8, "vulkan-prefix", "Prefix path for Vulkan dependency"),
        .ffmpeg_prefix = b.option([]const u8, "ffmpeg-prefix", "Prefix path for FFmpeg dependency"),
    };

    const doctor_internal_step = DoctorStep.create(b, target, dep_options, .{ .include_vulkan = true });
    const doctor_step = b.step("doctor", "Report SDL3/Vulkan/FFmpeg dependency status");
    doctor_step.dependOn(&doctor_internal_step.step);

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
    if (target.result.os.tag == .windows) {
        exe.subsystem = .Windows;
    }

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
    add_platform_c_macros(exe, target);

    exe.addIncludePath(b.path("src"));
    exe.addIncludePath(b.path("third_party/imgui"));
    exe.addIncludePath(b.path("third_party/imgui/backends"));

    const shader_embed_obj = b.addObject(.{
        .name = "shader_embed",
        .root_module = b.createModule(.{
            .root_source_file = b.path("src/shader_embed.zig"),
            .target = target,
            .optimize = optimize,
        }),
    });
    shader_embed_obj.step.dependOn(&vert_spv.step);
    shader_embed_obj.step.dependOn(&frag_spv.step);
    exe.addObject(shader_embed_obj);

    exe.linkLibCpp();
    setup_platform_dependencies(b, exe, target, dep_options, .{ .include_vulkan = true });

    exe.step.dependOn(&vert_spv.step);
    exe.step.dependOn(&frag_spv.step);

    b.installArtifact(exe);
    install_windows_runtime_dlls(b, target, dep_options);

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
    add_platform_c_macros(stress_exe, target);
    stress_exe.addIncludePath(b.path("src"));
    setup_platform_dependencies(b, stress_exe, target, dep_options, .{ .include_vulkan = false });

    const run_step = b.step("run", "Run the app");
    const run_cmd = b.addRunArtifact(exe);
    run_step.dependOn(&run_cmd.step);
    run_cmd.step.dependOn(b.getInstallStep());

    const stress_step = b.step("stress-playback", "Run playback core stress test");
    const stress_cmd = b.addRunArtifact(stress_exe);
    stress_step.dependOn(&stress_cmd.step);

    const package_windows_step = b.step("package-windows", "Create Windows distributable package");
    if (target.result.os.tag == .windows) {
        const bin_dir = b.pathFromRoot("zig-out/bin");
        const dist_dir = b.pathFromRoot("zig-out/dist");
        const dist_windows_dir = b.pathFromRoot("zig-out/dist/windows");
        const dist_zip = b.pathFromRoot("zig-out/dist/cplayer-windows.zip");
        const sdl_license = b.pathFromRoot("third_party/sdl/LICENSE.txt");
        const ffmpeg_license = "D:/d-sdk/ffmpeg-n8.0-latest-win64-lgpl-shared-8.0/LICENSE.txt";
        const windows_readme = b.pathFromRoot("docs/platforms/windows-dev.md");
        const package_script = b.pathFromRoot("scripts/package_windows.ps1");

        const package_zip = b.addSystemCommand(&.{
            "powershell",
            "-NoProfile",
            "-ExecutionPolicy",
            "Bypass",
            "-File",
            package_script,
            "-BinDir",
            bin_dir,
            "-DistDir",
            dist_dir,
            "-DistWindowsDir",
            dist_windows_dir,
            "-DistZip",
            dist_zip,
            "-SdlLicense",
            sdl_license,
            "-FfmpegLicense",
            ffmpeg_license,
            "-WindowsReadme",
            windows_readme,
        });
        package_zip.step.dependOn(b.getInstallStep());
        package_windows_step.dependOn(&package_zip.step);
    }

    if (b.args) |args| {
        run_cmd.addArgs(args);
        stress_cmd.addArgs(args);
    }
}
