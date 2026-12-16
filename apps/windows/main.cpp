#include "gongwen.h"
#include "fonts.h"
#include "settings.h"
#include "json.hpp"
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <process.h>
#include <algorithm>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>
using namespace std;
using Json=nlohmann::json;
namespace {
constexpr wchar_t title[]=L"公文排版助手 1.2.0";
constexpr UINT progress=WM_APP+1,finished=WM_APP+2;
enum Id {Add=10,Clear,Preview,Remove,Start,Settings,Open,SaveRoles,CancelRoles,Role,
         Paragraphs,Page,Grid,Footer,Queue,Detail,Status,Fonts,FontList,Folder,Rescan,TempLoad,Install,Back,Replace,UseDefault,Profile,Help};
constexpr COLORREF navy=RGB(20,51,85),blue=RGB(19,93,168),muted=RGB(86,104,128),white=RGB(255,255,255);
HWND win;
HFONT normal,strong,heading,small;
int dpi=96;
bool busy=false,review=false;
wstring missing,notice,fontDir,fontCounts;
bool managing=false;
HANDLE installer=nullptr;
fontui::Catalog catalog;
void checkFonts();
void showFonts(const wstring& msg=L"");
Json effectiveTemplate();
struct Job {
    wstring path,output,status=L"待处理",info;
    Json roles=Json::object();
    FILETIME stamp{};
};
vector<Job> jobs;
int current=-1;
Json tpl,lines,edits;
settings::Store store;
vector<wstring> profileNames;
struct Choice {const char *id; const wchar_t *label;};
const Choice choices[]={{"title",L"主标题"},{"subtitle",L"副标题 / 引言"},
    {"chapterNumber",L"章节编号"},{"chapter",L"章节标题"},{"recipient",L"主送机关"},{"body",L"正文"},
    {"heading1",L"一级标题"},{"heading2",L"二级标题"},{"inline2",L"二级标题＋正文"},{"heading3",L"三级标题"},{"heading4",L"四级标题"},
    {"attachment",L"附件说明"},{"signature",L"发文机关署名"},{"date",L"成文日期"},
    {"number",L"发文字号"},{"signer",L"签发人"},{"mark",L"份号 / 密级 / 紧急程度"},
    {"issuer",L"原有红头（保留）"},{"keep",L"保留原格式"}};
int px(int n){return MulDiv(n,dpi,96);}
RECT rect(int x,int y,int w,int h){return {px(x),px(y),px(x+w),px(y+h)};}
HWND item(int id){return GetDlgItem(win,id);}
wstring wide(const string &s) {
    if(s.empty()) return {};
    int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,nullptr,0);
    if(n<=0) return {};
    wstring t(n,L'\0'); MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,t.data(),n);t.pop_back();return t;
}
wstring fileName(const wstring &s){return s.substr(s.find_last_of(L"\\/")+1);}
void message(const wstring &s,bool error=false){MessageBoxW(win,s.c_str(),title,MB_OK|(error?MB_ICONWARNING:MB_ICONINFORMATION));}
void status(const wstring &s){SetWindowTextW(item(Status),s.c_str());}
void label(HDC dc,RECT area,const wstring &s,HFONT f,COLORREF color,UINT align=DT_LEFT) {
    SelectObject(dc,f);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);
    DrawTextW(dc,s.c_str(),-1,&area,align|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS|DT_NOPREFIX);
}
void box(HDC dc,RECT rc,COLORREF bg) {
    SetDCBrushColor(dc,bg);FillRect(dc,&rc,(HBRUSH)GetStockObject(DC_BRUSH));
}
void draw(HWND h) {
    PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);
    RECT rc; GetClientRect(h,&rc);box(dc,rc,white);
    box(dc,rect(0,0,822,78),RGB(238,245,252));
    auto icon=(HICON)GetClassLongPtrW(h,GCLP_HICON);
    DrawIconEx(dc,px(21),px(16),icon,px(46),px(46),0,nullptr,DI_NORMAL);
    label(dc,rect(80,9,440,36),managing?L"字体管理":review?L"段落识别预览":title,heading,navy);
    label(dc,rect(81,42,540,23),managing?L"离线字体包    /    仅处理模板缺失的字体    /    仅使用可信且已授权的文件":review?L"选择一行，用下方菜单修正类型。未列出的复杂段落保留原样。":L"本地离线处理    /    DOCX    /    另存副本",small,muted);
    if(managing) {
        label(dc,rect(24,87,508,36),L"目录  "+fontDir,small,navy,DT_PATH_ELLIPSIS);
        label(dc,rect(24,341,772,31),fontCounts,strong,navy);
        label(dc,rect(24,371,774,25),catalog.hint,small,muted);
        label(dc,rect(24,427,774,25),L"临时加载期间请保持程序开启。永久安装需要管理员权限。若字体未显示，请重启 WPS。",small,muted);
    } else if(!review){
        label(dc,rect(24,90,370,34),L"文档队列   "+to_wstring(jobs.size()),strong,navy);
        label(dc,rect(24,325,94,32),L"排版模板",strong,navy);
        auto &body=tpl.at("body");
        wchar_t summary[96],tracking[32];
        swprintf(tracking,32,L"字距 %+g 磅",body.at("char_spacing").get<double>());
        swprintf(summary,96,L"正文 %g 磅    行距 %g 磅    %ls",body.at("size").get<double>(),
            body.at("line_spacing").get<double>(),tpl.at("options").at("grid").get<bool>()?L"网格字距":body.at("char_spacing")==0?L"标准字距":tracking);
        label(dc,rect(453,325,345,32),summary,small,muted,DT_RIGHT);
        label(dc,rect(24,401,770,25),notice,small,missing.empty()?muted:RGB(158,88,13));
        label(dc,rect(24,428,772,24),L"输出到原目录，文件名追加“_已排版”。重名自动编号，双击已完成的行可打开副本。",small,muted);
        if(jobs.empty()) {
            box(dc,rect(24,135,774,181),RGB(246,249,253));
            label(dc,rect(30,182,762,42),L"将 DOCX 文件拖到这里",strong,blue,DT_CENTER);
            label(dc,rect(30,224,762,28),L"也可以点击右上角「添加文件」多选文档",normal,muted,DT_CENTER);
        }
    } else {
        label(dc,rect(24,86,772,32),fileName(jobs[current].path),strong,navy);
        label(dc,rect(24,415,114,32),L"所选段落类型",normal,navy);
    }
    box(dc,rect(24,463,774,1),RGB(220,229,238));
    EndPaint(h,&ps);
}
void button(DRAWITEMSTRUCT *di) {
    bool main=di->CtlID==Install || di->CtlID==Start || di->CtlID==SaveRoles || di->CtlID==Add;
    bool disabled=di->itemState&ODS_DISABLED,pressed=di->itemState&ODS_SELECTED;
    auto dc=di->hDC;auto r=di->rcItem;
    COLORREF bg=disabled?RGB(239,242,246):pressed?RGB(12,65,119):main?blue:RGB(230,239,249);
    SelectObject(dc,GetStockObject(NULL_PEN)); SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,bg);RoundRect(dc,r.left,r.top,r.right,r.bottom,px(9),px(9));
    wchar_t text[100]={};GetWindowTextW(di->hwndItem,text,100);
    label(dc,r,text,main?strong:normal,disabled?RGB(147,159,174):main||pressed?white:blue,DT_CENTER);
    if(di->itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(dc,&r);}
}
int selected(int id){return ListView_GetNextItem(item(id),-1,LVNI_SELECTED);}
void cell(int id,int i,int col,const wstring &s) {
    LVITEMW row{}; row.mask=LVIF_TEXT;row.iItem=i;row.iSubItem=col;row.pszText=const_cast<wchar_t*>(s.c_str());
    if(!col) ListView_InsertItem(item(id),&row);
    else ListView_SetItem(item(id),&row);
}
void selectRow(int id,int i) {
    ListView_SetItemState(item(id),i,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
    ListView_EnsureVisible(item(id),i,FALSE);
}
void enableActions(){
    int i=selected(Queue);
    for(int id:{Add,Clear,Settings,Profile,Help,Fonts,Paragraphs,Grid,Page,Footer}) EnableWindow(item(id),!busy);
    EnableWindow(item(Start),!busy&&!jobs.empty());
    EnableWindow(item(Remove),!busy&&i>=0);
    EnableWindow(item(Preview),!busy&&i>=0);
    EnableWindow(item(Open),!busy&&i>=0&&i<(int)jobs.size()&&!jobs[i].output.empty());
}
void switchView(bool edit,bool fonts=false) {
    managing=fonts;
    review=edit;
    for(int id:{Add,Clear,Preview,Remove,Start,Settings,Profile,Help,Open,Fonts,Paragraphs,Page,Grid,Footer})
        ShowWindow(item(id),edit||fonts?SW_HIDE:SW_SHOW);
    for(int id:{FontList,Folder,UseDefault,Rescan,Replace,TempLoad,Install,Back})
        ShowWindow(item(id),fonts?SW_SHOW:SW_HIDE);
    SetWindowPos(item(Status),nullptr,px(24),px(484),px(fonts?374:470),px(41),SWP_NOZORDER);
    ShowWindow(item(Queue),!edit&&!fonts&&!jobs.empty()?SW_SHOW:SW_HIDE);
    for(int id:{Detail,Role,SaveRoles,CancelRoles}) ShowWindow(item(id),edit?SW_SHOW:SW_HIDE);
    DragAcceptFiles(win,!busy&&!review&&!fonts);enableActions();
    InvalidateRect(win,nullptr,TRUE);
}
void refresh(int focus=0) {
    ListView_DeleteAllItems(item(Queue));
    int i=0;
    for(auto &job:jobs) {
        cell(Queue,i,0,fileName(job.path));cell(Queue,i,1,job.status);
        cell(Queue,i,2,job.info.empty()?job.path:job.info);++i;
    }
    if(i) selectRow(Queue,min(focus,i-1));
    switchView(false);
}
void addFiles(const vector<wstring> &paths) {
    if(paths.empty()) return;
    int start=jobs.size(),bad=0;
    for(auto &s:paths) {
        if(s.size()<6 || _wcsicmp(s.c_str()+s.size()-5,L".docx") || fileName(s).find(L"~$")==0){++bad;continue;}
        if(none_of(jobs.begin(),jobs.end(),[&](auto &j){return !_wcsicmp(j.path.c_str(),s.c_str());}))
            jobs.push_back(Job{s});
    }
    refresh(start);
    status(bad?L"已跳过非 DOCX 或临时文件，请用 WPS 另存为 DOCX。":L"选中一份文档可预览段落类型。");
}
vector<wstring> choose() {
    vector<wchar_t> buf(65536);
    OPENFILENAMEW of{};of.lStructSize=sizeof(of);of.hwndOwner=win;
    of.lpstrFilter=L"Word 文档 (*.docx)\0*.docx\0";
    of.lpstrFile=buf.data();of.nMaxFile=buf.size();
    of.Flags=OFN_FILEMUSTEXIST|OFN_EXPLORER|OFN_NOCHANGEDIR|OFN_ALLOWMULTISELECT;
    if(!GetOpenFileNameW(&of)) return {};
    wstring first=buf.data();
    wchar_t *p=buf.data()+first.size()+1;
    if(!*p) return {first};
    vector<wstring> out;
    while(*p){out.push_back(first+L"\\"+p);p+=wcslen(p)+1;}
    return out;
}
struct Handle {
    HANDLE h;
    ~Handle(){if(h!=INVALID_HANDLE_VALUE) CloseHandle(h);}
};
vector<unsigned char> readFile(const wstring &path,FILETIME &stamp,DWORD limit=100*1024*1024) {
    Handle f{CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr)};
    if(f.h==INVALID_HANDLE_VALUE) throw runtime_error("无法读取，请关闭占用文件的程序或缩短路径");
    LARGE_INTEGER size{};
    if(!GetFileSizeEx(f.h,&size) || size.QuadPart<1 || size.QuadPart>limit) throw runtime_error("文件为空或超过大小限制");
    GetFileTime(f.h,nullptr,nullptr,&stamp);
    vector<unsigned char> data((size_t)size.QuadPart);
    DWORD read=0;
    if(!ReadFile(f.h,data.data(),DWORD(data.size()),&read,nullptr) || read!=data.size()) throw runtime_error("读取文件失败");
    return data;
}
wstring save(const wstring &src,const unsigned char *data,size_t len) {
    wstring base=src.substr(0,src.size()-5)+L"_已排版";
    for(int i=0;i<10000;i++) {
        wstring path=base+(i?L" ("+to_wstring(i)+L")":L"")+L".docx";
        HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE) {
            if(GetLastError()==ERROR_FILE_EXISTS || GetLastError()==ERROR_ALREADY_EXISTS) continue;
            throw runtime_error("原目录不可写或路径过长，请移到可写目录");
        }
        DWORD written=0;
        bool ok=data && len && WriteFile(f,data,DWORD(len),&written,nullptr) && written==len && FlushFileBuffers(f);
        if(!CloseHandle(f) || !ok){DeleteFileW(path.c_str());throw runtime_error("保存失败，请检查剩余空间");}
        return path;
    }
    throw runtime_error("输出文件重名过多");
}
struct Result {
    gw_result value{};
    ~Result(){gw_release(&value);}
};
Json run(Job &j,Json options,bool inspect) {
    FILETIME stamp{};
    auto input=readFile(j.path,stamp);
    if(!inspect && !j.roles.empty() && CompareFileTime(&stamp,&j.stamp)!=0)
        throw runtime_error("原文已更改，请重新预览并确认");
    if(inspect && CompareFileTime(&stamp,&j.stamp)!=0) j.roles=Json::object();
    if(inspect) j.stamp=stamp;
    options["inspect"]=inspect;
    if(!inspect) options["roles"]=j.roles;
    Result result;
    auto &r=result.value;
    int rc=gw_format(input.data(),input.size(),options.dump().c_str(),&r);
    if(!r.report) throw runtime_error("内存不足，无法排版");
    auto report=Json::parse(r.report);
    if(rc) throw runtime_error(report.value("error","无法处理文档"));
    if(!inspect) {
        j.output=save(j.path,r.data,r.size);
        j.status=L"完成 · "+to_wstring(report["paragraphs"].get<int>())+L" 段";
        j.info=fileName(j.output);
        for(auto &w:report["warnings"]) j.info=L"提示："+wide(w.get<string>())+L"  "+j.info;
    }
    return report;
}
struct Batch {vector<Job> inputs;Json options;};
struct Update {int index;Job job;};
unsigned __stdcall processBatch(void *param) {
    unique_ptr<Batch> batch((Batch*)param);
    int failed=0,i=0;
    for(auto &j:batch->inputs) {
        j.output.clear();
        try {run(j,batch->options,false);}
        catch(const exception &e){j.status=L"未处理";j.info=wide(e.what());++failed;}
        auto change=new Update{i++,std::move(j)};
        if(!PostMessageW(win,progress,0,(LPARAM)change)) delete change;
    }
    PostMessageW(win,finished,failed,0);return 0;
}
void start() {
    checkFonts();
    Json opt={{"template",effectiveTemplate()}};
    bool any=false;
    for(auto [id,key]:initializer_list<pair<int,const char*>>{{Paragraphs,"paragraphs"},{Page,"page"},{Grid,"grid"},{Footer,"footer"}}) {
        bool yes=IsDlgButtonChecked(win,id)==BST_CHECKED;
        opt[key]=yes;any|=yes;
    }
    if(!any){message(L"请至少选择一项排版内容。");return;}
    if(!missing.empty() && (opt.at("paragraphs").get<bool>() || opt.at("footer").get<bool>())) {
        wstring prompt=L"当前系统缺少模板字体："+missing+
            L"\n\nWPS 可能使用其他字体，字形和分页可能改变。\n选择“是”打开字体管理，选择“否”继续排版。";
        int answer=MessageBoxW(win,prompt.c_str(),title,MB_YESNOCANCEL|MB_ICONWARNING);
        if(answer==IDYES) {showFonts();SetFocus(item(FontList));return;}
        if(answer!=IDNO) return;
    }
    auto work=new Batch{jobs,opt};
    busy=true;switchView(false);status(L"正在排版，请稍候…");
    auto thread=(HANDLE)_beginthreadex(nullptr,0,processBatch,work,0,nullptr);
    if(thread) CloseHandle(thread);
    else {delete work;busy=false;switchView(false);status(L"无法启动处理任务。");}
}
string roleKey(int i){return to_string(lines[i].at("index").get<int>());}
int choiceIndex(int i){
    string role=edits.value(roleKey(i),lines[i].at("role").get<string>());
    for(int j=0;j<(int)size(choices);j++) if(role==choices[j].id) return j;
    return 0;
}
void preview(int i) {
    if(i<0) return;
    SetCursor(LoadCursorW(nullptr,IDC_WAIT));
    auto report=run(jobs[i],Json::object(),true);
    lines =std::move(report["lines"]);edits=jobs[i].roles;
    if(lines.empty()){message(L"没有可编辑段落。表格、图片、修订等内容会自动保留。");return;}
    current=i;
    auto list=item(Detail);
    SendMessageW(list,WM_SETREDRAW,FALSE,0);ListView_DeleteAllItems(list);
    for(int k=0;k<(int)lines.size();k++) {
        cell(Detail,k,0,to_wstring(lines[k]["index"].get<int>()+1));
        cell(Detail,k,1,choices[choiceIndex(k)].label);
        cell(Detail,k,2,wide(lines[k].at("text").get<string>()));
    }
    SendMessageW(list,WM_SETREDRAW,TRUE,0);
    switchView(true);selectRow(Detail,0);SetFocus(list);
    status(L"确认后返回队列，点击「一键排版」生成副本。");
}
void openResult(int i) {
    if(i<0 || jobs[i].output.empty()) return;
    if((INT_PTR)ShellExecuteW(win,L"open",jobs[i].output.c_str(),nullptr,nullptr,SW_SHOWNORMAL)<=32)
        message(L"未找到可用的默认程序，请用 WPS 打开文件。\n"+jobs[i].output);
}
bool replaceFonts(){return IsDlgButtonChecked(win,Replace)==BST_CHECKED;}
string utf8(const wstring& text) {
    int n=WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    string bytes(n,0);
    WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),bytes.data(),n,nullptr,nullptr);
    return bytes;
}
Json effectiveTemplate() {
    auto result=tpl;
    if(replaceFonts()) for(auto key:gw::fonts::slots) {
        auto name=wide(tpl.at(key).at("font").get<string>());
        for(auto& r:catalog.rows) if(!r.replacement.empty() && gw::fonts::sameFamily(name,r.face))
            result[key]["font"]=utf8(r.replacement);
    }
    return result;
}
void checkFonts(){
    gw::fonts::Names requested;
    for(auto key:gw::fonts::slots) {
        auto text=tpl.at(key).at("font").get<string>();
        auto f=wide(text);
        if(f.empty() || f.size()>=LF_FACESIZE || text.find(char(0))!=string::npos ||
           f.find_first_of(L"\r\n\t")!=wstring::npos) throw runtime_error("模板字体名称无效");
        if(none_of(requested.begin(),requested.end(),[&](auto& n){return gw::fonts::sameFamily(f,n);}))
            requested.push_back(f);
    }
    catalog=fontui::inspect(requested);
    missing.clear();
    for(auto& r:catalog.rows) if(!r.available) {
        missing+=L"  "+r.face;
        if(replaceFonts() && !r.replacement.empty()) missing+=L" → "+r.replacement;
    }
    if(missing.empty()) notice=fontui::hasTemporary()?L"字体已就绪。临时加载期间请保持程序运行。":L"模板字体已检测到。自定义页脚和复杂段落将受到保护。";
    else notice=(replaceFonts()?L"缺少字体，箭头表示副本采用的替代字体：":L"缺少字体，点击「字体管理」处理：")+missing;
    InvalidateRect(win,nullptr,TRUE);
}
void showFonts(const wstring& msg) {
    checkFonts();
    SetCursor(LoadCursorW(nullptr,IDC_WAIT));
    fontui::scan(catalog,fontDir);
    int i=0,found=0,available=0,temp=0;
    ListView_DeleteAllItems(item(FontList));
    for(auto& r:catalog.rows) {
        cell(FontList,i,0,r.face);
        cell(FontList,i,1,r.available?(r.temporary?L"临时加载":L"已安装"):L"缺失");
        cell(FontList,i,2,r.available?L"—":r.file.empty()?L"未找到匹配文件":fileName(r.file));
        cell(FontList,i,3,r.replacement.empty()?L"—":r.replacement+(replaceFonts()?L"（启用）":L"（可选）"));
        available+=r.available;temp+=r.temporary && r.available;found+=!r.file.empty();++i;
    }
    fontCounts=L"已安装 "+to_wstring(available-temp)+L"    临时 "+to_wstring(temp)+
        L"    缺失 "+to_wstring(i-available)+L"    匹配文件 "+to_wstring(found);
    switchView(false,true);
    SetWindowTextW(item(TempLoad),fontui::hasTemporary()?L"卸载临时字体":L"临时加载");
    EnableWindow(item(TempLoad),found || fontui::hasTemporary());
    EnableWindow(item(Install),found!=0);
    status(msg.empty()?(found?L"请核对字体名称与文件，再选择加载方式。":fontui::hasTemporary()?L"如需永久安装，先卸载临时字体。":i==available?L"无需安装字体。":L"未匹配的字体将保留模板名称或按勾选项替代。"):msg);
    SetCursor(LoadCursorW(nullptr,IDC_ARROW));
}
void fontCommand(int id) {
    if(installer) return;
    switch(id) {
        case Folder:{
            auto path=fontui::chooseDirectory(win,fontDir);
            if(!path.empty()) {fontDir=path;showFonts();}
            break;
        }
        case UseDefault:fontDir=fontui::defaultDirectory();showFonts();break;
        case Rescan:showFonts();break;
        case Replace:showFonts(replaceFonts()?L"仅在新副本写入列表中已启用的替代字体。":L"已关闭替代，保留模板中的字体名称。");break;
        case TempLoad:
            if(fontui::hasTemporary()) showFonts(fontui::unloadTemporary()?L"已卸载临时字体。":L"部分字体未能卸载，请关闭 WPS 重试。");
            else showFonts(fontui::loadTemporary(win,catalog));
            break;
        case Install:
            if(!SetTimer(win,1,300,nullptr)) throw runtime_error("无法监测安装进度。");
            try {installer=fontui::launchInstall(win,catalog);}
            catch(...){KillTimer(win,1);throw;}
            if(!installer) {KillTimer(win,1);showFonts(L"已取消安装。");break;}
            for(int k:{Folder,UseDefault,Rescan,Replace,TempLoad,Install,Back}) EnableWindow(item(k),FALSE);
            status(L"请在管理员窗口中核对并确认安装。");
            break;
        case Back:checkFonts();switchView(false);SetFocus(item(Fonts));
            status(replaceFonts()?L"已启用字体替代，仅本次运行有效。":L"排版将使用模板指定的字体。");break;
    }
}
void finishInstall() {
    if(!installer || WaitForSingleObject(installer,0)==WAIT_TIMEOUT) return;
    KillTimer(win,1);
    DWORD code=1;GetExitCodeProcess(installer,&code);CloseHandle(installer);installer=nullptr;
    for(int k:{Folder,UseDefault,Rescan,Replace,TempLoad,Install,Back}) EnableWindow(item(k),TRUE);
    showFonts(code==ERROR_CANCELLED?L"已取消安装。":code?L"部分字体安装失败。请核对列表并检查权限、文件和同名字体。":
        L"已完成安装并重新检测。如未显示，请重启 WPS。");
}
void syncTemplate(){
    auto list=item(Profile);
    profileNames=store.names();
    auto currentName=wide(tpl.at("name"));
    if(find(profileNames.begin(),profileNames.end(),currentName)==profileNames.end())profileNames.push_back(currentName);
    ComboBox_ResetContent(list);
    for(size_t i=0;i<profileNames.size();i++){
        ComboBox_AddString(list,profileNames[i].c_str());
        if(profileNames[i]==currentName)ComboBox_SetCurSel(list,i);
    }
    for(auto [id,k]:initializer_list<pair<int,const char*>>{{Paragraphs,"paragraphs"},{Page,"page"},{Grid,"grid"},{Footer,"footer"}})
        CheckDlgButton(win,id,tpl.at("options").at(k).get<bool>()?BST_CHECKED:BST_UNCHECKED);
    checkFonts();
}
void changeProfile(){
    int i=ComboBox_GetCurSel(item(Profile));
    if(i<0 || i>=int(profileNames.size()) || profileNames[i]==wide(tpl.at("name")))return;
    try{
        auto next=store.load(profileNames[i]);
        store.select(next);
        tpl=std::move(next);syncTemplate();status(L"已切换模板，下次启动自动使用。");
    }catch(...){syncTemplate();throw;}
}
void quickChange(int id){
    auto next=tpl;
    auto key=id==Grid?"grid":id==Footer?"footer":id==Paragraphs?"paragraphs":"page";
    next["options"][key]=IsDlgButtonChecked(win,id)==BST_CHECKED;
    try{store.save(next,true);status(L"已记住当前模板的排版选项。");}
    catch(const exception &e){status(L"选项仅本次有效。"+wide(e.what()));}
    tpl=std::move(next);InvalidateRect(win,nullptr,FALSE);
}
void help(){
    message(L"公文排版助手 1.2.0\n\n拖入 DOCX，核对「识别预览」，点击「一键排版」另存副本。\n"
        L"默认正文三号、固定行距 30 磅、标准字距，主标题 35 磅。网格开启时正文手动字距暂停使用。\n\n"
        L"在「排版设置」内编辑模板。修改名称即可另存，确认保存后下次自动使用。实际分页以 WPS 打印预览为准。\n\n"
        L"配置目录  "+store.directory+L"\n\n第三方组件  pugixml 1.15、miniz 3.0.2、nlohmann/json 3.11.3。许可见 licenses.txt。");
}
void initUI() {
    auto make=[](int id,const wchar_t *cls,const wchar_t *caption,DWORD style,int x,int y,int w,int h) {
        auto hwnd=CreateWindowExW(0,cls,caption,WS_CHILD|WS_VISIBLE|style,px(x),px(y),px(w),px(h),win,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        if(!hwnd) throw runtime_error("无法创建窗口控件");
        SendMessageW(hwnd,WM_SETFONT,(WPARAM)(id==Status?small:normal),TRUE);return hwnd;
    };
    auto btn=[&](int id,const wchar_t *s,int x,int y,int width,int height=34) {
        make(id,L"BUTTON",s,BS_OWNERDRAW|WS_TABSTOP,x,y,width,height);
    };
    btn(Help,L"说明",583,21,74,37);
    btn(Settings,L"排版设置",670,21,128,37);
    make(Profile,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,121,329,327,255);
    btn(Add,L"＋ 添加文件",672,89,126);
    btn(Clear,L"清空",589,89,72);
    btn(Remove,L"移除",507,89,72);
    btn(Preview,L"识别预览",393,89,104);
    for(int id:{Queue,Detail}) {
        bool q=id==Queue;
        HWND list=make(id,WC_LISTVIEWW,L"",WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS,24,q?135:120,774,q?181:280);
        ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
        ListView_SetTextColor(list,navy);
        const wchar_t *cols[]={q?L"文档":L"序号",q?L"状态":L"类型",q?L"路径 / 结果":L"段落摘要"};
        int widths[]={q?255:60,q?126:165,q?365:521};
        for(int c=0;c<3;c++) {
            LVCOLUMNW v{};v.mask=LVCF_WIDTH|LVCF_TEXT;v.cx=px(widths[c]);v.pszText=(LPWSTR)cols[c];
            ListView_InsertColumn(list,c,&v);
        }
    }
    auto role=make(Role,L"COMBOBOX",L"",WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,144,417,242,300);
    for(auto &e:choices) ComboBox_AddString(role,e.label);
    btn(CancelRoles,L"取消",525,479,102,42);btn(SaveRoles,L"确认类型",639,479,159,42);
    int x=24;
    for(auto [id,s,w]:initializer_list<tuple<int,const wchar_t*,int>>{
        {Paragraphs,L"段落与字体",152},{Page,L"纸张与边距",150},{Grid,L"文档网格",140},{Footer,L"插入页码",132}}) {
        make(id,L"BUTTON",s,WS_TABSTOP|BS_AUTOCHECKBOX,x,362,w,30);
        CheckDlgButton(win,id,id==Grid?BST_UNCHECKED:BST_CHECKED);x+=w;
    }
    btn(Fonts,L"字体管理",689,359,109);
    btn(Back,L"返回队列",670,21,128,37);
    btn(UseDefault,L"默认目录",548,88,108);
    btn(Folder,L"选择文件夹…",666,88,132);
    auto list=make(FontList,WC_LISTVIEWW,L"",WS_TABSTOP|LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS,24,134,774,202);
    ListView_SetExtendedListViewStyle(list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
    ListView_SetTextColor(list,navy);
    int column=0;
    for(auto [name,width]:initializer_list<pair<const wchar_t*,int>>{
        {L"模板字体",184},{L"状态",107},{L"字体包文件",272},{L"替代字体",183}}) {
        LVCOLUMNW v{};v.mask=LVCF_WIDTH|LVCF_TEXT;v.cx=px(width);v.pszText=(LPWSTR)name;
        ListView_InsertColumn(list,column++,&v);
    }
    make(Replace,L"BUTTON",L"缺失时自动使用可用的替代字体（会写入新副本，仅本次运行有效）",WS_TABSTOP|BS_AUTOCHECKBOX,24,396,772,30);
    btn(Rescan,L"重新检测",407,479,96,42);
    btn(TempLoad,L"临时加载",513,479,121,42);
    btn(Install,L"一键安装缺失字体",644,479,154,42);
    fontDir=fontui::defaultDirectory();
    make(Status,L"STATIC",L"请添加 DOCX 文件，支持批量排版。",SS_LEFT|SS_NOPREFIX|SS_ENDELLIPSIS,24,484,470,41);
    btn(Open,L"打开副本",507,479,120,42);btn(Start,L"一键排版",639,479,159,42);
    syncTemplate();switchView(false);
    if(!store.warning.empty())status(store.warning);
}
void command(int id,int code) {
    if(busy) return;
    if(managing){fontCommand(id);return;}
    int i=selected(Queue);
    if(review) {
        int k=selected(Detail);
        if(id==Role && code==CBN_SELCHANGE && k>=0) {
            int j=ComboBox_GetCurSel(item(Role));
            if(j>=0){edits[roleKey(k)]=choices[j].id;cell(Detail,k,1,choices[j].label);}
        } else if(id==SaveRoles || id==CancelRoles) {
            if(id==SaveRoles){
                jobs[current].roles=edits;jobs[current].status=L"已确认";jobs[current].output.clear();
                jobs[current].info=L"手动指定 "+to_wstring(edits.size())+L" 段";
            }
            lines.clear();refresh(current);status(id==SaveRoles?L"已确认段落类型。":L"已取消本次修改。");
        }
        return;
    }
    switch(id) {
        case Add:addFiles(choose());break;
        case Clear:jobs.clear();refresh();status(L"已清空队列，磁盘文件未改动。");break;
        case Remove:if(i>=0){jobs.erase(jobs.begin()+i);refresh(i);}break;
        case Preview:preview(i);break;
        case Start:if(!jobs.empty()) start();break;
        case Settings:
            if(settings::edit(win,dpi,store,tpl)){syncTemplate();status(L"排版设置已保存并应用。");}
            break;
        case Help:help();break;
        case Profile:if(code==CBN_SELCHANGE)changeProfile();break;
        case Paragraphs:case Page:case Grid:case Footer:if(code==BN_CLICKED)quickChange(id);break;
        case Open:openResult(i);break;
        case Fonts:showFonts();SetFocus(item(FontList));break;
    }
}
LRESULT CALLBACK procedure(HWND h,UINT msg,WPARAM w,LPARAM l) {
    try {
        switch(msg) {
            case WM_CREATE:win=h;initUI();return 0;
            case WM_PAINT:draw(h);return 0;
            case WM_ERASEBKGND:return 1;
            case WM_DRAWITEM:button((DRAWITEMSTRUCT*)l);return TRUE;
            case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:
                SetTextColor((HDC)w,navy);SetBkColor((HDC)w,white);return (LRESULT)GetStockObject(WHITE_BRUSH);
            case WM_COMMAND:command(LOWORD(w),HIWORD(w));return 0;
            case WM_NOTIFY:{
                auto n=(NMHDR*)l;
                if(n->idFrom==Queue && n->code==LVN_ITEMCHANGED) enableActions();
                if(n->idFrom==Queue && n->code==NM_DBLCLK && !busy) {
                    int i=selected(Queue);
                    if(i>=0) {
                        if(!jobs[i].output.empty()) openResult(i);
                        else if(jobs[i].status==L"未处理") message(jobs[i].info,true);
                        else preview(i);
                    }
                }
                if(n->idFrom==Detail && n->code==LVN_ITEMCHANGED && review) {
                    int i=selected(Detail);
                    if(i>=0 && i<(int)lines.size()) ComboBox_SetCurSel(item(Role),choiceIndex(i));
                }
                break;
            }
            case WM_DROPFILES:{
                auto d=(HDROP)w;vector<wstring> paths;
                UINT count=DragQueryFileW(d,0xFFFFFFFF,nullptr,0);
                for(UINT i=0;i<count;i++) {
                    vector<wchar_t> path(DragQueryFileW(d,i,nullptr,0)+1);
                    DragQueryFileW(d,i,path.data(),(UINT)path.size());paths.emplace_back(path.data());
                }
                DragFinish(d);if(!review&&!busy&&!managing) addFiles(paths);return 0;
            }
            case progress:{
                unique_ptr<Update> u((Update*)l);auto i=u->index;
                jobs[i]=std::move(u->job);cell(Queue,i,1,jobs[i].status);cell(Queue,i,2,jobs[i].info);
                status(L"已处理 "+to_wstring(i+1)+L" / "+to_wstring(jobs.size()));return 0;
            }
            case finished:{
                busy=false;switchView(false);
                status(L"成功 "+to_wstring(jobs.size()-w)+L" 份，未处理 "+to_wstring(w)+L" 份。"+
                    (w?L"双击未处理的行查看原因。":L"请用 WPS 核对版式。"));
                return 0;
            }
            case WM_TIMER:if(w==1){finishInstall();return 0;}break;
            case WM_CLOSE:if(installer){message(L"请先完成或取消字体安装。");return 0;}
                if(busy){message(L"正在保存文档，完成后即可退出。");return 0;}break;
            case WM_DESTROY:PostQuitMessage(0);return 0;
        }
    } catch(const exception &e) {
        message(wide(e.what()),true);
        if(msg==WM_CREATE) return -1;
    }
    return DefWindowProcW(h,msg,w,l);
}
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show) {
    int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(argv && argc>1 && !wcscmp(argv[1],L"--install-fonts")) {
        int rc=1;
        try {rc=fontui::install(argc,argv);} catch(...) {}
        LocalFree(argv);return rc;
    }
    HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_LISTVIEW_CLASSES|ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    HDC dc=GetDC(nullptr);dpi=GetDeviceCaps(dc,LOGPIXELSY);ReleaseDC(nullptr,dc);
    RECT work{};SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    if(work.right>work.left && work.bottom>work.top)
        dpi=min({dpi,int((work.right-work.left-30)*96/822),int((work.bottom-work.top-64)*96/542)});
    dpi=max(72,dpi);
    auto font=[](int n,int weight){return CreateFontW(-px(n),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Microsoft YaHei");};
    normal=font(15,400);small=font(14,400);strong=font(16,600);heading=font(23,700);
    WNDCLASSW wc{};wc.lpfnWndProc=procedure;wc.hInstance=instance;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));wc.lpszClassName=L"GongWenMain";
    if(!RegisterClassW(&wc)) return 1;
    store.init();tpl=store.restore();
    DWORD style=WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_CLIPCHILDREN;
    RECT r=rect(0,0,822,542);AdjustWindowRect(&r,style,FALSE);
    HWND h=CreateWindowW(wc.lpszClassName,title,style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,nullptr,nullptr,instance,nullptr);
    if(!h)return 1;
    ShowWindow(h,show);UpdateWindow(h);
    if(argv && argc>1) addFiles(vector<wstring>(argv+1,argv+argc));
    if(argv) LocalFree(argv);
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        if(msg.message==WM_KEYDOWN && msg.wParam==VK_TAB) {
            auto next=GetNextDlgTabItem(h,GetFocus(),GetKeyState(VK_SHIFT)<0);
            if(next) SetFocus(next);
        } else {TranslateMessage(&msg);DispatchMessageW(&msg);}
    }
    fontui::unloadTemporary();
    if(SUCCEEDED(com)) CoUninitialize();
    for(auto f:{normal,strong,heading,small}) DeleteObject(f);
    return 0;
}
