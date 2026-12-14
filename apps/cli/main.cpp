#include "gongwen.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <vector>
int main(int argc,char **argv) {
    if(argc<3 || argc>4) {std::cerr<<"gw INPUT.docx OUTPUT.docx [options-json]\n";return 2;}
    std::ifstream file(argv[1],std::ios::binary|std::ios::ate);
    auto n=file.tellg();
    if(n<=0 || n>100*1024*1024) return 2;
    std::vector<unsigned char> bytes((size_t)n);
    if(!file.seekg(0).read((char*)bytes.data(),n)) return 2;
    gw_result r{};
    int rc=gw_format(bytes.data(),bytes.size(),argc==4?argv[3]:nullptr,&r);
    std::cout<<(r.report?r.report:"{}")<<'\n';
    if(!rc && r.data) {
        auto fp=std::fopen(argv[2],"wbx");
        if(!fp) {std::cerr<<"Cannot create a new output file\n";rc=3;}
        else {
            auto done=std::fwrite(r.data,1,r.size,fp);
            if(std::fclose(fp) || done!=r.size) {std::remove(argv[2]);rc=3;}
        }
    }
    gw_release(&r);
    return rc;
}
