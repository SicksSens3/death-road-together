#pragma once
// Protocol 73: Safe-area unpaused per-NPC dialogue (Death Road Together).
// In dangerous / zombie locations, talking to an NPC pauses the host simulation and broadcasts a shared modal menu
// to all players (existing eventvote path). In safe / trader areas (trade-mode with no live zombies, or Zombo Town),
// the world stays unpaused, only players talking to a specific NPC see that NPC's menu, first click wins immediately,
// and each NPC retains its current dialogue screen so latecomers approaching that NPC see whatever screen the first
// player got it to. Pressing Esc / Back closes only that player's view; clicking OK on a terminal page finishes it.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "vote.h"

namespace drnpc {
constexpr unsigned MaxSessions = 16;
constexpr unsigned MaxChoices = 8;
constexpr unsigned MaxLines = 26;
constexpr unsigned TextChunk = 199;
constexpr uint8_t FlagTerminal = 1; // single OK-only page with no follow-up handler
constexpr uint8_t NoSession = 0xff;

enum ActionKind : uint8_t { Pick = 1, Leave = 2 };

#pragma pack(push,1)
struct Open {
    uint32_t epoch = 0;
    uint32_t session = 0;
    uint32_t rev = 0;
    uint16_t npc_id = 0;
    uint32_t npc_gen = 0;
    uint8_t count = 0;  // 1..8 choices
    uint8_t lines = 0;  // 0..26 body chunks
    uint8_t flags = 0;  // bit 0: terminal OK-only page
    char title[41]{};
};
struct Text {
    uint32_t session = 0;
    uint32_t rev = 0;
    uint8_t index = 0;  // 0..lines-1 body, lines..lines+count-1 choice labels
    char text[200]{};
};
struct Icon {
    uint32_t session = 0;
    uint32_t rev = 0;
    drvote::Icon icon{};
};
struct Close {
    uint32_t epoch = 0;
    uint32_t session = 0; // 0 closes any active safe NPC dialogue
};
struct Action {
    uint32_t epoch = 0;
    uint32_t session = 0;
    uint32_t rev = 0;
    uint8_t kind = 0;     // Pick or Leave
    uint8_t choice = 0;   // 0..7 when Pick, 0 when Leave
};
#pragma pack(pop)

inline bool valid_open(const Open &o) {
    return o.epoch && o.session && o.rev && o.npc_id >= 1 && o.npc_id <= 599 && o.npc_gen &&
           o.count >= 1 && o.count <= MaxChoices && o.lines <= MaxLines &&
           (o.flags & ~FlagTerminal) == 0 && drvote::plain(o.title);
}
inline bool valid_text(const Text &t) {
    return t.session && t.rev && t.index < MaxLines + MaxChoices && drvote::plain(t.text);
}
inline bool valid_icon(const Icon &i, unsigned sprites) {
    return i.session && i.rev && drvote::valid_icon(i.icon, sprites);
}
inline bool valid_close(const Close &c) {
    return c.epoch != 0;
}
inline bool valid_action(const Action &a) {
    if (!a.epoch || !a.session) return false;
    if (a.kind == Pick) return a.rev != 0 && a.choice < MaxChoices;
    if (a.kind == Leave) return a.choice == 0;
    return false;
}

// A complete page is published atomically. The displayed revision remains
// the target of UI input while its successor is still being assembled.
struct Page {
    Open open{};
    Icon picture{};
    char body[5000]{};
    char labels[MaxChoices][80]{};
    unsigned received=0,used=0;
    bool icon_ready=false;
    bool matches(uint32_t session,uint32_t rev)const{
        return open.session&&open.session==session&&open.rev==rev;
    }
    bool begin(const Open &o){
        if(!valid_open(o))return false;
        *this={};open=o;return true;
    }
    bool append(const Text &t){
        if(!valid_text(t)||!matches(t.session,t.rev)||t.index!=received||
           received>=unsigned(open.lines)+open.count)return false;
        const auto len=strlen(t.text);
        if(received<open.lines){
            if(used+len>=sizeof(body))return false;
            memcpy(body+used,t.text,len+1);used+=unsigned(len);
        }else{
            if(len>=sizeof(labels[0]))return false;
            memcpy(labels[received-open.lines],t.text,len+1);
        }
        ++received;return true;
    }
    bool attach(const Icon &i,unsigned sprites){
        if(icon_ready||!matches(i.session,i.rev)||!valid_icon(i,sprites))return false;
        picture=i;icon_ready=true;return true;
    }
    bool ready()const{return icon_ready&&open.session&&received==unsigned(open.lines)+open.count;}
};

// Pure host-side session table for safe-area per-NPC dialogue routing (unit-testable without prog.exe).
struct SessionMeta {
    bool active = false;
    uint32_t epoch = 0;
    uint32_t session = 0;
    uint32_t rev = 0;
    uint16_t npc_id = 0;
    uint32_t npc_gen = 0;
    uint8_t count = 0;
    uint8_t viewers = 0; // bitmask of seats 0..3 currently displaying this NPC's menu
    bool terminal = false;
};

struct Table {
    uint32_t next_id = 0;
    SessionMeta slots[MaxSessions]{};
    uint8_t seat_slot[4]{NoSession, NoSession, NoSession, NoSession};

