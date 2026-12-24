#include "v2.h"
#include <bcrypt.h>
#include <fstream>
#include <set>

namespace v2 {
namespace {
// Only extend the known 3.04 CN atlas/metrics pairs. A different font or a
// mod-supplied texture must keep its own glyph layout and pixel format.
struct Layout {
    int size,x,y,stride,columns;
    const char *missing,*textureHash,*metricsHash;
};
constexpr Layout fonts[]={
    {56,104,1748,60,15," x=196 y=1684 ",
     "9651a0bd32cee8f50ef2d3db8e1a20adb2a25059e9d3051dbeddd47397a9b983",
     "be921403e6db46ef3e8f4bd138f7bdddb167b6f455b9a9d51af7b7bb97d465ab"},
    {22,1024,276,28,35," x=1859 y=244 ",
     "969f16188d6004046f7c2522b88d01ffa1806cbc49d3265247ead1419a44a510",
     "5616178f786ed2bd0b00adbd14edfd342f72ca3fba26f501f4d32a8fe7f014b9"}
};
bool matches(string_view data,const char* known){
    BCRYPT_ALG_HANDLE alg{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
    unsigned char hash[32]{};
    auto status=BCryptHash(alg,nullptr,0,(PUCHAR)data.data(),(ULONG)data.size(),hash,sizeof(hash));
    BCryptCloseAlgorithmProvider(alg,0);
    if(status<0) return false;
    constexpr char hex[]="0123456789abcdef";
    for(auto b:hash) if(*known++!=hex[b>>4] || *known++!=hex[b&15]) return false;
    return true;
}
std::set<unsigned> neededIds(){
    std::set<unsigned> ids;
    auto text=cosmeticMapText();
    for(size_t i=0;i+1<text.size();++i){
        auto lead=static_cast<unsigned char>(text[i]);
        if(IsDBCSLeadByteEx(936,lead))
            ids.insert(lead|(static_cast<unsigned char>(text[++i])<<8));
    }
    return ids;
}
struct GlyphFont {
    HDC dc=CreateCompatibleDC(nullptr);
    HFONT font;
    HGDIOBJ old;
    explicit GlyphFont(int size):font(CreateFontW(-size,0,0,0,FW_NORMAL,0,0,0,GB2312_CHARSET,
            OUT_TT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"楷体")),
            old(dc && font?SelectObject(dc,font):nullptr){}
    ~GlyphFont(){
        if(old) SelectObject(dc,old);
        if(font) DeleteObject(font);
        if(dc) DeleteDC(dc);
    }
    bool draw(unsigned id,int size,int x,int y,string& pixels){
        wchar_t ch;
        if(!old || MultiByteToWideChar(936,MB_ERR_INVALID_CHARS,(const char*)&id,2,&ch,1)!=1 ||
           ch<0x4E00 || ch>0x9FFF) return false;
        WORD glyph;
        if(GetGlyphIndicesW(dc,&ch,1,&glyph,GGI_MARK_NONEXISTING_GLYPHS)!=1 || glyph==0xffff) return false;
        MAT2 unit{};
        unit.eM11.value=unit.eM22.value=1;
        GLYPHMETRICS m{};
        BYTE mask[56*56]{};
        auto bytes=GetGlyphOutlineW(dc,ch,GGO_GRAY8_BITMAP,&m,sizeof(mask),mask,&unit);
        int w=(int)m.gmBlackBoxX,h=(int)m.gmBlackBoxY;
        if(!bytes || bytes==GDI_ERROR || w<=0 || h<=0 || w>size || h>size) return false;
        // DXT3. Each 4x4 block stores 16 four-bit alphas followed by two
        // RGB565 colours and their indices. Match the map's dark grey ink.
        for(int r=0;r<h;r++) for(int c=0;c<w;c++){
            int a=(mask[r*((w+3)&~3)+c]*15+32)/64;
            if(!a) continue;
            int px=x+(size-w)/2+c,py=y+(size-h)/2+r;
            auto block=(BYTE*)pixels.data()+16*((py/4)*512+px/4);
            block[(py%4)*2+px%4/2]|=BYTE(a<<(4*(px%2)));
            block[8]=0x04;
            block[9]=0x21;
        }
        return true;
    }
};
} // namespace

void inspectMapFont(const fs::path& file,string_view data,Source& filtered){
    static const auto ids=neededIds();
    if(ids.empty()) return;
    static std::mutex lock;
    static Source remaps[2];
    std::lock_guard guard(lock);
    unsigned index=_wcsicmp(file.stem().c_str(),L"Arial56chi")==0?0:1;
    auto& f=fonts[index];
    auto& remap=remaps[index];
    // The game reads the DDS first, then reads the descriptor once or twice.
    // Redirect only entries for glyphs that were actually drawn.
    if(!_wcsicmp(file.extension().c_str(),L".fnt")){
        if(!remap.edits.empty() && matches(data,f.metricsHash)) filtered=remap;
        return;
    }
    remap.edits.clear();
    if(data.size()!=128+2048*2048 || !matches(data,f.textureHash)) return;
    auto path=file;
    path.replace_extension(L".fnt");
    std::error_code ec;
    if(fs::file_size(path,ec)>3*1024*1024 || ec) return;
    std::ifstream in(path,std::ios::binary);
    string metrics((std::istreambuf_iterator<char>(in)),{});
    if(!matches(metrics,f.metricsHash)) return;

    GlyphFont font(f.size);
    Source positions;
    string pixels;
    int n=0;
    for(size_t p=0;(p=metrics.find("char id=",p))!=string::npos;){
        p+=8;
        unsigned id=0;
        auto end=std::from_chars(metrics.data()+p,metrics.data()+metrics.size(),id).ptr;
        if(!ids.contains(id)) continue;
        size_t at=end-metrics.data();
        if(metrics.compare(at,strlen(f.missing),f.missing)) continue;
        int x=f.x+n%f.columns*f.stride,y=f.y+n/f.columns*f.stride;
        if(y+f.size>2048) break;
        string pos=" x="+std::to_string(x)+" y="+std::to_string(y)+" ";
        if(pos.size()!=strlen(f.missing)) break;
        // Blank, block-aligned rows below the last stock glyph.
        pixels.resize((y-f.y+((f.size+3)&~3))*2048);
        if(!font.draw(id,f.size,x,y-f.y,pixels)) continue;
        positions.edits.push_back({at,pos.size(),std::move(pos)});
        ++n;
    }
    if(!n) return;
    filtered.edits.push_back({128u+2048u*f.y,pixels.size(),std::move(pixels)});
    remap=std::move(positions);
    log("cosmetic_tag: supplemented %d missing map glyph(s) at %d px",n,f.size);
}
} // namespace v2
