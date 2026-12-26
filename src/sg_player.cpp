#include "sg_player.h"
#include "sg_model.h"
#include <cstring>

namespace v2::sg {
namespace {
// Session transitions can release the current world and interface separately.
// Keep the access-violation guard limited to these read-only lookups.
template<class T,class Read>
T readSession(Read read) noexcept {
    if(!base) return T{};
    __try {
        return read();
    } __except(GetExceptionCode()==EXCEPTION_ACCESS_VIOLATION ?
               EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return T{};
    }
}

Ptr gameState(){
    // A lobby may already have a world and a saved player tag. Check the
    // actual CInGameIdler registered at 0x64C0A5, not just the country.
    auto state=at(addr(0x12588E8));
    if(!state || at(state)!=addr(0xE0AE84)) return 0;
    auto idler=at(state+0xB24);
    return idler && at(idler)==addr(0xE0A34C)?state:0;
}
Ptr countryAt(Ptr world,Ptr index){
    if(!world || !index || index>=at(world)) return 0;
    auto entries=at(world+4);
    if(!entries) return 0;
    auto country=at(entries+index*sizeof(Ptr));
    if(!country || at(country)!=addr(0xDFFACC) || at(country+0x20)!=index) return 0;
    auto tag=at(country+0x1C);
    return tag && tag!=0x2D2D2D?country:0;
}
}

Ptr playerCountry() noexcept {
    return readSession<Ptr>([]()->Ptr{
        auto state=gameState();
        if(!state) return 0;
        // CTopBar (0x713AEC) uses the local player's tag/index pair even
        // when the selected country or a running script's scope is foreign.
        auto country=countryAt(at(addr(0x12587E4)),at(state+0xB60));
        return country && at(country+0x1C)==at(state+0xB5C)?country:0;
    });
}

bool decisionTab() noexcept {
    return readSession<bool>([]{
        auto state=gameState();
        if(!state) return false;
        auto idler=at(state+0xB24);
        // 0x6619F3 puts CPoliticsView at index 3 in the idler's page list.
        auto pages=at(idler+0xD80);
        if(at(idler+0xD7C)!=3 || !pages || at(idler+0xD84)<pages+4*sizeof(Ptr)) return false;
        auto politics=at(pages+3*sizeof(Ptr));
        if(!politics || at(politics)!=addr(0xE0E458)) return false;
        // The decisions tab (0x6DB36C) stays selected after closing the
        // politics screen. Also mirror its visibility test at 0x753B60.
        auto window=at(politics+0x4C);
        return window && at(politics+0x2D4)==2 && at<BYTE>(window+0x67)!=0;
    });
}

Ptr countryByIndex(int index) noexcept {
    if(index<=0) return 0;
    return readSession<Ptr>([index]{return countryAt(at(addr(0x12587E4)),Ptr(index));});
}

int countryIndex(string_view tag) noexcept {
    if(!validTag(tag)) return 0;
    return readSession<int>([tag]{
        auto world=at(addr(0x12587E4));
        if(!world || !at(world+4)) return 0;
        for(Ptr i=1;i<at(world);++i){
            auto country=countryAt(world,i);
            if(country && !std::memcmp(reinterpret_cast<const void*>(country+0x1C),tag.data(),3))
                return int(i);
        }
        return 0;
    });
}
}
