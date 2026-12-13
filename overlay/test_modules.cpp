#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fw_modules_save.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    using namespace fw031;
    namespace m=modules;
    using K=m::Kind;
    static_assert(sizeof(void*)==4);
    std::array<std::uint8_t,platoon::allocation_size> owner{},preview{};
    std::array<std::array<std::uint8_t,equipment::allocation_size>,8> soldiers{};
    for(int i=0;i<8;++i) {
        auto* s=soldiers[static_cast<std::size_t>(i)].data();
        s[0]='A';equipment::clear_loadout(s);equipment::write_word(s,0x84,22);
        equipment::write_word(s,0x48,122);
        equipment::write_word(s,0x4c,0xffffffffu);
        equipment::write_word(s,0x50,0xffffffffu);
        arsenal::write(owner.data(),platoon::slot_offset(36+i),static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(s)));
    }
    arsenal::write(owner.data(),arsenal::points_offset,200);
    preview=owner;
    assert(!m::toggle(owner.data(),preview.data(),K::armour,true));
    for(auto k:{K::armour,K::mobility})
        arsenal::write(owner.data(),platoon::upgrade_offset+4*m::prerequisite_type(k),1);
    preview=owner;
    assert(m::toggle(owner.data(),preview.data(),K::armour,true));
    assert(m::toggle(owner.data(),preview.data(),K::mobility,true));
    assert(m::flags(preview.data())==3&&arsenal::read<int>(preview.data(),arsenal::points_offset)==55);
    assert(m::toggle(owner.data(),preview.data(),K::mobility,true));
    assert(arsenal::read<int>(preview.data(),arsenal::points_offset)==120);
    assert(m::toggle(owner.data(),preview.data(),K::mobility,true));
    owner=preview;
    assert(!m::toggle(owner.data(),preview.data(),K::armour,true));
    auto* a=soldiers[0].data();
    for(int i=0;i<6;++i) assert(m::assign(owner.data(),soldiers[static_cast<std::size_t>(i)].data(),i%4,K::armour));
    assert(m::count(owner.data(),K::armour)==6);
    assert(!m::assign(owner.data(),soldiers[6].data(),0,K::armour));
    assert(!m::assign(owner.data(),a,1,K::armour));
    assert(m::assign(owner.data(),a,1,K::mobility));
    assert(equipment::first_free_device(a)==2);
    assert(m::validate_roster(owner.data()));
    assert(equipment::read_device(a,0)==-1&&equipment::read_device(a,1)==-1);
    float stats[7]={100,100,100,100,100,100,50};
    m::add_stats(owner.data(),a,stats);
    assert(std::fabs(stats[4]-125.f)<0.001f&&std::fabs(stats[6]-65.f)<0.001f);
    equipment::write_device(a,0,203);
    assert(!m::equipped(owner.data(),a,K::armour)&&m::count(owner.data(),K::armour)==5);
    assert(m::assign(owner.data(),soldiers[6].data(),3,K::armour));
    equipment::write_word(soldiers[7].data(),0x48,120);
    assert(!m::assign(owner.data(),soldiers[7].data(),0,K::mobility));
    assert(m::valid_word(3)&&m::valid_word(4)&&!m::valid_word(5)&&!m::valid_word(9)&&!m::valid_word(4096));
    assert(!m::valid_legacy_word(3)&&m::migrate_legacy_word(32)==128);
    equipment::clear_loadout(a);
    assert(m::word(a)==0);
    assert(m::assign(owner.data(),a,2,K::mobility));
    assert(m::validate_roster(owner.data()));
    auto save_text=[&](unsigned flags) {
        std::string s="[FWPlatoonV1]\nVersion=1\n[FWModulesV1]\nVersion=1\nFlags="+std::to_string(flags)+"\n";
        for(int i=0;i<platoon::total_count;++i) {
            char hex[3]{};
            unsigned legacy=0,w=m::saved_word(m::soldier_at(owner.data(),i));
            for(int j=0;j<equipment::device_count;++j) legacy|=m::at(w,j)<<(2*j);
            std::snprintf(hex,sizeof(hex),"%02X",legacy);
            s+="Unit"+std::to_string(i)+"="+hex+"\n";
        }
        return s;
    };
    char directory[MAX_PATH]{},temporary[MAX_PATH]{};
    assert(GetTempPathA(MAX_PATH,directory)>0&&GetTempFileNameA(directory,"fwm",0,temporary)!=0);
    const std::string path=temporary,backup=path+m::backup_suffix;
    auto write_file=[&](const std::string& data) {
        HANDLE f=CreateFileA(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        assert(f!=INVALID_HANDLE_VALUE);
        DWORD written=0,size=static_cast<DWORD>(data.size());
        assert(WriteFile(f,data.data(),size,&written,nullptr)&&written==size&&CloseHandle(f));
        WritePrivateProfileStringA(nullptr,nullptr,nullptr,path.c_str());
    };
    const auto saved=save_text(3);
    write_file("[FWPlatoonV1]\nVersion=1\n");
    assert(m::prepare_save(owner.data(),path.c_str()));
    assert(GetFileAttributesA(backup.c_str())!=INVALID_FILE_ATTRIBUTES);
    assert(m::finish_load(owner.data(),path.c_str())&&m::flags(owner.data())==0&&m::word(a)==0);
    write_file(saved);
    assert(m::finish_load(owner.data(),path.c_str())&&m::flags(owner.data())==3);
    assert(m::equipped(owner.data(),a,K::mobility)&&m::count(owner.data(),K::armour)==6);
    assert(m::prepare_save(owner.data(),path.c_str()));
    const auto before=soldiers;
    auto invalid=saved;invalid.replace(invalid.find("Flags=3"),7,"Flags=1");
    write_file(invalid);
    assert(!m::finish_load(owner.data(),path.c_str())&&soldiers==before);
    invalid=saved;invalid.replace(invalid.find("Unit0=00"),8,"Unit0=03");
    write_file(invalid);
    assert(!m::finish_load(owner.data(),path.c_str())&&soldiers==before);
    write_file(saved+"Unknown=1\n");
    assert(!m::finish_load(owner.data(),path.c_str())&&soldiers==before);
    write_file(saved);
    equipment::write_word(a,equipment::comm_offset,3);
    const auto conflict=soldiers;
    assert(!m::finish_load(owner.data(),path.c_str())&&soldiers==conflict);
    equipment::write_word(a,equipment::comm_offset,0);
    assert(m::finish_load(owner.data(),path.c_str())&&m::word(a)==128);
    // A previous portrait-based eligibility mistake cannot block the
    // rest of an otherwise valid save or lose the purchased technology.
    equipment::write_word(a,0x48,120);
    assert(m::finish_load(owner.data(),path.c_str())&&m::word(a)==0&&m::flags(owner.data())==3);
    equipment::write_word(a,0x48,122);
    assert(m::finish_load(owner.data(),path.c_str())&&m::word(a)==128);
    // Trauma is a separate technology on the already committed armour row.
    arsenal::write(owner.data(),arsenal::points_offset,100);
    preview=owner;
    assert(m::upgrade_for_button(0x2e,owner.data())==K::trauma);
    assert(m::toggle(owner.data(),preview.data(),K::trauma,true));
    assert(m::owns(preview.data(),K::trauma)&&m::flags(preview.data())==7);
    owner=preview;
    assert(m::assign(owner.data(),a,0,K::trauma));
    assert(m::word(a)==131);
    assert(m::activate_trauma(owner.data(),a,100.f,30.f,100.f)==30.f);
    assert(!equipment::trauma_used(a));
    assert(m::activate_trauma(owner.data(),a,30.f,0.f,100.f)==0.f);
    assert(!equipment::trauma_used(a));
    assert(std::fabs(m::activate_trauma(owner.data(),a,30.f,25.f,100.f)-60.f)<0.001f);
    assert(equipment::trauma_used(a)&&m::saved_word(a)==131);
    assert(m::activate_trauma(owner.data(),a,30.f,10.f,100.f)==10.f);
    equipment::clear_device_usage(a);
    assert(equipment::trauma_used(a)); // native mid-mission device reset is not a new sortie
    equipment::reset_trauma(a);
    assert(!equipment::trauma_used(a));
    assert(std::fabs(m::activate_trauma(owner.data(),a,25.f,10.f,100.f)-45.f)<0.001f);
    std::string v2="[FWPlatoonV1]\nVersion=1\n[FWModulesV1]\nVersion=2\nFlags=7\n";
    for(int i=0;i<platoon::total_count;++i) {
        char hex[4]{};
        std::snprintf(hex,sizeof(hex),"%03X",m::saved_word(m::soldier_at(owner.data(),i)));
        v2+="Unit"+std::to_string(i)+"="+hex+"\n";
    }
    write_file(v2);
    assert(m::finish_load(owner.data(),path.c_str())&&m::equipped(owner.data(),a,K::trauma));
    assert(!equipment::trauma_used(a)&&m::word(a)==131);
    assert(m::prepare_save(owner.data(),path.c_str()));
    auto broken=v2;broken.replace(broken.find("Flags=7"),7,"Flags=4");
    write_file(broken);
    assert(!m::finish_load(owner.data(),path.c_str()));
    equipment::write_device(a,0,208);
    assert(!m::equipped(owner.data(),a,K::trauma)&&!equipment::trauma_used(a));
    // The fourth device uses the existing 3-bit slot layout. V3 is explicitly
    // separate from the old parser's V1/V2 flags and slot semantics.
    arsenal::write(owner.data(),arsenal::points_offset,95);
    preview=owner;
    assert(m::upgrade_for_button(0x2d,owner.data())==K::uplink);
    assert(m::toggle(owner.data(),preview.data(),K::uplink,true));
    owner=preview;
    assert(m::flags(owner.data())==15&&m::owns(owner.data(),K::uplink));
    assert(!m::assign(owner.data(),a,0,K::uplink));
    for(int i=0;i<5;++i) equipment::write_word(soldiers[static_cast<std::size_t>(i)].data(),0x54,3);
    for(int i=0;i<4;++i)
        assert(m::assign(owner.data(),soldiers[static_cast<std::size_t>(i)].data(),1,K::uplink));
    assert(m::count(owner.data(),K::uplink)==4&&!m::assign(owner.data(),soldiers[4].data(),1,K::uplink));
    std::string v3="[FWPlatoonV1]\nVersion=1\n[FWModulesV1]\nVersion=3\nFlags=15\n";
    for(int i=0;i<platoon::total_count;++i) {
        char hex[4]{};
        std::snprintf(hex,sizeof(hex),"%03X",m::saved_word(m::soldier_at(owner.data(),i)));
        v3+="Unit"+std::to_string(i)+"="+hex+"\n";
    }
    write_file(v3);
    assert(m::finish_load(owner.data(),path.c_str())&&m::count(owner.data(),K::uplink)==4);
    assert(m::prepare_save(owner.data(),path.c_str()));
    auto bad_v3=v3;bad_v3.replace(bad_v3.find("Flags=15"),8,"Flags=8");
    write_file(bad_v3);
    assert(!m::finish_load(owner.data(),path.c_str()));
    equipment::write_word(a,0x54,2);
    assert(m::revalidate(owner.data())&&!m::equipped(owner.data(),a,K::uplink)&&m::count(owner.data(),K::uplink)==3);
    assert(DeleteFileA(path.c_str())&&DeleteFileA(backup.c_str()));
    std::cout<<"Passive modules: purchases, roster caps, four slots, statistics and Win32 save validation passed\n";
}
