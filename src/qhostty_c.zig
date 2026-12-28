//! C API additions of the Qhostty fork. They are in this file, not in the
//! upstream files, so that the fork can rebase on upstream without
//! conflicts. main_c.zig references this file. The declarations are in
//! include/ghostty_ext.h.
const std = @import("std");
const builtin = @import("builtin");
const build_config = @import("build_config.zig");
const apprt = @import("apprt.zig");
const global = @import("global.zig");
const cli = @import("cli.zig");
const input = @import("input.zig");
const renderer = @import("renderer.zig");
const terminal = @import("terminal/main.zig");
const Config = @import("config.zig").Config;
const String = @import("main_c.zig").String;
const cgroup = @import("apprt/embedded_cgroup.zig");
const program_status = @import("apprt/embedded_program_status.zig");

const log = std.log.scoped(.qhostty);

comptime {
    if (apprt.runtime == apprt.embedded) {
        _ = Embedded;
        if (build_config.renderer == .opengl) _ = OpenGL;
    }
}

/// Reload the process environment. Call this after the host changes the
/// environment, for example with setenv or unsetenv.
///
/// Ghostty keeps a slice of the environment array. libc changes that array
/// in place: unsetenv moves the entries, and setenv can free it. So Ghostty
/// gets a private copy instead of the libc array.
export fn ghostty_sync_environ() void {
    if (comptime builtin.target.os.tag == .windows) return;
    const copy = EnvironCopy.create() catch |err| {
        log.warn("cannot copy the environment err={}", .{err});
        return;
    };

    const libc = std.c.environ;
    std.c.environ = copy.entries;
    global.syncEnviron();
    std.c.environ = libc;

    // Other threads can still read the previous copy for a short time, so
    // free only the copy before it.
    if (EnvironCopy.previous) |old| old.destroy();
    EnvironCopy.previous = EnvironCopy.current;
    EnvironCopy.current = copy;
}

const EnvironCopy = struct {
    arena: *std.heap.ArenaAllocator,
    entries: [*:null]?[*:0]u8,

    var current: ?EnvironCopy = null;
    var previous: ?EnvironCopy = null;

    fn create() !EnvironCopy {
        const gpa = global.alloc();
        const arena = try gpa.create(std.heap.ArenaAllocator);
        arena.* = .init(gpa);
        errdefer {
            arena.deinit();
            gpa.destroy(arena);
        }
        const alloc = arena.allocator();

        var len: usize = 0;
        while (std.c.environ[len] != null) : (len += 1) {}
        const entries = try alloc.allocSentinel(?[*:0]u8, len, null);
        for (entries, 0..) |*entry, i| {
            entry.* = (try alloc.dupeSentinel(u8, std.mem.span(std.c.environ[i].?), 0)).ptr;
        }
        return .{ .arena = arena, .entries = entries.ptr };
    }

    fn destroy(self: EnvironCopy) void {
        const gpa = global.alloc();
        self.arena.deinit();
        gpa.destroy(self.arena);
    }
};

const GlobalKeybindCallback = *const fn (
    ?*anyopaque,
    input.Binding.Trigger.C,
    [*]const u8,
    usize,
) callconv(.c) bool;

/// Call the callback for each global keybind that has one action.
export fn ghostty_config_enumerate_global_keybinds(
    self: *Config,
    userdata: ?*anyopaque,
    callback: GlobalKeybindCallback,
) void {
    var action_buf: [4096]u8 = undefined;
    var it = self.keybind.set.bindings.iterator();
    while (it.next()) |entry| {
        const leaf: input.Binding.Set.GenericLeaf = switch (entry.value_ptr.*) {
            .leader => continue,
            inline .leaf, .leaf_chained => |leaf| leaf.generic(),
        };
        if (!leaf.flags.global) continue;

        const actions = leaf.actionsSlice();
        if (actions.len != 1) continue;
        const action = std.fmt.bufPrint(&action_buf, "{f}", .{actions[0]}) catch continue;
        if (!callback(userdata, entry.key_ptr.*.cval(), action.ptr, action.len)) return;
    }
}

