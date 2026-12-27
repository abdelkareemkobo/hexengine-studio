# HexEngine Studio

HexEngine Studio is a native Blood chat client for HexEngine Core. Studio handles conversations, Markdown, right-to-left text, model selection and telemetry. Core runs inference, schedules work and manages hardware safety. Studio uses HTTP and server-sent events (SSE) for Core requests.

## Connect to Core

Start Core with `hexnpu serve` and run `./hexengine_studio`. On desktop, Studio checks `state.json` on each background poll, so it can find Core even if you start Studio first. It uses the published `base_url` and model hint. The live server confirms availability and takes precedence for model selection.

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

The shared `pkg/ui` views use `ui.app.Runner` on desktop. The polling worker asks `TelemetrySource` for fresh readings. Local Linux reports HVX/HMX, CPU and GPU temperatures, DDR and GPU clocks and RAM when available. A dash indicates a missing reading. Server health and chat metrics remain independent of local sensors.

| Target | Status |
| --- | --- |
| Linux ARM64 | Native Wayland launch and Vulkan rendering verified with Blood 0.0.25. Live sensors verified on 24 December 2026. |
| Windows ARM64 | LLVM IR generated and a ThinLTO executable cross-linked with a Clang wrapper for Zig's MinGW headers. Execution on Windows remains unverified. |
| Windows x64 | LLVM IR generated. Native linking and execution remain unverified. |
| Android ARM64 | Debug APK built, signed and verified with Blood 0.0.25. NativeActivity and `ui.android.Surface<Msg>` share the desktop views and HTTP/SSE workers. Always remote, with the server catalog and no local sensors. |
