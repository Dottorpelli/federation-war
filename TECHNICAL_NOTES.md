# Operation Clear Horizon · v0.1.11

The Windows package combines G8.2 build 141 and its matching x64 host.
The 185 core files remain unchanged. The new manifest covers 189 files,
including the renderer, DLSS runtime, license and credits. The Win32 DLLs
and debug symbols come from the same build. The x64 host uses the
[DLSS SDK revision recorded here](https://github.com/NVIDIA/DLSS/tree/9981c6350dc58c0ce21f024fd65e31e851c31689).
The SDK code and binaries have separate terms.

The mission renderer consumes projected geometry, caches materials, and
reconstructs motion from camera history, depth and local image changes.
Individual animated objects still lack per-bone motion vectors.
Automatic mode requests native-resolution DLAA up to 4,096,000 pixels.
It can fall back to Quality, then native game rendering. The budget counts
18 samples over 12 ms within a 24-sample window, excluding material uploads.
The adaptive detail stage uses two radii before the native HUD.

The maintainer's QHD session with build 141 recorded 5,198 full-resolution
DLAA composites in 5,199 scenes after two startup windows. The mean reported
bridge time across complete groups of 240 frames was 6.40 ms. This measures
one session and excludes the rest of the game frame. WARP covers the QHD
raster, exact texel transfer, depth, motion and fallback without GPU inference.
No 4K hardware benchmark was performed.
