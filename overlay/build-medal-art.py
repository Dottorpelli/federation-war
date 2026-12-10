"""Package full-colour medal portraits from the committed lossless PNGs.
No palette, dithering, resampling, or colour quantization during packaging.
Legacy re-stta uses a P7 width/height/maxval header followed by raw RGBA.
"""
import hashlib, json, shutil, sys
from pathlib import Path
from PIL import Image

root=Path(__file__).resolve().parent
src=root/"artwork"/"hd"
dst=Path(sys.argv[1])/"FederationWar"/"medals"
dst.mkdir(parents=True,exist_ok=True)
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
for name in names:
    stem=name+"_hd"
    p=src/(stem+".png")
    if hashlib.sha256(p.read_bytes()).hexdigest()!=expected[p.name]:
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
print(f"FW medals: {len(names)} lossless HD PNGs and {2*len(names)} native P7 textures")
