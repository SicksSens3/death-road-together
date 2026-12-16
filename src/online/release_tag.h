#pragma once
// Keep the exact grammar shared with Update Online.ps1.
inline bool release_tag_valid(const char *p){
    if(!p)return false;
    if(*p=='v')++p;
    for(int component=0;component<3;++component){
        unsigned n=0;
        while(*p>='0'&&*p<='9'){if(++n>7)return false;++p;}
        if(!n)return false;
        if(component<2){if(*p!='.')return false;++p;}
    }
    return !*p;
}
