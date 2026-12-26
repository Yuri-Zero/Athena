#pragma once
#include "sg_model.h"
#include <cmath>
#include <initializer_list>

namespace v2::sg {
namespace layout {
using Names=std::initializer_list<string_view>;

inline const string& scalar(const Node& n){
    if(n.block) n.fail("expected a scalar");
    return n.value;
}
inline void block(const Node& n){
    if(!n.block) n.fail("expected a block");
}
inline bool element(string_view key,Kind& kind){
    if(key=="containerwindowtype" || key=="windowtype") kind=Kind::Panel;
    else if(key=="buttontype" || key=="guibuttontype") kind=Kind::Button;
    else if(key=="icontype") kind=Kind::Image;
    else if(key=="instanttextboxtype" || key=="textboxtype") kind=Kind::Text;
    else if(key=="progressbartype") kind=Kind::Progress;
    else if(key=="gridboxtype") kind=Kind::Grid;
    else return false;
    return true;
}

// Keep script identifiers case-sensitive. Only field names are folded.
struct Fields {
    const Node& node;
    std::map<string,const Node*,std::less<>> items;
    explicit Fields(const Node& n,bool container=false):node(n){
        block(n);
        for(auto& child:n.children){
            if(child.op!="=") child.fail("expected assignment");
            auto key=lower(child.key);
            Kind kind;
            if(container && element(key,kind)) continue;
            if(key.empty()) child.fail("expected a named field");
            if(!items.emplace(key,&child).second) child.fail("duplicate field");
        }
    }
    const Node* take(Names names){
        const Node* result=nullptr;
        for(auto key:names){
            auto it=items.find(key);
            if(it==items.end()) continue;
            if(result) it->second->fail("conflicts with "+result->key);
            result=it->second;
            items.erase(it);
        }
        return result;
    }
    string text(Names keys,string fallback={},size_t limit=4096){
        auto p=take(keys);
        if(!p) return fallback;
        if(scalar(*p).size()>limit) p->fail("text too long");
        return p->value;
    }
    string id(Names keys,string fallback={}){
        auto p=take(keys);
        if(!p && !fallback.empty()) return fallback;
        if(!p || !validKey(scalar(*p))) (p?*p:node).fail("expected a valid identifier");
        return p->value;
    }
    bool flag(Names keys,bool fallback){
        auto p=take(keys);
        if(!p) return fallback;
        auto s=lower(scalar(*p));
        if(s=="yes" || s=="1" || s=="true") return true;
        if(s=="no" || s=="0" || s=="false") return false;
        p->fail("expected yes or no");
    }
    void finish(Names ignored={}){
        for(auto& [key,p]:items)
            if(std::find(ignored.begin(),ignored.end(),key)==ignored.end()) p->fail("unsupported field");
    }
};

inline int integer(const Node& n,int lo,int hi){
    string_view s=scalar(n);
    if(s.size()>1 && s[0]=='+' && s[1]>='0' && s[1]<='9') s.remove_prefix(1);
    int value=0;
    auto end=s.data()+s.size();
    auto r=std::from_chars(s.data(),end,value);
    if(r.ec!=std::errc{} || r.ptr!=end || value<lo || value>hi)
        n.fail("expected integer "+std::to_string(lo)+".."+std::to_string(hi));
    return value;
}
inline int number(Fields& fields,Names keys,int fallback,int lo,int hi){
    auto p=fields.take(keys);
    return p?integer(*p,lo,hi):fallback;
}
inline double decimal(const Node& n,string_view s){
    if(s.size()>1 && s.front()=='+' && s[1]!='-') s.remove_prefix(1);
    double d=0;
    auto end=s.data()+s.size();
    auto r=std::from_chars(s.data(),end,d,std::chars_format::fixed);
    if(r.ec!=std::errc{} || r.ptr!=end || !std::isfinite(d)) n.fail("invalid decimal");
    return d;
}
inline int pixels(const Node& n,int extent,int lo,int hi){
    string_view s=scalar(n);
    auto pct=s.find('%');
    if(pct==s.npos) return integer(n,lo,hi);
    auto v=decimal(n,s.substr(0,pct))*extent/100.;
    s.remove_prefix(pct+1);
    if(s.starts_with('%')) s.remove_prefix(1);
    if(!s.empty()){
        if(s.front()!='+' && s.front()!='-') n.fail("expected a pixel offset");
        v+=decimal(n,s);
    }
    v=std::round(v);
    if(!std::isfinite(v) || v<lo || v>hi) n.fail("percentage out of range");
    return int(v);
}
struct Pair { int x,y; };
inline Pair pair(const Node* node,Pair fallback,Pair extent,Pair lo,Pair hi){
    if(!node) return fallback;
    const Node *a=node,*b=node;
    if(node->block){
        if(node->children.size()==2 && node->children.front().key.empty() && node->children.back().key.empty()){
            a=&node->children[0];b=&node->children[1];
        }else{
            Fields fields(*node);
            a=fields.take({"x","width"});b=fields.take({"y","height"});
            fields.finish();
            if(!a && !b) node->fail("expected a pair");
        }
    }
    if(a) fallback.x=pixels(*a,extent.x,lo.x,hi.x);
    if(b) fallback.y=pixels(*b,extent.y,lo.y,hi.y);
    return fallback;
}
inline Pair dimensions(Fields& f,Pair fallback,Pair extent){
    auto p=f.take({"size"});
    auto a=f.take({"width","maxwidth"}),b=f.take({"height","maxheight"});
    if(p && (a || b)) p->fail("size conflicts with width or height");
    if(a) fallback.x=pixels(*a,extent.x,1,2048);
    if(b) fallback.y=pixels(*b,extent.y,1,1536);
    return pair(p,fallback,extent,{1,1},{2048,1536});
}
inline string anchor(const Node* p,string fallback){
    if(!p) return fallback;
    auto s=lower(scalar(*p));
    if(s.starts_with("centre")) s.replace(0,6,"center");
    if(s=="upper_left" || s=="top_left") return "top_left";
    if(s=="upper_right" || s=="top_right") return "top_right";
    if(s=="lower_left" || s=="bottom_left") return "bottom_left";
    if(s=="lower_right" || s=="bottom_right") return "bottom_right";
    if(s=="center_up" || s=="upper_center" || s=="center_top" || s=="top") return "top";
    if(s=="center_down" || s=="lower_center" || s=="center_bottom" || s=="bottom") return "bottom";
    if(s=="center_left" || s=="left") return "left";
    if(s=="center_right" || s=="right") return "right";
    if(s=="center") return s;
    p->fail("unsupported orientation");
}
inline Pair point(const string& s,Pair size){
    return {s.ends_with("left")?0:s.ends_with("right")?size.x:size.x/2,
            s.starts_with("top")?0:s.starts_with("bottom")?size.y:size.y/2};
}
inline Pair position(Fields& f,Pair size,Pair extent,string* rootAnchor=nullptr){
    auto orientation=anchor(f.take({"orientation","anchor"}),"top_left");
    auto origo=anchor(f.take({"origo"}),orientation);
    // Root orientation is applied by the renderer against the live viewport.
    if(rootAnchor) *rootAnchor=orientation;
    auto origin=point(orientation,rootAnchor?size:extent),offset=point(origo,size);
    auto p=f.take({"position"});
    auto x=f.take({"x"}),y=f.take({"y"});
    if(p && (x || y)) p->fail("position conflicts with x or y");
    auto pos=pair(p,{0,0},extent,{-8192,-8192},{8192,8192});
    if(x) pos.x=pixels(*x,extent.x,-8192,8192);
    if(y) pos.y=pixels(*y,extent.y,-8192,8192);
    return {origin.x-offset.x+pos.x,origin.y-offset.y+pos.y};
}

inline int rgb(const Node& n){
    if(n.block){
        if(n.children.size()!=3) n.fail("expected three RGB channels");
        int value=0;
        for(auto& item:n.children){
            if(!item.key.empty()) item.fail("expected an RGB channel");
            value=(value<<8)|integer(item,0,255);
        }
        return value;
    }
    string_view s=n.value;
    if(s.starts_with('#')) s.remove_prefix(1);
    else if(s.starts_with("0x") || s.starts_with("0X")) s.remove_prefix(2);
    unsigned value=0;
    auto end=s.data()+s.size();
    auto r=std::from_chars(s.data(),end,value,16);
    if(s.size()!=6 || r.ec!=std::errc{} || r.ptr!=end) n.fail("expected RRGGBB");
    return int(value);
}
inline int color(Fields& fields,Names keys,int fallback){
    auto p=fields.take(keys);
    return p?rgb(*p):fallback;
}
inline string hotkey(Fields& f){
    auto p=f.take({"shortcut","hotkey"});
    if(!p) return {};
    auto s=lower(scalar(*p));
    if(s.size()==1 && s.front()>='a' && s.front()<='z') return string(1,char(s.front()-32));
    for(int i=1;i<=12;++i) if(i!=5 && s=="f"+std::to_string(i)) return "F"+std::to_string(i);
    p->fail("expected A-Z or F1..F12 except F5");
}

inline string texture(const Node& n){
    auto path=scalar(n);
    std::replace(path.begin(),path.end(),'\\','/');
    if(path.empty() || path.size()>512 || path.find_first_of(":*?\"<>|\t\r\n")!=path.npos ||
       path.find('\0')!=path.npos) n.fail("invalid texture path");
    for(size_t start=0;;){
        auto slash=path.find('/',start);
        auto part=string_view(path).substr(start,slash-start);
        if(part.empty() || part.back()=='.' || part.back()==' ') n.fail("invalid path component");
        auto stem=lower(part.substr(0,part.find('.')));
        if(stem=="con" || stem=="nul" || stem=="aux" || stem=="prn" ||
           (stem.size()==4 && (stem.starts_with("com") || stem.starts_with("lpt")) &&
            stem[3]>='1' && stem[3]<='9')) n.fail("reserved device name");
        if(slash==path.npos){
            auto dot=part.rfind('.');
            if(dot!=part.npos && dot){
                auto ext=lower(part.substr(dot));
                if(ext==".png" || ext==".dds" || ext==".bmp" || ext==".jpg" ||
                   ext==".jpeg" || ext==".tga") return path;
            }
            n.fail("unsupported texture extension");
        }
        start=slash+1;
    }
}
inline string image(Fields& f,const Sprites& sprites){
    auto p=f.take({"quadtexturesprite","spritetype","sprite","texturefile","image","background_image"});
    if(!p) return {};
    auto& v=scalar(*p);
    if(lower(p->key)!="texturefile" && validKey(v) &&
       (sprites.contains(v) || lower(v).starts_with("gfx_"))) return v;
    return texture(*p);
}
template<class Box>
inline void appearance(Fields& f,Box& w,const Sprites& sprites){
    w.image=image(f,sprites);
    w.color=color(f,{"color","textcolor","text_color"},w.color);
    w.border=color(f,{"border","bordercolor","border_color"},w.border);
    w.background=color(f,{"backgroundcolor","background_color"},w.background);
    if(auto n=f.take({"background"})){
        if(!n->block || (!n->children.empty() && n->children[0].key.empty())) w.background=rgb(*n);
        else{
            Fields bg(*n);
            auto path=image(bg,sprites);
            if(!path.empty()){
                if(!w.image.empty()) n->fail("duplicate background image");
                w.image=std::move(path);
            }
            w.background=color(bg,{"color","backgroundcolor","background_color"},w.background);
            w.border=color(bg,{"border","bordercolor","border_color"},w.border);
            bg.finish({"name","position","size","orientation","alwaystransparent"});
        }
    }
}

// A .gfx definition does not carry pixel dimensions. Honour the familiar
// GFX_button_261x34 convention when the layout omits an explicit size.
inline Pair defaults(const Widget& w,Pair parent){
    if(w.kind==Kind::Panel || w.kind==Kind::Grid) return parent;
    if(w.kind==Kind::Text) return {180,24};
    if(w.kind==Kind::Progress) return {160,16};
    auto s=string_view(w.image);
    for(size_t i=0;i<s.size();++i){
        if(s[i]<'0' || s[i]>'9' || (i && s[i-1]>='0' && s[i-1]<='9')) continue;
        int x=0,y=0;
        auto end=s.data()+s.size();
        auto first=std::from_chars(s.data()+i,end,x);
        if(first.ec!=std::errc{} || first.ptr==end || (*first.ptr!='x' && *first.ptr!='X')) continue;
        auto second=std::from_chars(first.ptr+1,end,y);
        if(second.ec==std::errc{} && x>0 && x<=2048 && y>0 && y<=1536) return {x,y};
    }
    return w.kind==Kind::Button?Pair{120,32}:Pair{32,32};
}
inline void textStyle(Fields& f,Widget& w){
    w.text=f.text({"text","buttontext"});
    w.tooltip=f.text({"tooltip","pdx_tooltip","tooltiptext"});
    auto font=lower(f.text({"font","buttonfont","textfont"},{},128));
    // HOI-style names such as hoi_16mbs convey a size and a bold variant.
    auto digit=font.find_first_of("0123456789");
    if(digit!=font.npos){
        int px=0;
        auto r=std::from_chars(font.data()+digit,font.data()+font.size(),px);
        if(r.ec==std::errc{} && px>=6 && px<=96) w.size=px;
    }
    w.size=number(f,{"fontsize","font_size","textsize"},w.size,6,96);
    w.bold=f.flag({"bold"},font.ends_with("mbs") || font.find("bold")!=font.npos);
    w.wrap=f.flag({"wrap","multiline"},lower(f.node.key)=="textboxtype");
    if(w.kind==Kind::Grid) return;
    w.align=lower(f.text({"format","align","alignment"},w.kind==Kind::Button?"center":"left"));
    if(w.align=="centre") w.align="center";
    if(w.align!="center" && w.align!="left" && w.align!="right") f.node.fail("invalid text alignment");
}
inline void grid(Fields& f,Widget& w,Pair size){
    auto slot=pair(f.take({"slotsize","slot_size"}),{size.x,40},size,{1,1},{2048,1536});
    auto maximum=f.take({"max_slots"});
    auto count=pair(maximum,{std::max(1,size.x/slot.x),0},size,{1,1},{2048,1536});
    w.slotWidth=slot.x;w.slotHeight=slot.y;
    w.columns=number(f,{"max_slots_horizontal","columns"},count.x,1,2048);
    w.rows=number(f,{"max_slots_vertical","rows"},count.y,1,1536);
    auto format=lower(f.text({"format"},"upper_left"));
    if(format!="upper_left" && format!="top_left" && format!="left")
        f.node.fail("only upper-left grid order is supported");
}

struct Builder {
    const Sprites& sprites;
    Window window;
    std::set<string> names;
    explicit Builder(const Sprites& assets):sprites(assets){}

