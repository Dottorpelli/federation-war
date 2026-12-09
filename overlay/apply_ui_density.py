"""Optional dense frontend/mission targets; native logical coordinates stay intact.

Only the existing display creation/release and final projected draw boundaries
are amended. No native simulation, projection, widget, mouse or batch ownership
routine is replaced. Exclusive flip-chain fullscreen keeps its native target.
"""
from pathlib import Path


def apply_ui_density(root, change):
    root = Path(root)
    here = Path(__file__).resolve().parent
    for name in ("fw_ui_density_rules.h", "fw_ui_density.h"):
        (root / "src/d3d/game" / name).write_text(
            (here / name).read_text(encoding="utf-8"), encoding="utf-8", newline="\n")

    def function(path, address, old, new):
        text = (root / path).read_text(encoding="utf-8")
        start = text.index(f"// FUNCTION: D3D 0x{address}\n")
        end = text.index(f"D3D_HOOK(0x{address},", start)
        body = text[start:end]
        if body.count(old) != 1:
            raise RuntimeError(f"Frontend density: expected exactly one anchor in {address}: {old[:90]!r}")
        change(path, body, body.replace(old, new, 1))

    for path in ("src/d3d/game/d3d_00.cpp", "src/d3d/game/d3d_04.cpp", "src/d3d/game/d3d_08.cpp"):
        change(path, '#include "../hook.h"', '#include "../hook.h"\n#include "fw_ui_density.h"')

    path = "src/d3d/game/d3d_00.cpp"
    anchor = "    if (!(flags & 0x100)) display_apply_mode_100033b0(display, cur);"
    function(path, "100033f0", anchor,
             "    fw031::ui_density::ModeRequest fw_frontend_mode(flags, cur[0], cur[1]);\n" + anchor)
    function(path, "10003620", "    uint8_t* display = display_of(obj);",
        "    uint8_t* display = display_of(obj);\n"
        "    if (!fw031::ui_density::ready_for_scene(display)) return -1;")
    for address in ("100032d0", "10003670"):
        function(path, address,
            "        vcall(at<void*>(display, 0x35c), 0x64, 3u, 0x1c4u, uptr(node + 8), 2u, 0u);",
            "        fw031::ui_density::draw_primitive(display, 3u, uptr(node + 8), 2u);")

    path = "src/d3d/game/d3d_04.cpp"
    anchor = "    texture_set_preload_100116c0()(1);\n    return 1;"
    function(path, "10007020", anchor,
        "    texture_set_preload_100116c0()(1);\n"
        "    // Optional raster-only upgrade after native setup, before features/textures/VBs exist.\n"
        "    RECT fw_client{};\n"
        "    GetClientRect(at<HWND>(ctx, 0x370), &fw_client);\n"
        "    const auto fw_output = g_box_active ? g_box : d3d::fit(fw_client.right, fw_client.bottom,\n"
        "        at(ctx, 0x3ac), at(ctx, 0x3b0));\n"
        "    fw031::ui_density::try_upgrade(ctx, g_box_active || at(ctx, 0x1a0) == 0, fw_output.w, fw_output.h);\n"
        "    return 1;")
    function(path, "10007560", "    purge_textures_100032d0()(obj);",
        "    purge_textures_100032d0()(obj);\n"
        "    fw031::ui_density::before_driver_release(ctx);")
    function(path, "10004110", "    if (at(ctx, 0x1ac) == 0) return 0;",
        "    if (at(ctx, 0x1ac) == 0) return 0;\n"
        "    if (!fw031::ui_density::begin_present(ctx)) return 0;")
    function(path, "10004110", "        SetRect(&src, 0, 0, at(mode, 4), at(mode, 8));",
        "        SetRect(&src, 0, 0, at(ctx, 0x3ac), at(ctx, 0x3b0));")
    function(path, "10004110", "        g_view = d3d::fit(client.right, client.bottom, src.right, src.bottom);",
        "        // Keep the published mouse/input rectangle based on the unchanged logical mode.\n"
        "        g_view = d3d::fit(client.right, client.bottom, at(mode, 4), at(mode, 8));")
    function(path, "10004110", "        clear_surfaces_10004430(ctx);\n        return 1;",
        "        fw031::ui_density::restore_depth(ctx);\n"
        "        clear_surfaces_10004430(ctx);\n        return 1;")
    function(path, "10004110", "    return hr >= 0 ? 1 : 0;",
        "    if (hr < 0 && fw031::ui_density::recover_present(ctx)) return 1;\n"
        "    return hr >= 0 ? 1 : 0;")

    path = "src/d3d/game/d3d_08.cpp"
    function(path, "10009950", "        vertex_buffer_unlock_100092e0(p32(old));",
        "        fw031::ui_density::finish_batch(at<uint8_t*>(at<uint8_t*>(node, 0x14), 0x3c), p32(old),\n"
        "                                         vertex_buffer_unlock_100092e0);")
    function(path, "10009b00", "    vertex_buffer_unlock_100092e0(at<void*>(node, 0x10));",
        "    fw031::ui_density::finish_batch(dev, at<void*>(node, 0x10), vertex_buffer_unlock_100092e0);")
    function(path, "10009b00",
        "        vfn<DrawIndexedVbFn>(d3ddev, 0x80)(d3ddev, 4, at<void*>(b, 0x28), 0, at<uint32_t>(b, 0xc), at<void*>(b, 0x2c),\n"
        "                                           at<uint32_t>(b, 0x20), 0);",
        "        fw031::ui_density::draw_indexed_batch(dev, b);")
    function(path, "10009c80",
        "        vfn<DrawPrimitiveFn>(d3ddev, 0x64)(d3ddev, 6, 0x1c4, node + 0x14, at<uint32_t>(node, 0xc), 0);",
        "        fw031::ui_density::draw_primitive(dev, 6u, node + 0x14, at<uint32_t>(node, 0xc));")
    function(path, "1000a450",
        "fw031::hud_detail::prepare_polygon(s, idx, verts, count, ntex)",
        "fw031::hud_detail::prepare_polygon(s, idx, verts, count, ntex,\n"
        "        fw031::ui_density::raster_scale(s).x, fw031::ui_density::raster_scale(s).y)")
    # line_emit is a private helper, not a separately hooked native function.
    change(path,
        "    return static_cast<uint32_t>(vfn<DrawPrimitiveFn>(d, 0x64)(d, 3, 0x1c4, v, 2, 0));",
        "    return static_cast<uint32_t>(fw031::ui_density::draw_primitive(s, 3u, v, 2u));")

    # Native DrawPrimitive/DrawIndexedPrimitiveVB submissions are exhausted by
    # these five sites. Fail the overlay if a new unhandled path is introduced.
    for filename in ("d3d_00.cpp", "d3d_08.cpp"):
        text = (root / "src/d3d/game" / filename).read_text(encoding="utf-8")
        if "vfn<DrawPrimitiveFn>(" in text or "vfn<DrawIndexedVbFn>(" in text:
            raise RuntimeError(f"Frontend density: unhandled native final draw in {filename}")
    (root / "fw_ui_density_tests.cpp").write_text(
        (here / "test_ui_density.cpp").read_text(encoding="utf-8"), encoding="utf-8", newline="\n")
    with (root / "CMakeLists.txt").open("a", encoding="utf-8", newline="\n") as file:
        file.write("\nadd_executable(fw_ui_density_tests fw_ui_density_tests.cpp)\n"
                   "target_include_directories(fw_ui_density_tests PRIVATE src/d3d/game src/d3d)\n"
                   "target_compile_features(fw_ui_density_tests PRIVATE cxx_std_20)\n"
                   "if(MSVC)\n    target_compile_options(fw_ui_density_tests PRIVATE /W4 /WX)\nendif()\n")
