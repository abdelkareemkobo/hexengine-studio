# HexEngine Studio

HexEngine Studio is a native Blood chat client for HexEngine Core. Studio handles conversations, Markdown, right-to-left text, model selection and telemetry. Core runs inference, schedules work and manages hardware safety. The two processes communicate only over HTTP and server-sent events (SSE).

## Connect to Core

Start Core separately. Run `./hexengine_studio` to connect to `http://127.0.0.1:8080`. Open **Telemetry → Server**, edit the URL and press **Enter** or **Reconnect** to switch servers. Choose a model in the sidebar and send a prompt.

```sh
HEXENGINE_PORT=9090 ./hexengine_studio
HEXENGINE_REMOTE=1 HEXENGINE_URL=http://core.example:8080 ./hexengine_studio
```

- Local mode accepts `http://127.0.0.1:PORT`. A valid `HEXENGINE_URL` takes precedence over `HEXENGINE_PORT` and the default. If Core is offline, Studio can list local GGUF files, including those in `HEXENGINE_MODELS_DIR`.
- Remote mode accepts an HTTP or HTTPS origin with an explicit port and no credentials, path, query or fragment. Use it for port forwards too. Studio skips local model discovery and hardware readings. Switching servers keeps earlier turns visible and excludes them from new requests.
- Use a trusted network or a tunnel. Plain HTTP sends prompts in clear text. Blood 0.0.19's TLS stack is experimental.

| Core request | What Studio does |
| --- | --- |
| `GET /health` | Check availability, the active model and runtime counters. |
| `GET /v1/models` | List eligible chat models and identify the active one. |
| `POST /v1/models/load` | Send the selected model ID as `{"model":"…"}`. |
| `POST /v1/chat/completions` | Send conversation messages and consume SSE deltas through `[DONE]` or one buffered JSON reply. |

## Build on Linux

Use Blood **0.0.19**, Clang with C23 support, a Vulkan driver, and development files for Wayland, xkbcommon, XCB, XCB RandR, HarfBuzz, Fontconfig and FreeType. The SDK helper uses curl, sha256sum and unzip to install verified wgpu-native 29.0.1.1 headers and a static library under `.blood/` on ARM64 or x86-64.

```sh
tools/fetch-wgpu
export BLOOD_CC="$PWD/tools/clang-linux"
export XDG_CACHE_HOME="$PWD/.blood/cache" TMPDIR="$PWD/.blood/tmp"
mkdir -p "$XDG_CACHE_HOME" "$TMPDIR"
blood pkg fetch
blood check
blood lint --dead --entry studio.main src/*.blood
blood test
blood build --release --opt 3 --lto thin -o hexengine_studio
./hexengine_studio
```

The Clang wrapper links the desktop libraries explicitly because Blood disables the inline assembly used by `pkg/ui` for Linux library discovery. It leaves the locked dependencies unchanged.

## Platform support

The shared `pkg/ui` views use `ui.app.Runner` on desktop. The polling worker asks `TelemetrySource` for fresh readings. Local Linux reports HVX/HMX, CPU and GPU temperatures, DDR and GPU clocks and RAM when available. Missing readings display as **—**. Server health and chat metrics remain independent of local sensors.

| Target | Status |
| --- | --- |
| Linux ARM64 | Native Wayland launch, Vulkan rendering and live sensors verified on 24 December 2026. |
| Windows x64 | Blood desktop host with unavailable local sensors. LLVM IR generated. Native linking and execution remain unverified. |
| Android ARM64 | Blood provides a separate `ui.android` Vulkan host. Studio selects remote mode when `ANDROID_ROOT` is present. LLVM IR generated for the desktop entry only. Android host integration, packaging and device testing remain open. |
