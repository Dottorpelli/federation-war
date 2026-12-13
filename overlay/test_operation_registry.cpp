#include "fw_operation_registry.h"
#include "fw_comm_support.h"
#include <cstdio>
#include <cstdlib>
#include <type_traits>

namespace ops=fw031::operations;
namespace {
int checks=0;
void verify(bool ok,int line) {
    ++checks;
    if(!ok) {
        std::fprintf(stderr,"Operation registry failure at %d\n",line);
        std::exit(1);
    }
}
}
#define CHECK(x) verify((x),__LINE__)

int main() {
    static_assert(!std::is_copy_constructible_v<ops::PilotRegistry>);
    static_assert(!std::is_move_constructible_v<ops::PilotRegistry>);
    static_assert(ops::campaign_launch_ready);
    static_assert(ops::native_index("C1M2")==4);
    static_assert(ops::native_index("ENDGAME")==24);
    static_assert(ops::native_index("FW1K01")==-1);
    std::array<ops::NativeRecord,25> native{};
    for(std::size_t i=0;i<native.size();++i) {
        native[i].fill(static_cast<std::uint8_t>(i+1));
        ops::put(native[i],0,static_cast<std::uint32_t>(i+5));
        ops::put(native[i],ops::name_offset,0x59647cu+static_cast<std::uint32_t>(i)*200);
        ops::put(native[i],ops::ordinary_offset,18);
        ops::put(native[i],ops::specialist_offset,3);
        ops::put(native[i],ops::medevac_offset,i==4?0u:2u);
        ops::put(native[i],ops::airstrike_offset,i==6?0u:3u);
    }
    const auto native_snapshot=native;
    int donor_reads=0;
    const auto reader=[&](int index,std::string_view name,ops::NativeRecord& out) {
        ++donor_reads;
        if(index<0||index>=25||fw031::platoon_campaign::missions[static_cast<std::size_t>(index)].name!=name)
            return false;
        out=native[static_cast<std::size_t>(index)];return true;
    };
    const auto address=[](std::string_view id) {
        if(id==ops::pilot_complete) return 0x200000u;
        if(id==ops::completion_title) return 0x200100u;
        const int i=ops::find(ops::pilot_operations,id);
        return i<0?0u:0x100000u+static_cast<std::uint32_t>(i)*16u;
    };
    const auto ready=[](const ops::Operation&) {return true;};
    ops::PilotRegistry bank;
    CHECK(!bank.ready()&&!bank.preview("FW1K01")&&!bank.resolve("FW1K01",true));
    CHECK(bank.next_after("FW1K01").kind==ops::RouteKind::unknown);
    CHECK(!bank.prepare(reader,address,[](const ops::Operation& op){return op.id!="FW1K02";}));
    CHECK(!bank.ready()&&!bank.preview("FW1K01")&&native==native_snapshot);
    CHECK(!bank.prepare(reader,[](std::string_view){return 0x1234u;},ready));
    CHECK(!bank.ready()&&!bank.preview("FW1K01"));
    CHECK(!bank.prepare(reader,[](std::string_view){return 0u;},ready));
    CHECK(!bank.ready());
    CHECK(!bank.prepare([&](int i,std::string_view n,ops::NativeRecord& out) {
        if(!reader(i,n,out)) return false;
        if(i==5) ops::put(out,0,1234);
        return true;
    },address,ready));
    CHECK(!bank.ready()&&native==native_snapshot);
    // Reach terminal validation with otherwise valid operation records.
    // Failed terminal allocation must never publish a partial registry.
    const std::array<std::pair<std::uint32_t,std::uint32_t>,5> invalid_terminal{{
        {0u,0x200100u},
        {0x200000u,0u},
        {0x200000u,0x200000u},
        {address("FW1K01"),0x200100u},
        {0x200000u,address("FW1K02")}
    }};
    for(const auto& terminal_addresses:invalid_terminal) {
        const auto invalid_address=[&](std::string_view id) {
            if(id==ops::pilot_complete) return terminal_addresses.first;
            if(id==ops::completion_title) return terminal_addresses.second;
            return address(id);
        };
        CHECK(!bank.prepare(reader,invalid_address,ready));
        CHECK(!bank.ready()&&!bank.preview("FW1K01")&&!bank.resolve(ops::pilot_complete,true));
        CHECK(native==native_snapshot);
    }
    CHECK(bank.prepare(reader,address,ready)&&bank.ready());
    const int reads_after_prepare=donor_reads;
    for(const auto& op:ops::pilot_operations) {
        const auto* record=bank.preview(op.id);
        CHECK(record!=nullptr);
        CHECK(reinterpret_cast<std::uintptr_t>(record)%4==0);
        CHECK(bank.resolve(op.id,true)==record);
        CHECK(!bank.resolve(op.id,false));
        CHECK(bank.may_launch(op.id,true)&&!bank.may_launch(op.id,false));
        const auto index=static_cast<std::size_t>(ops::native_index(op.donor));
        const auto& source=native[index];
        CHECK(ops::word(*record,0)==ops::word(source,0));
        CHECK(ops::word(*record,ops::name_offset)==address(op.id));
        CHECK(ops::word(*record,ops::ordinary_offset)==static_cast<std::uint32_t>(op.ordinary));
        CHECK(ops::word(*record,ops::specialist_offset)==static_cast<std::uint32_t>(op.specialists));
        for(std::size_t n=0;n<record->size();++n) {
            if((n>=ops::name_offset&&n<ops::name_offset+4)||
               (n>=ops::ordinary_offset&&n<ops::specialist_offset+4)) continue;
            CHECK((*record)[n]==source[n]);
        }
        // The native runtime copy may receive a medal's +1. Original
        // author allowance must still be found by exact class/name identity.
        auto current=*record;
        ops::put(current,ops::medevac_offset,ops::word(current,ops::medevac_offset)+1);
        CHECK(bank.authored_record(current)==record);
        const int authored=static_cast<int>(ops::word(*record,ops::medevac_offset));
        const int native_balance=static_cast<int>(ops::word(current,ops::medevac_offset));
        using namespace fw031::comm_support;
        CHECK(authored_medevac_allowance(native.data(),current.data())==0);
        CHECK(native_medevac_remaining(native.data(),current.data(),native_balance,2)==
              medevac_remaining(0,native_balance,2));
        CHECK(native_medevac_remaining(native.data(),current.data(),native_balance,2,authored)==
              medevac_remaining(authored,native_balance,2));
        std::array<std::uint8_t,16> manager{};
        const std::int32_t empty_balance=0;
        std::memcpy(manager.data()+medevac_balance_offset,&empty_balance,4);
        CHECK(native_try_consume_medevac(native.data(),current.data(),manager.data(),2,authored)==(authored>0));
        CHECK(read_native_int(manager.data(),medevac_balance_offset)==(authored>0?-1:0));
        ops::put(current,ops::name_offset,ops::word(source,ops::name_offset));
        CHECK(!bank.authored_record(current));
        current=*record;ops::put(current,0,99);
        CHECK(!bank.authored_record(current));
        CHECK(bank.prepare(reader,address,ready)&&bank.preview(op.id)==record);
    }
    CHECK(donor_reads==reads_after_prepare&&native==native_snapshot);
    CHECK(bank.preview("fw1k01")==bank.preview("FW1K01"));
    CHECK(!bank.preview("FW1K99")&&!bank.preview("C1M2")&&!bank.preview("FW1K01/"));
    CHECK(bank.next_after("FW1K01").kind==ops::RouteKind::next&&bank.next_after("FW1K01").destination=="FW1K02");
    CHECK(bank.next_after("FW1K02").kind==ops::RouteKind::next&&bank.next_after("FW1K02").destination=="FW2X01");
    CHECK(bank.next_after("FW2X01").kind==ops::RouteKind::completed&&bank.next_after("FW2X01").destination.empty());
    CHECK(bank.next_after("C1M2").kind==ops::RouteKind::unknown);
    CHECK(bank.next_after("FW1K99").kind==ops::RouteKind::unknown);
    // Actual 64-byte native CurrentLevel field, including save/reload.
    std::array<std::uint8_t,0x120> platoon{};
    platoon.fill(0xa5);
    CHECK(ops::set_level(platoon.data(),"C1M2"));
    const auto classic=platoon;
    CHECK(!bank.begin(platoon.data(),false)&&platoon==classic);
    CHECK(!bank.advance(platoon.data(),true)&&platoon==classic);
    CHECK(bank.begin(platoon.data(),true));
    CHECK(ops::saved_level(platoon.data())=="FW1K01");
    for(std::size_t i=0;i<platoon.size();++i)
        if(i<0xd8||i>=0xd8+ops::level_field_size) CHECK(platoon[i]==classic[i]);
    CHECK(!bank.advance(platoon.data(),false));
    CHECK(ops::saved_level(platoon.data())=="FW1K01");
    CHECK(bank.advance(platoon.data(),true));
    CHECK(ops::saved_level(platoon.data())=="FW1K02");
    CHECK(bank.advance(platoon.data(),true));
    CHECK(ops::saved_level(platoon.data())=="FW2X01");
    CHECK(bank.advance(platoon.data(),true));
    CHECK(ops::saved_level(platoon.data())==ops::pilot_complete);
    const auto completed_save=platoon;
    CHECK(bank.advance(platoon.data(),true)&&platoon==completed_save);
    CHECK(!bank.may_launch(ops::pilot_complete,true));
    CHECK(!bank.resolve(ops::pilot_complete,false));
    const auto* terminal=bank.resolve(ops::pilot_complete,true);
    CHECK(terminal!=nullptr);
    CHECK(ops::word(*terminal,ops::name_offset)==address(ops::pilot_complete));
    CHECK(ops::word(*terminal,8)==address(ops::completion_title));
    CHECK(ops::word(*terminal,ops::ordinary_offset)==0&&ops::word(*terminal,ops::specialist_offset)==0);
    CHECK(ops::word(*terminal,ops::medevac_offset)==0&&ops::word(*terminal,ops::airstrike_offset)==0);
    CHECK(!bank.authored_record(*terminal));
    CHECK(ops::title("FWEND")==ops::completion_title);
    CHECK(ops::title("fw1k01")=="FW: Perimeter Sweep"&&ops::title("C1M2").empty());
    CHECK(ops::set_level(platoon.data(),"FW1K99"));
    const auto unknown=platoon;
    CHECK(!bank.advance(platoon.data(),true)&&platoon==unknown);
    CHECK(!bank.may_launch("FW1K99",true));
    CHECK(!ops::set_level(platoon.data(),std::string_view{}));
    CHECK(platoon==unknown);
    std::printf("Native operation registry: PASS (%d checks; atomic records, stable identity, native CurrentLevel progression, display-only completion and opt-in launch gate)\n",checks);
    return 0;
}
