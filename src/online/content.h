#pragma once
#include "party.h"
namespace drnet {
constexpr size_t ContentBytes=552;
// Native head/body indices start at zero; accessories reserve zero for none.
inline bool part_in_pack(unsigned part,unsigned value,int count){
    if(part>=7||count<0)return false;
    return part==0||part>=5 ? count>0&&value<unsigned(count) : value<=unsigned(count);
}
// The checkpoint names differ from sheet names (facetype is the beard).
// Order matches Content Catalog.ps1 and the native offsets in party_game.h.
inline bool checkpoint_part(Character &c,const char *field,unsigned value){
    constexpr const char *keys[]={".headtype!",".hairtype!",".hattype!",".glassestype!",
                                 ".facetype!",".torsotype!",".legstype!"};
    if(!field||value>255)return false;
    for(unsigned i=0;i<7;++i)if(!strcmp(field,keys[i])){
        c.parts[i]=uint8_t(value);return true;
    }
    return false;
}
// Generated locally from the actual sprite sheets; included in the pack hash.
struct ContentCatalog {
    uint16_t parts[2][7]={},skin=0,hair=0;
    uint8_t rare[2][256]={};
    bool ready=false;
    bool load(const uint8_t *bytes,size_t size){
        *this=ContentCatalog{};
        if(!bytes||size!=ContentBytes||memcmp(bytes,"DRAC0002",8))return false;
        auto read16=[](const uint8_t *p){return uint16_t(p[0]|unsigned(p[1])<<8);};
        for(int gender=0;gender<2;gender++)for(int part=0;part<7;part++){
            unsigned n=read16(bytes+8+2*(gender*7+part));
            if(gender==1&&part==4&&n)return false;
            if(n>unsigned(part==0||part>=5?256:255)||(!n&&!(gender==1&&part==4)))return false;
            parts[gender][part]=uint16_t(n);
        }
        skin=read16(bytes+36);hair=read16(bytes+38);
        if(!skin||skin>256||!hair||hair>256)return false;
        if(bytes[40]||bytes[296])return false;
        for(size_t i=40;i<size;i++)if(bytes[i]>7)return false;
        memcpy(rare,bytes+40,sizeof(rare));ready=true;return true;
    }
    // Local NPC profiles can retain unused accessories from a different
    // model. Substitute the sheet default before encoding. Never use on input.
    unsigned resident_defaults(Character &c)const{
        if(!ready||c.female>1||!c.name[0])return 0;
        unsigned mask=0;
        for(unsigned i=0;i<7;++i)if(!part_in_pack(i,c.parts[i],parts[c.female][i])){
            c.parts[i]=0;mask|=1u<<i;
        }
        if(c.skin>=skin){c.skin=0;mask|=128;}
        if(c.hair>=hair){c.hair=0;mask|=256;}
        return mask;
    }
    bool appearance(const Character &c)const{
        if(!valid_character(c))return false;
        if(!c.name[0])return true;
        if(!ready||c.body>3)return false;
        for(unsigned part=0;part<7;part++)if(!part_in_pack(part,c.parts[part],parts[c.female][part]))return false;
        if(c.skin>=skin||c.hair>=hair)return false;
        if(c.special&&!rare[c.large][c.special])return false;
        if(c.specialHead&&!(rare[c.headLarge][c.specialHead]&1))return false;
        if(c.specialBody&&!(rare[c.large][c.specialBody]&6))return false;
        return true;
    }
};
}