    void reset() {
        for (auto &s : slots) s = {};
        for (auto &x : seat_slot) x = NoSession;
    }
    int find_by_npc(uint32_t epoch, uint16_t npc_id, uint32_t npc_gen) const {
        for (unsigned i = 0; i < MaxSessions; i++) {
            const auto &s = slots[i];
            if (s.active && s.epoch == epoch && s.npc_id == npc_id && s.npc_gen == npc_gen) return int(i);
        }
        return -1;
    }
    bool occupied(uint32_t epoch,uint16_t id,uint32_t gen)const{
        const int i=find_by_npc(epoch,id,gen);
        return i>=0&&slots[i].viewers;
    }
    int find_by_id(uint32_t session_id) const {
        if (!session_id) return -1;
        for (unsigned i = 0; i < MaxSessions; i++) {
            if (slots[i].active && slots[i].session == session_id) return int(i);
        }
        return -1;
    }
    int allocate(uint32_t epoch, uint16_t npc_id, uint32_t npc_gen) {
        int existing = find_by_npc(epoch, npc_id, npc_gen);
        if (existing >= 0) return existing;
        int free_idx = -1, idle_evict = -1;
        uint32_t oldest_idle = UINT32_MAX;
        for (unsigned i = 0; i < MaxSessions; i++) {
            if (!slots[i].active) { free_idx = int(i); break; }
            if (!slots[i].viewers && slots[i].session < oldest_idle) {
                oldest_idle = slots[i].session;
                idle_evict = int(i);
            }
        }
        int idx = free_idx >= 0 ? free_idx : idle_evict;
        if (idx < 0) return -1;
        if (!++next_id) ++next_id;
        auto &s = slots[idx];
        s = {};
        s.active = true;
        s.epoch = epoch;
        s.session = next_id;
        s.rev = 1;
        s.npc_id = npc_id;
        s.npc_gen = npc_gen;
        return idx;
    }
    bool join_seat(int seat, int idx) {
        if (seat < 0 || seat >= 4 || idx < 0 || idx >= int(MaxSessions) || !slots[idx].active) return false;
        leave_seat(seat);
        slots[idx].viewers |= uint8_t(1u << seat);
        seat_slot[seat] = uint8_t(idx);
        return true;
    }
    // Detach one seat without disturbing other viewers. If nobody is left viewing an untouched rev==1
    // opening page, drop the cached slot so dynamic resource checks (e.g. trunk food) refresh next time;
    // if anyone advanced the NPC (rev >= 2), keep the slot saved for latecomers!
    bool leave_seat(int seat) {
        if (seat < 0 || seat >= 4) return false;
        const uint8_t cur = seat_slot[seat];
        if (cur >= MaxSessions) return false;
        seat_slot[seat] = NoSession;
        auto &s = slots[cur];
        if (!s.active) return false;
        s.viewers &= uint8_t(~(1u << seat));
        if (!s.viewers && s.rev <= 1) s = {};
        return true;
    }
    // Finish an NPC's session (e.g. terminal OK clicked, handler finished with no next page, or NPC vanished).
    // Returns bitmask of seats that were viewing it so the caller can send NpcClose.
    uint8_t finish_session(int idx) {
        if (idx < 0 || idx >= int(MaxSessions) || !slots[idx].active) return 0;
        const uint8_t viewers = slots[idx].viewers;
        for (int seat = 0; seat < 4; seat++) {
            if (seat_slot[seat] == uint8_t(idx)) seat_slot[seat] = NoSession;
        }
        slots[idx] = {};
        return viewers;
    }
    int validate_pick(int seat, uint32_t epoch, uint32_t session_id, uint32_t rev, uint8_t choice) const {
        if (seat < 0 || seat >= 4 || !epoch || !session_id || !rev) return -1;
        const uint8_t cur = seat_slot[seat];
        if (cur >= MaxSessions) return -1;
        const auto &s = slots[cur];
        if (!s.active || s.epoch != epoch || s.session != session_id || s.rev != rev) return -1;
        if (!(s.viewers & (1u << seat)) || choice >= s.count) return -1;
        return int(cur);
    }
    bool seat_viewing(int seat) const {
        return seat >= 0 && seat < 4 && seat_slot[seat] < MaxSessions && slots[seat_slot[seat]].active;
    }
};
}
