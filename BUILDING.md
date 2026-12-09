# Build the cumulative runtime

## Toolchain

- Windows and Visual Studio 2022 with **Desktop development with C++**, the
  Windows SDK and x86 tools.
- CMake 3.24 or newer, Git, and Python 3.12.
- Pillow **11.3.0** for deterministic artwork generation/validation.

The native rebuild and its extracted assembly tests target **Win32/x86**.
The separate engine rewrite is not the runtime supplied by this mod.
Original game assets are unnecessary for compiling the two DLLs and running
the asset-free regression suite.

## Build from the public source

Clone this public repository at the release tag or extract
`Federation-War-v0.1.5-source.zip`. In PowerShell from that directory:

```powershell
python -m pip install Pillow==11.3.0
python tools/build_runtime.py --work build-v0.1.5
```

The helper verifies all recorded overlay input hashes, fetches the exact public
upstream commit, applies the unchanged guarded cumulative overlay, adds source
modification notices, validates artwork, configures Visual Studio's Win32
generator, builds both DLLs and every native test program recorded in
`release.json`, then runs the tests.
It uses a new work directory and does not install anything into a game folder.

Successful outputs are:

- `build-v0.1.5/build/Release/stta-re.dll`
- `build-v0.1.5/build/Release/D3D.dll`
- `build-v0.1.5/artwork/FederationWar/` with generated rank/medal assets
- `build-v0.1.5/build-validation.json` with the rebuilt DLL hashes and test list

The expected upstream pin is:

```text
86b09fb9666b5cdabc0cf05d503260a80d25c5e6
```

To inspect the applied source without invoking a Windows compiler:

```powershell
python tools/build_runtime.py --work review-v0.1.5 --prepare-only
```

The preparation mode still verifies the inputs and invokes the real clean-tree
and exact-commit guards. Its resulting source is in `review-v0.1.5/upstream`.
For an already available clean clone, `--upstream-base PATH` uses that clone as
the local source of the new work checkout; it does not modify the supplied clone.

## Native regression coverage

The suite includes upstream tests and the cumulative career, HUD scale/detail,
font, hive-pressure, texture/geometry/terrain, platoon, campaign, formation,
save, debrief and equipment tests. The generated editor/mission equipment tests
execute the production x86 instruction paths with engine boundaries replaced
by fixtures. UI rendering tests execute the production label helpers with the
native transform equations.

The briefing-selection test distinguishes real activation from refresh messages
and exercises the extracted native click path. Ammunition tests cover native
armor/harness capacity selection, rounded magazine counts, deployment, reload,
HUD accounting, two weapons sharing ammunition, twin-gun suits and paid supply.
Their allocation and message endpoints are controlled fixtures; they do not
replace a mission playthrough.

The mission-shortcut test executes the extracted keyboard dispatch, HUD
eligibility and Stop action branches. It checks enabled and disabled orders
across all 28 deployed slots. Formation and selection routes are unchanged.

The crowd-stability tests exercise the extracted neighbour collector, renderer
buffer acquisition, clipped geometry and native path-search functions. They check bounded writes
in packed neighbour storage, full triangle-fan index capacity, allocation-failure handling,
and cleanup when the finite path-search pool runs out. These are controlled
regressions for specific failure paths, not a guarantee of unlimited unit
counts or proof that every crowded mission and graphics driver is covered.

The spawn-position regression executes the corrected production function
with controlled random and collision endpoints. It checks base selection,
vertical-coordinate bits, output bounds and repeated placement across the
three native modes. It does not execute the old defective function.

The senior-officer equipment regression executes the actual native armor gate.
It checks the two newly reachable officer families against the existing top
lieutenant family while preserving campaign class unlocks and native selection
restrictions. The visible grade and saved native family are not changed.

The full target list is maintained in `tools/build_runtime.py` and recorded in
`release.json`. Interactive playtesting and hardware-specific rendering still
require a player's own game installation.

## Source and release identity

`source-inputs.json` binds the exported cumulative overlay to runtime revision
`edf556983ed42da58f70648ebc5b58ec6528d6d3`. `release.json` records the hashes of
the tested package, its DLLs and the matching symbols archive. A rebuilt DLL can differ in bytes
because of compiler, SDK and linker details; do not relabel a new build as the
previously tested binary package.

Rank PNG compression can also differ between platform builds of Pillow even
when the decoded pixels match. The source check regenerated all 90 artwork
files: the native P7 texture payloads and medal PNGs matched byte for byte,
and the 30 rank PNGs had identical decoded pixels. The release retains its
original artwork bytes.

The public updater is a separate application. Its source and Windows build
instructions are provided in the public repository's updater directory; it is
not required to build or run the game DLLs.

Maintainers preparing a later public release should follow
[MAINTAINING.md](MAINTAINING.md), including the explicit draft promotion and
payload policy checks.
