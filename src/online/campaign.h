#pragma once
#include "journal.h"
namespace drjournal {
// Local, host-owned checkpoint. It is never run as script or used to grant rewards.
struct Campaign {
    uint64_t key,owner[4];
    Score score[4];
    Cast cast;
    uint32_t count;
    Page pages[PageLimit];
    bool valid(uint64_t expected,const uint64_t (&current)[4])const{
        if(!cast.valid()||!key||expected!=key||!owner[0]||owner[0]!=current[0]||count>PageLimit)return false;
        for(unsigned i=0;i<4;i++){
            auto &s=score[i];
            if(!plain(s.name,sizeof(s.name))||!plain(s.last,sizeof(s.last))||s.alive>1||s.outcome>5)return false;
            for(unsigned j=0;j<i;j++)
                if((owner[i]&&owner[j]==owner[i])||(current[i]&&current[j]==current[i]))return false;
            if(!current[i])continue;
            bool member=false;
            for(unsigned k=0;k<4;k++)if(owner[k]==current[i])member=true;
            if(!member)return false;
        }
        for(unsigned i=0;i<count;i++){
            auto &p=pages[i];
            if(!p.id||p.id>0x7fffffffu||(i&&pages[i-1].id<=p.id)||p.result.id!=p.id||
               !p.result.valid()||!plain(p.title,sizeof(p.title))||!p.text[0])return false;
            unsigned k=0;
            for(;k<TextLimit&&p.text[k];k++)
                if(p.text[k]!='\n'&&(p.text[k]<32||p.text[k]>126||p.text[k]=='$'))return false;
            if(k==TextLimit)return false;
        }
        return true;
    }
    int previous(uint64_t player)const{
        if(player)for(int i=0;i<4;i++)if(owner[i]==player)return i;
        return -1;
    }
};
}
