const std = @import("std");

extern fn app_init(app: *anyopaque, title: [*]const u8, width: c_int, height: c_int) c_int;
extern fn app_destroy(app: *anyopaque) void;
extern fn app_poll_events(app: *anyopaque) c_int;
extern fn app_present(app: *anyopaque) void;
extern fn player_init() void;
extern fn player_open(filepath: [*]const u8) c_int;
extern fn player_play() void;
extern fn player_pause() void;
extern fn player_stop() void;
extern fn ui_init() c_int;
extern fn ui_new_frame() void;
extern fn ui_render() void;

const App = extern struct {
    window: *anyopaque,
    instance: *anyopaque,
    surface: *anyopaque,
    gpu: *anyopaque,
    device: *anyopaque,
    graphics_queue: *anyopaque,
    graphics_queue_family: u32,
    swapchain: *anyopaque,
    swapchain_format: u32,
    swapchain_extent: extern struct { width: u32, height: u32 },
    swapchain_images: [*]*anyopaque,
    swapchain_image_count: u32,
    swapchain_image_views: [*]*anyopaque,
    render_pass: *anyopaque,
    framebuffers: [*]*anyopaque,
    command_pool: *anyopaque,
    command_buffers: [*]*anyopaque,
    image_available_semaphores: [*]*anyopaque,
    render_finished_semaphores: [*]*anyopaque,
    in_flight_fences: [*]*anyopaque,
    current_frame: u32,
    width: c_int,
    height: c_int,
    running: c_int,
};

pub fn main() void {
    std.debug.print("CPlayer - Vulkan Video Player\n", .{});

    var app: App = undefined;
    if (app_init(&app, "CPlayer - Vulkan Video Player", 1280, 720) != 0) {
        std.debug.print("Failed to init app\n", .{});
        return;
    }

    player_init();

    const args = std.os.argv;
    if (args.len > 1) {
        const filepath = args[1];
        std.debug.print("Opening: {s}\n", .{filepath});
        _ = player_open(filepath);
    }

    _ = ui_init();

    while (app.running != 0) {
        _ = app_poll_events(&app);
        ui_new_frame();
        ui_render();
        app_present(&app);
    }

    app_destroy(&app);
    std.debug.print("CPlayer exited\n", .{});
}
