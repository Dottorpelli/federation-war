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

    for name in ("world_packet.h", "world_capture.h"):
        (root / "src/d3d/game" / name).write_bytes((here / name).read_bytes())
    # Query the real fixed-function state once per feature run. Independent
    # lines and runs following a line always take a new snapshot.
    for anchor in ("int __cdecl feature_flush_10009dc0(uint8_t* f, int draw) {",
                   "int __cdecl feature_flush_sorted_10009e30(uint8_t* f, int draw) {",
                   "void __cdecl feature_set_render_state_100093a0(uint8_t* f) {"):
        change(path, anchor, anchor + "\n    fw::modern::capture::recorder().dirty=true;")

    path = "src/d3d/game/d3d_00.cpp"
    anchor = '#include "legacy_scene.h"'
    change(path, anchor, anchor + """
void fw_forget_material(std::uintptr_t p) noexcept {
    fw::modern::capture::materials().forget(p);
}""")
    anchor = '    const HRESULT hr = vcall(at<void*>(display, 0x35c), 0x28, 0u, static_cast<void*>(nullptr), flags,'
    change(path, anchor, """    fw::modern::legacy::before_clear(display);
""" + anchor)
    change(path, 'fw::modern::legacy::clear(display,flags);',
           'fw::modern::legacy::clear(display,flags,at<uint32_t>(vp, 0x58));')

    for file in ("d3d_0e.cpp","d3d_10.cpp"):
        path = "src/d3d/game/" + file
        anchor = '#include "fw_visual_texture.h"'
        change(path, anchor, anchor + "\nvoid fw_forget_material(std::uintptr_t) noexcept;")
        old = 'fw031::texture_hd::after_upload(owner, entry);' if file=="d3d_0e.cpp" else 'fw031::texture_hd::before_release(w(entry, 8));'
        new = old + '\n    fw_forget_material(at(entry, 8));' if file=="d3d_0e.cpp" else 'fw_forget_material(w(entry, 8));\n        ' + old
        source = (root / path).read_text(encoding="utf-8")
        if source.count(old)!=2:
            raise RuntimeError(f"Unverified texture lifetime in {path}")
        patched = []
        for line in source.splitlines(keepends=True):
            if old in line:
                indent = line[:len(line) - len(line.lstrip())]
                line = indent + ("\n" + indent).join(x.strip() for x in new.splitlines()) + "\n"
            patched.append(line)
        change(path, source, "".join(patched))

    # Include the exact finish hook in the existing Windows ABI suite.
    path = "fw_ui_density_tests.cpp"
    change(path, '#include "fw_ui_density.h"', '#include "fw_ui_density.h"\n#include "raster.h"')
    change(path, "int main() {", """#if defined(_WIN32)
static void repeated_finish_test() {
    namespace g=fw::modern;
    std::array<unsigned,256> owner{};
    std::array<unsigned,16> batch{};
    g::stream::Vertex vertices[3]{};
    unsigned feature=1,unlocks=0;
    void* display=owner.data();
    void* b=batch.data();
    ui::field<void*>(display,0x35c)=display;
    ui::field<void*>(display,0x368)=display;
    ui::field<void*>(b,0x28)=b;
    ui::field<unsigned>(b,8)=32;
    ui::field<unsigned>(b,0xc)=ui::field<unsigned>(b,0x10)=3;
    ui::field<void*>(b,0x14)=vertices;
    auto& rec=g::capture::recorder();
    rec.begin(display);
    auto unlock=[&](void* v) {
        ++unlocks;
        ui::field<void*>(v,0x14)=nullptr;
        return 0;
    };
    CHECK(!g::raster::finish_batch(display,&feature,b,unlock));
    CHECK(!g::raster::finish_batch(display,&feature,b,unlock));
    CHECK(rec.active&&unlocks==1&&rec.reused==1&&rec.vertices.size()==3);
    CHECK(!rec.finished(display,b,b));
    ++ui::field<std::uint16_t>(b,0x24);
    CHECK(!rec.finished(display,&feature,b));
    ui::field<void*>(b,0x14)=vertices;
    CHECK(!g::raster::finish_batch(display,&feature,b,unlock));
    CHECK(rec.active&&unlocks==2&&rec.vertices.size()==6);
    rec.begin(display);
    CHECK(!rec.finished(display,&feature,b));
    rec.release();
    std::puts("G8.1 native batch rotation passed, including remap and frame isolation.");
}
#endif
int main() {
#if defined(_WIN32)
    repeated_finish_test();
#endif""")
