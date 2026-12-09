#include "fw_hud_detail_catalog.h"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {
int checks=0;
void check(bool condition,const char* message) {
    ++checks;
    if(!condition) { std::cerr<<"catalog invariant failed: "<<message<<'\n'; std::exit(1); }
}
std::string fixture() {
    return "[Document]\nComment=Synthetic test only\n"
           "[T9]\nF=\".\\Textures\\Two Cells.ppm\"\nUId=42\n"
           "[F0]\nD=\"Test\" 32 32\n"
           "B0=\"first\" 42 100 9 10 8 8 0 0 0 0 .25 .25\n"
           "B1=\"second\" 42 101 9 10 8 8 8 0 .25 0 .25 .25\n"
           "B2=\"duplicate\" 42 102 9 10 8 8 0 0 0 0 .25 .25\n"
           "B3=\"overlap retained\" 42 103 9 10 8 8 4 0 .125 0 .25 .25\n"
           "B4=\"hit only\" -1 104 -2 -3 8 8 0 0 0 0 0 0\n"
           "B5=\"constant texel\" 42 105 0 0 8 8 0 0 0 0 0 0\n";
}
std::string replace(std::string text,const std::string& old,const std::string& value) {
    const auto at=text.find(old);
    check(at!=std::string::npos,"fixture replacement exists");
    text.replace(at,old.size(),value);
    return text;
}
void native_catalog_tests() {
    using namespace fw031::hud_detail;
    Catalog native;
    check(native.add_native_ui(),"native descriptor set accepted");
    check(native.items.size()==182u,"exact audited native descriptor count");
    std::size_t cells=0,fonts=0;
    for(const auto& item:native.items) {
        cells+=item.cells.size();
        fonts+=item.font?1u:0u;
        check(item.width>0&&item.height>0&&item.width<=128&&item.height<=128,
              "native atlas dimensions retain the original size");
    }
    check(cells==500u&&fonts==1u,"native metadata has 500 cells and one original ROM font");
    for(const char* path:{"sprites/cursor/select2.ppm","sprites/cursor/move2.ppm",
                          "sprites/cursor/attack2.ppm","sprites/cursor/select_active.ppm"}) {
        const auto* item=native.find(path);
        check(item&&item->cells.size()==16u&&!item->font,"native animated cursor has sixteen image cells");
        for(int frame=0;frame<16;++frame)
            check(catalog_detail::cell_equal(item->cells[static_cast<std::size_t>(frame)],
                  {(frame%4)*32,(frame/4)*32,32,32}),"native animated cursor row/column boundary");
    }
    const auto* ground=native.find("sprites/cursor/attackground.ppm");
    check(ground&&ground->width==64&&ground->cells.size()==4u,"ground attack has four native frames");
    check(catalog_detail::cell_equal(ground->cells[3],{32,32,32,32}),"ground attack last native frame");
    const auto* rom=native.find("sprites/fonts/rom.ppm");
    check(rom&&rom->font&&rom->cells.size()==256u,"original ROM glyphs classified as crisp bitmap cells");
    check(catalog_detail::cell_equal(rom->cells[65],{8,32,8,8})&&
          catalog_detail::cell_equal(rom->cells[255],{120,120,8,8}),"ROM character nibbles select exact native cells");
    for(const char* path:{"hud/textures/64truck move.ppm","hud/textures/64truck stop.ppm",
                          "common/unittextures/capfe_32_fem.ppm","common/textures/binoc3.ppm",
                          "sprites/cursor/handcur.ppm","interface/textures/backpanel_x1.ppm"}) {
        const auto* item=native.find(path);
        check(item&&item->cells.size()==1u&&catalog_detail::cell_equal(item->cells[0],{0,0,32,32}),
              "reviewed standalone icon retains its full-image boundary and exact name");
    }
    const auto* camera=native.find("sprites/cursor/camera.ppm");
    check(camera&&camera->width==16&&camera->cells.size()==1u,"legacy camera cursor retains 16px source dimensions");
    for(const char* path:{"sprites/cursor/attac.ppm","sprites/cursor/cursor.ppm","sprites/cursor/ingame.ppm",
                          "sprites/cursor/select2a.ppm","sprites/fonts/numbers.ppm","sprites/editor/ball.ppm",
                          "sprites/icons/hoop.ppm","common/textures/talkingheadpanel.ppm",
                          "interface/textures/newgame.ppm","sprites/cursor/new_unknown.ppm"})
        check(!native.find(path),"unverified legacy sheets and unknown names are not inferred from a prefix");
    check(native.add_native_ui()&&native.items.size()==182u,"repeated native registration is idempotent");
    cells=0;for(const auto& item:native.items) cells+=item.cells.size();
    check(cells==500u,"repeated native registration does not duplicate cells");

    Catalog merged;
    check(merged.add_b2d(fixture(),"hud/hud.b2d"),"existing B2D accepted before native descriptors");
    check(merged.add_native_ui(),"native descriptors merge with B2D catalog");
    const auto* preserved=merged.find("hud/textures/two cells.ppm");
    check(merged.items.size()==183u&&preserved&&preserved->cells.size()==3u&&
          catalog_detail::cell_equal(preserved->cells[2],{4,0,8,8}),"existing B2D overlap and dimensions preserved");

    Catalog grid;
    check(grid.add_grid("Sprites\\Cursor\\Synthetic.ppm",32,16,4,2),"bounded rectangular grid accepted");
    const auto* item=grid.find("sprites/cursor/synthetic.ppm");
    check(item&&item->cells.size()==8u&&catalog_detail::cell_equal(item->cells[7],{24,8,8,8}),
          "rectangular grid normalized and evenly partitioned");
    check(grid.add_grid("sprites/cursor/synthetic.ppm",32,16,4,2,true),"same grid can acquire font metadata");
    check(grid.find("sprites/cursor/synthetic.ppm")->font,"font metadata retained");
    for(const auto bad:std::array<std::array<int,4>,7>{{
        {{0,16,1,1}},{{32,-1,1,1}},{{2048,16,1,1}},{{32,16,0,2}},
        {{32,16,3,2}},{{32,16,33,1}},{{128,128,128,128}}}})
        check(!grid.add_grid("hud/bad.ppm",bad[0],bad[1],bad[2],bad[3]),"invalid or oversized grid rejected");
    check(!grid.add_grid("../outside.ppm",32,32,1,1),"native grid path remains relative to the installation");
    check(!grid.add_grid("sprites/cursor/synthetic.ppm",64,16,4,2),"conflicting native dimensions rejected");
    check(grid.items.size()==1u&&grid.items[0].cells.size()==8u&&grid.items[0].font,
          "rejected grid leaves all existing metadata intact");

    Catalog conflict;
    check(conflict.add_grid("sprites/fonts/rom.ppm",64,64,1,1),"conflicting installed descriptor fixture");
    check(!conflict.add_native_ui(),"native registration rejects a conflicting installed dimension");
    check(conflict.items.size()==1u&&conflict.items[0].width==64&&conflict.items[0].cells.size()==1u&&
          !conflict.items[0].font,"late native conflict rolls back every earlier cursor addition");
    Catalog full;
    full.items.resize(catalog_detail::max_items);
    check(!full.add_native_ui()&&full.items.size()==catalog_detail::max_items,"native registration respects item budget");
    Catalog full_cells;
    full_cells.items.push_back(Item{"hud/full.ppm",std::vector<Cell>(catalog_detail::max_cells,{0,0,1,1}),false,32,32});
    check(!full_cells.add_grid("hud/extra.ppm",32,32,1,1)&&full_cells.items.size()==1u&&
          full_cells.items[0].cells.size()==catalog_detail::max_cells,"native registration respects total cell budget");
}
}
int run_hud_detail_catalog_tests(int argc,char** argv) {
    using fw031::hud_detail::Catalog;
    Catalog catalog;
    check(catalog.add_b2d(fixture(),"HUD/HUD.b2d"),"valid document with UID different from section");
    check(catalog.items.size()==1u,"one texture");
    const auto* item=catalog.find("hud/textures/two cells.ppm");
    check(item!=nullptr,"normalized relative path");
    check(item->width==32&&item->height==32,"native dimensions inferred");
    check(item->cells.size()==3u,"duplicate removed; overlap preserved; placeholders excluded");
    check(item->cells[2].x==4&&item->cells[2].width==8,"overlap retained exactly");
    check(!item->font,"HUD classified non-font");
    check(catalog.add_b2d(fixture(),"hud/hud.b2d"),"same document can merge");
    check(catalog.find("hud/textures/two cells.ppm")->cells.size()==3u,"repeat does not grow cells");
    check(catalog.add_b2d(fixture(),"fonts/fonts_eng.b2d"),"font document supported");
    check(catalog.find("fonts/textures/two cells.ppm")->font,"font flag");
    const auto old_count=catalog.items.size();
    const auto old_cells=catalog.find("hud/textures/two cells.ppm")->cells.size();
    const auto reject=[&](const std::string& text,const char* message) {
        check(!catalog.add_b2d(text,"hud/hud.b2d"),message);
        check(catalog.items.size()==old_count,"failure preserves item count");
        check(catalog.find("hud/textures/two cells.ppm")->cells.size()==old_cells,"failure preserves cells");
    };
    reject(replace(fixture(),"UId=42","UId=41"),"unresolved UID rejected");
    reject(replace(fixture()," 8 8 0 0 0 0 .25 .25"," 8 8 0 0 0 0 .27 .25"),"UV mismatch rejected");
    reject(replace(fixture()," 8 8 0 0 0 0 .25 .25"," 8 8 -1 0 0 0 .25 .25"),"negative source rejected");
    reject(replace(fixture()," 8 8 0 0 0 0 .25 .25"," 2048 8 0 0 0 0 .25 .25"),"oversized source rejected");
    reject(replace(fixture()," 8 8 0 0 0 0 .25 .25"," 8 8 0 0 nan 0 .25 .25"),"non-finite UV rejected");
    reject(replace(fixture(),"UId=42","UId=9999999999999999999999"),"integer overflow rejected");
    reject(replace(fixture(),".\\Textures\\Two Cells.ppm","..\\..\\outside.ppm"),"traversal rejected");
    reject(replace(fixture(),".\\Textures\\Two Cells.ppm","C:\\outside.ppm"),"drive path rejected");
    reject(replace(fixture(),".\\Textures\\Two Cells.ppm","\\\\server\\outside.ppm"),"UNC path rejected");
    reject(fixture()+"[T10]\nF=\"different.ppm\"\nUId=42\n","ambiguous UID rejected");
    reject(fixture()+"[T9]\nF=\"different.ppm\"\nUId=43\n","duplicate section rejected");
    reject(fixture()+"[T10]\nF=\"different.ppm\"\n","missing UID rejected");
    reject(fixture()+"[F1]\nB0=\"bad\" 42 1 0 0 1 1 0 0 0 0 0.1 0.1 junk\n","extra record token rejected");
    reject(std::string(2u*1024u*1024u+1u,' '),"size limit");
    reject(fixture()+std::string("\0",1),"NUL rejected");
    Catalog tolerant;
    check(tolerant.add_b2d("\xef\xbb\xbf"+replace(fixture(),"UId=42","UId=42 ; comment"),"HUD/HUD.b2d"),
          "BOM and inline comment supported");
    Catalog parent;
    check(parent.add_b2d(replace(fixture(),".\\Textures\\Two Cells.ppm","..\\common\\panel.ppm"),"hud/hud.b2d"),
          "relative parent inside game root supported");
    check(parent.find("common/panel.ppm")!=nullptr,"relative parent normalized");
    native_catalog_tests();
    std::cout<<"HUD catalog synthetic invariants: "<<checks<<" passed\n";
    if(argc>1) {
        Catalog actual;
        std::size_t documents=0;
        for(int i=1;i<argc;++i) {
            const std::string path=argv[i];
            std::ifstream input(path,std::ios::binary);
            check(static_cast<bool>(input),"audit input opened");
            std::string bytes{std::istreambuf_iterator<char>(input),std::istreambuf_iterator<char>()};
            const auto marker=path.find("Starship Troopers - Terran Ascendancy/");
            check(marker!=std::string::npos,"audit root marker");
            const auto relative=path.substr(marker+std::string("Starship Troopers - Terran Ascendancy/").size());
            check(actual.add_b2d(bytes,relative),"real B2D accepted");
            ++documents;
        }
        std::size_t cells=0,fonts=0;
        for(const auto& record:actual.items) { cells+=record.cells.size(); if(record.font) ++fonts; }
        std::cout<<"Private local audit: "<<documents<<" documents, "<<actual.items.size()<<" textures, "
                 <<cells<<" unique cells, "<<fonts<<" font textures\n";
    }
    return 0;
}
