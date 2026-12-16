#pragma once
#include "layout.h"
#include "gongwen.h"

namespace gw::profiles {
using Json=nlohmann::json;
inline Json parse(const std::string &bytes) {
    auto doc=Json::parse(bytes,[](int depth,Json::parse_event_t,Json &){
        if(depth>16)throw std::runtime_error("配置层级过多。");
        return true;
    });
    if(!doc.is_object())throw std::runtime_error("模板必须为 JSON 对象。");
    return doc;
}
// Copy known keys only, to keep paths, transient state and unknown document
// metadata out of saved templates. Older versions inherit any missing defaults.
inline void overlay(Json &dst,const Json &src) {
    if(!src.is_object())throw std::runtime_error("模板分组格式有误。");
    for(auto it=dst.begin();it!=dst.end();++it)if(src.contains(it.key())) {
        const auto &value=src.at(it.key());
        if(it->is_object())overlay(*it,value);else *it=value;
    }
}
inline Json normalize(const Json &src){
    auto t=Json::parse(gw_default_template());
    overlay(t,src);
    validateLayout(t);
    return t;
}
inline Json startup(const Json &layout) {
    return Json{{"format","GongWen/1"},{"active",normalize(layout)}};
}
inline Json restore(const Json &config) {
    if(config.at("format")!="GongWen/1" || !config.at("active").contains("name"))
        throw std::runtime_error("无法识别启动配置");
    return normalize(config.at("active"));
}
}
