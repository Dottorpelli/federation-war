"""Package full-colour medal portraits from the committed lossless PNGs.
Source PNG hashes are verified before assembly. Published portraits receive
one consistent navy matte; no palette quantization or global recolouring.
Legacy re-stta uses a P7 width/height/maxval header followed by raw RGBA.
"""
import hashlib, json, shutil, sys, tempfile
from importlib.machinery import SourceFileLoader
from pathlib import Path
from PIL import Image

root=Path(__file__).resolve().parent
src=root/"artwork"/"hd"
# Build the original artwork into a fresh staging directory first. Never
# silently overwrite the approved source art or use existing installed files.
output=Path(sys.argv[1])/"FederationWar"/"medals"/"classic-v3"
stage=tempfile.TemporaryDirectory(prefix="fw-medals-")
dst=Path(stage.name)
W,H=128,256
names=("00_SealOfReturn","01_FlintNeedle","02_WatchOrbit","03_CopperBreach",
       "04_BlackMeridian","05_BughouseI","06_KlendathuService","07_AssaultQualified",
       "08_FieldEndurance","09_SectionLeader","10_ArachnidReaper","11_ExterminationCross",
       "12_VeteranStar","13_MasterOfArms","14_LivingLegend","15_IronVanguard",
       "16_CampaignLaureate","17_Stormbreaker","18_SteelGuardian","19_FederationParagon")
expected=json.loads((src/"sha256.json").read_text(encoding="utf-8"))
if set(expected)!={name+"_hd.png" for name in names}:
    raise ValueError("Unexpected hash manifest entries")
if {p.name for p in src.glob("*.png")}!=set(expected):
    raise ValueError("Incomplete or unexpected PNG set")
# Pin the separate command portrait without changing the historical manifest.
command_src=root/"artwork"/"command"
command_name="31_SkyMarshalCommendation"
command_sha256="2d71fd13fab70fe122386ef2aaa209b94a1861799890a0315e414154286b534a"
if {p.name for p in command_src.glob("*.png")}!={command_name+"_hd.png"}:
    raise ValueError("Missing or unexpected command medal art")
portraits=[(name,src,expected[name+"_hd.png"]) for name in names]
portraits.append((command_name,command_src,command_sha256))
for name,folder,digest in portraits:
    stem=name+"_hd"
    p=folder/(stem+".png")
    if hashlib.sha256(p.read_bytes()).hexdigest()!=digest:
        raise ValueError(f"{name}: source SHA256 mismatch")
    with Image.open(p) as im:
        im.load()
        if im.size!=(W,H) or im.mode!="RGBA":
            raise ValueError(f"{name}: expected RGBA 128x256, got {im.mode} {im.size}")
        if im.getchannel("A").getextrema()!=(255,255):
            raise ValueError(f"{name}: non-opaque slot background")
        colours=len(set(im.getdata()))
        if colours<2048:
            raise ValueError(f"{name}: possible quantization, only {colours} colors")
        rgba=im.tobytes()
        pixels=im.load()
        ys=[y for y in range(H) if any(pixels[x,y]!=pixels[0,y] for x in range(1,W-1))]
        if not ys or min(ys)>12 or max(ys)<218:
            raise ValueError(f"{name}: artwork does not fill vertical slot")
    image=b"P7\n128 256\n255\n"+rgba
    if len(image)!=131087:
        raise ValueError(f"{name}: invalid P7 byte count")
    for suffix in ("","_l"):
        (dst/(stem+suffix+".ppm")).write_bytes(image)
    shutil.copyfile(p,dst/p.name)
    print(f"{name}: verified SHA256, 128x256 RGBA, {colours} distinct colours, bounds y={min(ys)}..{max(ys)}")
# Historical medal IDs 0–7 always use the installed original game atlas.
# Do not generate, package or normalize any replacement for those eight.
# Veteran Honors III: fully packaged eleven additional portraits, not just
# renderer identifiers. This runs in both CI pre-build validation and packaging.
from build_next_medals import build as build_next
extra=build_next(src,dst)
if len(extra)!=11:
    raise ValueError("Incomplete veteran/support medal art")
if len(set(extra))!=11 or set(extra)&set(names) or command_name in extra:
    raise ValueError("Duplicate veteran medal artwork")
for name in extra:
    file=dst/(name+"_hd.png")
    with Image.open(file) as im:
        im.load()
        if im.size!=(W,H) or im.mode!="RGBA" or im.getchannel("A").getextrema()!=(255,255):
            raise ValueError(f"{name}: invalid RGBA portrait")
        if len(set(im.getdata()))<2048:
            raise ValueError(f"{name}: portrait quantized unexpectedly")
    for suffix in ("","_l"):
        path=dst/(name+"_hd"+suffix+".ppm")
        if len(path.read_bytes())!=131087:
            raise ValueError(f"{name}: invalid P7 texture")
if len(list(dst.glob("*.png")))!=32 or len(list(dst.glob("*.ppm")))!=64:
    raise ValueError("Expected 32 expansion medal portraits and 64 native textures")
normalizer=SourceFileLoader("fw_medal_matte",str(root/"normalize-medal-background.py")).load_module()
normalizer.publish(dst,output,names+tuple(extra)+(command_name,))
stage.cleanup()
print("FW medals: 32 expansion HD PNGs and 64 native P7 textures; identical opaque navy matte; 8 original atlas medals untouched")
