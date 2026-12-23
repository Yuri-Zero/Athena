#pragma once
#include "v2.h"
#include <fstream>

namespace v2 {
struct Style {
    int width,mediaHeight,font,head,buttonSize,shade,dim;
    int margin,spacing,titleHeight,titleWidth,captionPad,captionHeight,captionInset;
    int buttonHeight,buttonWidth,buttonGap,columns,offsetX,offsetY;
    UINT titleAlign,captionAlign,buttonAlign;
    bool ornaments,frame,shadow,overlayTitle;
    string position,face,titleFace,buttonFace;
    string panelImage,titleImage,buttonImage,hoverImage,pressedImage;
    DWORD accent,panel,border,titleBg,titleColor,captionBg,captionColor;
    DWORD buttonBg,buttonColor,buttonBorder,hoverBg,hoverColor,pressedBg;
};
namespace theme {
inline string trim(string_view v){
    size_t start=v.find_first_not_of(" \t\r\n");
    if(start==v.npos) return {};
    auto t=v.substr(start,v.find_last_not_of(" \t\r\n")-start+1);
    if(t.size()>1 && t.front()=='"' && t.back()=='"') t=t.substr(1,t.size()-2);
    return string(t);
}
using Values=std::map<string,string>;
struct Ini {
    Values defaults,overrides;
    bool found=false;
    explicit Ini(std::istream& input,string_view name){
        string section="style."+lower(name);
        Values* current=nullptr;
        string line;
        while(std::getline(input,line)){
            if(line.starts_with("\xef\xbb\xbf")) line.erase(0,3);
            line=trim(line);
            if(line.empty()||line.front()==';'||line.front()=='#') continue;
            if(line[0]=='['){
                current=nullptr;
                auto end=line.find(']');
                if(end==line.npos) continue;
                auto key=lower(trim(string_view(line).substr(1,end-1)));
                if(key=="superevent") current=&defaults;
                if(!name.empty()&&key==section){current=&overrides;found=true;}
                continue;
            }
            auto split=line.find('=');
            if(!current||split==line.npos) continue;
            auto value=trim(string_view(line).substr(split+1));
            (*current)[lower(trim(string_view(line).substr(0,split)))]=std::move(value);
        }
    }
    string get(const char* key,string fallback={}) const {
        string k=lower(key);
        for(auto source:{&overrides,&defaults}){
            auto it=source->find(k);
            if(it!=source->end()) return it->second;
        }
        return fallback;
    }
    int num(const char* key,int def,int lo,int hi) const {
        string v=get(key);
        int val=0;
        auto [end,ec]=std::from_chars(v.data(),v.data()+v.size(),val);
        return ec==std::errc() && end==v.data()+v.size()?std::clamp(val,lo,hi):def;
    }
    bool flag(const char* key,bool def) const {
        auto v=lower(get(key));
        if(v=="yes" || v=="true" || v=="1") return true;
        if(v=="no" || v=="false" || v=="0") return false;
        return def;
    }
    DWORD rgb(const char* key,DWORD def) const {
        auto v=get(key);
        if(v.starts_with("#")) v.erase(0,1);
        if(v.size()!=6) return def;
        DWORD result=0;
        auto [end,ec]=std::from_chars(v.data(),v.data()+6,result,16);
        return ec==std::errc() && end==v.data()+6?result:def;
    }
    UINT align(const char* key,UINT def) const {
        auto v=lower(get(key));
        return v=="left"?DT_LEFT:v=="right"?DT_RIGHT:v=="center"?DT_CENTER:def;
    }
    Style read() const {
        Style s{};
        s.width=num("Width",800,480,1400);
        s.mediaHeight=num("MediaHeight",510,240,820);
        s.font=num("FontSize",22,14,36);
        s.head=num("TitleSize",28,16,44);
        s.buttonSize=num("ButtonSize",s.font,14,36);
        s.face=get("Font","Microsoft YaHei");
        s.titleFace=get("TitleFont",s.face);
        s.buttonFace=get("ButtonFont",s.face);
        s.margin=num("Margin",10,0,60);
        s.spacing=num("Spacing",12,0,48);
        s.offsetX=num("OffsetX",0,-4096,4096);
        s.offsetY=num("OffsetY",0,-4096,4096);
        s.dim=num("ScreenShade",120,0,255);
        s.shade=num("CaptionShade",158,0,255);
        s.titleHeight=num("TitleHeight",s.head+18,s.head+10,100);
        s.titleWidth=num("TitleWidth",0,0,s.width);
        s.titleAlign=align("TitleAlign",DT_CENTER);
        s.captionAlign=align("CaptionAlign",DT_RIGHT);
        s.buttonAlign=align("ButtonAlign",DT_CENTER);
        s.position=lower(get("CaptionPosition","bottom"));
        s.captionHeight=num("CaptionMaxHeight",s.mediaHeight*2/3,s.font+12,s.mediaHeight);
        s.captionPad=num("CaptionPadding",24,4,64);
        s.captionInset=num("CaptionInset",0,0,120);
        s.buttonHeight=num("ButtonHeight",s.buttonSize+16,s.buttonSize+10,88);
        s.buttonWidth=num("ButtonWidth",0,0,s.width);
        s.buttonGap=num("ButtonGap",6,0,32);
        s.columns=num("ButtonColumns",1,1,3);
        s.ornaments=flag("Ornaments",true);
        s.frame=flag("Frame",true);
        s.shadow=flag("TextShadow",true);
        s.overlayTitle=flag("OverlayTitle",false);
        s.accent=rgb("Accent",0xc7ad77);
        s.panel=rgb("PanelColor",0x121416);
        s.border=rgb("BorderColor",0x726957);
        s.titleBg=rgb("TitleBackground",0x090b0d);
        s.titleColor=rgb("TitleColor",0xf3ecda);
        s.captionBg=rgb("CaptionBackground",0x000000);
        s.captionColor=rgb("CaptionColor",0xf8f7f0);
        s.buttonBg=rgb("ButtonBackground",0x242629);
        s.buttonColor=rgb("ButtonColor",0xf4f0e6);
        s.buttonBorder=rgb("ButtonBorder",0x736955);
        s.hoverBg=rgb("HoverBackground",0x443c30);
        s.hoverColor=rgb("HoverColor",0xffe4a6);
        s.pressedBg=rgb("PressedBackground",0x574328);
        s.panelImage=get("PanelImage");
        s.titleImage=get("TitleImage");
        s.buttonImage=get("ButtonImage");
        s.hoverImage=get("HoverImage");
        s.pressedImage=get("PressedImage");
        return s;
    }
};
}
inline Style loadStyle(const Config& cfg){
    auto file=cfg.folder/L"interface"/L"v2super.ini";
    std::ifstream stream(file,std::ios::binary);
    if(!stream && cfg.folder!=root){
        file=root/L"interface"/L"v2super.ini";
        stream.open(file,std::ios::binary);
    }
    theme::Ini ini(stream,cfg.style);
    if(!cfg.style.empty()&&!ini.found) log("unknown style '%s', using [SuperEvent]",cfg.style.c_str());
    log("style=%s ini=%ls",ini.found?cfg.style.c_str():"default",file.c_str());
    return ini.read();
}

struct Layout {
    int width,height;
    RECT title,media,caption;
    int pad;
    std::vector<RECT> buttons;
};
// The same rectangles are used to draw buttons and to route input.
// The layout grows for extra button rows. The complete panel is scaled at presentation.
inline Layout layout(const Style& s,int options){
    Layout l{};
    int w=s.width,m=s.margin,g=s.spacing;
    l.width=w;
    int tw=std::clamp(s.titleWidth?s.titleWidth:w*3/4,160,w-2*m);
    int tx=(w-tw)/2;
    l.title={tx,m,tx+tw,m+s.titleHeight};
    int top=s.overlayTitle?m:m+s.titleHeight+std::max(0,g-4);
    l.media={m,top,w-m,top+s.mediaHeight};
    int bottom=l.media.bottom;
    int inset=std::min(s.captionInset,(w-2*m-220)/2);
    int upper=top+(s.overlayTitle?s.titleHeight+g:0);
    int available=bottom-upper;
    l.pad=std::min({s.captionPad,(available-s.font-12)/2,(w-2*(m+inset)-100)/2});
    int ch=std::min(available,s.captionHeight+2*l.pad);
    int cy=bottom-ch;
    if(s.position=="top") cy=upper;
    if(s.position=="center") cy=upper+(available-ch)/2;
    if(s.position=="below"){
        cy=bottom;
        ch=s.captionHeight+2*l.pad;
        bottom+=ch;
    }
    l.caption={m+inset,cy,w-m-inset,cy+ch};
    int cols=std::min(std::max(options,1),s.columns);
    int maxWidth=(w-2*m-(cols-1)*s.buttonGap)/cols;
    int bw=std::clamp(s.buttonWidth?s.buttonWidth:(cols==1?w-2*(options>1?w/10:w/6):maxWidth),80,maxWidth);
    for(int i=0;i<options;i++){
        int row=i/cols;
        int count=std::min(cols,options-row*cols);
        int x=(w-count*bw-(count-1)*s.buttonGap)/2+(i%cols)*(bw+s.buttonGap);
        int y=bottom+g+row*(s.buttonHeight+s.buttonGap);
        l.buttons.push_back({x,y,x+bw,y+s.buttonHeight});
    }
    l.height=(l.buttons.empty()?bottom:l.buttons.back().bottom)+m+8;
    return l;
}
}
