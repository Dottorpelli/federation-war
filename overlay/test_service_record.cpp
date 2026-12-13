#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fw_service_record.h"
#include <cassert>
#include <cstdio>
#include <string>
#ifdef _WIN32
#include "fw_service_save.h"
#include <fstream>
#include <iterator>
#endif

#include "test_marshal.h"
namespace {
namespace eq=fw031::equipment;
namespace svc=fw031::service;
namespace pl=fw031::platoon;
using Soldier=std::array<std::uint8_t,eq::allocation_size>;
using Roster=std::array<Soldier,pl::total_count>;

std::string section_rows(const svc::Saved& saved,char delimiter) {
    std::string result="Version=1";
    result+=delimiter;
    for(std::size_t i=0;i<saved.size();++i) {
        char row[32]{};
        std::snprintf(row,sizeof(row),"Unit%u=%08X",static_cast<unsigned>(i),static_cast<unsigned>(saved[i]));
        result+=row;
        result+=delimiter;
    }
    if(!delimiter) result+='\0';
    return result;
}

void test_credit() {
    static_assert(svc::mission_index("C1M2")==0&&svc::mission_index("c3m7")==19);
    static_assert(svc::mission_index("FW1K01")==20&&svc::mission_index("fw1k02")==21);
    static_assert(svc::mission_index("FW2X01")==22&&svc::mission_index("ENDGAME")==23);
    Soldier soldier{};
    auto* u=soldier.data();
    eq::write_word(u,0x80,24);
    eq::write_word(u,eq::doctrine_offset,0x80300000u);
    eq::write_word(u,eq::modules_offset,0x1123u);
    const auto before=soldier;
    for(auto invalid:{"","C1M1","C1M1C","C1M8","C2M0","C3M7X","FW2K01","FW7K01","ENDGAME "}) {
        assert(svc::mission_index(invalid)==-1);
        svc::credit(u,invalid,true);
    }
    assert(soldier==before);
    for(auto flag:{2u,4u}) {
        eq::write_word(u,0x44,flag);
        svc::credit(u,"C1M2",true);
        assert(svc::mission_bits(u)==0u);
    }
    eq::write_word(u,0x44,0);
    for(std::size_t i=0;i<svc::mission_ids.size();++i) {
        const auto id=svc::mission_ids[i];
        assert(svc::mission_index(id)==static_cast<int>(i));
        svc::credit(u,id);
        const auto once=soldier;
        svc::credit(u,id);
        assert(soldier==once&&svc::mission_bits(u)==(2u<<i)-1u);
    }
    assert(!svc::endurance(u));
    svc::credit(u,"C2M3",true);
    svc::credit(u,"C3M7",false);
    assert(svc::endurance(u)&&svc::mission_bits(u)==svc::bit_mask);
    assert(std::memcmp(before.data(),u,eq::service_offset)==0);
    auto clone=soldier;
    eq::clear_loadout(clone.data());
    eq::initialize_extra(clone.data());
    assert(svc::mission_bits(clone.data())==svc::bit_mask);
    eq::write_word(u,eq::service_offset,0x12345678u);
    svc::credit(u,"C2M2");
    assert(svc::mission_bits(u)==0&&eq::read_word(u,eq::service_offset)==0x12345678u);
}

void test_records() {
    Roster roster{};
    auto at=[&](int i) {return roster[static_cast<std::size_t>(i)].data();};
    svc::Saved rows{};
    for(int i=0;i<pl::total_count;++i) {
        auto* u=at(i);
        *u='A';
        eq::write_word(u,0x80,30);
        svc::credit(u,svc::mission_ids[static_cast<std::size_t>(i)%svc::mission_ids.size()],i%2!=0);
        rows[static_cast<std::size_t>(i)]=svc::saved_word(u);
    }
    const auto initial=roster;
    const auto section=section_rows(rows,'\0');
    svc::Saved parsed{};
    assert(svc::parse_saved(section,parsed)&&parsed==rows);
    assert(!svc::parse_saved(std::string_view(section.data(),section.size()-1),parsed));
    for(auto invalid:{"Version=2","Unit64=53000001","Unit0=53000001","Unit00=53000001","Unknown=3"}) {
        const auto bad=std::string(invalid)+'\0'+section;
        assert(!svc::parse_saved(bad,parsed)&&parsed==rows);
    }
    for(auto value:{0x53000000u,0x57000000u,0x01000001u,0xffffffffu}) {
        auto bad=rows;
        bad.back()=value;
        assert(!svc::parse_saved(section_rows(bad,'\0'),parsed)&&parsed==rows);
    }
    auto omitted=section;
    omitted.erase(omitted.find("Unit63="),16);
    assert(!svc::parse_saved(omitted,parsed)&&parsed==rows);
    assert(svc::restore({},at));
    for(auto& soldier:roster) assert(!svc::mission_bits(soldier.data()));
    eq::write_word(at(63),0x80,0);
    const auto unchanged=roster;
    assert(!svc::restore(parsed,at)&&roster==unchanged);
    eq::write_word(at(63),0x80,30);
    assert(svc::restore(parsed,at)&&roster==initial);
    eq::write_word(at(63),0x44,4);
    assert(svc::saved_word(at(63))==0&&!svc::restore(parsed,at));
    assert(!svc::matches_soldier(nullptr,rows[0]));
    assert(svc::matches_soldier(nullptr,0));
}

#ifdef _WIN32
void test_windows_save() {
    static_assert(sizeof(void*)==4);
    char dir[MAX_PATH]{},path[MAX_PATH]{};
    const DWORD n=GetTempPathA(MAX_PATH,dir);
    assert(n>0&&n<MAX_PATH&&GetTempFileNameA(dir,"fws",0,path));
    const auto write=[&](const std::string& bytes) {
        std::ofstream out(path,std::ios::binary|std::ios::trunc);
        out<<bytes;
        out.close();
        assert(out.good());
        WritePrivateProfileStringA(nullptr,nullptr,nullptr,path);
    };
    const std::string backup=std::string(path)+svc::backup_suffix;
    const std::string legacy="[FWPlatoonV1]\nVersion=1\n";
    std::array<std::uint8_t,pl::allocation_size> owner{};
    Soldier unit{};
    auto* u=unit.data();
    *u='S';
    eq::write_word(u,0x80,12);
    const auto ptr=reinterpret_cast<std::uintptr_t>(u);
    std::memcpy(owner.data()+pl::slot_offset(63),&ptr,4);
    write(legacy);
    assert(svc::prepare_save(owner.data(),path));
    svc::credit(u,"C3M7");
    assert(svc::finish_load(owner.data(),path)&&svc::mission_bits(u)==0u);
    write(legacy+"\n[Second]\nVersion=2\n");
    assert(svc::prepare_save(owner.data(),path));
    {
        std::ifstream in(backup,std::ios::binary);
        const std::string bytes{std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
        assert(bytes==legacy);
    }
    svc::credit(u,"FW2X01",true);
    svc::Saved data{};
    data[63]=svc::saved_word(u);
    write(legacy+"\n[FWServiceV1]\n"+section_rows(data,'\n'));
    eq::write_word(u,eq::service_offset,0);
    assert(svc::finish_load(owner.data(),path)&&svc::mission_bits(u)==(1u<<22)&&svc::endurance(u));
    assert(svc::prepare_save(owner.data(),path));
    for(auto bad:{"[FWServiceV2]\nVersion=2\n","[FWServiceV1]\nVersion=1\nUnit0=00000000\n"}) {
        write(legacy+bad);
        assert(!svc::prepare_save(owner.data(),path)&&!svc::finish_load(owner.data(),path));
        assert(svc::mission_bits(u)==(1u<<22));
    }
    assert(DeleteFileA(path)&&DeleteFileA(backup.c_str()));
}
#endif
} // namespace

int main() {
    test_credit();
    test_records();
    marshal_test::test_marshal();
#ifdef _WIN32
    test_windows_save();
    marshal_test::windows_round_trip();
#endif
    std::puts("Personal mission history passed for 24 operations and all 64 roster slots.");
}
