#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fw_arsenal_save.h"
#include "fw_harness_upgrade.h"
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace fw031;
    namespace ar=arsenal;
    namespace h=harness_upgrade;
    using U=ar::Upgrade;
    std::array<std::uint8_t,platoon::allocation_size> committed{},preview{};
    std::array<std::uint8_t,equipment::allocation_size> soldier{};
    std::array<std::uint8_t,equipment::catalog_count*equipment::catalog_stride> catalog{};
    ar::write(committed.data(),ar::points_offset,250);
    preview=committed;
    assert(!ar::toggle(committed.data(),preview.data(),U::harness,true));
    ar::write(committed.data(),h::flag_offset,1);
    ar::write(committed.data(),platoon::upgrade_offset+204*4,1);
    preview=committed;
    assert(ar::toggle(committed.data(),preview.data(),U::harness,true));
    assert(ar::owns(preview.data(),U::harness)&&!ar::owns(committed.data(),U::harness));
    assert(ar::read<int>(preview.data(),ar::points_offset)==140);
    assert(ar::toggle(committed.data(),preview.data(),U::targeting,true));
    assert(ar::flags(preview.data())==3&&ar::read<int>(preview.data(),ar::points_offset)==50);
    assert(ar::toggle(committed.data(),preview.data(),U::targeting,true));
    assert(ar::flags(preview.data())==1&&ar::read<int>(preview.data(),ar::points_offset)==140);
    assert(ar::toggle(committed.data(),preview.data(),U::targeting,true));
    committed=preview;
    assert(!ar::toggle(committed.data(),preview.data(),U::harness,true));
    assert(!ar::toggle(committed.data(),preview.data(),U::targeting,true));
    assert(h::ammunition_capacity(13,5,10,true,true)==26);
    assert(h::ammunition_capacity(13,5,10,true,false)==20);
    assert(h::ammunition_capacity(7,5,5,true,true)==7);
    assert(h::ammunition_capacity(13,5,10,false,true)==13);
    assert(h::ammunition_capacity(ammo_capacity::maximum_per_weapon,5,10,true,true)==ammo_capacity::maximum_per_weapon);
    assert(!ar::valid_flags(committed.data(),4));
    assert(!ar::valid_flags(committed.data(),8));
    assert(!ar::valid_flags(committed.data(),16));
    assert(!ar::valid_flags(committed.data(),32));
    assert(!ar::valid_flags(nullptr,0));
    equipment::clear_loadout(soldier.data());
    h::write(soldier.data(),0x4c,-1);
    h::write(catalog.data(),108*equipment::catalog_stride+0x40,25.f);
    for(int i=0;i<equipment::device_count;++i) {
        equipment::clear_loadout(soldier.data());
        equipment::write_device(soldier.data(),i,203);
        auto stats=std::array<float,7>{100,100,100,100,100,100,0};
        h::add_armour(committed.data(),soldier.data(),catalog.data(),stats.data());
        assert(stats[6]==25.f&&std::fabs(stats[4]-120.f)<0.001f);
        h::write(soldier.data(),0x4c,108);
        h::add_armour(committed.data(),soldier.data(),catalog.data(),stats.data());
        assert(stats[6]==25.f&&std::fabs(stats[4]-120.f)<0.001f);
        h::write(soldier.data(),0x4c,-1);
        equipment::write_device(soldier.data(),i,205);
        ar::add_targeting_stats(committed.data(),soldier.data(),stats.data());
        assert(std::fabs(stats[1]-115.f)<0.001f&&ar::fire_range(committed.data(),soldier.data())==15);
        equipment::clear_loadout(soldier.data());
        assert(ar::fire_range(committed.data(),soldier.data())==0);
    }
    assert(std::strcmp(h::item_name(committed.data(),"native"),ar::harness_name)==0);
    char directory[MAX_PATH]{},temporary[MAX_PATH]{};
    assert(GetTempPathA(MAX_PATH,directory)>0);
    assert(GetTempFileNameA(directory,"fwa",0,temporary)!=0);
    const std::string path=temporary,backup=path+ar::backup_suffix;
    auto write_file=[&](const char* text) {
        HANDLE f=CreateFileA(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        assert(f!=INVALID_HANDLE_VALUE);
        DWORD written=0;
        const DWORD size=static_cast<DWORD>(std::strlen(text));
        assert(WriteFile(f,text,size,&written,nullptr)&&written==size&&CloseHandle(f));
        WritePrivateProfileStringA(nullptr,nullptr,nullptr,path.c_str());
    };
    write_file("[FWPlatoonV1]\nVersion=1\n");
    assert(ar::prepare_save(committed.data(),path.c_str()));
    assert(GetFileAttributesA(backup.c_str())!=INVALID_FILE_ATTRIBUTES);
    assert(ar::finish_load(preview.data(),path.c_str())&&ar::flags(preview.data())==0);
    write_file("[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=1\nFlags=3\n");
    assert(ar::finish_load(preview.data(),path.c_str())&&ar::flags(preview.data())==3);
    const auto before=preview;
    for(const char* malformed:{
        "[FWPlatoonV1]\nVersion=1\n[FWArsenalV2]\nVersion=2\nFlags=3\n",
        "[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=4\nFlags=3\n",
        "[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=1\nFlags=4\n",
        "[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=1\nFlags=03\n",
        "[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=1\n",
        "[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=1\nFlags=3\nOther=1\n"}) {
        write_file(malformed);
        assert(!ar::finish_load(preview.data(),path.c_str())&&preview==before);
        assert(!ar::prepare_save(preview.data(),path.c_str()));
    }
    write_file("[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=1\nFlags=3\n");
    ar::write(preview.data(),h::flag_offset,0);
    assert(!ar::finish_load(preview.data(),path.c_str()));
    assert(!ar::prepare_save(preview.data(),path.c_str()));
    // A committed prior technology is required, not just a temporary preview.
    preview=committed;
    ar::write(committed.data(),ar::points_offset,205);
    preview=committed;
    assert(!ar::toggle(committed.data(),preview.data(),U::fleet,true));
    ar::write(committed.data(),platoon::upgrade_offset+206*4,1);
    ar::write(committed.data(),platoon::modules_offset,10u);
    preview=committed;
    assert(ar::toggle(committed.data(),preview.data(),U::fleet,true));
    assert(ar::owns(preview.data(),U::fleet)&&!ar::owns(committed.data(),U::fleet));
    assert(ar::read<int>(preview.data(),ar::points_offset)==85);
    assert(ar::toggle(committed.data(),preview.data(),U::stabilization,true));
    assert(ar::flags(preview.data())==15&&ar::read<int>(preview.data(),ar::points_offset)==0);
    assert(ar::toggle(committed.data(),preview.data(),U::stabilization,true));
    assert(ar::flags(preview.data())==7&&ar::read<int>(preview.data(),ar::points_offset)==85);
    assert(ar::toggle(committed.data(),preview.data(),U::stabilization,true));
    committed=preview;
    assert(!ar::toggle(committed.data(),preview.data(),U::fleet,true));
    equipment::clear_loadout(soldier.data());
    assert(equipment::write_loadout(soldier.data(),0,190));
    assert(ar::stabilization_bonus(committed.data(),soldier.data(),190)==15);
    assert(ar::stabilization_bonus(committed.data(),soldier.data(),191)==0);
    assert(ar::stabilization_bonus(committed.data(),soldier.data(),26)==0);
    assert(equipment::write_loadout(soldier.data(),0,192));
    assert(ar::stabilization_bonus(committed.data(),soldier.data(),192)==15);
    write_file("[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=2\nFlags=15\n");
    assert(ar::finish_load(preview.data(),path.c_str())&&ar::cross_section_valid(preview.data(),ar::flags(preview.data())));
    assert(ar::prepare_save(preview.data(),path.c_str()));
    ar::write(preview.data(),platoon::modules_offset,0u);
    assert(!ar::cross_section_valid(preview.data(),ar::flags(preview.data())));
    assert(!ar::prepare_save(preview.data(),path.c_str()));
    preview=committed;
    ar::write(committed.data(),ar::points_offset,100);
    preview=committed;
    assert(ar::toggle(committed.data(),preview.data(),U::ammunition,true));
    assert(ar::flags(preview.data())==31&&ar::owns(preview.data(),U::ammunition));
    assert(ar::read<int>(preview.data(),ar::points_offset)==0);
    write_file("[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=3\nFlags=31\n");
    assert(ar::finish_load(preview.data(),path.c_str())&&ar::owns(preview.data(),U::ammunition));
    assert(ar::prepare_save(preview.data(),path.c_str()));
    write_file("[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=2\nFlags=31\n");
    assert(!ar::finish_load(preview.data(),path.c_str()));
    write_file("[FWPlatoonV1]\nVersion=1\n[FWArsenalV1]\nVersion=3\nFlags=16\n");
    assert(!ar::finish_load(preview.data(),path.c_str()));
    assert(DeleteFileA(path.c_str())&&DeleteFileA(backup.c_str()));
    std::cout<<"Arsenal Mk III: purchases, prerequisites, independent flags, stats, ammunition and Win32 save validation passed\n";
}
