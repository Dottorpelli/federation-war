# Build Federation War v0.1.10

Use Windows x64, Visual Studio 2022 with the C++ desktop workload (Win32
and x64), Windows SDK, Git, CMake 3.24 or newer, Python 3.12 and Go 1.27.5.
Start PowerShell at the source root. Keep output directories out of the source tree.

## Native game update

```powershell
python -m pip install Pillow==11.3.0
python tools/build_runtime.py --work ../fw-runtime
```

This verifies the recorded inputs and both upstream notices, clones re-stta
at the pinned revision, applies the Win32 overlay with its original build
number 137, marks edited sources and compiles both DLLs and the
58 listed tests. It writes `build-validation.json` after success.
Use `--prepare-only` to check source preparation without Visual Studio.
Use `--upstream-base PATH` with a local Git clone for offline preparation.
The published runtime preserves the accepted CI ZIP. Local binaries may
differ in timestamps, debug paths and PDB identifiers.

## Public English updater

```powershell
$env:FW_PUBLIC_PACKAGE = (Resolve-Path ../candidate-assets/Federation-War-v0.1.10.zip).Path
$env:FW_LOCAL_PACKAGE = $env:FW_PUBLIC_PACKAGE
python -m unittest discover -s tools -p test_publish_release.py -v
Set-Location updater
$env:GOOS = 'windows'
$env:GOARCH = '386'
$env:CGO_ENABLED = '0'
$env:GOTOOLCHAIN = 'local'
go vet ./...
go test -count=1 -v ./...
go build -trimpath -buildvcs=false -ldflags '-H=windowsgui -s -w -X main.publicRepository=Dottorpelli/federation-war' -o ../../FW-Updater.exe .
Set-Location ..
```

Compare `Get-FileHash ../FW-Updater.exe` with `release.json`. The updater
uses the Go standard library and native Windows controls.

## Optional x64 renderer

Build the standalone host with **NGX disabled explicitly** for a local
D3D11 test without NVIDIA downloads. The game DLLs remain Win32.

```powershell
cmake -S overlay/modern -B ../fw-d3d11 -G "Visual Studio 17 2022" -A x64 -DFW_ENABLE_NGX=OFF
cmake --build ../fw-d3d11 --config Release --target fw_renderer_check
```

This runs the host self-test and transport checks, including the Win32 client.
A WARP test cannot verify image quality, performance or DLSS on real hardware.

To build the separate optional NGX host for your own tests, first review
[NVIDIA's license](https://github.com/NVIDIA/DLSS/blob/9981c6350dc58c0ce21f024fd65e31e851c31689/LICENSE.txt).
Only proceed under applicable terms. This configuration downloads pinned
SDK files from NVIDIA during CMake configuration and checks their Git object
identities. The SDK headers, library and runtime are absent from this source ZIP.

```powershell
cmake -S overlay/modern -B ../fw-ngx -G "Visual Studio 17 2022" -A x64 -DFW_ENABLE_NGX=ON -DFW_RENDERER_KIT:PATH="$PWD/../fw-local-renderer"
cmake --build ../fw-ngx --config Release --target fw_renderer_kit
```

After all tests pass, keep the four resulting files together in
`FederationWar/Renderer/` in a test installation with the matching core.
They are `FW-Renderer.exe`, `nvngx_dlss.dll`, `NVIDIA-DLSS-LICENSE.txt`
and `NOTICE.txt`. The notice in `overlay/modern/NOTICE.txt` belongs to this
local NGX build. Do not add these outputs to the public updater payload.
The NVIDIA terms govern those separately acquired components. No GPU runtime
or hardware verification is implied by a successful software self-test.
