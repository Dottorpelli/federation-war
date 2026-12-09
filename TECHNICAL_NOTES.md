# Technical changes and validation — v0.1.6

1440p mission rendering, source texture detail and retained gameplay fixes — 9 December 2026.

This cumulative release uses runtime revision `5f3b6256ac42742d7a07b189e405d20ddae2c95a` for the
**re-stta 0.3.1 rebuild**. The public game ZIP retains the exact bytes of its
successful Windows build. The upstream version remains 0.3.1.

## Sharper mission rendering and source reconstruction in v0.1.6

The accepted runtime is `5f3b6256ac42742d7a07b189e405d20ddae2c95a`, from Windows
run 48353773282, job 148481222954. Both the public runtime ZIP and matching
symbols ZIP preserve the accepted artifacts byte for byte. The public source
exports all 139 cumulative runtime inputs from that revision; its upstream pin
remains re-stta 0.3.1 commit `86b09fb9666b5cdabc0cf05d503260a80d25c5e6`.

### Display resolution and HUD

At a 2560×1440 output, launcher Auto can retain a 1280×720 logical scene.
`SceneHD=1` renders supported mission scenes into a larger target before the
native presentation step, reaching 2560×1440 in that case. Camera calculations,
logical view dimensions, selection and pointer coordinates remain native.
The target is bounded by an 8,294,400-pixel limit and 450% density, with native
fallback for unsupported presentation paths or resource failures. Depth,
viewport and render-target ownership use the same guarded lifecycle as the HD
front-end. A successful COM return alone is not used to infer the active target;
recovery verifies the actual target before permitting drawing or presentation.

The compact HUD defaults to 100%. With `Compact=1`, an older shipped 150% value
is interpreted as 100%; other explicit scale choices retain their meaning.
The detail pass reconstructs supported bitmap icons directly from their source,
with bounded colour ranges, alpha-aware samples and verified sprite-cell edges.
Native bitmap font items retain the earlier crisp path. The earlier 64 MiB HUD
detail budget is promoted to 128 MiB under the quality default, within the same
128 MiB hard limit. Settings files retain their `preserve` installation mode.

### World materials and geometry

The world-texture path now supports a 4× top level. Where an existing authored
2× master is available, its pixels form the exact middle level; the native lower
mips remain unchanged. The reconstruction preserves parent alpha and unused bits
in the supported packed pixel formats. Known effect cells are isolated during
filtering. Unverified effect atlases retain an exact available master at 2× or
the native image, avoiding guesses about sprite boundaries. The native texture
sampler remains unchanged. Size, device and memory pressure can fall back to 2×
or the original image, within the existing 256 MiB extra-texture budget.

The quality preset promotes earlier shipped defaults to texture scale 4,
two bounded curved-edge refinement passes and terrain detail 225%. The model
selector keeps detailed draw LODs to twice their native distance by scaling only
the render-distance input. The original LOD selection algorithm, model pose,
attachments, bounds and gameplay geometry remain intact. Terrain uses the
original height/grid data; it receives no invented height samples. Flat and
protected hard features are retained rather than indiscriminately tessellated.
`QualityPreset=0` uses the literal per-feature settings described in INSTALL.md.

### Validation scope

All 40 native Windows test programs passed for the accepted build with no
compiler warnings or errors. Selected graphics checks are recorded below;
the six crowd/equipment regressions and previous game-system tests remain.

| Graphics regression | Accepted Windows checks |
| --- | ---: |
| Front-end and mission target, viewport, input and rollback | 357,351 |
| HUD detail and cell/UV invariants | 3,164 |
| HUD icon surface and density paths | 1,430 |
| Rank atlas and logical geometry | 19,277 |
| Model geometry invariants | 15,183 |
| World texture reconstruction and native source paths | 22,810 |

The texture test includes 18 original source-loading scenarios and 21 new
quality scenarios. Additional local checks used original assets without
including those assets in the release: 4,582 world texture files were exercised
at 4×; the full eligible texture audit passed 829,246,549 invariant checks.
Geometry checks covered 322 original models and passed 610,758 invariants.
These are source/pixel/geometry checks, not a simultaneous GPU residency count
or a frame-rate benchmark. Resident CPU texture reconstruction for the complete
catalogue took about 114.7 seconds at the new quality versus 14.8 seconds for the
previous 2× path on the audit host; this measures preprocessing only. Runtime
loads and caches only requested resources within its budgets.

