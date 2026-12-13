#ifdef NDEBUG
#undef NDEBUG
#endif
#include "fw_ammunition_damage.h"
#include "fw_dossier.h"
#include "fw_dossier_geometry.h"
#include "fw_dossier_text.h"
#include "fw_medal_tip.h"
#include <array>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>

static void check_medal_tips() {
    using namespace fw031;
    using extra::Role;
    Rules r;
    const auto tip=[&](int id,const char* name=nullptr) {
        return medal_tip::make(r,id,name,0u,Role::ordinary);
    };
    static_assert(medal_tip::count==40&&medal_tip::marshal_id==39);
    assert(tip(0).empty()&&tip(39).empty());
    r.enabled=true;
    assert(tip(-1).empty()&&tip(40).empty());
    for(int id=0;id<medal_tip::count;++id) {
        const auto text=tip(id);
        assert(text.size()<=95&&text.find_first_of("\r\n")==std::string::npos);
        if(id==39) {
            assert(text=="Sky Marshal Commendation | Commander, 20 missions, 10,000 platoon bug kills");
            assert(medal_tip::make(r,id,"ignored",extra::pack(extra::award_mask),Role::medic)==text);
            continue;
        }
        assert(std::count(text.begin(),text.end(),'|')==2);
        assert(text.find('+')!=std::string::npos);
    }
    assert(tip(0,"Local title")=="Local title | Bughouse II | HP +5%");
    assert(tip(3,"").find("Claw of Courage | 21 kills, base STR +20%")!=std::string::npos);
    assert(tip(4).find("base ACC/HP/RNG +20%")!=std::string::npos);
    assert(tip(6).find("base HP +20% | HP +10%, ARM +5 pts")!=std::string::npos);
    r.vanilla_bonus[5][6]=19;
    r.vanilla_armour[5]=7;
    assert(tip(5).find("ARM +19%, ARM +7 pts")!=std::string::npos);
    r.medals[1].kills=47;
    r.medals[1].bonus={};
    assert(tip(9)=="Flint Needle | 47 kills | No FW bonus");
    assert(tip(13).find("Survived Bughouse I")!=std::string::npos);
    assert(tip(16).find("Reserved")!=std::string::npos);
    assert(tip(23)=="Iron Vanguard | 10 wins | HP +20%, ARM +15%");
    assert(tip(27).find("15 wins, 1500 kills, 30000 XP")!=std::string::npos);
    assert(tip(29).find("RNG +20%, SPD +5%, Fire range +10%")!=std::string::npos);
    assert(tip(33).find("Repair +50% (inactive)")!=std::string::npos);
    const auto all=extra::pack(extra::award_mask);
    const auto low=medal_tip::make(r,34,nullptr,all,Role::medic);
    const auto high=medal_tip::make(r,38,nullptr,all,Role::medic);
    assert(low.ends_with("Healing +50% (superseded)"));
    assert(high.ends_with("Healing +100%")&&high.find("20 medic wins")!=std::string::npos);
    auto& dense=r.medals.back();
    dense.bonus.fill(100);
    dense.kills=dense.xp=10000000;
    dense.wins=dense.personal=100000;
    dense.planet=7;
    assert(r.valid()&&tip(27).size()<192&&tip(27).ends_with("STR/ACC/RNG/HP/SPD/PSI/ARM+100%"));
    r.vanilla_bonus[4].fill(100);
    r.vanilla_armour[4]=100;
    assert(tip(4).ends_with("STR/ACC/RNG/HP/SPD/PSI/ARM+100% ARM+100pt"));
    r.vanilla_bonus[4]={100,99,98,97,96,95,94};
    assert(tip(4).ends_with("STR+100% ACC+99% RNG+98% HP+97% SPD+96% PSI+95% ARM+94% ARM+100pt"));
    std::cout<<"Medal hover: 40 IDs, commendation, custom rules, base vs flat and support tiers passed\n";
}