/// The last keybind for the action, to show it as text. In contrast to
/// ghostty_config_trigger, this includes keybinds with the performable flag.
/// Empty if there is none.
export fn ghostty_config_keybind_for_action(
    self: *const Config,
    str: [*]const u8,
    len: usize,
) input.Binding.Trigger.C {
    const action = input.Binding.Action.parse(str[0..len]) catch |err| {
        log.warn("invalid action err={}", .{err});
        return .{};
    };
    var result: input.Binding.Trigger = .{};
    var it = self.keybind.set.bindings.iterator();
    while (it.next()) |entry| switch (entry.value_ptr.*) {
        .leaf => |leaf| if (leaf.action.equal(action)) {
            result = entry.key_ptr.*;
        },
        .leader, .leaf_chained => {},
    };
    return result.cval();
}

/// Whether a font family is set. Fonts add up, so the host needs this to
/// add a font only as a default.
export fn ghostty_config_has_font_family(self: *const Config) bool {
    return self.@"font-family".count() > 0;
}

/// Load options as Ghostty does from its command line. The path has a file
/// name after the folder that relative paths start from. The file itself does
/// not have to exist.
export fn ghostty_config_load_options(
    self: *Config,
    path: [*:0]const u8,
    options: [*]const [*:0]const u8,
    len: usize,
) void {
    loadOptions(self, std.mem.span(path), options[0..len]) catch |err| {
        log.err("error loading options err={}", .{err});
    };
}

fn loadOptions(
    self: *Config,
    path: []const u8,
    options: []const [*:0]const u8,
) !void {
    const alloc = global.alloc();
    const slices = try alloc.alloc([]const u8, options.len);
    defer alloc.free(slices);
    for (slices, options) |*slice, option| slice.* = std.mem.span(option);

    // As in Config.loadCliArgs: fonts replace the ones of the files.
    const fields = &[_][]const u8{
        "font-family",
        "font-family-bold",
        "font-family-italic",
        "font-family-bold-italic",
    };
    inline for (fields) |field| @field(self, field).overwrite_next = true;
    defer {
        inline for (fields) |field| @field(self, field).overwrite_next = false;
    }

    var iter = cli.args.sliceIterator(slices);
    try self.loadIter(alloc, &iter);
    // An empty file: only its folder matters.
    var reader: std.Io.Reader = .fixed("");
    try self.loadReader(alloc, &reader, path);
}

/// Whether the user chose a working directory. The default depends on how the
/// app starts, so the final value does not tell.
export fn ghostty_config_has_working_directory(self: *const Config) bool {
    for (self._replay_steps.items) |step| switch (step) {
        .arg => |arg| if (std.mem.startsWith(u8, arg, "--working-directory=") and
            arg.len > "--working-directory=".len) return true,
        else => {},
    };
    return false;
}

