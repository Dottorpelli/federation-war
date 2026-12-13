#pragma once
#include "fw_service_record.h"
#include "fw_doctrine.h"
#include "fw_medal_tip.h"
#include "fw_operation_registry.h"

namespace fw031::service {
// Keep the five original award IDs in archived order. Bughouse I is also
// the first mission, so it only ever occupies one rack position.
constexpr int mission_tile(int index) noexcept {
    return index<0||index>=static_cast<int>(mission_ids.size())?-1:index==0?0:index+4;
}
constexpr int mission_for_tile(int id) noexcept {
    return id==0?0:id>=5&&id<28?id-4:-1;
}
struct Campaign {
    const char* name;
    int first, length;
    constexpr unsigned mask() const noexcept {return ((1u<<length)-1u)<<first;}
};
inline constexpr std::array<Campaign,4> campaigns{{
    {"Campaign I",0,6},{"Campaign II",6,7},{"Campaign III",13,7},{"Federation War pilot",20,3}
}};
static_assert((campaigns[0].mask()|campaigns[1].mask()|campaigns[2].mask()|campaigns[3].mask())==0x7fffffu);

struct Rack {
    std::array<int,64> ids{};
    int count=0;
    bool operator==(const Rack&) const = default;
    void add(int id) noexcept {
        if(count<static_cast<int>(ids.size())) ids[static_cast<std::size_t>(count++)]=id;
    }
};

// The first three stock citations have an exact mission ID in the host's
// debrief. Resolve those literals directly, without guessing from totals.
using Citations=std::array<std::string_view,3>;
inline unsigned history(const void* soldier,const Citations& names) noexcept {
    unsigned bits=mission_bits(soldier);
    if(fw031::awards(equipment::read_word(soldier,0xb8))&32u) bits|=1u;
    for(std::size_t i=0;i<names.size();++i) {
        if(equipment::read_word(soldier,0x98+4*static_cast<int>(i))!=1u) continue;
        const int index=mission_index(names[i]);
        if(index>=0&&index<20) bits|=1u<<index;
    }
    return bits;
}
inline int specialist_tier(const void* soldier,int specialist) noexcept {
    const auto flags=extra::awards(equipment::read_word(soldier,extra::awards_offset));
    const auto p=equipment::read_word(soldier,extra::progress_offset);
    const auto wins=extra::valid_progress(p)?(specialist==0?extra::engineer_wins(p):extra::medic_wins(p)):0u;
    for(int t=3;t>0;--t) {
        const int i=5+specialist+2*(t-1);
        const auto& m=extra::defaults[static_cast<std::size_t>(i)];
        if((flags&(1u<<i))||wins>=static_cast<unsigned>(m.engineer_wins+m.medic_wins)) return t;
    }
    return 0;
}
inline Rack rack_for(const Rules& rules,const void* soldier,const Citations& names={}) noexcept {
    Rack rack;
    if(!soldier||!rules.enabled) return rack;
    const auto bits=history(soldier,names);
    // Keep completed campaigns and highest qualifications at the front.
    for(std::size_t i=0;i<campaigns.size();++i) {
        const auto mask=campaigns[i].mask();
        if((bits&mask)==mask) rack.add(28+static_cast<int>(i));
    }
    for(int k=0;k<8;++k) {
        const int t=k<6?doctrine::tier(doctrine::word(soldier),static_cast<doctrine::Role>(k))
                       :specialist_tier(soldier,k-6);
        if(t) rack.add(32+k*3+t-1);
    }
    const auto earned=fw031::awards(equipment::read_word(soldier,0xb8));
    for(int id=1;id<=4;++id)
        if((earned&(1u<<(id+5)))||(id==3&&endurance(soldier))) rack.add(id);
    for(int i=static_cast<int>(mission_ids.size())-1;i>=0;--i)
        if(bits&(1u<<i)) rack.add(mission_tile(i));
    return rack;
}

inline std::string describe(const Rules& rules,int id,const void* soldier,std::string_view localized={}) {
    if(!rules.enabled||!soldier||id<0||id>=56) return {};
    if(id==3) return "Field Endurance | Survived a victory with 25% health or less";
    if(id<=4&&(id!=0||(fw031::awards(equipment::read_word(soldier,0xb8))&32u)))
        return medal_tip::make(rules,medal_tip::original_count+5+id,nullptr,0u,extra::Role::ordinary);
    if(id<28) {
        const auto code=mission_ids[static_cast<std::size_t>(mission_for_tile(id))];
        auto name=operations::title(code);
        if(name.empty()&&localized.size()<=52&&localized.find_first_of("\r\n\t")==std::string_view::npos)
            name=localized;
        if(name.empty()&&id==0) name="Bughouse I";
        std::string text(code);
        if(!name.empty()&&name!=code) text+=" - "+std::string(name);
        return text+" | Survived a successful mission";
    }
    if(id<32) {
        const auto& c=campaigns[static_cast<std::size_t>(id-28)];
        return std::string(c.name)+" | Survived all "+std::to_string(c.length)+" missions";
    }
    const int k=(id-32)/3,t=(id-32)%3+1;
    if(k>=6) {
        const int i=5+(k-6)+2*(t-1);
        const auto flags=equipment::read_word(soldier,extra::awards_offset);
        if(!(extra::awards(flags)&(1u<<i)))
            return std::string(extra::defaults[static_cast<std::size_t>(i)].title)+" | Service qualification";
        return medal_tip::make(rules,medal_tip::veteran_start+i,nullptr,flags,extra::role(equipment::unit_type(soldier)));
    }
    const auto role=static_cast<doctrine::Role>(k);
    const auto kit=doctrine::loadout(soldier);
    const bool active=role==doctrine::Role::leader?
        doctrine::ordinary(kit.suit)&&grade(rules,static_cast<int>(equipment::read_word(soldier,0x54)),
            static_cast<int>(equipment::read_word(soldier,0x7c)))>=5:doctrine::primary(kit)==role;
    const auto wins=doctrine::count(doctrine::word(soldier),role);
    std::string text=doctrine::names[static_cast<std::size_t>(k)];
    text+=" ";text+=doctrine::tier_names[static_cast<std::size_t>(t)];
    text+=" | "+std::to_string(wins)+(wins==1?" qualifying win":" qualifying wins");
    text+=active?" | Active":" | Inactive";
    return text;
}
} // namespace fw031::service
