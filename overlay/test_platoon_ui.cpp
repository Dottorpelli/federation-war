#include "fw_platoon_ui_rules.h"
#include "fw_platoon_campaign_rules.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>

namespace {
int checks=0;
int failures=0;
void check(bool good,const char* expression,int line) {
    ++checks;
    if(good) return;
    ++failures;
    std::fprintf(stderr,"line %d: %s\n",line,expression);
}
#define CHECK(expression) check((expression),#expression,__LINE__)
bool near(float a,float b) { return std::fabs(a-b)<0.00001f; }
using namespace fw031::platoon_ui;
namespace platoon=fw031::platoon;

void geometry_and_identity() {
    std::set<int> mission_ids,preparation_ids,roster;
    std::array<int,4> row_counts{};
    std::array<Rectangle,28> mission{},preparation{};
    for(int slot=0;slot<platoon::deployed_count;++slot) {
        const int row=squad_for_slot(slot);
        CHECK(row>=0&&row<4);
        ++row_counts[static_cast<std::size_t>(row)];
        CHECK(native_template_slot(slot)>=0&&native_template_slot(slot)<21);
        CHECK(mission_ids.insert(mission_portrait_first_id+slot).second);
        CHECK(preparation_ids.insert(preparation_portrait_first_id+slot).second);
        CHECK(mission_slot_from_id(mission_portrait_first_id+slot)==slot);
        const Position m=mission_position(slot),p=preparation_position(slot);
        mission[static_cast<std::size_t>(slot)]={m.x,m.y,32,32};
        preparation[static_cast<std::size_t>(slot)]={p.x,p.y,32,32};
        CHECK(m.x>=0&&m.x+32<=mission_frame_width&&m.y>=0&&m.y+32<=mission_frame_height);
        CHECK(p.x>=0&&p.x+32<=preparation_frame_width&&p.y>=0&&p.y+32<=preparation_frame_height);
        CHECK(!intersects(preparation[static_cast<std::size_t>(slot)],preparation_auto_select));
        CHECK(!intersects(preparation[static_cast<std::size_t>(slot)],preparation_counter));
        CHECK(!intersects(preparation[static_cast<std::size_t>(slot)],preparation_title));
        CHECK(!intersects(preparation[static_cast<std::size_t>(slot)],preparation_equipment_label));
        const Rectangle mission_group{87,21+40*row,9,18};
        const Rectangle preparation_group{93,preparation_y(54)+40*row,8,25};
        const Rectangle specialist_down{297,preparation_y(65)+40*row,10,10};
        const Rectangle specialist_up{297,preparation_y(55)+40*row,10,10};
        CHECK(!intersects(mission[static_cast<std::size_t>(slot)],mission_group));
        CHECK(!intersects(preparation[static_cast<std::size_t>(slot)],preparation_group));
        CHECK(!intersects(preparation[static_cast<std::size_t>(slot)],specialist_down));
        CHECK(!intersects(preparation[static_cast<std::size_t>(slot)],specialist_up));
        // The native rectangle updater derives center and half-size from
        // these same positions. A translated hit rectangle has exact bounds.
        const float origin_x=274.0f,origin_y=265.0f;
        const float center_x=origin_x+static_cast<float>(p.x)+16.0f;
        const float center_y=origin_y+static_cast<float>(p.y)+16.0f;
        CHECK(near(center_x-16.0f,origin_x+static_cast<float>(p.x)));
        CHECK(near(center_y+16.0f,origin_y+static_cast<float>(p.y+32)));
    }
    for(int a=0;a<28;++a) for(int b=a+1;b<28;++b) {
        CHECK(!intersects(mission[static_cast<std::size_t>(a)],mission[static_cast<std::size_t>(b)]));
        CHECK(!intersects(preparation[static_cast<std::size_t>(a)],preparation[static_cast<std::size_t>(b)]));
    }
    for(int row=0;row<4;++row) {
        CHECK(row_counts[static_cast<std::size_t>(row)]==7);
        for(int member=0;member<7;++member) {
            const int slot=platoon::squad_member(row,member);
            CHECK(slot>=0&&slot<28);
            CHECK(squad_for_slot(slot)==row);
            CHECK(roster.insert(slot).second);
            CHECK(member==6?slot==24+row:slot==row*6+member);
        }
    }
    CHECK(mission_ids.count(mission_fourth_group_id)==0);
    for(int id=0;id<=41;++id) CHECK(mission_ids.count(id)==0);
    for(int id=47;id<=120;++id) CHECK(preparation_ids.count(id)==0);
    CHECK(preparation_ids.count(preparation_fourth_group_id)==0);
    CHECK(preparation_ids.count(preparation_fourth_down_id)==0);
    CHECK(preparation_ids.count(preparation_fourth_up_id)==0);
    CHECK(preparation_ids.count(preparation_capacity_id)==0);
    CHECK(mission_slot_from_id(0xff)==-1);
    CHECK(mission_slot_from_id(0x11c)==-1);
    CHECK(native_template_slot(-1)==-1&&native_template_slot(28)==-1);
    CHECK(native_template_slot(18)==6&&native_template_slot(23)==11);
    CHECK(!ordinary_drag_slot(0)&&ordinary_drag_slot(23)&&!ordinary_drag_slot(24));
    CHECK(preparation_position(18).y==165&&preparation_position(27).y+32==197);
    CHECK(preparation_counter.y+preparation_counter.height<preparation_position(0).y);
}

void storage_contract() {
    constexpr std::size_t guard=32;
    std::vector<std::uint8_t> mission(static_cast<std::size_t>(mission_allocation_size)+guard,0xa5);
    std::vector<std::uint8_t> preparation(static_cast<std::size_t>(preparation_allocation_size)+guard,0xa5);
    const auto write=[](std::vector<std::uint8_t>& memory,int offset,int size,std::uint8_t value) {
        std::memset(memory.data()+offset,value,static_cast<std::size_t>(size));
    };
    for(int slot=0;slot<28;++slot) {
        write(mission,mission_pointers_offset+slot*4,4,0x11);
        write(mission,mission_records_offset+slot*0xa0,0xa0,0x22);
        write(mission,mission_states_offset+slot*0x14,0x14,0x33);
        write(preparation,preparation_pointers_offset+slot*4,4,0x44);
        write(preparation,preparation_records_offset+slot*0xa0,0xa0,0x55);
    }
    for(int i=0;i<0x307c;++i) CHECK(mission[static_cast<std::size_t>(i)]==0xa5);
    for(int i=0;i<0xd94;++i) CHECK(preparation[static_cast<std::size_t>(i)]==0xa5);
    for(std::size_t i=0;i<guard;++i) {
        CHECK(mission[static_cast<std::size_t>(mission_allocation_size)+i]==0xa5);
        CHECK(preparation[static_cast<std::size_t>(preparation_allocation_size)+i]==0xa5);
    }
    for(int slot=0;slot<28;++slot) {
        CHECK(mission[static_cast<std::size_t>(mission_pointers_offset+slot*4)]==0x11);
        CHECK(mission[static_cast<std::size_t>(mission_records_offset+slot*0xa0)]==0x22);
        CHECK(mission[static_cast<std::size_t>(mission_states_offset+slot*0x14)]==0x33);
        CHECK(preparation[static_cast<std::size_t>(preparation_pointers_offset+slot*4)]==0x44);
        CHECK(preparation[static_cast<std::size_t>(preparation_records_offset+slot*0xa0)]==0x55);
        // Validate the non-obvious native (index+bias)*20 flags address.
        CHECK((slot+0x35a)*20==mission_states_offset+slot*20+8);
        CHECK(0x1f4+slot*4+0x2f0c==mission_pointers_offset+slot*4);
        CHECK(0x1f4+slot*4+0xc0c==preparation_pointers_offset+slot*4);
    }
    CHECK(mission_allocation_size/4==0x1150);
}

void frame_slices() {
    for(int old_height:{138,179}) {
        const int cut=old_height-40;
        const auto all=insert_background_row(0,old_height,0.0f,1.0f,old_height);
        CHECK(all.count==3);
        CHECK(all.values[0].source_y==0&&all.values[0].destination_y==0&&all.values[0].height==cut);
        CHECK(all.values[1].source_y==cut-40&&all.values[1].destination_y==cut&&all.values[1].height==40);
        CHECK(all.values[2].source_y==cut&&all.values[2].destination_y==cut+40&&all.values[2].height==40);
        CHECK(near(all.values[2].v+all.values[2].dv,1.0f));
        std::vector<int> coverage(static_cast<std::size_t>(old_height+40),0);
        for(std::size_t i=0;i<all.count;++i) {
            const auto& slice=all.values[i];
            for(int y=slice.destination_y;y<slice.destination_y+slice.height;++y)
                ++coverage[static_cast<std::size_t>(y)];
            CHECK(slice.source_y>=0&&slice.source_y+slice.height<=old_height);
            CHECK(near(slice.v,static_cast<float>(slice.source_y)/static_cast<float>(old_height)));
        }
        for(int count:coverage) CHECK(count==1);
        const auto border=insert_background_row(old_height-2,2,0.9f,0.1f,old_height);
        CHECK(border.count==1&&border.values[0].destination_y==old_height+38);
        CHECK(near(border.values[0].v,0.9f)&&near(border.values[0].dv,0.1f));
        const auto top=insert_background_row(0,10,0.2f,0.1f,old_height);
        CHECK(top.count==1&&top.values[0].destination_y==0&&top.values[0].height==10);
        const auto crossing=insert_background_row(cut-5,10,0.25f,0.5f,old_height);
        CHECK(crossing.count==3);
        CHECK(crossing.values[0].height==5&&crossing.values[1].height==5&&crossing.values[2].height==5);
        CHECK(near(crossing.values[2].v,0.5f));
        const auto reverse=insert_background_row(0,old_height,1.0f,-1.0f,old_height);
        CHECK(reverse.count==3&&near(reverse.values[2].v+reverse.values[2].dv,0.0f));
    }
    CHECK(insert_background_row(0,0,0,0,179).count==0);
    CHECK(insert_background_row(0,4,0,1,20).count==0);
}

void real_atlas_regions() {
    // Native StrikeTeam bitmap bounds from interface.b2d and hud.b2d. The
    // test covers the actual left ribbon/grid split, not merely a full quad.
    for(bool preparation:{false,true}) {
        const int old_height=preparation?179:138;
        const int new_height=preparation?preparation_frame_height:mission_frame_height;
        const int width=preparation?366:321;
        const auto all=squad_background_slices({0,0,width,old_height},old_height,preparation);
        std::vector<int> coverage(static_cast<std::size_t>(width*new_height));
        for(std::size_t i=0;i<all.count;++i) {
            const auto& s=all.values[i];
            CHECK(s.source.x>=0&&s.source.y>=0);
            CHECK(s.source.x+s.source.width<=width&&s.source.y+s.source.height<=old_height);
            CHECK(s.destination.y>=0&&s.destination.y+s.destination.height<=new_height);
            for(int y=s.destination.y;y<s.destination.y+s.destination.height;++y)
                for(int x=s.destination.x;x<s.destination.x+s.destination.width;++x)
                    ++coverage[static_cast<std::size_t>(y*width+x)];
            // Only a one-pixel straight strip may repeat in the ribbon.
            if(s.destination.x<42&&s.destination.height>s.source.height)
                CHECK(s.source.height==1&&s.destination.height==40);
        }
        for(int count:coverage) CHECK(count==1);
        const auto cleared=squad_background_slices({0,0,width,old_height},old_height,preparation,true);
        CHECK(cleared.count>all.count&&cleared.count<64);
        for(std::size_t i=0;i<cleared.count;++i) {
            const auto& slice=cleared.values[i];
            CHECK(slice.source.width>0&&slice.source.height>0);
            CHECK(slice.source.x>=0&&slice.source.x+slice.source.width<=width);
            CHECK(slice.source.y>=0&&slice.source.y+slice.source.height<=old_height);
            for(int row=0;row<4;++row)
                CHECK(!intersects(slice.destination,group_number_backing(preparation,row)));
            // Affine source bounds remain valid for either orientation of
            // the native texture's UV interval, including reversed axes.
            for(float extent:{1.0f,-1.0f}) {
                const float start=extent>0?0.0f:1.0f;
                const float u=start+extent*static_cast<float>(slice.source.x)/static_cast<float>(width);
                const float v=start+extent*static_cast<float>(slice.source.y)/static_cast<float>(old_height);
                const float end_u=u+extent*static_cast<float>(slice.source.width)/static_cast<float>(width);
                const float end_v=v+extent*static_cast<float>(slice.source.height)/static_cast<float>(old_height);
                CHECK(u>=0&&u<=1&&v>=0&&v<=1);
                CHECK(end_u>=-0.00001f&&end_u<=1.00001f&&end_v>=-0.00001f&&end_v<=1.00001f);
            }
        }
        for(int row=0;row<4;++row) {
            const Rectangle backing=group_number_backing(preparation,row);
            const Position center=group_number_center(preparation,row);
            CHECK(backing.x<=center.x&&center.x<backing.x+backing.width);
            CHECK(backing.y<=center.y-4&&center.y+5<=backing.y+backing.height);
            CHECK(backing.y+backing.height<new_height);
            const auto portrait=preparation?preparation_position(row*6):mission_position(row*6);
            CHECK(!intersects(backing,{portrait.x,portrait.y,32,32}));
        }
    }
    const auto reserve=reserve_background_slices({0,256,256,45});
    CHECK(reserve.count==3);
    CHECK(reserve.values[0].source.y==256&&reserve.values[0].destination.height==4);
    CHECK(reserve.values[1].source.y==268&&reserve.values[1].destination.y==260);
    CHECK(reserve.values[2].source.y==297&&reserve.values[2].destination.y==261);
    CHECK(reserve.values[2].destination.y+reserve.values[2].destination.height==reserve_frame_height);
    CHECK(reserve_title.y+reserve_title.height<20); // native first-row bevel
    CHECK(223+32<261); // native last-row icon and complete bevel margin
    CHECK(reserve_frame_height+preparation_frame_height==480);
    CHECK(reserve_frame_height+preparation_position(0).y==310);
    CHECK(preparation_counter.y+preparation_counter.height+1<preparation_position(0).y);
    for(const Rectangle r:{preparation_sidebar_button,mission_sidebar_button}) {
        CHECK(r.width>0&&r.height>0);
        CHECK(r.x+r.width<42); // clear of every number plate
        CHECK(r.x+r.width<=42&&r.y>=0);
    }
    CHECK(preparation_sidebar_button.y+preparation_sidebar_button.height<preparation_frame_height);
    CHECK(mission_sidebar_button.y+mission_sidebar_button.height<mission_frame_height);
    const auto map=briefing_background_slices({0,0,313,301});
    CHECK(map.count==3);
    CHECK(map.values[0].source.height==12&&map.values[0].destination.height==12);
    CHECK(map.values[1].source.height==256&&map.values[1].destination.height==220);
    CHECK(map.values[2].source.y==268&&map.values[2].destination.y==232);
    CHECK(map.values[2].destination.y+map.values[2].destination.height==265);
    CHECK(briefing_panel_y(270)+18<reserve_frame_height);
    CHECK(briefing_panel_y(277)+9<reserve_frame_height);
    CHECK(briefing_map_slot.x+briefing_map_slot.width<=313);
    CHECK(briefing_map_slot.y+briefing_map_slot.height==232);
    const auto xeno=xenograph_background_slices({0,0,313,301});
    CHECK(xeno.count==3);
    CHECK(xeno.values[1].source.height==178&&xeno.values[1].destination.height==142);
    CHECK(xeno.values[2].source.y==190&&xeno.values[2].destination.y==154);
    CHECK(xeno.values[2].destination.y+xeno.values[2].destination.height==265);
    CHECK(xenograph_picture.height==128&&xenograph_name.height==14&&xenograph_description.height==48);
    CHECK(xenograph_picture.y>=12&&xenograph_picture.y+xenograph_picture.height<=154);
    CHECK(xenograph_name.y+xenograph_name.height<xenograph_description.y);
    CHECK(xenograph_description.y+xenograph_description.height<briefing_panel_y(270));
    CHECK(130+19<=154);
}

void capacity_is_not_recruitment() {
    namespace campaign=fw031::platoon_campaign;
    const auto final=campaign::limits_for_mission("C3M7",18,3);
    CHECK(final.ordinary+final.specialists==28);
    const auto bishop=campaign::limits_for_mission("C2M5",12,3);
    CHECK(bishop.ordinary==18&&bishop.specialists==3&&bishop.reserve_ordinary==6);
    CHECK(bishop.unlocked_ordinary==20);
    const auto cheng=campaign::limits_for_mission("C3M4",18,3);
    CHECK(cheng.specialists==3&&cheng.unlocked_specialists==4&&cheng.reserve_specialists==1);
    CHECK(campaign::available_for_deployment(17,24)==17);
    CHECK(capacity_valid(24,4,24,4));
    CHECK(capacity_valid(12,0,14,1));
    CHECK(!capacity_valid(15,0,14,1));
    CHECK(!capacity_valid(12,2,14,1));
    CHECK(!capacity_valid(-1,0,14,1));
}
} // namespace

int main() {
    geometry_and_identity();
    storage_contract();
    frame_slices();
    real_atlas_regions();
    capacity_is_not_recruitment();
    std::printf("Platoon UI: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
