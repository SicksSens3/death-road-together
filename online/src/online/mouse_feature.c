/* Use the installed feature's native checkbox, profile format, host aiming
   and render-only camera pan. The replica supplies its own projected view. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#define FN(a,r,...) ((r (__cdecl *)(__VA_ARGS__))(uintptr_t)(a))
#define PTR(p,o) (*(void **)((uint8_t *)(p)+(o)))
#define U16(p,o) (*(uint16_t *)((uint8_t *)(p)+(o)))
enum {H_MOUSE_OPTIONS_LAYOUT,H_MOUSE_FIND_TARGETS,H_MOUSE_HUMAN_AIMING,H_MOUSE_SHOOT_ANIM,H_MOUSE_RAID_RENDER,MouseHookCount};
static struct {void *original[MouseHookCount];} cfg;
static int mouse_focused=1;
static void log_line(const char *msg){OutputDebugStringA(msg);}
/* UVULA raid input and presentation. The stock player slots, combat commands
   and simulation camera still own movement, attack timing and room changes. */
static int mouse_aim_available,mouse_manual_aim,mouse_edge_scroll,mouse_aim_pointer,mouse_invert_weapon_wheel;
static int mouse_wheel_migration_done;
static char mouse_options_path[MAX_PATH];

static void mouse_options_load(const char *profile){
    if(snprintf(mouse_options_path,sizeof(mouse_options_path),
                "%s\\.madgarden\\DR2C\\dr-mouse-options.v1.data",profile)
       >=(int)sizeof(mouse_options_path)-4)return;
    mouse_aim_available=1;
    FILE *file=fopen(mouse_options_path,"rb");
    if(!file)return;
    int bits=fgetc(file);
    if(bits>=0&&bits<=15&&fgetc(file)==EOF){
        mouse_manual_aim=bits&1;
        mouse_edge_scroll=(bits>>1)&1;
        mouse_invert_weapon_wheel=(bits>>2)&1;
        mouse_wheel_migration_done=(bits>>3)&1;
    }
    fclose(file);
}

