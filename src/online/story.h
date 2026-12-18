#pragma once
#include "vote.h"
#include "story_text.h"
namespace drstories {
static_assert(sizeof(forecasts)/sizeof(*forecasts)==89);
enum Condition : uint8_t { Default, Sparse, Swarm, Hunted, Night, Siege };
inline unsigned line_index(drvote::Note n){
    const auto &entry=entries[n.stop-1];
    // Siege sets contain Default, Siege, Hunted, Night in that order.
    unsigned group=n.condition;
    if(entry.siege&&group)group=group==Siege?1:group-1;
    return entry.offset+group*10+n.story;
}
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
    if(stop&&stop<=StopCount){
        n.stop=uint16_t(stop);n.story=uint8_t(draw(10));
        const bool siege=entries[stop-1].siege;
        if(a>=73)n.condition=Hunted;
        else if(siege&&s)n.condition=Siege;
        else if(!siege&&(d>=10||s>=35))n.condition=Swarm;
        else if(t==76||t==77||(t>=86&&t<=88))n.condition=Night;
        else if(!siege&&(d==1||d==2))n.condition=Sparse;
    }
    int choices[4],count=0;
    for(int v:{d,s,a,t})if(v)choices[count++]=v;
    if(count){
        int match=n.condition==Hunted?a:n.condition==Night?t:n.condition==Sparse?d:
            n.condition==Siege?s:n.condition==Swarm?(d>=10?d:s):0;
        n.forecast=uint8_t(match?match:choices[draw(count)]);n.line=uint8_t(draw(10));
    }
    return n;
}
inline void apply(char *text,size_t cap,drvote::Note n){
    if(!n.valid()||!cap)return;
    if(n.stop){
        const auto line=stories[line_index(n)];
        snprintf(text,cap,"%s",line);
    }
    size_t used=strlen(text);
    if(n.forecast){
        const auto line=forecasts[n.forecast-1].lines[n.line];
        if(used+2+strlen(line)<cap)snprintf(text+used,cap-used,"\n\n%s",line);
    }
}
}