const Embedded = struct {
    const App = apprt.embedded.App;
    const Surface = apprt.embedded.Surface;

    /// Swaps the configuration that new surfaces of the app get with another
    /// one. The host calls this before and after it creates a surface with a
    /// configuration of its own.
    export fn ghostty_app_swap_config(app: *App, config: *Config) void {
        std.mem.swap(Config, &app.config, config);
    }

    /// Set the callback that moves the child process of each surface into
    /// a transient systemd scope. See embedded_cgroup.zig.
    export fn ghostty_app_set_cgroup_scope_cb(
        app: *App,
        callback: ?cgroup.ScopeCallback,
    ) void {
        cgroup.setScopeCallback(callback, app.opts.userdata);
    }

    /// Set the callback that gets the program status reports (OSC 7501) of
    /// all surfaces. See embedded_program_status.zig.
    export fn ghostty_set_program_status_cb(
        callback: ?program_status.Callback,
    ) void {
        program_status.setCallback(callback);
    }

    const ExportContent = enum(c_int) {
        /// The scrollback and the screen.
        screen,
        selection,
        /// The output of the last command. This needs shell integration.
        last_output,
    };

    const ExportFormat = enum(c_int) {
        plain,
        html,
    };

    /// Write terminal contents as text. Returns false if there are none. The
    /// caller must free the result with ghostty_string_free.
    export fn ghostty_surface_export(
        surface: *Surface,
        content: ExportContent,
        format: ExportFormat,
        result: *String,
    ) bool {
        const text = exportText(surface, content, format) catch |err| {
            log.warn("cannot export the terminal contents err={}", .{err});
            return false;
        } orelse return false;
        result.* = .fromSlice(text);
        return true;
    }

    fn exportText(
        surface: *Surface,
        content: ExportContent,
        format: ExportFormat,
    ) !?[]const u8 {
        const state = &surface.core_surface.renderer_state;
        state.mutex.lockUncancelable(global.io());
        defer state.mutex.unlock(global.io());

        const screen = state.terminal.screens.active;
        const selection: terminal.Selection = switch (content) {
            .screen => .init(
                screen.pages.getTopLeft(.screen),
                screen.pages.getBottomRight(.screen) orelse return null,
                false,
            ),
            .selection => screen.selection orelse return null,
            .last_output => lastOutput(screen) orelse return null,
        };

        const colors = &state.terminal.colors;
        var formatter: terminal.formatter.ScreenFormatter = .init(screen, .{
            .emit = switch (format) {
                .plain => .plain,
                .html => .html,
            },
            .unwrap = true,
            .trim = true,
            .background = colors.background.get(),
            .foreground = colors.foreground.get(),
            .palette = &colors.palette.current,
        });
        formatter.content = .{ .selection = selection.ordered(screen, .forward) };

        var writer: std.Io.Writer.Allocating = .init(global.alloc());
        defer writer.deinit();
        try formatter.format(&writer.writer);
        return try writer.toOwnedSlice();
    }

    /// The first prompt from the bottom is the one that waits for input, or
    /// the one of the command that runs now.
    fn lastOutput(screen: *terminal.Screen) ?terminal.Selection {
        // Without prompts, the iterator reads the whole scrollback.
        if (!screen.semantic_prompt.seen) return null;
        const bottom = screen.pages.getBottomRight(.screen) orelse return null;
        var prompts = bottom.promptIterator(.left_up, null);
        for (0..2) |_| {
            const prompt = prompts.next() orelse return null;
            const output = screen.pages.highlightSemanticContent(
                prompt,
                .output,
            ) orelse continue;
            var cells = output.end.cellIterator(.left_up, output.start);
            while (cells.next()) |pin| {
                if (pin.rowAndCell().cell.hasText()) {
                    return .init(output.start, pin, false);
                }
            }
        }
        return null;
    }

    const LinkCallback = *const fn (?*anyopaque, [*]const u8, usize) callconv(.c) void;

    /// Call the callback with the text of each link in the viewport, from top
    /// to bottom. A link can come more than once. The callback must not use
    /// the surface.
    export fn ghostty_surface_enumerate_links(
        surface: *Surface,
        userdata: ?*anyopaque,
        callback: LinkCallback,
    ) void {
        enumerateLinks(surface, userdata, callback) catch |err| {
            log.warn("cannot list the links err={}", .{err});
        };
    }

    fn enumerateLinks(
        surface: *Surface,
        userdata: ?*anyopaque,
        callback: LinkCallback,
    ) !void {
        const core = &surface.core_surface;
        const state = &core.renderer_state;
        state.mutex.lockUncancelable(global.io());
        defer state.mutex.unlock(global.io());

        const alloc = global.alloc();
        const screen = state.terminal.screens.active;
        const top = screen.pages.getTopLeft(.viewport);
        const bottom = screen.pages.getBottomRight(.viewport) orelse return;
        var first = true;
        var rows = top.rowIterator(.right_down, bottom);
        while (rows.next()) |pin| : (first = false) {
            const page = pin.node.page();
            const row = pin.rowAndCell().row;
            if (core.config.link_osc8 and row.hyperlink) {
                var previous: ?terminal.size.HyperlinkCountInt = null;
                for (page.getCells(row)) |*cell| {
                    const id = if (cell.hyperlink) page.lookupHyperlink(cell) else null;
                    defer previous = id;
                    if (id == null or id == previous) continue;
                    const uri = page.hyperlink_set.get(page.memory, id.?).uri.slice(page.memory);
                    callback(userdata, uri.ptr, uri.len);
                }
            }

            // The row where the line starts has all of its links.
            if (row.wrap_continuation and !first) continue;
            const line = screen.selectLine(.{
                .pin = pin,
                .whitespace = null,
                .semantic_prompt_boundary = false,
            }) orelse continue;
            const map = try screen.selectionStringMap(alloc, .{ .sel = line, .trim = false });
            defer map.deinit(alloc);
            for (core.config.links) |link| {
                var matches = map.searchIterator(link.regex);
                while (try matches.next()) |found| {
                    var match = found;
                    defer match.deinit();
                    const text = try screen.selectionString(alloc, .{
                        .sel = match.selection(),
                        .trim = false,
                    });
                    defer alloc.free(text);
                    callback(userdata, text.ptr, text.len);
                }
            }
        }
    }

    const LineCallback = *const fn (?*anyopaque, u64, [*]const u8, usize) callconv(.c) void;

    /// Call the callback with each line of the viewport, or of the scrollback
    /// and the screen, from top to bottom. A line that continues on more rows
    /// comes once. The number is the row where it starts, from the top. The
    /// callback must not use the surface.
    export fn ghostty_surface_enumerate_lines(
        surface: *Surface,
        only_viewport: bool,
        userdata: ?*anyopaque,
        callback: LineCallback,
    ) void {
        enumerateLines(surface, only_viewport, userdata, callback) catch |err| {
            log.warn("cannot list the lines err={}", .{err});
        };
    }

    fn enumerateLines(
        surface: *Surface,
        only_viewport: bool,
        userdata: ?*anyopaque,
        callback: LineCallback,
    ) !void {
        const state = &surface.core_surface.renderer_state;
        state.mutex.lockUncancelable(global.io());
        defer state.mutex.unlock(global.io());

        const pages = &state.terminal.screens.active.pages;
        const top = pages.getTopLeft(if (only_viewport) .viewport else .screen);
        const bottom = pages.getBottomRight(if (only_viewport) .viewport else .screen) orelse return;
        var line: std.Io.Writer.Allocating = .init(global.alloc());
        defer line.deinit();
        var start: u64 = 0;
        var index: u64 = 0;
        var rows = top.rowIterator(.right_down, bottom);
        while (rows.next()) |pin| {
            const page = pin.node.page();
            const row = pin.rowAndCell().row;
            for (page.getCells(row)) |*cell| {
                switch (cell.wide) {
                    .spacer_head, .spacer_tail => continue,
                    .narrow, .wide => {},
                }
                const codepoint = cell.codepoint();
                try line.writer.print("{u}", .{if (codepoint == 0) ' ' else codepoint});
                if (cell.hasGrapheme()) for (page.lookupGrapheme(cell) orelse &.{}) |extra| {
                    try line.writer.print("{u}", .{extra});
                };
            }
            index += 1;
            if (row.wrap) continue;
            const text = std.mem.trimEnd(u8, line.written(), " ");
            callback(userdata, start, text.ptr, text.len);
            line.clearRetainingCapacity();
            start = index;
        }
        // The viewport can end in a line.
        if (line.written().len > 0) {
            callback(userdata, start, line.written().ptr, line.written().len);
        }
    }

    /// Return true if the last key press ran a keybind and did not go to the
    /// terminal. Only valid right after a key press for which
    /// ghostty_surface_key_is_binding returned true.
    export fn ghostty_surface_ran_keybind(surface: *apprt.Surface) bool {
        return surface.core_surface.keyboard.last_trigger != null;
    }

    /// The value of GHOSTTY_SURFACE_ID in the terminal. It is never zero.
    export fn ghostty_surface_id(surface: *const Surface) u64 {
        return surface.core_surface.id;
    }

    /// Set whether the surface drops everything that would go to the program.
    /// Returns the previous value. Unlike the toggle_readonly action, this
    /// does not notify the host.
    export fn ghostty_surface_set_readonly(surface: *Surface, readonly: bool) bool {
        const previous = surface.core_surface.readonly;
        surface.core_surface.readonly = readonly;
        return previous;
    }

    /// Free allocations owned by an inherited surface configuration.
    export fn ghostty_surface_free_inherited_config(
        surface: *Surface,
        config: *Surface.Options,
    ) void {
        if (config.working_directory) |ptr| {
            surface.app.core_app.alloc.free(std.mem.span(ptr));
            config.working_directory = null;
        }
    }
};