The owner subsequently accepted this exact runtime as visually excellent and
stable in their play session. Automated tests do not establish complete mission,
driver or 4K performance coverage. The assistant has not performed an independent
interactive Windows game test. Original game images, models, private inventories
and diagnostic screenshots are excluded from both the runtime and source ZIPs.

## Crowded-scene stability

### Nest-spawn placement

The placement of newly spawned bugs now copies only the vertical
coordinate required by the native position calculation. This corrects
an oversized local-vector transfer while retaining the same base
selection, random draws, horizontal coordinates and collision query.
Hive quotas, spawn timing and mission scripts keep their existing behavior.

### Render buffers and clipped geometry

Cached render buffers are now selected by both vertex and index capacity.
Terrain and models share the native free list but request different sizes;
the old acquisition path could return a smaller terrain allocation for a
larger model request. Smaller buffers remain owned and available for compatible
requests. The existing lock, cleanup and delayed-publication protections remain.

Clipped polygons now reserve the number of indices their triangle fans actually
emit: `3 * (vertex_count - 2)`. The previous guards reserved only `vertex_count`
indices. Five clipped vertices require nine indices, so six free index slots
are insufficient even when many vertex slots remain. Native vertex caching can
produce that combination. The native clipped writer and the shared batch helper
now check the full requirement before acquisition or flush/retry. Geometry,
triangulation, formats and native batch sizes are unchanged.

### Path-search capacity

The native path search could dereference a missing record when its finite pool
was exhausted, both at initialization and during expansion. It now restores the
open, closed and currently detached records through the existing list helpers,
invalidates stale graph-node generation tags, clears the goal reference and
returns the existing no-path result. The caller already accepts that result.
This avoids the invalid access while preserving successful-path costs,
heuristics and ordering. The normal 800-record search capacity is unchanged.

### Neighbour collection and hive pressure

The earlier neighbour-output bound is retained and now exercised directly by a
native x86 regression. The test covers original distance/filter behavior, hit
flags, full and zero capacities, packed lists in the 2,000 × 100 pointer arena,
and the final allocation boundary.

This release does not reduce enemy numbers, hive pressure or campaign waves.
The hive counter is not a total object limit: directly scripted actors, workers,
projectiles, effects and search records have different accounting. Proximity
reactivation can also fill a hive's available quota immediately. A visible
count of about 70 enemies therefore does not identify a particular pool limit.

Diagnostics prefixed `FW CROWD:` remain in `stta-re.log` and `stta-d3d.log`.
The new `path-search-pool-empty` marker reports the phase and search capacity.
Counters log their first four events and later powers of two to bound traffic.
The package's `CROWD-STABILITY.md` describes the source evidence and limitations.

## Equipment access after promotion

The extended career makes native officer families 7 and 8 (Major and Colonel)
reachable. Their original armor-eligibility rows were unused and empty. A native
promotion also clears the equipped suit, so these officers could lose access to
Power Armor in the briefing.

Only the armor-table lookup now aliases those two families to the highest native
lieutenant family, 6, when the extended career is enabled. Saved rank, experience,
title and promotion behavior remain unchanged. Other families and disabled-career
behavior retain their original table rows. Campaign unlocks, specialization,
sex-specific suits, weapon checks and combat-harness rules are preserved.

In C1M5, this restores the appropriate Command III suit; Command II and I still
require their later campaign stages. An already promoted officer uses the fix
when equipment selection is opened again, without restarting the campaign.

## Mission keyboard commands

The four-squad HUD relocated the per-soldier command masks. One equivalent
address expression in the native keyboard-order path still read the old
location, so an enabled order could be rejected before reaching its button.
The correction makes that reader use the same relocated mask as the native
writer and tooltip path. It preserves the original key bindings, button
activation, selection rules and simulation commands.

This path includes Stop and related mission-order shortcuts. Formation and
quick-selection events use separate branches. A dedicated regression extracts
the actual keyboard dispatch, HUD eligibility and Stop action branches and
executes them on Windows x86; its controlled engine endpoints do not replace
interactive playtesting.

## Briefing selection

