# Federation War Updater 3.4.0

A native English Windows updater with a named version selector, local package
import and the Federation eagle in its header and window icon. It requires an
existing working re-stta 0.3.2 installation and the owner's original game data.
It uses only Go's standard library and native Windows controls.

Replace 3.3.0 or earlier once. Version 3.4.0 loads the version list on
startup. When you select **VERIFY SELECTED**, it reads the matching public
source tag and checks the package against that record. For compatible releases
you can keep this updater. Installation still requires your confirmation.
If startup is offline, use **REFRESH LIST** to retry or **OPEN LOCAL ZIP** to
install a built-in release through v0.1.13. Subsequent versions require an
online verification in the current session to obtain the new record.

The game requests DLAA automatically at 2560×1440 on compatible RTX PCs.
Existing graphics preferences take priority. Review the [NVIDIA RTX SDKs
license](https://github.com/NVIDIA/DLSS/blob/9981c6350dc58c0ce21f024fd65e31e851c31689/LICENSE.txt)
before installation. The proprietary components are only for use with this
application on supported NVIDIA systems. Close the game and renderer before
installation or rollback.

## Choose a version

1. Open `FW-Updater.exe` 3.4.0 or later.
2. Select your existing game folder with **BROWSE**.
3. The list refreshes automatically. Use **REFRESH LIST** to retry from
   [Dottorpelli/federation-war](https://github.com/Dottorpelli/federation-war).
4. Choose a named version in the dropdown and read its summary.
5. Use **VERIFY SELECTED** to download and validate that exact version.
6. Close the game and launcher, then use **INSTALL SELECTED** and confirm the
   displayed version. Changed files and current campaign saves receive backups.
7. Choose **START RE-STTA**. Check resolution and UI scale, then press **Play**.

Standard re-stta installations open their existing settings window. The
updater passes no extra arguments and uses the selected game folder. Manual
installations without an installed settings dialog keep direct launch.
The activity log identifies which program opened. A **LAUNCH STTA** button
means an older updater executable is still running.

Refreshing the list, selecting a version and verifying a ZIP do not install
game files. Changing the selected version or game folder clears the prepared
installation. Installation requires the same folder and selection that were
verified; checks and downloads run outside the UI thread.

The list contains published stable release tags, newest first. It excludes
drafts, prereleases and unrelated tags. Pagination is complete: a failed later
page does not produce a misleading partial version history. The selected tag
is resolved explicitly instead of silently installing the latest release.

## Use a local development build

The version list also names the reviewed local candidates **Planetfall**,
**Federation Detail** and **Fleet Command**. Select one and open its cumulative
game ZIP when requested. **OPEN LOCAL ZIP** also imports another compatible
package already downloaded to your computer.

The exact reviewed archive sizes, ZIP hashes and manifest hashes identify known
builds. A file claiming one of those commits must match its recorded identity.
HD4K/Eagle Eye and Sharp1440/Clear Horizon are aliases of the same builds.

All local imports validate the legacy channel, commit, manifest, every payload
hash, allowed paths and modes, bounded ZIP sizes and both Win32 x86 runtime
DLLs. Source archives, debug-symbol archives and updater ZIPs cannot be installed
as game updates. Unknown compatible packages are explicitly local packages:
integrity checks do not independently authenticate their publisher.

The public client remains anonymous. It never requests GitHub credentials,
reads old private tokens, runs GitHub CLI or accesses private Actions. Importing
a local candidate does not publish it. The complete names and feature summaries
are in `VERSION-CATALOG.md`.

## Installation and preservation

Use Windows 10 or later. A compatible folder contains nonempty
`StarshipTroopers.exe`, `stta-re.dll`, `D3D.dll`, `units/st_db_attr.txt`,
the existing `missions` directory and either `D3D_orig.dll` or
`stta-d3d-image.bin`. The updater does not install the commercial game or
convert another re-stta engine version.

| Files | Behavior |
|---|---|
| Matching game DLLs, x64 renderer and its license files, authored art and shipped documentation | Replace after backup |
| `FederationWar/ranks.ini` and `progression.ini` | Replace after backup |
| `medals.ini`, `ui.ini`, `enemies.ini` and `visuals.ini` | Preserve existing files; add only when absent |
| Saves, platoons, sessione, portraits and launcher settings | Preserve; snapshot campaign files before installation |
| Original game executables, renderer data, missions and units | Never supplied or replaced |
| Files outside the reviewed payload | Leave in place |

The reviewed v5 and v6 artwork paths remain supported, alongside the exact
31 reviewed expansion medal filenames and their existing native/PNG suffixes. Both game DLLs are
installed together. The updater does not execute programs or scripts from an
update archive and cannot overwrite its own executable. A new executable is needed only for changes to the updater itself, such as support for a different package format.

## Earlier versions, backup and recovery

An older version may have a different campaign format or fewer features.
Selecting one displays an appropriate compatibility notice. The updater
preserves current saves and snapshots them but does not convert them. In
particular, Fleet Command introduces `[FWCommV1]` and the Harness Mk II flag;
retain a compatible checkpoint from before Fleet Command when returning to an
earlier runtime.

Veteran Honors stores its twenty expansion awards in `[FWCareerV2]` and also
writes a legacy projection of the first ten. **Saving again in an older build
drops the ten new awards.** Cumulative awards can be earned again at a later
successful surviving debrief after returning to Veteran Honors; Stormbreaker
requires another winning 50-kill sortie. Keep a Veteran Honors checkpoint
before playing an older runtime. Selecting an older build displays the
relevant medal and/or COMM compatibility notice.

Backups are stored under `.fw-updater/backups/<update-id>/files`; campaign
snapshots are under `save-snapshot`. **OPEN BACKUPS** opens this directory.

**ROLLBACK** restores the last changed files and removes files that the last
update introduced. It verifies backups and refuses to overwrite a file that
was subsequently modified. Current saves are retained. Rollback and switching
versions are separate operations.

**RECOVER** restores the prepared backup after an interrupted transaction. The
updater blocks another installation or game launch while a transaction is
pending. Existing v2/v3 installation state and journal formats remain readable.
Local installation records identify their source instead of claiming to be a
public release.

Clear Horizon, Federation Detail, Fleet Command and Veteran Honors are also recognized from
their matching DLL pairs after manual installation. This read-only observation
does not rewrite the installation journal or claim that all package files were
installed. Before returning to an earlier build, the updater also checks the
selected game's campaign files for the COMM, Veteran Honors and Arsenal & Doctrine save markers using bounded local
reads. No save content is uploaded or rewritten by this check.

## Release integrity

Public history comes from the configured repository's `/releases` endpoint;
the selected release is read from `/releases/tags/vX.Y.Z`. Every installable
public release must supply `fw-stable.json` and its matching
`Federation-War-vX.Y.Z.zip`.

The descriptor retains schema 1, stable channel and the legacy runtime channel.
Its version, runtime commit, archive size, SHA-256 and manifest SHA-256 must
agree with the release and GitHub asset metadata. Downloaded bytes and every
manifest entry are checked before installation. Requests and redirects use
HTTPS and approved public GitHub hosts; credentials are never forwarded.

These are integrity checks tied to the configured project, not an independent
digital signature or Windows code-signing certificate. No runtime setting or
user-supplied feed can redirect the updater to another repository.

## Build and verification

The Windows workflow uses Go 1.27.5, GOOS=windows, GOARCH=386 and CGO_ENABLED=0.
It runs `go vet` and the complete test suite, including the actual reviewed
G8.16 archive, native UI selection and generated visual evidence.

Build from this directory:

```powershell
$env:CGO_ENABLED = '0'
$env:GOOS = 'windows'
$env:GOARCH = '386'
go test -count=1 ./...
go build -buildvcs=false -trimpath -ldflags '-H=windowsgui -s -w -X main.publicRepository=Dottorpelli/federation-war' -o FW-Updater.exe .
```

Set `FW_PUBLIC_PACKAGE` and `FW_LOCAL_PACKAGE` to the reviewed cumulative
archive to enable real-package installation, local recognition and rollback
tests. Set `FW_UI_ARTIFACTS` to an output directory for native Windows visual
evidence. The tests use temporary installation fixtures and no original game
assets. They do not establish gameplay acceptance of any selectable build.