int main() {
    using fw031::ammunition_damage::flight_window;
    for(int id=0;id<220;++id) {
        assert(flight_window(id,8000,false)==8000);
        assert(flight_window(id,8000,true)==((id>=86&&id<=88)?16000:8000));
    }
    assert(flight_window(87,12500,true)==25000);
    assert(flight_window(86,-1,true)==-1 && flight_window(88,0,true)==0);
    assert(flight_window(87,0x40000000,true)==0x40000000);
    check_medal_tips();
    using namespace fw031;
    namespace ar=arsenal;
    namespace am=ammunition_damage;
    namespace d=dossier;
    std::array<std::uint8_t,platoon::allocation_size> owner{},preview{};
    std::array<std::uint8_t,equipment::allocation_size> soldier{};
    auto* s=soldier.data();
    s[0]='A';equipment::clear_loadout(s);
    equipment::write_word(s,0x84,22);
    equipment::write_word(s,0x48,122);
    equipment::write_word(s,0x4c,0xffffffffu);
    equipment::write_word(s,0x50,0xffffffffu);
    equipment::write_loadout(s,0,190);
    ar::write(owner.data(),platoon::upgrade_offset+204*4,1);
    ar::write(owner.data(),platoon::arsenal_offset,10u);
    ar::write(owner.data(),ar::points_offset,100);
    preview=owner;
    assert(!am::loadout_match(owner.data(),s,190));
    assert(ar::toggle(owner.data(),preview.data(),ar::Upgrade::ammunition,true));
    assert(ar::flags(preview.data())==26u);
    assert(am::loadout_match(preview.data(),s,190)&&!am::loadout_match(preview.data(),s,191));
    assert(!am::loadout_match(preview.data(),s,160));
    float hp=-20.f,arm=-12.f;
    am::apply(hp,arm,true,190,8u,0x20000u);
    assert(hp==-25.f&&arm==-15.f);
    for(auto flags:{0u,0x10000u,0x30000u}) {
        hp=-20.f;arm=-12.f;am::apply(hp,arm,true,190,8u,flags);
        assert(hp==-20.f&&arm==-12.f);
    }
    hp=-20.f;arm=-12.f;am::apply(hp,arm,false,190,8u,0x20000u);
    assert(hp==-20.f&&arm==-12.f);
    am::apply(hp,arm,true,190,0x88u,0x20000u);
    assert(hp==-20.f&&arm==-12.f);
    am::apply(hp,arm,true,170,8u,0x20000u);
    assert(hp==-20.f&&arm==-12.f);
    hp=10.f;arm=0.f;am::apply(hp,arm,true,190,8u,0x20000u);
    assert(hp==10.f&&arm==0.f);
    equipment::write_word(s,0x44,2u);
    assert(!am::loadout_match(preview.data(),s,190));
    equipment::write_word(s,0x44,0u);
    Rules rules;
    rules.enabled=true;
    equipment::write_word(s,0x54,3);equipment::write_word(s,0x7c,5000);
    auto qualification=std::uint32_t{0};
    for(int i=0;i<3;++i) qualification=doctrine::increment(qualification,doctrine::Role::assault);
    equipment::write_word(s,doctrine::offset,qualification);
    equipment::write_word(s,0x98,1);
    equipment::write_word(s,extra::progress_offset,extra::base_progress(40));
    for(int i=0;i<7;++i) ar::write(s,0x5c+i*4,100.f);
    const auto src=d::sources(rules,s);
    assert(src.rank==rules.rank_bonus[8]);
    assert(src.qualification[3]==10&&src.qualification[4]==10);
    assert(src.medals==rules.vanilla_bonus[0]);
    float effective[7]{};
    for(int i=0;i<7;++i) {
        const auto k=static_cast<std::size_t>(i);
        effective[i]=120.f*(1.f+0.01f*(src.rank[k]+src.medals[k]+src.qualification[k]));
        if(i==6) effective[i]+=src.rank_armour+src.medal_armour;
        assert(std::fabs(d::equipped_before_career(effective[i],src,i)-120.f)<0.001f);
    }
    d::Selection selected;
    auto rows=d::make(selected,rules,s,effective);
    assert(rows[3].label=="HP:"&&rows[3].left=="100"&&rows[3].right==d::number(effective[3]));
    assert(rows[3].change==1&&rows[3].tip.find("Health")!=std::string::npos);
    assert(d::delta(-0.002f)=="0"&&d::delta(12.5f)=="+12.5"&&d::delta(-1.f)=="-1");
    assert(d::number(std::numeric_limits<float>::infinity())=="-");
    selected.select_row(3,false);
    assert(selected.page==d::Page::breakdown&&selected.stat==3);
    rows=d::make(selected,rules,s,effective);
    assert(rows[0].right=="Health"&&rows[2].right=="+20"&&rows[5].right=="+10%");
    assert(rows[6].right==d::number(effective[3]));
    selected.select_row(0,true);
    assert(selected.stat==2);
    selected.select_row(0,false);
    assert(selected.stat==3);
    selected.select_row(6,true);
    assert(selected.stat==3);
    selected.stat=0;
    selected.select_row(0,true);
    assert(selected.stat==6);
    rows=d::make(selected,rules,s,effective);
    assert(rows[3].left=="+32%"&&rows[3].right=="+16");
    selected.select_row(0,false);
    assert(selected.stat==0);
    selected.page=d::Page::qualifications;
    rows=d::make(selected,rules,s,effective);
    assert(rows[0].left=="II*"&&rows[0].right=="3/5"&&rows[0].active);
    assert(rows[0].tip.find("2 more victories")!=std::string::npos);
    assert(rows[1].left=="-"&&rows[1].right=="0/5"&&!rows[1].active);
    assert(rows[6].left=="0/20"&&rows[6].right=="0/20");
    assert(d::support_tier_label(5)=="I 5/20");
    assert(d::support_tier_label(10)=="II 10/20");
    assert(d::support_tier_label(20)=="III 20/20");
    const auto legacy=doctrine::tag|20u|(1u<<25u);
    equipment::write_word(s,doctrine::offset,legacy);
    equipment::write_word(s,extra::progress_offset,extra::base_progress(40)|5u|(20u<<8));
    rows=d::make(selected,rules,s,effective);
    assert(rows[0].left=="III*"&&rows[0].wins==5&&doctrine::word(s)==legacy);
    assert(rows[5].active&&rows[6].left=="5/20"&&rows[6].right=="20/20");
    equipment::write_word(s,0x48,124);
    assert(!d::make(selected,rules,s,effective)[5].active);
    equipment::write_word(s,0x48,122);
    equipment::write_word(s,doctrine::offset,qualification);

    namespace g=dossier_geometry;
    namespace dt=dossier_text;
    // UnitDescription in the original English interface. The last gap
    // measures 18 units, so a uniform 19-unit grid drifts off the plate.
    std::array<g::Rect,7> anchors{};
    constexpr std::array<float,7> ys{{191,210,229,248,267,286,304}};
    for(std::size_t k=0;k<ys.size();++k) anchors[k]={228,ys[k],38,9};
    g::Layout layout;
    assert(g::layout(anchors,layout));
    assert(layout.tabs[0].x>=179&&layout.tabs[2].x+layout.tabs[2].w<=280);
    for(std::size_t k=0;k<layout.lines.size();++k) {
        const auto line=layout.lines[k];
        assert(line.label.x==168&&line.label.x+line.label.w<=200);
        assert(line.value.x==201&&line.value.x+line.value.w==266);
        assert(line.value.y+1==ys[k]&&line.value.h==11);
        assert(layout.targets[k+1].y<=ys[k]&&layout.targets[k+1].y+layout.targets[k+1].h>=ys[k]+9);
    }
    assert(layout.targets[0].x+layout.targets[0].w==layout.targets[1].x);
    assert(layout.tabs.back().y+layout.tabs.back().h<layout.targets.front().y);
    auto invalid=anchors;
    invalid[6].y=invalid[5].y;
    g::Layout rejected;
    assert(!g::layout(invalid,rejected));
    invalid=anchors;
    invalid[4].w=std::numeric_limits<float>::quiet_NaN();
    assert(!g::layout(invalid,rejected));
    assert(!g::layout({},rejected));

    hud_text::FontTable font{};
    font.height=9;font.width=6;
    for(unsigned ch=32;ch<127;++ch) {
        auto& glyph=font.glyphs[ch];
        glyph.reserved[2]=ch;glyph.width=5;glyph.height=9;
        glyph.texture=19;glyph.u=.125f;glyph.v=.125f;glyph.du=.025f;glyph.dv=.04f;
    }
    assert(!dt::solid_sample(font).texture);
    auto& dash=font.glyphs['-'];
    dash.width=4;dash.height=7;dash.u=72.f/256;dash.v=12.f/256;
    dash.du=4.f/256;dash.dv=7.f/256;
    const auto native_before=font;
    const auto sample=dt::solid_sample(font);
    assert(sample.texture==19&&sample.du==0&&sample.dv==0);
#if UINTPTR_MAX == UINT32_MAX || defined(FW_TEST_LOW_POINTERS)
    // The host encodes pointers as 32-bit words. Native Win32 and the
    // low-address Linux fixture can exercise the real planning roster.
    // A leader change must invalidate the member's preview even without
    // changing their own Soldier, effective values, view or font.
    {
        static std::array<std::uint8_t,platoon::allocation_size> team{};
        static std::array<std::uint8_t,equipment::allocation_size> chief{},member{};
        const auto place=[](int slot,void* unit) {
            ar::write(team.data(),platoon::slot_offset(platoon::deployed_slot(slot)),
                      static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(unit)));
        };
        for(auto* unit:{chief.data(),member.data()}) {
            unit[0]='A';equipment::clear_loadout(unit);
            equipment::write_word(unit,0x48,122);
            equipment::write_word(unit,0x4c,0xffffffffu);
            equipment::write_word(unit,0x50,0xffffffffu);
            ar::write(unit,0x60,10.f);
        }
        place(0,chief.data());place(1,member.data());
        d::Selection choice{d::Page::breakdown,1};
        dt::PageCache page;
        const auto prepare=[&](void* unit) {
            assert(page.prepare(choice,rules,unit,effective,font,layout,sample,team.data()));
            for(const auto& item:page.rows) assert(!item.tip.empty()&&item.tip.size()<192);
        };
        const auto& lines=page.rows;
        prepare(member.data());
        assert(lines[1].label=="Leader:"&&lines[1].right=="No leader");
        const auto initial_total=lines[6].right;
        assert(lines[6].left=="10");
        equipment::write_word(chief.data(),0x54,3);
        equipment::write_word(chief.data(),0x7c,3500);
        prepare(member.data());
        assert(lines[1].right=="+5% / -"&&lines[1].tip.find("30 units")!=std::string::npos);
        choice.select_row(1,false);
        assert(choice.leader_detail);
        prepare(member.data());
        assert(lines[1].right=="1 Receives"&&lines[3].label=="Sgt:"&&lines[6].left=="+5%");
        equipment::write_word(chief.data(),0x7c,5500);
        for(int i=0;i<5;++i)
            equipment::write_word(chief.data(),doctrine::offset,
                doctrine::increment(doctrine::word(chief.data()),doctrine::Role::leader));
        prepare(member.data());
        assert(lines[3].left=="+20%"&&lines[3].right=="+10%"&&lines[4].left=="+6%");
        assert(lines[2].label=="30 u:"&&lines[6].left=="+26%"&&lines[6].right=="+10%");
        ar::write(team.data(),platoon::upgrade_offset+206*4,1);
        ar::write(team.data(),platoon::modules_offset,10u);
        assert(modules::assign(team.data(),chief.data(),0,modules::Kind::uplink));
        prepare(member.data());
        assert(lines[2].label=="45 u:"&&lines[5].left=="+10%"&&lines[5].right=="+5%");
        assert(lines[6].left=="+36%"&&lines[6].right=="+15%");
        auto wide=font;
        for(auto& glyph:wide.glyphs) if(glyph.width>0) glyph.width=6;
        dt::Plan layout_check;
        assert(dt::panel(layout_check,wide,layout,choice,lines,sample));
        prepare(chief.data());
        assert(lines[1].right=="1 Grants"&&lines[1].tip.find("Grants allies")!=std::string::npos);
        choice.select_row(0,true);
        assert(!choice.leader_detail&&choice.stat==1);
        prepare(chief.data());
        assert(lines[5].tip.find("personal Combat Leader ACC +9%")!=std::string::npos);
        prepare(member.data());
        assert(lines[6].right==initial_total&&lines[1].right=="+36% / +15%");
        assert(dt::panel(layout_check,wide,layout,choice,lines,sample));
        place(1,nullptr);place(25,member.data());
        prepare(member.data());
        assert(lines[1].right=="No leader"&&lines[1].tip.starts_with("Squad 2"));
        place(25,nullptr);
        prepare(member.data());
        assert(lines[1].right=="Reserve");
        choice.select_row(1,false);
        prepare(member.data());
        assert(lines[6].left=="-"&&lines[6].right=="-");
        choice.select_tab(d::Page::breakdown);
        assert(!choice.leader_detail&&choice.stat==1);
        std::puts("Leader dossier: grants, recipients, range, personal ACC, roster swaps, Uplink, cache and navigation passed");
    }
