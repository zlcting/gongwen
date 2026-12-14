#include "font_catalog.h"
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <utility>

using namespace gw::fonts;
using Bytes=std::vector<unsigned char>;
#define REQUIRE(x) do { if(!(x)) throw std::runtime_error(#x); } while(false)

// Small, non-renderable test metadata only. No third-party font data.
static Bytes fixture(const std::wstring& name) {
    Bytes b(158+name.size()*2);
    auto put=[&](int at,unsigned n){b[at]=n>>8;b[at+1]=n;};
    auto table=[&](int at,const char* tag,int offset,int size) {
        for(int i=0;i<4;i++) b[at+i]=tag[i];
        put(at+10,offset);put(at+14,size);
    };
    put(0,1);put(4,4);
    table(12,"head",76,54);put(88,0x5f0f);put(90,0x3cf5);
    table(28,"cmap",130,4);
    table(44,"glyf",134,6);
    table(60,"name",140,int(b.size()-140));
    put(142,1);put(144,18);put(146,3);put(148,1);put(150,0x804);
    put(152,1);put(154,int(2*name.size()));
    for(size_t i=0;i<name.size();i++) put(int(158+i*2),name[i]);
    return b;
}
int main(int argc,char** argv){
    auto b=fixture(L"楷体_GB2312");
    REQUIRE(families(b)==Names{L"楷体_GB2312"});
    REQUIRE(sameFamily(L"KaiTi_GB2312",L"楷体_GB2312"));
    REQUIRE(!sameFamily(L"KaiTi",L"楷体_GB2312"));
    REQUIRE(!sameFamily(L"仿宋",L"FangSong_GB2312"));
    REQUIRE(substitute(L"KaiTi_GB2312")==L"楷体");
    REQUIRE(substitute(L"仿宋_GB2312")==L"仿宋");
    REQUIRE(substitute(L"方正小标宋简体")==L"宋体");
    REQUIRE(substitute(L"自定义字体").empty());
    REQUIRE(families(fixture(L"Bad\nName")).empty());
    REQUIRE(families(fixture(std::wstring(32,L'A'))).empty());
    for(size_t i=0;i<b.size();++i) REQUIRE(families(Bytes(b.begin(),b.begin()+i)).empty());
    for(int index:{0,4,20,68,72,88,142,144,152,154,156}){
        auto bad=b;bad[index]=255;REQUIRE(families(bad).empty());
    }
    b[121]=1;REQUIRE(families(b).empty()); // bold
    for(int i=1;i<argc;i++) {
        std::ifstream file(argv[i],std::ios::binary);
        Bytes raw{std::istreambuf_iterator<char>(file),{}};
        REQUIRE(!families(raw).empty());
        std::cout<<argv[i]<<" parsed\n";
    }
}
