// Steam's 32-bit Windows DLL consumes the MSVC virtual dispatch ABI.
extern "C" void dr_on_steam_invite(void *event);
struct Callback {
    virtual void Run(void *) = 0;
    virtual void Run(void *, bool, unsigned long long) = 0;
    virtual int GetCallbackSizeBytes() = 0;
    unsigned char flags;
    int callback;
};
struct LobbyInvite final : Callback {
    void Run(void *event) override { dr_on_steam_invite(event); }
    void Run(void *event, bool failed, unsigned long long) override { if (!failed) Run(event); }
    int GetCallbackSizeBytes() override { return 16; }
};
static_assert(sizeof(LobbyInvite)==12, "32-bit Steam callback size");
inline void *operator new(unsigned int, void *address) { return address; }
extern "C" void *dr_make_invite_callback() {
    alignas(LobbyInvite) static unsigned char storage[sizeof(LobbyInvite)];
    return new (storage) LobbyInvite{};
}

// Steam also reports Join Game while the executable is running.
extern "C" void dr_on_presence_invite(void *event);
struct PresenceInvite final : Callback {
    void Run(void *e) override { dr_on_presence_invite(e); }
    void Run(void *e,bool failed,unsigned long long) override {if(!failed)Run(e);}
    int GetCallbackSizeBytes() override {return 264;}
};
extern "C" void *dr_make_presence_callback(){
    alignas(PresenceInvite) static unsigned char storage[sizeof(PresenceInvite)];
    return new (storage) PresenceInvite{};
}
