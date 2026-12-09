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
