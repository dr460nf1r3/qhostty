//! Gives the program status reports (OSC 7501) of each embedded surface to
//! the host.
//!
//! The host registers a callback with ghostty_set_program_status_cb. The
//! reports do not use the apprt actions, so that the fork changes only one
//! place in the upstream files.
const std = @import("std");

const apprt = @import("../apprt.zig");
const osc = @import("../terminal/osc.zig");

const Command = osc.Command.ProgramStatus;
const protocol = osc.program_status;

const log = std.log.scoped(.embedded_program_status);

/// ghostty_program_state_e
const State = enum(c_int) { idle, working, done, blocked, @"error", clear };

/// ghostty_program_kind_e
const Kind = enum(c_int) { none, permission, question, auth };

/// ghostty_program_status_s
const Report = extern struct {
    state: State,
    kind: Kind,
    /// From 0 to 100, or -1 if the program did not send it.
    progress: c_int,
    id: [*]const u8,
    id_len: usize,
    title: [*]const u8,
    title_len: usize,
    message: [*]const u8,
    message_len: usize,
};

/// ghostty_program_status_cb. Runs on the IO thread of the surface while the
/// terminal is locked, so it must not use the surface. The report is only
/// valid during the call.
pub const Callback = *const fn (
    userdata: ?*anyopaque,
    report: *const Report,
) callconv(.c) void;

/// The hosts set this before they create surfaces.
var callback: ?Callback = null;

pub fn setCallback(value: ?Callback) void {
    callback = value;
}

/// Handle a sequence of the program in the surface. Returns the reply for the
/// program, if there is one.
pub fn handle(surface: *apprt.Surface, command: Command) ?[]const u8 {
    const func = callback orelse return null;
    switch (command) {
        .query => |terminator| switch (terminator) {
            inline else => |t| return "\x1b]7501;" ++
                protocol.query_reply ++ comptime t.string(),
        },
        .report => |report| {
            send(func, surface.userdata, report) catch |err| {
                log.warn("cannot read a program status err={}", .{err});
            };
            return null;
        },
    }
}

fn send(func: Callback, userdata: ?*anyopaque, report: Command.Report) !void {
    var title_buf: [protocol.max_title_bytes]u8 = undefined;
    var title: std.Io.Writer = .fixed(&title_buf);
    try report.writeText(.title, &title);
    var message_buf: [protocol.max_msg_bytes]u8 = undefined;
    var message: std.Io.Writer = .fixed(&message_buf);
    try report.writeText(.msg, &message);
    const id = report.readOption(.id) orelse "";

    func(userdata, &.{
        .state = switch (report.state) {
            inline else => |state| @field(State, @tagName(state)),
        },
        .kind = if (report.readOption(.kind)) |kind| switch (kind) {
            inline else => |value| @field(Kind, @tagName(value)),
        } else .none,
        .progress = if (report.readOption(.progress)) |percent| percent else -1,
        .id = id.ptr,
        .id_len = id.len,
        .title = title.buffered().ptr,
        .title_len = title.buffered().len,
        .message = message.buffered().ptr,
        .message_len = message.buffered().len,
    });
}
