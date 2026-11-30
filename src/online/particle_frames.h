#pragma once
#include "protocol.h"
#include <vector>

namespace particles {
// Adapted from the original Faceshots/DR2C-Online mission receiver at bf5164c.
// Only publish a frame once all its ordered parts have arrived.
struct ParticleFrames {
    std::vector<drnet::ParticleRec> shown, pending;
    uint32_t frame=0;
    uint8_t next=0, total=0;

    bool accept(const drnet::Particles &part){
        if(!part.frame||!part.parts||part.parts>14||part.part>=part.parts||part.count>36)return false;
        if(part.frame<frame)return true;
        if(part.frame!=frame){
            if(part.part!=0)return false;
            frame=part.frame;total=part.parts;next=0;pending.clear();
        }
        if(part.parts!=total||part.part!=next)return false;
        pending.insert(pending.end(),part.recs,part.recs+part.count);
        if(++next==total){
            shown.swap(pending);
            pending.clear();
        }
        return true;
    }
};
}
