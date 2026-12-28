# HexEngine Studio

HexEngine Studio is a native Blood chat client for HexEngine Core. Studio handles conversations, Markdown, right-to-left text, model selection and telemetry. Core runs inference, schedules work and manages hardware safety. Studio uses HTTP and server-sent events (SSE) for Core requests.

## Connect to Core

Open Studio with a bundled Core or run `hexnpu serve --model /path/to/chat.gguf` separately. On desktop, Studio checks `state.json` on each background poll. It uses the published `base_url`, model and backend hints. The live server confirms availability and takes precedence for model selection.

Studio uses the first nonempty environment variable in this list to locate the file.

1. `HEXENGINE_STATE_FILE` gives the full path.
2. `$XDG_STATE_HOME/hexengine/state.json`
3. `$HOME/.local/state/hexengine/state.json`
4. `%LOCALAPPDATA%/hexengine/state.json` on Windows

If the file is missing, unreadable or invalid, Studio falls back to `http://127.0.0.1:8080`. To pin a server at launch, set `HEXENGINE_URL` or `HEXENGINE_PORT`. A valid URL wins over the port. Both override discovery, including when you specify port 8080.

```sh
HEXENGINE_PORT=9090 ./hexengine_studio
HEXENGINE_REMOTE=1 HEXENGINE_URL=http://core.example:8080 ./hexengine_studio
```

To switch servers manually, open **Telemetry → Server**, edit the URL and press **Enter** or **Reconnect**. Applying a different URL stops automatic discovery for this session. Switching servers keeps earlier turns visible and excludes them from new requests.

- Local mode accepts `http://127.0.0.1:PORT`. If Core is offline, Studio can list local GGUF files, including those in `HEXENGINE_MODELS_DIR`.
- Remote mode accepts an HTTP or HTTPS origin with an explicit port and no credentials, path, query or fragment. Use it for port forwards too. Studio skips local model discovery and hardware readings.
- Use a trusted network or a tunnel. Plain HTTP sends prompts in clear text. Blood 0.0.25's TLS stack is experimental.

| Core request | What Studio does |
| --- | --- |
| `GET /health` | Check availability, the active model and runtime counters. |
| `GET /v1/models` | List eligible chat models and identify the active one. |
| `POST /v1/models/load` | Send the selected model ID as `{"model":"…"}`. |
| `POST /v1/chat/completions` | Send conversation messages and consume SSE deltas through `[DONE]` or one buffered JSON reply. |

## Chat history

Choose **+ new session** or press **Ctrl+N** to start another chat. The **Sessions** list shows the most recently updated chats first. Select a title to reopen it or **×** to delete it.

Desktop Studio saves completed turns and stopped replies with partial output in the background and restores the latest readable chat at startup. The files contain plain-text prompts, replies, reasoning and tool calls. Studio atomically replaces each versioned `<id>.json` and then `index.json`. Restored turns are only included in requests when the server address, mode and advertised instance match. Android keeps chats in memory for the current surface.

Set `HEXENGINE_SESSIONS_DIR` to override the default location.

- Windows uses `%LOCALAPPDATA%\hexengine\sessions`.
- Linux and macOS use `$XDG_STATE_HOME/hexengine/sessions` or `$HOME/.local/state/hexengine/sessions`.

## Download models

In local desktop mode, open **Catalog** beside **Chat models** (**Download models** on first launch). Choose a Llama 3.2 or Qwen GGUF for Snapdragon X or X2. The catalog shows the quantization, download size and backend hint. Core chooses the runtime backend.

Studio streams one HTTPS download at a time from Hugging Face using Blood's HTTP client. Follow progress in MiB and percent or press **Cancel**. Studio checks the byte count, GGUF signature and SHA-256 before renaming the `.part` file. A cancellation or failure removes the partial file. A completed install refreshes discovery and lets a waiting local Core start.

Downloads go to `HEXENGINE_MODELS_DIR` when set, otherwise `%LOCALAPPDATA%\hexengine\models` on Windows or `$HOME/.local/share/hex/models` on Linux. **Delete** in the catalog asks for confirmation and only removes managed GGUF files. Switch away from a loaded model and finish any active request before deleting it.

## Automatic local Core

On Windows and Linux, place `hexnpu.exe` or `hexnpu` beside the Studio executable or set `HEXENGINE_BIN` to its file path. Set `HEXENGINE_NO_AUTOSTART=1` to keep discovery and manage Core yourself. Remote mode, a nonempty `HEXENGINE_URL` or `HEXENGINE_PORT`, and switching to another URL in Studio also disable automatic launch.

Studio leaves an advertised server alone, even while it is unresponsive. With no record, it checks port 8080 and looks for a healthy Core on Core's default port 8089 before launching. A stale record can therefore prevent startup. Use `hexnpu status` to inspect it. The worker starts a private child only when the endpoint is offline and it finds a compatible model.

```sh
hexnpu serve --host 127.0.0.1 --port 8080 --backend auto --model "/path/to/chat.gguf"
```

Studio checks `HEXENGINE_MODELS_DIR` first. It then searches these directories in order.

| Platform | Model directories |
| --- | --- |
| Windows | `%LOCALAPPDATA%\hexengine\models`, `%USERPROFILE%\.local\share\hex\models`, `%USERPROFILE%\models` |
| Linux | `$HOME/.local/share/hex/models`, `$HOME/hexagon/models`, `$HOME/models` |

Within a directory, the first eligible filename in sorted order wins. Studio checks the first 64 KiB for dense Llama, Qwen2 or Qwen3 chat metadata. Core supports resident Adreno GPU serving (`--backend gpu`) and automatic NPU-to-GPU fallback (`--backend auto`) when CDSP is unavailable. The server's catalog controls later model switches.

