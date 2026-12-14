#include "gongwen.h"
#include "font_catalog.h"
#include "roles.h"
#include "package.h"
#include "template.h"
#include "json.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <sstream>
#include <set>

namespace gw {
using Json=nlohmann::json;
using std::vector;
using std::to_string;
constexpr auto W="http://schemas.openxmlformats.org/wordprocessingml/2006/main";
constexpr auto R="http://schemas.openxmlformats.org/officeDocument/2006/relationships";
constexpr auto REL="http://schemas.openxmlformats.org/package/2006/relationships";
constexpr auto TYPES="http://schemas.openxmlformats.org/package/2006/content-types";
static const string doc="word/document.xml", settings="word/settings.xml";
static const string rels="word/_rels/document.xml.rels", types="[Content_Types].xml";

template<class V> void set(Node n,const char *k,const V &v) {
    auto a=n.attribute(k);
    if(!a) a=n.append_attribute(k);
    a=v;
}
static void set(Node n,const char *k,const string &s) {set(n,k,s.c_str());}
// Keep WordprocessingML property groups in schema order, including existing properties.
static Node child(Node p,const char *key) {
    if(auto n=p.child(key)) return n;
    static const std::map<string,vector<string>> orders={
        {"w:pPr",{"pStyle","keepNext","keepLines","pageBreakBefore","framePr","widowControl","numPr","suppressLineNumbers","pBdr","shd","tabs","suppressAutoHyphens","kinsoku","wordWrap","overflowPunct","topLinePunct","autoSpaceDE","autoSpaceDN","bidi","adjustRightInd","snapToGrid","spacing","ind","contextualSpacing","mirrorIndents","suppressOverlap","jc","textDirection","textAlignment","textboxTightWrap","outlineLvl","divId","cnfStyle","rPr","sectPr","pPrChange"}},
        {"w:rPr",{"rStyle","rFonts","b","bCs","i","iCs","caps","smallCaps","strike","dstrike","outline","shadow","emboss","imprint","noProof","snapToGrid","vanish","webHidden","color","spacing","w","kern","position","sz","szCs","highlight","u","effect","bdr","shd","fitText","vertAlign","rtl","cs","em","lang","eastAsianLayout","specVanish","oMath","rPrChange"}},
        {"w:sectPr",{"headerReference","footerReference","footnotePr","endnotePr","type","pgSz","pgMar","paperSrc","pgBorders","lnNumType","pgNumType","cols","formProt","vAlign","noEndnote","titlePg","textDirection","bidi","rtlGutter","docGrid","printerSettings","sectPrChange"}},
        {"w:settings",{"defaultTabStop","autoHyphenation","characterSpacingControl","evenAndOddHeaders","bookFoldRevPrinting","bookFoldPrinting","drawingGridHorizontalSpacing","doNotUseMarginsForDrawingGridOrigin","noPunctuationKerning","savePreviewPicture","doNotUseHTMLParagraphAutoSpacing","updateFields","footnotePr","endnotePr","compat","docVars","rsids","themeFontLang","clrSchemeMapping","shapeDefaults","decimalSymbol","listSeparator"}}
    };
    auto it=orders.find(p.name());
    if(it!=orders.end()) {
        const auto &order=it->second;
        auto at=std::find(order.begin(),order.end(),key+2);
        for(auto n:p.children()) if(!strncmp(n.name(),"w:",2)) {
            auto pos=std::find(order.begin(),order.end(),n.name()+2);
            if(pos!=order.end() && pos>at) return p.insert_child_before(key,n);
        }
    }
    return p.append_child(key);
}
static Node props(Node p,const char *key) {auto n=p.child(key); return n?n:p.prepend_child(key);}
static void val(Node p,const char *key,int x){set(child(p,key),"w:val",x);}
static bool on(Node n) {
    string v=n.attribute("w:val").value();
    return n && v!="0" && v!="false" && v!="off";
}
static int num(const Json &j,const char *key,double multiplier=1,double max=200) {
    double v=j.at(key).get<double>();
    check(v>=0 && v<=max,"模板的数值超出范围");
    return int(std::round(v*multiplier));
}
static void font(Node pr,const string &cn,const string &latin,int halfPt) {
    Node f=child(pr,"w:rFonts");
    for(auto k:{"w:asciiTheme","w:eastAsiaTheme","w:hAnsiTheme","w:cstheme"}) f.remove_attribute(k);
    set(f,"w:ascii",latin); set(f,"w:hAnsi",latin); set(f,"w:eastAsia",cn);
    val(pr,"w:sz",halfPt); val(pr,"w:szCs",halfPt);
}
static void indent(Node pr,int first,int left,int right,int pt) {
    auto ind=child(pr,"w:ind");
    for(auto k:{"w:hanging","w:hangingChars","w:start","w:end","w:startChars","w:endChars"}) ind.remove_attribute(k);
    set(ind,"w:leftChars",left); set(ind,"w:rightChars",right); set(ind,"w:firstLineChars",first);
    set(ind,"w:left",left*pt/5); set(ind,"w:right",right*pt/5); set(ind,"w:firstLine",first*pt/5);
}
static string runText(Node run) {
    string s;
    for(auto n:run.children("w:t")) s+=n.child_value();
    return s;
}
static void formatParagraph(Node p,const Line &l,const Json &t,int dateWidth,bool gap) {
    auto &role=l.role;
    if(role=="keep" || role=="issuer") return;
    auto &b=t.at("body");
    bool heading=role.find("heading")==0, title=role=="title";
    const auto &spec=(title || heading)?t.at(role):b;
    int size=num(spec,"size",2), line=num(title?spec:b,"line_spacing",20);
    auto cn=spec.at("font").get<string>(), latin=t.at("latin").at("font").get<string>();
    if(role=="mark") cn=t.at("mark").at("font").get<string>();
    Node pr=props(p,"w:pPr");
    if(title || heading || role=="signature") val(pr,"w:keepNext",1);
    if(heading) val(pr,"w:outlineLvl",role.back()-'1');
    else if(title || pr.child("w:outlineLvl")) val(pr,"w:outlineLvl",9);
    val(pr,"w:snapToGrid",0);
    auto sp=child(pr,"w:spacing");
    for(auto k:{"w:beforeLines","w:afterLines","w:beforeAutospacing","w:afterAutospacing"}) sp.remove_attribute(k);
    set(sp,"w:lineRule","exact"); set(sp,"w:line",line);
    set(sp,"w:before",gap?(role=="signature"?3*line:(role=="attachment" || role=="recipient")?line:0):0); set(sp,"w:after",0);
    bool numbered=pr.child("w:numPr");
    int first=(role=="body" || heading || role=="attachment")?num(b,"first_line_indent_chars",100,12):0;
    int left=0,right=0;
    string align=title?spec.at("alignment").get<string>():"both";
    if(role=="mark" || role=="recipient" || role=="attachment" || heading) align="left";
    if(role=="number") align="center";
    if(role=="signer"){align="right";right=100;}
    if(role=="signature" || role=="date") {
        align="right"; right=400;
        if(role=="signature") right=std::max(0,400+(dateWidth-chars(l.text))*50);
    }
    if(!numbered) indent(pr,first,left,right,size/2);
    set(child(pr,"w:jc"),"w:val",align);
    font(child(pr,"w:rPr"),cn,latin,size);
    bool name=false;
    for(auto r=p.child("w:r");r;) {
        auto next=r.next_sibling("w:r");
        // Split the simple label/name case without rebuilding runs containing fields or formatting objects.
        if(role=="signer" && !name) {
            string s=runText(r);
            auto pos=s.find_last_of(':');
            auto wide=s.find("：");
            auto cut=wide!=string::npos?wide+3:pos!=string::npos?pos+1:0;
            auto tx=r.child("w:t");
            if(cut && cut<s.size() && tx && !tx.next_sibling() && s==tx.child_value() &&
               (r.first_child()==tx || (r.first_child()==r.child("w:rPr") && r.first_child().next_sibling()==tx))) {
                next=p.insert_copy_after(r,r);
                next.child("w:t").text().set(s.substr(cut).c_str());
                tx.text().set(s.substr(0,cut).c_str());
                set(next.child("w:t"),"xml:space","preserve");
            }
            font(props(r,"w:rPr"),cn,latin,size);
            name=cut!=0;
        } else font(props(r,"w:rPr"),name?t.at("signer_name").at("font").get<string>():cn,latin,size);
        r=next;
    }
}
// ISO 29500 docGrid.charSpace uses the size of Normal, not the formatted runs.
// https://learn.microsoft.com/en-us/dotnet/api/documentformat.openxml.wordprocessing.docgrid.characterspace
static double normalSize(Package &pkg) {
    if(!pkg.has("word/styles.xml")) return 11;
    Xml styles;
    parse(styles,pkg.read("word/styles.xml"));
    auto root=styles.child("w:styles");
    auto attr=[](Node r) {return r.child("w:sz").attribute("w:val");};
    double size=attr(root.child("w:docDefaults").child("w:rPrDefault").child("w:rPr")).as_double(22);
    for(auto style:root.children("w:style")) {
        if(string(style.attribute("w:type").value())!="paragraph") continue;
        if(style.attribute("w:default").as_bool() || string(style.attribute("w:styleId").value())=="Normal") {
            size=attr(style.child("w:rPr")).as_double(size);
            break;
        }
    }
    return size>0 && size<=800?size/2:11;
}
static void pageSetup(Node section,const Json &t,bool page,bool grid,double normal) {
    auto &spec=t.at("page");
    auto sz=page?child(section,"w:pgSz"):section.child("w:pgSz");
    auto m=page?child(section,"w:pgMar"):section.child("w:pgMar");
    bool landscape=string(sz.attribute("w:orient").value())=="landscape";
    if(page) {
        set(sz,"w:w",landscape?16838:11906); set(sz,"w:h",landscape?11906:16838);
        for(string edge:{"left","top","right","bottom"})
            set(m,("w:"+edge).c_str(),num(spec,(edge+"_cm").c_str(),1440/2.54,10));
        if(!m.attribute("w:footer")) set(m,"w:footer",720);
        if(!m.attribute("w:header")) set(m,"w:header",720);
        if(!m.attribute("w:gutter")) set(m,"w:gutter",0);
    }
    if(grid) {
        int h=sz.attribute("w:h").as_int(16838)-m.attribute("w:top").as_int(1440)-m.attribute("w:bottom").as_int(1440);
        int w=sz.attribute("w:w").as_int(11906)-m.attribute("w:left").as_int(1440)-m.attribute("w:right").as_int(1440);
        int lines=num(spec,"lines"),count=num(spec,"characters");
        check(w>0 && h>0 && lines && count,"模板的网格或边距无效");
        auto g=child(section,"w:docGrid");
        set(g,"w:type","linesAndChars"); set(g,"w:linePitch",int(std::round(double(h)/lines)));
        set(g,"w:charSpace",int(std::round((double(w)/(20*count)-normal)*4096)));
    }
}

static void footerXml(Package &pkg,const string &path,const Json &t,bool even) {
    Xml xml;
    auto root=xml.append_child("w:ftr");set(root,"xmlns:w",W);
    auto p=root.append_child("w:p"),pr=p.append_child("w:pPr");
    string align=t.at(even?"even":"odd").get<string>(), face=t.at("font").get<string>();
    set(child(pr,"w:jc"),"w:val",align);
    int inset=num(t,"inset_chars",100,10),sz=num(t,"size",2),dash=num(t,"dash_size",2);
    indent(pr,0,align=="left"?inset:0,align=="right"?inset:0,dash/2);
    val(pr,"w:snapToGrid",0);
    auto spacing=child(pr,"w:spacing");
    set(spacing,"w:after",0);set(spacing,"w:before",0);
    auto run=[&](int size,const char *key,const char *text) {
        auto r=p.append_child("w:r");
        font(r.append_child("w:rPr"),face,face,size);
        auto n=r.append_child(key);
        if(text){set(n,"xml:space","preserve");n.text().set(text);}
        return n;
    };
    run(dash,"w:t","— ");
    auto begin=run(sz,"w:fldChar",nullptr);set(begin,"w:fldCharType","begin");set(begin,"w:dirty","true");
    run(sz,"w:instrText"," PAGE \\* Arabic ");
    set(run(sz,"w:fldChar",nullptr),"w:fldCharType","separate");
    run(sz,"w:t",even?"2":"1");
    set(run(sz,"w:fldChar",nullptr),"w:fldCharType","end");
    run(dash,"w:t"," —");
    pkg.put(path,root);
}
// An empty footer from WPS or a plain PAGE field is safe to replace. Preserve
// unknown fields, logos, tables and user edits even if a file was made by us.
static bool plainFooter(Package &pkg,const string &path) {
    Xml xml; parse(xml,pkg.read(path));
    auto f=xml.child("w:ftr");
    if(!f) return false;
    int count=0;
    string instruction,caption;
    for(auto p:f.children()) {
        if(string(p.name())!="w:p" || ++count>1) return false;
        for(auto r:p.children()) {
            if(string(r.name())=="w:pPr") continue;
            if(string(r.name())!="w:r") return false;
            for(auto n:r.children()) {
                string tag=n.name();
                if(tag=="w:instrText") instruction+=n.child_value();
                else if(tag=="w:t") caption+=n.child_value();
                else if(tag!="w:rPr" && tag!="w:fldChar") return false;
            }
        }
    }
    auto code=trim(instruction);
    if(code.empty()) return trim(caption).empty();
    if(code!="PAGE" && code!="PAGE \\* Arabic" && code!="PAGE \\* MERGEFORMAT") return false;
    for(size_t i=0;i<caption.size();) {
        if(caption.compare(i,3,"—")==0) i+=3;
        else if(strchr("0123456789 -",caption[i])) ++i;
        else return false;
    }
    return true;
}
static bool footer(Package &pkg,Node root,vector<Node> &sections,const Json &t,Xml &cfg,Json &warnings) {
    Xml relationships,content;
    if(pkg.has(rels)) parse(relationships,pkg.read(rels));
    else set(relationships.append_child("Relationships"),"xmlns",REL);
    parse(content,pkg.read(types));
    auto rel=relationships.child("Relationships"),ct=content.child("Types");
    check(rel && ct,"未识别的 DOCX 关系表，请取消页码选项后重试");
    auto lookup=[&](const char *id){return rel.find_child_by_attribute("Relationship","Id",id);};
    auto addPart=[&](string target,string kind) {
        string id;
        for(int n=1;;n++) {
            id="rIdGW"+to_string(n);
            if(!lookup(id.c_str())) break;
        }
        auto e=rel.append_child("Relationship");
        set(e,"Id",id);set(e,"Type",string(R)+"/"+kind);set(e,"Target",target);
        string path="/word/"+target;
        auto ov=ct.find_child_by_attribute("Override","PartName",path.c_str());
        if(!ov) ov=ct.append_child("Override");
        set(ov,"PartName",path);set(ov,"ContentType","application/vnd.openxmlformats-officedocument.wordprocessingml."+kind+"+xml");
        return id;
    };
    auto s=cfg.child("w:settings");
    bool wasEven=on(s.child("w:evenAndOddHeaders"));
    std::map<string,string> ids;
    std::set<string> verified;
    vector<Node> replaceRefs;
    for(auto sec:sections) {
        if(!wasEven && sec.find_child_by_attribute("w:headerReference","w:type","even")) {
            warnings.push_back("已保留原有奇偶页眉设置，跳过页码");return false;
        }
        for(auto ref:sec.children("w:footerReference")) {
            string type=ref.attribute("w:type").value();
            string id=ref.attribute("r:id").value();
            string target=lookup(id.c_str()).attribute("Target").value();
            if((type!="even" && type!="first" && type!="default") ||
               !pkg.has("word/"+target) ||
               (verified.insert(target).second && !plainFooter(pkg,"word/"+target))) {
                warnings.push_back("已有自定义页脚，已保留原样，未叠加页码");return false;
            }
            if(target=="gw-"+type+".xml") ids[type]=id;
            else replaceRefs.push_back(ref);
        }
    }
    for(auto ref:replaceRefs) ref.parent().remove_child(ref);
    if(!s) {
        check(!pkg.has(settings),"设置部件无法识别");
        s=cfg.append_child("w:settings");set(s,"xmlns:w",W);
        addPart("settings.xml","settings");
    }
    set(root,"xmlns:r",R);
    val(s,"w:evenAndOddHeaders",1);
    for(auto sec:sections) {
        if(!wasEven) {
            auto hdr=sec.find_child_by_attribute("w:headerReference","w:type","default");
            if(hdr) set(sec.insert_copy_after(hdr,hdr),"w:type","even");
        }
        for(string type:{"default","even","first"}) {
            if(type=="first" && !on(sec.child("w:titlePg"))) continue;
            string target="gw-"+type+".xml";
            if(!ids.count(type)) {
                check(!pkg.has("word/"+target),"页脚部件重名，取消页码后重试");
                ids[type]=addPart(target,"footer");
            }
            if(!sec.find_child_by_attribute("w:footerReference","w:type",type.c_str())) {
                Node before=sec.first_child();
                while(before && (string(before.name())=="w:headerReference" || string(before.name())=="w:footerReference")) before=before.next_sibling();
                auto f=before?sec.insert_child_before("w:footerReference",before):sec.append_child("w:footerReference");
                set(f,"w:type",type);set(f,"r:id",ids[type]);
            }
        }
    }
    for(auto &[type,id]:ids) footerXml(pkg,"word/gw-"+type+".xml",t.at("page_number"),type=="even");
    pkg.put(settings,s);pkg.put(rels,rel);pkg.put(types,ct);
    return true;
}
static bool protectedLine(Node p) {
    for(auto n:p.children()) {
        string name=n.name();
        if(name=="w:r") {
            for(auto object:{"w:drawing","w:object","w:pict","w:fldChar","w:instrText","w:footnoteReference","w:rPrChange"})
                if(n.child(object)) return true;
            if(n.child("w:rPr").child("w:rPrChange")) return true;
        } else if(name!="w:pPr" && name!="w:bookmarkStart" && name!="w:bookmarkEnd" &&
                  name!="w:proofErr" && name!="w:commentRangeStart" && name!="w:commentRangeEnd" && !name.empty()) return true;
    }
    return p.child("w:pPr").child("w:pPrChange");
}
static void process(Package &pkg,const Json &options,Json &report,gw_result *result) {
    auto t=Json::parse(kDefault);
    if(options.contains("template")) t.merge_patch(options.at("template"));
    check(t.at("page").at("paper")=="A4","当前仅支持 A4 纸张");
    for(auto key:fonts::slots) {
        auto face=t.at(key).at("font").get<string>();
        check(!face.empty() && face.find(char(0))==string::npos && chars(face)<32 && face.find_first_of("\t\r\n")==string::npos,"模板字体名称不正确");
        if(strcmp(key,"latin") && strcmp(key,"mark") && strcmp(key,"signer_name")) check(num(t.at(key),"size",2)>=2,"字号小于 1 磅");
    }
    for(auto key:{"title","body"}) check(num(t.at(key),"line_spacing",20)>=20,"行距必须大于或等于 1 磅");
    for(auto a:{t.at("title").at("alignment"),t.at("page_number").at("odd"),t.at("page_number").at("even")})
        check(a=="center" || a=="left" || a=="right","模板对齐方式无效");
    Xml xml,cfg;
    parse(xml,pkg.read(doc));
    auto root=xml.child("w:document"),body=root.child("w:body");
    check(body && string(root.attribute("xmlns:w").value())==W,"请用 WPS 另存为普通 DOCX（非严格格式）");
    if(pkg.has(settings)) {
        parse(cfg,pkg.read(settings));
        auto s=cfg.child("w:settings");
        auto enforced=s.child("w:documentProtection").attribute("w:enforcement");
        check(!enforced.as_bool() && string(enforced.value())!="on" && !on(s.child("w:trackRevisions")),
              "文档有保护或开启了修订，请在副本中检查后再排版");
    }
    vector<Node> paragraphs,sections;
    vector<Line> lines;
    auto &warnings=report["warnings"]=Json::array();
    bool inspect=options.value("inspect",false);
    int protectedCount=0;
    for(auto p:body.children("w:p")) {
        auto pr=p.child("w:pPr");
        if(pr.child("w:sectPr")) sections.push_back(pr.child("w:sectPr"));
        bool skip=protectedLine(p);
        if(skip) ++protectedCount;
        string text;
        for(auto r:p.children("w:r")) text+=runText(r);
        lines.push_back({trim(text),pr.child("w:pStyle").attribute("w:val").value(),skip?"keep":""});
        paragraphs.push_back(p);
        check(lines.size()<=100000,"段落数超过 10 万");
    }
    if(protectedCount) warnings.push_back("已保护 "+to_string(protectedCount)+" 个含图片、域、链接或修订等内容的段落");
    classify(lines);
    auto overrides=options.value("roles",Json::object());
    if(inspect) report["lines"]=Json::array();
    size_t formatted=0;
    for(size_t i=0;i<lines.size();i++) {
        auto &l=lines[i];
        if(l.role!="keep" && overrides.contains(to_string(i))) {
            l.role=overrides.at(to_string(i)).get<string>();
            check(validRole(l.role),"未知段落类型");
        }
        if(inspect && l.role!="keep") {
            auto preview=l.text.substr(0,240);
            while(preview.size()<l.text.size() && ((unsigned char)l.text[preview.size()]&192)==128) preview.pop_back();
            report["lines"].push_back({{"index",i},{"text",preview},{"role",l.role}});
        }
    }
    if(inspect) return;
    if(options.value("paragraphs",true)) for(size_t i=0;i<lines.size();i++) {
        auto &l=lines[i];
        if(l.role=="keep" || l.role=="issuer") continue;
        int dateWidth=8;
        if(l.role=="signature" && i+1<lines.size()) {
            dateWidth=0;
            for(unsigned char c:lines[i+1].text)
                if(c<128) dateWidth+=1; else if((c&192)!=128) dateWidth+=2;
            dateWidth=(dateWidth+1)/2;
        }
        formatParagraph(paragraphs[i],l,t,dateWidth,i>0 && !lines[i-1].text.empty());
        ++formatted;
    }
    auto last=body.child("w:sectPr");
    if(!last) last=body.append_child("w:sectPr");
    sections.push_back(last);
    bool page=options.value("page",true), grid=options.value("grid",true);
    double normal=grid?normalSize(pkg):11;
    if(page || grid) for(auto sec:sections) pageSetup(sec,t,page,grid,normal);
    report["paragraphs"]=formatted;
    report["footer"]=options.value("footer",true) && footer(pkg,root,sections,t,cfg,warnings);
    pkg.put(doc,root);
    result->data=pkg.finish(result->size);
}
}
extern "C" const char *gw_default_template(){return kDefault;}
extern "C" void gw_release(gw_result *r) {
    if(r){mz_free(r->data);std::free(r->report);*r={};}
}
extern "C" int gw_format(const unsigned char *bytes,size_t size,const char *options,gw_result *r) {
    if(!r) return 1;
    *r={};
    try {
        gw::Json report=gw::Json::object();
        try {
            gw::Package pkg(bytes,size);
            gw::process(pkg,options?gw::Json::parse(options):gw::Json::object(),report,r);
        } catch(const gw::Json::exception &) {
            report={{"error","模板格式或参数错误，请检查 JSON"}};
        } catch(const std::exception &ex) { report={{"error",ex.what()}}; }
        auto s=report.dump(-1,' ',false,gw::Json::error_handler_t::replace);
        r->report=(char*)std::malloc(s.size()+1);
        if(!r->report) {gw_release(r);return 1;}
        memcpy(r->report,s.c_str(),s.size()+1);
        return report.contains("error")?1:0;
    } catch(...) {gw_release(r);return 1;}
}
