#pragma once
#include "sg_logic.h"
#include "v2.h"
#include <deque>

namespace v2::sg {
inline constexpr size_t pixelBudget=12*1024*1024;
struct Catalog {
    Windows windows;
    Sprites sprites;
    Bindings bindings;
    std::map<string,string> strings;
    Blocks texts;
    std::set<fs::path> privateFiles;
    std::vector<string> order;
    std::vector<string> aiBindings;
    int aiGate=-1;
};
struct Placement {
    string id;
    RECT client{},screen{};
    Window view;
    bool modalLayer=false;
};
struct Target {
    string id;
    int index=-1;
    bool operator==(const Target&) const=default;
};
struct Command {
    string owner,id,widget,action,grid;
    int index=-1,entry=0;
};
struct Runtime:Catalog {
    std::recursive_mutex guard;
    Records records;
    std::vector<Placement> stack;
    std::deque<Command> pending;
    std::map<string,POINT> offsets;
    std::map<string,int> scrolling,dirtyValues;
    std::map<string,bool> opened;
    std::map<UINT,Command> shortcuts;
    std::set<UINT> held;
    string player,date;
    int leaders=0,year=0;
    int64_t cash=0;
    uint64_t revision=0,generation=0;
    int clientW=1,clientH=1,screenW=1,screenH=1;
    bool reservedFiles=false;
    bool live=false,loaded=false,reload=false,mouseHeld=false;
    Target hover,pressed;
    POINT cursor{},start{},origin{};
    ULONGLONG hoverTime=0;
    UINT button=0;
    Command pressCommand;
    bool load();
    void cancel();
    void resetView();
    void update(Ptr country,const D3DVIEWPORT9& vp,RECT client);
    bool input(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp);
    Target hit(POINT point) const;
    string format(string_view text,Context& ctx,const Binding& b,int depth=0) const;
    bool row(Context& ctx,const Binding& b,const string& grid,int index,int entry) const;
    Window compose(const Binding& b,Context& ctx,const Command* click=nullptr);
    void execute(Ptr country,const Command& cmd);
};
Runtime& runtime();
bool aiEnabled();
bool aiDecision(Ptr country,bool execute);
// During a GUI action the player's pending values belong to its working copy.
Data* stagedData(string_view tag);
void startup();
bool privateFile(const fs::path& file);
void restore(Records records);
string save();
}
