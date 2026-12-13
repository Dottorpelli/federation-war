#pragma once
#include "fw_operation_catalog.h"
#include <utility>

namespace fw031::operations {

inline constexpr std::array<Operation,3> pilot_operations{{
    {"FW1K01","C1M2","FW1K02",12,0},
    {"FW1K02","C1M3","FW2X01",12,0},
    {"FW2X01","C1M4","",14,1}
}};
inline constexpr std::string_view pilot_entry="FW1K01";
static_assert(valid_chain(pilot_operations,pilot_entry));

// Pilot mode is explicit and requires a separately prepared local game root.
// No marker is included in the normal cumulative update or copied to Classic.
inline constexpr bool campaign_launch_ready=true;
inline constexpr std::string_view pilot_complete="FWEND";
inline constexpr std::string_view completion_title="Pilot campaign complete";
inline constexpr std::array<std::string_view,3> pilot_titles{{
    "FW: Perimeter Sweep","FW: Recovery Operation","FW: Frontier Convoy"
}};
static_assert(pilot_titles.size()==pilot_operations.size());
constexpr bool completed(std::string_view id) noexcept {
    return platoon_campaign::same_mission(id,pilot_complete);
}
constexpr bool pilot_id(std::string_view id) noexcept {
    return find(pilot_operations,id)>=0;
}
constexpr bool pilot_state(std::string_view id) noexcept {
    return pilot_id(id)||completed(id);
}
constexpr std::string_view title(std::string_view id) noexcept {
    if(completed(id)) return completion_title;
    const int i=find(pilot_operations,id);
    return i<0?std::string_view{}:pilot_titles[static_cast<std::size_t>(i)];
}
inline constexpr std::size_t level_field_size=64;
inline std::string_view saved_level(const void* platoon) noexcept {
    if(!platoon) return {};
    const auto* name=static_cast<const char*>(platoon)+0xd8;
    const auto* end=static_cast<const char*>(std::memchr(name,0,level_field_size));
    return end?std::string_view(name,static_cast<std::size_t>(end-name)):std::string_view{};
}
inline bool set_level(void* platoon,std::string_view level) noexcept {
    if(!platoon||level.empty()||level.size()>=level_field_size) return false;
    auto* name=static_cast<char*>(platoon)+0xd8;
    // The source may alias the destination. Copy before zeroing the field.
    std::array<char,level_field_size> value{};
    std::memcpy(value.data(),level.data(),level.size());
    std::memcpy(name,value.data(),value.size());
    return true;
}
inline constexpr int native_record_count=25;

constexpr int native_index(std::string_view id) noexcept {
    for(std::size_t n=0;n<platoon_campaign::missions.size();++n)
        if(platoon_campaign::same_mission(platoon_campaign::missions[n].name,id))
            return static_cast<int>(n);
    return -1;
}

enum class RouteKind { unknown, next, completed };
struct Route {
    RouteKind kind=RouteKind::unknown;
    std::string_view destination{};
};

// Validate both terminal addresses in a non-template function. MSVC can
// diagnose the constant-returning test callbacks in prepare() as C4127
// under /WX; keeping this predicate independent also makes the invariant
// identical for native and synthetic name providers.
inline bool valid_terminal_addresses(std::uint32_t name,std::uint32_t title_address) noexcept {
    return name!=0u&&title_address!=0u&&name!=title_address;
}

class PilotRegistry final {
public:
    PilotRegistry()=default;
    PilotRegistry(const PilotRegistry&)=delete;
    PilotRegistry& operator=(const PilotRegistry&)=delete;
    PilotRegistry(PilotRegistry&&)=delete;
    PilotRegistry& operator=(PilotRegistry&&)=delete;

