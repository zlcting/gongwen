#pragma once
#include "miniz.h"
#include "pugixml.hpp"
#include <map>
#include <stdexcept>
#include <string>
#include <cstring>
#include <vector>

namespace gw {
using std::string;
using Node=pugi::xml_node;
using Xml=pugi::xml_document;
inline void check(bool condition, const char *message) {
    if(!condition) throw std::runtime_error(message);
}
inline void parse(Xml &doc,const string &bytes) {
    constexpr unsigned flags=pugi::parse_default|pugi::parse_declaration|pugi::parse_comments|
        pugi::parse_pi|pugi::parse_ws_pcdata_single;
    auto rc=doc.load_buffer(bytes.data(),bytes.size(),flags);
    check(rc && doc.document_element(),"文档 XML 损坏或格式不受支持");
    // Limit nesting before serializing or walking recursively.
    Node n=doc.document_element();
    int depth=0;
    while(n) {
        if(n.first_child()) {
            n=n.first_child();
            check(++depth<=160,"文档结构嵌套过深");
        } else {
            while(n && !n.next_sibling()) {n=n.parent();--depth;}
            n=n.next_sibling();
        }
    }
}
inline string serialize(Node n) {
    struct Writer: pugi::xml_writer {
        string s;
        void write(const void *data,size_t len) override {s.append((const char*)data,len);}
    } w;
    w.s="<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>";
    n.print(w,"",pugi::format_raw,pugi::encoding_utf8);
    return w.s;
}
struct Archive {
    mz_zip_archive z{};
    ~Archive(){mz_zip_end(&z);}
    Archive()=default;
    Archive(const Archive&)=delete;
    Archive &operator=(const Archive&)=delete;
};
class Package {
    Archive input;
    std::map<string,unsigned> index;
    std::map<string,string> changes;
public:
    Package(const void *data,size_t len) {
        check(data && len && len<=100u*1024*1024,"仅支持 100 MB 以内的非空 DOCX 文件");
        auto z=&input.z;
        check(mz_zip_reader_init_mem(z,data,len,0),"无法读取。请用 WPS 另存为未加密的 DOCX");
        check(z->m_total_files<=12000,"文档部件过多");
        uint64_t total=0;
        for(unsigned i=0;i<z->m_total_files;i++) {
            mz_zip_archive_file_stat st{};
            check(mz_zip_reader_file_stat(z,i,&st) && !st.m_is_encrypted && st.m_is_supported,"存在加密或不支持的文档部件");
            check(st.m_uncomp_size<=256u*1024*1024 && (total+=st.m_uncomp_size)<=512u*1024*1024,"文档解压后过大");
            string name=st.m_filename;
            check(name.size()+1==mz_zip_reader_get_filename(z,i,nullptr,0) && index.emplace(name,i).second,"部件名称重复或无效");
            check(name.find("_xmlsignatures/")==string::npos && name.find("vbaProject.bin")==string::npos,"请先将已签名或含宏文件另存为普通 DOCX");
        }
        check(has("word/document.xml") && has("[Content_Types].xml") && has("_rels/.rels"),"请用 WPS 另存为标准 DOCX");
    }
    bool has(const string &key) const {return index.count(key)||changes.count(key);}
    string read(const string &key) {
        if(changes.count(key)) return changes.at(key);
        auto i=index.at(key);
        mz_zip_archive_file_stat st{};
        check(mz_zip_reader_file_stat(&input.z,i,&st) && st.m_uncomp_size<=32u*1024*1024,"单个 XML 部件超过 32 MB");
        string data(size_t(st.m_uncomp_size),'\0');
        check(mz_zip_reader_extract_to_mem(&input.z,i,data.data(),data.size(),0),"部件解压或校验失败");
        return data;
    }
    void put(const string &key,Node n) {changes[key]=serialize(n);}
    unsigned char *finish(size_t &size) {
        Archive output;
        auto z=&output.z;
        check(mz_zip_writer_init_heap(z,0,0),"无法创建输出文档");
        for(auto &[k,i]:index)
            if(!changes.count(k)) check(mz_zip_writer_add_from_zip_reader(z,&input.z,i),"无法复制原文件部件");
        for(auto &[k,v]:changes)
            check(mz_zip_writer_add_mem(z,k.c_str(),v.data(),v.size(),6),"无法写入文档部件");
        void *p=nullptr;
        check(mz_zip_writer_finalize_heap_archive(z,&p,&size),"无法生成完整文档");
        return (unsigned char*)p;
    }
};
}
