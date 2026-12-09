# Federation War Public Stable Updater

**FW Updater 3.0.1** is an English native Windows application for the public
Federation War stable channel. It adapts the existing FW-Updater-v2 interface,
installation journal, backup and recovery system. It downloads precompiled game
updates from public GitHub Releases. No GitHub account, token, GitHub CLI,
browser runtime or separate Go installation is required to run the executable.

## Upgrade from updater 3.0.0

An existing 3.0.1 executable can install Federation War v0.1.6 directly.
Download 3.0.1 manually if you still use updater 3.0.0.
Version 3.0.0 deliberately rejects the new rank v6 filenames. Version 3.0.1
accepts the exact reviewed v5 and v6 rank sets, retaining the same preservation,
backup and rollback rules. It does not replace its own executable.

## Prerequisites

Use Windows 10 or later and an already working **re-stta 0.3.1** installation of
*Starship Troopers: Terran Ascendancy*. You must supply your own original game
files. This updater does not install the commercial game, install re-stta from
scratch, or convert an unrelated re-stta version.

The selected folder must contain nonempty `StarshipTroopers.exe`, `stta-re.dll`,
`D3D.dll`, `units/st_db_attr.txt`, the existing `missions` directory, and either
`D3D_orig.dll` or `stta-d3d-image.bin` for the native renderer. These checks
identify a compatible folder structure; they do not prove the provenance or
authenticity of the original game data.

## Install an update

1. Download `FW-Updater.exe` from the project's public Releases page. Keep it
   beside your game or in another convenient folder.
2. Run it and choose your existing game folder with **BROWSE**.
3. Select **CHECK FOR UPDATES**. The updater retrieves the latest public stable
   release, downloads the package and verifies every required SHA-256 hash.
4. Review the file list in **UPDATE LOG**. `REPLACE` files receive backups;
   `PRESERVE` files are installed only when missing.
5. Close the game and its launcher. Select **INSTALL UPDATE**, confirm the
   displayed version and wait for **STABLE UPDATE INSTALLED**.
6. Use **LAUNCH STTA** or start the game normally. The button uses `stta.exe`
   when a developer/manual rebuild launcher is present; otherwise it uses the
   upstream setup's launcher installed as `StarshipTroopers.exe`.

Checking a release does not install game files. No program or script inside the
downloaded package is executed. The updater deliberately cannot overwrite its
own executable; replace the updater manually when a newer updater is released.

