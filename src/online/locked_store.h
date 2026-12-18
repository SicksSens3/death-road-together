#pragma once
#include "locked_characters.h"
#include <windows.h>
#include <stdio.h>

namespace drfair {
struct Store {
    Shelf current{};
    bool loaded=false;
    template <typename Populate, typename Change>
    bool transact(const char *folder,Populate populate,Change change){
        loaded=false;
        char path[MAX_PATH],temp[MAX_PATH];
        if(!folder||!*folder)return false;
        int size=snprintf(path,sizeof(path),"%s\\online-locked-v1.dat",folder);
        if(size<1||size+4>=int(sizeof(temp)))return false;
        snprintf(temp,sizeof(temp),"%s.tmp",path);
        HANDLE mutex=CreateMutexA(nullptr,false,"Local\\DRTC-Online-Locked-Characters-v1");
        if(!mutex)return false;
        DWORD lock=WaitForSingleObject(mutex,1500);
        if(lock!=WAIT_OBJECT_0&&lock!=WAIT_ABANDONED){CloseHandle(mutex);return false;}
        File file{};
        bool first=GetFileAttributesA(path)==INVALID_FILE_ATTRIBUTES&&GetLastError()==ERROR_FILE_NOT_FOUND;
        bool ok=first;
        if(first)ok=populate(file.shelf);
        else if(auto f=fopen(path,"rb")){
            ok=fread(&file,sizeof(file),1,f)==1&&fgetc(f)==EOF&&!ferror(f)&&file.valid();
            fclose(f);
        }
        bool dirty=first;
        if(ok)ok=change(file.shelf,dirty);
        if(ok&&dirty){
            file.digest=file.checksum();
            ok=file.valid();
            if(ok){
                auto f=fopen(temp,"wb");
                ok=f&&fwrite(&file,sizeof(file),1,f)==1;
                if(f&&fclose(f))ok=false;
                if(ok)ok=MoveFileExA(temp,path,MOVEFILE_WRITE_THROUGH|(first?0:MOVEFILE_REPLACE_EXISTING))!=0;
                if(!ok)DeleteFileA(temp);
            }
        }
        if(ok)current=file.shelf;
        loaded=ok;
        ReleaseMutex(mutex);CloseHandle(mutex);
        return ok;
    }
};
}
