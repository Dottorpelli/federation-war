#pragma once
#include "fw_marshal.h"
#include <cassert>
#include <cstdio>
#ifdef _WIN32
#include "fw_marshal_save.h"
#endif

namespace marshal_test {
namespace m=fw031::marshal;
namespace e=fw031::equipment;
namespace p=fw031::platoon;
using Record=std::array<std::uint8_t,e::allocation_size>;
using Owner=std::array<std::uint8_t,p::allocation_size>;
constexpr int lead=p::reserve_count;

inline void prepare(Owner& owner,Record& officer,unsigned missions) {
    std::memcpy(owner.data()+0x50,"Player",7);
    std::memcpy(officer.data(),"Player",7);
    e::write_word(owner.data(),0xd4,14);
    e::write_word(officer.data(),0x84,14);
    e::write_word(officer.data(),0x80,missions);
}
inline void test_marshal() {
    Owner owner{};
    std::array<Record,p::total_count> units{};
    auto lookup=[&](int i){return units[static_cast<std::size_t>(i)].data();};
    auto* player=lookup(lead);
    prepare(owner,units[lead],19);
    for(int i=0;i<p::total_count;++i) {
        auto* soldier=lookup(i);
        if(i!=lead) std::memcpy(soldier,"Trooper",8);
        e::write_word(soldier,0x78,150);
        e::write_word(soldier,0x54,8); // many higher-ranking officers
    }
    e::write_word(lookup(63),0x78,549);
    const auto imported=m::legacy(owner.data(),lookup);
    assert(imported.slot==lead&&imported.value==m::pack(9999,19));
    assert(m::restore(owner.data(),lookup,imported));
    assert(!m::earned(player));
    for(auto& row:units) assert(!m::earned(row.data()));
    e::write_word(lookup(63),0x78,550);
    assert(m::legacy(owner.data(),lookup).value==m::pack(10000,19));
    e::write_word(lookup(63),0x44,4);
    assert(m::legacy(owner.data(),lookup).value==m::pack(9450,19));
    e::write_word(lookup(63),0x44,0);
    e::write_word(lookup(63),0x78,0xffffffffu);
    assert(m::legacy(owner.data(),lookup).value==m::pack(9450,19));
    e::write_word(lookup(63),0x78,550);
    assert(m::legacy(owner.data(),[&](int i){return lookup(i==63?0:i);}).value==m::pack(9450,19));
    // The marker is attached only to the actual LtName/Profile owner.
    std::swap(units[lead],units[37]);
    assert(m::legacy(owner.data(),lookup).absent());
    std::swap(units[lead],units[37]);
    e::write_word(player,0x84,17);
    assert(m::legacy(owner.data(),lookup).absent());
    assert(!m::restore(owner.data(),lookup,imported));
    e::write_word(player,0x84,14);

    p::clear_mission_results();
    std::array<int,p::deployed_count> actors{};
    for(int i=0;i<p::deployed_count;++i) {
        p::begin_health(i,100+i,100.f,&actors[i]);
        p::record_bug_kill(13+i%16,1,&actors[i],100+i);
    }
    assert(p::sortie_bug_kills()==28);
    for(int type:{-1,0,12,29,33,34,120,194}) p::record_bug_kill(type,1,&actors[0],100);
    p::record_bug_kill(20,0,&actors[0],100);
    p::record_bug_kill(20,1,&actors[1],100);
    p::record_bug_kill(20,1,&actors[0],101);
    p::record_bug_kill(20,1,nullptr,100);
    p::begin_health(4,100,100.f,&actors[4]);
    p::record_bug_kill(20,1,&actors[4],100);
    p::record_bug_kill(20,1,&actors[0],100);
    assert(p::sortie_bug_kills()==28);
    p::missing_health(27,127,2);
    std::array<unsigned char,p::debrief_allocation_size> panel{};
    unsigned outcome=0;
    p::initialize_debrief_results(panel.data(),&outcome);
    const auto result=[&](){
        unsigned n=0;
        std::memcpy(&n,panel.data()+p::debrief_bugs_offset,sizeof(n));
        return n;
    };
    assert(!result());
    outcome=1;
    p::initialize_debrief_results(panel.data(),&outcome);
    p::clear_mission_results();
    assert(result()==28&&!p::sortie_bug_kills());
    p::record_bug_kill(13,1,&actors[27],127);
    assert(p::sortie_bug_kills()==0);

    Record next=units[lead];
    auto* clone=next.data();
    const auto apply=[&](const char* code,unsigned victory,unsigned count){
        return m::settle(owner.data(),player,clone,code,victory,count);
    };
    assert(!apply("C3M7",1,1)); // no victory posted yet
    e::write_word(clone,0x80,20);
    assert(!apply("C3M7",0,1)&&!apply("C3M7",2,1)&&!apply("C1M1",1,1));
    assert(!apply(nullptr,1,1)&&!apply("C3M7",1,0xffffffffu));
    e::write_word(clone,0x44,2);
    assert(!apply("C3M7",1,1));
    e::write_word(clone,0x44,1); // successfully evacuated
    assert(!apply("C3M7",1,0)&&!m::earned(clone));
    assert(m::word(clone)==m::pack(9999,20));
    e::write_word(clone,e::marshal_offset,imported.value);
    assert(apply("C3M7",1,1)&&m::earned(clone));
    assert(!apply("C3M7",1,1)&&!m::earned(player));
    assert(m::word(player)==m::pack(9999,19)); // back out, retry on a new clone
    e::write_word(clone,e::marshal_offset,imported.value);
    assert(apply("ENDGAME",1,result())&&m::earned(clone));
    units[lead]=next;
    m::Saved saved;
    std::swap(units[lead],units[4]);
    assert(m::snapshot(owner.data(),lookup,saved)&&saved.slot==4);
    assert(m::restore(owner.data(),lookup,saved)&&m::earned(lookup(4))&&!m::earned(player));
    assert(!m::restore(owner.data(),lookup,{lead,saved.value}));
    assert(!m::restore(owner.data(),lookup,{4,0xffffffffu}));
    assert(!m::restore(owner.data(),lookup,{p::total_count,saved.value}));
    assert(m::earned(lookup(4)));
    std::swap(units[lead],units[4]);
    const auto retro=m::legacy(owner.data(),lookup);
    assert(m::restore(owner.data(),lookup,retro)&&m::earned(player));

    // Crossing the two thresholds in either order must give one award.
    for(unsigned total:{9999u,10000u}) for(unsigned wins:{19u,20u,21u}) {
        e::write_word(player,0x80,wins-1);
        e::write_word(player,e::marshal_offset,m::pack(total-1,wins-1));
        next=units[lead];
        e::write_word(clone,0x80,wins);
        const bool eligible=total>=10000&&wins>=20;
        assert(apply("C3M7",1,1)==eligible&&m::earned(clone)==eligible);
        assert(!apply("C3M7",1,1)&&m::kills(m::word(clone))==total);
    }
    std::puts("Sky Marshal: commander identity, migration, 28 shooters, species, losses, retries, 19/20/21 and 9999/10000 passed");
}

#ifdef _WIN32
inline void windows_round_trip() {
    Owner owner{};
    Record officer{},reserve{};
    prepare(owner,officer,20);
    std::memcpy(reserve.data(),"Veteran",8);
    auto* unit=officer.data();
    auto* other=reserve.data();
    std::memcpy(owner.data()+p::active_offset,&unit,4);
    std::memcpy(owner.data()+p::roster_offset,&other,4);
    e::write_word(other,0x78,9999);
    e::write_word(unit,0x78,1);
    m::start(owner.data());
    assert(m::word(unit)==m::pack(0,0)&&!m::word(other));
    char dir[MAX_PATH]{},path[MAX_PATH]{};
    const DWORD n=GetTempPathA(MAX_PATH,dir);
    assert(n>0&&n<MAX_PATH&&GetTempFileNameA(dir,"fsm",0,path));
    const auto write=[&](const std::string& data){
        std::ofstream out(path,std::ios::binary|std::ios::trunc);
        out<<data;
        out.close();
        assert(out.good());
        WritePrivateProfileStringA(nullptr,nullptr,nullptr,path);
    };
    const std::string legacy="[FWPlatoonV1]\nVersion=1\n";
    write(legacy);
    assert(m::finish_load(owner.data(),path)&&m::earned(unit)&&!m::earned(other));
    m::Saved save;
    assert(m::prepare_save(owner.data(),path,save)&&save.slot==lead);
    const std::string backup=std::string(path)+m::backup_suffix;
    {
        std::ifstream in(backup,std::ios::binary);
        const std::string old{std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
        assert(old==legacy);
    }
    char data[160]{};
    std::snprintf(data,sizeof(data),"\n[FWSkyMarshalV1]\nVersion=1\nRecord=%08X,%08X\n",
                  static_cast<unsigned>(save.slot+1),save.value);
    write(legacy+data);
    e::write_word(other,0x78,0);
    e::write_word(unit,e::marshal_offset,0);
    assert(m::finish_load(owner.data(),path)&&m::earned(unit));
    assert(m::prepare_save(owner.data(),path,save)&&save.value==m::pack(10000,20));
    for(const char* bad:{"[FWSkyMarshalV2]\nVersion=2\n",
                         "[FWSkyMarshalV1]\nVersion=1\n",
                         "[FWSkyMarshalV1]\nVersion=1\nRecord=00000025,FFFFFFFF\n"}) {
        write(legacy+bad);
        assert(!m::finish_load(owner.data(),path)&&!m::prepare_save(owner.data(),path,save));
        assert(m::earned(unit));
    }
    assert(DeleteFileA(path)&&DeleteFileA(backup.c_str()));
    std::puts("Sky Marshal: Windows legacy load, backup, reload without recount and malformed save rejection passed");
}
#endif
} // namespace marshal_test