static int mouse_options_save(void){
    char temp[MAX_PATH];
    snprintf(temp,sizeof(temp),"%s.tmp",mouse_options_path);
    FILE *file=fopen(temp,"wb");
    if(!file)return 0;
    int flags=mouse_manual_aim|(mouse_edge_scroll<<1)|(mouse_invert_weapon_wheel<<2)|(mouse_wheel_migration_done<<3);
    int written=fputc(flags,file)!=EOF;
    int closed=fclose(file)==0;
    if(written&&closed&&MoveFileExA(temp,mouse_options_path,
                                   MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return 1;
    DeleteFileA(temp);
    return 0;
}

static int mouse_option_button(void *button,int event){
    int *value=PTR(button,0xe8);
    if(!value)return 0; // button_ex initializes before returning the new widget.
    int before=*value;
    int result=FN(0x47b590,int,void*,int)(button,event);
    if(event==3&&*value!=before&&!mouse_options_save()){
        *value=before;
        log_line("Could not save mouse preferences");
    }
    return result;
}

enum { WEAPON_PREVIOUS=11, WEAPON_NEXT=12 };
static int weapon_wheel_available;
static void wheel_options_layout(void){

    uint8_t *deadzone=NULL,*up=NULL,*left=NULL;
    int first=-1;
    int count=FN(0x41d090,int,void)();
    for(int i=0;i<count;i++){
        uint8_t *button=FN(0x41c570,void*,int)(i);
        uintptr_t callback=(uintptr_t)PTR(button,0xe4);
        if(callback==0x47bca0)deadzone=button;
        if(callback==0x48bc60&&*(uint32_t*)(button+4)==0){
            if(*(uint32_t*)(button+0xfc)==1){up=button;first=i-1;}
            if(*(uint32_t*)(button+0xfc)==3)left=button;
        }
    }
    if(!deadzone||!up||!left||first<0)return;
    float columns=*(float *)0x6ca2dc,rows=*(float *)0x6ca2d8;
    float step=*(float *)(left+0x14)-*(float *)(up+0x14);
    if(step<=0.f)return;
    const float scale=9.f/11.f;
    float top=*(float *)(up+0x14)-step*.5f;
    for(int i=first;i<count;i++){
        uint8_t *button=FN(0x41c570,void*,int)(i);
        float row=(*(float *)(button+0x14)-top)/step-.5f;
        if(button==deadzone)row=8.f;
        else if(row>6.5f)row+=2.f;
        *(float *)(button+0x14)=top+(row+.5f)*step*scale;
        FN(0x41caf0,void,void*,float)(button,*(float *)(button+0x24)*scale);
    }
    FN(0x41c7f0,void,float,float)(6.f,11.f);
    typedef void (__attribute__((regparm(2))) *Keymap)(const char*,int,float,float);
    ((Keymap)0x48b780)("Prev Weapon",WEAPON_PREVIOUS,0.f,5.f);
    ((Keymap)0x48b780)("Next Weapon",WEAPON_NEXT,3.f,5.f);
    FN(0x41c7f0,void,float,float)(2.f,11.f);
    const char *labels[]={"Manual Aim","Edge Scrolling","Invert Weapon Wheel"};
    int *values[]={&mouse_manual_aim,&mouse_edge_scroll,&mouse_invert_weapon_wheel};
    for(int i=0;i<3;i++){
        uint8_t *button=FN(0x41cb70,void*,float,float,int,const char*,void*)
            (i==2?.5f:(float)i,i==2?6.f:7.f,0,labels[i],mouse_option_button);
        if(!button)continue;
        PTR(button,0xe8)=values[i];
        FN(0x41cb30,void,void*)(button);
    }
    FN(0x41c7f0,void,float,float)(columns,rows);
}

static void mouse_options_layout(void){
    FN(cfg.original[H_MOUSE_OPTIONS_LAYOUT],void,void)();
    if(!mouse_aim_available||*(int *)0x87b174!=0)return;

    if(weapon_wheel_available){wheel_options_layout();return;}
    uint8_t *deadzone=NULL;
    int count=FN(0x41d090,int,void)();
    for(int i=0;i<count;i++){
        uint8_t *button=FN(0x41c570,void*,int)(i);
        if((uintptr_t)PTR(button,0xe4)==0x47bca0){deadzone=button;break;}
    }
    if(!deadzone||count>297)return;
    float columns=*(float *)0x6ca2dc,rows=*(float *)0x6ca2d8;
    FN(0x41c7f0,void,float,float)(2.f,9.f);
    const char *labels[]={"Manual Aim","Edge Scrolling"};
    int *values[]={&mouse_manual_aim,&mouse_edge_scroll};
    for(int i=0;i<2;i++){
        uint8_t *button=FN(0x41cb70,void*,float,float,int,const char*,void*)((float)i,5.f,0,labels[i],mouse_option_button);
        PTR(button,0xe8)=values[i];FN(0x41cb30,void,void*)(button);
        if(!i)*(float*)(deadzone+20)+=*(float*)(deadzone+20)-*(float*)(button+20);
    }
    FN(0x41c7f0,void,float,float)(columns,rows);
}

typedef struct {float x,y;} MousePoint;
typedef struct {float width,height,scale,x,y;} MouseViewport;
static MousePoint mouse_pan,mouse_rendered_pan;
static int mouse_pan_room=-1;
static DWORD mouse_pan_time;
static float mouse_pan_width,mouse_pan_height;

static void mouse_reset_pan(void){
    mouse_pan_room=-1;
    mouse_pan=mouse_rendered_pan=(MousePoint){0};
}

static int mouse_raid_active(void){
    return mouse_aim_available&&mouse_focused&&
        FN(0x4069e0,void*,void)()==(void *)0x4d1400&&
        FN(0x4051b0,int,void)()&&!FN(0x477a30,int,void)()&&
        !*(int *)0x7cc308&&!*(int *)0x7cc304&&!*(int *)0x86ca68;
}

static MouseViewport mouse_viewport(void){
    /* _mouse_state is already transformed by the native window/letterbox
       mapping, in the same units as mad_w, mad_h and cursor_draw. */
    return (MouseViewport){
        FN(0x404e00,float,void)(),FN(0x404e20,float,void)(),*(float *)0x4d14ac,
        (float)*(int *)0x9525a0,(float)*(int *)0x9525a4
    };
}

static int mouse_pointer_in_view(const MouseViewport *view){
    return mouse_aim_pointer&&view->scale>0&&view->width>0&&view->height>0&&
        view->x>=0&&view->x<view->width&&view->y>=0&&view->y<view->height;
}

static int mouse_raid_pointer(const MouseViewport *view){
    return mouse_pointer_in_view(view)&&!FN(0x431460,void*,float,float)(view->x/view->scale,view->y/view->scale);
}

static MousePoint mouse_aim_delta(const MouseViewport *view,MousePoint camera,MousePoint actor){
    /* The native raid renderer and pointer both use Y increasing down. */
    return (MousePoint){
        camera.x-actor.x+(view->x-view->width*.5f)/view->scale,
        camera.y-actor.y+(view->y-view->height*.5f)/view->scale
    };
}

static int mouse_player_in_room(const uint8_t *actor,int room){
    return actor&&U16(actor,0)&&actor[2]&&actor[4]==room&&!U16(actor,0x54)&&
        FN(0x45c800,int,const void*)(actor)>0;
}

static int mouse_raid_angle(const uint8_t *actor,float *angle){
    if(!mouse_manual_aim||!mouse_aim_pointer||!actor||
       actor!=FN(0x45bdf0,void*,int)(0)||!mouse_raid_active()||
       !mouse_player_in_room(actor,*(int *)0x9d6294))return 0;
    MouseViewport view=mouse_viewport();
    if(!mouse_raid_pointer(&view))return 0;
    MousePoint camera=*(MousePoint *)0xa10340;
    if(mouse_pan_room==actor[4]&&mouse_pan_width==view.width&&mouse_pan_height==view.height){
        camera.x+=mouse_rendered_pan.x;
        camera.y+=mouse_rendered_pan.y;
    }
    MousePoint delta=mouse_aim_delta(&view,camera,*(const MousePoint *)(actor+0x2c));
    *angle=delta.x*delta.x+delta.y*delta.y>=4.f?
        FN(0x41d4e0,float,float,float)(delta.x,delta.y):*(const float *)(actor+0x164);
    return 1;
}

static void mouse_face(uint8_t *actor,float angle){
    int ranged=FN(0x460890,int,void*)(actor);
    float swing_angle=*(float *)(actor+0x15c);
    *(float *)(actor+0x158)=angle;
    *(float *)(actor+0x160)=angle;
    *(float *)(actor+0x164)=angle;
    *(float *)(actor+0x168)=angle;
    FN(0x461d40,void,void*)(actor);
    if(ranged)*(float *)(actor+0x15c)=angle;
    else if(U16(actor,0x258))*(float *)(actor+0x15c)=swing_angle;
}

typedef int (__attribute__((regparm(1))) *MouseTargetSearch)(uint8_t *);
static float mouse_clamp(float value,float low,float high){
    return fminf(fmaxf(value,low),high);
}

static float mouse_edge_amount(float position,float length){
    const float edge=length*.15f;
    return mouse_clamp((position-edge)/edge,-1.f,0.f)+
           mouse_clamp((position-(length-edge))/edge,0.f,1.f);
}

static void mouse_raid_render(void){
    void (*original)(void)=FN(cfg.original[H_MOUSE_RAID_RENDER],void,void);
    const uint8_t *actor=FN(0x45bdf0,void*,int)(0);
    int room=*(int *)0x9d6294;
    if(!mouse_edge_scroll||!mouse_raid_active()||!mouse_player_in_room(actor,room)){
        mouse_reset_pan();
        original();
        return;
    }

    MouseViewport view=mouse_viewport();
    DWORD now=GetTickCount();
    if(mouse_pan_room!=room||mouse_pan_width!=view.width||mouse_pan_height!=view.height){
        mouse_pan=(MousePoint){0};
        mouse_pan_room=room;
        mouse_pan_time=now;
        mouse_pan_width=view.width;
        mouse_pan_height=view.height;
    }
    MousePoint goal={0};
    if(mouse_pointer_in_view(&view)){
        goal.x=32.f*mouse_edge_amount(view.x,view.width);
        goal.y=32.f*mouse_edge_amount(view.y,view.height);
    }
    float ease=1.f-expf(-fminf((float)(now-mouse_pan_time),64.f)/85.f);
    mouse_pan_time=now;
    mouse_pan.x+=(goal.x-mouse_pan.x)*ease;
    mouse_pan.y+=(goal.y-mouse_pan.y)*ease;
    if(fabsf(mouse_pan.x)<.05f)mouse_pan.x=0.f;
    if(fabsf(mouse_pan.y)<.05f)mouse_pan.y=0.f;

    MousePoint *camera=(MousePoint *)0xa10340;
    MousePoint stock=*camera;
    mouse_rendered_pan=mouse_pan;
    camera->x+=mouse_rendered_pan.x;
    camera->y+=mouse_rendered_pan.y;
    original();
    *camera=stock;
}


/* -1 delegates to the host's local pointer. Zero keeps native auto-aim.
   A positive result is the direction authorized for this exact survivor. */
extern int dr_remote_mouse_angle(uint8_t *actor,float *angle);
static int online_angle(uint8_t *actor,float *angle){
    int remote=dr_remote_mouse_angle(actor,angle);
    return remote<0?mouse_raid_angle(actor,angle):remote;
}
__declspec(dllexport) int __cdecl dr_online_weapon_aim(const uint8_t *actor){
    float angle;
    return mouse_aim_available&&online_angle((uint8_t *)actor,&angle)>0;
}
static int __attribute__((regparm(1))) online_targets(uint8_t *actor){
    MouseTargetSearch original=(MouseTargetSearch)cfg.original[H_MOUSE_FIND_TARGETS];
    float angle;if(!online_angle(actor,&angle))return original(actor);
    U16(actor,0x1ec)=0;
    *(float *)(actor+0x158)=*(float *)(actor+0x168)=angle;
    int result=original(actor);
    U16(actor,0x1ec)=0;mouse_face(actor,angle);return result;
}
static void online_aiming(uint8_t *actor){
    float angle;
    if(online_angle(actor,&angle))mouse_face(actor,angle);
    else FN(cfg.original[H_MOUSE_HUMAN_AIMING],void,void*)(actor);
}
static int online_shoot(uint8_t *actor){
    float angle;
    if(online_angle(actor,&angle)){
        U16(actor,0x1ec)=0;
        *(float *)(actor+0x15c)=*(float *)(actor+0x164)=angle;
    }
    return FN(cfg.original[H_MOUSE_SHOOT_ANIM],int,void*)(actor);
}

/* r27+ installs these five adjacent dispatch slots in its executable image.
   Rebind after a Deathforth restart, which restores the feature dispatch. */
int dr_install_mouse(const char *game,const char *profile){
    char path[MAX_PATH];
    if(!profile||snprintf(path,sizeof(path),"%s\\deathforth\\mods\\modular.df",game)>=(int)sizeof(path))return 0;
    if(GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES){
        if(snprintf(path,sizeof(path),"%s\\deathforth\\mods\\features\\mouse-bindings.df",game)>=(int)sizeof(path)||
           GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES)return 0;
    }
    const uintptr_t sites[]={0x48b820,0x462a30,0x461e30,0x4bf6a0,0x44c041};
    void *hooks[]={mouse_options_layout,online_targets,online_aiming,online_shoot,mouse_raid_render};
    uint8_t *base=(uint8_t*)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *pe=(void*)(base+((IMAGE_DOS_HEADER*)base)->e_lfanew);
    uintptr_t end=(uintptr_t)base+pe->OptionalHeader.SizeOfImage;
    void **first=NULL;
    for(int i=0;i<MouseHookCount;i++){
        uint8_t *site=(uint8_t*)sites[i];
        if(*site!=(i==H_MOUSE_RAID_RENDER?0xe8:0xe9))return 0;
        uint8_t *jump=site+5+*(int32_t*)(site+1);
        if((uintptr_t)jump<(uintptr_t)base||(uintptr_t)jump>end-6||jump[0]!=0xff||jump[1]!=0x25)return 0;
        void **slot=*(void***)(jump+2);
        if((uintptr_t)slot<(uintptr_t)base||(uintptr_t)slot>end-sizeof(void*)||(i&&slot!=first+i))return 0;
        if(!i)first=slot;
        if(*slot==hooks[i])continue;
        if((uintptr_t)*slot<(uintptr_t)base||(uintptr_t)*slot>=end)return 0;
        cfg.original[i]=*slot;
    }
    // The r34 executable exposes a separate weapon-use dispatch entry (hook 34).
    uint8_t *site=(uint8_t*)0x4643b0;
    if(*site==0xe9){
        uint8_t *jump=site+5+*(int32_t*)(site+1);
        weapon_wheel_available=(uintptr_t)jump>=(uintptr_t)base&&(uintptr_t)jump<=end-6&&
            jump[0]==0xff&&jump[1]==0x25&&(uintptr_t)*(void***)(jump+2)==(uintptr_t)first+8*sizeof(void*);
    }
    if(!mouse_aim_available)mouse_options_load(profile);
    if(mouse_aim_available)memcpy(first,hooks,sizeof(hooks));
    return mouse_aim_available;
}

typedef struct {int mode,key;} Binding;
static Binding *binding_for(int command){return (Binding*)(0xa103d0+command*32);}
static int weapon_steps;
static uint8_t held[260],pressed[260];
int dr_wheel_available(void){return weapon_wheel_available;}
void dr_clear_mouse_buttons(void){
    memset(held,0,sizeof(held));memset(pressed,0,sizeof(pressed));weapon_steps=0;
}
// Every UVULA inventory has one, two, or three slots. Six steps wrap each.
static void add_steps(int64_t count){weapon_steps=(int)((weapon_steps+count)%6);}
int dr_take_weapon_steps(void){int steps=weapon_steps;weapon_steps=0;return steps;}
void dr_migrate_weapon_bindings(void){
    static int checked;
    if(checked||!weapon_wheel_available)return;
    checked=1;
    Binding *swap=binding_for(7),*prev=binding_for(WEAPON_PREVIOUS),*next=binding_for(WEAPON_NEXT);
    if(mouse_wheel_migration_done||swap[0].mode||swap[1].mode||
       !((swap[0].key==512&&swap[1].key==513)||(swap[0].key==513&&swap[1].key==512))||
       prev[0].key||prev[1].key||next[0].key||next[1].key)return;
    prev[0]=(Binding){0,512};next[0]=(Binding){0,513};
    swap[0]=swap[1]=(Binding){0,0};
    FN(0x474f20,void,void)();
    mouse_wheel_migration_done=1;mouse_options_save();
}
static int weapon_direction(int key){
    int dir=0;
    for(int command=WEAPON_PREVIOUS;command<=WEAPON_NEXT;command++){
        Binding *b=binding_for(command);
        if((!b[0].mode&&b[0].key==key)||(!b[1].mode&&b[1].key==key))
            dir+=command==WEAPON_NEXT?1:-1;
    }
    return dir;
}
void dr_poll_weapon_keys(void){
    if(!weapon_wheel_available||!mouse_focused)return;
    typedef int (__attribute__((regparm(3))) *Controls)(int,int,int);
    for(int cmd=WEAPON_PREVIOUS;cmd<=WEAPON_NEXT;cmd++){
        // SDL mouse events were counted independently. Poll other bound inputs.
        Binding *b=binding_for(cmd);int keys[]={b[0].key,b[1].key};
        for(int i=0;i<2;i++)if(!b[i].mode&&keys[i]>=256&&keys[i]<516)b[i].key=0;
        int pressed_now=((Controls)0x430990)(0,cmd,1);
        b[0].key=keys[0];b[1].key=keys[1];
        if(pressed_now)add_steps(cmd==WEAPON_NEXT?1:-1);
    }
}
void dr_mouse_event(const uint8_t *e,int replica,int local_raid){
    if(!mouse_aim_available)return;
    uint32_t type=*(const uint32_t*)e;
    if(type==0x200){
        if(e[12]==7||e[12]==11||e[12]==13){mouse_aim_pointer=0;dr_clear_mouse_buttons();}
        if(e[12]==13||e[12]==7)mouse_focused=0;
        if(e[12]==12)mouse_focused=1;
    }
    if(type<0x400||type>0x403||*(const uint32_t*)(e+12)==UINT32_MAX)return;
    if(type!=0x403)mouse_aim_pointer=1;
    if(type==0x402){held[e[16]]=0;return;}
    if(!mouse_focused)return;
    int playing=replica||(local_raid&&mouse_raid_active());
    if(type==0x401){
        if(playing&&weapon_wheel_available&&!held[e[16]])add_steps(weapon_direction(256+e[16]));
        if(playing)pressed[e[16]]=held[e[16]]=1;
    }
    if(type==0x403){
        int64_t x=*(const int32_t*)(e+16),y=*(const int32_t*)(e+20);
        if(*(const int*)(e+24)==1){x=-x;y=-y;}
        if(!x&&!y)return;
        int index=y>0?256:y<0?257:x<0?258:259;
        if(!playing){
            uint8_t *listener=*(uint8_t**)0x87b17c;
            if(weapon_wheel_available&&!mouse_wheel_migration_done&&y&&listener&&
               FN(0x4069e0,void*,void)()==(void*)0x4d153c&&*(int*)0x87b174==0&&*(int*)(listener+0xfc)==7){
                mouse_wheel_migration_done=1;mouse_options_save();
            }
            return;
        }
        if(replica)pressed[index]=1;
        if(weapon_wheel_available){
            int64_t count=y?llabs(y):1;
            if(y&&mouse_invert_weapon_wheel)count=-count;
            add_steps(count*weapon_direction(256+index));
        }
    }
}
int dr_replica_mouse_buttons(void){
    int result=0;const int commands[]={5,7,6};
    for(int i=0;i<3;i++)for(int slot=0;slot<2;slot++){
        const int *binding=(int*)(0xa103d0+commands[i]*32+slot*8);
        int key=binding[1]-256;
        if(!binding[0]&&key>0&&key<260&&(held[key]||pressed[key]))result|=1<<i;
    }
    memset(pressed,0,sizeof(pressed));return result;
}
int dr_local_mouse_raid(void){return mouse_raid_active();}
int dr_mouse_enabled(void){return mouse_aim_available;}
int dr_mouse_settings(void){return mouse_manual_aim|(mouse_edge_scroll<<1)|(weapon_wheel_available?mouse_invert_weapon_wheel<<2:0);}
int dr_pointer(float *x,float *y){
    MouseViewport v=mouse_viewport();
    if(!mouse_aim_available||!mouse_focused||!mouse_aim_pointer||v.x<0||v.y<0||v.x>=v.width||v.y>=v.height)return 0;
    *x=v.x;*y=v.y;return 1;
}
float dr_mouse_edge(float x,float width){return mouse_edge_amount(x,width);}

