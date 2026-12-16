#pragma once
#include <cstdint>
#include <cstring>

// Position hints in a host checkpoint, never an inventory source. Restore
// only a permutation of the 14 usable cells the game's loader produced.
// The adjacent 15th record is the native trash slot. Never read or write it.
namespace drtrunk {
struct Cell { int32_t item, count; };
constexpr int Slots=14;
struct Grid { Cell slots[Slots]; };
static_assert(sizeof(Grid)==112);
constexpr char Tag[]="// dr2c-trunk-v1 ";
constexpr unsigned Prefix=sizeof(Tag)-1, Length=Prefix+Slots*5;
struct Comment {char text[Length+1]{};};
inline bool valid(Cell s){
    return (!s.item&&!s.count)||(s.item>0&&s.item<=1025&&s.count>0&&s.count<=255);
}
inline Comment encode(const Grid& g){
    Comment c{};
    memcpy(c.text,Tag,Prefix);
    auto p=c.text+Prefix;
    for(auto s:g.slots){
        if(!valid(s))return {};
        unsigned v=(unsigned(s.item)<<8)|unsigned(s.count);
        for(int shift=16;shift>=0;shift-=4)*p++=char('A'+((v>>shift)&15));
    }
    return c;
}
inline bool restore(const char *save,Grid& loaded){
    if(!save)return false;
    const char *hint=nullptr;
    for(auto p=save;*p;){
        const auto n=strcspn(p,"\r\n");
        if(n>=Prefix&&!memcmp(p,Tag,Prefix)){
            if(hint||n!=Length)return false;
            hint=p+Prefix;
        }
        p+=n;
        while(*p=='\r'||*p=='\n')++p;
    }
    if(!hint)return false;
    Grid sorted{};
    bool used[Slots]{};
    for(auto &slot:sorted.slots){
        unsigned v=0;
        for(int i=0;i<5;i++){
            char ch=*hint++;
            if(ch<'A'||ch>'P')return false;
            v=(v<<4)|unsigned(ch-'A');
        }
        const Cell want{int32_t(v>>8),int32_t(v&255)};
        if(!valid(want))return false;
        int i=0;
        while(i<Slots&&(used[i]||loaded.slots[i].item!=want.item||loaded.slots[i].count!=want.count))++i;
        if(i==Slots)return false;
        used[i]=true;
        slot=loaded.slots[i];
    }
    loaded=sorted;
    return true;
}
}
