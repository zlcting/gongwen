#include "fonts.h"
#include <shlobj.h>
#include <shellapi.h>
#include <wincrypt.h>
#include <algorithm>
#include <stdexcept>
#include <set>

namespace fontui {
using namespace std;
using namespace gw::fonts;
namespace {
using Bytes=vector<unsigned char>;
struct File {
    HANDLE h;
    ~File(){ if(h!=INVALID_HANDLE_VALUE) CloseHandle(h); }
};
struct Temp {wstring path; Names names;};
vector<Temp> loaded;
wstring exePath() {
    wchar_t path[MAX_PATH];
    DWORD n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!n || n>=MAX_PATH) throw runtime_error("请将程序移到较短的本地路径。");
    return path;
}
bool local(const wstring& path) {
    if(path.size()<3 || path.size()>=MAX_PATH || path[1]!=L':' || path[2]!=L'\\' ||
       path.find(L':',2)!=wstring::npos || path.find_first_of(L"\"\r\n")!=wstring::npos) return false;
    UINT drive=GetDriveTypeW(path.substr(0,3).c_str());
    return drive==DRIVE_FIXED || drive==DRIVE_REMOVABLE || drive==DRIVE_CDROM || drive==DRIVE_RAMDISK;
}
wstring ext(const wstring& file) {
    if(file.size()<5) return {};
    auto p=file.c_str()+file.size()-4;
    return !_wcsicmp(p,L".ttf")?L".ttf":!_wcsicmp(p,L".otf")?L".otf":L"";
}
Bytes readFont(const wstring& path) {
    if(!local(path) || ext(path).empty()) return {};
    File f{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                       FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr)};
    BY_HANDLE_FILE_INFORMATION info{};
    if(f.h==INVALID_HANDLE_VALUE || GetFileType(f.h)!=FILE_TYPE_DISK ||
       !GetFileInformationByHandle(f.h,&info) ||
       (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_OFFLINE)) ||
       info.nFileSizeHigh || info.nFileSizeLow<12 || info.nFileSizeLow>32*1024*1024) return {};
    Bytes data(info.nFileSizeLow);
    DWORD n=0;
    if(!ReadFile(f.h,data.data(),info.nFileSizeLow,&n,nullptr) || n!=data.size()) return {};
    return data;
}
wstring digest(const Bytes& data) {
    HCRYPTPROV provider=0; HCRYPTHASH hash=0;
    BYTE value[32]; DWORD length=sizeof(value);
    bool ok=CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT) &&
            CryptCreateHash(provider,CALG_SHA_256,0,0,&hash) &&
            CryptHashData(hash,data.data(),DWORD(data.size()),0) &&
            CryptGetHashParam(hash,HP_HASHVAL,value,&length,0) && length==32;
    if(hash) CryptDestroyHash(hash);
    if(provider) CryptReleaseContext(provider,0);
    if(!ok) throw runtime_error("无法校验字体文件，请检查系统加密服务。");
    wstring result;
    for(auto b:value) {
        constexpr auto digits=L"0123456789abcdef";
        result+=digits[b>>4];result+=digits[b&15];
    }
    return result;
}
bool contains(const Names& names,const wstring& face) {
    return any_of(names.begin(),names.end(),[&](auto& n){return sameFamily(n,face);});
}
int CALLBACK enumerate(const LOGFONTW* f,const TEXTMETRICW*,DWORD,LPARAM ptr) {
    if(f->lfFaceName[0]!=L'@') reinterpret_cast<Names*>(ptr)->push_back(f->lfFaceName);
    return 1;
}
Names installed() {
    Names result;
    LOGFONTW query{};query.lfCharSet=DEFAULT_CHARSET;
    auto dc=GetDC(nullptr);
    if(!dc) throw runtime_error("无法检测系统字体。");
    EnumFontFamiliesExW(dc,&query,enumerate,(LPARAM)&result,0);
    ReleaseDC(nullptr,dc);
    if(result.empty()) throw runtime_error("无法枚举系统字体。");
    return result;
}
void notify() {
    DWORD_PTR ignored;
    SendMessageTimeoutW(HWND_BROADCAST,WM_FONTCHANGE,0,0,SMTO_ABORTIFHUNG|SMTO_NORMAL,250,&ignored);
}
wstring join(const wstring& dir,const wstring& name) {
    return dir+(dir.back()==L'\\'?L"":L"\\")+name;
}
int CALLBACK initialFolder(HWND h,UINT msg,LPARAM,LPARAM path) {
    if(msg==BFFM_INITIALIZED) SendMessageW(h,BFFM_SETSELECTIONW,TRUE,path);
    return 0;
}
}