Normal interface refreshes now retain the selected soldier. Previously, a
button's state-clearing message could be interpreted as a fresh click on its
portrait, returning selection to the lieutenant. The handler now responds to
the native activation message. Explicit portrait clicks and equipment changes
continue through their original native paths.

## More carried ammunition

Finite Terran weapons receive **30% more carried magazine capacity**, starting
from their native allowance. The result is rounded to the nearest whole
magazine, with half-magazine ties rounded upward:

| Native allowance | New allowance |
| ---: | ---: |
| 1 magazine | 1 magazine |
| 2 magazines | 3 magazines |
| 4 magazines | 5 magazines |
| 5 magazines | 7 magazines |
| 8 magazines | 10 magazines |
| 10 magazines | 13 magazines |

The rounded result means the percentage change for an individual weapon can
differ from exactly 30%. The original armor and combat-harness rules select the
starting allowance; their existing benefits and restrictions remain. Twin-gun
suits and weapons sharing an ammunition family keep their native accounting.

Deployment, ammunition HUD denominators and supply deficits use the same
capacity query. Rounds per magazine, damage, firing speed, reload behavior and
the cost of each native supply grant are unchanged. The original distinction
between loaded and reserve clips is retained, including the native ability to
refill the reserve while a magazine is loaded.

This change needs no new configuration file or updater. It does not replace
original weapon attributes, increase device charges or modify enemy weapons.
Reading an existing save does not refill or repeatedly multiply its current
ammunition. A fresh deployment or normal resupply uses the enlarged allowance.

## Retained cumulative features

- Four squads grow through the campaign to **24 ordinary troopers and four
  specialists**. Each squad supports six ordinary members and one specialist.
- **Four device slots** accompany the two native weapon slots. Briefing
  assignment, normal and gold frames, mission targeting/consumption, and save
  metadata cover the complete row.
- Campaign supplies expand with native progression, including six designators
  and field binoculars in campaign one and twelve from C2M1.
- Squad labels **1–4**, the continuous side control, and the briefing
  reserve/map/Xenograph layout retain the earlier corrections.
- Careers, fifteen visible grades, extra medal rules, authored rank/medal art,
  HUD scale/detail, optional visual enhancement, nest-pressure settings, and
  crowd-path checks and diagnostics remain included.

See [README.md](README.md) for the full overview and [INSTALL.md](INSTALL.md)
for settings, installation and save compatibility.

## Validation

Both DLLs built on Windows x86 under the existing `/W4 /WX` gate. All
**40 native test programs passed** in the matching runtime workflow.
The four crowd regressions execute extracted production code with controlled
engine/resource endpoints:

| Added test area | Passed checks |
| --- | ---: |
| Native neighbour collection and packed output bounds | 413,041 |
| Native render buffers, ownership and clipped index capacity | 4,888 |
| Native path-search exhaustion, cleanup and retry | 8,606 |
| Corrected native spawn position, random/collision contract and output bounds | 122,540 |

The spawn suite exercises only the corrected production function. It
covers the three native placement modes, terrain-query and fallback
paths, exact vertical-coordinate bits, random-draw counts and output
bounds, including repeated placement. These controlled checks do not
simulate a full mission.

The senior-officer suite passed **26,274 checks** on Windows x86.
It executes the actual armor gate, native catalog collector and promotion
reset. Its matrix covers all 15 visible grades, 18 suit variants, three
campaign stages, specialization, sex-specific models and disabled-career
behavior while checking that saved rank, XP and equipment remain unchanged.

Legacy neighbour/render comparisons use deliberately allocated guard storage;
the old path search uses a checked accessor that stops before a null access.
These demonstrate the specific old failure contracts without accessing memory
outside the fixtures. The renderer and neighbour programs require MSVC Win32.
Their engine and COM endpoints are controlled fixtures; the upstream suite
skips its unavailable DirectDraw device-loss scenario in this CI environment.
The path-search suite also has a separately reported portable pointer fixture;
it is not used as a substitute for the native Windows gate.

Earlier native regressions continue to cover briefing selection (1,508 checks),
ammunition rules (25), deployment/reload/HUD/supply (634), and mission keyboard
orders and Stop (7,597). Equipment suites exercise hit testing, drag/drop,
assignment, targeting, cancellation and consumption. Rendering tests include
100%, 150% and 200% HUD scales, nonzero origins and odd viewport dimensions.
The complete test target list is recorded in `release.json`.

