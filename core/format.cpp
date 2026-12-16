#include "gongwen.h"
#include "font_catalog.h"
#include "roles.h"
#include "package.h"
#include "template.h"
#include "layout.h"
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
static void clearWhiteFill(Node pr) {
    auto shd=pr.child("w:shd");
    if(shd && !shd.attribute("w:themeFill") && !strcmp(shd.attribute("w:val").value(),"clear") &&
       !strcmp(shd.attribute("w:fill").value(),"FFFFFF")) pr.remove_child(shd);
}
static void font(Node pr,const string &cn,const string &latin,int halfPt,bool grid=false,int tracking=0) {
    Node f=child(pr,"w:rFonts");
    for(auto k:{"w:asciiTheme","w:eastAsiaTheme","w:hAnsiTheme","w:cstheme"}) f.remove_attribute(k);
    set(f,"w:ascii",latin); set(f,"w:hAnsi",latin); set(f,"w:eastAsia",cn);
    // Explicitly override bold inherited from paragraph and character styles.
    val(pr,"w:b",0);val(pr,"w:bCs",0);
    val(pr,"w:sz",halfPt); val(pr,"w:szCs",halfPt);
    // Paragraph snapToGrid only controls line pitch. Runs independently opt
    // into character pitch, even when an input section already has a grid.
    val(pr,"w:snapToGrid",grid?1:0);
    val(pr,"w:spacing",tracking);
    val(pr,"w:w",100);
    val(pr,"w:kern",0);
    pr.remove_child("w:fitText");
    clearWhiteFill(pr);
}
static void indent(Node pr,int first,int left,int right,int halfPt) {
    auto ind=child(pr,"w:ind");
    for(auto k:{"w:hanging","w:hangingChars","w:start","w:end","w:startChars","w:endChars"}) ind.remove_attribute(k);
    set(ind,"w:leftChars",left); set(ind,"w:rightChars",right); set(ind,"w:firstLineChars",first);
    auto twips=[&](int units){return int(std::round(units*halfPt/10.));};
    set(ind,"w:left",twips(left)); set(ind,"w:right",twips(right)); set(ind,"w:firstLine",twips(first));
}
static string runText(Node run) {
    string s;
    for(auto n:run.children("w:t")) s+=n.child_value();
    return s;
}
// Remove typed indentation only at the beginning of plain body paragraphs.
// Stop at tabs, breaks and other non-text content, including across runs.
static void clearLeadingSpaces(Node p) {
    for(auto r:p.children("w:r")) for(auto n:r.children()) {
        if(!strcmp(n.name(),"w:rPr")) continue;
        if(strcmp(n.name(),"w:t")) return;
        string s=n.child_value();
        auto i=leadingSpaces(s);
        if(i==0 && s.empty()) continue;
        if(i==s.size()) n.remove_children();
        else {
            if(i) n.text().set(s.c_str()+i);
            return;
        }
    }
}
// Use paragraph-wide neighbors, since WPS may put a decimal point in
// a different run from its digits. Breaks/tabs are represented by zero.
static bool western(const string &s,size_t i) {
    auto digit=[](char c){return c>='0' && c<='9';};
    auto letter=[](char c){return (c>='A' && c<='Z') || (c>='a' && c<='z');};
    char c=s[i],a=i?s[i-1]:0,b=s[i+1];
    if(digit(c) || letter(c)) return true;
    if(c=='%' && digit(a)) return true;
    if((c=='.' || c==',' || c==':' || c=='/') && digit(a) && digit(b)) return true;
    if((c=='-' || c=='+') && digit(b)) return true;
    if(c==' ' || c=='.' || c=='-' || c=='\'') return letter(a) && letter(b);
    return false;
}
static void formatRuns(Node p,const string &cn,const string &latin,const string &signer,
                       int size,bool grid,size_t &splits,size_t inlineEnd,
                       const Json &heading2,int tracking) {
    const string prefix=inlineEnd?heading2.at("font").get<string>():"";
    const int prefixSpacing=inlineEnd?trackingTwips(heading2):0;
    const int prefixSize=inlineEnd?num(heading2,"size",2):0;
    string text;
    for(auto r:p.children("w:r")) for(auto n:r.children()) {
        if(!strcmp(n.name(),"w:t")) text+=n.child_value();
        else if(strcmp(n.name(),"w:rPr")) text+='\0';
    }
    auto name=string::npos;
    if(!signer.empty()) {
        auto pos=text.find("：");
        if(pos!=string::npos) name=pos+3;
        else if((pos=text.find(':'))!=string::npos) name=pos+1;
    }
    size_t pos=0;
    for(auto r=p.child("w:r");r;) {
        auto next=r.next_sibling("w:r");
        Node out=r;
        int current=-1;
        for(auto n=r.first_child();n;) {
            auto after=n.next_sibling();
            if(!strcmp(n.name(),"w:rPr")) {n=after;continue;}
            if(strcmp(n.name(),"w:t") || !*n.child_value()) {
                if(strcmp(n.name(),"w:t")) ++pos;
                if(out!=r) out.append_move(n);
                n=after;
                continue;
            }
            // UTF-8 continuation bytes always have the same (non-ASCII)
            // classification as their leading byte. Never split a codepoint.
            size_t end=pos+strlen(n.child_value());
            bool first=true;
            while(pos<end) {
                size_t start=pos;
                auto style=[&](size_t i){return (i<inlineEnd?4:i>=name?2:0)+(western(text,i)?1:0);};
                int kind=style(pos);
                while(++pos<end && style(pos)==kind) {}
                if(kind!=current) {
                    if(current!=-1) {
                        check(++splits<=100000,"文档中混排片段过多，请分篇处理");
                        out=p.insert_child_after("w:r",out);
                        for(auto a:r.attributes()) out.append_copy(a);
                        out.append_copy(r.child("w:rPr"));
                    }
                    const auto &face=(kind&4)?prefix:(kind&2)?signer:cn;
                    font(props(out,"w:rPr"),face,(kind&1)?latin:face,(kind&4)?prefixSize:size,grid && !(kind&4),
                         (kind&4)?prefixSpacing:tracking);
                    current=kind;
                }
                Node part=first?n:out.append_child("w:t");
                if(!first) for(auto a:n.attributes()) part.append_copy(a);
                if(first && out!=r) out.append_move(n);
                if(!first || pos<end) {
                    part.text().set(text.substr(start,pos-start).c_str());
                    set(part,"xml:space","preserve");
                }
                first=false;
            }
            n=after;
        }
        if(current==-1) font(props(r,"w:rPr"),cn,latin,size,grid,tracking);
        r=next;
    }
}
static void formatParagraph(Node p,const Line &l,const Json &t,int dateWidth,bool gap,bool grid,size_t &splits) {
    auto &role=l.role;
    if(role=="keep" || role=="issuer") return;
    auto &b=t.at("body");
    bool mixed=role=="inline2";
    bool heading=role.find("heading")==0, title=role=="title";
    bool block=role=="chapterNumber" || role=="chapter" || role=="subtitle";
    const auto &spec=(title || heading)?t.at(role):role=="chapter"?t.at("heading1"):
                     role=="chapterNumber"?t.at("heading2"):b;
    const bool ordinary=role=="body" || mixed;
    const bool styled=ordinary || title || heading;
    const auto &closing=t.at("closing");
    int size=num(spec,"size",2), line=num(title || (heading && !spec.at("follow_body").get<bool>())?spec:b,"line_spacing",20);
    bool useGrid=grid && ordinary;
    int tracking=styled && !useGrid?trackingTwips(spec):0;
    auto cn=spec.at("font").get<string>(), latin=t.at("latin").at("font").get<string>();
    if(role=="mark") cn=t.at("mark").at("font").get<string>();
    Node pr=props(p,"w:pPr");
    clearWhiteFill(pr);
    if(title || heading || block || role=="signature") val(pr,"w:keepNext",1);
    if(mixed) {
        val(pr,"w:keepNext",0);
        val(pr,"w:outlineLvl",9);
    } else if(heading) val(pr,"w:outlineLvl",role.back()-'1');
    else if(role=="chapter") val(pr,"w:outlineLvl",0);
    else if(title || pr.child("w:outlineLvl")) val(pr,"w:outlineLvl",9);
    val(pr,"w:snapToGrid",0);
    auto sp=child(pr,"w:spacing");
    for(auto k:{"w:beforeLines","w:afterLines","w:beforeAutospacing","w:afterAutospacing"}) sp.remove_attribute(k);
    set(sp,"w:lineRule","exact"); set(sp,"w:line",line);
    int before=styled?num(spec,"space_before",20):0;
    if(gap) {
        if(role=="signature") before=num(closing,"signature_lines",line);
        if(role=="attachment") before=num(closing,"attachment_lines",line);
        if(role=="recipient") before=num(closing,"recipient_lines",line);
    }
    set(sp,"w:before",before);set(sp,"w:after",styled?num(spec,"space_after",20):0);
    if(styled) val(pr,"w:contextualSpacing",0);
    bool numbered=pr.child("w:numPr");
    int first=(role=="body" || mixed || heading || role=="attachment")?num(b,"first_line_indent_chars",100,12):0;
    if((role=="body" || mixed || heading) && !numbered) clearLeadingSpaces(p);
    else first=std::max(0,first-l.leadingIndent);
    int left=0,right=0;
    string align=styled?spec.at("alignment").get<string>():"both";
    if(role=="mark" || role=="recipient" || role=="attachment") align="left";
    if(role=="number" || block) align="center";
    if(role=="signer"){align="right";right=num(closing,"signer_inset_chars",100);}
    if(role=="signature" || role=="date") {
        align="right"; right=num(closing,"date_inset_chars",100);
        if(role=="signature") right=std::max(0,right+(dateWidth-chars(l.text))*50);
    }
    if(!numbered) indent(pr,first,left,right,size);
    set(child(pr,"w:jc"),"w:val",align);
    font(child(pr,"w:rPr"),cn,latin,size,useGrid,tracking);
    formatRuns(p,cn,latin,role=="signer"?t.at("signer_name").at("font").get<string>():"",size,useGrid,splits,mixed?l.inlineEnd:0,t.at("heading2"),tracking);
}
static std::set<string> webStyles(Package &pkg) {
    std::set<string> ids;
    if(!pkg.has("word/styles.xml")) return ids;
    Xml styles;
    parse(styles,pkg.read("word/styles.xml"));
    auto root=styles.child("w:styles");
    for(auto style:root.children("w:style")) {
        if(string(style.attribute("w:type").value())!="paragraph") continue;
        string name=style.child("w:name").attribute("w:val").value();
        if(style.attribute("w:styleId").value()[0] && (name=="Normal (Web)" || name=="正文(Web)" || name=="正文 (Web)"))
            ids.insert(style.attribute("w:styleId").value());
    }
    return ids;
}
static void pageSetup(Node section,const Json &t,bool page,bool grid) {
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
        // Grid pitch is additive. Target the actual body runs, which may
        // be much larger than Normal. Never squeeze text to fit a narrow section.
        double bodyPt=num(t.at("body"),"size",2)/2.0;
        set(g,"w:charSpace",int(std::round(std::max(0.0,double(w)/(20*count)-bodyPt)*4096)));
    }
}

