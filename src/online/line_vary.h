#pragma once
// Varied lines (no protocol change). Online, every survivor's lines come from the host's game, and a few of the
// game's pick words draw from pools that any survivor can draw from: a dying survivor's last words
// (random-death-phrase, about 40), the shield-of-hope lines of a bitten survivor (shieldofhope-phrase, 25) and a
// wrestler's slam names (slamname, 11). The script edits in script-edits.json wrap each of those as
// `['] <word>-pick dr-varied`: dr-varied (base.df) picks again, up to 8 times, while dr-line-fresh? says another
// survivor has said that line lately, so the host's and the guests' survivors don't all say the same thing.
// dr-line-fresh? is a defer: offline (and on a guest) it accepts every line, so solo play picks as the game does.
#include <cstdint>
#include <cstring>

namespace drlines {
constexpr unsigned Recent=8;            // lines remembered
constexpr uint64_t KeepMs=60000;        // and for how long
constexpr unsigned TextMax=95;          // longer lines are compared on their first 95 letters
struct Memory {
    struct Entry {uint64_t at=0;char text[TextMax+1]{};};
    Entry entries[Recent];
    unsigned next=0;
    // True (and the line is remembered) when no remembered line within KeepMs is the same; false otherwise.
    // An empty line is always fresh and never remembered.
    bool fresh(const char *line,uint64_t now){
        if(!line||!*line)return true;
        for(const auto &e:entries)
            if(e.text[0]&&now-e.at<=KeepMs&&!strncmp(e.text,line,TextMax))return false;
        auto &e=entries[next];next=(next+1)%Recent;
        e.at=now;strncpy(e.text,line,TextMax);e.text[TextMax]=0;
        return true;
    }
};
}
