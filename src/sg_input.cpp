#include "sg_runtime.h"
#include <windowsx.h>

namespace v2::sg {
Target Runtime::hit(POINT p) const{
    for(auto it=stack.rbegin();it!=stack.rend();++it){
        auto& w=it->view;
        auto& r=it->client;
        if(PtInRect(&r,p)){
            int x=(p.x-r.left)*w.width/(r.right-r.left);
            int y=(p.y-r.top)*w.height/(r.bottom-r.top);
            if(!w.title.empty() && w.closable && x>=w.width-40 && y<40) return {it->id,-2};
            for(int i=int(w.widgets.size())-1;i>=0;--i){
                auto& item=w.widgets[i];
                if(!item.clickable && item.tooltip.empty() && item.kind!=Kind::Grid) continue;
                if(x>=item.x && x<item.x+item.width && y>=item.y && y<item.y+item.height)
                    return {it->id,i};
            }
            if(!w.title.empty() && w.draggable && y<42) return {it->id,-3};
            if(!w.transparent) return {it->id,-1};
        }
        if(w.modal) return {it->id,-1};
    }
    return {};
}
bool Runtime::input(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    if(msg==WM_CANCELMODE || msg==WM_KILLFOCUS || msg==WM_CAPTURECHANGED || msg==WM_NCDESTROY){
        if(msg!=WM_CAPTURECHANGED) held.clear();
        if(mouseHeld || !hover.id.empty()) cancel();
        return false;
    }
    auto enqueue=[&](const Command& cmd){
        if(!cmd.id.empty() && pending.size()<32) pending.push_back(cmd);
    };
    if(msg==WM_KEYUP || msg==WM_SYSKEYUP) return held.erase(UINT(wp))!=0;
    if(msg==WM_KEYDOWN || msg==WM_SYSKEYDOWN){
        if(held.contains(UINT(wp))) return true;
        if((lp&(1L<<30)) || (msg==WM_SYSKEYDOWN && (lp&(1L<<29)))) return false;
        if(wp==VK_F5 && (!stack.empty() || (GetKeyState(VK_CONTROL)&0x8000))) reload=true;
        else if(wp==VK_ESCAPE){
            auto layer=std::find_if(stack.rbegin(),stack.rend(),[](auto& p){return p.view.closable || p.view.modal;});
            if(layer==stack.rend() || !layer->view.closable) return false;
            enqueue({player,layer->id,"","on_close",{}});
        }else if(auto it=shortcuts.find(UINT(wp));it!=shortcuts.end()) enqueue(it->second);
        else return false;
        held.insert(UINT(wp));
        return true;
    }
    if(msg<WM_MOUSEFIRST || msg>WM_MOUSELAST || (!mouseHeld && stack.empty())) return false;
    POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    if(msg==WM_MOUSEWHEEL || msg==WM_MOUSEHWHEEL) ScreenToClient(hwnd,&p);
    cursor=p;
    auto target=hit(p);
    if(target!=hover){hover=target;hoverTime=GetTickCount64();++revision;}
    bool left=msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK;
    bool right=msg==WM_RBUTTONDOWN || msg==WM_RBUTTONDBLCLK;
    if(mouseHeld){
        if(msg==WM_MOUSEMOVE && pressed.index==-3 && button==WM_LBUTTONUP){
            offsets[pressed.id]={origin.x+MulDiv(p.x-start.x,screenW,clientW),
                                 origin.y+MulDiv(p.y-start.y,screenH,clientH)};
        }
        if(msg==button){
            if(pressed==target) enqueue(pressCommand);
            cancel();
        }
        return true;
    }
    if(target.id.empty()) return false;
    auto& layer=*std::find_if(stack.begin(),stack.end(),[&](auto& a){return a.id==target.id;});
    auto* item=target.index>=0?&layer.view.widgets[target.index]:nullptr;
    if(msg==WM_MOUSEWHEEL && item){
        auto grid=item->kind==Kind::Grid?item->id:item->grid;
        if(!grid.empty()) for(auto& g:layer.view.widgets) if(g.kind==Kind::Grid && g.id==grid){
            int delta=GET_WHEEL_DELTA_WPARAM(wp);
            auto& offset=scrolling[target.id+"/"+grid];
            offset=std::clamp(offset-(delta/WHEEL_DELTA?delta/WHEEL_DELTA:(delta>0?1:-1)),0,g.scrollMax);
            dirtyValues.erase(target.id);
            break;
        }
    }
    if(left || right){
        mouseHeld=true;pressed=target;start=p;origin={layer.screen.left,layer.screen.top};
        button=left?WM_LBUTTONUP:WM_RBUTTONUP;
        ++revision;
        if(left && target.index==-2) pressCommand={player,target.id,"","on_close",{}};
        if(item && item->enabled && item->clickable){
            auto action=item->id;
            if(GetKeyState(VK_MENU)&0x8000) action+="_alt";
            if(wp&MK_CONTROL) action+="_ctrl";
            if(wp&MK_SHIFT) action+="_shift";
            if(right) action+="_right";
            action+="_click";
            if(bindings.at(target.id).effects.contains(action))
                pressCommand={player,target.id,item->id,action,item->grid,item->index,item->entry};
        }
    }
    return true;
}
}
