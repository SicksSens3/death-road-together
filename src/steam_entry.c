// Steam launches prog.exe. Keep Steam attached until the verified game exits.
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,PWSTR ignored,int show) {
    wchar_t root[MAX_PATH], ps[MAX_PATH], command[2048], id[21]=L"";
    DWORD length=GetModuleFileNameW(NULL,root,MAX_PATH);
    if(!length || length>=MAX_PATH)return 1;
    wchar_t *slash=wcsrchr(root,L'\\');
    if(!slash)return 1;
    *slash=0;
    int count=0;
    wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&count);
    for(int i=1;args && i+1<count;i++)if(!wcscmp(args[i],L"+connect_lobby")){
        wchar_t *value=args[i+1];
        size_t n=wcslen(value);
        if(n && n<=20 && wcsspn(value,L"0123456789")==n)wcscpy(id,value);
        break;
    }
    if(args)LocalFree(args);
    if(!GetSystemDirectoryW(ps,MAX_PATH) || wcslen(ps)+40>=MAX_PATH)return 1;
    wcscat(ps,L"\\WindowsPowerShell\\v1.0\\powershell.exe");
    swprintf(command,2048,L"\"%ls\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"%ls\\Online Mod\\Launch Online.ps1\" -Installed%ls%ls",ps,root,*id?L" -ConnectLobby ":L"",id);
    STARTUPINFOW si={0}; PROCESS_INFORMATION proc={0};si.cb=sizeof(si);
    if(CreateProcessW(ps,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,root,&si,&proc)){
        DWORD code=1;
        WaitForSingleObject(proc.hProcess,INFINITE);GetExitCodeProcess(proc.hProcess,&code);
        CloseHandle(proc.hThread);CloseHandle(proc.hProcess);
        if(!code)return 0;
    }
    MessageBoxW(NULL,L"Online launch failed. Check Online Mod\\launch-error.txt or run Setup Online.cmd again.",L"Death Road to Canada",MB_OK|MB_ICONERROR);
    return 1;
}
