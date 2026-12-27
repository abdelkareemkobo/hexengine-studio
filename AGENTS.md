# HexEngine Studio

Use Blood 0.0.25. Read the official Blood skill at `~/.blood/default/share/skill/SKILL.md` and its `references/language.md` and `references/traps.md`. Consult `blood guide std`, `blood guide effects`, `blood guide ui` and `blood guide testing` for exact APIs.

- Keep Studio standalone. Read the `hexnpu serve` state file only for discovery. Use HTTP and SSE for all Core requests. Core owns model execution, scheduling and hardware safety. Keep engine imports, native inference bindings, server lifecycle scripts and machine-specific paths out of this package.
- Keep the desktop event loop free of filesystem and network work. Route sensors through `TelemetrySource`. Guard Linux reads with `std.os.target() is .Linux`. Remote clients use `TelemetrySource.Unavailable` and the server's catalog exclusively.
- Use `priv` for internal helpers, `pub` for the entry and service contract. Borrow by default, move on last use, clone only for separate owners and use `defer` for cleanup. Declare narrow `needs` and wire layers at the boundary.
- Test changes with `std.sys.MemFs`, `http.Client.Stub` and `ui.FakeShell` as appropriate. Keep loopback as the default and never send prior conversation history to a different server.

Follow the Linux setup in [README.md](README.md) before building or testing. Use `BLOOD_CC="$PWD/tools/clang-linux"` for the local wgpu SDK. A stock build can link without a renderer. Run `blood test` while iterating. Finish with `blood check`, `blood lint`, `blood lint --dead --entry studio.main src/*.blood` and `blood build --release --opt 3 --lto thin -o hexengine_studio`. Check the affected UI on a native host when available. Keep `.blood/` and the executable out of version control.
