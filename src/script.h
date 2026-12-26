#pragma once
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <cstdint>
#include <charconv>
#include <algorithm>
#include "leader_names.h"

namespace v2 {
using std::string;
using std::string_view;
struct Color {
    uint32_t rgb=0;
    unsigned length=0;
};
// The game sees a one-byte section sign. Count the entire directive as zero glyphs.
inline Color color(string_view s) {
    if(!s.starts_with("\xA7" "EC(")) return {};
    unsigned i=4, rgb=0;
    for(int channel=0;channel<3;++channel){
        while(i<s.size() && s[i]==' ') ++i;
        unsigned start=i, v=0;
        while(i<s.size() && s[i]>='0' && s[i]<='9'){
            if(i-start>=3) return {};
            v=v*10+s[i++]-'0';
        }
        if(start==i || v>255) return {};
        rgb=rgb*256+v;
        while(i<s.size() && s[i]==' ') ++i;
        if(i==s.size() || s[i++]!=(channel<2?',':')')) return {};
    }
    return {rgb,i};
}
struct Event {
    bool super=false;
    string voice,video,picture,style;
    std::vector<string> options;
};
struct Edit {size_t at, length; string replacement;};
struct Source {
    std::map<int,Event> events;
    std::vector<Edit> edits;
    unsigned killNames=0;
    // Keep positions and line numbers stable even if the engine reads in small blocks.
    void apply(char* block,size_t offset,size_t n) const {
        for(auto& e:edits){
            if(e.at>=offset+n) break;
            if(e.at+e.length<=offset) continue;
            for(auto i=std::max(offset,e.at);i<std::min(offset+n,e.at+e.length);++i){
                char& c=block[i-offset];
                if(i-e.at<e.replacement.size()) c=e.replacement[i-e.at];
                else if(c!='\n' && c!='\r') c=' ';
            }
        }
    }
    void normalize(string_view text){
        // An editor may encode § as CP936 A1 EC or UTF-8 C2 A7.
        for(size_t i=0;(i=text.find("EC(",i))!=text.npos;i+=3){
            if(i<2 || (text.substr(i-2,2)!="\xa1\xec" && text.substr(i-2,2)!="\xc2\xa7")) continue;
            string temp="\xa7";
            temp+=text.substr(i,40);
            if(!color(temp).length) continue;
            auto marker=text.substr(i-2,2);
            auto end=text.find(marker,i+3);
            if(end!=text.npos && end+2<text.size() && text[end+2]=='!' &&
               end-i<4096 && text.find_first_of("\r\n;\"",i)>=end){
                string value="\xa7" "EC(  ";
                value+=text.substr(i+3,end-i-3);
                value+="\xa7!";
                edits.push_back({i-2,end+5-i,std::move(value)});
            }else edits.push_back({i-2,5,"\xa7" "EC( "});
        }
    }
};
inline string lower(string_view s){
    string result(s);
    for(auto& c:result) if(c>='A'&&c<='Z') c+=32;
    return result;
}
inline bool field(string_view k){
    return k=="superevent" || k=="supereventstyle" || k=="supereventvoice" || k=="supereventpicture" ||
           k=="supereventvidoe" || k=="supereventvideo" || k=="eventoptionvoice" || k=="kill_leader_name" ||
           k=="unit_value";
}
struct Token {
    size_t begin,end;
    string_view value;
    bool comment,quoted;
};
inline bool ws(char c){return c==' '||c=='\t'||c=='\n'||c=='\r';}
inline std::vector<Token> tokenize(string_view text, bool extensionComments){
    std::vector<Token> tokens;
    size_t i=0;
    if(text.starts_with("\xef\xbb\xbf")) i=3;
    bool comment=false;
    while(i<text.size()){
        char c=text[i];
        if(ws(c)){if(c=='\r'||c=='\n') comment=false; ++i;continue;}
        if(c=='#'){
            auto e=text.find_first_of("\r\n",i);
            if(e==text.npos) e=text.size();
            ++i;
            while(i<e && ws(text[i])) ++i;
            auto end=text.find_first_of(" \t=\r\n",i);
            if(!extensionComments || comment || !field(lower(text.substr(i,end-i)))) i=e;
            else comment=true;
            continue;
        }
        size_t pos=i++;
        if(c=='"'){
            while(i<text.size() && text[i]!='"' && text[i]!='\n' && text[i]!='\r') ++i;
            auto v=text.substr(pos+1,i-pos-1);
            if(i<text.size() && text[i]=='"') ++i;
            tokens.push_back({pos,i,v,comment,true});
        }else{
            if(c!='=' && c!='{' && c!='}')
                while(i<text.size() && !ws(text[i]) && string_view("=#{}\"").find(text[i])==text.npos) ++i;
            tokens.push_back({pos,i,text.substr(pos,i-pos),comment,false});
        }
    }
    return tokens;
}
inline Source parse(string_view text){
    auto tokens=tokenize(text,true);
    size_t i=0;
    Source src;
    int level=0, id=0;
    bool event=false, option=false, extended=false;
    Event ev;
    for(i=0;i<tokens.size();++i){
        auto& t=tokens[i];
        if(t.quoted) continue;
        if(!t.comment && t.value=="{"){
            ++level;
            string key=(i>=2 && tokens[i-1].value=="=")?lower(tokens[i-2].value):"";
            // The stock scalar move_pop consumes the next token before
            // dispatch. Only alias a block, keeping all read offsets intact.
            if(key=="move_pop" && !tokens[i-2].quoted && !tokens[i-2].comment &&
               !tokens[i-1].quoted && !tokens[i-1].comment)
                src.edits.push_back({tokens[i-2].begin,8,"v2e_move"});
            if(level==1){
                event=key=="country_event" || key=="province_event";
                ev={}; id=0; extended=false;
            }
            if(event && level==2 && key=="option"){
                option=true;
                ev.options.emplace_back();
            }
            continue;
        }
        if(!t.comment && t.value=="}"){
            if(level==2) option=false;
            if(level==1){
                if(event && id>0 && extended) src.events[id]=std::move(ev);
                event=false;
            }
            if(level>0) --level;
            continue;
        }
        if(!event || i+2>=tokens.size() || tokens[i+1].value!="=") continue;
        auto& value=tokens[i+2];
        if(value.comment!=t.comment || (!value.quoted && (value.value=="{" || value.value=="}"))) continue;
        auto k=lower(t.value);
        if(k=="kill_leader_name" || k=="unit_value") continue;
        if(!t.comment && level==1 && k=="id"){
            auto v=value.value;
            std::from_chars(v.data(),v.data()+v.size(),id);
        }
        if(!field(k)) continue;
        if(k=="eventoptionvoice"){
            if(!option || level!=2) continue;
            ev.options.back()=value.value;
        }else{
            if(level!=1) continue;
            if(k=="superevent") ev.super=lower(value.value)=="yes";
            else if(k=="supereventstyle") ev.style=value.value;
            else if(k=="supereventpicture") ev.picture=value.value;
            else if(k=="supereventvoice") ev.voice=value.value;
            else ev.video=value.value;
        }
        extended=true;
        if(!t.comment) src.edits.push_back({t.begin,value.end-t.begin,{}});
        i+=2;
    }
    // Kill_leader_name is an effect extension. The stock parser only accepts an
    // integer for kill_leader, so give every name a stable synthetic ID and
    // rewrite the field in memory. The effect hooks turn that ID back into the
    // target leader at run time, using the triggering country as scope.
    for(size_t n=0;n+2<tokens.size();++n){
        auto& key=tokens[n];
        if(key.quoted || lower(key.value)!="kill_leader_name") continue;
        auto& eq=tokens[n+1];
        auto& value=tokens[n+2];
        if(eq.quoted || eq.comment!=key.comment || eq.value!="=") continue;
        if(value.comment!=key.comment || value.value.empty()) continue;
        if(!value.quoted && (value.value=="{" || value.value=="}" || value.value=="=")) continue;
        size_t start=key.begin;
        if(key.comment){
            size_t p=key.begin;
            while(p>0 && text[p-1]!='\n' && text[p-1]!='\r'){
                if(text[p-1]=='#'){start=p-1;break;}
                --p;
            }
            if(start==key.begin) continue;
            bool onlySpace=true;
            for(size_t q=start+1;q<key.begin;++q) if(!ws(text[q])){onlySpace=false;break;}
            if(!onlySpace) continue;
        }
        if(text.find_first_of("\r\n",start)<value.end) continue;
        size_t span=value.end-start;
        string replacement="kill_leader="+std::to_string(leaderNameId(value.value));
        if(replacement.size()>span) continue;
        replacement.append(span-replacement.size(),' ');
        src.edits.push_back({start,span,std::move(replacement)});
        ++src.killNames;
    }
    // unit_value is a V2Extend field for sub_unit. The stock parser only knows
    // progress as an existing numeric argument, so rewrite unit_value to
    // progress in place. The effect hook reads the numeric value back from the
    // parsed argument and applies it to the generated regiment.
    {
        std::vector<string> blocks;
        for(size_t n=0;n<tokens.size();++n){
            auto& t=tokens[n];
            if(t.quoted) continue;
            if(!t.comment && t.value=="{"){
                string key=(n>=2 && !tokens[n-1].quoted && tokens[n-1].value=="=")?lower(tokens[n-2].value):"";
                blocks.push_back(std::move(key));
                continue;
            }
            if(!t.comment && t.value=="}"){
                if(!blocks.empty()) blocks.pop_back();
                continue;
            }
            if(blocks.empty() || blocks.back()!="sub_unit") continue;
            if(lower(t.value)!="unit_value") continue;
            if(n+2>=tokens.size()) continue;
            auto& eq=tokens[n+1];
            auto& val=tokens[n+2];
            if(eq.quoted || eq.comment!=t.comment || eq.value!="=") continue;
            if(val.comment!=t.comment) continue;
            if(!val.quoted && (val.value=="{" || val.value=="}" || val.value=="=")) continue;
            if(t.comment){
                size_t start=t.begin;
                bool found=false;
                while(start>0 && text[start-1]!='\n' && text[start-1]!='\r'){
                    if(text[start-1]=='#'){--start;found=true;break;}
                    --start;
                }
                if(!found) continue;
                bool onlySpace=true;
                for(size_t q=start+1;q<t.begin;++q) if(!ws(text[q])){onlySpace=false;break;}
                if(!onlySpace) continue;
                if(text.find_first_of("\r\n",start)<val.end) continue;
                size_t after=val.end;
                while(after<text.size() && (text[after]==' ' || text[after]=='\t')) ++after;
                if(after<text.size() && text[after]!='\r' && text[after]!='\n' && text[after]!='#') continue;
                string raw(text.substr(val.begin,val.end-val.begin));
                string replacement="progress="+raw;
                size_t span=val.end-start;
                if(replacement.size()>span) continue;
                replacement.append(span-replacement.size(),' ');
                src.edits.push_back({start,span,std::move(replacement)});
            }else{
                string replacement="progress";
                size_t span=t.end-t.begin;
                if(replacement.size()>span) continue;
                replacement.append(span-replacement.size(),' ');
                src.edits.push_back({t.begin,span,std::move(replacement)});
            }
        }
    }
    // HOI4-compatible hidden_effect = { ... } is an alias for the stock
    // hidden_tooltip = { ... } effect (CHiddenEffect), which executes child
    // effects while its description returns an empty string. hidden_tooltip is
    // one character longer than hidden_effect, so consume the whitespace/equal
    // span in place; this requires the normal "hidden_effect = {" spelling.
    for(size_t n=0;n+2<tokens.size();++n){
        auto& key=tokens[n];
        if(key.quoted || key.comment || lower(key.value)!="hidden_effect") continue;
        auto& eq=tokens[n+1];
        auto& value=tokens[n+2];
        if(eq.quoted || eq.comment || eq.value!="=") continue;
        if(value.comment || value.quoted || value.value!="{") continue;
        size_t start=key.begin;
        size_t span=value.begin-start;
        if(span<sizeof("hidden_tooltip=")-1) continue;
        if(text.find_first_of("\r\n#",start)<value.begin) continue;
        string replacement="hidden_tooltip=";
        replacement.append(span-replacement.size(),' ');
        src.edits.push_back({start,span,std::move(replacement)});
    }
    // HOI4-compatible custom_effect_tooltip = <loc key>. clear_news_flag is an
    // otherwise unused effect whose slot-9 description is empty and whose
    // string field lives at +0x20. Rewrite it to a quoted, marked news flag so
    // the effect hooks can recognise it, skip execution, and render the key as
    // a description. The @K: marker never appears in normal news flag names.
    for(size_t n=0;n+2<tokens.size();++n){
        auto& key=tokens[n];
        if(key.quoted || key.comment || lower(key.value)!="custom_effect_tooltip") continue;
        auto& eq=tokens[n+1];
        auto& value=tokens[n+2];
        if(eq.quoted || eq.comment || eq.value!="=") continue;
        if(value.comment || value.value.empty()) continue;
        if(!value.quoted && (value.value=="{" || value.value=="}" || value.value=="=")) continue;
        if(value.value.find_first_of("\"\\")!=string_view::npos) continue;
        if(text.find_first_of("\r\n#",key.begin)<value.end) continue;
        string replacement="clear_news_flag=\"@K:";
        replacement.append(value.value);
        replacement+='\"';
        size_t span=value.end-key.begin;
        if(replacement.size()>span) continue;
        replacement.append(span-replacement.size(),' ');
        src.edits.push_back({key.begin,span,std::move(replacement)});
    }
    return src;
}
}
