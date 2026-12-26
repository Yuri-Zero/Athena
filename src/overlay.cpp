#include "v2.h"
#include "sg_runtime.h"
#include <cstring>
#include "sg_player.h"
#include "style.h"
#include "markup.h"
#include <commctrl.h>
#include <windowsx.h>
#include <deque>
#include <wrl/client.h>
#include <cmath>
#include <optional>
namespace v2 {
using Microsoft::WRL::ComPtr;
namespace {
HWND window;
IDirect3DDevice9* lastDevice=nullptr;
bool ready=false,drawn=false,hidden=false;
ULONGLONG heartbeat=0;
std::recursive_mutex guard;
std::deque<Dialog> queue;
int choice=-1,pressed=-1,hover=-1,scroll=0,maxScroll=0;
Style style;
Layout ui;
bool reload=false;
struct Panel{
    HDC dc=nullptr;
    HBITMAP dib=nullptr,old=nullptr;
    DWORD* pixels=nullptr;
    int w=0,h=0;
    bool create(int x,int y){
        reset();
        w=x;h=y;
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
        dc=CreateCompatibleDC(nullptr);
        dib=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void**)&pixels,nullptr,0);
        if(!dc||!dib) return false;
        old=(HBITMAP)SelectObject(dc,dib);
        SetBkMode(dc,TRANSPARENT);
        return true;
    }
    void reset(){
        if(dc && old) SelectObject(dc,old);
        if(dib) DeleteObject(dib);
        if(dc) DeleteDC(dc);
        dc=nullptr;dib=old=nullptr;pixels=nullptr;
    }
};
Panel panel;
std::vector<DWORD> background;
RECT box{};
Ptr active=0;
bool dirty=true;
ULONGLONG last=0,opened=0;
COLORREF bgr(DWORD rgb){return RGB(rgb>>16,rgb>>8,rgb);}
void fill(RECT rect,DWORD rgb){
    HBRUSH brush=CreateSolidBrush(bgr(rgb));
    FillRect(panel.dc,&rect,brush);
    DeleteObject(brush);
}
void frame(RECT rect,DWORD rgb){
    HBRUSH brush=CreateSolidBrush(bgr(rgb));
    FrameRect(panel.dc,&rect,brush);
    DeleteObject(brush);
}
struct Font{
    HFONT handle,old;
    Font(int size,int weight,const string& family){
        handle=CreateFontW(-size,0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,wide(family).c_str());
        old=(HFONT)SelectObject(panel.dc,handle);
    }
    ~Font(){SelectObject(panel.dc,old);DeleteObject(handle);}
};
// GDI DrawText has only one foreground color. Measure a marked paragraph with
// the currently selected font and draw its color runs using the same baselines.
struct Paragraph{
    RichText rich;
    struct Row{int start,end,width;};
    std::vector<Row> rows;
    int lineHeight=0;
    int measure(int i,int j) const{
        SIZE extent{};
        GetTextExtentPoint32W(panel.dc,rich.plain.data()+i,j-i,&extent);
        return extent.cx;
    }
    Paragraph(const wstring& text,DWORD color,int width,bool single):rich(text,color){
        TEXTMETRICW tm{};
        GetTextMetricsW(panel.dc,&tm);
        lineHeight=tm.tmHeight;
        auto& str=rich.plain;
        int n=(int)str.size();
        for(int begin=0; begin<n;){
            auto lf=str.find_first_of(L"\r\n",begin);
            int end=lf==wstring::npos?n:(int)lf;
            if(begin==end) rows.push_back({begin,end,0});
            while(begin<end){
                int fit=0;
                SIZE size{};
                GetTextExtentExPointW(panel.dc,str.data()+begin,end-begin,width,&fit,nullptr,&size);
                int next=begin+std::max(1,fit);
                if(single && next<end){
                    str[next-1]=L'…';
                    while(next>begin+1 && measure(begin,next)>width){
                        --next;
                        str[next-1]=L'…';
                    }
                }else if(next<end && str[next]<128 && str[next]!=L' '){
                    int word=next;
                    while(word>begin && str[word-1]<128 && str[word-1]!=L' ') --word;
                    if(word>begin) next=word;
                }
                rows.push_back({begin,next,measure(begin,next)});
                if(single) return;
                begin=next;
                while(begin<end && str[begin]==L' ') ++begin;
            }
            begin=end+1;
            if(begin<n && str[end]==L'\r' && str[begin]==L'\n') ++begin;
        }
    }
    int height() const{return lineHeight*(int)rows.size();}
    void draw(RECT r,UINT align,bool shadow=false) const{
        int y=r.top;
        for(auto row:rows){
            int x=align==DT_CENTER?(r.left+r.right-row.width)/2:align==DT_RIGHT?r.right-row.width:r.left;
            if(y+lineHeight>r.top && y<r.bottom){
                for(int i=row.start;i<row.end;){
                    int j=i+1;
                    while(j<row.end && rich.colors[j]==rich.colors[i]) ++j;
                    SetTextColor(panel.dc,shadow?0:bgr(rich.colors[i]));
                    ExtTextOutW(panel.dc,x,y,ETO_CLIPPED,&r,rich.plain.data()+i,j-i,nullptr);
                    x+=measure(i,j);i=j;
                }
            }
            y+=lineHeight;
        }
    }
};
void line(const wstring& text,RECT r,int font,DWORD rgb,int weight,const string& family,UINT align){
    Font face(font,weight,family);
    SetTextColor(panel.dc,bgr(rgb));
    InflateRect(&r,-8,0);
    if(text.find(L'§')!=text.npos){
        Paragraph p(text,rgb,r.right-r.left,true);
        r.top+=(r.bottom-r.top-p.height())/2;
        p.draw(r,align);
        return;
    }
    DrawTextW(panel.dc,text.c_str(),-1,&r,align|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
}
DWORD blend(DWORD back,DWORD front,unsigned alpha){
    if(alpha==0) return back;
    if(alpha==255) return front;
    unsigned k=256-alpha;
    DWORD rb=(((back&0xff00ff)*k+(front&0xff00ff)*alpha)>>8)&0xff00ff;
    DWORD g=(((back&0x00ff00)*k+(front&0x00ff00)*alpha)>>8)&0x00ff00;
    return rb|g;
}
void tint(RECT r,DWORD color,int alpha){
    if(!alpha) return;
    GdiFlush();
    for(int y=r.top;y<r.bottom;y++) for(int x=r.left;x<r.right;x++){
        DWORD& p=panel.pixels[y*panel.w+x];
        p=blend(p,color,alpha);
    }
}
// Decode only when the theme is loaded. The image cache contains CPU pixels,
// so a D3D device reset does not require retaining any device resources.
struct Skin{
    std::vector<DWORD> pixels;
    int w=0,h=0;
    void load(IDirect3DDevice9* dev,const Config& cfg,const string& name,RECT r){
        pixels.clear();
        if(name.empty()) return;
        auto file=asset(cfg,name);
        if(file.empty()) return;
        using Load=HRESULT(WINAPI*)(IDirect3DSurface9*,const PALETTEENTRY*,const RECT*,LPCWSTR,const RECT*,DWORD,D3DCOLOR,void*);
        auto loadSurface=(Load)GetProcAddress(GetModuleHandleW(L"d3dx9_41.dll"),"D3DXLoadSurfaceFromFileW");
        ComPtr<IDirect3DSurface9> img;
        w=r.right-r.left; h=r.bottom-r.top;
        if(!loadSurface || FAILED(dev->CreateOffscreenPlainSurface(w,h,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&img,nullptr)) ||
           FAILED(loadSurface(img.Get(),nullptr,nullptr,file.c_str(),nullptr,3,0,nullptr))){
            log("picture could not be loaded: %s",name.c_str());return;
        }
        D3DLOCKED_RECT src;
        if(SUCCEEDED(img->LockRect(&src,nullptr,D3DLOCK_READONLY))){
            pixels.resize(w*h);
            for(int i=0;i<h;i++) memcpy(pixels.data()+i*w,(BYTE*)src.pBits+i*src.Pitch,w*4);
            img->UnlockRect();
            log("picture loaded %dx%d %s",w,h,name.c_str());
        }
    }
    bool draw(RECT r,bool alpha=true) const{
        if(pixels.empty() || r.right-r.left!=w || r.bottom-r.top!=h) return false;
        GdiFlush();
        for(int y=0;y<h;++y){
            auto src=pixels.data()+y*w;
            auto dst=panel.pixels+(r.top+y)*panel.w+r.left;
            if(!alpha){memcpy(dst,src,w*4);continue;}
            for(int x=0;x<w;++x) dst[x]=blend(dst[x],src[x],src[x]>>24);
        }
        return true;
    }
};
Skin titleImage,buttonImage,hoverImage,pressedImage;
void reset(){
    if(active){
        active=0;
        videoStop();
        playVoice({});
    }
    panel.reset();
    background.clear();
    ui={};
    hover=pressed=choice=-1;
    scroll=maxScroll=0;
    dirty=true;drawn=hidden=reload=false;
}
bool start(IDirect3DDevice9* dev,const Dialog& dlg){
    style=loadStyle(dlg.cfg);
    ui=layout(style,(int)dlg.options.size());
    if(ui.buttons.empty() || !panel.create(ui.width,ui.height)) return false;
    const int w=ui.width,h=ui.height;
    RECT all{0,0,w,h};
    fill(all,style.panel);
    Skin layer;
    layer.load(dev,dlg.cfg,style.panelImage,all);
    layer.draw(all);
    if(style.frame){
        frame(all,0x050607);
        frame({2,2,w-2,h-2},style.border);
        frame({4,4,w-4,h-4},blend(style.panel,style.border,72));
    }
    fill(ui.media,style.panelImage.empty()?0x25292c:style.panel);
    layer.load(dev,dlg.cfg,dlg.cfg.picture,ui.media);
    layer.draw(ui.media,false);
    titleImage.load(dev,dlg.cfg,style.titleImage,ui.title);
    buttonImage.load(dev,dlg.cfg,style.buttonImage,ui.buttons.front());
    hoverImage.load(dev,dlg.cfg,style.hoverImage,ui.buttons.front());
    pressedImage.load(dev,dlg.cfg,style.pressedImage,ui.buttons.front());
    GdiFlush();
    background.assign(panel.pixels,panel.pixels+w*h);
    dirty=true;reload=false;hover=pressed=-1;
    scroll=maxScroll=0;
    if(active==dlg.owner){
        log("style reloaded id=%d size=%dx%d",dlg.id,w,h);
        return true;
    }
    active=dlg.owner;
    opened=GetTickCount64();
    videoStart(asset(dlg.cfg,dlg.cfg.video));
    if(!dlg.cfg.voice.empty()) playVoice(asset(dlg.cfg,dlg.cfg.voice));
    log("overlay id=%d titleChars=%zu descChars=%zu buttons=%zu size=%dx%d",dlg.id,dlg.title.size(),dlg.desc.size(),ui.buttons.size(),w,h);
    return true;
}
void paint(const Dialog& dlg){
    GdiFlush();
    memcpy(panel.pixels,background.data(),background.size()*4);
    videoFrame(panel.dc,ui.media);
    if(style.frame) frame(ui.media,0x090a0b);
    auto banner=ui.title;
    if(!titleImage.draw(banner)){
        fill(banner,style.titleBg);
        if(style.frame) frame(banner,style.border);
    }
    line(dlg.title,banner,style.head,style.titleColor,FW_BOLD,style.titleFace,style.titleAlign);
    if(style.ornaments && banner.left>=42){
        line(L"◆",{4,banner.top,banner.left,banner.bottom},16,style.accent,FW_NORMAL,style.face,DT_CENTER);
        line(L"◆",{banner.right,banner.top,ui.width-4,banner.bottom},16,style.accent,FW_NORMAL,style.face,DT_CENTER);
    }
    if(!dlg.desc.empty()){
        Font font(style.font,FW_MEDIUM,style.face);
        auto area=ui.caption;
        int pad=ui.pad;
        RECT r={area.left+pad+8,0,area.right-pad-8,0};
        UINT flags=style.captionAlign|DT_WORDBREAK|DT_NOPREFIX|DT_EDITCONTROL;
        std::optional<Paragraph> marked;
        if(dlg.desc.find(L'§')!=wstring::npos)
            marked.emplace(dlg.desc,style.captionColor,r.right-r.left,false);
        int height=marked?marked->height():DrawTextW(panel.dc,dlg.desc.c_str(),-1,&r,flags|DT_CALCRECT);
        int available=std::min(height,int(area.bottom-area.top)-2*pad);
        maxScroll=std::max(height-available,0);
        scroll=std::clamp(scroll,0,maxScroll);
        int top=area.top;
        if(style.position=="center" || style.position=="below") top+=(area.bottom-area.top-available-2*pad)/2;
        else if(style.position!="top") top=area.bottom-available-2*pad;
        if(style.position!="below"){area.top=top;area.bottom=top+available+2*pad;}
        tint(area,style.captionBg,style.shade);
        int y=top+pad;
        int state=SaveDC(panel.dc);
        IntersectClipRect(panel.dc,area.left,y,area.right,y+available+2);
        r={area.left+pad+8,y-scroll,area.right-pad-8,y+height+6-scroll};
        if(style.shadow){
            OffsetRect(&r,1,2);
            SetTextColor(panel.dc,0);
            if(marked) marked->draw(r,style.captionAlign,true);
            else DrawTextW(panel.dc,dlg.desc.c_str(),-1,&r,flags);
            OffsetRect(&r,-1,-2);
        }
        SetTextColor(panel.dc,bgr(style.captionColor));
        if(marked) marked->draw(r,style.captionAlign);
        else DrawTextW(panel.dc,dlg.desc.c_str(),-1,&r,flags);
        RestoreDC(panel.dc,state);
        if(maxScroll){
            int x=area.right-10,len=std::max(8,available*available/height);
            int pos=y+scroll*(available-len)/maxScroll;
            fill({x,y,x+3,y+available},0x464646);
            fill({x,pos,x+3,pos+len},style.accent);
        }
    }
    for(int i=0;i<(int)ui.buttons.size();i++){
        auto r=ui.buttons[i];
        bool focus=i==hover,down=focus&&pressed==i;
        if(!(down&&pressedImage.draw(r)) && !(focus&&hoverImage.draw(r)) && !buttonImage.draw(r)){
            fill(r,down?style.pressedBg:focus?style.hoverBg:style.buttonBg);
            if(style.frame){
                frame(r,focus?style.accent:style.buttonBorder);
                InflateRect(&r,-3,-3);
                frame(r,blend(style.buttonBg,focus?style.accent:style.buttonBorder,focus?100:48));
            }
        }
        line(dlg.options[i],r,style.buttonSize,focus?style.hoverColor:style.buttonColor,FW_MEDIUM,style.buttonFace,style.buttonAlign);
    }
    GdiFlush();
}
int hit(POINT p){
    if(!active || !PtInRect(&box,p)) return -1;
    p.x=(p.x-box.left)*panel.w/(box.right-box.left);
    p.y=(p.y-box.top)*panel.h/(box.bottom-box.top);
    for(int i=0;i<(int)ui.buttons.size();i++) if(PtInRect(&ui.buttons[i],p)) return i;
    return -1;
}
LRESULT CALLBACK input(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR){
    static thread_local HWND captured=nullptr;
    bool consumed=false,holding=false;
    {
        std::lock_guard lock(guard);
        if(queue.empty()){
            auto& uiState=sg::runtime();
            std::lock_guard uiLock(uiState.guard);
            try{consumed=uiState.input(hwnd,msg,wp,lp);}
            catch(...){uiState.cancel();}
            holding=uiState.mouseHeld;
        }else if(drawn){
            if(msg>=WM_MOUSEFIRST && msg<=WM_MOUSELAST){
                auto index=hit({GET_X_LPARAM(lp),GET_Y_LPARAM(lp)});
                if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK) pressed=index;
                if(msg==WM_LBUTTONUP){
                    if(index>=0 && index==pressed && GetTickCount64()-opened>=350) choice=index;
                    pressed=-1;
                }
                if(msg==WM_MOUSEWHEEL)
                    scroll=std::clamp(scroll-GET_WHEEL_DELTA_WPARAM(wp)*style.font/60,0,maxScroll);
                if(msg!=WM_MOUSEMOVE){dirty=true;return 0;}
            }
            if(msg==WM_KEYDOWN && !(lp&(1L<<30))){
                if(wp==VK_F5){reload=true;return 0;}
                if(wp>='1' && wp<='9' && wp-'1'<ui.buttons.size() && GetTickCount64()-opened>=350){
                    choice=wp-'1';return 0;
                }
                if(wp==VK_ESCAPE){choice=-2;return 0;}
            }
        }
    }
    // SetCapture and ReleaseCapture can synchronously re-enter a window procedure.
    if(msg==WM_CAPTURECHANGED) captured=nullptr;
    if(captured==hwnd && !holding){
        captured=nullptr;
        if(GetCapture()==hwnd) ReleaseCapture();
    }
    if(consumed){
        if(holding && !GetCapture() && (msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK ||
                                         msg==WM_RBUTTONDOWN || msg==WM_RBUTTONDBLCLK)){
            SetCapture(hwnd);
            if(GetCapture()==hwnd) captured=hwnd;
        }
        return 0;
    }
    return DefSubclassProc(hwnd,msg,wp,lp);
}
struct Vertex{float x,y,z,rhw;DWORD rgba;float u,v;};
HRESULT quad(IDirect3DDevice9* dev,float x,float y,float w,float h,DWORD color,IDirect3DTexture9* tex){
    x-=.5f;y-=.5f;
    Vertex v[]={{x,y,0,1,color,0,0},{x+w,y,0,1,color,1,0},{x,y+h,0,1,color,0,1},{x+w,y+h,0,1,color,1,1}};
    dev->SetTexture(0,tex);
    dev->SetTextureStageState(0,D3DTSS_COLORARG1,tex?D3DTA_TEXTURE:D3DTA_DIFFUSE);
    return dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP,2,v,sizeof(Vertex));
}
void prepareDraw(IDirect3DDevice9* dev){
    dev->SetVertexShader(nullptr);dev->SetPixelShader(nullptr);
    dev->SetFVF(D3DFVF_XYZRHW|D3DFVF_DIFFUSE|D3DFVF_TEX1);
    dev->SetRenderState(D3DRS_CULLMODE,D3DCULL_NONE);
    dev->SetRenderState(D3DRS_LIGHTING,FALSE);
    dev->SetRenderState(D3DRS_FOGENABLE,FALSE);
    dev->SetRenderState(D3DRS_ZENABLE,FALSE);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE,FALSE);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE,FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE,15);
    dev->SetRenderState(D3DRS_STENCILENABLE,FALSE);
    dev->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE,FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE,TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND,D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_BLENDOP,D3DBLENDOP_ADD);
    dev->SetTextureStageState(0,D3DTSS_COLOROP,D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0,D3DTSS_ALPHAOP,D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE);
    dev->SetTextureStageState(0,D3DTSS_TEXCOORDINDEX,0);
    dev->SetTextureStageState(0,D3DTSS_TEXTURETRANSFORMFLAGS,D3DTTFF_DISABLE);
    dev->SetTextureStageState(1,D3DTSS_COLOROP,D3DTOP_DISABLE);
    dev->SetTextureStageState(1,D3DTSS_ALPHAOP,D3DTOP_DISABLE);
    dev->SetSamplerState(0,D3DSAMP_MINFILTER,D3DTEXF_LINEAR);
    dev->SetSamplerState(0,D3DSAMP_MAGFILTER,D3DTEXF_LINEAR);
}
#include "sg_paint.inl"
bool render(IDirect3DDevice9* dev){
    if(queue.empty()) return true;
    auto& dlg=queue.front();
    if((!active || reload) && !start(dev,dlg)) return false;
    D3DVIEWPORT9 vp{};
    RECT client{};
    if(FAILED(dev->GetViewport(&vp)) || !GetClientRect(window,&client) || !client.right || !client.bottom || !vp.Width || !vp.Height) return false;
    float scale=std::min({1.0f,(float)vp.Width*.96f/panel.w,(float)vp.Height*.94f/panel.h});
    float w=roundf(panel.w*scale),h=roundf(panel.h*scale),x=floorf((vp.Width-w)/2),y=floorf((vp.Height-h)/2);
    x=std::clamp(x+style.offsetX,0.f,vp.Width-w);
    y=std::clamp(y+style.offsetY,0.f,vp.Height-h);
    box={LONG(x*client.right/vp.Width),LONG(y*client.bottom/vp.Height),LONG((x+w)*client.right/vp.Width),LONG((y+h)*client.bottom/vp.Height)};
    POINT p{};
    GetCursorPos(&p);ScreenToClient(window,&p);
    int pos=hit(p);
    if(pos!=hover){hover=pos;dirty=true;}
    if(dirty || (!dlg.cfg.video.empty() && GetTickCount64()-last>=30)){
        paint(dlg);dirty=false;last=GetTickCount64();
    }
    ComPtr<IDirect3DTexture9> tex;
    if(FAILED(dev->CreateTexture(panel.w,panel.h,1,D3DUSAGE_DYNAMIC,D3DFMT_X8R8G8B8,D3DPOOL_DEFAULT,&tex,nullptr))) return false;
    D3DLOCKED_RECT target;
    if(FAILED(tex->LockRect(0,&target,nullptr,D3DLOCK_DISCARD))) return false;
    for(int i=0;i<panel.h;i++) memcpy((BYTE*)target.pBits+i*target.Pitch,panel.pixels+i*panel.w,panel.w*4);
    tex->UnlockRect(0);
    ComPtr<IDirect3DStateBlock9> state;
    if(FAILED(dev->CreateStateBlock(D3DSBT_ALL,&state))) return false;
    prepareDraw(dev);
    if(style.dim) quad(dev,0,0,(float)vp.Width,(float)vp.Height,DWORD(style.dim)<<24,nullptr);
    HRESULT result=quad(dev,x,y,w,h,0xffffffff,tex.Get());
    CURSORINFO cursor{sizeof(CURSORINFO)};
    if(GetCursorInfo(&cursor) && !(cursor.flags&CURSOR_SHOWING) && PtInRect(&box,p)){
        float mx=(float)p.x*vp.Width/client.right,my=(float)p.y*vp.Height/client.bottom;
        for(int i=0;i<16;i++){
            quad(dev,mx,my+i,float(i*2/3+2),1,0xff000000,nullptr);
            if(i>1&&i<15) quad(dev,mx+1,my+i,float(i*2/3),1,0xfff9efda,nullptr);
        }
    }
    state->Apply();
    if(FAILED(result)) log("draw failed 0x%08lX",result);
    return SUCCEEDED(result);
}
}
void finishFrame(IDirect3DDevice9* dev){
    std::lock_guard lock(guard);
    if(dev!=lastDevice){
        lastDevice=dev;
        D3DDEVICE_CREATION_PARAMETERS params{};
        dev->GetCreationParameters(&params);
        window=params.hFocusWindow;
        ComPtr<IDirect3DSwapChain9> chain;
        D3DPRESENT_PARAMETERS pp{};
        if(SUCCEEDED(dev->GetSwapChain(0,&chain)) && SUCCEEDED(chain->GetPresentParameters(&pp)) && pp.hDeviceWindow)
            window=pp.hDeviceWindow;
        ready=window && SetWindowSubclass(window,input,1,0);
        log("final scene ready=%d %ux%u",ready,pp.BackBufferWidth,pp.BackBufferHeight);
    }
    heartbeat=GetTickCount64();
    if(queue.empty()){
        if(!ready) return;
        auto& uiState=sg::runtime();
        std::lock_guard uiLock(uiState.guard);
        if(uiState.bindings.empty() && uiState.loaded && !uiState.reload) return;
        try{
            D3DVIEWPORT9 vp{};
            RECT client{};
            POINT p{};
            if(FAILED(dev->GetViewport(&vp)) || !GetClientRect(window,&client)) return;
            if(GetCursorPos(&p) && ScreenToClient(window,&p)) uiState.cursor=p;
            uiState.update(sg::playerCountry(),vp,client);
            if(queue.empty() && !scripted::render(dev)) uiState.resetView();
        }catch(const std::exception& e){log("scripted_gui: %s",e.what());uiState.resetView();}
        catch(...){log("scripted_gui: render exception");uiState.resetView();}
        return;
    }
    if(choice==-2) return;
    try{
        if(ready && render(dev)){
            if(!drawn) log("first draw id=%d",queue.front().id);
            drawn=true;
            return;
        }
    }catch(const std::exception& e){log("panel: %s",e.what());}
    catch(...){log("panel exception");}
    log("render unavailable, using game UI");
    choice=-2;drawn=false;
}
bool show(Dialog dlg){
    std::lock_guard lock(guard);
    if(!ready || dlg.options.size()>12 || GetTickCount64()-heartbeat>3000){
        log("using game UI id=%d",dlg.id);return false;
    }
    log("queued id=%d",dlg.id);
    if(queue.empty()){
        auto& uiState=sg::runtime();
        std::lock_guard uiLock(uiState.guard);
        uiState.cancel();uiState.held.clear();uiState.pending.clear();
    }
    queue.emplace_back(std::move(dlg));return true;
}
void close(Ptr owner){
    std::lock_guard lock(guard);
    for(auto it=queue.begin();it!=queue.end();++it) if(it->owner==owner){
        if(it==queue.begin()) reset();
        queue.erase(it);return;
    }
}
int takeChoice(Ptr owner){
    std::lock_guard lock(guard);
    if(queue.empty()) return -1;
    // A queued event should not be clickable behind the front card.
    auto it=std::find_if(queue.begin(),queue.end(),[&](auto& d){return d.owner==owner;});
    if(it==queue.end()) return -1;
    Ptr nativeUI=at(owner+4)+0x18;
    auto visible=[&](bool on){
        ((void(__thiscall*)(void*))at(at(nativeUI)+(on?0x34:0x38)))((void*)nativeUI);
    };
    if(it!=queue.begin()){
        if(drawn && at<BYTE>(nativeUI+0x4f)) visible(false);
        return -1;
    }
    int out=GetTickCount64()-heartbeat>3000?-2:choice;
    choice=-1;
    if(out==-2){
        close(owner);
        if(!at<BYTE>(nativeUI+0x4f)) visible(true);
        log("returned to vanilla dialog");
    }else if(drawn && !hidden){
        hidden=true;
        visible(false);
        log("native dialog hidden");
    }
    return out;
}
}
