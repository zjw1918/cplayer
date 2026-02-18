const std = @import("std");

extern fn app_init(app: [*]const u8, title: [*]const u8, width: c_int, height: c_int) c_int;
extern fn app_destroy() void;
extern fn app_poll_events() c_int;
extern fn app_present() void;
extern fn player_init() void;
extern fn player_open(filepath: [*]const u8) c_int;
extern fn player_play() void;
extern fn player_pause() void;
extern fn player_stop() void;
extern fn ui_init() c_int;
extern fn ui_new_frame() void;
extern fn ui_render() void;

pub fn main() void {
    std.debug.print("CPlayer - Vulkan Video Player\n", .{});

    player_init();

    const args = std.os.argv;
    if (args.len > 1) {
        const filepath = args[1];
        std.debug.print("Opening: {s}\n", .{filepath});
        _ = player_open(filepath);
    }

    _ = ui_init();

    while (true) {
        _ = app_poll_events();
        ui_new_frame();
        ui_render();
        app_present();
    }

    app_destroy();
}
