#pragma once
#include <array>
#include <cstddef>
#include <string_view>

namespace fw_visual::geometry {

// The pinned native type record stores the name at +8, before the next
// field at +0x1c. Never scan past its twenty-byte field.
inline constexpr std::size_t model_name_capacity=20;
inline std::string_view model_name(const char* field) noexcept {
    if(!field) return {};
    std::size_t size=0;
    while(size<model_name_capacity&&field[size]) ++size;
    return {field,size};
}
inline constexpr bool valid_model_name(std::string_view name) noexcept {
    if(name.empty()||name.size()>model_name_capacity||
       name.front()==' '||name.back()==' ') return false;
    for(char c:name)
        if(c<32||c>126||c=='"'||c=='='||c==';'||c=='['||c==']')
            return false;
    return true;
}
inline constexpr char fold_model_char(char c) noexcept {
    return c>='A'&&c<='Z'?static_cast<char>(c-'A'+'a'):c;
}
inline constexpr bool same_model(std::string_view a,std::string_view b) noexcept {
    if(a.size()!=b.size()) return false;
    for(std::size_t i=0;i<a.size();++i)
        if(fold_model_char(a[i])!=fold_model_char(b[i])) return false;
    return true;
}

class ModelFocus {
public:
    constexpr ModelFocus() noexcept=default;
    constexpr ModelFocus(std::string_view name,unsigned passes,bool only) noexcept {
        // Invalid configuration must retain the distributed all-model profile.
        if(!valid_model_name(name)||passes>2u) return;
        length_=name.size();
        for(std::size_t i=0;i<length_;++i) name_[i]=name[i];
        passes_=passes;only_=only;
    }
    constexpr bool active() const noexcept {return length_!=0;}
    constexpr unsigned passes_for(unsigned normal,std::string_view model) const noexcept {
        if(!active()) return normal;
        if(same_model({name_.data(),length_},model)) return passes_;
        return only_?0u:normal;
    }
private:
    std::array<char,model_name_capacity> name_{};
    std::size_t length_=0;
    unsigned passes_=0;
    bool only_=false;
};

} // namespace fw_visual::geometry
