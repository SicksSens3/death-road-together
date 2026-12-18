// Steam launches prog.exe. Keep Steam attached until the verified game exits.
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>

#include <wincrypt.h>
#include <string.h>

struct startup_helper { const wchar_t *name; const char *digest; };
static const struct startup_helper helpers[] = {
#include "startup_helpers.inc"
};
#define HELPER_COUNT (sizeof(helpers)/sizeof(helpers[0]))

static BOOL matches_digest(HCRYPTPROV provider, HANDLE file, const char *expected) {
    HCRYPTHASH hash = 0;
    BYTE chunk[8192], digest[32];
    DWORD count, size = sizeof(digest);
    BOOL ok = CryptCreateHash(provider, CALG_SHA_256, 0, 0, &hash);
    if (!ok) return FALSE;
    while ((ok = ReadFile(file, chunk, sizeof(chunk), &count, NULL)) && count) {
        if (!(ok = CryptHashData(hash, chunk, count, 0))) break;
    }
    if (ok) ok = CryptGetHashParam(hash, HP_HASHVAL, digest, &size, 0) && size == sizeof(digest);
    static const char hex[] = "0123456789abcdef";
    for (DWORD i = 0; ok && i < size; ++i) {
        ok = expected[2*i] == hex[digest[i] >> 4] && expected[2*i+1] == hex[digest[i] & 15];
    }
    CryptDestroyHash(hash);
    return ok;
}

