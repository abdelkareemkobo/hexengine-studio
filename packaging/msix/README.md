# Package HexEngine Studio for Windows 11 ARM64

The manifest declares one Start menu app and a console alias for `hexnpu.exe`. The CLI and DLL live next to Studio in the read-only package directory. Keep model weights and the server state in user-writable locations.

## Prepare the release inputs

1. Cross-build Studio using the [Windows ARM64 build instructions](../../README.md#cross-build-for-windows-11-arm64). Transfer `.blood/hexengine_studio.exe` to the same location in the Windows checkout.
2. Put the matching ARM64 Core release in `.blood\core\`. Use `hexnpu.exe` and `hexengine.dll` from Core's build output and `SKILL.md` from its `skills\hexengine\` directory. Use the unmodified release files. Check all three PE headers with `dumpbin /headers` for machine AA64.
3. In the [Partner Center product identity](https://learn.microsoft.com/en-us/windows/apps/publish/view-app-identity-details), copy the exact package name, publisher (including `CN=`) and publisher display name into the placeholders in `AppxManifest.xml`. Increase the [package version](https://learn.microsoft.com/en-us/windows/apps/publish/publish-your-app/msix/app-package-requirements) for each submission. Keep the first component positive and the fourth zero. Set `MaxVersionTested` to the Windows build tested for the release.

## Stage and pack

Use PowerShell at the Studio checkout root with the Windows 11 SDK's `MakeAppx.exe` and ImageMagick 7's `magick.exe` on PATH. The commands use a fresh staging directory under the ignored `.blood` tree. The package output stays outside that directory.

```powershell
$ErrorActionPreference = 'Stop'
$manifest = 'packaging\msix\AppxManifest.xml'
if (Select-String -Path $manifest -Pattern 'ReplaceWith|REPLACE-WITH|Replace with' -Quiet) {
    throw 'Set all three Partner Center identity values first.'
}
$stage = Join-Path $PWD ('.blood\msix-' + [guid]::NewGuid().ToString('N'))
$assets = Join-Path $stage 'Assets'
New-Item -ItemType Directory -Path $assets -Force | Out-Null
Copy-Item $manifest, '.blood\hexengine_studio.exe' -Destination $stage
foreach ($file in 'hexnpu.exe', 'hexengine.dll', 'SKILL.md') {
    Copy-Item (Join-Path '.blood\core' $file) -Destination $stage
}
$logos = @{ StoreLogo = 50; Square44x44Logo = 44; Square150x150Logo = 150 }
foreach ($name in $logos.Keys) {
    $size = $logos[$name]
    $path = Join-Path $assets "$name.png"
    magick.exe assets\hexengine-icon.png -resize "${size}x${size}" -strip "PNG32:$path"
    if ($LASTEXITCODE -ne 0) { throw "Failed to generate $name" }
}
$package = Join-Path $PWD '.blood\HexEngineStudio-arm64.msix'
MakeAppx.exe pack /d $stage /p $package /h SHA256 /o
if ($LASTEXITCODE -ne 0) { throw 'MSIX packaging failed' }
MakeAppx.exe unpack /p $package /d "$stage-unpacked" /o
if ($LASTEXITCODE -ne 0) { throw 'MSIX inspection failed' }
Get-ChildItem "$stage-unpacked" -Recurse -File
```

Confirm the manifest, four payload files and three PNGs are present. Leave [MakeAppx validation](https://learn.microsoft.com/en-us/windows/msix/package/create-app-package-with-makeappx-tool) enabled.

## Test and submit

For sideload testing, sign a copy with a trusted code-signing certificate whose subject matches the manifest publisher. Use a certificate already in the current user's personal store. Set `TEST_CERT_THUMBPRINT` to its thumbprint.

```powershell
$test = Join-Path $PWD '.blood\HexEngineStudio-test.msix'
Copy-Item $package $test -Force
SignTool.exe sign /fd SHA256 /sha1 $env:TEST_CERT_THUMBPRINT $test
if ($LASTEXITCODE -ne 0) { throw 'Signing failed' }
SignTool.exe verify /pa $test
if ($LASTEXITCODE -ne 0) { throw 'Signature verification failed' }
Add-AppxPackage -Path $test
```

On an ARM64 device, run `hexnpu.exe help` in a new terminal. Open Studio from Start and check D3D12 rendering, Arabic text and RAM. With a supported GGUF and the required Core drivers installed, check automatic launch, chat and clean exit. Repeat with a manually started server and confirm it survives Studio exit. Packaging alone does not provision NPU drivers or a trusted device catalog.

Upload the original release MSIX to the reserved product's Packages page in Partner Center. Explain the [restricted capability](https://learn.microsoft.com/en-us/windows/msix/desktop/desktop-to-uwp-manual-conversion) in the submission. Studio is a full-trust desktop app that reads user-selected model files, starts a local inference executable and exposes its CLI. Include hardware prerequisites and test steps for certification. Store signing and certification take place separately.
