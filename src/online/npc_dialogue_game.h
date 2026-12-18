#pragma once
// Protocol 73: Safe-area unpaused per-NPC dialogue runtime (Death Road Together).
// Included after mission_game.h and vote_game.h in online.cpp.
namespace npcdlg {
using namespace drnpc;
constexpr size_t RawCyoaBytes = 0x17d0; // 0xa60090..0xa61860 native CYOA state struct

struct ForthVars {
    int recruitee = 0, choicechar = 0, choicenum = 0, pickedid = 0;
};
struct HostSlot {
    Open open{};
    Text parts[MaxLines + MaxChoices]{};
    Icon icon{};
    uint8_t raw_cyoa[RawCyoaBytes]{};
    ForthVars vars{};
    int initiator_seat = 0;
    int initiator_char = 0;
    bool has_handler[MaxChoices]{};
};

// Session table declared before the mission renderer.
static HostSlot host_slots[MaxSessions]{};
static bool host_ui_open = false;

// Guest-side (and shared local display) state for safe-area NPC menu.
static Open local_open{};
static Page staging;
static bool local_displayed=false,choice_sent=false;

#if defined(DRTC_MISSION_QA) && !defined(DRTC_PRODUCTION_BUILD)
static bool log_enabled() {
    static const bool on = getenv("DRTC_TEST_NPC_LOG") != nullptr;
    return on;
}
static void npc_log(const char *fmt, ...) {
    if (!log_enabled()) return;
    char buf[240];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    log_line(buf);
}
#else
static inline void npc_log(const char *, ...) {}
#endif

static int pop_forth_int() { return FN(0x425560, int, void*)((void*)0xa3fb20); }
static ForthVars save_forth_vars() {
    ForthVars v{};
    if (!game_mode) return v;
    eval_local("cyoa{ recruitee choicechar# choicenum pickedid }");
    v.pickedid = pop_forth_int();
    v.choicenum = pop_forth_int();
    v.choicechar = pop_forth_int();
    v.recruitee = pop_forth_int();
    return v;
}
static void restore_forth_vars(const ForthVars &v) {
    if (!game_mode) return;
    char cmd[192];
    snprintf(cmd, sizeof(cmd), "cyoa{ %d to recruitee %d to choicechar# %d to choicenum %d to pickedid }",
             v.recruitee, v.choicechar, v.choicenum, v.pickedid);
    eval_local(cmd);
}

// Read icon handler & value directly from native CYOA setters (0x433cd5 / 0x433cde) without waiting for layout.
static drvote::Icon capture_sync_icon(uint32_t session_id) {
    uintptr_t handler = 0;
    int value = 0;
    if (*(const uint8_t*)0x433cd4 == 0xa3 && *(const uint8_t*)0x433cdd == 0xa3) {
        uintptr_t *hp = nullptr; int *vp = nullptr;
        memcpy(&hp, (void*)0x433cd5, 4);
        memcpy(&vp, (void*)0x433cde, 4);
        if (hp) handler = *hp;
        if (vp) value = *vp;
    }
    return eventvote::read_icon(session_id, handler, value);
}

static bool any_living_zombie() {
    for (int id = 1; id <= mission::Capacity; id++) {
        auto t = mission::thing(id);
        if (field(t, 0) == id && t[2] == 2) return true;
    }
    return false;
}
static bool is_safe_area() {
    if (!hosting || !mission::active) return false;
    if (town_session) return true;
    // trade-mode regions set *(int*)0x9dfbe8 (regiondef.start_mode) == 1.
    // Ruined trader camp 12 spawns zombies, so requiring zero live zombies keeps zombie camps paused & shared.
    return *(const int*)0x9dfbe8 == 1 && !any_living_zombie();
}

static bool host_viewing() { return hosting && host_ui_open && table.seat_viewing(0); }
static bool guest_viewing() { return !hosting && local_displayed && local_open.session != 0; }
static bool local_viewing() { return host_viewing() || guest_viewing(); }
static bool seat_viewing(int seat) { return hosting && table.seat_viewing(seat); }
static bool has_session(uint32_t epoch, uint16_t npc_id, uint32_t npc_gen) {
    return hosting && table.find_by_npc(epoch, npc_id, npc_gen) >= 0;
}

static void close_local_modal() {
    if (eventvote::modal()) FN(0x4749f0, void, void)();
    eventvote::restore_icon_slot();
}
static void clear_guest_ui() {
    if (local_displayed) {
        close_local_modal();
#if defined(DRTC_ROAD_BENCH) && !defined(DRTC_PRODUCTION_BUILD)
        npc_log("test: npc-safe guest-cleared session %u rev %u",local_open.session,local_open.rev);
#endif
    }
    local_open={};staging={};local_displayed=false;choice_sent=false;
}
static void reset() {
    if (host_ui_open) { close_local_modal(); host_ui_open = false; }
    clear_guest_ui();
    table.reset();
    memset(host_slots, 0, sizeof(host_slots));
}
static void send_close_to_mask(uint8_t mask, uint32_t session_id);
static void close_all() {
    if (!hosting) { clear_guest_ui(); return; }
    for (unsigned i = 0; i < MaxSessions; i++) {
        if (table.slots[i].active) {
            const uint32_t sid = table.slots[i].session;
            send_close_to_mask(table.finish_session(int(i)), sid);
        }
    }
    if (host_ui_open) { close_local_modal(); host_ui_open = false; }
}

static void display_page(const Open &o, const char *body_text, const char (&choice_labels)[MaxChoices][80],
                         const drvote::Icon &ic, bool skip_typing) {
    if (eventvote::modal()) FN(0x4749f0, void, void)();
    FN(0x433ae0, void, int)(0);
    eventvote::icon = ic;
    eventvote::apply_icon();
    FN(0x433c70, void, const char*)(o.title);
    char text[5500];
    snprintf(text, sizeof(text), "%s\n\nEsc: Close view", body_text);
    FN(0x433d00, void, const char*)(text);
    for (unsigned i = 0; i < o.count && i < MaxChoices; i++) {
        FN(0x433e00, void*, void)();
        FN(0x433d90, void, const char*)(choice_labels[i]);
    }
    FN(0x433c60, void, int)(1);
    if (skip_typing) {
        eventvote::num(0x13e8) = eventvote::num(0x13ec);
    }
}

static void display_host_slot(int idx, bool skip_typing = false) {
    if (idx < 0 || idx >= int(MaxSessions) || !table.slots[idx].active) {
        if (host_ui_open) { close_local_modal(); host_ui_open = false; }
        return;
    }
    const auto &hs = host_slots[idx];
    char body_text[5200]{};
    char choice_labels[MaxChoices][80]{};
    for (unsigned i = 0; i < hs.open.lines && i < MaxLines; i++) {
        const size_t cur = strlen(body_text), add = strlen(hs.parts[i].text);
        if (cur + add < sizeof(body_text)) memcpy(body_text + cur, hs.parts[i].text, add + 1);
    }
    for (unsigned i = 0; i < hs.open.count && i < MaxChoices; i++) {
        snprintf(choice_labels[i], sizeof(choice_labels[i]), "%s", hs.parts[hs.open.lines + i].text);
    }
    display_page(hs.open, body_text, choice_labels, hs.icon.icon, skip_typing);
    host_ui_open = true;
}

static void send_slot_to_seat(int seat, int idx) {
    if (idx < 0 || idx >= int(MaxSessions) || !table.slots[idx].active) return;
    if (seat == 0) { display_host_slot(idx, false); return; }
    if (seat < 1 || seat >= 4) return;
    auto &peer = peers[seat - 1];
    if (!peer.connection || peer.session.phase != drnet::Phase::Ready) return;
    const auto &hs = host_slots[idx];
    if (!send_packet(peer, Type::NpcOpen, &hs.open, sizeof(hs.open))) return;
    const unsigned total = unsigned(hs.open.lines) + unsigned(hs.open.count);
    for (unsigned i = 0; i < total; i++) {
        if (!send_packet(peer, Type::NpcText, &hs.parts[i], sizeof(Text))) return;
    }
    send_packet(peer, Type::NpcIcon, &hs.icon, sizeof(hs.icon));
}

static void send_close_to_mask(uint8_t mask, uint32_t session_id) {
    if (mask & 1u) {
        if (host_ui_open) { close_local_modal(); host_ui_open = false; }
    }
    Close c{mission::epoch, session_id};
    for (int seat = 1; seat < 4; seat++) {
        if (!(mask & (1u << seat))) continue;
        auto &peer = peers[seat - 1];
        if (peer.connection && peer.session.phase == drnet::Phase::Ready)
            send_packet(peer, Type::NpcClose, &c, sizeof(c));
    }
}

static bool capture_current_cyoa_into(int idx, int initiator_seat, int initiator_char) {
    if (idx < 0 || idx >= int(MaxSessions) || !table.slots[idx].active) return false;
    auto &meta = table.slots[idx];
    auto &hs = host_slots[idx];
    const int scripted = eventvote::num(0x13fc);
    if (scripted < 0 || scripted > int(MaxChoices)) return false;
    const unsigned count = unsigned(std::max(1, scripted));
    uint8_t *base = eventvote::data();
    memcpy(hs.raw_cyoa, base, RawCyoaBytes);
    hs.vars = save_forth_vars();
    hs.initiator_seat = initiator_seat;
    hs.initiator_char = initiator_char;

    const char *first = (const char*)base + 0x1404;
    bool all_null = true;
    for (unsigned i = 0; i < count; i++) {
        void *xt = nullptr;
        if (scripted > 0) memcpy(&xt, base + 0x1404 + i * 0x70 + 0x68, sizeof(xt));
        hs.has_handler[i] = xt != nullptr;
        if (xt) all_null = false;
    }
    meta.count = uint8_t(count);
    meta.terminal = (count == 1 && all_null);

    Open o{};
    o.epoch = meta.epoch;
    o.session = meta.session;
    o.rev = meta.rev;
    o.npc_id = meta.npc_id;
    o.npc_gen = meta.npc_gen;
    o.count = uint8_t(count);
    o.flags = meta.terminal ? FlagTerminal : 0;
    eventvote::clean(o.title, sizeof(o.title), (const char*)base, 40);

    char body_clean[5000]{};
    eventvote::clean(body_clean, sizeof(body_clean), (const char*)base + 0x5c, 4999);
    journal::standalone_story(body_clean);
    const size_t bytes = strlen(body_clean);
    o.lines = uint8_t(std::min<size_t>(MaxLines, (bytes + TextChunk - 1) / TextChunk));
    hs.open = o;

    for (unsigned i = 0; i < unsigned(o.lines) + count; i++) {
        Text t{}; t.session = o.session; t.rev = o.rev; t.index = uint8_t(i);
        if (i < o.lines) {
            const size_t off = i * TextChunk;
            const size_t len = off < bytes ? std::min<size_t>(TextChunk, bytes - off) : 0;
            if (len) memcpy(t.text, body_clean + off, len);
            t.text[len] = 0;
        } else if (!scripted && !first[0]) {
            strcpy(t.text, "OK");
        } else {
            eventvote::clean(t.text, 80, first + (i - o.lines) * 0x70, 79);
        }
        hs.parts[i] = t;
    }
    hs.icon.session = o.session;
    hs.icon.rev = o.rev;
    hs.icon.icon = capture_sync_icon(o.session);
    return true;
}

static bool interaction_current(int seat,uint8_t *npc,uint8_t *hero){
    if(hold_since||seat<0||seat>3||!hero||!npc||!seats[seat].id||hero!=mission::survivor[seat]||
       npc[2]!=1||mission::seat_of(npc)>=0||hero[4]!=npc[4])return false;
    if(seat&&(peers[seat-1].input_barrier||peers[seat-1].peer_id!=seats[seat].id||
              peers[seat-1].session.phase!=drnet::Phase::Ready))return false;
    float dx=*(float*)(hero+0x2c)-*(float*)(npc+0x2c),dy=*(float*)(hero+0x30)-*(float*)(npc+0x30);
    return dx*dx+dy*dy<=32.f*32.f;
}
static bool interact_safe(int seat, uint8_t *npc, uint8_t *hero) {
    if (!hosting || !mission::active || !npc || !hero || seat < 0 || seat >= 4) return false;
    if (!is_safe_area() || npc[2] != 1 || mission::seat_of(npc) >= 0) return false;
    if(!interaction_current(seat,npc,hero))return true;
    const uint16_t npc_id = field(npc, 0);
    if (!npc_id || npc_id > mission::Capacity) return false;
    const uint32_t npc_gen = mission::life[npc_id] ? mission::life[npc_id] : 1;

    // 1. If this NPC already has a saved session, join this seat to its CURRENT page!
    int idx = table.find_by_npc(mission::epoch, npc_id, npc_gen);
    if (idx >= 0) {
        table.join_seat(seat, idx);
        send_slot_to_seat(seat, idx);
        npc_log("test: npc-safe join seat %d npc %u session %u rev %u title \"%s\"",
                seat, npc_id, table.slots[idx].session, table.slots[idx].rev, host_slots[idx].open.title);
        return true;
    }
    if (!*(void**)(npc + 0x94)) return false;

    // 2. First interaction: run native _thing_cyoa_interact headlessly without pausing the host world.
    const int p1_prev = (table.seat_slot[0] < MaxSessions && table.slots[table.seat_slot[0]].active)
        ? int(table.seat_slot[0]) : -1;
    const bool p1_was_modal = host_ui_open && eventvote::modal();
    if (p1_was_modal) { FN(0x4749f0, void, void)(); host_ui_open = false; }

    const ForthVars saved_vars = save_forth_vars();
    const int before_state = state();
    mission::with_owner(hero, [&] {
        FN(0x4555a0, void, uint8_t*, uint8_t*)(npc, hero);
        return 0;
    });
    const bool opened_cyoa = (state() == 0x4d1354 || state() == 0x4d1344);
    if (!opened_cyoa) {
        restore_forth_vars(saved_vars);
        if (p1_prev >= 0 && p1_was_modal) display_host_slot(p1_prev, true);
        return before_state != state();
    }

    idx = table.allocate(mission::epoch, npc_id, npc_gen);
    bool ok = idx >= 0 && capture_current_cyoa_into(idx, seat, *(const int*)(hero + 0x148));
    // Immediately pop native modal so the host simulation stays unpaused.
    FN(0x4749f0, void, void)();
    restore_forth_vars(saved_vars);

    if (!ok) {
        if (idx >= 0) table.finish_session(idx);
        if (p1_prev >= 0 && p1_was_modal) display_host_slot(p1_prev, true);
        return true;
    }
    table.join_seat(seat, idx);
    npc_log("test: npc-safe open seat %d npc %u session %u rev %u choices %u title \"%s\"",
            seat, npc_id, table.slots[idx].session, table.slots[idx].rev, table.slots[idx].count,
            host_slots[idx].open.title);

    if (seat == 0) {
        display_host_slot(idx, false);
    } else {
        if (p1_prev >= 0 && p1_was_modal) display_host_slot(p1_prev, true);
        send_slot_to_seat(seat, idx);
    }
    return true;
}

static void handle_leave(int seat) {
    if (!hosting || seat < 0 || seat >= 4) return;
    const uint8_t prev = table.seat_slot[seat];
#if defined(DRTC_ROAD_BENCH) && !defined(DRTC_PRODUCTION_BUILD)
    const uint32_t previous_session = prev < MaxSessions ? table.slots[prev].session : 0;
#endif
    if (table.leave_seat(seat)) {
#if defined(DRTC_ROAD_BENCH) && !defined(DRTC_PRODUCTION_BUILD)
        npc_log("test: npc-safe left seat %d session %u",seat,previous_session);
#endif
        if (seat == 0 && host_ui_open) { close_local_modal(); host_ui_open = false; }
        npc_log("test: npc-safe leave seat %d slot %u kept %d",
                seat, prev, prev < MaxSessions && table.slots[prev].active ? 1 : 0);
    }
}

static void handle_pick(int seat, uint32_t session_id, uint32_t rev, uint8_t choice) {
    if (!hosting || hold_since || !mission::active || !is_safe_area()) return;
    const int idx = table.validate_pick(seat, mission::epoch, session_id, rev, choice);
    if (idx < 0) return;

    auto &meta = table.slots[idx];
    auto &hs = host_slots[idx];
    uint8_t *npc = mission::thing(meta.npc_id);
    if (!npc || field(npc, 0) != meta.npc_id || (mission::life[meta.npc_id] ? mission::life[meta.npc_id] : 1u) != meta.npc_gen) {
        send_close_to_mask(table.finish_session(idx), session_id);
        return;
    }

    // No handler on this choice:
    // - On a multi-choice screen ("No thanks" / "Leave her be"), close ONLY this player's view.
    // - On a single-button terminal page ("[OK]"), finish the session for everyone.
    if (!hs.has_handler[choice]) {
        if (meta.terminal || meta.count <= 1) {
            npc_log("test: npc-safe finish seat %d session %u rev %u choice %u", seat, session_id, rev, choice);
            send_close_to_mask(table.finish_session(idx), session_id);
        } else {
            handle_leave(seat);
            if (seat >= 1 && seat < 4) send_close_to_mask(uint8_t(1u << seat), session_id);
        }
        return;
    }

    uint8_t *picker = mission::survivor[seat];
    if (!interaction_current(seat,npc,picker)) { handle_leave(seat); return; }

    // Execute the Forth choice handler headlessly with the NPC's saved CYOA snapshot + Forth vars restored.
    const int p1_prev = (table.seat_slot[0] < MaxSessions && table.slots[table.seat_slot[0]].active)
        ? int(table.seat_slot[0]) : -1;
    const bool p1_was_modal = host_ui_open && eventvote::modal();
    if (p1_was_modal) { FN(0x4749f0, void, void)(); host_ui_open = false; }

    const ForthVars outer_vars = save_forth_vars();
    uint8_t *base = eventvote::data();
    memcpy(base, hs.raw_cyoa, RawCyoaBytes);
    eventvote::num(0x179c) = int(choice);
    eventvote::num(0x17a4) = int(choice);
    eventvote::num(0x17a0) = 0;
    restore_forth_vars(hs.vars);

    // Link picker <-> NPC so `interactee` and `nearest` resolve to this NPC inside the choice handler.
    *(uint16_t*)(picker + 0x52) = meta.npc_id;
    *(uint16_t*)(npc + 0x52) = field(picker, 0);

    void *xt = nullptr;
    memcpy(&xt, hs.raw_cyoa + 0x1404 + choice * 0x70 + 0x68, sizeof(xt));
    journal::begin_outcome(hs.open.title);
    const int prev_room = FN(0x47d2e0, int, int)(picker[4]);
    mission::with_owner(picker, [&] {
        FN(0x48fa50, void, void*)(xt);
        return 0;
    });
    FN(0x47d2e0, int, int)(prev_room);

    journal::finish_outcome();

    // If the choice ended the mission (e.g. trade-flee -> quitmission), close all safe NPC sessions immediately.
    if (*(const uint8_t*)0x9e20e4 != 1) {
        for (unsigned i = 0; i < MaxSessions; i++) {
            if (table.slots[i].active) {
                const uint32_t sid = table.slots[i].session;
                send_close_to_mask(table.finish_session(int(i)), sid);
            }
        }
        return;
    }

    const bool opened_next = (state() == 0x4d1354 || state() == 0x4d1344);
    if (opened_next) {
        if (!++meta.rev) ++meta.rev;
        const bool ok = capture_current_cyoa_into(idx, seat, *(const int*)(picker + 0x148));
        FN(0x4749f0, void, void)();
        restore_forth_vars(outer_vars);
        if (!ok) {
            send_close_to_mask(table.finish_session(idx), session_id);
        } else {
            npc_log("test: npc-safe advance seat %d npc %u session %u rev %u choices %u viewers %u title \"%s\"",
                    seat, meta.npc_id, meta.session, meta.rev, meta.count, meta.viewers, hs.open.title);
            for (int s = 0; s < 4; s++) {
                if (meta.viewers & (1u << s)) send_slot_to_seat(s, idx);
            }
        }
    } else {
        restore_forth_vars(outer_vars);
        npc_log("test: npc-safe ended seat %d session %u choice %u", seat, session_id, choice);
        send_close_to_mask(table.finish_session(idx), session_id);
    }

    // Restore P1's screen if P1 was viewing a DIFFERENT NPC session.
    if (p1_prev >= 0 && p1_prev != idx && p1_was_modal && table.seat_slot[0] == uint8_t(p1_prev)) {
        display_host_slot(p1_prev, true);
    }
}

static void on_disconnect(int seat) {
    if (!hosting || seat < 1 || seat >= 4) return;
    handle_leave(seat);
}

static bool escape_key() {
    if (host_viewing()) {
        handle_leave(0);
        return true;
    }
    if (guest_viewing()) {
        Action a{local_open.epoch, local_open.session, local_open.rev, Leave, 0};
        send_packet(peers[0], Type::NpcAction, &a, sizeof(a));
        clear_guest_ui();
        return true;
    }
    return false;
}

// Called from mission::vote_buttons right after native button polling.
static void capture() {
    if (!local_viewing() || !eventvote::modal() || !eventvote::num(0x17a0)) return;
    const int choice = eventvote::num(0x179c);
    eventvote::num(0x17a0) = 0;
    // Re-enable choice buttons while awaiting update.
    for (int i = 0; i < *(int*)0x6ca2e0; i++) {
        auto b = btn(i);
        if (*(uintptr_t*)(b + 0xe4) == 0x4329e0) b[0xbe] = 0;
    }
    if (hosting) {
        const uint8_t slot = table.seat_slot[0];
        if (slot < MaxSessions && table.slots[slot].active && choice >= 0 && choice < int(table.slots[slot].count)) {
            handle_pick(0, table.slots[slot].session, table.slots[slot].rev, uint8_t(choice));
        }
    } else if (!choice_sent && !staging.open.session && choice >= 0 && choice < int(local_open.count)) {
        Action a{local_open.epoch, local_open.session, local_open.rev, Pick, uint8_t(choice)};
        choice_sent=send_packet(peers[0], Type::NpcAction, &a, sizeof(a));
        npc_log("test: npc-safe guest-pick session %u rev %u choice %d", local_open.session, local_open.rev, choice);
    }
}

static void tick() {
    if (!lobby_id || run_ending) return;
    if (!hosting) {
        if (local_displayed && !eventvote::modal()) {
            // Native modal closed externally (e.g. Esc or mission exit): inform host and clear.
            Action a{local_open.epoch, local_open.session, local_open.rev, Leave, 0};
            if (peers[0].connection && peers[0].session.phase == drnet::Phase::Ready)
                send_packet(peers[0], Type::NpcAction, &a, sizeof(a));
            clear_guest_ui();
        }
#if defined(DRTC_MISSION_QA) && !defined(DRTC_PRODUCTION_BUILD)
        // Tests only: DRTC_TEST_NPC_CLICK=<choice>[:leave] picks <choice> once on rev==1, and if ":leave" is set,
        // sends Leave (Esc) after rev>=2 has been displayed for 1.5s so latecomer retention can be verified.
        if (static const char *tc = getenv("DRTC_TEST_NPC_CLICK"); tc && guest_viewing()) {
            static uint32_t clicked_session = 0;
            static uint32_t left_session = 0;
            static uint64_t rev2_at = 0;
            if (local_open.rev == 1 && clicked_session != local_open.session) {
#ifdef DRTC_ROAD_BENCH
                // Give the host two snapshots while both menus are visible.
                if (getenv("DRTC_FAKE_STEAM") && strstr(tc, ":hold")) {
                    static uint32_t held_session = 0;
                    static uint64_t held_since = 0;
                    if (held_session != local_open.session) {
                        held_session = local_open.session;
                        held_since = GetTickCount64();
                    }
                    if (GetTickCount64()-held_since < 3000) return;
                }
#endif
                clicked_session = local_open.session;
                rev2_at = 0;
                const int c = std::clamp(atoi(tc), 0, int(local_open.count) - 1);
                Action a{local_open.epoch, local_open.session, local_open.rev, Pick, uint8_t(c)};
                send_packet(peers[0], Type::NpcAction, &a, sizeof(a));
                npc_log("test: npc-safe auto-pick session %u rev %u choice %d", local_open.session, local_open.rev, c);
            } else if (local_open.rev >= 2 && strstr(tc, ":leave") && left_session != local_open.session) {
                const uint64_t now = GetTickCount64();
                if (!rev2_at) rev2_at = now;
                else if (now - rev2_at >= 1500) {
                    left_session = local_open.session;
                    npc_log("test: npc-safe auto-leave session %u rev %u", local_open.session, local_open.rev);
                    escape_key();
                }
            }
        }
#endif
        return;
    }
    if (!mission::active) {
        if (host_ui_open || table.seat_viewing(0) || table.seat_viewing(1) || table.seat_viewing(2) || table.seat_viewing(3))
            reset();
        return;
    }
    // If host modal closed externally while viewing, detach P1 cleanly.
    if (host_ui_open && !eventvote::modal()) {
        host_ui_open = false;
        table.leave_seat(0);
    }
    // If the area stopped being safe (e.g. zombies spawned), close all safe NPC sessions.
    const bool safe = is_safe_area();
    for (unsigned i = 0; i < MaxSessions; i++) {
        const auto &s = table.slots[i];
        if (!s.active) continue;
        uint8_t *npc = mission::thing(s.npc_id);
        const bool alive = safe && s.epoch == mission::epoch && npc && field(npc, 0) == s.npc_id &&
            npc[2] == 1 && (mission::life[s.npc_id] ? mission::life[s.npc_id] : 1u) == s.npc_gen;
        if (!alive) {
            const uint32_t sid = s.session;
            send_close_to_mask(table.finish_session(int(i)), sid);
        }
    }
    // Detach any disconnected or dead guest seat.
    for (int seat = 1; seat < 4; seat++) {
        if (!table.seat_viewing(seat)) continue;
        if (!seats[seat].id || peers[seat - 1].session.phase != drnet::Phase::Ready || !mission::survivor[seat])
            handle_leave(seat);
    }
    // Allow P1 to re-open a saved safe-area session on an NPC whose .cyoa! was cleared by clear-cyoa (e.g. waiting on [OK]).
    if (safe && !host_viewing() && !mission::panel::opened && !vote_showing() && state() == 0x4d1400 && mission::survivor[0]) {
        uint8_t *p1 = mission::survivor[0];
        const uint32_t cur_btn = *(const uint32_t*)(p1 + 0x260), prev_btn = *(const uint32_t*)(p1 + 0x264);
        if ((cur_btn & ~prev_btn) & 4u) {
            if (auto *target = mission::dialogue_target(p1)) {
                const uint16_t id = field(target, 0);
                const uint32_t gen = mission::life[id] ? mission::life[id] : 1u;
                if (has_session(mission::epoch, id, gen)) interact_safe(0, target, p1);
            }
        }
    }
}

static bool receive(Peer &peer, const drnet::Packet &p) {
    if (!game_mode || !mission::installed) return false;
    if (p.type == Type::NpcAction) {
        if (!hosting) return false;
        const auto a = mission_value<Action>(p);
        if (!valid_action(a)) return false;
        const int seat = 1 + int(&peer - peers);
        if (seat < 1 || seat >= 4 || !mission::active || a.epoch != mission::epoch) return true;
        if (a.kind == Leave) {
            if (table.seat_slot[seat] < MaxSessions && table.slots[table.seat_slot[seat]].session == a.session)
                handle_leave(seat);
            return true;
        }
        handle_pick(seat, a.session, a.rev, a.choice);
        return true;
    }
    if (hosting || !party_active || (!guest_on_road && !town_session)) return false;
    if (p.type == Type::NpcClose) {
        const auto c = mission_value<Close>(p);
        if (!valid_close(c)) return false;
        if(c.epoch==local_open.epoch&&(!c.session||c.session==local_open.session))clear_guest_ui();
        else if(c.epoch==staging.open.epoch&&(!c.session||c.session==staging.open.session))staging={};
        return true;
    }
    if(p.type==Type::NpcOpen){
        const auto o=mission_value<Open>(p);
        if(!valid_open(o))return false;
        const auto ep=mission::replica.shown.header.epoch;
        if(ep&&o.epoch!=ep)return true;
        if(local_open.epoch==o.epoch&&local_open.session==o.session&&local_open.rev>o.rev)return true;
        return staging.begin(o);
    }
    if(p.type==Type::NpcText){
        const auto t=mission_value<Text>(p);
        if(!valid_text(t))return false;
        if(!staging.matches(t.session,t.rev))return true;
        if(!staging.append(t))return false;
    }else if(p.type==Type::NpcIcon){
        const auto i=mission_value<Icon>(p);
        const unsigned limit=unsigned(mission::sprites());
        if(!valid_icon(i,limit))return false;
        if(i.icon.kind==drvote::PetIcon&&!mission::pet_valid(i.icon.upper,i.icon.visual))return false;
        if(i.icon.kind==drvote::CharacterIcon&&!engine_valid(i.icon.look))return false;
        if(!staging.matches(i.session,i.rev))return true;
        if(!staging.attach(i,limit))return false;
    }else return false;
    if(staging.ready()){
        local_open=staging.open;
        display_page(local_open,staging.body,staging.labels,staging.picture.icon,false);
        local_displayed=true;choice_sent=false;
        npc_log("test: npc-safe guest-show session %u rev %u choices %u",
                local_open.session,local_open.rev,local_open.count);
        staging.open={};
    }
    return true;
}

#if defined(DRTC_ROAD_BENCH) && !defined(DRTC_PRODUCTION_BUILD)
static bool bench_cmd(const char *cmd) {
    if (!hosting) return true;
    if (!strncmp(cmd, "!npc-state", 10)) {
        const uint8_t p1s = table.seat_slot[0], p2s = table.seat_slot[1];
        const uint32_t p1_rev = (p1s < MaxSessions && table.slots[p1s].active) ? table.slots[p1s].rev : 0;
        const uint32_t p2_rev = (p2s < MaxSessions && table.slots[p2s].active) ? table.slots[p2s].rev : 0;
        const char *p1_title = (p1s < MaxSessions && table.slots[p1s].active) ? host_slots[p1s].open.title : "";
        const float p2x = mission::survivor[1] ? *(const float*)(mission::survivor[1] + 0x2c) : 0.f;
        const float p2y = mission::survivor[1] ? *(const float*)(mission::survivor[1] + 0x30) : 0.f;
        char buf[280];
        snprintf(buf, sizeof(buf),
                 "test: npc-state safe=%d start_mode=%d zombies=%d host_view=%d vote=%d state=0x%x sim_tick=%u frame=%u p2=(%.0f,%.0f) p1_rev=%u p2_rev=%u p1_title=\"%s\"",
                 is_safe_area() ? 1 : 0, *(const int*)0x9dfbe8, any_living_zombie() ? 1 : 0,
                 host_viewing() ? 1 : 0, vote_showing() ? 1 : 0, state(), *(const uint32_t*)0x7cba40,
                 mission::frame, p2x, p2y, p1_rev, p2_rev, p1_title);
        log_line(buf);
        npc_log("test: npc-sample host=%u guest=%u visible=%d safe=%d vote=%d tick=%u",
                p1_rev ? table.slots[p1s].session : 0, p2_rev ? table.slots[p2s].session : 0,
                int(host_viewing() && eventvote::modal()),int(is_safe_area()),int(vote_showing()),
                *(const uint32_t*)0x7cba40);
        return true;
    }
    if (!strncmp(cmd, "!npc-talk", 9)) {
        int seat = 0, pick_idx = 0;
        sscanf(cmd + 9, "%d %d", &seat, &pick_idx);
        if (seat < 0 || seat >= 4 || !mission::survivor[seat]) return true;
        uint8_t *hero = mission::survivor[seat];
        uint8_t *found = nullptr;
        int seen = 0;
        for (int id = 1; id <= mission::Capacity; id++) {
            uint8_t *t = mission::thing(id);
            if (field(t, 0) != id || t[2] != 1 || t[4]!=hero[4] || mission::seat_of(t) >= 0) continue;
            const uint32_t gen = mission::life[id] ? mission::life[id] : 1;
            if (!*(void**)(t + 0x94) && !has_session(mission::epoch, uint16_t(id), gen)) continue;
            if (pick_idx == -1 && town_session) { found=t;continue; } // last spawned test vendor
            if (seen++ == pick_idx) { found = t; break; }
        }
        if (!found) {
            npc_log("test: npc-talk no eligible npc found seat=%d index=%d",seat,pick_idx);
            return true;
        }
        // Move only within the current room. Match the world coordinates
        // checked by interaction_current, without bypassing range or ownership.
        const float x=*(const float*)(found + 0x2c);
        *(float*)(hero + 0x2c) = x + (x < 18.f ? 18.f : -18.f);
        *(float*)(hero + 0x30) = *(const float*)(found + 0x30);
        if(!interaction_current(seat,found,hero)){
            npc_log("test: npc-talk rejected before open seat=%d index=%d",seat,pick_idx);
            return true;
        }
        char buf[160];
        snprintf(buf, sizeof(buf), "test: npc-talk seat=%d npc=%u safe=%d", seat, unsigned(field(found, 0)), is_safe_area() ? 1 : 0);
        log_line(buf);
        mission::open_dialogue(found, hero);
        return true;
    }
    if (!strncmp(cmd, "!npc-pick", 9)) {
        int choice = 0;
        sscanf(cmd + 9, "%d", &choice);
        const uint8_t cur = table.seat_slot[0];
        if (cur < MaxSessions && table.slots[cur].active) {
            const auto &s = table.slots[cur];
            handle_pick(0, s.session, s.rev, uint8_t(std::clamp(choice, 0, int(s.count) - 1)));
        }
        return true;
    }
    if (!strcmp(cmd, "!npc-leave")) {
        escape_key();
        return true;
    }
    return false;
}
#endif
}
