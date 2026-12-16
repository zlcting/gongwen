#include "roles.h"
#include <algorithm>
#include <cctype>
#include <string_view>

namespace gw {
using std::string;
static bool starts(const string &s,const string &p) {return s.compare(0,p.size(),p)==0;}
static bool ends(const string &s,const string &p) {return s.size()>=p.size() && s.compare(s.size()-p.size(),p.size(),p)==0;}
static bool anyPrefix(const string &s,std::initializer_list<const char*> list) {
    for(auto p:list) if(starts(s,p)) return true;
    return false;
}
int chars(const string &s) {
    return int(std::count_if(s.begin(),s.end(),[](unsigned char c){return (c&192)!=128;}));
}
static size_t spaceBytes(const string &s,size_t i) {
    if(!s.compare(i,3,"　") || !s.compare(i,3,"\u2003")) return 3;
    if(!s.compare(i,2,"\u00a0")) return 2;
    return i<s.size() && s[i]==' '?1:0;
}
size_t leadingSpaces(const string &s) {
    size_t i=0;
    while(auto n=spaceBytes(s,i)) i+=n;
    return i;
}
int leadingIndent(const string &s) {
    int amount=0;
    for(size_t i=0;i<s.size() && amount<1200;) {
        auto n=spaceBytes(s,i);
        if(!n) break;
        amount+=n==3?100:50;
        i+=n;
    }
    return amount;
}
string trim(string s) {
    size_t i=0, j=s.size();
    while(i<j) {
        if(std::isspace((unsigned char)s[i])) ++i;
        else if(auto n=spaceBytes(s,i)) i+=n;
        else break;
    }
    while(i<j) {
        if(std::isspace((unsigned char)s[j-1])) --j;
        else if(j-i>=3 && spaceBytes(s,j-3)==3) j-=3;
        else if(j-i>=2 && spaceBytes(s,j-2)==2) j-=2;
        else break;
    }
    return s.substr(i,j-i);
}
bool validRole(const string &s) {
    for(auto p:{"keep","title","subtitle","chapterNumber","chapter","body","heading1","heading2","inline2","heading3","heading4",
                "recipient","attachment","date","signature","mark","issuer","number","signer"})
        if(s==p) return true;
    return false;
}
static size_t digits(const string &s,size_t i,bool chinese) {
    const string set=chinese?"一二三四五六七八九十百千万〇零两":"０１２３４５６７８９";
    while(i<s.size()) {
        if(!chinese && s[i]>='0' && s[i]<='9') ++i;
        else if(i+3<=s.size() && set.find(s.substr(i,3))!=string::npos) i+=3;
        else break;
    }
    return i;
}
static bool isDate(const string &s) {
    if(chars(s)>16 || !ends(s,"日")) return false;
    for(bool cn:{false,true}) {
        size_t i=0;
        for(auto unit:{"年","月","日"}) {
            auto j=digits(s,i,cn);
            if(i==j || (i==0 && chars(s.substr(0,j))!=4) || s.compare(j,3,unit)!=0) break;
            i=j+3;
            if(i==s.size()) return true;
        }
    }
    return false;
}
string heading(const string &s) {
    size_t start=starts(s,"（")?3:starts(s,"(")?1:0;
    for(bool cn:{true,false}) {
        auto j=digits(s,start,cn);
        if(j==start || j>=s.size() || chars(s.substr(start,j-start))>3) continue;
        string tail=s.substr(j);
        if(start && anyPrefix(tail,{"）",")"})) return cn?"heading2":"heading4";
        if(start) continue;
        if(starts(tail,"、")) return cn?"heading1":"heading3";
        if(!cn && anyPrefix(tail,{".","．"})) {
            auto i=starts(tail,".")?1u:3u;
            if(digits(tail,i,false)==i) return "heading3";
        }
    }
    return "";
}
// Return the UTF-8 boundary only if a body follows. Do not stop inside
// quoted speech, parentheses, book titles, decimal numbers or initials.
size_t headingEnd(const string &text,size_t formatChange) {
    std::string_view s(text);
    std::vector<std::string_view> closers;
    for(size_t i=0;i<s.size();) {
        auto start=i++;
        while(i<s.size() && ((unsigned char)s[i]&192)==128) ++i;
        auto ch=s.substr(start,i-start);
        if(!closers.empty() && ch==closers.back()) closers.pop_back();
        else if(ch=="“") closers.push_back("”");
        else if(ch=="‘") closers.push_back("’");
        else if(ch=="《") closers.push_back("》");
        else if(ch=="「") closers.push_back("」");
        else if(ch=="（") closers.push_back("）");
        else if(ch=="(") closers.push_back(")");
        else if(ch=="\"") closers.push_back("\"");
        if(!closers.empty()) continue;
        if(ch=="。" || ch=="！" || ch=="？" || ch=="!" || ch=="?" || ch=="\n" ||
           (ch=="." && i<s.size() && (s[i]==' ' || (unsigned char)s[i]>=128))) {
            return i<s.size() && !trim(text.substr(i)).empty()?i:0;
        }
        // A transition after the number alone is common and not a title.
        // Keep a following punctuation mark with the title.
        if(i==formatChange && ch!="）" && ch!=")" && i<s.size()) {
            auto tail=trim(text.substr(i));
            if(!tail.empty() && !anyPrefix(tail,{"。","！","？","!","?",".","，",",","、","；","："}))
                return i;
        }
    }
    return 0;
}
static bool shortLabel(const string &s) {
    if(chars(s)>64) return false;
    for(auto c:{"。","；","！","？","：",":","，","\n"}) if(s.find(c)!=string::npos) return false;
    return true;
}
void classify(std::vector<Line> &lines) {
    bool preamble=true, intro=true, title=false, hasNumber=false;
    int previous=-1;
    for(size_t i=0;i<lines.size();i++) {
        auto &line=lines[i];
        if(line.role=="keep") continue;
        const auto &s=line.text;
        auto &r=line.role;
        if(s.empty()) {r="keep";continue;}
        if(preamble && ((s.size()==6 && digits(s,0,false)==6) ||
            anyPrefix(s,{"绝密","机密","秘密★","秘密▲"}) || s=="秘密" || s=="特急" || s=="加急" || s=="平急"))
            r="mark";
        else if(preamble && ends(s,"文件") && shortLabel(s) && s.find("关于")==string::npos)
            r="issuer";
        else if(preamble && s.find("签发人")!=string::npos && chars(s)<55) {r="signer";hasNumber=true;}
        else if(preamble && ends(s,"号") && (s.find("〔")!=string::npos || s.find("[")!=string::npos))
            {r="number";hasNumber=true;}
        else {
            preamble=false;
            auto style=line.style;
            for(auto &c:style) if(c>='A' && c<='Z') c+=32;
            const auto prev=previous>=0?lines[previous].role:string();
            // Only treat an isolated, centered Chinese numeral as a chapter marker.
            // Ordinary inline headings such as （一）安排 keep their original level.
            if(line.centered && starts(s,"（") && ends(s,"）") && s.size()>6 &&
               chars(s)<=5 && digits(s,3,true)==s.size()-3) r="chapterNumber";
            else if((prev=="title" || prev=="chapter" || prev=="chapterNumber") &&
                    starts(s,"——") && chars(s)<=80) r="subtitle";
            else if(prev=="chapterNumber" && line.centered && shortLabel(s)) r="chapter";
            else if(isDate(s)) {
                r="date";
                if(previous>=0) {
                    auto &prev=lines[previous];
                    if(prev.role=="body" && chars(prev.text)<=32 && shortLabel(prev.text)) prev.role="signature";
                }
            } else if(anyPrefix(s,{"附件：","附件:","附件说明：","附件说明:"})) r="attachment";
            else if(intro && (ends(s,"：") || ends(s,":")) && chars(s)<=80) r="recipient";
            else if(auto level=heading(s);!level.empty()) r=level;
            else if(style=="title" || style=="标题") r="title";
            else if(!title && intro && shortLabel(s) && (hasNumber || !starts(style,"heading") || style=="heading1"))
                r="title";
            else if(style.size()==8 && starts(style,"heading") && style.back()>='1' && style.back()<='4') r=style;
            else r="body";
            if(r=="title") title=true;
            else if(r!="subtitle") intro=false;
        }
        previous=int(i);
    }
}
}