#endif
    const auto soldier_before=soldier;
    dt::Plan plan;
    dt::PageCache cached;
    auto contains=[](g::Rect box,const dt::Glyph& glyph) {
        return glyph.x>=box.x&&glyph.y>=box.y&&glyph.x+glyph.picture.width<=box.x+box.w&&
               glyph.y+glyph.picture.height<=box.y+box.h;
    };
    for(const auto page:{d::Page::effective,d::Page::breakdown,d::Page::qualifications}) {
        for(unsigned stat=0;stat<7;++stat) {
            selected={page,stat};
            rows=d::make(selected,rules,s,effective);
            assert(dt::panel(plan,font,layout,selected,rows,{}));
            assert(dt::panel(plan,font,layout,selected,rows,sample));
            for(int repeat=0;repeat<2;++repeat) {
                assert(cached.prepare(selected,rules,s,effective,font,layout,sample));
                assert(cached.plan.size()==plan.size());
                assert(!std::memcmp(plan.data(),cached.plan.data(),plan.size()*sizeof(dt::Glyph)));
                for(std::size_t k=0;k<rows.size();++k) assert(cached.rows[k].tip==rows[k].tip);
            }
            std::array<bool,7> label{},value{};
            unsigned lit=0,unlit=0;
            for(const auto& glyph:plan) {
                assert(glyph.picture.width>0&&glyph.picture.height>0&&glyph.picture.texture==19);
                bool inside=false;
                for(const auto& tab:layout.tabs) if(contains(tab,glyph)) inside=true;
                for(std::size_t k=0;k<layout.lines.size();++k) {
                    const auto line=layout.lines[k];
                    if(contains(line.label,glyph)) {
                        assert(glyph.color==dt::caption);
                        inside=label[k]=true;
                    }
                    if(contains(line.value,glyph)) {
                        inside=value[k]=true;
                        if(glyph.picture.du==0&&page==d::Page::qualifications) {
                            if(glyph.color==0xff56647cu) ++unlit;
                            else ++lit;
                        }
                    }
                }
                assert(inside);
            }
            for(std::size_t k=0;k<7;++k) assert(label[k]&&value[k]);
            if(page==d::Page::qualifications) assert(lit==3&&unlit==27);
        }
    }
    assert(std::memcmp(&font,&native_before,sizeof(font))==0);
    assert(soldier==soldier_before);
    // Same objects, changing contents: a cache keyed only by pointers would
    // show stale qualifications, contributions or texture handles here.
    equipment::write_word(s,0x48,124);
    assert(cached.prepare(selected,rules,s,effective,font,layout,sample));
    assert(!cached.rows[0].active);
    equipment::write_word(s,0x48,122);
    selected={d::Page::breakdown,3};
    assert(cached.prepare(selected,rules,s,effective,font,layout,sample));
    assert(cached.rows[4].right=="+5%");
    rules.vanilla_bonus[0][3]=13;
    assert(cached.prepare(selected,rules,s,effective,font,layout,sample));
    assert(cached.rows[4].right=="+13%");
    selected={};
    assert(cached.prepare(selected,rules,s,effective,font,layout,sample));
    effective[3]=171.f;
    assert(cached.prepare(selected,rules,s,effective,font,layout,sample));
    assert(cached.rows[3].right=="171"&&cached.rows[3].tip.find("to 171")!=std::string::npos);
    auto other_sample=sample;
    other_sample.texture=23;
    assert(cached.prepare(selected,rules,s,effective,font,layout,other_sample));
    assert(cached.plan.front().picture.texture==23);
    const auto left=cached.plan.front().x;
    layout.tabs[0].x+=1.f;
    assert(cached.prepare(selected,rules,s,effective,font,layout,other_sample));
    assert(cached.plan.front().x==left+1.f);
    font.glyphs['H'].texture=29;
    assert(cached.prepare(selected,rules,s,effective,font,layout,other_sample));
    assert(std::any_of(cached.plan.begin(),cached.plan.end(),
        [](const dt::Glyph& glyph){return glyph.picture.texture==29;}));
    rows=d::make(selected,rules,s,effective);
    font.glyphs['H'].texture=0;
    assert(!cached.prepare(selected,rules,s,effective,font,layout,other_sample));
    font.glyphs['H'].texture=29;
    assert(cached.prepare(selected,rules,s,effective,font,layout,other_sample));
    assert(std::any_of(cached.plan.begin(),cached.plan.end(),
        [](const dt::Glyph& glyph){return glyph.picture.texture==29;}));
    font.glyphs['H'].texture=0;
    assert(!dt::panel(plan,font,layout,selected,rows,sample));
    assert(!dt::text(plan,font,"123456789012345",layout.lines[0].label,dt::Align::right,dt::ice));
    std::cout<<"Dossier cache: all pages, in-place changes, native atlas refresh and recovery passed\n";
    std::cout<<"Enhanced ammunition and dossier: ownership, stat details, native layout, tabs and skill tracks passed\n";
}
