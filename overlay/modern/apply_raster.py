"""Route projected mission vertices after apply_ui_density and apply_modern."""
from pathlib import Path


def apply_raster(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    (root / "src/d3d/game/raster.h").write_bytes((here / "raster.h").read_bytes())

    path = "src/d3d/game/d3d_08.cpp"
    anchor = '#include "legacy_scene.h"'
    change(path, anchor, anchor + '\n#include "raster.h"')
    # Rotating a VB can commit vertices well before the corresponding draw.
    # Both unlock sites have the owning feature at node+0x14.
    change(path, """        fw031::ui_density::finish_batch(at<uint8_t*>(at<uint8_t*>(node, 0x14), 0x3c), p32(old),
                                         vertex_buffer_unlock_100092e0);""",
           """        fw::modern::raster::finish_batch(at<uint8_t*>(at<uint8_t*>(node, 0x14), 0x3c),
                                         at<void*>(node, 0x14), p32(old), vertex_buffer_unlock_100092e0);""")
    change(path, "fw031::ui_density::finish_batch(dev, at<void*>(node, 0x10), vertex_buffer_unlock_100092e0);",
           """fw::modern::raster::finish_batch(dev, at<void*>(node, 0x14), at<void*>(node, 0x10),
                                      vertex_buffer_unlock_100092e0);""")
    change(path, "fw031::ui_density::draw_indexed_batch(dev, b);",
           "fw::modern::raster::draw_indexed_batch(dev, at<void*>(node, 0x14), b);")
    change(path, "fw031::ui_density::draw_primitive(dev, 6u, node + 0x14, at<uint32_t>(node, 0xc));",
           """fw::modern::raster::draw_primitive(dev, at<void*>(bucket, 0x14), 6u,
                                           node + 0x14, at<uint32_t>(node, 0xc));""")
    change(path, "fw031::ui_density::draw_primitive(s, 3u, v, 2u)",
           "fw::modern::raster::draw_primitive(s, nullptr, 3u, v, 2u)")
    text = (root / path).read_text(encoding="utf-8")
    for name in ("finish_batch", "draw_indexed_batch", "draw_primitive"):
        if f"fw031::ui_density::{name}(" in text:
            raise RuntimeError(f"Unrouted SceneHD call in d3d_08.cpp: {name}")
