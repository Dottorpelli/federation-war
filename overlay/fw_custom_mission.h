#pragma once
#include <string_view>

namespace fw031::custom_mission {
// Authored operations opt in with FW{stage 1..7}{K,M,S,X}{01..99}.
// Progression metadata only; this does not register native mission records.
constexpr char upper(char c) noexcept {
    return c>='a'&&c<='z'?static_cast<char>(c-'a'+'A'):c;
}
struct Info {
    int stage=-1;
    char theatre='X';
    int number=0;
    constexpr bool valid() const noexcept {return stage>=0;}
};
constexpr Info parse(std::string_view id) noexcept {
    if(id.size()!=6||upper(id[0])!='F'||upper(id[1])!='W'||
       id[2]<'1'||id[2]>'7'||id[4]<'0'||id[4]>'9'||id[5]<'0'||id[5]>'9')
        return {};
    const char theatre=upper(id[3]);
    if(theatre!='K'&&theatre!='M'&&theatre!='S'&&theatre!='X') return {};
    const int number=(id[4]-'0')*10+(id[5]-'0');
    if(number==0) return {};
    return {id[2]-'1',theatre,number};
}
}