    void children(const Node& node,Pair origin,Pair extent,int parent,int depth){
        for(auto& n:node.children){
            Widget w;
            if(!element(lower(n.key),w.kind)) continue;
            if(depth>24 || window.widgets.size()>=512) n.fail("layout too large or nested too deeply");
            auto index=int(window.widgets.size());
            w.parent=parent;
            bool container=w.kind==Kind::Panel;
            Fields f(n,container);
            auto automatic=w.kind==Kind::Grid?string{}:"__element_"+std::to_string(index);
            w.id=f.id({"name"},automatic);
            if(!names.insert(w.id).second) n.fail("duplicate element "+w.id);
            appearance(f,w,sprites);
            textStyle(f,w);
            w.hover=color(f,{"hover","hovercolor","hover_color"},w.hover);
            w.hotkey=hotkey(f);
            w.frame=number(f,{"frame"},1,1,256);
            w.enabled=f.flag({"enabled"},true);
            w.clickable=f.flag({"clickable"},w.kind==Kind::Button);
            auto size=dimensions(f,defaults(w,extent),extent);
            if(auto scale=f.take({"scale"})){
                auto factor=decimal(*scale,scalar(*scale));
                auto x=std::round(factor*size.x),y=std::round(factor*size.y);
                if(x<1 || y<1 || x>2048 || y>1536) scale->fail("scaled dimensions out of range");
                size={int(x),int(y)};
            }
            auto pos=position(f,size,extent);
            w.width=size.x;w.height=size.y;
            w.x=origin.x+pos.x;w.y=origin.y+pos.y;
            if(w.kind==Kind::Grid) grid(f,w,size);
            if(w.kind==Kind::Progress){
                w.bind=f.text({"bind","variable"},{},96);
                if(!w.bind.empty() && !validKey(w.bind)) n.fail("invalid variable name");
                w.min=number(f,{"min","minvalue"},0,-valueLimit,valueLimit);
                w.max=number(f,{"max","maxvalue"},100,-valueLimit,valueLimit);
                w.value=number(f,{"value"},0,-valueLimit,valueLimit);
                if(w.min>=w.max) n.fail("min must be less than max");
            }
            f.finish({"verticalscrollbar","horizontalscrollbar","scroll_wheel_factor","smooth_scrolling",
                      "clipping","moveable","movable","transparent","alwaystransparent","fixedsize",
                      "bordersize","margin","background_margin","clicksound","oversound",
                      "pdx_tooltip_delayed","tooltiptextcolor","delayedtooltiptext","spriteautoresize"});
            Pair at{w.x,w.y};
            window.widgets.push_back(std::move(w));
            // Store indices, never references into the growing flat vector.
            if(container) children(n,at,size,index,depth+1);
        }
    }
    Window read(const Node& n){
        Fields f(n,true);
        auto& w=window;
        w.id=f.id({"name"});
        w.title=f.text({"title"},{},512);
        w.font=f.text({"font"},w.font,128);
        if(w.font.empty()) n.fail("empty font");
        w.hotkey=hotkey(f);
        w.draggable=f.flag({"moveable","movable","draggable"},w.draggable);
        w.closable=f.flag({"closable"},w.closable);
        w.modal=f.flag({"modal"},w.modal);
        w.transparent=f.flag({"transparent"},w.transparent);
        w.dim=number(f,{"dim"},w.dim,0,255);
        w.accent=color(f,{"accent","accentcolor","accent_color"},w.accent);
        appearance(f,w,sprites);
        constexpr Pair reference{1280,720};
        auto size=dimensions(f,{w.width,w.height},reference);
        auto pos=position(f,size,reference,&w.anchor);
        w.x=pos.x;w.y=pos.y;
        w.width=size.x;w.height=size.y;
        f.finish({"verticalscrollbar","horizontalscrollbar","scroll_wheel_factor","smooth_scrolling",
                  "clipping","background_margin","show_sound","hide_sound","fade_time","fade_type",
                  "alwaysvisible","alwaystransparent"});
        children(n,{0,0},size,-1,1);
        return std::move(w);
    }
};
} // namespace layout

inline void parseSprites(const Node& tree,Sprites& sprites){
    Sprites next;
    for(auto& group:tree.children){
        if(lower(group.key)!="spritetypes") group.fail("expected spriteTypes");
        layout::block(group);
        for(auto& n:group.children){
            if(lower(n.key)!="spritetype") n.fail("expected spriteType");
            layout::Fields f(n);
            auto name=f.id({"name"});
            auto file=f.take({"texturefile"});
            if(!file) n.fail("missing texturefile");
            Sprite sprite;
            sprite.path=layout::texture(*file);
            sprite.frames=layout::number(f,{"noofframes","frames"},1,1,256);
            f.finish({"effectfile","legacy_lazy_load","loadtype","transparencecheck","norefcount",
                      "alphatest","always_transparent","animation","texturefile2"});
            if(!next.emplace(name,std::move(sprite)).second) n.fail("duplicate sprite "+name);
        }
    }
    if(next.empty()) tree.fail("no sprites defined");
    next.merge(sprites);
    sprites.swap(next);
}

inline void parseLayouts(const Node& tree,Windows& windows,const Sprites& sprites){
    Windows next;
    for(auto& group:tree.children){
        if(lower(group.key)!="guitypes") group.fail("expected guiTypes");
        layout::block(group);
        for(auto& n:group.children){
            auto type=lower(n.key);
            if(type!="containerwindowtype" && type!="windowtype") n.fail("expected containerWindowType");
            auto w=layout::Builder(sprites).read(n);
            if(!next.emplace(w.id,std::move(w)).second) n.fail("duplicate window name");
        }
    }
    if(next.empty()) tree.fail("no windows defined");
    next.merge(windows);
    windows.swap(next);
}
} // namespace v2::sg
