#pragma once
#include "font_catalog.h"
#include "roles.h"
#include "json.hpp"
#include <cmath>
#include <stdexcept>

namespace gw {
// Template distances are points (centimetres for paper margins). Character
// tracking is signed, unlike paragraph spacing or the document grid pitch.
inline int trackingTwips(const nlohmann::json &style) {
    return int(std::round(style.at("char_spacing").get<double>()*20));
}
inline void validateLayout(const nlohmann::json &t) {
    using Json=nlohmann::json;
    auto require=[](bool ok,const char *what){if(!ok) throw std::runtime_error(what);};
    auto range=[&](const Json &o,const char *key,double lo,double hi,const char *error) {
        const auto &field=o.at(key);
        require(field.is_number(),error);
        double v=field.get<double>();
        require(std::isfinite(v) && v>=lo && v<=hi,error);
        return v;
    };
    auto validText=[&](const Json &j,int limit,const char *error) {
        auto s=j.get<std::string>();
        require(!trim(s).empty() && chars(s)<=limit && s.find(char(0))==std::string::npos &&
                s.find_first_of("\t\r\n")==std::string::npos,error);
    };
    validText(t.at("name"),64,"请输入有效的模板名称");
    for(auto k:{"paragraphs","page","grid","footer"})
        require(t.at("options").at(k).is_boolean(),"排版选项无效");
    auto &page=t.at("page");
    require(page.at("paper")=="A4","当前仅支持 A4 纸张");
    for(auto k:{"lines","characters"}) {
        double v=range(page,k,1,200,"网格行数和字数应为 1 至 200 的整数");
        require(v==std::floor(v),"网格行数和字数应为整数");
    }
    auto edge=[&](const char *k){return range(page,k,0,10,"页边距应为 0 至 10 厘米");};
    require(edge("left_cm")+edge("right_cm")<=17 && edge("top_cm")+edge("bottom_cm")<=17,
            "页边距过大，请为横向和纵向页面至少留出 4 厘米版心");
    auto fontSize=[&](const Json &style,const char *key) {
        double v=range(style,key,1,200,"字号应为 1 至 200 磅");
        require(std::round(v*2)==v*2,"字号以 0.5 磅为单位。");
    };
    for(auto key:fonts::slots) {
        const auto &style=t.at(key);
        validText(style.at("font"),31,"模板字体名称不正确");
        if(style.contains("size")) fontSize(style,"size");
    }
    auto alignment=[&](const Json &a,bool both){
        require(a=="center" || a=="left" || a=="right" || (both && a=="both"),"对齐方式无效");
    };
    for(auto key:{"title","body","heading1","heading2","heading3","heading4"}) {
        const auto &style=t.at(key);
        if(key[0]=='h') require(style.at("follow_body").is_boolean(),"标题行距选项无效");
        range(style,"size",1,200,"字号无效");
        range(style,"line_spacing",1,200,"行距应为 1 至 200 磅");
        range(style,"space_before",0,200,"段前间距应为 0 至 200 磅");
        range(style,"space_after",0,200,"段后间距应为 0 至 200 磅");
        range(style,"char_spacing",-2,5,"字间距应为 -2 至 5 磅");
        alignment(style.at("alignment"),key[0]!='t');
    }
    range(t.at("body"),"first_line_indent_chars",0,12,"首行缩进应为 0 至 12 字符");
    auto &footer=t.at("page_number");
    alignment(footer.at("odd"),false);alignment(footer.at("even"),false);
    range(footer,"size",1,200,"页码字号无效");
    fontSize(footer,"dash_size");
    range(footer,"inset_chars",0,10,"页码缩进应为 0 至 10 字符");
    for(auto key:{"attachment_lines","signature_lines","recipient_lines","date_inset_chars","signer_inset_chars"})
        range(t.at("closing"),key,0,12,"附件、落款的空行数与缩进应为 0 至 12");
    const char *labels[]={"主标题","一级标题","二级标题","三级标题","四级标题","正文"};
    for(int i=0;i<=5;i++){
        auto &s=t.at(i==0?"title":i==5?"body":"heading"+std::to_string(i));
        const auto &spacing=s.value("follow_body",false)?t.at("body"):s;
        if(spacing.at("line_spacing")<s.at("size"))
            throw std::runtime_error(std::string(labels[i])+"行距小于字号，请调整以免文字裁切。");
    }
}
}
