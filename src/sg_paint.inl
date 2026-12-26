// Included in overlay.cpp after the shared GDI and D3D9 drawing helpers.
// The caller owns the runtime lock and has already laid out each visible view.
namespace scripted {
using sg::Kind;
using sg::Window;
using sg::Widget;
struct Tile {
    ComPtr<IDirect3DTexture9> texture;
    uint64_t revision=0,seen=0;
    int width=0,height=0;
};
struct Image {
    Skin skin;
    uint64_t seen=0;
};
struct Cache {
    IDirect3DDevice9* device=nullptr;
    uint64_t generation=0,frame=0;
    std::map<string,Tile> tiles;
    std::map<string,Image> images;
    size_t imagePixels=0;
    Panel scratch;
    std::vector<DWORD> black;
    ~Cache(){scratch.reset();}
    void clear(){
        tiles.clear();
        images.clear();
        imagePixels=0;
        scratch.reset();
        std::vector<DWORD>().swap(black);
    }
};
Cache cache;
struct WorkingPanel {
    WorkingPanel(){std::swap(panel,cache.scratch);}
    ~WorkingPanel(){std::swap(panel,cache.scratch);}
};
bool canvas(int width,int height){
    return (panel.dc && panel.dib && panel.w==width && panel.h==height) || panel.create(width,height);
}

// Crop the selected horizontal frame before scaling. This avoids allocating
// a full, widget-sized copy of every frame in a potentially long strip.
bool loadFrame(Skin& skin,const fs::path& file,int count,int number,int width,int height){
    struct Info { UINT width,height,depth,levels; D3DFORMAT format; D3DRESOURCETYPE type; int fileFormat; };
    using GetInfo=HRESULT(WINAPI*)(LPCWSTR,Info*);
    using Load=HRESULT(WINAPI*)(IDirect3DSurface9*,const PALETTEENTRY*,const RECT*,LPCWSTR,const RECT*,DWORD,D3DCOLOR,Info*);
    auto dll=GetModuleHandleW(L"d3dx9_41.dll");
    if(!dll) return false;
    auto info=(GetInfo)GetProcAddress(dll,"D3DXGetImageInfoFromFileW");
    auto load=(Load)GetProcAddress(dll,"D3DXLoadSurfaceFromFileW");
    Info image{};
    if(!info || !load || FAILED(info(file.c_str(),&image)) || image.width<UINT(count) || !image.height) return false;
    RECT crop{LONG(uint64_t(image.width)*(number-1)/count),0,LONG(uint64_t(image.width)*number/count),LONG(image.height)};
    ComPtr<IDirect3DSurface9> surface;
    if(FAILED(cache.device->CreateOffscreenPlainSurface(width,height,D3DFMT_A8R8G8B8,D3DPOOL_SYSTEMMEM,&surface,nullptr)) ||
       FAILED(load(surface.Get(),nullptr,nullptr,file.c_str(),&crop,3,0,nullptr))) return false;
    std::vector<DWORD> pixels(size_t(width)*height);
    D3DLOCKED_RECT src{};
    if(FAILED(surface->LockRect(&src,nullptr,D3DLOCK_READONLY))) return false;
    for(int y=0;y<height;++y)
        std::memcpy(pixels.data()+y*width,(BYTE*)src.pBits+y*src.Pitch,width*4);
    if(FAILED(surface->UnlockRect())) return false;
    skin.w=width;skin.h=height;
    skin.pixels.swap(pixels);
    return true;
}
const Skin* picture(const Window& w,const string& name,int number,int width,int height){
    if(name.empty() || width<=0 || height<=0) return nullptr;
    const auto& sprites=sg::runtime().sprites;
    auto it=sprites.find(name);
    auto sprite=it==sprites.end()?nullptr:&it->second;
    int count=sprite?std::max(1,sprite->frames):1;
    number=std::clamp(number,1,count);
    auto key=w.id+"|"+name+"|"+std::to_string(number)+"|"+std::to_string(width)+"x"+std::to_string(height);
    auto found=cache.images.find(key);
    if(found==cache.images.end()){
        auto pixels=size_t(width)*height;
        if(pixels>sg::pixelBudget) return nullptr;
        while(!cache.images.empty() && (cache.imagePixels+pixels>sg::pixelBudget || cache.images.size()>=1024)){
            auto oldest=std::min_element(cache.images.begin(),cache.images.end(),
                [](auto& a,auto& b){return a.second.seen<b.second.seen;});
            cache.imagePixels-=oldest->second.skin.pixels.size();
            cache.images.erase(oldest);
        }
        const auto& path=sprite?sprite->path:name;
        Config cfg;
        cfg.folder=sprite && !sprite->folder.empty()?sprite->folder:w.folder;
        if(cfg.folder!=w.folder){
            // asset() also tries the base game. Give the layout's mod a
            // chance first if the sprite's own mod omits the texture.
            std::error_code ec;
            if(!fs::is_regular_file(cfg.folder/wide(path),ec)) cfg.folder=w.folder;
        }
        auto file=asset(cfg,path);
        Image entry;
        if(!file.empty() && !loadFrame(entry.skin,file,count,number,width,height))
            log("scripted_gui: failed to read frame %d/%d of %s",number,count,path.c_str());
        found=cache.images.emplace(key,std::move(entry)).first;
        cache.imagePixels+=found->second.skin.pixels.size();
    }
    found->second.seen=cache.frame;
    return found->second.skin.pixels.empty()?nullptr:&found->second.skin;
}
void drawImage(const Skin& image,RECT r,int tintColor,int strength){
    if(!strength){image.draw(r);return;}
    // Tint the sprite itself, preserving holes and translucent pixels.
    GdiFlush();
    for(int y=0;y<image.h;++y){
        auto src=image.pixels.data()+y*image.w;
        auto dst=panel.pixels+(r.top+y)*panel.w+r.left;
        for(int x=0;x<image.w;++x) dst[x]=blend(dst[x],blend(src[x],tintColor,strength),src[x]>>24);
    }
}
void label(const wstring& text,RECT r,const string& face,int px,int ink,bool bold,bool wrap,UINT align){
    if(text.empty() || r.right<=r.left || r.bottom<=r.top) return;
    Font font(px,bold?FW_BOLD:FW_NORMAL,face);
    auto saved=SaveDC(panel.dc);
    IntersectClipRect(panel.dc,r.left,r.top,r.right,r.bottom);
    Paragraph lines(text,ink,r.right-r.left,!wrap);
    if(!wrap) r.top+=(r.bottom-r.top-lines.height())/2;
    lines.draw(r,align);
    RestoreDC(panel.dc,saved);
}
void widget(const Window& w,const Widget& item,int index){
    auto& state=sg::runtime();
    bool hot=item.enabled && item.clickable && state.hover.id==w.id && state.hover.index==index;
    bool down=hot && state.pressed.id==w.id && state.pressed.index==index;
    RECT r{item.x,item.y,item.x+item.width,item.y+item.height};
    auto content=r;
    auto accent=item.hover<0?w.accent:item.hover;
    auto ink=item.color<0?w.color:item.color;
    int bg=item.background,stroke=item.border;
    auto image=picture(w,item.image,item.frame,item.width,item.height);
    if(item.kind==Kind::Button){
        if(!image){
            if(bg<0) bg=blend(w.background,w.accent,42);
            if(stroke<0) stroke=w.border;
        }
        if(hot && bg>=0) bg=item.hover<0?blend(bg,w.accent,72):item.hover;
        if(hot && stroke>=0) stroke=w.accent;
        if(down && bg>=0) bg=blend(bg,0,70);
        if(item.width>10) InflateRect(&content,-4,0);
        if(down) OffsetRect(&content,0,1);
    }else if(item.kind==Kind::Progress && bg<0) bg=blend(w.background,0,124);
    else if(hot && !image) ink=accent;
    if(!item.enabled){
        ink=blend(ink,w.background,118);
        if(bg>=0) bg=blend(bg,w.background,100);
        if(stroke>=0) stroke=blend(stroke,w.background,112);
    }
    if(bg>=0) fill(r,bg);
    if(image) drawImage(*image,r,!item.enabled?w.background:down?0:accent,!item.enabled?142:down?72:hot?46:0);
    if(item.kind==Kind::Progress){
        auto range=int64_t(item.max)-item.min;
        if(range>0){
            auto amount=int64_t(std::clamp(item.value,item.min,item.max))-item.min;
            auto length=int(amount*item.width/range);
            if(length>0) fill({r.left,r.top,r.left+length,r.bottom},item.color<0?w.accent:ink);
        }
        ink=w.color;
    }
    if(stroke>=0) frame(r,stroke);
    auto align=item.align=="center"?DT_CENTER:item.align=="right"?DT_RIGHT:DT_LEFT;
    if(!item.text.empty()) label(wide(item.text),content,w.font,item.size,ink,item.bold,item.wrap,align);
}
void scrollbar(const Window& w,const Widget& item){
    if(item.scrollMax<=0) return;
    auto rows=std::max(1,item.height/std::max(1,item.slotHeight));
    if(item.rows>0) rows=std::min(item.rows,rows);
    int height=item.height;
    int length=std::clamp(int(int64_t(height)*rows/(int64_t(rows)+item.scrollMax)),std::min(10,height),height);
    int offset=int(int64_t(std::clamp(item.scroll,0,item.scrollMax))*(height-length)/item.scrollMax);
    int x=item.x+item.width,y=item.y,left=std::max(item.x,x-4);
    fill({left,y,x,y+height},blend(w.background,0,116));
    fill({left,y+offset,x,y+offset+length},w.accent);
}
void drawWindow(const Window& w,int backgroundColor){
    RECT r{0,0,w.width,w.height};
    fill(r,w.transparent?backgroundColor:w.background);
    if(auto image=picture(w,w.image,1,w.width,w.height)) image->draw(r);
    if(!w.title.empty()){
        RECT bar{0,0,w.width,std::min(42,w.height)};
        if(!w.transparent){
            fill(bar,blend(w.background,w.accent,18));
            fill({0,bar.bottom-1,w.width,bar.bottom},w.border);
        }
        label(wide(w.title),{16,0,w.width-(w.closable?44:16),bar.bottom},w.font,19,w.accent,true,false,DT_LEFT);
    }
    for(size_t i=0;i<w.widgets.size();++i){
        const auto& item=w.widgets[i];
        // Skin::draw writes to the DIB directly and bypasses the GDI clip.
        if(item.x<0 || item.y<0 || item.width<=0 || item.height<=0 ||
           item.x>w.width-item.width || item.y>w.height-item.height) continue;
        widget(w,item,int(i));
    }
    for(auto& item:w.widgets) if(item.kind==Kind::Grid) scrollbar(w,item);
    if(w.closable && !w.title.empty()){
        auto& state=sg::runtime();
        bool hot=state.hover.id==w.id && state.hover.index==-2;
        bool down=hot && state.pressed.id==w.id && state.pressed.index==-2;
        RECT closeBox{w.width-36,5,w.width-5,std::min(36,w.height)};
        if(hot) fill(closeBox,blend(w.background,w.accent,down?34:65));
        label(L"×",closeBox,"Segoe UI",24,hot?w.color:w.accent,false,false,DT_CENTER);
    }
    if(!w.transparent) frame(r,w.border);
}

// GDI's 32-bit DIB does not retain alpha. On a transparent window only,
// composite twice. Black gives premultiplied RGB, white minus black gives
// the remaining background coverage, including antialiased glyph edges.
DWORD composite(DWORD black,DWORD white){
    int delta=std::min({int(white&255)-int(black&255),int((white>>8)&255)-int((black>>8)&255),
                        int((white>>16)&255)-int((black>>16)&255)});
    return (black&0xffffff)|(DWORD(255-std::max(0,delta))<<24);
}
bool upload(Tile& tile,bool transparent){
    GdiFlush();
    if(!tile.texture || tile.width!=panel.w || tile.height!=panel.h){
        tile.texture.Reset();
        if(FAILED(cache.device->CreateTexture(panel.w,panel.h,1,0,D3DFMT_A8R8G8B8,D3DPOOL_MANAGED,&tile.texture,nullptr))) return false;
        tile.width=panel.w;tile.height=panel.h;
    }
    D3DLOCKED_RECT dst{};
    if(FAILED(tile.texture->LockRect(0,&dst,nullptr,0))){tile.texture.Reset();return false;}
    for(int y=0;y<panel.h;++y){
        auto pixels=reinterpret_cast<DWORD*>((BYTE*)dst.pBits+y*dst.Pitch);
        auto src=panel.pixels+y*panel.w;
        if(transparent){
            auto black=cache.black.data()+y*panel.w;
            for(int x=0;x<panel.w;++x) pixels[x]=composite(black[x],src[x]);
        }else for(int x=0;x<panel.w;++x) pixels[x]=0xff000000|src[x];
    }
    if(FAILED(tile.texture->UnlockRect(0))){tile.texture.Reset();return false;}
    tile.revision=sg::runtime().revision;
    return true;
}
bool drawTile(const Tile& tile,RECT r){
    auto dev=cache.device;
    dev->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_TEXTURE);
    dev->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_ONE);
    auto hr=quad(dev,float(r.left),float(r.top),float(r.right-r.left),float(r.bottom-r.top),0xffffffff,tile.texture.Get());
    dev->SetRenderState(D3DRS_SRCBLEND,D3DBLEND_SRCALPHA);
    dev->SetTextureStageState(0,D3DTSS_ALPHAARG1,D3DTA_DIFFUSE);
    return SUCCEEDED(hr);
}
bool tooltip(int x,int y){
    auto& state=sg::runtime();
    if(state.hover.index<0 || state.mouseHeld || GetTickCount64()-state.hoverTime<320) return true;
    auto pos=std::find_if(state.stack.begin(),state.stack.end(),[&](auto& p){return p.id==state.hover.id;});
    if(pos==state.stack.end() || size_t(state.hover.index)>=pos->view.widgets.size()) return true;
    const auto& w=pos->view;
    const auto& hint=w.widgets[state.hover.index].tooltip;
    if(hint.empty()) return true;
    auto& tile=cache.tiles["#tooltip"];
    tile.seen=cache.frame;
    if(tile.revision!=state.revision || !tile.texture){
        auto text=wide(hint);
        int width=0,height=0;
        int lineWidth=std::clamp(int(state.screenW)-24,12,330);
        {
            Font font(15,FW_NORMAL,w.font);
            Paragraph lines(text,w.color,lineWidth,false);
            for(auto& row:lines.rows) width=std::max(width,row.width);
            height=lines.height();
        }
        auto maxHeight=std::clamp(int(state.screenH),34,440);
        if(!canvas(std::clamp(width,12,lineWidth)+24,std::clamp(height+20,34,maxHeight))) return false;
        RECT r{0,0,panel.w,panel.h};
        fill(r,0x10171B);frame(r,w.accent);
        InflateRect(&r,-12,-10);
        label(text,r,w.font,15,w.color,false,true,DT_LEFT);
        if(!upload(tile,false)) return false;
    }
    y+=y+24+tile.height>int(state.screenH)?-tile.height-10:24;
    x=std::clamp(x+12,0,std::max(0,int(state.screenW)-tile.width));
    y=std::clamp(y,0,std::max(0,int(state.screenH)-tile.height));
    return drawTile(tile,{x,y,x+tile.width,y+tile.height});
}
bool render(IDirect3DDevice9* dev){
    auto& state=sg::runtime();
    if(cache.device!=dev || cache.generation!=state.generation){
        cache.clear();cache.device=dev;cache.generation=state.generation;
    }
    if(state.stack.empty()){
        if(!cache.tiles.empty() || cache.scratch.dc) cache.clear();
        return true;
    }
    WorkingPanel use;
    ++cache.frame;
    ComPtr<IDirect3DStateBlock9> restore;
    if(FAILED(dev->CreateStateBlock(D3DSBT_ALL,&restore))) return false;
    struct RestoreState {
        IDirect3DStateBlock9* block;
        ~RestoreState(){block->Apply();}
    } restoreOnReturn{restore.Get()};
    prepareDraw(dev);
    dev->SetSamplerState(0,D3DSAMP_ADDRESSU,D3DTADDRESS_CLAMP);
    dev->SetSamplerState(0,D3DSAMP_ADDRESSV,D3DTADDRESS_CLAMP);
    for(auto& pos:state.stack){
        const auto& w=pos.view;
        auto& tile=cache.tiles[pos.id];
        tile.seen=cache.frame;
        if(!tile.texture || tile.revision!=state.revision){
            if(!canvas(w.width,w.height)) return false;
            drawWindow(w,0);
            if(w.transparent){
                GdiFlush();
                cache.black.assign(panel.pixels,panel.pixels+panel.w*panel.h);
                drawWindow(w,0xffffff);
            }
            if(!upload(tile,w.transparent)) return false;
        }
        if(w.dim && w.modal)
            quad(dev,0,0,float(state.screenW),float(state.screenH),DWORD(w.dim)<<24,nullptr);
        if(!drawTile(tile,pos.screen)) return false;
    }
    auto x=MulDiv(state.cursor.x,state.screenW,state.clientW);
    auto y=MulDiv(state.cursor.y,state.screenH,state.clientH);
    if(!tooltip(x,y)) return false;
    std::erase_if(cache.tiles,[](const auto& pair){return pair.second.seen!=cache.frame;});
    CURSORINFO cursor{sizeof(CURSORINFO)};
    if(GetCursorInfo(&cursor) && !(cursor.flags&CURSOR_SHOWING) && (!state.hover.id.empty() || state.mouseHeld)){
        for(int i=0;i<16;++i){
            quad(dev,float(x),float(y+i),float(i*2/3+2),1,0xff000000,nullptr);
            if(i>1 && i<15) quad(dev,float(x+1),float(y+i),float(i*2/3),1,0xfff9efda,nullptr);
        }
    }
    return true;
}
}
