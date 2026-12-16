#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>

namespace drinvite {

// Steam lobby membership grants no gameplay seat. Allow staging headroom
// for invitations while proofs are pending, with the same four-seat game.
constexpr int LobbyCapacity=16;
struct ProofBudget {
    struct Entry {uint64_t id=0,since=0;unsigned failures=0;};
    Entry peers[LobbyCapacity]{},all{};
    static bool live(const Entry &e,uint64_t now){
        return e.failures&&now>=e.since&&now-e.since<60000;
    }
    bool allowed(uint64_t id,uint64_t now)const{
        if(!id||(live(all,now)&&all.failures>=12))return false;
        for(auto &e:peers)if(e.id==id&&live(e,now))return e.failures<3;
        return true;
    }
    void failed(uint64_t id,uint64_t now){
        if(!allowed(id,now))return;
        if(!live(all,now))all={0,now,0};
        ++all.failures;
        Entry *free=nullptr;
        for(auto &e:peers){
            if(!live(e,now))free=&e;
            else if(e.id==id){++e.failures;return;}
        }
        if(free)*free={id,now,1};
        else all.failures=12;
    }
};

static constexpr char Alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
static constexpr size_t AlphabetLen = 32;
static constexpr size_t MinSecretLen = 4;
static constexpr size_t MaxSecretLen = 26;

inline bool encode_base36(uint64_t v, char *out, size_t cap) {
    if (!out || cap < 2) return false;
    char tmp[16];
    size_t n = 0;
    do {
        if (n >= sizeof(tmp)) return false;
        tmp[n++] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ"[v % 36];
        v /= 36;
    } while (v);
    if (n + 1 > cap) return false;
    for (size_t i = 0; i < n; ++i) out[i] = tmp[n - 1 - i];
    out[n] = 0;
    return true;
}

inline bool format_code(uint64_t lobby_id, const char *secret, char *out, size_t cap) {
    if (!lobby_id || !secret || !out || cap < 16) return false;
    size_t slen = strlen(secret);
    if (slen < MinSecretLen || slen > MaxSecretLen) return false;
    for (size_t i = 0; i < slen; ++i) {
        char c = secret[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        if (!ok) return false;
    }
    char id[16]{};
    if (!encode_base36(lobby_id, id, sizeof(id))) return false;
    int wrote = snprintf(out, cap, "DRT-%s-%s", id, secret);
    return wrote > 0 && size_t(wrote) < cap;
}

inline bool parse_code(const char *text, uint64_t &lobby_out, char (&secret_out)[MaxSecretLen+1]) {
    lobby_out = 0;
    secret_out[0] = 0;
    if (!text) return false;
    // Bounded scan: ignore leading/trailing whitespace only, reject oversized or unexpected punctuation.
    size_t len = 0;
    while (len < 257 && text[len]) ++len;
    if (len == 0 || len > 256) return false;
    size_t start = 0;
    while (start < len && (text[start] == ' ' || text[start] == '\t' || text[start] == '\r' || text[start] == '\n')) ++start;
    size_t end = len;
    while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r' || text[end - 1] == '\n')) --end;
    size_t core = end - start;
    if (core < 10 || core > 63) return false;
    char clean[64]{};
    for (size_t i = 0; i < core; ++i) {
        char c = text[start + i];
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-')) return false;
        clean[i] = c;
    }
    if (strncmp(clean, "DRT-", 4) != 0) return false;
    char *first = clean + 4;
    char *dash = strchr(first, '-');
    if (!dash || dash == first) return false;
    if (strchr(dash + 1, '-') != nullptr) return false; // reject extra dashes
    size_t slen = strlen(dash + 1);
    if (slen < MinSecretLen || slen > MaxSecretLen) return false;
    uint64_t lobby = 0;
    for (char *p = first; p < dash; ++p) {
        uint64_t d = (*p >= '0' && *p <= '9') ? uint64_t(*p - '0') : uint64_t(*p - 'A' + 10);
        if (d > 35) return false;
        if (lobby > (UINT64_MAX - d) / 36) return false; // overflow guard
        lobby = lobby * 36 + d;
    }
    if (!lobby) return false;
    lobby_out = lobby;
    memcpy(secret_out, dash + 1, slen + 1);
    return true;
}

inline bool code_live(uint64_t issued,uint64_t now){
    return issued && now>=issued && now-issued<600000;
}
inline bool same_proof(const uint8_t *a,const uint8_t *b){
    unsigned diff=0;
    for(unsigned i=0;i<32;i++)diff|=a[i]^b[i];
    return diff==0;
}
inline bool secrets_equal(const char *a, const char *b) {
    if (!a || !b) return false;
    size_t la = strnlen(a, MaxSecretLen + 1);
    size_t lb = strnlen(b, MaxSecretLen + 1);
    if (la < MinSecretLen || la > MaxSecretLen || lb < MinSecretLen || lb > MaxSecretLen) return false;
    unsigned diff = unsigned(la ^ lb);
    for (size_t i = 0; i < MaxSecretLen; ++i) {
        unsigned ca = i < la ? uint8_t(a[i]) : 0u;
        unsigned cb = i < lb ? uint8_t(b[i]) : 0u;
        diff |= (ca ^ cb);
    }
    return diff == 0;
}

inline const char *join_refusal_reason(int why) {
    switch (why) {
    case -1: return "no answer";
    case 2: return "it no longer exists";
    case 3: return "not allowed (needs an invite or friend)";
    case 4: return "it's full";
    case 6: return "banned";
    case 7: return "limited account";
    case 8: return "clan disabled";
    case 9: return "community ban";
    case 10: return "blocked you";
    case 11: return "you blocked them";
    default: return "error";
    }
}

} // namespace drinvite