The package retains **109 manifest entries**; the source bundle has
**139 cumulative runtime inputs**. English updater **3.0.1** recognises the exact
new rank-v6 paths while retaining rank-v5 compatibility and all preservation
rules. Its Windows suite has 17 tests; the publication workflow uses this real
package for installation, preservation, rejection and rollback checks, and
reproduces the independently built executable. Players must replace an older
3.0.0 updater manually before installing this update.

### Limits of the evidence

The initial logs were copied after the game had been restarted. A later
Royalty I report on the preceding private candidate described a freeze followed
by manual termination; those logs did not contain the stalled thread's stack.
Neither set of logs identifies the spawn-coordinate defect as the cause of
that particular freeze. Private diagnostic inputs are not distributed.

The owner accepted runtime 5f3b625 as visually excellent and stable in their
play session, and explicitly requested public release. `release.json` records this user-reported visual
acceptance separately from the automated Windows results. The assistant did
not independently play a mission or measure rendering performance on the
owner's machine; `interactive_gameplay_tested: false` preserves that distinction.
This acceptance does not establish coverage of every mission, configuration or
graphics driver.
The native **2,000-record unit pool remains a known limit** whose mandatory
mission-actor callers need a broader recovery contract. The separate shared
route-copy and command-pool boundaries are not certified as generally
recoverable either. These local fixes do not promise unlimited hordes.

Keep the three game logs immediately after a failure, before relaunching the
game. For a freeze, capture the actual game process's memory dump while it is
still unresponsive and before ending it. Record **INSTALLED BUILD** from the
updater; the update ZIP also contains `fw-update.json` with the package identity.

Field Endurance's medal rule remains reserved. Expanded saves require a
compatible expanded runtime.

## Release identities and source

The release supplies the cumulative package, stable descriptor, matching debug
symbols, public updater and corresponding source as separate assets.
`release.json` and `release-audit.json` identify the runtime package, DLLs and
symbols by exact SHA-256 and size. `SHA256SUMS.txt` covers the final asset set.
The source bundle includes the compatible updater source and public build tools.

The game ZIP and matching symbols retain the exact tested private-build
bytes. Its embedded technical documents preserve the candidate's build-time
investigation notes, including then-pending playtest or publication status. The release acceptance recorded above and
the public installation guide describe the subsequent stable publication.

This release retains the v0.1.2 briefing-selection/ammunition changes and the
v0.1.3 mission-shortcut correction. Each release has its own immutable source
tag and binary identities.

## Attribution

re-stta is developed by Michael Malura: [malura.de](https://malura.de),
[upstream project](https://github.com/maluramichael/re-stta).
Retain the Apache-2.0 license and NOTICE accompanying the release.
Federation War is an independent modification; original game data and
third-party trademarks remain with their respective owners.

## HD interface in v0.1.5

The accepted runtime is `edf556983ed42da58f70648ebc5b58ec6528d6d3`, built by
Windows run 48333195946, job 148407000833. The public runtime and matching
symbols ZIPs retain those exact artifact bytes. The cumulative source export
contains 134 runtime inputs, and the Windows validation runs all 40 native
programs. A successful asset-free run is separate from original-game playtesting.

The front-end keeps its 640x480 logical layout and input mapping, with an optional
independent render target capped at 450% density. At a 3840x2160 output, native
windowed/borderless integer fit uses 2560x1920; the native fullscreen letterbox
path can use 2880x2160. Exclusive flip-chain modes retain the native fallback.
Rank v6 adds larger atlas cells from the same fifteen accepted masters; the
585 legacy cells and the masters remain unchanged. Supported native font frames
use higher-density glyphs, while bitmap icons retain their source colours, alpha
and sprite boundaries. The native target and viewport remain available for
recovery. No original-game images or fonts are distributed.

FW Updater 3.0.1 adds only the exact fifteen grades and four suffixes of rank v6
to its existing v5 allowlist. It does not broaden access to other game paths.
The cumulative runtime still contains 109 manifest entries; settings designated
`preserve` keep that mode. The public publisher uses the same reviewed path
policy. The updater is a separate download and does not replace itself.
