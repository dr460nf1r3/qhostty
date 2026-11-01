//! Build steps of the Qhostty fork. The upstream build files call this file,
//! so that the fork changes them by only one line each.
const std = @import("std");
const Config = @import("Config.zig");
const SharedDeps = @import("SharedDeps.zig");

/// Add Glad and EGL to the embedded OpenGL library. SharedDeps adds them
/// only to executables.
pub fn addEmbeddedOpenGL(cfg: *const Config, step: *std.Build.Step.Compile) void {
    if (step.kind != .lib or
        cfg.app_runtime != .none or
        cfg.emit_lib_vt or
        cfg.renderer != .opengl) return;

    const b = step.step.owner;
    step.root_module.addIncludePath(b.path("vendor/glad/include/"));
    step.root_module.addCSourceFile(.{
        .file = b.path("vendor/glad/src/gl.c"),
        .flags = &.{},
    });
    step.root_module.addCSourceFile(.{
        .file = b.path("vendor/glad/src/glad_egl.c"),
        .flags = &.{},
    });
    step.root_module.linkSystemLibrary("egl", .{
        .preferred_link_mode = .dynamic,
        .search_strategy = .mode_first,
    });
}

/// Install the files that embedders need next to libghostty: the fork
/// header, the shell integration, the themes, and the config schema.
pub fn installEmbedderFiles(b: *std.Build, deps: *const SharedDeps) void {
    const cfg = deps.config;
    const install = b.getInstallStep();
    install.dependOn(&configSchema(b, deps).step);
    installDataFiles(b, deps);
    install.dependOn(&b.addInstallHeaderFile(
        b.path("include/ghostty_ext.h"),
        "ghostty_ext.h",
    ).step);

    install.dependOn(&b.addInstallDirectory(.{
        .source_dir = b.path("src/shell-integration"),
        .install_dir = .{ .custom = "share" },
        .install_subdir = b.pathJoin(&.{ "ghostty", "shell-integration" }),
        .exclude_extensions = &.{".md"},
    }).step);

    if (cfg.emit_themes) {
        if (b.lazyDependency("iterm2_themes", .{})) |themes| {
            install.dependOn(&b.addInstallDirectory(.{
                .source_dir = themes.path(""),
                .install_dir = .{ .custom = "share" },
                .install_subdir = b.pathJoin(&.{ "ghostty", "themes" }),
                .exclude_extensions = &.{".md"},
            }).step);
        }
    }
}

/// Generate share/qhostty/config-schema.json from Config.zig. See
/// src/qhostty_schema.zig.
fn configSchema(b: *std.Build, deps: *const SharedDeps) *std.Build.Step.InstallFile {
    const exe = b.addExecutable(.{
        .name = "qhostty_schema",
        .root_module = b.createModule(.{
            .root_source_file = b.path("src/qhostty_schema.zig"),
            .target = b.graph.host,
        }),
    });
    deps.help_strings.addImport(exe);

    // Config.zig reads the build options. Any entrypoint will do.
    const options = b.addOptions();
    deps.config.addOptions(options) catch @panic("OOM");
    exe.root_module.addOptions("build_options", options);

    const run = b.addRunArtifact(exe);
    return b.addInstallFile(
        run.captureStdOut(.{}),
        "share/qhostty/config-schema.json",
    );
}

/// Install the shell completions, terminfo, and the bat, Vim and Neovim
/// syntax files, as the Ghostty executable build does. The completions and
/// the Vim commands use the qhostty command.
fn installDataFiles(b: *std.Build, deps: *const SharedDeps) void {
    const exe = b.addExecutable(.{
        .name = "qhostty-build-data",
        .root_module = b.createModule(.{
            .root_source_file = b.path("src/main_build_data.zig"),
            .target = b.graph.host,
            .link_libc = true,
        }),
    });
    deps.help_strings.addImport(exe);

    const options = b.addOptions();
    options.addOption(std.Target.Os.Tag, "target_os", deps.config.target.result.os.tag);
    exe.root_module.addOptions("build_data_options", options);

    const Generated = struct {
        arg: []const u8,
        path: []const u8,
        // sed expressions that rename the ghostty command. Only the
        // command: config values such as window-theme = ghostty stay.
        rename: []const []const u8 = &.{},
    };
    const files = [_]Generated{
        .{
            .arg = "+bash",
            .path = "share/bash-completion/completions/qhostty",
            .rename = &.{ "s/_ghostty/_qhostty/g", "s/ ghostty$/ qhostty/" },
        },
        .{
            .arg = "+zsh",
            .path = "share/zsh/site-functions/_qhostty",
            .rename = &.{
                "s/^#compdef ghostty$/#compdef qhostty/",
                "s/(ghostty +/(qhostty +/g",
                "s/_ghostty/_qhostty/g",
            },
        },
        .{
            .arg = "+fish",
            .path = "share/fish/vendor_completions.d/qhostty.fish",
            .rename = &.{
                "s/complete -c ghostty /complete -c qhostty /g",
                "s/(ghostty +/(qhostty +/g",
            },
        },
        .{ .arg = "+sublime", .path = "share/bat/syntaxes/ghostty.sublime-syntax" },
        .{ .arg = "+vim-syntax", .path = "vim/syntax/ghostty.vim" },
        .{ .arg = "+vim-ftdetect", .path = "vim/ftdetect/ghostty.vim" },
        .{
            .arg = "+vim-ftplugin",
            .path = "vim/ftplugin/ghostty.vim",
            .rename = &.{"s/keywordprg=ghostty/keywordprg=qhostty/"},
        },
        .{
            .arg = "+vim-compiler",
            .path = "vim/compiler/ghostty.vim",
            .rename = &.{"s/makeprg=ghostty/makeprg=qhostty/"},
        },
    };

    const install = b.getInstallStep();
    const vim = b.addWriteFiles();
    for (files) |file| {
        const run = b.addRunArtifact(exe);
        run.addArg(file.arg);
        var output = run.captureStdOut(.{});
        if (file.rename.len > 0) {
            const sed = b.addSystemCommand(&.{"sed"});
            for (file.rename) |expression| sed.addArgs(&.{ "-e", expression });
            sed.addFileArg(output);
            output = sed.captureStdOut(.{});
        }
        if (std.mem.startsWith(u8, file.path, "vim/")) {
            _ = vim.addCopyFile(output, file.path["vim/".len..]);
        } else {
            install.dependOn(&b.addInstallFile(output, file.path).step);
        }
    }
    for ([_][]const u8{ "share/vim/vimfiles", "share/nvim/site" }) |dir| {
        install.dependOn(&b.addInstallDirectory(.{
            .source_dir = vim.getDirectory(),
            .install_dir = .prefix,
            .install_subdir = dir,
        }).step);
    }

    // The terminfo database, compiled with tic as in GhosttyResources.
    const terminfo = b.addRunArtifact(exe);
    terminfo.addArg("+terminfo");
    const source = b.addWriteFiles().addCopyFile(
        terminfo.captureStdOut(.{}),
        "ghostty.terminfo",
    );
    const tic = b.addSystemCommand(&.{ "tic", "-x", "-o" });
    const database = tic.addOutputFileArg("terminfo");
    tic.addFileArg(source);
    _ = tic.captureStdErr(.{});
    install.dependOn(&b.addInstallDirectory(.{
        .source_dir = database,
        .install_dir = .{ .custom = "share" },
        .install_subdir = "terminfo",
    }).step);
    install.dependOn(&b.addInstallFile(source, "share/terminfo/ghostty.terminfo").step);
}