    // Construct all records, or none. Names have static storage in the
    // fixed pilot catalogue; records have registry lifetime, stable aligned
    // addresses and are never refreshed after successful initialization.
    // read_donor(index, expected_name, out) must authenticate the native row.
    // readiness(op) describes the caller's preflight; it is not permission
    // to change save files or activate live mission loading.
    template<class ReadDonor,class NameAddress,class Ready>
    bool prepare(ReadDonor read_donor,NameAddress name_address,Ready readiness) {
        if(ready_) return true;
        std::array<Slot,pilot_operations.size()> candidate{};
        for(std::size_t i=0;i<pilot_operations.size();++i) {
            const auto& op=pilot_operations[i];
            const int index=native_index(op.donor);
            NativeRecord donor{};
            if(index<0||index>=native_record_count||!readiness(op)||
               !read_donor(index,op.donor,donor)) return false;
            const auto name=static_cast<std::uint32_t>(name_address(op.id));
            if(!make_native_record(op,donor,name,candidate[i].record)) return false;
            for(std::size_t j=0;j<i;++j)
                if(word(candidate[j].record,name_offset)==name) return false;
        }
        // Completion is a display-only record. A distinct persistent name
        // avoids falling through into the native ENDGAME bonus mission.
        // It must never enter the world loader or confer fleet support.
        Slot terminal=candidate.back();
        const auto terminal_name=static_cast<std::uint32_t>(name_address(pilot_complete));
        const auto terminal_title=static_cast<std::uint32_t>(name_address(completion_title));
        if(!valid_terminal_addresses(terminal_name,terminal_title)) return false;
        for(const auto& item:candidate)
            if(word(item.record,name_offset)==terminal_name||
               word(item.record,name_offset)==terminal_title) return false;
        put(terminal.record,name_offset,terminal_name);
        put(terminal.record,8,terminal_title);
        put(terminal.record,ordinary_offset,0);
        put(terminal.record,specialist_offset,0);
        put(terminal.record,medevac_offset,0);
        put(terminal.record,airstrike_offset,0);
        records_=candidate;completion_=terminal;ready_=true;
        return true;
    }

    bool ready() const noexcept {return ready_;}

    const NativeRecord* preview(std::string_view id) const noexcept {
        if(!ready_) return nullptr;
        const int index=find(pilot_operations,id);
        return index<0?nullptr:&records_[static_cast<std::size_t>(index)].record;
    }

    // Only the native by-name resolver is integrated. The native numeric
    // table always remains 25 entries; no pseudo-index is ever returned.
    const NativeRecord* resolve(std::string_view id,bool permit_live) const noexcept {
        if(!permit_live||!ready_) return nullptr;
        return completed(id)?&completion_.record:preview(id);
    }

    Route next_after(std::string_view id) const noexcept {
        if(!ready_) return {};
        if(completed(id)) return {RouteKind::completed,{}};
        const int index=find(pilot_operations,id);
        if(index<0) return {};
        const auto next=pilot_operations[static_cast<std::size_t>(index)].next;
        return next.empty()?Route{RouteKind::completed,{}}:Route{RouteKind::next,next};
    }

    bool begin(void* platoon,bool permit_live) const noexcept {
        return permit_live&&ready_&&set_level(platoon,pilot_entry);
    }
    bool advance(void* platoon,bool permit_live) const noexcept {
        if(!permit_live||!ready_) return false;
        const auto current=saved_level(platoon);
        if(completed(current)) return true;
        const auto route=next_after(current);
        if(route.kind==RouteKind::unknown) return false;
        return set_level(platoon,route.kind==RouteKind::completed?pilot_complete:route.destination);
    }
    bool may_launch(std::string_view id,bool permit_live) const noexcept {
        return permit_live&&ready_&&pilot_id(id);
    }

    // Compare the immutable native script-class and name-pointer words.
    // The current Level record is a 200-byte copy and may include the
    // native +1 Medevac adjustment. Never infer authored allowance from
    // that adjusted copy or dereference the embedded name pointer.
    const NativeRecord* authored_record(const NativeRecord& current) const noexcept {
        if(!ready_) return nullptr;
        for(const auto& slot:records_)
            if(word(slot.record,0)==word(current,0)&&
               word(slot.record,name_offset)==word(current,name_offset))
                return &slot.record;
        return nullptr;
    }
private:
    struct alignas(4) Slot {NativeRecord record{};};
    std::array<Slot,pilot_operations.size()> records_{};
    Slot completion_{};
    bool ready_=false;
};

} // namespace fw031::operations
