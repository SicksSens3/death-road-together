// TEST ONLY (fake_steam). Steam's 32-bit callbacks use the MSVC virtual layout: compiled for MSVC, like
// the game's own invite callback (src/online/invite_callback.cpp), so the call reaches its Run(event).
struct Callback {
    virtual void Run(void *) = 0;
    virtual void Run(void *, bool, unsigned long long) = 0;
    virtual int GetCallbackSizeBytes() = 0;
};
extern "C" void fake_run_callback(void *callback, void *event) { static_cast<Callback *>(callback)->Run(event); }
