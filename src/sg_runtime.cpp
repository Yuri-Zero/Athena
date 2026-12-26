#include "sg_runtime.h"
#include "sg_ai.h"
#include "sg_native.h"
#include "sg_player.h"
#include "sg_store.h"
#include "historical_leaders.h"

namespace v2::sg {
namespace {
struct Staged {
    string_view tag;
    Data* data;
};
thread_local Staged current{};
struct Stage {
    Staged saved=current;
    Stage(string_view tag,Data& data){current={tag,&data};}
    ~Stage(){current=saved;}
};
}
Data* stagedData(string_view tag){return tag==current.tag?current.data:nullptr;}
void Runtime::cancel(){
    mouseHeld=false;button=0;hover={};pressed={};pressCommand={};++revision;
}
void Runtime::resetView(){
    cancel();live=false;
    stack.clear();pending.clear();held.clear();offsets.clear();scrolling.clear();
    dirtyValues.clear();shortcuts.clear();opened.clear();
}
void restore(Records records){
    auto& r=runtime();
    std::lock_guard lock(r.guard);
    r.resetView();r.player.clear();
    r.records=std::move(records);
}
string save(){
    auto& r=runtime();
    std::lock_guard lock(r.guard);
    return serialize(r.records);
}

namespace {
const Native game=[](bool effect,int id,uintptr_t scope){
    return effect?nativeExecute(id,scope):nativeCheck(id,scope);
};
bool readyBlock(const Node& block){
    if(block.native>=0) return nativeReady(block.native);
    for(auto& child:block.children) if(child.block || child.native>=0)
        if(!readyBlock(child)) return false;
    return true;
}
bool test(Context& ctx,const Node& node){
    return readyBlock(node) && ctx.run(node);
}
void refreshBuiltins(Context& ctx){
    auto c=ctx.country;
    ctx.temp.vars["money"]=bounded(at<int64_t>(c+0xE78)/32768);
    ctx.temp.vars["leaders"]=at<int>(c+0xBDC);
    ctx.temp.vars["country_index"]=int(at(c+0x20));
}
void seed(Context& ctx,int year){
    ctx.indexOf=countryIndex;
    ctx.refreshScope=refreshBuiltins;
    refreshBuiltins(ctx);
    ctx.temp.vars["year"]=year;
}
string explain(const Node& group){
    string out;
    for(auto& statement:group.children){
        if(!out.empty()) out+="\n";
        auto k=lower(statement.key);
        if(k=="native") out+=explain(statement);
        else if(k=="prestige") out+="威望 "+statement.value;
        else if(k=="money" || k=="treasury") out+="国库 £"+statement.value;
        else if(k=="set_country_flag") out+="设置国家标志 "+statement.value;
        else if(k=="has_country_flag") out+="拥有国家标志 "+statement.value;
        else out+=toScript(statement);
        if(out.size()>2048) break;
    }
    return out;
}
UINT keyCode(const string& s){
    return s.size()==1?UINT(s.front()):UINT(VK_F1+std::atoi(s.c_str()+1)-1);
}
RECT place(const Window& w,RECT area,Runtime& r){
    int width=area.right-area.left,height=area.bottom-area.top;
    double scale=std::min({1.,double(r.screenW)/w.width,double(r.screenH)/w.height});
    int sw=std::clamp(int(w.width*scale+0.5),1,r.screenW),sh=std::clamp(int(w.height*scale+0.5),1,r.screenH);
    int x=(width-sw)/2,y=(height-sh)/2;
    if(w.anchor.ends_with("left")) x=0;
    if(w.anchor.ends_with("right")) x=width-sw;
    if(w.anchor.starts_with("top")) y=0;
    if(w.anchor.starts_with("bottom")) y=height-sh;
    x+=area.left+int(w.x*scale);y+=area.top+int(w.y*scale);
    if(auto pos=r.offsets.find(w.id);pos!=r.offsets.end()){x=pos->second.x;y=pos->second.y;}
    x=std::clamp(x,0,r.screenW-sw);y=std::clamp(y,0,r.screenH-sh);
    return {x,y,x+sw,y+sh};
}
bool canDisplay(Context& ctx,const Binding& b){
    return (b.token!="decision_tab" || decisionTab()) && test(ctx,b.potential) && test(ctx,b.visible);
}
}

string Runtime::format(string_view source,Context& ctx,const Binding& b,int depth) const{
    if(depth>6) return {};
    if(source.starts_with('@')) source.remove_prefix(1);
    auto loc=strings.find(string(source));
    if(loc!=strings.end()) source=loc->second;
    string out;
    while(!source.empty() && out.size()<8192){
        auto pos=source.find('[');
        auto end=pos==source.npos?source.npos:source.find(']',pos);
        if(end==source.npos){out+=source;break;}
        out+=source.substr(0,pos);
        auto field=source.substr(pos+1,end-pos-1);
        if(field.starts_with('?')) out+=std::to_string(ctx.number(field.substr(1)));
        else if(field=="ROOT.GetTag") out+=ctx.rootTag;
        else if(field=="GetTag" || field=="This.GetTag") out+=ctx.tag;
        else if(field=="GetDate") out+=date;
        else if(field.starts_with('!')){
            auto key=canonicalAction(string(field.substr(1)));
            auto& blocks=key.ends_with("_enabled")?b.triggers:b.effects;
            if(auto it=blocks.find(key);it!=blocks.end()) out+=explain(it->second);
        }else if(auto it=texts.find(field);it!=texts.end()){
            for(auto& choice:it->second.children){
                if(lower(choice.key)!="text") continue;
                auto condition=choice.find("trigger");
                if(!condition || test(ctx,*condition)){
                    out+=format(choice.get("localization_key"),ctx,b,depth+1);break;
                }
            }
        }else out+=source.substr(pos,end-pos+1);
        source.remove_prefix(end+1);
    }
    return out;
}
bool Runtime::row(Context& ctx,const Binding& b,const string& grid,int index,int entry) const{
    auto it=b.lists.find(grid);
    if(it==b.lists.end() || index<0) return false;
    auto& list=it->second;
    auto& arr=ctx.array(list.array);
    if(size_t(index)>=arr.size() || arr[index]!=entry) return false;
    if(list.changeScope){
        auto c=countryByIndex(entry);
        if(!c) return false;
        ctx.country=c;
        ctx.tag=string(reinterpret_cast<char*>(c+0x1c),3);
        seed(ctx,year);
    }
    ctx.temp.vars[list.value]=entry;
    ctx.temp.vars[list.index]=index;
    return true;
}

Window Runtime::compose(const Binding& b,Context& ctx,const Command* click){
    auto result=windows.at(b.window);
    auto items=std::move(result.widgets);
    result.widgets.clear();
    result.id=b.id;
    std::optional<Context> clickedScope;
    auto append=[&](const std::vector<Widget>& widgets,Context& scope,int dx,int dy,
                    string grid,int index,int value,auto&& self)->void{
        Checks checks(scope,b,widgets,test);
        if(grid.empty()) result.title=format(result.title,scope,b);
        struct Offset {int x=0,y=0;bool hidden=false;};
        std::vector<Offset> parents(widgets.size());
        for(size_t i=0;i<widgets.size();++i){
            if(result.widgets.size()>=2048) break;
            auto item=widgets[i];
            auto delta=item.parent<0?Offset{}:parents.at(item.parent);
            parents[i].hidden=true;
            if(delta.hidden || !checks.check(item.id+"_visible")) continue;
            auto property=b.properties.find(item.id);
            if(property!=b.properties.end()){
                for(auto& p:property->second.children){
                    auto key=lower(p.key);
                    if(key=="text") item.text=p.value;
                    else if(key=="tooltip") item.tooltip=p.value;
                    else if(key=="image") item.image=format(p.value,scope,b);
                    else if(key=="frame") item.frame=scope.number(p.value);
                    else if(key=="value"){item.value=scope.number(p.value);item.bind.clear();}
                    else if(key=="x") item.x=std::clamp(scope.number(p.value),-8192,8192);
                    else if(key=="y") item.y=std::clamp(scope.number(p.value),-8192,8192);
                }
            }
            parents[i]={item.x-widgets[i].x+delta.x,item.y-widgets[i].y+delta.y,false};
            item.x+=dx+delta.x;item.y+=dy+delta.y;
            item.grid=grid;item.index=index;item.entry=value;
            if(item.x<0 || item.y<0 || item.x>=result.width || item.y>=result.height) continue;
            item.width=std::min(item.width,result.width-item.x);
            item.height=std::min(item.height,result.height-item.y);
            if(item.kind==Kind::Grid){
                auto list=b.lists.find(item.id);
                if(list==b.lists.end()) continue;
                auto& definition=list->second;
                auto& entries=scope.array(definition.array);
                int cols=std::max(1,std::min(item.columns,item.width/item.slotWidth));
                int rows=item.height/item.slotHeight;
                if(item.rows) rows=std::min(rows,item.rows);
                if(!rows) continue;
                item.scrollMax=std::max(0,(int(entries.size())+cols-1)/cols-rows);
                auto& firstRow=scrolling[b.id+"/"+item.id];
                item.scroll=firstRow=std::clamp(firstRow,0,item.scrollMax);
                result.widgets.push_back(item);
                auto& layer=windows.at(definition.container);
                int limit=std::min(int(entries.size()),(firstRow+rows)*cols);
                for(int j=firstRow*cols;j<limit && result.widgets.size()<2048;++j){
                    Context entry=scope;
                    if(!row(entry,b,item.id,j,entries[j])) continue;
                    self(layer.widgets,entry,item.x+(j%cols)*item.slotWidth,item.y+(j/cols-firstRow)*item.slotHeight,
                         item.id,j,entries[j],self);
                }
                continue;
            }
            if(!item.bind.empty()) item.value=scope.number(item.bind);
            item.text=format(item.text,scope,b);
            item.tooltip=format(item.tooltip,scope,b);
            auto prefix=item.id+"_";
            bool any=false,usable=false;
            for(auto it=b.effects.lower_bound(prefix);it!=b.effects.end() && it->first.starts_with(prefix);++it){
                if(it->first=="on_close") continue;
                auto suffix=string_view(it->first).substr(prefix.size());
                while(suffix.starts_with("alt_") || suffix.starts_with("right_") || suffix.starts_with("ctrl_") || suffix.starts_with("shift_"))
                    suffix.remove_prefix(suffix.find('_')+1);
                if(suffix!="click") continue;
                any=true;
                if(click && (it->first!=click->action || item.id!=click->widget || grid!=click->grid ||
                             index!=click->index || value!=click->entry)) continue;
                if(checks.enabled(item.id,it->first) && readyBlock(it->second)){
                    usable=true;
                    if(click) clickedScope.emplace(scope);
                    break;
                }
            }
            item.enabled=item.enabled && (!any || usable);
            item.clickable=any;
            result.widgets.push_back(std::move(item));
        }
    };
    append(items,ctx,0,0,{},-1,0,append);
    if(clickedScope){
        ctx.temp=std::move(clickedScope->temp);
        ctx.country=clickedScope->country;
        ctx.tag=std::move(clickedScope->tag);
    }
    return result;
}

bool aiEnabled(){
    auto& r=runtime();
    std::lock_guard lock(r.guard);
    return !r.aiBindings.empty() && r.aiGate>=0;
}
bool aiDecision(Ptr country,bool execute){
    static thread_local bool busy=false;
    if(!country || busy) return false;
    struct Reset {bool& flag;~Reset(){flag=false;}} reset{busy};
    busy=true;
    auto& r=runtime();
    std::lock_guard lock(r.guard);
    auto player=playerCountry();
    if(!player || country==player || r.aiBindings.empty() || !nativeCheck(r.aiGate,country)) return false;
    auto state=at(addr(0x12588E8));
    if(!state) return false;
    int day=(at<int>(state+0xB0C)-history::epoch)/24;
    string tag(reinterpret_cast<const char*>(country+0x1C),3);
    if(!validTag(tag) || tag=="REB" || day<365 || day>history::lastDay) return false;
    bool acted=false;
    for(auto& id:r.aiBindings){
        auto& b=r.bindings.at(id);
        auto found=r.records.find(tag);
        Data scratch;
        auto& data=found==r.records.end()?scratch:found->second;
        if(!ai::due(b,data,day)) continue;
        if(execute && found!=r.records.end()) scratch=data;
        // Evaluating an allow trigger must not create records for every AI.
        auto& scope=execute?scratch:data;
        Stage stage(tag,scope);
        Context ctx(scope,tag,country,game);
        seed(ctx,day/365);
        auto selected=ai::select(b,r.bindings,r.windows,ctx,day,!execute,test,readyBlock);
        if(selected.action.empty()) continue;
        if(!execute) return true;
        if(playerCountry()!=player || !nativeCheck(r.aiGate,country)) break;
        ctx.temp=std::move(selected.temp);
        if(ctx.failed || !ctx.run(b.effects.at(selected.action),true)){
            log("scripted_gui: AI action %s %s.%s failed",tag.c_str(),id.c_str(),selected.action.c_str());
            continue;
        }
        scope.aiDays[id]=day;
        r.records[tag]=std::move(scratch);
        acted=true;
        log("scripted_gui: AI %s %s.%s day=%d row=%d",tag.c_str(),id.c_str(),selected.action.c_str(),day,selected.row);
    }
    return acted;
}

void Runtime::execute(Ptr country,const Command& cmd){
    if(player!=cmd.owner || !bindings.contains(cmd.id)) return;
    auto& b=bindings.at(cmd.id);
    auto& data=records[player];
    // Work on a private copy. A rejected action cannot spend a local resource.
    Data next=data;
    Stage stage(player,next);
    Context ctx(next,player,country,game);
    seed(ctx,year);
    if(!canDisplay(ctx,b)) return;
    for(auto child=&b;!child->parent.empty();){
        auto& parent=bindings.at(child->parent);
        Context ancestor(next,player,country,game);
        seed(ancestor,year);
        if(!opened[parent.id] || !canDisplay(ancestor,parent)) return;
        if(!child->anchorWidget.empty()){
            auto view=compose(parent,ancestor);
            if(std::none_of(view.widgets.begin(),view.widgets.end(),[&](auto& w){
                return w.grid.empty() && w.id==child->anchorWidget;
            })) return;
        }
        child=&parent;
    }
    if(cmd.action=="toggle" && !opened[cmd.id]){opened[cmd.id]=true;return;}
    if(!opened[cmd.id]) return;
    auto action=cmd.action=="toggle"?string("on_close"):cmd.action;
    auto it=b.effects.find(action);
    if(action=="on_close" && it==b.effects.end()){opened[cmd.id]=false;return;}
    if(it==b.effects.end() || !readyBlock(it->second)) return;
    if(action!="on_close"){
        // Recompute the visible entries; never redirect a stale click to the
        // row that happens to occupy its slot after a list mutation.
        auto view=compose(b,ctx,&cmd);
        auto match=std::find_if(view.widgets.begin(),view.widgets.end(),[&](auto& w){
            return w.enabled && w.clickable && w.id==cmd.widget && w.grid==cmd.grid &&
                   w.index==cmd.index && w.entry==cmd.entry;
        });
        if(match==view.widgets.end() || ctx.failed) return;
    }
    if(!ctx.run(it->second,true)){
        log("scripted_gui: action %s.%s failed",b.id.c_str(),action.c_str());return;
    }
    data=std::move(next);
    // A script may handle closing by resetting a visibility variable.
    // Leave such a window eligible for its next scripted open.
    if(action=="on_close" && playerCountry()==country){
        Context after(data,player,country,game);
        seed(after,year);
        if(canDisplay(after,b)) opened[cmd.id]=false;
    }
    log("scripted_gui: %s %s.%s",player.c_str(),b.id.c_str(),action.c_str());
}

void Runtime::update(Ptr country,const D3DVIEWPORT9& vp,RECT client){
    if(!loaded || reload) load();
    if(!country || bindings.empty() || !vp.Width || !vp.Height || client.right<=0 || client.bottom<=0){
        if(live) resetView();
        return;
    }
    string owner(reinterpret_cast<char*>(country+0x1c),3);
    if(!validTag(owner)){resetView();return;}
    if(owner!=player){resetView();player=owner;}
    live=true;
    screenW=int(vp.Width);screenH=int(vp.Height);clientW=client.right;clientH=client.bottom;
    auto s=base?at(addr(0x12588e8)):0;
    int day=s?(at<int>(s+0xb0c)-history::epoch)/24:0;
    year=day/365;
    date=day>=365 && day<=history::lastDay?history::formatDate(day):string{};
    while(!pending.empty()){
        auto cmd=std::move(pending.front());pending.pop_front();
        execute(country,cmd);
        if(playerCountry()!=country){resetView();return;}
    }
    leaders=at<int>(country+0xBDC);
    cash=at<int64_t>(country+0xE78)/32768;
    auto old=std::move(stack);
    stack.clear();shortcuts.clear();
    bool changed=false;
    auto& data=records[player];
    for(auto& id:order){
        auto& b=bindings.at(id);
        Context ctx(data,player,country,game);
        seed(ctx,year);
        if(!canDisplay(ctx,b)) continue;
        auto area=RECT{0,0,screenW,screenH};
        bool parentModal=false;
        if(!b.parent.empty()){
            auto parent=std::find_if(stack.begin(),stack.end(),[&](auto& p){return p.id==b.parent;});
            if(parent==stack.end()) continue;
            area=parent->screen;parentModal=parent->modalLayer;
            if(!b.anchorWidget.empty()){
                auto& widgets=parent->view.widgets;
                auto anchor=std::find_if(widgets.begin(),widgets.end(),[&](auto& w){
                    return w.grid.empty() && w.id==b.anchorWidget;
                });
                if(anchor==widgets.end()) continue;
                auto x=[&](int v){return area.left+MulDiv(v,area.right-area.left,parent->view.width);};
                auto y=[&](int v){return area.top+MulDiv(v,area.bottom-area.top,parent->view.height);};
                area={x(anchor->x),y(anchor->y),x(anchor->x+anchor->width),y(anchor->y+anchor->height)};
            }
        }
        auto& layout=windows.at(b.window);
        if(!layout.hotkey.empty())
            shortcuts.try_emplace(keyCode(layout.hotkey),Command{player,id,"","toggle",{}});
        if(!opened.try_emplace(id,b.initiallyVisible).first->second) continue;
        auto previous=std::find_if(old.begin(),old.end(),[&](auto& p){return p.id==id;});
        auto dirty=ctx.number(b.dirty);
        bool reuse=!b.dirty.empty() && previous!=old.end() && dirtyValues.contains(id) && dirtyValues.at(id)==dirty;
        Window view=reuse?std::move(previous->view):compose(b,ctx);
        if(!b.dirty.empty()) dirtyValues[id]=dirty;
        if(!reuse && (previous==old.end() || previous->view.widgets!=view.widgets || previous->view.title!=view.title))
            changed=true;
        bool modalLayer=parentModal || view.modal;
        auto r=place(view,area,*this);
        RECT c{MulDiv(r.left,clientW,screenW),MulDiv(r.top,clientH,screenH),
               MulDiv(r.right,clientW,screenW),MulDiv(r.bottom,clientH,screenH)};
        stack.push_back({id,c,r,std::move(view),modalLayer});
    }
    std::stable_sort(stack.begin(),stack.end(),[](auto& a,auto& b){return a.modalLayer<b.modalLayer;});
    size_t pixels=0;
    for(size_t i=stack.size();i>0;--i){
        auto& w=stack[i-1].view;
        pixels+=size_t(w.width)*w.height;
        if(pixels>pixelBudget){stack.erase(stack.begin(),stack.begin()+i);break;}
    }
    auto modal=std::find_if(stack.rbegin(),stack.rend(),[](auto& p){return p.view.modal;});
    if(modal!=stack.rend()){
        std::erase_if(shortcuts,[&](const auto& kv){
            auto id=kv.second.id;
            while(!id.empty() && id!=modal->id) id=bindings.at(id).parent;
            return id.empty();
        });
    }
    std::set<UINT> bound;
    for(auto it=stack.rbegin();it!=stack.rend();++it){
        for(auto& w:it->view.widgets) if(w.enabled && w.clickable && !w.hotkey.empty() && bound.insert(keyCode(w.hotkey)).second)
            shortcuts[keyCode(w.hotkey)]={player,it->id,w.id,w.id+"_click",w.grid,w.index,w.entry};
        if(it->view.modal) break;
    }
    auto now=hit(cursor);
    if(now!=hover){hover=now;hoverTime=GetTickCount64();changed=true;}
    if(changed || stack.size()!=old.size()) ++revision;
}
}
