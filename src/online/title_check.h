// Called only when the developer's disposable title test explicitly arms it.
static bool title_check_pending;
static void qa_arm_title(void*){title_check_pending=true;}
static int qa_town_phase;
static uint64_t qa_phase_started;
static void qa_title_result(bool valid,const char *message){
    char path[MAX_PATH];snprintf(path,sizeof(path),"%s\\%s",save_dir,valid?"online-title-passed.txt":"online-smoke-failed.txt");
    if(FILE *f=fopen(path,"w")){fputs(message,f);fclose(f);}
    qa_town_phase=0;
}
static bool qa_press_escape(){
    using Push=int(__cdecl*)(void*);
    auto push=resolve<Push>(GetModuleHandleA("SDL2.dll"),"SDL_PushEvent");
    if(!push)return false;
    alignas(8) uint8_t event[56]{};
    uint32_t type=0x300,scan=41,key=27;
    memcpy(event,&type,4);event[12]=1;memcpy(event+16,&scan,4);memcpy(event+20,&key,4);
    if(push(event)!=1)return false;
    type=0x301;memcpy(event,&type,4);event[12]=0;return push(event)==1;
}
static void qa_title_phase(int phase){
    qa_town_phase=phase;
    qa_phase_started=GetTickCount64();
}
static uint8_t *qa_title_button(const char *text){
    for(int i=0;i<*(int*)0x6ca2e0;i++){
        auto *button=btn(i);
        const char *label=*(const char**)(button+0xc8);
        if(label&&!strcmp(label,text))return button;
    }
    return nullptr;
}
static void qa_title_click(uint8_t *button){
    if(button&&*(void**)(button+0xe4))FN(*(void**)(button+0xe4),int,void*,int)(button,3);
}
namespace eventvote {static int &num(int offset);}
static bool qa_choice_ready(uint8_t *button){
    return button&&!button[0xbe]&&eventvote::num(0x13e8)>=eventvote::num(0x13ec);
}
static void qa_town_check(){
    if(!qa_town_phase)return;
    int current=state();auto age=GetTickCount64()-qa_phase_started;
    if(age>14000){
        auto *team=(int*)0x9e2250;
        char msg[640];int size=snprintf(msg,sizeof(msg),"Title/restart test timed out at phase %d, native state %x, setup %d, team %d/%d/%d/%d",qa_town_phase,current,run_setup.prepared,team[0],team[1],team[2],team[3]);
        for(int i=0;i<*(int*)0x6ca2e0&&i<24&&size<int(sizeof(msg))-60;i++){
            auto label=*(const char**)(btn(i)+0xc8);
            if(label)size+=snprintf(msg+size,sizeof(msg)-size," [%.48s]",label);
        }
        qa_title_result(false,msg);return;
    }
    if(age<220)return;
    bool mission=current==0x4d1400&&FN(0x45bdf0,void*,int)(0);
    switch(qa_town_phase){
    case 1: if(current==0x4d1354||current==0x4d1344){
        if(auto *button=qa_title_button("EDIT IN CHARACTER MAKER"))qa_title_click(button);
        if(edit_pending>=0||draft_seat==0)qa_title_phase(2);
    }else if(current==0x4d1270)qa_title_phase(2);
    break;
    case 2: if(current==0x4d1270&&draft_seat==0){
        const Character draft=describe(custom(1));
        const Character &pick=seats[0].character;
        if(strcmp(draft.name,pick.name)||strcmp(draft.perk,pick.perk)||strcmp(draft.trait,pick.trait)||
           memcmp(draft.parts,pick.parts,sizeof(pick.parts))){
            qa_title_result(false,"Character Maker did not load the picked survivor");break;
        }
        qa_title_phase(3);FN(0x4749f0,void,void)();
    }break;
    case 3: if(at_title()){qa_title_phase(4);enter_town();}break;
    case 4: if(mission){
        qa_title_phase(5);
        if(!qa_press_escape())qa_title_result(false,"Failed to queue Escape through SDL");
    }break;
    case 5: if(current==0x4d14ec&&*(int*)0x87b164==0x4b4640){
        auto *resume=*(uint8_t**)0x86c824;
        for(int i=0;resume&&i<*(int*)0x6ca2e0;i++){
            auto *button=btn(i);
            if(*(int*)(button+0xfc)==*(int*)0x86c884&&*(float*)(button+16)>*(float*)(resume+16)&&
               *(float*)(button+20)==*(float*)(resume+20)){
                qa_title_phase(6);qa_title_click(button);break;
            }
        }
    }break;
    case 6: if(current==0x4d14bc&&qa_title_button("QUIT")){
        qa_title_phase(7);eval_local("quit-to-title");
    }break;
    case 7: if(at_title()){qa_title_phase(8);enter_town();}break;
    case 8: if(mission){
        qa_title_phase(9);eval_local("quit-to-title");
    }break;
    case 9: if(at_title()&&title_control((void*)card,0)){
        qa_title_phase(10);qa_title_click(title_control((void*)card,0));
    }break;
    case 10: if((current==0x4d1354||current==0x4d1344)&&qa_title_button("ROLL RANDOM")){
        qa_title_phase(11);eval_local("quit-to-title");
    }break;
    case 11: if(at_title()&&qa_title_button("START GAME")){
        qa_seats(nullptr);
        seats[3]={};
        portable_text(seats[2].character.name,sizeof(seats[2].character.name),"Lobby QA Third");
        for(int i=0;i<rare_count();i++){
            const auto *entry=rare_at(i);
            if(entry&&!strcmp((const char*)entry+28,"Wrestler")){
                seats[1].character=describe(entry,true);break;
            }
        }
        eval_local("gstats{ 1 to tutorial-done save } 1 saveslot! filesave{ delete-game } 0 to dr-car-enabled");
        qa_title_phase(12);qa_title_click(qa_title_button("START GAME"));
    }break;
    case 12:
        if(qa_title_button("empty"))qa_title_phase(13);
        else qa_title_click(qa_title_button("New Game"));
        break;
    case 13:
        if(qa_title_button("Start"))qa_title_phase(14);
        else qa_title_click(qa_title_button("empty"));
        break;
    case 14: if(qa_title_button("Start")){
        if(!run_setup.prepared||!qa_title_button("Lobby QA Survivor")){
            qa_title_result(false,"Leader tab did not display the lobby survivor");break;
        }
        FN(0x478f10,int,int)(1);
        qa_title_phase(15);
    }break;
    case 15: if(auto *button=qa_title_button("Start")){
        if(!qa_title_button("Wrestler")||solo_start){
            qa_title_result(false,"Buddy tab did not display the selected rare survivor");break;
        }
        qa_title_phase(16);qa_title_click(button);
    }break;
    case 16: {
        auto *team=(int*)0x9e2250;
        if(run_setup.prepared||!team[0]||!team[1]||!team[2]||!qa_title_button("HIT THE ROAD"))break;
        auto *leader=FN(0x428ae0,uint8_t*,int)(team[0]);
        auto *buddy=FN(0x428ae0,uint8_t*,int)(team[1]);
        auto *third=FN(0x428ae0,uint8_t*,int)(team[2]);
        if(strcmp((char*)leader+28,"Lobby QA Survivor")||strcmp((char*)buddy+28,"Wrestler")||
           strcmp((char*)third+28,"Lobby QA Third")||
           field(buddy,0xd2)!=seats[1].character.special||!*(void**)(buddy+732)){
            qa_title_result(false,"The new run did not keep the setup survivors and the rare ability");break;
        }
        if(qa_title_button("BRING PURRMZ (ADDON)")){
            qa_title_result(false,"The current main mod still offers Purrmz at the start");break;
        }
        qa_title_phase(17);eval_local("quit-to-title");
    }break;
    case 17: if(at_title()&&title_control((void*)open_extra)){
        auto button=title_control((void*)open_extra);
        if(button[0xbd]||FN(0x431460,void*,float,float)(*(float*)(button+16),*(float*)(button+20))!=button){
            qa_title_result(false,"EXTRA was hidden or covered");break;
        }
        qa_title_phase(18);qa_title_click(button);
    }break;
    case 18: if(!at_title()&&qa_choice_ready(qa_title_button("MODS"))&&qa_title_button("JOIN DISCORD")&&qa_title_button("INFO / CREDITS")&&qa_title_button("BACK")){
        if(auto maker=getenv("DRTC_QA_EXTRA_BUILDER")){
            bool enabled=!strcmp(maker,"1");
            if(enabled!=(qa_title_button("MAP MAKER")!=nullptr)||enabled!=(qa_title_button("TILESET MAKER")!=nullptr)){
                qa_title_result(false,"Map Maker or Tileset Maker differs from the installed feature selection");break;
            }
        }
        qa_title_phase(19);qa_title_click(qa_title_button("MODS"));
    }break;
    case 19: if(qa_title_button("BACK TO GAME")){
        auto expected=getenv("DRTC_QA_EXTRA_CHEATS");
        bool cheats=!expected||strcmp(expected,"0");
        if(cheats!=(qa_title_button("CHEATS")!=nullptr)){qa_title_result(false,"Cheats entry differs from installed selection");break;}
        if(qa_title_button("STEAM LOBBY")){qa_title_result(false,"Retired Steam Lobby menu visible");break;}
        if(!cheats){qa_title_result(true,"PASS: EXTRA > MODS > no optional menus");break;}
        auto next=qa_title_button("CHEATS");
        if(qa_choice_ready(next)){qa_title_phase(20);qa_title_click(next);}
    }break;
    case 20: if(qa_title_button("Spawn Resources / Weapons")&&qa_title_button("Road Choices")){
        qa_title_result(true,getenv("DRTC_QA_EXTRA_CHEATS")?"PASS: EXTRA > MODS > CHEATS":"PASS: EXTRA > MODS > CHEATS, Character Maker, native Settings, two Unlocks visits, lobby previews and three matching starting survivors with rare ability");
    }break;

    }
}
static void title_check(){
    if(!title_check_pending)return;
    if(getenv("DRTC_QA_EXTRA_CHEATS")){title_check_pending=false;qa_title_phase(17);return;}
    static int frames=0;
    static uint64_t labels_started;
    if(!frames){
        seats[0].character=roll();
        qa_seats(nullptr);
        seats[3]={};
        bool added_rare=false;
        if(rare_count&&rare_at)for(int i=0;i<rare_count();i++){
            const auto *entry=rare_at(i);
            if(entry&&!strcmp((const char*)entry+28,"Wrestler")){
                seats[2].character=describe(entry,true);added_rare=true;break;
            }
        }
        if(!added_rare){title_check_pending=false;qa_title_result(false,"Title QA did not seed the rare portrait");return;}
        check_portrait_draws=true;
        drawn_portraits=0;
        labels_started=GetTickCount64();
    }
    if(++frames<20||GetTickCount64()-labels_started<250)return;
    check_portrait_draws=false;
    title_check_pending=false;
    bool valid=title_control((void*)open_extra)&&!qa_title_button("STEAM LOBBY")&&
        qa_title_button("OPTIONS")&&title_control((void*)invite);
    for(int i=0;i<4;i++){
        auto *b=title_control((void*)card,i);valid&=*(void**)(b+0xe4)==(void*)card&&*(int*)(b+4)==i
            &&*(float*)(b+20)>*(float*)(title_control((void*)card,4+i)+20)&&character_labels[i][0];
        valid&=FN(0x431460,void*,float,float)(*(float*)(b+16),*(float*)(b+20))==b;
        auto *name=title_control((void*)card,4+i);
        auto *invite=title_control((void*)::invite);
        float top_gap=(*(float*)(b+20)-*(float*)(b+0x24)*.5f)-
                      (*(float*)(name+20)+*(float*)(name+0x24)*.5f);
        float bottom_gap=(*(float*)(invite+20)-*(float*)(invite+0x24)*.5f)-
                         (*(float*)(b+20)+*(float*)(b+0x24)*.5f);
        float gap_error=top_gap-bottom_gap;
        valid&=top_gap>0&&bottom_gap>0&&gap_error>-.25f&&gap_error<.25f;
    }
    auto leave_button=title_control((void*)leave_lobby);
    valid&=leave_button&&bool(leave_button[0xbd])==!lobby_id;
    if(!valid){qa_title_result(false,"Native title spacing or hit testing failed");return;}
    if(drawn_portraits!=7u||strcmp(character_labels[3],"?")){
        qa_title_result(false,"Selected character did not draw a portrait, or empty card lost its placeholder");return;
    }
    if(strcmp(*(const char**)(btn(1)+0xc8),"MADGARDEN & ROCKETCAT GAMES")||
       strcmp(name_labels[3],"BUDDY 4  EMPTY")||
       strpbrk(name_labels[0],"abcdefghijklmnopqrstuvwxyz")||
       strcmp(character_labels[2],"WRESTLER")||strcmp(seats[2].character.name,"Wrestler")){
        qa_title_result(false,"Title labels must display uppercase while retaining the original character name");return;
    }
    for(int i=1;i<4;i++)seats[i]={};
    portable_text(seats[0].character.name,sizeof(seats[0].character.name),"Lobby QA Survivor");
    selected_seat=0;
    qa_title_phase(1);qa_title_click(title_control((void*)card,0));
}