static void footerXml(Package &pkg,const string &path,const Json &t,bool even) {
    Xml xml;
    auto root=xml.append_child("w:ftr");set(root,"xmlns:w",W);
    auto p=root.append_child("w:p"),pr=p.append_child("w:pPr");
    string align=t.at(even?"even":"odd").get<string>(), face=t.at("font").get<string>();
    set(child(pr,"w:jc"),"w:val",align);
    int inset=num(t,"inset_chars",100,10),sz=num(t,"size",2),dash=num(t,"dash_size",2);
    indent(pr,0,align=="left"?inset:0,align=="right"?inset:0,dash);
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
    const auto &number=t.at("page_number");
    // Word uses a single switch for both headers and footers. Keep distinct
    // existing headers even when all new page numbers are centered.
    bool useEven=number.at("odd")!=number.at("even") ||
        (wasEven && std::any_of(sections.begin(),sections.end(),[](Node sec){
            return bool(sec.child("w:headerReference"));
        }));
    std::map<string,string> ids;
    std::set<string> verified;
    vector<Node> replaceRefs;
    for(auto sec:sections) {
        if(useEven && !wasEven && sec.find_child_by_attribute("w:headerReference","w:type","even")) {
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
    if(useEven) val(s,"w:evenAndOddHeaders",1);
    else s.remove_child("w:evenAndOddHeaders");
    for(auto sec:sections) {
        if(useEven && !wasEven) {
            auto hdr=sec.find_child_by_attribute("w:headerReference","w:type","default");
            if(hdr) set(sec.insert_copy_after(hdr,hdr),"w:type","even");
        }
        for(string type:{"default","even","first"}) {
            if(type=="even" && !useEven) continue;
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
static bool softBreak(Node n) {
    if(!strcmp(n.name(),"w:cr")) return true;
    if(strcmp(n.name(),"w:br")) return false;
    auto type=n.attribute("w:type");
    return !type || !strcmp(type.value(),"textWrapping");
}
// Move the prefix rather than cloning a complete paragraph. Keep the
// section break on the last piece and pageBreakBefore on the first.
static void splitAt(Node p,Node br) {
    auto before=p.parent().insert_child_before("w:p",p);
    auto pr=p.child("w:pPr");
    if(pr) {
        before.append_copy(pr).remove_child("w:sectPr");
        pr.remove_child("w:pageBreakBefore");
    }
    auto run=br.parent();
    for(auto n=p.first_child();n && n!=run;) {
        auto next=n.next_sibling();
        if(n!=pr) before.append_move(n);
        n=next;
    }
    Node prefix;
    for(auto n=run.first_child();n && n!=br;) {
        auto next=n.next_sibling();
        if(strcmp(n.name(),"w:rPr")) {
            if(!prefix) {
                prefix=before.append_child("w:r");
                for(auto a:run.attributes()) prefix.append_copy(a);
                if(auto rp=run.child("w:rPr")) prefix.append_copy(rp);
            }
            prefix.append_move(n);
        }
        n=next;
    }
    run.remove_child(br);
    if(!run.first_child() || (run.first_child()==run.child("w:rPr") && !run.first_child().next_sibling()))
        p.remove_child(run);
}
// Only convert line breaks adjoining an explicit numbered heading. Preview
// and output use the same normalized paragraphs, including their indices.
static void separateHeadings(Node p,size_t &count) {
    if(p.child("w:pPr").child("w:numPr") || protectedLine(p)) return;
    Node pending;
    string line;
    bool hasPrefix=false,afterHeading=false;
    auto finishLine=[&] {
        auto s=trim(line);
        auto level=heading(s);
        if(pending && hasPrefix && !s.empty() && (!level.empty() || afterHeading)) {
            check(++count<=100000,"段落数超过 10 万");
            splitAt(p,pending);
        }
        afterHeading=!level.empty() && chars(s)<=80 && s.find("。")==string::npos;
        hasPrefix=hasPrefix || !s.empty();
        line.clear();
    };
    for(auto r:p.children("w:r")) for(auto n:r.children()) {
        if(softBreak(n)) {
            finishLine();
            pending=n;
        } else if(!strcmp(n.name(),"w:t")) line+=n.child_value();
    }
    if(pending) finishLine();
}
// Read the original formatting before clearing bold. Font transitions are
// only used as evidence when the following text actually changes face.
static size_t inlineBoundary(Node p) {
    string text,face;
    bool bold=false,started=false;
    size_t change=0;
    for(auto r:p.children("w:r")) {
        auto pr=r.child("w:rPr");
        bool strong=on(pr.child("w:b")) || on(pr.child("w:bCs"));
        string family=pr.child("w:rFonts").attribute("w:eastAsia").value();
        for(auto n:r.children()) {
            if(!strcmp(n.name(),"w:rPr")) continue;
            if(strcmp(n.name(),"w:t")) {
                text+=softBreak(n)?'\n':'\0';
                continue;
            }
            string part=n.child_value();
            if(!started) part.erase(0,leadingSpaces(part));
            if(part.empty()) continue;
            if(!started) {
                bold=strong;face=family;started=true;
            } else if(!change && ((bold && !strong) ||
                      (!face.empty() && !family.empty() && family!=face))) change=text.size();
            text+=part;
        }
    }
    return headingEnd(text,change);
}
static void process(Package &pkg,const Json &options,Json &report,gw_result *result) {
    auto t=Json::parse(kDefault);
    if(options.contains("template")) t.merge_patch(options.at("template"));
    validateLayout(t);
    const auto &defaults=t.at("options");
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
    bool apply=options.value("paragraphs",defaults.at("paragraphs").get<bool>());
    size_t separated=0;
    if(apply) for(auto p:body.children("w:p")) separateHeadings(p,separated);
    int protectedCount=0;
    for(auto p:body.children("w:p")) {
        auto pr=p.child("w:pPr");
        if(pr.child("w:sectPr")) sections.push_back(pr.child("w:sectPr"));
        bool skip=protectedLine(p);
        if(skip) ++protectedCount;
        string text;
        for(auto r:p.children("w:r")) text+=runText(r);
        lines.push_back({trim(text),pr.child("w:pStyle").attribute("w:val").value(),skip?"keep":"",
                         !strcmp(pr.child("w:jc").attribute("w:val").value(),"center"),0,leadingIndent(text)});
        paragraphs.push_back(p);
        check(lines.size()<=100000,"段落数超过 10 万");
    }
    if(protectedCount) warnings.push_back("已保护 "+to_string(protectedCount)+" 个含图片、域、链接或修订等内容的段落");
    classify(lines);
    auto overrides=options.value("roles",Json::object());
    if(inspect) report["lines"]=Json::array();
    size_t formatted=0,splits=0;
    for(size_t i=0;i<lines.size();i++) {
        auto &l=lines[i];
        bool manual=overrides.contains(to_string(i));
        if(l.role!="keep" && manual) {
            l.role=overrides.at(to_string(i)).get<string>();
            check(validRole(l.role),"未知段落类型");
        }
        if((l.role=="heading2" && !manual) || l.role=="inline2") {
            l.inlineEnd=inlineBoundary(paragraphs[i]);
            l.role=l.inlineEnd?"inline2":"heading2";
        }
        if(inspect && l.role!="keep") {
            auto preview=l.text.substr(0,240);
            while(preview.size()<l.text.size() && ((unsigned char)l.text[preview.size()]&192)==128) preview.pop_back();
            report["lines"].push_back({{"index",i},{"text",preview},{"role",l.role}});
        }
    }
    if(inspect) return;
    bool page=options.value("page",defaults.at("page").get<bool>()), grid=options.value("grid",defaults.at("grid").get<bool>());
    auto web=apply?webStyles(pkg):std::set<string>{};
    if(apply) for(size_t i=0;i<lines.size();i++) {
        auto &l=lines[i];
        if(l.role=="keep" || l.role=="issuer") continue;
        int dateWidth=8;
        if(l.role=="signature" && i+1<lines.size()) {
            dateWidth=0;
            for(unsigned char c:lines[i+1].text)
                if(c<128) dateWidth+=1; else if((c&192)!=128) dateWidth+=2;
            dateWidth=(dateWidth+1)/2;
        }
        if(web.count(l.style)) paragraphs[i].child("w:pPr").remove_child("w:pStyle");
        formatParagraph(paragraphs[i],l,t,dateWidth,i>0 && !lines[i-1].text.empty(),grid,splits);
        ++formatted;
    }
    auto last=body.child("w:sectPr");
    if(!last) last=body.append_child("w:sectPr");
    sections.push_back(last);
    if(page || grid) for(auto sec:sections) pageSetup(sec,t,page,grid);
    report["paragraphs"]=formatted;
    report["footer"]=options.value("footer",defaults.at("footer").get<bool>()) && footer(pkg,root,sections,t,cfg,warnings);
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
