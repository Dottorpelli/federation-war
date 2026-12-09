# Maintain the stable channel

The public mod version uses `vX.Y.Z`; the underlying re-stta version and runtime
commit are recorded separately. The stable channel publishes reviewed builds
from this repository. A draft release and a source tag must identify the same
prepared public source snapshot before publication.

## Prepare a candidate

1. Update the cumulative source and its regression coverage. Keep the public
   upstream commit pinned. Run the full Windows Win32 build and all native
   tests, and record which interactive checks were actually performed.
2. Package only the approved mod payload. Keep the original game, saves,
   portraits, launcher settings, credentials and private development material
   out of the public repository and release assets.
3. Generate matching source and release metadata, including `source-inputs.json`,
   `distribution-inputs.json`, `release.json` and `fw-stable.json`. Update version
   constants, source identities and release notes together. A changed package
   must receive its own hashes and validation evidence; do not identify it as
   a previous tested binary. Record the matching symbols archive separately in
   `release.json` as `symbols: {name, sha256, size}` and keep it from the same
   successful runtime build.
4. Build the public English updater from the exact source snapshot and its
   documented Go version. Include `LICENSE`, `NOTICE`, `GO-LICENSE.txt` and
   `GO-PATENTS.txt` in the source and updater distribution materials. Retain
   component attribution and the separate artwork scope in `ARTWORK.md`.

The current updater has an explicit policy for the 109 installed paths and
their preserve/replace modes. A new path or changed mode requires a reviewed
policy change and a compatible updater. Merely adding a file to the runtime
manifest does not make an older updater accept it. Run the real candidate ZIP
through the updater tests with `FW_PUBLIC_PACKAGE` set to its absolute path.

Each public runtime ZIP preserves the bytes of its corresponding tested build
artifact. Its source ZIP contains the filtered cumulative overlay, public
updater, documentation and tooling, with a pinned public upstream dependency.
Source bundles must describe their actual binaries and include all necessary
inputs; they do not need private repository history. v0.1.5 adds the HD interface
and cumulative crowd-stability changes. Its rank files use v6 names, so the
separate updater 3.0.1 adds those exact paths while retaining v5 compatibility
and the existing preservation policy. v0.1.6 retains that exact updater
executable and payload policy while publishing the accepted 5f3b625 runtime
and its 139 cumulative source inputs.

## Seal, stage and promote

Place the reviewed runtime ZIP, source ZIP, `fw-stable.json`, `FW-Updater.exe`
and `release-audit.json` in one release directory. The publisher's `seal`
command produces the complete checksum inventory after the separate updater
and any permitted documentation assets have been added. `verify` rechecks the
inventory, metadata, source archive and runtime package before a draft is made.

```powershell
python tools/publish_release.py seal release-assets
python tools/publish_release.py verify release-assets --source-root .
python tools/publish_release.py stage release-assets --repository Dottorpelli/federation-war --target-commit FULL_PUBLIC_COMMIT --source-root . --notes RELEASE_NOTES.md
```

Use the reviewed public commit as the target; never point the public release
at a private repository commit. The preparation tool compares the source ZIP
with the public snapshot and creates or verifies the matching immutable tag.
Staging creates a draft and uploads the reviewed assets. It does not publish
the stable release. Use the complete reviewed player summary as the draft body;
staging an existing draft does not replace its text.

If the publication gate stops a draft and its source requires a correction,
prepare a new patch version and source tag. Keep the previous tag unchanged;
do not reuse it for different source bytes. The held v0.1.0 draft and corrected
v0.1.1 stable release followed this rule; later releases retain both tags.

Review the draft and run the manual **Publish a reviewed stable release**
workflow with its `vX.Y.Z` tag. The workflow checks out that tag, verifies the
draft assets and corresponding source, rebuilds both DLLs and runs all native
tests, validates the candidate through the updater, and reproduces the separate
updater executable. Only after these checks pass does it publish the draft as
the latest stable release.

The workflow is manual. Ordinary pushes, pull requests and experimental builds
do not promote themselves to stable. The final publication step requires
repository write authorization. Never put tokens or credentials in source,
release metadata, logs or packages.

## Public release wording

`RELEASE_NOTES.md` and the GitHub release body are concise summaries for
players: describe the visible changes, main cumulative features and how to
update. Keep implementation details, hashes, compiler output and test counts
in `TECHNICAL_NOTES.md`, build metadata and validation logs. Link to that
material for contributors; do not append it to the player summary after
publication. Only announce fixes included in the published package.
