const std = @import("std");

extern fn app_init(app: *anyopaque, title: [*]const u8, width: c_int, height: c_int) c_int;
extern fn app_destroy(app: *anyopaque) void;
extern fn app_poll_events(app: *anyopaque) c_int;
extern fn app_present(app: *anyopaque) void;

extern fn player_init() void;
extern fn player_destroy() void;
extern fn player_open(filepath: [*]const u8) c_int;
extern fn player_play() void;
extern fn player_pause() void;
extern fn player_stop() void;

extern fn ui_init() c_int;
extern fn ui_new_frame() void;
extern fn ui_render() void;

pub fn main() void {
    std.debug.print("CPlayer - Vulkan Video Player\n", .{});

    var app: [256]u8 = undefined;
    if (app_init(&app, "CPlayer - Vulkan Video Player", 1280, 720) != 0) {
        std.debug.print("Failed to init app\n", .{});
        return;
    }

    //    //player_init();

    //const args = std.os.argv;
    //if (args.len > 1) {
    //    const filepath = args[1];
    //    std.debug.print("Opening: {s}\n", .{filepath});
    //    _ = player_open(filepath);
    //}

    _ = ui_init();

    while (true) {
        const running = app_poll_events(&app);
        if (running == 0) break;
        ui_new_frame();
        ui_render();
        app_present(&app);
    }

    app_destroy(&app);
    std.debug.print("CPlayer closed\n", .{});
}
