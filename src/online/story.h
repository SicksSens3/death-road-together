#pragma once
#include "vote.h"
#include "story_text.h"
namespace drstories {
static_assert(sizeof(scenes)/sizeof(*scenes)==16);
static_assert(sizeof(stops)/sizeof(*stops)==16&&sizeof(forecasts)/sizeof(*forecasts)==89);
// Match only forecast channels actually evaluated for this panel. Use the
// full longest label, including punctuation, rather than matching a prefix.
inline bool word(unsigned char c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='!'||c=='?';
}
inline int label(const char *text,unsigned channel){
    int found=0;size_t best=0;
    for(int i=0;i<89;i++){
        auto &f=forecasts[i];if(f.channel!=channel)continue;
        auto n=strlen(f.label);
        for(auto p=strstr(text,f.label);p;p=strstr(p+1,f.label)){
            if((p!=text&&word(p[-1]))||word(p[n])||n<=best)continue;
            best=n;found=i+1;
        }
    }
    return found;
}
template<class Draw>
inline drvote::Note select(unsigned stop,unsigned channels,const char *text,Draw draw){
    drvote::Note n{};
    int d=channels&1?label(text,0):0,s=channels&2?label(text,1):0;
    int a=channels&4?label(text,2):0,t=channels&8?label(text,3):0;
    // Hunting, crowded routes, darkness and sparse streets, in that order.
    if(a>=73)n.condition=3;
    else if((stop>=1&&stop<=4)||d>=10||s>=35)n.condition=2;
    else if(t==76||t==77||(t>=86&&t<=88))n.condition=4;
    else if(d==1||d==2)n.condition=1;
    if(stop&&stop<=32){n.stop=uint8_t(stop);n.story=uint8_t(draw(10));}
    int choices[4],count=0;
    for(int v:{d,s,a,t})if(v)choices[count++]=v;
    if(count){
        int match=n.condition==3?a:n.condition==4?t:n.condition==1?d:n.condition==2?(d?d:s):0;
        n.forecast=uint8_t(match?match:choices[draw(count)]);n.line=uint8_t(draw(10));
    }
    if(!n.stop)n.condition=0;
    return n;
}
inline void apply(char *text,size_t cap,drvote::Note n){
    if(!n.valid()||!cap)return;
    if(n.stop){
        const auto line=n.stop<=16?stops[n.stop-1].lines[n.condition][n.story]:scenes[n.stop-17].lines[n.story];
        snprintf(text,cap,"%s",line);
    }
    size_t used=strlen(text);
    if(n.forecast){
        const auto line=forecasts[n.forecast-1].lines[n.line];
        if(used+2+strlen(line)<cap)snprintf(text+used,cap-used,"\n\n%s",line);
    }
}
}
