"""HUD-only texture detail with independent surfaces, cell guards and scoped filtering."""
from pathlib import Path


def apply_hud_detail(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    for name in ("fw_hud_detail.h", "fw_hud_detail_rules.h", "fw_hud_detail_catalog.h", "fw_hud_scale_rules.h",
                 "fw_image_reconstruction.h", "fw_bitmap_font_precision.h", "fw_briefing_emblem.h"):
        (root / "src/d3d/game" / name).write_text(
            (here / name).read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    path = "src/d3d/game/d3d_08.cpp"
    change(path, '#include "../hook.h"', '#include "../hook.h"\n#include "fw_hud_detail.h"')

    def function(address, transform):
        text = (root / path).read_text(encoding="utf-8")
        start = text.index(f"// FUNCTION: D3D 0x{address}\n")
        end = text.index(f"D3D_HOOK(0x{address},", start)
        body = text[start:end]
        updated = transform(body)
        if body == updated:
            raise RuntimeError(f"HUD detail function anchor missing at {address}")
        change(path, body, updated)

    def node(body):
        anchor = "    do {\n        uint8_t* b = reinterpret_cast<uint8_t*>(p32(bn));"
        if body.count(anchor) != 1:
            raise RuntimeError("HUD detail native indexed batch anchor mismatch")
        return body.replace(anchor,
            "    fw031::hud_detail::DrawScope fw_detail_draw(dev, at<uint8_t*>(node, 0x14), entry,\n"
            "        (g_render_state()[0] & 0x40000) == 0);\n" + anchor, 1)
    function("10009b00", node)

    def fans(body):
        anchor = "        ++g_1003724c();"
        start = "    uint32_t* head = &at<uint32_t>(bucket, 0x18);"
        switch = "        if (t != tex && (g_render_state()[0] & 0x40000) == 0) {"
        if any(body.count(item) != 1 for item in (anchor, start, switch)):
            raise RuntimeError("HUD detail native fan batch anchor mismatch")
        body = body.replace(start,
            "    fw031::hud_detail::FanRun fw_run;\n"
            "    auto* const fw_feature = at<uint8_t*>(bucket, 0x14);\n"
            "    const bool fw_hud = fw031::hud_detail::is_hud_feature(dev, fw_feature);\n" + start, 1)
        body = body.replace(switch,
            "        if (fw_hud && (t != tex || (g_render_state()[0] & 0x40000))) fw_run.finish();\n" + switch, 1)
        return body.replace(anchor,
            "        if (fw_hud && (g_render_state()[0] & 0x40000) == 0)\n"
            "            fw_run.bind(dev, fw_feature, fw031::hud_detail::texture_entry(dev, t));\n" + anchor, 1)
    function("10009c80", fans)

    def physical(body):
        anchor = "    uint8_t* bucket = type_bucket(at<uint8_t*>(s, 0x164), idx);"
        if body.count(anchor) != 1:
            raise RuntimeError("HUD detail physical polygon anchor mismatch")
        body = body.replace(anchor,
            "    if (fw031::hud_detail::needs_native_upload(s, idx)) texture_slot_load_10010f40()(s, idx);\n"
            "    const auto fw_detail_uv = fw031::hud_detail::prepare_polygon(s, idx, verts, count, ntex);\n" + anchor, 1)
        anchor = "        at<uint32_t>(out, 0x1c) = at<uint32_t>(v, 0x18);"
        if body.count(anchor) != 1:
            raise RuntimeError("HUD detail physical UV anchor mismatch")
        return body.replace(anchor, anchor +
            "\n        fw_detail_uv.apply(at<float>(out, 0x18), at<float>(out, 0x1c));", 1)
    function("1000a450", physical)

    path = "src/d3d/game/d3d_10.cpp"
    change(path, '#include "../hook.h"', '#include "../hook.h"\n#include "fw_hud_detail.h"')
    for address in ("10010e40", "10011120"):
        text = (root / path).read_text(encoding="utf-8")
        start = text.index(f"// FUNCTION: D3D 0x{address}\n")
        end = text.index(f"D3D_HOOK(0x{address},", start)
        body = text[start:end]
        anchor = "fw031::texture_hd::before_release(w(entry, 8));"
        if body.count(anchor) != 1:
            raise RuntimeError(f"HUD detail release anchor mismatch at {address}")
        spaces = "            " if address == "10010e40" else "        "
        updated = body.replace(anchor, anchor + "\n" + spaces + "fw031::hud_detail::before_release(w(entry, 8));", 1)
        change(path, body, updated)
    for source, target in (("test_hud_detail.cpp", "fw_hud_detail_tests.cpp"),
                           ("test_hud_detail_catalog.cpp", "fw_hud_detail_catalog_tests.cpp"),
                           ("test_bitmap_font_precision.cpp", "fw_bitmap_font_precision_tests.cpp"),
                           ("test_briefing_precision.cpp", "fw_briefing_precision_tests.cpp"),
                           ("test_hud_icon_density.cpp", "fw_hud_icon_density_tests.cpp")):
        (root / target).write_text((here / source).read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8") as file:
        file.write("\nadd_executable(fw_hud_detail_tests fw_hud_detail_tests.cpp fw_hud_detail_catalog_tests.cpp "
                   "fw_bitmap_font_precision_tests.cpp fw_briefing_precision_tests.cpp)\n"
                   "target_include_directories(fw_hud_detail_tests PRIVATE src/d3d/game)\n"
                   "target_compile_features(fw_hud_detail_tests PRIVATE cxx_std_20)\n"
                   "if(MSVC)\n    target_compile_options(fw_hud_detail_tests PRIVATE /W4 /WX)\nendif()\n"
                   "add_executable(fw_hud_icon_density_tests fw_hud_icon_density_tests.cpp)\n"
                   "target_include_directories(fw_hud_icon_density_tests PRIVATE src/d3d/game)\n"
                   "target_compile_features(fw_hud_icon_density_tests PRIVATE cxx_std_20)\n"
                   "if(MSVC)\n    target_compile_options(fw_hud_icon_density_tests PRIVATE /W4 /WX)\nendif()\n")
