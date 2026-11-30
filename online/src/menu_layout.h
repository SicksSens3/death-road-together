/* Shared by the independent menu feature and online overlay on UVULA. */
#pragma once
#include <math.h>
#include "display_modes.h"

static int menu_scale_level=2; /* 70, 80, 90 (default), ... 130 percent */
static char menu_scale_file[MAX_PATH];
static const char *const menu_scale_labels[]={
    "UI TEXT SIZE: 70%","UI TEXT SIZE: 80%","UI TEXT SIZE: 90%","UI TEXT SIZE: 100%",
    "UI TEXT SIZE: 110%","UI TEXT SIZE: 120%","UI TEXT SIZE: 130%"
};
static void menu_scale_load(const char *folder,const char *name){
    if(menu_scale_file[0]||!folder||!*folder)return;
    snprintf(menu_scale_file,sizeof(menu_scale_file),"%s\\%s",folder,name);
    int legacy=(int)GetPrivateProfileIntA("Display","TextSize",1,menu_scale_file);
    int percent=(int)GetPrivateProfileIntA("Display","TextPercent",
        legacy>=0&&legacy<=4?80+legacy*10:90,menu_scale_file);
    if(percent>=70&&percent<=130&&percent%10==0)menu_scale_level=(percent-70)/10;
}
static uint8_t *menu_button(int i){return (uint8_t*)0x6ca300+0x150*i;}
static int menu_count(void){return *(int*)0x6ca2e0;}
static void menu_dimensions(uint8_t *b,float w,float h){
    FN(0x41ca70,void,void*,float)(b,w);
    FN(0x41caf0,void,void*,float)(b,h);
}
/* Native slider events maintain the handle, drag capture, and frame. Keep
   its internal range 0..100, then snap to the seven displayed positions. */
static int menu_slider_event(uint8_t *b,int event){
    static int value;
    value=(menu_scale_level*100+3)/6;
    *(int**)(b+0xe8)=&value;
    if(event==7){
        FN(0x474a80,void,const char*,int,int,void*)(menu_scale_labels[menu_scale_level],1,1,(void*)0xa3fb04);
        return 1;
    }
    int result=FN(0x47bca0,int,void*,int)(b,event);
    if(event>=1&&event<=3){
        int next=(value*6+50)/100;
        if(next>=0&&next<=6&&next!=menu_scale_level){
            char percent[8];snprintf(percent,sizeof(percent),"%d",70+10*next);
            if(WritePrivateProfileStringA("Display","TextPercent",percent,menu_scale_file))menu_scale_level=next;
        }
    }
    *(const char**)(b+0xc8)=menu_scale_labels[menu_scale_level];
    return result;
}
static uint8_t *menu_slider_find(void){
    for(int i=0;i<menu_count();i++){
        uint8_t *b=menu_button(i);
        if(*(uintptr_t*)(b+0xe4)==(uintptr_t)menu_slider_event)return b;
    }
    return NULL;
}
static uint8_t *menu_slider_add(void){
    if(menu_count()>=299)return NULL;
    uint8_t *b=FN(0x41cb70,uint8_t*,float,float,int,const char*,void*)(0,0,0,
        menu_scale_labels[menu_scale_level],(void*)menu_slider_event);
    *(int*)(b+8)=128;
    FN(0x41cb30,void,void*)(b);
    return b;
}

/* Native menus rebuild their button pool on navigation or window resize.
   Remember original widths to avoid accumulating insets each frame. */
typedef struct {float x,y,w,h,original_w,original_h;uintptr_t handler;int visible;} MenuBox;
static MenuBox menu_boxes[300];
static int menu_boxes_count=-1;
static void menu_button_gaps(void){
    int count=menu_count(),changed=count!=menu_boxes_count;
    if(count<0||count>300)return;
    for(int i=0;i<count;i++){
        uint8_t *b=menu_button(i);
        MenuBox *box=&menu_boxes[i];
        float x=*(float*)(b+16),y=*(float*)(b+20),w=*(float*)(b+32),h=*(float*)(b+36);
        uintptr_t handler=*(uintptr_t*)(b+0xe4);
        if(handler==0x487490){
            const char **caption=(const char**)(b+0xc8);
            int mode=*(int*)(b+4);
            if(*caption&&mode==1&&(!strcmp(*caption,"Fullscreen SOFT")||!strcmp(*caption,"Fullscreen Windowed")))
                *caption=DRTC_WINDOWED_FULLSCREEN;
            if(*caption&&mode==2&&!strcmp(*caption,"Fullscreen HARD"))*caption=DRTC_FULLSCREEN;
        }
        int visible=handler&&!b[0xbd]&&w>0&&h>0&&fabsf(*(float*)(b+24))<w;
        if(i>=menu_boxes_count||box->x!=x||box->y!=y||box->w!=w||box->h!=h||
           box->handler!=handler||box->visible!=visible){
            if(i>=menu_boxes_count||box->w!=w)box->original_w=w;
            if(i>=menu_boxes_count||box->h!=h)box->original_h=h;
            box->x=x;box->y=y;box->w=w;box->h=h;
            box->visible=visible;box->handler=handler;changed=1;
        }
    }
    if(!changed)return;
    menu_boxes_count=count;
    float trim[300]={0};
    float gap=fmaxf(3.f,4.f*(*(float*)0x4d14ac));
    for(int i=0;i<count;i++){
        MenuBox *a=&menu_boxes[i];if(!a->visible)continue;
        for(int j=i+1;j<count;j++){
            MenuBox *b=&menu_boxes[j];if(!b->visible)continue;
            if(fabsf(a->y-b->y)>.45f*fminf(a->original_h,b->original_h))continue;
            float distance=fabsf(a->x-b->x)-(a->original_w+b->original_w)*.5f;
            if(distance>=gap||distance < -gap)continue;
            trim[i]=fmaxf(trim[i],gap-distance);trim[j]=fmaxf(trim[j],gap-distance);
        }
    }
    for(int i=0;i<count;i++){
        MenuBox *box=&menu_boxes[i];if(!box->visible)continue;
        float w=box->original_w-fminf(trim[i],box->original_w*.25f),h=box->original_h;
        if(box->handler==0x487580||box->handler==0x487610)w=h=fminf(w,h);
        else if(fabsf(box->original_w-h)<1.f)h=w;
        if(w!=box->w||h!=box->h){
            menu_dimensions(menu_button(i),w,h);box->w=w;box->h=h;
        }
    }
}
