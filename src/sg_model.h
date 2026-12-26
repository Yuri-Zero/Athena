#pragma once
#include "script.h"
#include <filesystem>
#include <stdexcept>
#include <set>
namespace v2::sg {
struct Node {
    string key,value,op="=";
    std::vector<Node> children;
    bool block=false,quoted=false;
    int line=1;
    int native=-1;
    const Node* find(string_view name) const {
        for(auto& c:children) if(lower(c.key)==name) return &c;
        return nullptr;
    }
    string get(string_view name,string fallback={}) const {
        auto* p=find(name);return p?p->value:fallback;
    }
    [[noreturn]] void fail(const string& message) const {
        throw std::runtime_error("line "+std::to_string(line)+" "+key+": "+message);
    }
};
inline bool validKey(string_view s){
    return !s.empty() && s.size()<=96 && s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_")==s.npos;
}
inline bool validTag(string_view s){
    return s.size()==3 && s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==s.npos;
}
constexpr int valueLimit=1000000000;
constexpr size_t arrayLimit=4096;
struct Data {
    std::map<string,int,std::less<>> vars;
    std::map<string,std::vector<int>,std::less<>> arrays;
    // Last successful AI action per binding. Never exposed as a GUI variable.
    std::map<string,int,std::less<>> aiDays;
};
using Records=std::map<string,Data,std::less<>>;
inline Node parseTree(string_view text);
enum class Kind { Text, Image, Panel, Button, Progress, Grid };
struct Sprite {
    string path;
    int frames=1;
    std::filesystem::path folder;
};
struct Widget {
    Kind kind=Kind::Text;
    string id,text,image,tooltip,bind,align="left",hotkey;
    int x=0,y=0,width=0,height=0,size=16,min=0,max=100,frame=1;
    bool bold=false,wrap=false;
    int color=-1,background=-1,border=-1,hover=-1;
    int parent=-1,slotWidth=0,slotHeight=0,columns=1,rows=0;
    bool enabled=true,clickable=false;
    int value=0;
    string grid;
    int index=-1,entry=0;
    int scroll=0,scrollMax=0;
    bool operator==(const Widget&) const=default;
};
struct Window {
    string id,title,anchor="center",hotkey,font="Microsoft YaHei",image;
    int x=0,y=0,width=520,height=360,dim=100;
    int background=0x16232A,border=0xAB8957,accent=0xE9C784,color=0xF3E9D2;
    bool modal=false,draggable=true,closable=false,transparent=false;
    std::vector<Widget> widgets;
    std::filesystem::path folder;
};
using Windows=std::map<string,Window,std::less<>>;
using Sprites=std::map<string,Sprite,std::less<>>;
}
