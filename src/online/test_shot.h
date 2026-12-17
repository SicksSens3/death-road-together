#pragma once
// Tests only (DRTC_TEST_SHOT=<path prefix>, DRTC_TEST_SHOT_EVERY=<seconds>): the game saves its own frame.
// The bench used to capture each copy's window from outside (PrintWindow), which gives a white picture whenever the
// window is covered: an OpenGL window has nothing to hand over then, and on one monitor the copies sit behind the
// owner's own windows. Instead, the game reads its back buffer just before it shows the frame (the SDL_GL_SwapWindow
// import, slot 0xa426b0) and writes <prefix>_t<seconds>.bmp, seconds counted from the first frame. It holds no names
// or Steam IDs beyond what the game shows. Does nothing unless DRTC_TEST_SHOT is set.
// DRTC_TEST_SHOT_MS=<ms> instead: a frame every <ms> milliseconds, written <prefix>_m<milliseconds>.bmp.
#include <windows.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <vector>

namespace testshot {
static void (__cdecl *original_swap)(void*);
static char prefix[MAX_PATH];
static uint64_t first_ms,next_ms,every_ms;static bool by_ms;
// A 24-bit bottom-up BMP: the row order glReadPixels gives, so the rows go out as read.
static bool write_bmp(const char *path,int w,int h,const uint8_t *bgr,int stride){
    // The bench stops each process at a deadline. Publish a frame only
    // after the complete pixel buffer and header have reached the file.
    char partial[MAX_PATH+64];
    int len=snprintf(partial,sizeof(partial),"%s.partial",path);
    if(len<1||size_t(len)>=sizeof(partial))return false;
    FILE *f=fopen(partial,"wb");if(!f)return false;
    const uint32_t image=uint32_t(stride)*uint32_t(h),size=54+image;
    uint8_t head[54]{};head[0]='B';head[1]='M';memcpy(head+2,&size,4);head[10]=54;head[14]=40;
    memcpy(head+18,&w,4);memcpy(head+22,&h,4);head[26]=1;head[28]=24;memcpy(head+34,&image,4);
    const bool ok=fwrite(head,1,54,f)==54&&fwrite(bgr,1,image,f)==image;
    if(fclose(f)!=0||!ok)return false;
    return MoveFileExA(partial,path,MOVEFILE_REPLACE_EXISTING)!=0;
}
static void save_frame(unsigned burst=0){
    HDC dc=wglGetCurrentDC();HWND window=dc?WindowFromDC(dc):nullptr;RECT r{};
    if(!window||!GetClientRect(window,&r))return;
    const int w=r.right-r.left,h=r.bottom-r.top;
    if(w<=0||h<=0||w>8192||h>8192)return;
    const int stride=(w*3+3)&~3;
    std::vector<uint8_t> pixels(size_t(stride)*size_t(h));
    GLint pack=4,buffer=GL_BACK;glGetIntegerv(GL_PACK_ALIGNMENT,&pack);
    glGetIntegerv(GL_READ_BUFFER,&buffer);
    glPixelStorei(GL_PACK_ALIGNMENT,4);glReadBuffer(GL_BACK);
    glReadPixels(0,0,w,h,0x80E0 /* GL_BGR */,GL_UNSIGNED_BYTE,pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT,pack);glReadBuffer(buffer);
    char path[MAX_PATH+32];
    const unsigned long long since=GetTickCount64()-first_ms;
#ifdef DRTC_ROAD_BENCH
    if(burst){
        // Keep every frame in the window. Average each block before
        // shrinking so a one-pixel pan cannot hide an entire grille.
        if(w<4||h<4)return;
        const int pitch=((w/4)*3+3)&~3;
        for(int y=0;y<h/4;y++){
            auto *row=pixels.data()+y*pitch;
            for(int x=0;x<w/4;x++){
                unsigned sum[3]={8,8,8};
                for(int dy=0;dy<4;dy++){
                    const auto *p=pixels.data()+(4*y+dy)*stride+12*x;
                    for(int c=0;c<3;c++)sum[c]+=p[c]+p[3+c]+p[6+c]+p[9+c];
                }
                for(int c=0;c<3;c++)row[3*x+c]=uint8_t(sum[c]>>4);
            }
            for(int i=(w/4)*3;i<pitch;i++)row[i]=0;
        }
        snprintf(path,sizeof(path),"%s_b%04u_%llu.bmp",prefix,burst,(unsigned long long)GetTickCount64());
        write_bmp(path,w/4,h/4,pixels.data(),pitch);
        return;
    }
#else
    (void)burst;
#endif
    if(by_ms)snprintf(path,sizeof(path),"%s_m%06llu.bmp",prefix,since);
    else snprintf(path,sizeof(path),"%s_t%llu.bmp",prefix,since/1000);
    write_bmp(path,w,h,pixels.data(),stride);
}
static void __cdecl swap(void *window){
    const uint64_t now=GetTickCount64();
    if(!first_ms){first_ms=now;next_ms=now+every_ms;}
#ifdef DRTC_ROAD_BENCH
    static const int from=[](){
        const auto *p=getenv("DRTC_TEST_BURST_MS");
        return p&&getenv("DRTC_FAKE_STEAM")?atoi(p):0;
    }();
    static unsigned frames=0;
    if(from>0&&from<=300000&&now-first_ms>=unsigned(from)&&now-first_ms<unsigned(from)+20000u&&frames<1250)
        save_frame(++frames);
    else
#endif
    if(now>=next_ms){next_ms+=every_ms;if(next_ms<=now)next_ms=now+every_ms;save_frame();}
    original_swap(window);
}
static void install(){
    const char *p=getenv("DRTC_TEST_SHOT");if(!p||!*p||strlen(p)>=sizeof(prefix))return;
    const char *e=getenv("DRTC_TEST_SHOT_EVERY");const int seconds=e?atoi(e):5;
    every_ms=uint64_t(seconds>0?seconds:5)*1000;
    if(const char *m=getenv("DRTC_TEST_SHOT_MS");m&&atoi(m)>=50){every_ms=uint64_t(atoi(m));by_ms=true;}
    snprintf(prefix,sizeof(prefix),"%s",p);
    auto *slot=reinterpret_cast<uintptr_t*>(0xa426b0); // prog.exe's import of SDL2.dll!SDL_GL_SwapWindow
    if(!*slot||*slot==uintptr_t(swap))return;
    DWORD previous;if(!VirtualProtect(slot,sizeof(*slot),PAGE_READWRITE,&previous))return;
    original_swap=reinterpret_cast<void(__cdecl*)(void*)>(*slot);*slot=uintptr_t(swap);
    DWORD ignored;VirtualProtect(slot,sizeof(*slot),previous,&ignored);
}
}
