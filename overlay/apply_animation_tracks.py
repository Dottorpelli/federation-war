"""Guard the native SPW animation sampler at the model and key table boundaries."""
from pathlib import Path


def apply_animation_tracks(root: Path, change) -> None:
    here = Path(__file__).resolve().parent
    a = 'src/re/game/text_53.cpp'
    b = 'src/re/game/text_54.cpp'
    (root / 'src/re/game/fw_animation_tracks.h').write_bytes((here / 'fw_animation_tracks.h').read_bytes())
    for path in (a, b):
        change(path, '#include "re.h"', '#include "re.h"\n#include "fw_animation_tracks.h"')

    # Use the byte length read from the model file, independent of any
    # track in the model. The same type slot can serve many missions.
    change(a, '                            sub_5340e0(obj, type, mem, g_dat_5bc1d4, a4);',
           '''                            fw_tracks::remember(i, mem, static_cast<uint32_t>(size));
                            sub_5340e0(obj, type, mem, g_dat_5bc1d4, a4);''')
    change(a, '    return heap_free(at<void*>(spw, i * 0x60 + 0x5c));',
           '''    fw_tracks::forget(static_cast<unsigned>(i));
    return heap_free(at<void*>(spw, i * 0x60 + 0x5c));''')
    for signature in ('void* __cdecl heap_pools_init() {', 'void* __cdecl spw_types_recreate_532c90() {'):
        change(a, signature, signature + '\n    fw_tracks::clear_models();')

    # The position and rotation lookups use separate packed indices. Retain
    # exact element counts without including the size prefix or heap padding.
    change(a, 'void* __cdecl file_load_sized_534780(const char* path) {',
           '''static void* fw_track_file(const char* path, uint32_t& bytes) {
    bytes = 0;''')
    change(a, '''        if (crt_fread(&size, 4, 1, f) != 0) {
            buf = heap_alloc(g_main_heap, size - 4);''',
           '''        if (crt_fread(&size, 4, 1, f) != 0 && size > 4) {
            bytes = static_cast<uint32_t>(size - 4);
            buf = heap_alloc(g_main_heap, size - 4);''')
    change(a, 'RE_HOOK(0x534780,', '''void* __cdecl file_load_sized_534780(const char* path) {
    uint32_t ignored;
    return fw_track_file(path, ignored);
}
RE_HOOK(0x534780,''')
    for var, name, stride in [('g_dat_5bc1cc','positions',12), ('g_dat_5bc1d0','rotations',24)]:
        change(a, f'        void* b = file_load_sized_534780(path);\n        {var} = b;',
               f'''        uint32_t bytes;
        void* b = fw_track_file(path, bytes);
        fw_tracks::{name} = b ? bytes / {stride}u : 0u;
        {var} = b;''')
        change(a, f'    int r = reinterpret_cast<int>({var});',
               f'    fw_tracks::{name} = 0;\n    int r = reinterpret_cast<int>({var});')

    # Guard the writer too. The native entry setter rejects missing slots
    # but the following flag/speed write used to run even for a missing slot.
    def extract(path, address):
        src = (root / path).read_text(encoding="utf-8")
        start = src.index('// FUNCTION: STTA 0x' + address + '\n')
        return src[start:src.index('\nRE_HOOK(0x' + address + ',', start)]

    setter = extract(b, '5405b0')
    change(b, setter, setter.replace('    if (!p) return 0;', '''    if (!p || !g_spw_types || !at<void*>(p, 0xe0) || idx < 0) return 0;
    const auto type_id = at<uint32_t>(p, 0x14);
    if (type_id >= fw_tracks::type_count ||
        static_cast<uint32_t>(idx) >= at<uint32_t>(g_spw_types + type_id * 0x60, 0x1c)) return 0;'''))

    sample = extract(a, '53f5d0')
    out = sample[:sample.index('    uint8_t* const type')] + r'''    if (!obj || !bone || !g_spw_types) return 0;
    const u32 id = at<u32>(obj, 0x14);
    if (id >= fw_tracks::type_count) return 0;
    uint8_t* const type = g_spw_types + id * 0x60;
    const auto warn = [&](const char* reason, u32 channel, u32 count) {
        static unsigned reports = 0;
        if (++reports <= 8 || (reports & (reports - 1)) == 0)
            re::log("FW animation: track skipped reason=%s model=%.20s type=%u part=%u slot=%u keys=%u total=%u\n",
                    reason, reinterpret_cast<const char*>(type + 8), id, bone[0], channel, count, reports);
    };
    const u32 parts_count = at<u32>(type, 0x24);
    const u32 channels = at<u32>(type, 0x1c);
    const bool packed = at<int>(type, 0x30) != 0;
    const auto block = fw_tracks::models[id];
    auto* const sections = at<uint8_t*>(type, 0x28);
    auto* const groups = at<uint8_t*>(type, 0x2c);
    if (bone[0] >= parts_count || !sections ||
        (packed && (!g_anim_table || !(g_anim_table[id * 0xb4 + 0xa4] & 1) ||
         block.begin != reinterpret_cast<uintptr_t>(at<void*>(type, 0x5c)) ||
         !block.contains(sections, 1, 0x10)))) {
        warn("model", bone[1], 0);
        return 0;
    }
    const float scale = at<float>(type, 0x58);
    uint8_t* const parts = at<uint8_t*>(sections, 0xc);
    if (!parts || (packed && !block.group(groups, channels, sections, at<u32>(type, 0x20), parts, parts_count)) ||
        (!packed && bone[0] >= at<u32>(sections, 0))) {
        warn("parts", bone[1], 0);
        return 0;
    }
''' + sample[sample.index('    if (parts['):sample.index('        uint8_t* const ch =')]
    out = out.replace('    u32 last =', '    bool rejected = false;\n    u32 last =')
    out += r'''        auto reject = [&](const char* reason, u32 count) {
            rejected = true;
            warn(reason, idx, count);
        };
        auto* const slots = at<uint8_t*>(obj, 0xe0);
        if (!slots || !groups || idx >= channels) { reject("slot", 0); continue; }
        uint8_t* const ch = slots + idx * 0x14;
        if (!(ch[0x10] & 1)) continue;
        const float time = at<float>(ch, 8);
        auto** const references = at<uint8_t**>(ch, 4);
        if (!references || !*references || *references != groups + idx * 0x24) {
            reject("group", 0);
            continue;
        }
        auto* const pairs = at<uint8_t*>(*references, 0x20);
        if (!pairs || (packed ? !block.contains(pairs, parts_count, 8)
                              : !fw_tracks::allocation(g_main_heap, pairs, at<u32>(sections, 0), 8))) {
            reject("map", 0);
            continue;
        }
        const u32* const track = reinterpret_cast<const u32*>(pairs + bone[0] * 8);
        const u32 count = track[0];
        if (!count) { *cur = 0; continue; }
        const u32* const keys = reinterpret_cast<const u32*>(static_cast<uintptr_t>(track[1]));
        if (packed) {
            auto* const end = idx + 1 < channels ? at<uint8_t*>(groups + (idx + 1) * 0x24, 0x20) : sections;
            if (!block.track(pairs, parts_count, end, sections, keys, count)) {
                reject("keys", count);
                continue;
            }
        } else if (!fw_tracks::allocation(g_main_heap, keys, count, 0x24)) {
            reject("dynamic", count);
            continue;
        }
        u32 next = 0;
        if (!g_dat_5bc1cc || !g_dat_5bc1d0 ||
            !fw_tracks::segment(keys, count, time, *cur, next,
                               [](u32 word) { return rot_key_w161(word)[4]; })) {
            reject("sample", count);
            continue;
        }
        last = idx;
        const float* const rk = rot_key_w161(keys[*cur]);
        const float* const pk = pos_key_w161(keys[*cur]);
        if (next != *cur) {
            const float* const rn = rot_key_w161(keys[next]);
            const float* const pn = pos_key_w161(keys[next]);
'''
    # Preserve the native x87 interpolation, quaternion and additive path.
    body = sample[sample.index('                const float t = x87_sub_mul_w161'):sample.index('                continue;\n            }\n        }\n        memcpy(rot')]
    out += ''.join(line[4:] for line in body.splitlines(True)) + '            continue;\n        }\n'
    out += sample[sample.index('        memcpy(rot, rk, 0x10);'):]
    out = out.replace('    if (!add) return 2;', '    if (!add || (rejected && last == 0xffffffffu)) return 2;')
    change(a, sample, out)

    # Reuse the Win32 animation test target. Compile the actual callback,
    # including both key decoders and the writer, against synthetic models.
    src = (root / a).read_text(encoding='utf-8')
    begin = src.index('const float* rot_key_w161(u32 packed)')
    helpers = src[begin:src.index('\n}  // namespace', begin)]
    code = [helpers, extract(a,'53f5d0'), extract(b,'5403f0'), extract(b,'5405b0')]
    (root / 'fw_tracks_extract.h').write_text('\n'.join(code) + '\n', encoding='utf-8')
    (root / 'test_animation_tracks.h').write_bytes((here / 'test_animation_tracks.h').read_bytes())
    change('fw_hive_pressure_tests.cpp', '#include "heap.h"', '#include "heap.h"\n#include "test_animation_tracks.h"')
    change('fw_hive_pressure_tests.cpp', '    if (!fw_anim_fixture::run(0,false) ||',
           '    if (!fw_track_fixture::run()) return 42;\n    if (!fw_anim_fixture::run(0,false) ||')
