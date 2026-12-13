# Federation War version names

FW Updater 3.4.0 displays these names alongside the original release tag or
runtime commit. Existing tags and download filenames remain unchanged.

| Version | Name | Main changes | Installation source |
|---|---|---|---|
| v0.1.1 | Mobilization | Four squads, four equipment slots and expanded careers | Public release |
| v0.1.2 | Supply Lines | Increased ammunition and reliable briefing selection | Public release |
| v0.1.3 | Field Orders | Restored Stop command and mission keyboard orders | Public release |
| v0.1.5 / HD4K | Eagle Eye | Sharper menus, icons and rank badges for 4K | Public release or its exact local ZIP |
| 049d0bc / All Textures | Planetfall | Sharper world, unit, effect and briefing textures | Local ZIP |
| v0.1.6 / Sharp1440 | Clear Horizon | Full-resolution missions, sharper world textures and compact HUD | Public release or its exact local ZIP |
| 27c783f / Fine Detail | Federation Detail | Sharper briefing lettering, Federation badge and equipment miniatures | Local ZIP |
| a91eb2b / COMM-Harness | Fleet Command | Commander Fleet Commlink and 70-point Combat Harness Mk II | Local ZIP |
| v0.1.7 / 3845047 | Veteran Honors | Classic medal art, ten veteran awards, Fleet Commlink and Harness Mk II | Public release or its exact local ZIP |
| v0.1.8 / 303a646 | Arsenal & Doctrine | Research, modules, new medals | Reviewed local ZIP |
| v0.1.9 / 4ed5b65 | Operation Clear Sight | Profile tabs, medal tooltips and fullscreen pointer | Public release or its exact local ZIP |
| v0.1.14 / d295b9d | Operation Swarm Control | Smaller waves in Hell Razor and improved rendering for large battles | Public release, verify online before opening a local ZIP |
| v0.1.13 / 121cc63 | Operation Hive Surge | Independent equipment slots, faster physical nests | Public release or its exact local ZIP |
| v0.1.12 / 5bdf09f | Operation Service Record | re-stta 0.3.2, ribbons, Sky Marshal, larger swarms | Public release or its exact local ZIP |
| v0.1.11 / d77eefc | Operation Clear Horizon | Integrated D3D11 renderer, DLAA at QHD and engineer changes | Public release or its exact local ZIP |
| v0.1.10 / f523bc0 | Operation Steady View | Stable display through 4K and re-stta launch settings | Public release or its exact local ZIP |

Public releases are discovered from the project's published GitHub Releases.
Drafts, prereleases and non-version tags are excluded. Future published versions
appear automatically on startup. From v0.1.13 each selected release uses
the reviewed release.json at its own tag. The list uses the public release
title until verification resolves the exact build identity. Compatible new
builds need no change to the executable. A new layout or save family needs
an updater that understands it.

Planetfall, Federation Detail and Fleet Command are development candidates.
Their reviewed ZIP sizes, package hashes and manifest hashes are pinned in the
updater. Select the corresponding entry and open the cumulative ZIP already
downloaded to your computer. The updater does not require or read private
GitHub credentials, and does not publish these candidates.

The original HD4K and Sharp1440 ZIPs have the same identities as the public
Eagle Eye and Clear Horizon releases. They are aliases, not separate builds.

## Earlier versions and campaign saves

Selecting an older version replaces only the reviewed game-update payload.
The updater preserves current saves and takes a pre-installation save snapshot;
it does not translate campaign formats. Fleet Command adds `[FWCommV1]` and uses
the native Harness upgrade flag. Retain a compatible checkpoint from before
Fleet Command when returning to a build that does not implement these features.

Veteran Honors adds `[FWCareerV2]` for twenty expansion awards while retaining
a legacy projection of the first ten. Saving in an older runtime discards the
ten newer awards. Cumulative awards may be earned again after returning;
Stormbreaker requires another winning 50-kill sortie. Keep a Veteran Honors
campaign checkpoint before playing an older version. The updater recognizes
both save markers independently of the recorded installation version and
warns about the features an older selected runtime cannot preserve.

Unknown compatible local ZIPs are explicitly labeled as local packages. Their
manifest, paths, hashes and native DLL format are checked, but this does not
authenticate the publisher. A ZIP claiming a known catalog build must match the
reviewed archive exactly.

## Arsenal & Doctrine

v0.1.8 / 303a646 is pinned to the reviewed 185-file package. [FWCareerV3], [FWDoctrineV1], [FWArsenalV1] and [FWModulesV1] may not survive older runtimes. Updater 3.1.2 recognizes these markers and keeps the previous compatibility catalog.
