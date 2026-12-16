#pragma once
// Do not persist a status containing an invite or a local path, even
// when a player pasted a mixed-case code into a message.
inline bool private_status(const char *text){
    if(!text)return true;
    for(const char *p=text;*p;++p){
        if(*p=='\\'||(*p==':'&&p[1]=='/'))return true;
        if((*p=='D'||*p=='d')&&(p[1]=='R'||p[1]=='r')&&
            (p[2]=='T'||p[2]=='t')&&p[3]=='-')return true;
    }
    return false;
}
