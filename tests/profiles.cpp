#include "profiles.h"
#include <iostream>
using namespace gw::profiles;
#define REQUIRE(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
template<class F> void rejected(F fn){
    try{fn();}catch(const std::exception &){return;}
    throw std::runtime_error("invalid profile accepted");
}
int main(){
    Json original=normalize(Json::object());
    REQUIRE(original["body"]["line_spacing"]==30);
    Json legacy={{"name","旧模板"},{"body",{{"line_spacing",28}}},{"page",{{"top_cm",3.7}}}};
    auto first=normalize(legacy);
    REQUIRE(first["page"]["top_cm"]==3.7 && first["body"]["line_spacing"]==28);
    REQUIRE(first["options"]["footer"]==true && first["body"]["char_spacing"]==0);
    auto other=first;
    other["name"]="会议纪要";
    other["body"]["char_spacing"]=-0.25;
    other["body"]["first_line_indent_chars"]=1.5;
    other["options"]["grid"]=true;
    other["options"]["page"]=false;
    other["heading2"]["follow_body"]=false;
    other["heading2"]["line_spacing"]=33;
    other["page_number"]["even"]="left";
    other["closing"]["signature_lines"]=2;
    Json state=startup(other);
    auto reloaded=restore(parse(state.dump(2)));
    REQUIRE(reloaded==other);
    REQUIRE(restore(startup(first))==first);
    REQUIRE(restore(startup(original))==original);
    REQUIRE(first["body"]["char_spacing"]==0);
    auto extra=other;
    extra["queue"]="private";extra["body"]["path"]="private";
    REQUIRE(startup(extra)==state);
    rejected([]{parse("{");});
    rejected([]{parse(std::string(25,'[')+std::string(25,']'));});
    rejected([&]{auto malformed=state;malformed["active"]["page"]["top_cm"]=-1;restore(malformed);});
    rejected([&]{auto malformed=state;malformed["active"]["body"]["size"]=15.75;restore(malformed);});
    rejected([&]{auto malformed=state;malformed["active"]["page_number"]["dash_size"]=10.1;restore(malformed);});
    rejected([&]{auto malformed=state;malformed["active"]["heading1"]["size"]=29;restore(malformed);});
    rejected([&]{auto malformed=state;malformed["active"]["options"]["grid"]="yes";restore(malformed);});
    rejected([&]{auto malformed=state;malformed["format"]="unknown";restore(malformed);});
    rejected([&]{auto malformed=state;malformed["active"].erase("name");restore(malformed);});
    std::cout<<"Profile round trip, migration, switching, privacy and validation passed\n";
}