/// The OpenGL renderer for hosts that present its frames themselves.
const OpenGL = struct {
    const Surface = apprt.embedded.Surface;
    const Inspector = apprt.embedded.Inspector;
    const ExportedFrame = renderer.Renderer.ExportedFrame;
    const cimgui = @import("dcimgui");

    const FrameType = enum(c_int) {
        dmabuf,
        memory,
    };

    /// ghostty_frame_s
    const Frame = extern struct {
        type: FrameType,
        width: u32,
        height: u32,
        fourcc: u32,
        modifier: u64,
        plane_count: u32,
        fds: [4]c_int,
        offsets: [4]c_int,
        strides: [4]c_int,
        pixels: ?[*]const u8,
        pixels_len: usize,
        handle: ?*ExportedFrame,
    };

    /// Take the latest frame of the renderer. Returns false if there is no
    /// new frame. The caller must free the frame with ghostty_frame_free.
    export fn ghostty_surface_take_frame(
        surface: *Surface,
        result: *Frame,
    ) bool {
        const frame = surface.core_surface.renderer.takeFrame() orelse
            return false;
        const handle = global.alloc().create(ExportedFrame) catch {
            frame.deinit();
            return false;
        };
        handle.* = frame;

        result.* = .{
            .type = .memory,
            .width = 0,
            .height = 0,
            .fourcc = 0,
            .modifier = 0,
            .plane_count = 0,
            .fds = @splat(-1),
            .offsets = @splat(0),
            .strides = @splat(0),
            .pixels = null,
            .pixels_len = 0,
            .handle = handle,
        };
        switch (frame) {
            .dmabuf => |v| {
                result.type = .dmabuf;
                result.width = v.width;
                result.height = v.height;
                result.fourcc = v.fourcc;
                result.modifier = v.modifier;
                result.plane_count = v.planes.count;
                result.fds = v.planes.fds;
                result.offsets = v.planes.offsets;
                result.strides = v.planes.strides;
            },
            .memory => |v| {
                result.width = v.width;
                result.height = v.height;
                result.pixels = v.pixels.ptr;
                result.pixels_len = v.pixels.len;
            },
        }
        return true;
    }

    /// Free a frame from ghostty_surface_take_frame. This closes the DMABUF
    /// file descriptors of the frame.
    export fn ghostty_frame_free(frame: *Frame) void {
        const handle = frame.handle orelse return;
        handle.deinit();
        global.alloc().destroy(handle);
        frame.handle = null;
    }

    /// Tell the renderer if the host can present DMABUF frames. If the
    /// health is unhealthy, the renderer exports frames in CPU memory.
    export fn ghostty_surface_report_presentation_health(
        surface: *Surface,
        health: renderer.Health,
    ) void {
        surface.core_surface.reportPresentationHealth(health);
    }

    /// Initialize the inspector for OpenGL. The host must make the inspector
    /// context current first.
    export fn ghostty_inspector_opengl_realize(self: *Inspector) bool {
        cimgui.c.ImGui_SetCurrentContext(self.ig_ctx);
        if (self.backend) |v| {
            v.deinit();
            self.backend = null;
        }

        if (!cimgui.ImGui_ImplOpenGL3_Init(null)) {
            log.warn("failed to initialize OpenGL inspector backend", .{});
            return false;
        }
        self.backend = .opengl;
        return true;
    }

    export fn ghostty_inspector_opengl_render(self: *Inspector) void {
        renderInspector(self) catch |err| {
            log.err("error rendering OpenGL inspector err={}", .{err});
        };
    }

    fn renderInspector(self: *Inspector) !void {
        if (self.backend != .opengl) return error.InspectorNotRealized;
        cimgui.c.ImGui_SetCurrentContext(self.ig_ctx);

        for (0..2) |_| {
            cimgui.ImGui_ImplOpenGL3_NewFrame();
            try self.newFrame();
            cimgui.c.ImGui_NewFrame();

            render: {
                const surface = &self.surface.core_surface;
                const inspector = surface.inspector orelse break :render;
                inspector.render(surface);
            }

            cimgui.c.ImGui_Render();
        }

        cimgui.ImGui_ImplOpenGL3_RenderDrawData(cimgui.c.ImGui_GetDrawData());
    }

    export fn ghostty_inspector_opengl_unrealize(self: *Inspector) void {
        cimgui.c.ImGui_SetCurrentContext(self.ig_ctx);
        if (self.backend == .opengl) {
            self.backend.?.deinit();
            self.backend = null;
        }
    }
};
