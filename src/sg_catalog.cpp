#include "sg_runtime.h"
#include "sg_ai.h"
#include "sg_layout.h"
#include "sg_native.h"
#include <fstream>

namespace v2::sg {
namespace {
using Files=std::vector<fs::path>;
Files files(const fs::path& dir,string_view ext){
    Files found;
    std::error_code ec;
    for(fs::directory_iterator it(dir,ec),end;!ec && it!=end;it.increment(ec))
        if(it->is_regular_file(ec) && lower(it->path().extension().string())==ext)
            found.push_back(it->path());
    if(ec && ec!=std::errc::no_such_file_or_directory) throw std::runtime_error("cannot enumerate GUI files");
    std::sort(found.begin(),found.end());
    return found;
}
string contents(const fs::path& path){
    auto size=fs::file_size(path);
    if(size>1024*1024) throw std::runtime_error("file exceeds 1 MiB");
    string data(size_t(size),'\0');
    std::ifstream in(path,std::ios::binary);
    if(!in.read(data.data(),std::streamsize(size)) || data.find('\0')!=data.npos ||
        (size && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,data.data(),int(size),nullptr,0)))
        throw std::runtime_error("expected UTF-8");
    return data;
}
void localize(string_view s,Catalog& catalog){
    if(s.starts_with("\xef\xbb\xbf")) s.remove_prefix(3);
    while(!s.empty()){
        auto end=s.find_first_of("\r\n");
        auto line=s.substr(0,end);
        auto split=line.find(';');
        if(split!=line.npos && validKey(line.substr(0,split))){
            auto tail=line.substr(split+1);
            string value(tail.substr(0,tail.find(';')));
            if(value.size()>4096) throw std::runtime_error("translation exceeds 4096 bytes");
            for(size_t i=0;(i=value.find("\\n",i))!=string::npos;++i) value.replace(i,2,"\n");
            catalog.strings[string(line.substr(0,split))]=std::move(value);
        }
        if(end==s.npos) break;
        s.remove_prefix(end+1);
    }
}
void readScript(Node tree,Catalog& catalog){
    for(auto& group:tree.children){
        blockOnly(group);
        auto k=lower(group.key);
        if(k=="scripted_gui"){
            for(auto& a:group.children){
                auto b=parseBinding(std::move(a),registerNative);
                if(!catalog.bindings.emplace(b.id,std::move(b)).second) group.fail("duplicate scripted GUI ID");
            }
        }else if(k=="defined_text"){
            string id=group.get("name");
            if(!validKey(id)) group.fail("invalid defined_text name");
            for(auto& child:group.children){
                if(lower(child.key)=="name") continue;
                if(lower(child.key)!="text" || !child.find("localization_key")) child.fail("expected text with localization_key");
                for(auto& p:child.children) if(lower(p.key)=="trigger") compileBlock(p,false,registerNative);
            }
            catalog.texts[id]=std::move(group);
        }else group.fail("expected scripted_gui or defined_text");
    }
}
void validate(Catalog& c){
    std::map<string,std::vector<string>> references;
    for(auto& [id,b]:c.bindings) references[b.window].push_back(id);
    for(auto& [id,b]:c.bindings){
        auto fail=[&](string message){throw std::runtime_error(id+": "+message);};
        if(!c.windows.contains(b.window)) fail("missing window "+b.window);
        if(!b.parent.empty()){
            auto parents=references.find(b.parent);
            if(parents!=references.end() && parents->second.size()==1) b.parent=parents->second.front();
            if(!c.bindings.contains(b.parent) && b.parent.ends_with("_instance")){
                string anchor=b.parent.substr(0,b.parent.size()-9);
                for(auto& [owner,def]:c.bindings){
                    if(!c.windows.contains(def.window)) continue;
                    for(auto& w:c.windows.at(def.window).widgets){
                        if(w.kind!=Kind::Panel || w.id!=anchor) continue;
                        if(!b.anchorWidget.empty()) fail("ambiguous parent container "+anchor);
                        b.parent=owner;b.anchorWidget=anchor;
                    }
                }
            }
            if(!c.bindings.contains(b.parent)) fail("unknown or ambiguous parent "+b.parent);
        }
        std::set<string> ids;
        auto& widgets=c.windows.at(b.window).widgets;
        for(auto& w:widgets) ids.insert(w.id);
        for(auto& [grid,list]:b.lists){
            auto it=std::find_if(widgets.begin(),widgets.end(),[&](auto& w){return w.id==grid && w.kind==Kind::Grid;});
            if(it==widgets.end()) fail("unknown grid "+grid);
            if(!c.windows.contains(list.container)) fail("missing entry_container "+list.container);
            for(auto& w:c.windows.at(list.container).widgets){
                if(w.kind==Kind::Grid) fail("nested dynamic grids are unsupported");
                ids.insert(w.id);
            }
        }
        for(auto& [name,unused]:b.properties) if(!ids.contains(name)) fail("unbound property "+name);
        ai::bind(b,c.windows);
        for(auto* actions:{&b.triggers,&b.effects}) for(auto& [name,node]:*actions){
            if(name=="on_close") continue;
            auto target=name;
            if(target.ends_with("_visible")) target.resize(target.size()-8);
            else{
                if(target.ends_with("_enabled")) target.resize(target.size()-8);
                target.resize(target.size()-6);
                while(!ids.contains(target)){
                    auto i=target.rfind('_');
                    if(i==string::npos || !among(target.substr(i+1),{"ctrl","shift","alt","right"})) break;
                    target.resize(i);
                }
            }
            if(!ids.contains(target)) fail("unknown element in "+name);
        }
    }
    std::set<string> visiting,done;
    std::function<void(const string&)> visit=[&](const string& id){
        if(done.contains(id)) return;
        if(visiting.size()>=32 || !visiting.insert(id).second) throw std::runtime_error("parent cycle or too deep: "+id);
        auto& parent=c.bindings.at(id).parent;
        if(!parent.empty()) visit(parent);
        visiting.erase(id);done.insert(id);c.order.push_back(id);
    };
    for(auto& [id,b]:c.bindings) visit(id);
}
}
Runtime& runtime(){static Runtime instance;return instance;}
bool Runtime::load(){
    reload=false;
    fs::path currentPath;
    try{
        Catalog next;
        auto roots=scriptAssetRoots();
        std::reverse(roots.begin(),roots.end());
        std::set<string> names;
        for(auto& folder:roots){
            for(auto& file:files(folder/L"common/scripted_guis",".txt")){
                currentPath=file;
                reservedFiles=true;
                readScript(parseTree(contents(file)),next);
            }
        }
        for(auto& [id,b]:next.bindings){
            names.insert(b.window);
            for(auto& [key,list]:b.lists) names.insert(list.container);
        }
        if(!next.bindings.empty()){
            for(auto& folder:roots){
                auto dir=folder/L"interface";
                for(auto file:files(dir/L"scripted_guis",".csv")){
                    currentPath=file;
                    localize(contents(file),next);
                }
                for(auto ext:{".gfx",".gui"}){
                    auto inputs=files(dir/L"scripted_guis",ext);
                    for(auto& file:files(dir,ext)){
                        bool reserved=lower(file.filename().string()).starts_with("sg_");
                        if(!reserved && folder!=v2::root && string_view(ext)==".gui"){
                            // Unprefixed mod layouts are eligible only if they contain
                            // the actual independent root of a requested window.
                            try{
                                auto text=contents(file);
                                if(text.find("containerWindowType")==text.npos && text.find("containerwindowtype")==text.npos) continue;
                                for(auto& g:parseTree(text).children) for(auto& w:g.children)
                                    if(names.contains(w.get("name"))) reserved=true;
                            }catch(const std::exception&){continue;}
                        }
                        if(reserved) inputs.push_back(file);
                    }
                    for(auto& file:inputs){
                        currentPath=file;
                        auto tree=parseTree(contents(file));
                        if(string_view(ext)==".gfx"){
                            Sprites batch;
                            parseSprites(tree,batch);
                            for(auto& [id,s]:batch){s.folder=folder;next.sprites[id]=std::move(s);}
                        }else{
                            Windows batch;
                            parseLayouts(tree,batch,next.sprites);
                            for(auto& [id,w]:batch){w.folder=folder;next.windows[id]=std::move(w);}
                        }
                        next.privateFiles.insert(file.lexically_normal());
                    }
                }
            }
            currentPath.clear();
            validate(next);
            for(auto& id:next.order)
                if(!next.bindings.at(id).ai.actions.empty()) next.aiBindings.push_back(id);
            if(!next.aiBindings.empty()){
                next.aiGate=registerNative(false,"ai = yes");
                if(next.aiGate<0) throw std::runtime_error("AI gate unavailable; restart the game");
            }
        }
        static_cast<Catalog&>(*this)=std::move(next);
        ++generation;
        loaded=true;
        auto old=std::move(opened);
        resetView();
        for(auto& [id,value]:old) if(bindings.contains(id)) opened[id]=value;
        if(!bindings.empty()) log("scripted_gui: loaded %zu bindings, %zu windows, %zu sprites",bindings.size(),windows.size(),sprites.size());
        if(!aiBindings.empty()) log("scripted_gui: AI enabled on %zu bindings",aiBindings.size());
        return true;
    }catch(const std::exception& e){
        log("scripted_gui: %ls %s; %s",currentPath.c_str(),e.what(),loaded?"keeping previous layout":"disabled");
        loaded=true;
        return false;
    }
}
void startup(){
    auto& r=runtime();
    std::lock_guard lock(r.guard);
    if(!installNative()) log("scripted_gui: native decision bridge unavailable");
    r.load();
}
bool privateFile(const fs::path& file){
    auto& r=runtime();
    std::lock_guard lock(r.guard);
    if(!r.reservedFiles) return false;
    if(r.privateFiles.contains(file)) return true;
    // A mistyped file in the reserved namespace must not reach the
    // game's unrelated interface reader, even if our first load fails.
    auto dir=file.parent_path();
    return (! _wcsicmp(dir.filename().c_str(),L"interface") && lower(file.filename().string()).starts_with("sg_")) ||
           (! _wcsicmp(dir.filename().c_str(),L"scripted_guis") && ! _wcsicmp(dir.parent_path().filename().c_str(),L"interface"));
}
}