// Keep each component open until PowerShell exits, since it opens the scripts by name.
static HANDLE open_component(const wchar_t *path, BOOL directory) {
    HANDLE file = CreateFileW(path, directory ? FILE_READ_ATTRIBUTES : GENERIC_READ,
        FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT |
        (directory ? FILE_FLAG_BACKUP_SEMANTICS : 0), NULL);
    BY_HANDLE_FILE_INFORMATION info;
    if (file != INVALID_HANDLE_VALUE && (!GetFileInformationByHandle(file, &info) ||
        (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
        !!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != directory)) {
        CloseHandle(file);
        return INVALID_HANDLE_VALUE;
    }
    return file;
}

static BOOL verify_helpers(const wchar_t *root, HANDLE *locks) {
    wchar_t path[MAX_PATH];
    HCRYPTPROV provider = 0;
    if (wcslen(root) + 48 >= MAX_PATH) return FALSE;
    locks[0] = open_component(root, TRUE);
    if (locks[0] == INVALID_HANDLE_VALUE ||
        !CryptAcquireContextW(&provider, NULL, MS_ENH_RSA_AES_PROV_W, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return FALSE;
    BOOL ok = TRUE;
    for (size_t i = 0; ok && i < HELPER_COUNT; ++i) {
        swprintf(path, MAX_PATH, L"%ls\\%ls", root, helpers[i].name);
        locks[i+1] = open_component(path, FALSE);
        ok = locks[i+1] != INVALID_HANDLE_VALUE && matches_digest(provider, locks[i+1], helpers[i].digest);
    }
    CryptReleaseContext(provider, 0);
    return ok;
}

// Resolve a Steam library junction once. Verification and the child both use this path.
static BOOL resolve_game_folder(wchar_t *root) {
    HANDLE dir=CreateFileW(root, FILE_READ_ATTRIBUTES, FILE_SHARE_READ|FILE_SHARE_WRITE,
        NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if(dir==INVALID_HANDLE_VALUE)return FALSE;
    wchar_t resolved[MAX_PATH];
    DWORD n=GetFinalPathNameByHandleW(dir,resolved,MAX_PATH,FILE_NAME_NORMALIZED|VOLUME_NAME_DOS);
    if(!n||n>=MAX_PATH||wcsncmp(resolved,L"\\\\?\\",4)){CloseHandle(dir);return FALSE;}
    if(!wcsncmp(resolved+4,L"UNC\\",4)){
        wcscpy(root,L"\\\\");wcscat(root,resolved+8);
    }else wcscpy(root,resolved+4);
    // Keep the physical directory in place through child exit.
    return TRUE;
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,PWSTR ignored,int show) {
    wchar_t root[MAX_PATH], ps[MAX_PATH], command[2048], id[21]=L"";
    DWORD length=GetModuleFileNameW(NULL,root,MAX_PATH);
    if(!length || length>=MAX_PATH)return 1;
    wchar_t *slash=wcsrchr(root,L'\\');
    if(!slash)return 1;
    // Setup shortcuts target the original GUI executable inside the overlay.
    // The copy Steam runs as prog.exe always uses the installed launch path.
    BOOL manual = !_wcsicmp(slash+1, L"steam-entry.exe");
    *slash=0;
    if (manual) {
        slash = wcsrchr(root, L'\\');
        if (!slash || _wcsicmp(slash+1, L"overlay")) return 1;
        *slash = 0;
    }
    int count=0;
    wchar_t **args=CommandLineToArgvW(GetCommandLineW(),&count);
    for(int i=1;args && i+1<count;i++)if(!wcscmp(args[i],L"+connect_lobby")){
        wchar_t *value=args[i+1];
        size_t n=wcslen(value);
        if(n && n<=20 && wcsspn(value,L"0123456789")==n)wcscpy(id,value);
        break;
    }
    BOOL verify_only = args && count == 2 && !wcscmp(args[1], L"--verify-helpers");
    BOOL vanilla = manual && args && count == 2 && !wcscmp(args[1], L"--vanilla");
    BOOL online = manual && args && count == 2 && !wcscmp(args[1], L"--online");
    if(args)LocalFree(args);
    if (manual && !online && !vanilla && !verify_only) return 1;
    // The process owns these handles until exit, including all failure paths.
    HANDLE locks[1 + HELPER_COUNT] = {0};
    wchar_t folder[MAX_PATH];
    BOOL resolved = resolve_game_folder(root) && wcslen(root) + 12 < MAX_PATH;
    if (resolved) swprintf(folder, MAX_PATH, L"%ls%ls", root, manual ? L"" : L"\\Online Mod");
    if (!resolved || !verify_helpers(folder, locks)) {
        if (!verify_only) MessageBoxW(NULL,L"Startup helper verification failed. Reinstall the matching Online Mod files.",L"Death Road to Canada",MB_OK|MB_ICONERROR);
        return 2;
    }
    if (verify_only) return 0;
    if(!GetSystemDirectoryW(ps,MAX_PATH) || wcslen(ps)+40>=MAX_PATH)return 1;
    wcscat(ps,L"\\WindowsPowerShell\\v1.0\\powershell.exe");
    if (manual) {
        // Use the verified directory as the working directory. No path or user
        // argument is interpolated into the PowerShell script.
        swprintf(command,2048,L"\"%ls\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -Command "
            L"\"try { & '.\\Launch Online.ps1'%ls } catch { Add-Type -AssemblyName System.Windows.Forms; "
            L"[void][System.Windows.Forms.MessageBox]::Show($_.Exception.Message,'Death Road Together','OK','Error'); exit 1 }\"",
            ps, vanilla ? L" -Vanilla" : L"");
    } else {
        swprintf(command,2048,L"\"%ls\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"%ls\\Launch Online.ps1\" -Installed%ls%ls",ps,folder,*id?L" -ConnectLobby ":L"",id);
    }
    STARTUPINFOW si={0}; PROCESS_INFORMATION proc={0};si.cb=sizeof(si);
    if(CreateProcessW(ps,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,root,&si,&proc)){
        DWORD code=1;
        WaitForSingleObject(proc.hProcess,INFINITE);GetExitCodeProcess(proc.hProcess,&code);
        CloseHandle(proc.hThread);CloseHandle(proc.hProcess);
        if(!code || manual)return (int)code;
    }
    MessageBoxW(NULL,manual ? L"Could not start Windows PowerShell." : L"Online launch failed. Check Online Mod\\launch-error.txt or run Setup Online.cmd again.",L"Death Road to Canada",MB_OK|MB_ICONERROR);
    return 1;
}
