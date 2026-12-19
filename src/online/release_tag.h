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

// Compare the three numeric components. Packaging allows a test suffix or
// build metadata locally. Only a strict release_tag_valid tag can be installed.
// Compare runs as strings to avoid overflow on an oversized local component.
constexpr int release_compare(const char *a,const char *b){
    if(*a=='v')++a;
    if(*b=='v')++b;
    for(int i=0;i<3;i++){
        while(*a=='0')++a;
        while(*b=='0')++b;
        const char *x=a,*y=b;
        while(*a>='0'&&*a<='9')++a;
        while(*b>='0'&&*b<='9')++b;
        if(a-x!=b-y)return a-x<b-y?-1:1;
        while(x<a){
            if(*x!=*y)return *x<*y?-1:1;
            ++x;++y;
        }
        if(i<2){
            if(*a=='.')++a;
            if(*b=='.')++b;
        }
    }
    // A stable tag outranks every prerelease of its core. Ignore +metadata.
    return int(*b=='-')-int(*a=='-');
}
