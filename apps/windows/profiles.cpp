#include "settings.h"
#include "profiles.h"
#include "gongwen.h"
#include <shlobj.h>
#include <algorithm>

namespace settings {
using namespace std;
wstring wide(const string &text) {
    if(text.empty())return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    wstring s(n,L'\0');
    if(n)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),s.data(),n);
    return s;
}
string utf8(const wstring &text) {
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    string s(n,'\0');
    if(n)WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),int(text.size()),s.data(),n,nullptr,nullptr);
    return s;
}
namespace {
const wchar_t *config=L"\\config.json";
struct File {
    HANDLE handle;
    ~File(){if(handle!=INVALID_HANDLE_VALUE)CloseHandle(handle);}
};
bool exists(const wstring &p){return GetFileAttributesW(p.c_str())!=INVALID_FILE_ATTRIBUTES;}
bool writable(const wstring &path) {
    wchar_t tmp[MAX_PATH]={};
    if(path.size()>=MAX_PATH-20 || !GetTempFileNameW(path.c_str(),L"gwp",0,tmp))return false;
    DeleteFileW(tmp);
    return true;
}
Json readJson(const wstring &p) {
    File f{CreateFileW(p.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
    if(f.handle==INVALID_HANDLE_VALUE)throw runtime_error("无法读取模板或配置，请检查文件权限。");
    LARGE_INTEGER length{};
    if(!GetFileSizeEx(f.handle,&length)||length.QuadPart<2||length.QuadPart>1024*1024)
        throw runtime_error("配置文件为空或超过 1 MB。");
    string bytes(size_t(length.QuadPart),'\0');
    DWORD count=0;
    if(!ReadFile(f.handle,bytes.data(),DWORD(bytes.size()),&count,nullptr)||count!=bytes.size())
        throw runtime_error("读取配置失败。");
    return gw::profiles::parse(bytes);
}
Json checkedFonts(Json t) {
    for(auto k:gw::fonts::slots)
        if(wide(t.at(k).at("font").get<string>()).size()>=LF_FACESIZE)
            throw runtime_error("字体名称过长。");
    return t;
}
void atomicWrite(const wstring &p,const Json &obj,bool replace) {
    auto bytes=obj.dump(2);
    auto directory=p.substr(0,p.find_last_of(L'\\'));
    wchar_t tmp[MAX_PATH]={};
    if(p.size()>=MAX_PATH || !GetTempFileNameW(directory.c_str(),L"gwt",0,tmp))
        throw runtime_error("配置目录不可写或路径过长。");
    bool ok=false;
    {
        File f{CreateFileW(tmp,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
        DWORD n=0;
        ok=f.handle!=INVALID_HANDLE_VALUE && WriteFile(f.handle,bytes.data(),DWORD(bytes.size()),&n,nullptr)
            && n==bytes.size() && FlushFileBuffers(f.handle);
    }
    if(!ok||!MoveFileExW(tmp,p.c_str(),MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0))){
        DeleteFileW(tmp);
        throw runtime_error("未能保存。请检查目录权限、文件重名及剩余空间。");
    }
}
void validateName(const wstring &name) {
    if(name.empty() || name.size()>64 || name.back()==L'.' || name.back()==L' ' || name.front()==L' ' ||
       name.find_first_of(L"\\/:*?\"<>|")!=wstring::npos || any_of(name.begin(),name.end(),[](wchar_t c){return c<32;}))
        throw runtime_error("模板名请使用 1 至 64 个字符，不能包含路径或文件名特殊字符。");
    auto part=name.substr(0,name.find(L'.'));
    for(auto n:{L"CON",L"PRN",L"AUX",L"NUL",L"CONIN$",L"CONOUT$"})
        if(!_wcsicmp(part.c_str(),n))throw runtime_error("请更换模板名称。");
    if(part.size()==4 && part[3]>=L'0' && part[3]<=L'9' && (!_wcsnicmp(part.c_str(),L"COM",3)||!_wcsnicmp(part.c_str(),L"LPT",3)))
        throw runtime_error("请更换模板名称。");
}
}
Json loadFile(const wstring &path){
    try {
        auto j=readJson(path);
        if(!j.contains("body") && !j.contains("name") && !j.contains("page") && !j.contains("title"))
            throw runtime_error("未找到公文模板设置。");
        return checkedFonts(gw::profiles::normalize(j));
    }catch(const Json::exception&){throw runtime_error("模板格式有误，请检查 JSON 格式与参数。");}
}
void exportFile(const wstring &path,const Json &layout){atomicWrite(path,gw::profiles::normalize(layout),false);}
void Store::init() {
    wchar_t exe[MAX_PATH]={},app[MAX_PATH]={};
    if(GetModuleFileNameW(nullptr,exe,MAX_PATH)<MAX_PATH) {
        directory=exe;
        directory=directory.substr(0,directory.find_last_of(L'\\'));
    }
    if(!directory.empty() && writable(directory)) {
        auto attr=GetFileAttributesW((directory+config).c_str());
        if(attr==INVALID_FILE_ATTRIBUTES || !(attr&FILE_ATTRIBUTE_READONLY))return;
    }
    fallback=true;
    directory.clear();
    if(SUCCEEDED(SHGetFolderPathW(nullptr,CSIDL_LOCAL_APPDATA|CSIDL_FLAG_CREATE,nullptr,0,app))){
        directory=wstring(app)+L"\\GongWen";
        CreateDirectoryW(directory.c_str(),nullptr);
        if(writable(directory))return;
    }
    directory.clear();
    warning=L"配置目录不可写，无法保存设置。";
}
wstring Store::path(const wstring &name) const {
    validateName(name);
    if(directory.empty())throw runtime_error("没有可写的配置目录。");
    return directory+L"\\templates\\"+name+L".json";
}
Json Store::restore() {
    auto p=directory+config;
    if(!directory.empty() && exists(p)) {
        try {
            auto t=checkedFonts(gw::profiles::restore(readJson(p)));
            validateName(wide(t.at("name").get<string>()));
            return t;
        }catch(const exception&){
            auto backup=p+L".bad-"+to_wstring(GetTickCount64());
            if(CopyFileW(p.c_str(),backup.c_str(),TRUE))
                warning=L"配置异常，已备份到 config.json.bad-*，已恢复默认设置。";
            else {
                directory.clear();
                warning=L"配置读取失败，原文件已保留。本次无法保存设置。";
            }
        }
    }
    return Json::parse(gw_default_template());
}
vector<wstring> Store::names() const {
    vector<wstring> names{L"默认模板"};
    if(directory.empty())return names;
    WIN32_FIND_DATAW info{};
    HANDLE search=FindFirstFileW((directory+L"\\templates\\*.json").c_str(),&info);
    if(search!=INVALID_HANDLE_VALUE) {
        do{
            if(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))continue;
            wstring f=info.cFileName;
            if(f.size()>5 && f!=L"默认模板.json")names.push_back(f.substr(0,f.size()-5));
        }while(FindNextFileW(search,&info));
        FindClose(search);
    }
    sort(names.begin()+1,names.end());
    return names;
}
Json Store::load(const wstring &name) const {
    auto file=path(name);
    if(name==L"默认模板" && !exists(file))return Json::parse(gw_default_template());
    auto result=loadFile(file);result["name"]=utf8(name);
    return result;
}
void Store::select(const Json &layout) const {
    if(directory.empty()) throw runtime_error("没有可写的配置目录。");
    atomicWrite(directory+config,gw::profiles::startup(layout),true);
}
void Store::save(const Json &layout,bool replace) const {
    auto p=path(wide(layout.at("name").get<string>()));
    auto folder=directory+L"\\templates";
    CreateDirectoryW(folder.c_str(),nullptr);
    DWORD attr=GetFileAttributesW(folder.c_str());
    if(attr==INVALID_FILE_ATTRIBUTES || (attr&FILE_ATTRIBUTE_REPARSE_POINT))
        throw runtime_error("无法创建本地模板目录。");
    atomicWrite(p,checkedFonts(gw::profiles::normalize(layout)),replace);
    try {select(layout);}
    catch(...){throw runtime_error("模板文件已保存，但无法更新启动配置，请检查 config.json 的权限。");}
}
}