After a launch error or child exit, Studio can retry after 2, 4 and 8 seconds. It shows startup failures in the chat window and continues polling after the third retry. Closing Studio or switching servers stops only its own child, using SIGTERM on Linux or Ctrl+C in the child's private console on Windows.

## Build on Linux

Use Blood **0.0.25**, Clang 19 or later with C23 support, a Vulkan driver, and development files for Wayland, xkbcommon, XCB, XCB RandR, HarfBuzz, Fontconfig and FreeType. The SDK helper uses curl, sha256sum and unzip to install verified wgpu-native 29.0.1.1 headers and a static library under `.blood/wgpu/` on ARM64 or x86-64. Keep Blood's package and workspace caches outside the checkout. Remove the old project-local `XDG_CACHE_HOME` setting if you used it with an earlier version.

```sh
tools/fetch-wgpu
export BLOOD_CC="$PWD/tools/clang-linux"
export TMPDIR="$PWD/.blood/tmp"
mkdir -p "$TMPDIR"
blood pkg fetch
blood check
blood lint
blood lint --dead --entry studio.main src/*.blood
blood test
blood build --release --opt 3 --lto thin -o hexengine_studio
./hexengine_studio
```

Blood 0.0.25 reads the desktop library list from `pkg/ui`'s assembly-free `.blood.deplibs` section. Stock `blood build` can link without wgpu headers, but that executable exits with code 2 when it opens a window. For the local SDK, keep `tools/clang-linux` enabled. It supplies the include and library paths, treats SDK headers as system headers and requires the renderer at compile time.

`blood test` includes randomized SSE and UTF-8 checks and replays server switches against an in-memory state file. To run the suite with sanitizers, use `blood test --asan` and `blood test --ubsan` separately. UBSan covers native C code.

## Cross-build for Windows 11 ARM64

On Linux ARM64, use Blood 0.0.25, Clang and Zig 0.17.1. The wrapper uses Zig's matching Clang and LLD for ThinLTO with MinGW headers and the Windows UCRT. The Windows renderer uses D3D12.

```sh
export TMPDIR="$PWD/.blood/tmp"
mkdir -p "$TMPDIR"
blood pkg fetch
BLOOD_CC="$PWD/tools/clang-windows-arm64" blood build --target windows-arm64 --release --opt 3 --lto thin -o .blood/hexengine_studio.exe
file .blood/hexengine_studio.exe
llvm-readobj --coff-imports .blood/hexengine_studio.exe
```

Follow the [MSIX packaging guide](packaging/msix/README.md) to stage Studio, Core, the CLI skill and visual assets on Windows. The manifest includes a Partner Center identity placeholder and the `hexnpu.exe` execution alias.

## Build and run on Android

Studio uses the native `ui.android` Vulkan host on ARM64 tablets running Android 11 or later. Use Blood **0.0.25**, JDK 17 or later, jq, zip, Android SDK platform 36, Build Tools 35.0.0, Platform Tools and NDK r28c. Set `ANDROID_HOME` to the SDK and `ANDROID_NDK_HOME` to the NDK. Put `blood` and `adb` on your path.

```sh
android/build
adb -s "$SERIAL" reverse tcp:8080 tcp:8080
adb -s "$SERIAL" install -r .blood/android/hexengine-studio-debug.apk
adb -s "$SERIAL" shell am start -n org.hexengine.studio/.StudioActivity
```

Set `SERIAL` to the tablet's serial from `adb devices` before running the device commands. Start Core on the host separately. The default `http://127.0.0.1:8080` reaches Core through the USB reverse tunnel. Reapply the tunnel after reconnecting USB.

For a trusted LAN, tap **Server → Clear URL**, enter an origin such as `http://192.168.1.42:8080` and tap **Connect**. **Use loopback** fills the default address. Tap **Connect** to apply it. Changing the server excludes earlier turns from future requests. Only the applied server address is saved in Android's activity state.

The build script compiles the locked Blood host, checks its C interface, packages the shared library and signs a debug APK with a local key under `.blood/android/`. On Linux ARM64, set `STUDIO_CC` to a native Clang wrapper configured with the Android arm64 API 30 sysroot and compiler runtime. Set `AAPT2` and `ZIPALIGN` to runnable tools or QEMU wrappers. `ANDROID_JAR` and `BUILD_TOOLS` override the SDK paths.

## Platform support

The shared `pkg/ui` views use `ui.app.Runner` on desktop. The polling worker asks `TelemetrySource` for fresh readings. Local Linux reports HVX/HMX, CPU and GPU temperatures, DDR and GPU clocks and RAM when available. Windows reports physical RAM through `GlobalMemoryStatusEx` and uses Segoe UI for Arabic text. Telemetry shows the active backend when available. A dash indicates a missing reading. Server health and chat metrics remain independent of local sensors.

| Target | Status |
| --- | --- |
| Linux ARM64 | Native Wayland launch and Vulkan rendering verified with Blood 0.0.25. Live sensors verified on 24 December 2026. |
| Windows ARM64 | PE32+ GUI executable cross-linked with ThinLTO and D3D12. Verified live on Windows 11 Snapdragon X2 Elite with `hexnpu.exe` (`--backend auto` Adreno GPU serving). Microsoft Store certification remains pending. |
| Windows x64 | LLVM IR generated. Native linking and execution remain unverified. |
| Android ARM64 | Debug APK built, signed and verified with Blood 0.0.25. NativeActivity and `ui.android.Surface<Msg>` share the desktop views and HTTP/SSE workers. Always remote, with the server catalog and no local sensors. |
