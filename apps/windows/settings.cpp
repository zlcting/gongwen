#include "settings.h"
#include "layout.h"
#include "gongwen.h"
#include <commdlg.h>
#include <windowsx.h>
#include <algorithm>
#include <cmath>
#include <set>

namespace settings {
namespace {
using namespace std;
constexpr COLORREF navy=RGB(20,51,85),blue=RGB(19,93,168),muted=RGB(81,102,127),
    white=RGB(255,255,255),pale=RGB(238,245,252),line=RGB(207,220,233);
enum {Name=10,Import,Export,Reset,Cancel,Apply,Note,Level,Tab=30,FieldId=100};
enum Kind{Number,Font,Align,Check};
const wchar_t *tabs[]={L"正文",L"页面与网格",L"标题",L"页码",L"其他字体",L"附件与落款"};
const wchar_t *levels[]={L"主标题",L"一级标题",L"二级标题",L"三级标题",L"四级标题"};
const char *aligns[]={"center","left","right","both"};
const wchar_t *alignLabels[]={L"居中",L"左对齐",L"右对齐",L"两端对齐"};
const wchar_t *hints[]={
    L"字间距为 0 时使用标准字距，正值加宽，负值紧缩。字号可输入 10.5 等半磅值。",
    L"A4 纸，保留原横向分节。网格为排版目标，启用时正文暂停手动字距，关闭后恢复。",
    L"二级标题与正文同段时，只应用标题字形和字距，整段使用正文的行距和缩进。",
    L"默认奇偶页居中。边侧缩进仅用于左、右对齐。原有自定义页脚受保护。",
    L"可选择本机字体或输入字体名称。中英文标点按语境处理，排版文字不额外加粗。",
    L"空行以正文行距为单位。发文机关署名随日期位置调整，特殊落款请用 WPS 复核。"};
wstring text(HWND w){
    wstring s(GetWindowTextLengthW(w)+1,L'\0');
    int n=GetWindowTextW(w,s.data(),int(s.size()));s.resize(n);
    return s;
}
wstring decimal(double v){
    wchar_t buf[64];swprintf(buf,64,L"%.3f",v);
    wstring s(buf);while(s.back()==L'0')s.pop_back();if(s.back()==L'.')s.pop_back();return s;
}
int CALLBACK collect(const LOGFONTW *f,const TEXTMETRICW *,DWORD,LPARAM p){
    if(f->lfFaceName[0]!=L'@') reinterpret_cast<set<wstring>*>(p)->insert(f->lfFaceName);
    return 1;
}
struct Field{
    HWND widget;
    string group,key;
    Kind kind;
    wstring label;
};
struct Editor{
    int dpi;
    Store &store;
    Json &active;
    Json draft;
    HWND h=nullptr;
    HFONT normal=nullptr,strong=nullptr;
    int tab=0,level=0;
    bool filling=false,incomplete=false;
    vector<Field> fields;
    vector<HWND> dynamic;
    set<wstring> faces;
    ~Editor(){if(normal)DeleteObject(normal);if(strong)DeleteObject(strong);}
    int px(int v)const{return MulDiv(v,dpi,96);}
    RECT area(int x,int y,int w,int height)const{return {px(x),px(y),px(x+w),px(y+height)};}
    HWND item(int id){return GetDlgItem(h,id);}
    HFONT font(double pt,const wstring &face,int weight=400){
        return CreateFontW(-max(1,int(round(pt*dpi/96))),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,
            0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH,face.c_str());
    }
    void info(const wstring &s){SetWindowTextW(item(Note),s.c_str());}
    HWND make(int id,const wchar_t *cls,const wchar_t *s,DWORD flags,int x,int y,int width,int height,bool temp=false){
        auto w=CreateWindowExW(!wcscmp(cls,L"EDIT")?WS_EX_CLIENTEDGE:0,cls,s,WS_CHILD|WS_VISIBLE|flags,
            px(x),px(y),px(width),px(height),h,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
        if(!w)throw runtime_error("创建设置控件失败");
        SendMessageW(w,WM_SETFONT,(WPARAM)normal,TRUE);
        if(temp)dynamic.push_back(w);
        return w;
    }
    void button(int id,const wchar_t *s,int x,int y,int w,int ht=32){
        make(id,L"BUTTON",s,WS_TABSTOP|BS_OWNERDRAW,x,y,w,ht);
    }
    HWND combo(int id,int x,int y,int w,bool editable=false){
        auto c=make(id,L"COMBOBOX",L"",WS_TABSTOP|WS_VSCROLL|(editable?CBS_DROPDOWN|CBS_AUTOHSCROLL:CBS_DROPDOWNLIST),x,y,w,216,true);
        ComboBox_SetItemHeight(c,-1,px(21));
        return c;
    }
    void init(){
        filling=true;
        RECT r=area(0,0,822,542),parent{};
        AdjustWindowRectEx(&r,GetWindowLongW(h,GWL_STYLE),FALSE,GetWindowLongW(h,GWL_EXSTYLE));
        GetWindowRect(GetParent(h),&parent);
        SetWindowPos(h,nullptr,parent.left,parent.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER);
        normal=font(14,L"Microsoft YaHei");strong=font(16,L"Microsoft YaHei",600);
        LOGFONTW lf{};lf.lfCharSet=DEFAULT_CHARSET;
        auto dc=GetDC(h);EnumFontFamiliesExW(dc,&lf,collect,(LPARAM)&faces,0);ReleaseDC(h,dc);
        auto name=make(Name,L"EDIT",wide(draft["name"]).c_str(),WS_TABSTOP|ES_AUTOHSCROLL,122,21,244,29);
        Edit_LimitText(name,64);
        button(Import,L"导入模板",453,19,104);
        button(Export,L"导出模板",567,19,104);
        button(Reset,L"恢复默认",681,19,117);
        for(int i=0;i<6;i++)button(Tab+i,tabs[i],24+i*130,79,124,34);
        make(Note,L"STATIC",L"",SS_LEFT|SS_NOPREFIX,24,478,480,54);
        button(Cancel,L"取消",522,478,102,42);button(Apply,L"保存并应用",636,478,162,42);
        rebuild();
    }
    string section(){return level?"heading"+to_string(level):"title";}
    void field(int slot,const string &group,const char *key,const wchar_t *title,Kind kind=Number,bool full=false){
        int x=24+slot%2*221,y=123+slot/2*59,w=full?429:208;
        int id=FieldId+int(fields.size());
        auto &value=draft.at(group).at(key);
        HWND control;
        if(kind!=Check)make(-1,L"STATIC",title,SS_LEFT|SS_NOPREFIX,x,y,w,21,true);
        if(kind==Check){
            control=make(id,L"BUTTON",title,BS_AUTOCHECKBOX|WS_TABSTOP,x,y+16,w,31,true);
            Button_SetCheck(control,value.get<bool>()?BST_CHECKED:BST_UNCHECKED);
        }else if(kind==Number){
            control=make(id,L"EDIT",decimal(value.get<double>()).c_str(),WS_TABSTOP|ES_AUTOHSCROLL,x,y+22,w,27,true);
            Edit_LimitText(control,10);
        }else if(kind==Font){
            control=combo(id,x,y+22,w,true);ComboBox_LimitText(control,31);
            for(auto &f:faces)ComboBox_AddString(control,f.c_str());
            SetWindowTextW(control,wide(value.get<string>()).c_str());
        }else{
            control=combo(id,x,y+22,w);
            int count=group=="page_number"||group=="title"?3:4;
            for(int i=0;i<count;i++){
                ComboBox_AddString(control,alignLabels[i]);
                if(value==aligns[i])ComboBox_SetCurSel(control,i);
            }
        }
        fields.push_back({control,group,key,kind,title});
    }
    void rebuild(bool keepLevel=false){
        filling=true;
        SendMessageW(h,WM_SETREDRAW,FALSE,0);
        // CBN_SELCHANGE arrives before the combo has finished closing its list.
        auto selector=keepLevel?item(Level):nullptr;
        for(auto w:dynamic)if(w!=selector)DestroyWindow(w);
        dynamic.clear();fields.clear();
        for(auto k:gw::fonts::slots)faces.insert(wide(draft.at(k).at("font")));
        if(tab==0){
            field(0,"body","font",L"正文字体",Font);field(1,"body","size",L"字号（磅，三号为 16）");
            field(2,"body","line_spacing",L"固定行距（磅）");field(3,"body","first_line_indent_chars",L"首行缩进（字符）");
            field(4,"body","char_spacing",L"字间距（磅，-2 至 5）");field(5,"body","alignment",L"对齐方式",Align);
            field(6,"body","space_before",L"段前（磅）");field(7,"body","space_after",L"段后（磅）");
            field(8,"options","paragraphs",L"应用段落与字体",Check,true);
        }else if(tab==1){
            field(0,"page","top_cm",L"上边距（厘米）");field(1,"page","bottom_cm",L"下边距（厘米）");
            field(2,"page","left_cm",L"左边距（厘米）");field(3,"page","right_cm",L"右边距（厘米）");
            field(4,"options","page",L"应用纸张与边距",Check);field(5,"options","grid",L"启用文档网格",Check);
            field(6,"page","lines",L"每页行数（目标）");field(7,"page","characters",L"每行字数（目标）");
        }else if(tab==2){
            auto key=section();
            make(-1,L"STATIC",L"标题层级",SS_LEFT,24,123,200,21,true);
            if(selector)dynamic.push_back(selector);
            else {
                auto list=combo(Level,24,145,208);
                for(auto str:levels)ComboBox_AddString(list,str);
                ComboBox_SetCurSel(list,level);
            }
            if(level)field(1,key,"follow_body",L"行距跟随正文",Check);
            field(2,key,"font",L"标题字体",Font);field(3,key,"size",L"字号（磅）");
            field(4,key,"line_spacing",L"固定行距（磅）");field(5,key,"char_spacing",L"字间距（磅，-2 至 5）");
            field(6,key,"space_before",L"段前（磅）");field(7,key,"space_after",L"段后（磅）");
            field(8,key,"alignment",L"对齐方式",Align);
        }else if(tab==3){
            field(0,"options","footer",L"插入页码",Check,true);
            field(2,"page_number","odd",L"奇数页",Align);field(3,"page_number","even",L"偶数页",Align);
            field(4,"page_number","font",L"页码字体",Font);field(5,"page_number","size",L"数字字号（磅）");
            field(6,"page_number","dash_size",L"横线字号（磅）");field(7,"page_number","inset_chars",L"边侧缩进（字符）");
        }else if(tab==4){
            field(0,"latin","font",L"英文与半角数字",Font,true);
            field(2,"mark","font",L"份号、密级、紧急程度",Font,true);
            field(4,"signer_name","font",L"签发人姓名",Font,true);
        }else{
            field(0,"closing","recipient_lines",L"主送机关前（空行）");
            field(1,"closing","attachment_lines",L"附件说明前（空行）");
            field(2,"closing","signature_lines",L"发文机关署名前（空行）");
            field(3,"closing","date_inset_chars",L"日期右缩进（字符）");
            field(4,"closing","signer_inset_chars",L"签发人右缩进（字符）");
        }
        SendMessageW(h,WM_SETREDRAW,TRUE,0);
        filling=false;
        update();
        RedrawWindow(h,nullptr,nullptr,RDW_ERASE|RDW_INVALIDATE|RDW_ALLCHILDREN);
    }
    void dependencies(){
        bool prior=filling;filling=true;
        for(auto &f:fields){
            bool enabled=true;
            if(f.group=="body" && f.key=="char_spacing")enabled=!draft["options"]["grid"].get<bool>();
            if(f.group=="page" && (f.key=="lines"||f.key=="characters"))enabled=draft["options"]["grid"].get<bool>();
            if(f.group=="page_number"){
                enabled=draft["options"]["footer"].get<bool>();
                if(f.key=="inset_chars" && draft[f.group]["odd"]=="center" && draft[f.group]["even"]=="center")enabled=false;
            }
            if(f.key=="line_spacing" && tab==2 && level) {
                enabled=!draft[f.group]["follow_body"].get<bool>();
                if(bool(IsWindowEnabled(f.widget))!=enabled)
                    SetWindowTextW(f.widget,decimal(draft[enabled?f.group:"body"]["line_spacing"].get<double>()).c_str());
            }
            EnableWindow(f.widget,enabled);
        }
        filling=prior;
    }
    bool update(int eventId=0,int code=0){
        if(filling)return true;
        wstring error;
        draft["name"]=gw::trim(utf8(text(item(Name))));
        for(auto &f:fields)if(f.kind==Check)draft[f.group][f.key]=Button_GetCheck(f.widget)==BST_CHECKED;
        dependencies();
        for(auto &f:fields){
            auto &v=draft[f.group][f.key];auto w=f.widget;
            if(f.kind==Check)continue;
            if(!IsWindowEnabled(w))continue;
            if(f.kind==Align){
                int sel=ComboBox_GetCurSel(w);if(sel>=0 && sel<4)v=aligns[sel];
            }else if(f.kind==Font){
                auto name=text(w);
                if(eventId==GetDlgCtrlID(w) && code==CBN_SELCHANGE){
                    int i=ComboBox_GetCurSel(w);
                    if(i>=0){wchar_t buf[LF_FACESIZE+1]={};ComboBox_GetLBText(w,i,buf);name=buf;}
                }
                auto face=gw::trim(utf8(name));
                if(face.empty())error=f.label+L"不能为空。";else v=face;
            }else{
                auto s=text(w);
                wchar_t *end=nullptr;double n=wcstod(s.c_str(),&end);
                if(s.empty() || end==s.c_str() || *end || !isfinite(n) || n>200 || n< -2 ||
                   s.find_first_not_of(L"0123456789.-+")!=wstring::npos){
                    error=f.label+L"请输入有效数值。";continue;
                }
                if((f.key=="size"||f.key=="dash_size")&&round(n*2)!=n*2)error=L"字号以 0.5 磅为单位。";
                v=n;
            }
        }
        dependencies();
        incomplete=!error.empty();
        try{
            if(error.empty())gw::validateLayout(draft);
            if(error.empty())store.path(wide(draft.at("name")));
        }catch(const exception &e){error=wide(e.what());}
        EnableWindow(item(Apply),error.empty());EnableWindow(item(Export),error.empty());
        auto tip=draft["name"]!=active["name"]?L"保存为新模板，原模板保留。":
            store.fallback?L"设置将保存至当前用户的本地目录。":L"设置保存在程序目录，下次启动自动沿用。";
        info(error.empty()?tip:error);
        auto rc=area(465,121,340,304);InvalidateRect(h,&rc,FALSE);
        return error.empty();
    }
    void fill(HDC dc,RECT r,COLORREF color){
        SetDCBrushColor(dc,color);FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
    }
    void label(HDC dc,RECT r,const wstring &s,HFONT f,COLORREF color,UINT align=DT_LEFT){
        auto old=SelectObject(dc,f);SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);
        DrawTextW(dc,s.c_str(),-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
        SelectObject(dc,old);
    }
    void drawButton(DRAWITEMSTRUCT *di){
        auto id=di->CtlID;bool primary=id==Apply || id==Tab+tab;
        auto dc=di->hDC;RECT r=di->rcItem;
        bool off=di->itemState&ODS_DISABLED;
        fill(dc,r,off?pale:(di->itemState&ODS_SELECTED)?navy:primary?blue:pale);
        label(dc,r,text(di->hwndItem),normal,off?muted:primary||(di->itemState&ODS_SELECTED)?white:blue,DT_CENTER);
        if(di->itemState&ODS_FOCUS){InflateRect(&r,-3,-3);DrawFocusRect(dc,&r);}
    }
    void sample(HDC dc){
        auto &b=draft.at("body"),&pg=draft.at("page"),&pn=draft.at("page_number"),&closing=draft.at("closing");
        auto num=[](const Json &j,const char *k){return j.at(k).get<double>();};
        auto face=[](const Json &j){return wide(j.at("font"));};
        bool grid=draft["options"]["grid"].get<bool>();
        double width=21-num(pg,"left_cm")-num(pg,"right_cm"),height=29.7-num(pg,"top_cm")-num(pg,"bottom_cm");
        double pitch=grid?max(num(b,"size"),width*72/2.54/num(pg,"characters")):num(b,"size")+num(b,"char_spacing");
        int count=int(floor(width*72/2.54/max(1.,pitch)+1e-6));
        wstring bottom;
        int x=495,y=177,w=276;
        int state=SaveDC(dc);
        IntersectClipRect(dc,px(x),px(165),px(x+w),px(376));
        auto draw=[&](const wstring &s,const wstring &name,double size,int at,int ht,UINT align=DT_LEFT,int inset=0){
            auto f=font(min(42.,size),name);
            label(dc,area(x,at,w-inset,ht),s,f,navy,align);DeleteObject(f);
        };
        auto para=[&](const Json &j,const wstring &s,bool indent,bool follow,bool body){
            double size=min(42.,num(j,"size"));
            int lh=clamp(int(round(num(follow?b:j,"line_spacing"))),1,130);
            double advance=clamp(body?pitch:size+num(j,"char_spacing"),1.,60.);
            auto f=font(size,face(j));auto old=SelectObject(dc,f);SetTextColor(dc,navy);SetBkMode(dc,TRANSPARENT);
            y+=int(num(j,"space_before"));
            size_t at=0;
            while(at<s.size() && y<376){
                int offset=at==0&&indent?min(w-10,int(size*num(b,"first_line_indent_chars"))):0;
                int chars=min(int(s.size()-at),max(1,int((w-offset)/advance)));
                auto align=j.at("alignment");
                double step=advance;
                if(align=="both" && at+chars<s.size() && chars>1)step=(w-offset-size)/(chars-1.);
                if(align=="center")offset=int((w-advance*chars+offset)/2);
                if(align=="right")offset=int(w-advance*chars);
                for(int i=0;i<chars;i++)
                    TextOutW(dc,px(x+offset)+int(round(i*step*dpi/96)),px(y+(lh-int(size))/2),s.data()+at+i,1);
                at+=chars;y+=lh;
            }
            y+=int(num(j,"space_after"));
            SelectObject(dc,old);DeleteObject(f);
        };
        if(tab==0 || tab==2){
            if(tab==2){
                const wchar_t* example[]={L"关于开展读书活动的通知",L"一、活动安排",L"（一）活动时间",L"1. 报名方式",L"（1）个人报名"};
                auto &style=draft[section()];
                para(style,example[level],level,level&&style.at("follow_body").get<bool>(),false);
            }
            para(b,L"为丰富职工文化生活，拟于本月组织读书交流活动。",true,false,true);
            para(b,L"请各单位提前做好准备，按时报送活动安排。",true,false,true);
            bottom=tab==0?wstring(grid?L"网格 · ":L"")+L"A4 每行约 "+to_wstring(count)+L" 字，首行约 "+
                to_wstring(max(0,int(floor(count-num(b,"first_line_indent_chars")))))+L" 字":wstring(levels[level])+L" · "+face(draft[section()]);
        }else if(tab==1){
            fill(dc,area(561,168,144,204),line);fill(dc,area(562,169,142,202),white);
            int left=int(round(num(pg,"left_cm")*6.77)),top=int(round(num(pg,"top_cm")*6.8));
            int widthPx=int(round(width*6.77)),heightPx=int(round(height*6.8));
            fill(dc,area(562+left,169+top,widthPx,heightPx),pale);
            int rows=grid?int(num(pg,"lines")):max(1,int(height*72/2.54/num(b,"line_spacing")));
            for(int i=0;i<rows;i++)fill(dc,area(562+left,169+top+heightPx*i/rows,widthPx,1),line);
            if(grid)for(int i=0;i<int(num(pg,"characters"));i++)
                fill(dc,area(562+left+int(widthPx*i/num(pg,"characters")),169+top,1,heightPx),line);
            bottom=L"版心 "+decimal(width)+L" × "+decimal(height)+L" 厘米";
        }else if(tab==3){
            if(!draft["options"]["footer"].get<bool>())label(dc,area(x,235,w,60),L"保留原页脚",normal,muted,DT_CENTER);
            else for(int i=0;i<2;i++){
                auto a=pn.at(i?"even":"odd");
                label(dc,area(x,y,w,28),i?L"偶数页":L"奇数页",normal,muted);
                fill(dc,area(x,y+30,w,1),line);
                int inset=min(90,int(num(pn,"inset_chars")*num(pn,"dash_size")));
                int mid=a=="left"?x+29+inset:a=="right"?x+w-29-inset:x+w/2;
                for(int n=-1;n<=1;n++){
                    auto f=font(min(36.,num(pn,n?"dash_size":"size")),face(pn));
                    label(dc,area(mid+n*21-13,y+32,26,50),n?L"—":i?L"2":L"1",f,navy,DT_CENTER);DeleteObject(f);
                }
                y+=97;
            }
            bottom=L"页码 · "+face(pn)+L" "+decimal(num(pn,"size"))+L" 磅";
        }else if(tab==4){
            draw(L"000123   加急",face(draft["mark"]),16,184,34);
            draw(L"签发人",face(b),16,230,35,DT_RIGHT,80);
            draw(L"张　明",face(draft["signer_name"]),16,230,35,DT_RIGHT);
            draw(L"2026   16.5%   Office",face(draft["latin"]),20,301,36,DT_CENTER);
            bottom=L"缺失的字体可能以替代字形显示";
        }else{
            draw(L"各单位：",face(b),14,166+int(num(closing,"recipient_lines")*3),23);
            draw(L"签发人　张明",face(b),14,209,24,DT_RIGHT,int(num(closing,"signer_inset_chars")*12));
            draw(L"　　附件：活动安排",face(b),14,236+int(num(closing,"attachment_lines")*4),24);
            int inset=int(num(closing,"date_inset_chars")*12);
            draw(L"示例机关",face(b),14,284+int(num(closing,"signature_lines")*4),20,DT_RIGHT,inset+28);
            draw(L"2026年12月16日",face(b),14,306+int(num(closing,"signature_lines")*4),20,DT_RIGHT,inset);
            bottom=L"位置示意 · 空行按正文行距计算";
        }
        RestoreDC(dc,state);
        label(dc,area(479,380,309,32),bottom,normal,muted,DT_CENTER);
    }
    void paint(){
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);
        fill(dc,area(0,0,822,542),white);fill(dc,area(0,0,822,68),pale);
        label(dc,area(23,18,98,33),L"模板名称",strong,navy);
        label(dc,area(371,20,80,29),L"改名另存",normal,muted);
        fill(dc,area(469,126,329,290),pale);
        label(dc,area(484,129,294,31),L"效果示意",strong,navy);
        label(dc,area(484,129,294,31),L"分页以 WPS 为准",normal,muted,DT_RIGHT);
        fill(dc,area(481,164,305,212),white);
        if(IsWindowEnabled(item(Apply)))sample(dc);
        else label(dc,area(485,230,296,50),L"请检查输入值",normal,muted,DT_CENTER);
        auto hint=tab==0&&draft.at("options").at("grid").get<bool>()?
            L"网格已开启，正文手动字距暂停使用。可在「页面与网格」中关闭。":hints[tab];
        label(dc,area(24,423,774,31),hint,normal,muted);
        fill(dc,area(24,462,774,1),line);EndPaint(h,&ps);
    }
    void fileDialog(bool importing){
        wchar_t path[MAX_PATH]={};
        OPENFILENAMEW of{};of.lStructSize=sizeof(of);of.hwndOwner=h;of.lpstrFile=path;of.nMaxFile=MAX_PATH;
        of.lpstrFilter=L"排版模板 (*.json)\0*.json\0";of.lpstrDefExt=L"json";
        of.Flags=OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST|(importing?OFN_FILEMUSTEXIST:0);
        if(importing){
            if(GetOpenFileNameW(&of)){
                auto next=loadFile(path);
                replaceDraft(next);
            }
        }else if(update() && GetSaveFileNameW(&of)){
            exportFile(path,draft);info(L"模板已导出。点击「保存并应用」可保留本次设置。");
        }
    }
    void replaceDraft(const Json &next){
        if(MessageBoxW(h,L"替换当前编辑内容？点击「保存并应用」后才会更新已保存的模板。",L"排版设置",MB_OKCANCEL|MB_ICONQUESTION)!=IDOK)return;
        draft=next;filling=true;SetWindowTextW(item(Name),wide(draft["name"]).c_str());rebuild();
    }
    void command(int id,int code){
        if(filling)return;
        if(id==Cancel||id==IDCANCEL){EndDialog(h,IDCANCEL);return;}
        if(id==Apply||id==IDOK){
            if(!update())return;
            auto name=wide(draft.at("name")),old=wide(active.at("name"));
            bool replace=!_wcsicmp(name.c_str(),old.c_str());
            if(!replace && GetFileAttributesW(store.path(name).c_str())!=INVALID_FILE_ATTRIBUTES){
                if(MessageBoxW(h,L"同名模板已存在，是否更新该模板？",L"确认保存",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return;
                replace=true;
            }
            store.save(draft,replace);
            active=draft;EndDialog(h,IDOK);return;
        }
        if(id==Import||id==Export){fileDialog(id==Import);return;}
        if(id==Reset){auto defaults=Json::parse(gw_default_template());defaults["name"]=active.at("name");replaceDraft(defaults);return;}
        if(id>=Tab && id<Tab+6){
            if(update() || !incomplete){tab=id-Tab;rebuild();}
            return;
        }
        if(id==Level && code==CBN_SELCHANGE){
            int n=ComboBox_GetCurSel(item(Level));
            if(n>=0 && n<5 && (update() || !incomplete)){level=n;rebuild(true);}
            else ComboBox_SetCurSel(item(Level),level);
            return;
        }
        if((id==Name||id>=FieldId) && (code==EN_CHANGE||code==CBN_EDITCHANGE||code==CBN_SELCHANGE||code==BN_CLICKED))
            update(id,code);
    }
};
INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto self=reinterpret_cast<Editor*>(GetWindowLongPtrW(h,DWLP_USER));
    try{
        if(msg==WM_INITDIALOG){
            self=reinterpret_cast<Editor*>(l);SetWindowLongPtrW(h,DWLP_USER,l);self->h=h;
            SetWindowTextW(h,L"排版设置  ·  公文排版助手");self->init();return TRUE;
        }
        if(!self)return FALSE;
        switch(msg){
            case WM_COMMAND:self->command(LOWORD(w),HIWORD(w));return TRUE;
            case WM_DRAWITEM:self->drawButton((DRAWITEMSTRUCT*)l);return TRUE;
            case WM_PAINT:self->paint();return TRUE;
            case WM_ERASEBKGND:return TRUE;
            case WM_CTLCOLORSTATIC:{
                HDC dc=(HDC)w;SetBkMode(dc,TRANSPARENT);
                SetTextColor(dc,GetDlgCtrlID((HWND)l)==Note && !IsWindowEnabled(self->item(Apply))?RGB(168,63,16):navy);
                return (INT_PTR)GetStockObject(WHITE_BRUSH);
            }
            case WM_CLOSE:EndDialog(h,IDCANCEL);return TRUE;
        }
    }catch(const exception &e){
        MessageBoxW(h,wide(e.what()).c_str(),L"排版设置",MB_OK|MB_ICONWARNING);
        if(msg==WM_INITDIALOG)EndDialog(h,IDCANCEL);
        return TRUE;
    }
    return FALSE;
}
}
bool edit(HWND owner,int dpi,Store &store,Json &active){
    struct alignas(4) Blank {DLGTEMPLATE dlg;WORD menu,cls,title;} blank{};
    blank.dlg.style=WS_POPUP|WS_SYSMENU|WS_CAPTION|DS_MODALFRAME|WS_CLIPCHILDREN;
    Editor editor{dpi,store,active,active};
    auto rc=DialogBoxIndirectParamW(GetModuleHandleW(nullptr),&blank.dlg,owner,dialog,(LPARAM)&editor);
    if(rc==-1)throw runtime_error("无法打开排版设置。");
    return rc==IDOK;
}
}
