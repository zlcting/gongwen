#pragma once
#include <windows.h>
#include "json.hpp"
#include <vector>
#include <string>

namespace settings {
using Json=nlohmann::json;
using std::wstring;
using std::string;
struct Store {
    wstring directory, warning;
    bool fallback=false;
    void init();
    Json restore();
    std::vector<wstring> names() const;
    Json load(const wstring &name) const;
    void save(const Json &layout,bool replace) const;
    void select(const Json &layout) const;
    wstring path(const wstring &name) const;
};
Json loadFile(const wstring &path);
void exportFile(const wstring &path,const Json &layout);
wstring wide(const string &text);
string utf8(const wstring &text);
bool edit(HWND owner,int dpi,Store &store,Json &active);
}
