"""Author four original small HUD devices in the established navy/metal palette."""
from pathlib import Path
from PIL import Image, ImageDraw
import sys

out = Path(sys.argv[1]) / "FederationWar" / "modules"
out.mkdir(parents=True, exist_ok=True)
for name in ("reactive_armor", "powered_mobility", "emergency_trauma", "tactical_uplink"):
    im = Image.new("RGBA", (256, 256), (12, 21, 33, 255))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((12, 12, 243, 243), radius=18, fill=(26, 39, 51, 255),
                        outline=(116, 128, 132, 255), width=7)
    d.rounded_rectangle((22, 22, 233, 233), radius=12, outline=(58, 74, 81, 255), width=3)
    if name == "reactive_armor":
        points = [(52,65),(128,39),(204,65),(195,144),(166,189),(128,214),(90,189),(61,144)]
        d.polygon(points, fill=(109, 112, 94, 255), outline=(222, 209, 157, 255), width=7)
        d.polygon([(128,54),(189,76),(181,137),(155,178),(128,197)],
                  fill=(66,80,83,255))
        for y in (90,124,158):
            d.line((83,y,128,y+13,173,y), fill=(191,181,137,255), width=9)
    elif name == "powered_mobility":
        d.rounded_rectangle((65,45,190,211),radius=19,fill=(76,101,106,255),
                            outline=(176,205,202,255),width=7)
        d.rectangle((78,62,177,192),fill=(34,55,67,255))
        for y in (74,115,156):
            d.line((91,y+20,128,y,165,y+20),fill=(208,220,195,255),width=12)
        d.line((50,85,50,172),fill=(159,132,79,255),width=8)
        d.line((206,85,206,172),fill=(159,132,79,255),width=8)
    elif name == "emergency_trauma":
        d.rounded_rectangle((47,66,209,196),radius=18,fill=(73,88,92,255),outline=(172,190,192,255),width=7)
        d.rounded_rectangle((92,42,164,72),radius=8,outline=(172,190,192,255),width=6)
        d.rectangle((104,84,151,179),fill=(156,64,59,255))
        d.rectangle((80,108,175,155),fill=(156,64,59,255))
        d.line((61,183,195,183),fill=(213,190,134,255),width=5)
    else:
        d.rounded_rectangle((73,85,183,211),radius=12,fill=(73,88,92,255),outline=(172,190,192,255),width=7)
        d.rectangle((88,101,168,139),fill=(34,55,67,255),outline=(128,166,156,255),width=3)
        d.line((96,84,96,39),fill=(193,202,183,255),width=9)
        d.arc((111,28,194,111),206,320,fill=(201,213,181,255),width=8)
        d.arc((126,43,179,96),206,320,fill=(201,213,181,255),width=6)
        for y in (153,170,187): d.line((91,y,165,y),fill=(185,169,123,255),width=5)
    im = im.resize((128,128),Image.Resampling.LANCZOS)
    im.save(out / (name+".png"),optimize=True)
    data=b"P7\n128 128\n255\n"+im.tobytes()
    for suffix in ("","_l"):
        (out/(name+suffix+".ppm")).write_bytes(data)
    if im.getchannel("A").getextrema()!=(255,255) or len(im.tobytes())!=128*128*4:
        raise SystemExit("Invalid module portrait")
print("FW module art: 4 authored RGBA icons and 8 native P7 aliases")