The default public project is
[Dottorpelli/federation-war](https://github.com/Dottorpelli/federation-war).
Anonymous GitHub rate limits can be resolved by trying again later.

## Files and settings

The v0.1.6 package is the accepted cumulative runtime at commit
`5f3b6256ac42742d7a07b189e405d20ddae2c95a`. It contains the matching `stta-re.dll`
and `D3D.dll`, authored rank and medal artwork, six configuration files and
technical documentation: **109 manifest entries plus `fw-update.json`**.

| Files | Update behavior |
| --- | --- |
| Matching runtime DLLs, authored artwork and shipped documentation | Replace after backup |
| `FederationWar/ranks.ini`, `FederationWar/progression.ini` | Replace after backup to apply the cumulative campaign balance |
| `FederationWar/medals.ini`, `ui.ini`, `enemies.ini`, `visuals.ini` | Preserve existing files; install defaults only when missing |
| Saves, `platoons`, `sessione`, `portraits`, `launcher.ini`, `restta.ini` | Never replaced by an update |
| Original game EXEs, original renderer DLL and image data, original missions and unit data | Never supplied or replaced |
| Locally generated HUD font caches and any files outside the explicit payload | Left in place |

The client uses a reviewed path and mode allowlist. Publishing a future package
with new asset paths or a different preservation policy requires a deliberate
updater policy revision. Other source archives, symbols, documentation downloads
and release attachments are never installed as game content.

## Backup, rollback and recovery

Modified files are backed up under
`.fw-updater/backups/<update-id>/files`. Existing `platoons` and `sessione`
content is additionally copied into `save-snapshot` before game files change.
**OPEN BACKUPS** opens the backup directory.

**ROLLBACK** restores the last changed files and removes files that the update
introduced. It first verifies backup hashes and refuses to overwrite a file
that someone has changed since the update. Current saved games are preserved.
Rollback does not convert an expanded 28-person campaign back to an older save
format; retain a compatible runtime for those saves.

**RECOVER** restores the prepared backup after an interrupted transaction. The
updater blocks another installation or game launch while a transaction is
pending. State and backup records from FW-Updater-v2 remain readable. The public
client does not read or change previously saved private GitHub credentials.

## Public release protocol

The client requests only the configured project's public
`/repos/<owner>/<repository>/releases/latest` API endpoint. Draft releases,
prereleases and tags outside the stable `vX.Y.Z` format are rejected.

Required release assets are:

- `fw-stable.json`: the stable descriptor below.
- `Federation-War-vX.Y.Z.zip`: the direct cumulative update ZIP, including its
  original `fw-update.json` schema-1 manifest.
- `FW-Updater.exe`: a separate user download, never part of the installed
  payload.

The descriptor has this shape:

```json
{
  "schema": 1,
  "channel": "stable",
  "runtime_channel": "legacy-0.3.1",
  "version": "v0.1.0",
  "commit": "de726a18d1116cc018129ae25178f0bac73b7eae",
  "package": {
    "name": "Federation-War-v0.1.0.zip",
    "sha256": "64 lowercase hexadecimal characters",
    "size": 123456
  },
  "manifest_sha256": "64 lowercase hexadecimal characters"
}
```

The example size and hashes are placeholders. Publication tooling must compute
them from the actual ZIP bytes and the exact `fw-update.json` entry bytes.

The client checks the descriptor's size and SHA-256 against its GitHub Release
asset metadata. It then requires the package's size and SHA-256 to agree between
the descriptor and GitHub asset metadata. After downloading, it checks the ZIP,
the inner manifest, every listed file, the runtime commit, channel, paths and
preservation modes. A missing GitHub `sha256:` asset digest stops the update.

Connections and redirects must use HTTPS and GitHub's public release hosts.
Requests are anonymous. Release assets and the descriptor are trusted through
the configured GitHub project over HTTPS; this is integrity verification, not
an independent digital signature or Windows code-signing certificate.

## Build and verification

The source uses only Go's standard library. The release toolchain is Go 1.27.5.
From this directory, in PowerShell:

```powershell
$env:CGO_ENABLED = '0'
$env:GOOS = 'windows'
$env:GOARCH = '386'
go test -count=1 ./...
go build -buildvcs=false -trimpath -ldflags '-H=windowsgui -s -w -X main.publicRepository=Dottorpelli/federation-war' -o FW-Updater.exe .
```

The resulting Win32 GUI executable runs on supported 32-bit and 64-bit Windows.
To configure an independently maintained public fork at build time:

```powershell
go build -buildvcs=false -trimpath -ldflags '-H=windowsgui -s -w -X main.publicRepository=Owner/Repository' -o FW-Updater.exe .
```

Use the repository owner's exact public spelling. No runtime configuration
file, environment variable or user-supplied URL can redirect the installed
updater to another feed.

Portable tests cover anonymous stable discovery, tampered hashes, invalid
releases, strict manifest and path policy, real file installation, preservation,
backup, conflict-aware rollback, interrupted recovery and unsafe linked paths.
On Windows, the same core tests exercise native file replacement, process checks
and an additional exclusive updater-lock test. Set `FW_PUBLIC_PACKAGE` to the
audited release ZIP to additionally validate and install/rollback the actual
109-file package in a temporary game-folder fixture.

These tests do not constitute an interactive Windows GUI session, an original
game-data playthrough or a live public-channel acceptance test. Record those
separately after the public release is available.