wstring defaultDirectory() {
    auto p=exePath();return p.substr(0,p.find_last_of(L'\\')+1)+L"fonts";
}
wstring chooseDirectory(HWND owner,const wstring& current) {
    BROWSEINFOW bi{};
    bi.hwndOwner=owner;bi.lpszTitle=L"选择包含已授权 TTF 或 OTF 字体的本地文件夹";
    bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE|BIF_EDITBOX;
    bi.lpfn=initialFolder;bi.lParam=(LPARAM)current.c_str();
    wchar_t path[MAX_PATH]={};
    auto pidl=SHBrowseForFolderW(&bi);
    if(!pidl) return {};
    bool ok=SHGetPathFromIDListW(pidl,path);
    CoTaskMemFree(pidl);
    if(!ok || !local(path)) throw runtime_error("请选择本机磁盘或 U 盘中的文件夹。");
    return path;
}
Catalog inspect(const Names& requested) {
    Catalog result;
    auto names=installed();
    for(auto& face:requested) {
        Row row{face};
        row.temporary=any_of(loaded.begin(),loaded.end(),[&](auto& f){return contains(f.names,face);});
        row.available=contains(names,face);
        if(!row.available) {
            auto alt=substitute(face);
            if(!alt.empty() && contains(names,alt)) row.replacement=alt;
        }
        result.rows.push_back(row);
    }
    return result;
}
void scan(Catalog& catalog,const wstring& dir) {
    if(all_of(catalog.rows.begin(),catalog.rows.end(),[](auto& row){return row.available;})) {
        catalog.hint=L"当前模板所需字体均可用。";return;
    }
    if(!local(dir)) {catalog.hint=L"请选择本机磁盘或 U 盘中的字体目录。";return;}
    WIN32_FIND_DATAW entry{};
    struct Search {HANDLE h; ~Search(){if(h!=INVALID_HANDLE_VALUE) FindClose(h);}};
    Search files{FindFirstFileW(join(dir,L"*").c_str(),&entry)};
    if(files.h==INVALID_HANDLE_VALUE) {
        catalog.hint=L"未找到字体目录或无法读取。请将字体放到 EXE 旁的 fonts 文件夹，或选择其他目录。";return;
    }
    vector<wstring> paths;
    size_t total=0;
    do {
        if(ext(entry.cFileName).empty() || (entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)) continue;
        if(entry.nFileSizeHigh || entry.nFileSizeLow>32*1024*1024 ||
           (entry.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_OFFLINE))) {++catalog.skipped;continue;}
        if(paths.size()>=256 || entry.nFileSizeLow>512*1024*1024-total) {
            catalog.hint=L"目录过大，请单独选择只含所需字体的文件夹。";return;
        }
        total+=entry.nFileSizeLow;
        paths.push_back(join(dir,entry.cFileName));
    } while(FindNextFileW(files.h,&entry));
    sort(paths.begin(),paths.end());
    for(auto& path:paths) {
        auto names=families(readFont(path));
        if(names.empty()){++catalog.skipped;continue;}
        for(auto& row:catalog.rows)
            if(!row.available && row.file.empty() && contains(names,row.face)) row.file=path;
    }
    catalog.hint=paths.empty()?L"请选择含有已授权字体的文件夹，支持常规字形的 .ttf 和 .otf。":
        L"按字体内部名称匹配，跳过已有字体。同名字体取文件名排序第一项。";
    if(catalog.skipped) catalog.hint+=L"  已跳过 "+to_wstring(catalog.skipped)+L" 个文件。";
}
bool hasTemporary(){return !loaded.empty();}
bool unloadTemporary() {
    auto before=loaded.size();
    loaded.erase(remove_if(loaded.begin(),loaded.end(),[](auto& f){
        return RemoveFontResourceW(f.path.c_str())!=0;
    }),loaded.end());
    if(before!=loaded.size()) notify();
    return loaded.empty();
}
wstring loadTemporary(HWND owner,const Catalog& catalog) {
    wstring summary;
    for(auto& r:catalog.rows) if(!r.file.empty()) summary+=L"\n"+r.face+L"  ·  "+r.file;
    if(summary.empty() || MessageBoxW(owner,(L"将为当前会话临时加载以下字体。请确认来源可信且有权使用。\n"
        L"使用 WPS 期间请保持本程序运行，退出时将尝试卸载。\n"+summary).c_str(),
        L"临时加载字体",MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK) return L"已取消。";
    size_t count=0,failed=0;
    auto names=installed();
    for(auto& row:catalog.rows) {
        if(row.file.empty() || contains(names,row.face)) continue;
        auto faces=families(readFont(row.file));
        if(!contains(faces,row.face) || AddFontResourceW(row.file.c_str())<=0) {++failed;continue;}
        if(!contains(installed(),row.face)) {
            RemoveFontResourceW(row.file.c_str());++failed;continue;
        }
        names.insert(names.end(),faces.begin(),faces.end());
        loaded.push_back({row.file,std::move(faces)});++count;
    }
    if(count) notify();
    return L"临时加载 "+to_wstring(count)+L" 个，失败 "+to_wstring(failed)+L" 个。如未显示，请重启 WPS。";
}

// Pass a bounded list of file hashes and expected families across UAC. The
// elevated process chooses its own destination and validates the bytes again.
HANDLE launchInstall(HWND owner,const Catalog& catalog) {
    wstring args=L"--install-fonts";
    set<wstring> files;
    for(auto& row:catalog.rows) {
        if(row.file.empty() || !files.insert(row.file).second) continue;
        auto bytes=readFont(row.file);
        if(!contains(families(bytes),row.face) || row.face.find(L'"')!=wstring::npos ||
           row.face.back()==L'\\') throw runtime_error("字体已变化或名称无效，请重新检测。");
        args+=L" \""+row.file+L"\" \""+row.face+L"\" "+digest(bytes);
    }
    if(files.empty()) return nullptr;
    auto path=exePath();
    SHELLEXECUTEINFOW sei{sizeof(sei)};
    sei.fMask=SEE_MASK_NOCLOSEPROCESS|SEE_MASK_NOASYNC;
    sei.hwnd=owner;sei.lpVerb=L"runas";sei.lpFile=path.c_str();sei.lpParameters=args.c_str();
    sei.nShow=SW_SHOWNORMAL;
    if(!ShellExecuteExW(&sei) || !sei.hProcess) {
        if(GetLastError()==ERROR_CANCELLED) return nullptr;
        throw runtime_error("无法启动管理员安装，请使用临时加载或联系管理员。");
    }
    return sei.hProcess;
}
namespace {
struct Request {wstring path, face, sha;};
bool installOne(const Request& r) {
    auto bytes=readFont(r.path);
    auto faces=families(bytes);
    if(!contains(faces,r.face) || digest(bytes)!=r.sha) return false;
    auto existing=installed();
    if(contains(existing,r.face)) return true;
    for(auto& name:faces) if(contains(existing,name)) return false;

    wchar_t windows[MAX_PATH];
    auto len=GetSystemWindowsDirectoryW(windows,MAX_PATH);
    if(!len || len>=MAX_PATH) return false;
    wstring filename=L"GW-"+r.sha+ext(r.path);
    wstring dest=join(windows,L"Fonts\\")+filename;
    struct Key {HKEY h=nullptr; ~Key(){if(h) RegCloseKey(h);}} key;
    if(RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts",
            0,KEY_QUERY_VALUE|KEY_SET_VALUE|KEY_WOW64_64KEY,&key.h)!=ERROR_SUCCESS) return false;
    const wstring suffix=ext(r.path)==L".ttf"?L" (TrueType)":L" (OpenType)";
    auto value=r.face+suffix;
    for(auto& face:faces) {
        for(auto tag:{L" (TrueType)",L" (OpenType)"})
            if(RegQueryValueExW(key.h,(face+tag).c_str(),nullptr,nullptr,nullptr,nullptr)!=ERROR_FILE_NOT_FOUND)
                return false;
    }
    if(RegQueryValueExW(key.h,value.c_str(),nullptr,nullptr,nullptr,nullptr)!=ERROR_FILE_NOT_FOUND) return false;
    HANDLE h=CreateFileW(dest.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(h==INVALID_HANDLE_VALUE) return false;
    DWORD n=0;
    bool written=WriteFile(h,bytes.data(),DWORD(bytes.size()),&n,nullptr) && n==bytes.size() && FlushFileBuffers(h);
    if(!CloseHandle(h) || !written || AddFontResourceW(dest.c_str())<=0) {
        DeleteFileW(dest.c_str());return false;
    }
    bool ok=false;
    try {
        ok=contains(installed(),r.face) &&
            RegSetValueExW(key.h,value.c_str(),0,REG_SZ,(const BYTE*)filename.c_str(),
                DWORD((filename.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
    } catch(...) {ok=false;}
    if(!ok) {RemoveFontResourceW(dest.c_str());DeleteFileW(dest.c_str());}
    return ok;
}
}
int install(int argc,wchar_t** argv) {
    if(argc<5 || argc>2+3*int(size(slots)) || (argc-2)%3) return 1;
    vector<Request> items;
    wstring summary;
    for(int i=2;i<argc;i+=3) {
        Request r{argv[i],argv[i+1],argv[i+2]};
        if(r.face.empty() || r.face.size()>=LF_FACESIZE || r.sha.size()!=64 ||
           r.face.find_first_of(L"\r\n\t\"\\")!=wstring::npos || !local(r.path)) return 1;
        auto bytes=readFont(r.path);
        if(!contains(families(bytes),r.face) || digest(bytes)!=r.sha) return 1;
        summary+=L"\n"+r.face+L"  ·  "+r.path;
        items.push_back(std::move(r));
    }
    if(MessageBoxW(nullptr,(L"为此电脑上的所有用户永久安装以下字体？\n"
       L"请确认文件来源可信且有权安装。程序不会覆盖已有字体。\n"+summary).c_str(),
       L"公文排版助手 · 确认安装",MB_OKCANCEL|MB_ICONQUESTION|MB_SETFOREGROUND|MB_DEFBUTTON2)!=IDOK)
        return ERROR_CANCELLED;
    wstring failed;
    for(auto& request:items) if(!installOne(request)) failed+=L"\n"+request.face;
    notify();
    if(failed.empty()) return 0;
    MessageBoxW(nullptr,(L"以下字体未完成安装，请检查文件、同名字体和系统权限。"+failed).c_str(),
                L"公文排版助手",MB_OK|MB_ICONWARNING|MB_SETFOREGROUND);
    return 1;
}
}
