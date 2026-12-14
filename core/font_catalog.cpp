#include "font_catalog.h"
#include <algorithm>
#include <cstdint>

namespace gw::fonts {
static std::wstring canonical(std::wstring s) {
    for (auto& c : s) if (c >= L'A' && c <= L'Z') c += L'a' - L'A';
    // Keep GB2312 families distinct from their modern counterparts.
    for (auto pair : {std::pair{L"kaiti_gb2312", L"楷体_gb2312"},
                     {L"fangsong_gb2312", L"仿宋_gb2312"}, {L"kaiti", L"楷体"},
                     {L"fangsong", L"仿宋"}, {L"simsun", L"宋体"}, {L"simhei", L"黑体"},
                     {L"fzxiaobiaosong-b05s", L"方正小标宋简体"}})
        if (s == pair.first) return pair.second;
    return s;
}

bool sameFamily(const std::wstring& a, const std::wstring& b) {
    return canonical(a) == canonical(b);
}

std::wstring substitute(const std::wstring& name) {
    if (sameFamily(name, L"方正小标宋简体")) return L"宋体";
    if (sameFamily(name, L"仿宋_GB2312")) return L"仿宋";
    if (sameFamily(name, L"楷体_GB2312")) return L"楷体";
    return {};
}

// Read only bounded sfnt metadata. Do not register candidate files to identify them.
Names families(const std::vector<unsigned char>& data) {
    auto u16 = [&](size_t p) -> unsigned { return data[p]*256u + data[p+1]; };
    auto u32 = [&](size_t p) -> uint32_t { return (u16(p)<<16) | u16(p+2); };
    if (data.size()<12 || (u32(0)!=0x00010000 && u32(0)!=0x4f54544f)) return {};
    const unsigned tables=u16(4);
    if (!tables || tables>256 || tables>(data.size()-12)/16) return {};
    size_t base=0, length=0;
    bool cmap=false, outlines=false, head=false;
    for (unsigned i=0;i<tables;i++) {
        size_t p=12+16*i, offset=u32(p+8), size=u32(p+12);
        if (offset>data.size() || size>data.size()-offset || offset<12+16*tables) return {};
        switch (u32(p)) {
            case 0x6e616d65: // name
                if (base) return {};
                base=offset; length=size; break;
            case 0x68656164: // head.macStyle
                if (size<54 || u32(offset+12)!=0x5f0f3cf5 || (u16(offset+44)&3)) return {};
                head=true; break;
            case 0x636d6170: cmap=size>=4; break;
            case 0x676c7966: case 0x43464620: outlines=size>0; break; // glyf or CFF
        }
    }
    if (!head || !cmap || !outlines || length<6 || u16(base)>1) return {};
    size_t count=u16(base+2), storage=u16(base+4);
    if (count>4096 || storage<6+12*count || storage>length) return {};
    Names names;
    for (size_t i=0;i<count;i++) {
        size_t p=base+6+i*12;
        unsigned platform=u16(p), encoding=u16(p+2);
        if (u16(p+6)!=1 || (platform!=0 && !(platform==3 && (encoding==1 || encoding==10)))) continue;
        size_t size=u16(p+8), offset=storage+u16(p+10);
        if (offset>length || size>length-offset || size%2) return {};
        if (!size || size>62) continue;
        std::wstring name;
        for (size_t j=0;j<size;j+=2) {
            unsigned c=u16(base+offset+j);
            if (c<32 || c==127 || c=='"' || (c>=0xd800 && c<=0xdfff) ||
                (c>=0x202a && c<=0x202e) || (c>=0x2066 && c<=0x2069)) return {};
            name.push_back(static_cast<wchar_t>(c));
        }
        if (std::find(names.begin(),names.end(),name)==names.end()) names.push_back(name);
        if (names.size()>64) return {};
    }
    return names;
}
}
