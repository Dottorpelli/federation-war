# Operation Hive Surge · v0.1.13

This package retains all 188 core files from the Windows run for G8.14 #162. The x64 D3D11 host, DLSS library and SDK terms come from the matching renderer artifact. The renderer credits identify the public release. The combined manifest covers 192 files, with four preserved configuration files. The updater keeps the historical transport identifier for compatibility. The upstream engine revision is re-stta 0.3.2.

The Windows build passed 63 native test programs, six upstream crowd tests, the software GPU reference and an installation, upgrade and rollback exercise. The profile test checks 100 reopens, 40 service ribbons, delayed hover events and 24,000 redraws with simulated host services. The AI tests include 1,000 acquisitions against 28 troopers.

At the largest swarm setting the game reserves 8 MiB more for animation events. The Win32 test delivered all 53,964 events under load. A separate looping-track test at 30, 60, 120, 144 and 240 fps did not reproduce a visual freeze. In-game verification is still needed. The game log records the animation pool size and missed events.

The animation sampler was checked with two channels, rewinds, missing tracks and invalid key indices.

The inventory regression suite includes 11,468 checks. Two independent slots with the same model retain separate selections and resupply capacity. The hive suite covers the campaign curve, the 128-member nest limit and protected encounters.

Updater 3.4.0 fetches release metadata over HTTPS from the configured public project. Each release from v0.1.13 uses the tagged release.json in addition to the stable descriptor. Package size, digests, the exact renderer and medal paths, both game DLLs and the save family must agree. Release data cannot define new installation paths, code to run or alternate feeds.

Interactive gameplay, framerate on physical GPUs and the behavior of individual campaign saves remain unverified for this release. Scripted placements can exceed the hive admission limit.

See [the exact build metadata](release.json), [the source list](source-inputs.json) and [build instructions](BUILDING.md).
