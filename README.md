# Federation War

Federation War is a cumulative Windows mod for **Starship Troopers: Terran
Ascendancy running through Michael Malura's re-stta 0.3.1 rebuild**. It expands
the campaign platoon and equipment system, adds configurable personnel careers,
and improves the readability of the original interface.

**Public mod version: v0.1.1.** The mod version and the upstream re-stta version
are separate. This release uses re-stta **0.3.1**, pinned to
`86b09fb9666b5cdabc0cf05d503260a80d25c5e6`, with cumulative runtime revision
`de726a18d1116cc018129ae25178f0bac73b7eae`.

## Download and install

Download **FW-Updater.exe** from the [latest stable release](https://github.com/Dottorpelli/federation-war/releases/latest).
Choose your existing game installation, check the available version, review the
changes, and apply the update with the game closed. The updater downloads public
release assets; a GitHub account or access token is not required.

You need your own installed copy of the game and a working **re-stta 0.3.1
rebuild** installation first. Obtain upstream re-stta from
[Michael Malura's releases](https://github.com/maluramichael/re-stta/releases/tag/v0.3.1).
Federation War supplies matching `stta-re.dll` and `D3D.dll` files for that
installation. The separate `restta.exe` engine rewrite uses a different runtime.

For detailed installation, settings, backups and manual installation, read
[INSTALL.md](INSTALL.md). The complete package is also available as
`Federation-War-v0.1.1.zip` in the release. GitHub's automatic **Source code**
downloads contain source files rather than an installable game update.

The optional English updater ZIP bundles `FW-Updater.exe`, its instructions
and license notices for sharing. Keep those notices with redistributed copies.

## Included features

| Area | Delivered behavior |
| --- | --- |
| Four squads | Campaign deployment grows to 24 ordinary troopers and four specialists: six ordinary members and one specialist per squad. |
| Equipment | Four device slots alongside the two native weapon slots. Briefing assignment, mission controls, consumed indicators and save handling cover all four. |
| Campaign supplies | Designator and field-binocular families receive six units in campaign one and twelve from C2M1. Common consumable and harness quantities follow the campaign's native increases with expanded stock multipliers. |
| Careers | Fifteen visible grades within the original nine internal rank families, configurable bonuses and mission XP, custom rank devices, and extra medal rules. |
| Readable HUD | Configurable mission HUD scale, denser supported text, filtered interface art, and rank atlas tiles selected for their actual display size. |
| Briefing layout | Squad labels 1–4, a continuous side control, separate space for reserve/map/Xenograph and the deployment header, and complete four-device normal/selected frames. |
| Visual options | Optional runtime texture enhancement, bounded presentation-only model refinement and increased terrain detail preference. |
| Crowd handling | Bounds and allocation checks in known pressure-sensitive paths, with additional `FW CROWD` diagnostics. |

Native restrictions, item unlocks and mission scripting continue to apply.
Field Endurance artwork is included, but its medal rule remains reserved.
The original campaign assets stay in the player's installation.

## Stable releases

The **stable** channel selects published, non-prerelease `vX.Y.Z` releases from
this repository. `fw-stable.json` identifies the package, runtime revision,
package size and hashes. The updater verifies the release assets, the embedded
manifest and every installed payload file before applying changes.

v0.1.1 packages the already built and tested cumulative runtime package
without changing its bytes. The stable channel describes the distribution
policy; it does not mean that every mission, hardware configuration or campaign
save has completed interactive acceptance testing.

The earlier v0.1.0 candidate remained an unpublished draft after the Windows
publication gate caught a ZIP-path validation issue. v0.1.1 corrects the
maintainer publisher and its archive fixtures. The game runtime and standalone
updater executable are unchanged; see [RELEASE_NOTES.md](RELEASE_NOTES.md).

## Validation and known limits

The runtime was compiled for Windows x86 and passed all **27** test programs in
its build pipeline. These include native equipment hit testing, drag/drop and
assignment for all four briefing controls, plus mission targeting, cancellation
and consumption. The package's 109 manifest entries and both DLL hashes were
verified. See [RELEASE_NOTES.md](RELEASE_NOTES.md) for the scope of the checks.

The latest UI corrections have not been verified through an interactive game
session on the player's PC. The reported crowded Whiskey Outpost crash has not
been reproduced conclusively. The native **2,000-record unit pool** remains a
limit, and the stability checks do not remove it. Preserve `stta-re.log`,
`stta-d3d.log` and `btlog.log` immediately after a failure.

Expanded saves require this cumulative runtime or a compatible later version.
Restoring older DLLs alone does not convert an expanded campaign save. Keep the
matching earlier save/checkpoint when testing a rollback.

## Source, credits and permissions

The source bundle contains the complete cumulative mod overlay, tests,
configuration and artwork build inputs, together with a pinned upstream source
reference and reproducible build instructions. It contains no private repository
history. Start with [BUILDING.md](BUILDING.md) and [SOURCE.md](SOURCE.md).

**re-stta was developed by Michael Malura** — [malura.de](https://malura.de)
and [maluramichael/re-stta](https://github.com/maluramichael/re-stta).
Federation War is an independent modification maintained by Dottorpelli.
Source code is distributed under [Apache-2.0](LICENSE); retain [NOTICE](NOTICE).
Artwork provenance and its separate redistribution scope are documented in
[ARTWORK.md](ARTWORK.md).
The updater also includes Go runtime and standard-library components under
[GO-LICENSE.txt](GO-LICENSE.txt); the Go patent grant is retained in
[GO-PATENTS.txt](GO-PATENTS.txt). See [updater/PROVENANCE.md](updater/PROVENANCE.md)
for the updater's source history.

Starship Troopers: Terran Ascendancy, its original game data and trademarks
belong to their respective owners. Original executables, renderer images,
textures, models, audio, mission files and fonts are not distributed here.

Report Federation War issues in [this repository](https://github.com/Dottorpelli/federation-war/issues),
including the mod version, mission, settings, reproduction steps and relevant
logs. Review logs before posting personal paths or other information publicly.
