//! Qhostty: bold and italic for font families that do not have these styles.
//!
//! Fontconfig always returns the closest font, so the search for a bold font
//! succeeds even if the family has only a regular one. The collection then
//! never completes the style, and "font-synthetic-style" has no effect.
const std = @import("std");
const fontconfig = @import("fontconfig");
const configpkg = @import("../config.zig");
const DeferredFace = @import("DeferredFace.zig");
const Descriptor = @import("discovery.zig").Descriptor;
const Discover = @import("main.zig").Discover;
const discovery = @import("discovery.zig");
const SharedGridSet = @import("SharedGridSet.zig");

/// The styles to imitate when a face is loaded.
pub const Synthetic = struct {
    bold: bool = false,
    italic: bool = false,
};

/// The options that change the styles of a grid but not its fonts. They are
/// part of the grid key, so that a reload applies them.
pub const Options = struct {
    bold: bool = true,
    italic: bool = true,
    bold_italic: bool = true,
    synthetic: configpkg.FontSyntheticStyle = .{},

    pub fn init(config: anytype) Options {
        return .{
            .bold = config.@"font-style-bold" != .false,
            .italic = config.@"font-style-italic" != .false,
            .bold_italic = config.@"font-style-bold-italic" != .false,
            .synthetic = config.@"font-synthetic-style",
        };
    }
};

/// Returns the face with the styles to imitate.
pub fn apply(
    found: DeferredFace,
    desc: Descriptor,
    options: Options,
) DeferredFace {
    var face = found;
    if (comptime Discover != discovery.Fontconfig) return face;
    // Variations can also give a font the style, and the user can choose any
    // font style for a style of the terminal.
    if (desc.variations.len > 0 or desc.style != null) return face;
    const enabled = options.synthetic;
    const allowed = if (desc.bold and desc.italic)
        enabled.@"bold-italic"
    else if (desc.bold)
        enabled.bold
    else
        enabled.italic;
    if (!allowed) return face;
    const fc = if (face.fc) |*fc| fc else return face;
    fc.synthetic = .{
        .bold = desc.bold and lacksBold(fc.pattern),
        .italic = desc.italic and lacksItalic(fc.pattern),
    };
    return face;
}

/// The default rules of Fontconfig set the weight to bold, and "embolden", if
/// the font is not bold.
fn lacksBold(pattern: *fontconfig.Pattern) bool {
    if (pattern.get(.embolden, 0)) |value| {
        if (value == .bool and value.bool) return true;
    } else |_| {}
    const medium = @backingInt(fontconfig.Weight.medium);
    const weight = pattern.get(.weight, 0) catch return false;
    return switch (weight) {
        .integer => |v| v <= medium,
        .double => |v| v <= @as(f64, @floatFromInt(medium)),
        else => false,
    };
}

/// The default rules slant an upright font with a matrix.
fn lacksItalic(pattern: *fontconfig.Pattern) bool {
    if (pattern.get(.matrix, 0)) |_| return true else |_| {}
    const slant = pattern.get(.slant, 0) catch return false;
    return slant == .integer and
        slant.integer == @backingInt(fontconfig.Slant.roman);
}

test "grid key has the style options" {
    const testing = std.testing;
    const alloc = testing.allocator;
    var cfg = try configpkg.Config.default(alloc);
    defer cfg.deinit();
    var keycfg = try SharedGridSet.DerivedConfig.init(alloc, &cfg);
    defer keycfg.deinit();

    var default = try SharedGridSet.Key.init(alloc, &keycfg, .{ .points = 12 });
    defer default.deinit();
    keycfg.@"font-style-bold" = .false;
    var no_bold = try SharedGridSet.Key.init(alloc, &keycfg, .{ .points = 12 });
    defer no_bold.deinit();
    keycfg.@"font-synthetic-style" = .{ .italic = false };
    var no_synthetic = try SharedGridSet.Key.init(alloc, &keycfg, .{ .points = 12 });
    defer no_synthetic.deinit();

    try testing.expect(default.hashcode() != no_bold.hashcode());
    try testing.expect(no_bold.hashcode() != no_synthetic.hashcode());
}
