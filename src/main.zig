const std = @import("std");

extern fn hello() void;
extern fn hello_cpp() void;

pub fn main() void {
    hello();
    hello_cpp();
}
