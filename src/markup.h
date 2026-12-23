#pragma once
#include "script.h"
#include <utility>
namespace v2 {
// Keep the game's one-byte A7 escape separate from the adjacent CP936 glyph.
// A trailing A7 in a character such as 艇 is part of that glyph.
inline bool palette(char c){
    return c!=0 && string_view("!GRYWB").find(c)!=string_view::npos;
}
template<class Decode> std::wstring dialogText(string_view s,Decode decode){
    std::wstring result;
    size_t begin=0;
    for(size_t i=0;i<s.size();){
        unsigned char ch=s[i];
        size_t mark=ch==0xa7?1:s.substr(i,2)=="\xA1\xEC"||s.substr(i,2)=="\xC2\xA7"?2:0;
        if(mark && i+mark<s.size() && (palette(s[i+mark]) || s.substr(i+mark,3)=="EC(")){
            result+=decode(s.substr(begin,i-begin));
            result+=L'§';
            i+=mark;
            begin=i;
        }else i+=ch>=0x81 && ch<=0xfe && i+1<s.size()?2:1;
    }
    result+=decode(s.substr(begin));
    return result;
}
struct RichText{
    std::wstring plain;
    std::vector<uint32_t> colors;
    explicit RichText(const std::wstring& text,uint32_t defaultColor){
        uint32_t current=defaultColor;
        for(size_t i=0;i<text.size();){
            if(text[i]==L'§' && i+1<text.size()){
                auto c=text[i+1];
                if(c==L'E'){
                    string narrow="\xA7";
                    for(auto j=i+1;j<text.size() && j<i+64 && text[j]<128;j++){
                        narrow+=char(text[j]);
                        if(text[j]==L')') break;
                    }
                    auto code=color(narrow);
                    if(code.length){current=code.rgb;i+=code.length;continue;}
                }else if(c<128 && palette(char(c))){
                    current=c==L'!'?defaultColor:c==L'G'?0x40de72:c==L'Y'?0xffda47:
                            c==L'R'?0xff514a:c==L'B'?0x599ffa:0xffffff;
                    i+=2;continue;
                }
            }
            plain+=text[i++];
            colors.push_back(current);
        }
    }
};
}
