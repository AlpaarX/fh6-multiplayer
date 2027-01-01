/* Read-only OS window metadata for one exact supported FH6 process.
 * No input, activation, remote memory, injection, or game-native calls.
 * Read captions of dialog STATIC/BUTTON children only, never edit controls.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"

enum { MAX_WINDOWS=64,MAX_WINDOW_VISITS=512,MAX_DIALOG_CHILDREN=32,MAX_CHILD_VISITS=128,TEXT_CHARS=512 };

static void quoted(const WCHAR *value)
{
    char utf8[TEXT_CHARS*4]={0};
    int count=WideCharToMultiByte(CP_UTF8,0,value,-1,utf8,sizeof(utf8),NULL,NULL);
    putchar('"');
    if(count)for(unsigned i=0;utf8[i];i++) {
        unsigned char c=(unsigned char)utf8[i];
        if(c=='"' || c=='\\') { putchar('\\');putchar(c); }
        else if(c=='\n')fputs("\\n",stdout);
        else if(c=='\r')fputs("\\r",stdout);
        else if(c=='\t')fputs("\\t",stdout);
        else if(c<32 || c==127)printf("\\x%02x",(unsigned)c);
        else putchar(c);
    }
    putchar('"');
}

static BOOL supported_process(DWORD pid,HANDLE *out)
{
    *out=NULL;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
    WCHAR path[2048]={0};DWORD length=sizeof(path)/sizeof(*path);BYTE digest[32];
    BOOL verified=process && QueryFullProcessImageNameW(process,0,path,&length);
    if(verified) {
        const WCHAR *base=wcsrchr(path,L'\\');base=base ? base+1:path;
        verified=!lstrcmpiW(base,L"forzahorizon6.exe") && hash_file(path,digest) &&
                 !memcmp(digest,expected_digest,sizeof(digest));
    }
    verified=verified && WaitForSingleObject(process,0)==WAIT_TIMEOUT;
    if(!verified) { if(process)CloseHandle(process);return FALSE; }
    *out=process;return TRUE;
}

static DWORD target(HANDLE *out)
{
    DWORD pid=0;*out=NULL;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);
    if(snapshot==INVALID_HANDLE_VALUE)return 0;
    PROCESSENTRY32W item={.dwSize=sizeof(item)};
    if(Process32FirstW(snapshot,&item))do {
        if(!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe")) {
            HANDLE process=NULL;if(!supported_process(item.th32ProcessID,&process))continue;
            if(pid) { CloseHandle(process);CloseHandle(*out);*out=NULL;pid=0;break; }
            pid=item.th32ProcessID;*out=process;
        }
    }while(Process32NextW(snapshot,&item));
    CloseHandle(snapshot);return pid;
}

static void window_line(const char *kind,HWND window,DWORD target_pid)
{
    DWORD pid=0;DWORD thread=GetWindowThreadProcessId(window,&pid);
    WCHAR class_name[128]={0},title[TEXT_CHARS]={0};RECT rect={0};
    if(window)GetClassNameW(window,class_name,sizeof(class_name)/sizeof(*class_name));
    /* An unrelated foreground window is not part of the game inspection. */
    if(window && pid==target_pid)GetWindowTextW(window,title,sizeof(title)/sizeof(*title));
    BOOL bounds=window && GetWindowRect(window,&rect);
    printf("GAME_WINDOW kind=%s hwnd=%p pid=%lu thread=%lu game_owned=%s visible=%d enabled=%d owner=%p class=",
           kind,(void *)window,(unsigned long)pid,(unsigned long)thread,pid==target_pid ? "yes":"no",
           window ? IsWindowVisible(window):0,window ? IsWindowEnabled(window):0,
           window ? (void *)GetWindow(window,GW_OWNER):NULL);
    quoted(class_name);fputs(" title=",stdout);
    quoted(pid==target_pid ? title:L"<non-game>");
    if(bounds)printf(" x=%ld y=%ld width=%ld height=%ld",rect.left,rect.top,rect.right-rect.left,rect.bottom-rect.top);
    else fputs(" bounds=unavailable",stdout);
    putchar('\n');
}

typedef struct { DWORD pid;unsigned visited,printed;BOOL truncated;ULONGLONG deadline; } ChildScan;
static BOOL CALLBACK child_window(HWND window,LPARAM context)
{
    ChildScan *scan=(ChildScan *)context;
    if(scan->visited==MAX_CHILD_VISITS || scan->printed==MAX_DIALOG_CHILDREN || GetTickCount64()>=scan->deadline) {
        scan->truncated=TRUE;return FALSE;
    }
    ++scan->visited;
    DWORD pid=0;DWORD thread=GetWindowThreadProcessId(window,&pid);
    if(pid!=scan->pid)return TRUE;
    WCHAR class_name[128]={0},caption[TEXT_CHARS]={0};
    if(!GetClassNameW(window,class_name,sizeof(class_name)/sizeof(*class_name)))return TRUE;
    if(lstrcmpiW(class_name,L"STATIC") && lstrcmpiW(class_name,L"BUTTON"))return TRUE;
    DWORD_PTR copied=0;
    /* WM_GETTEXT is a read-only, OS-marshalled message for these two allowed
     * control classes. Bound an unresponsive dialog to 100 ms per caption. */
    BOOL read=SendMessageTimeoutW(window,WM_GETTEXT,TEXT_CHARS,(LPARAM)caption,
                                 SMTO_ABORTIFHUNG|SMTO_BLOCK,100,&copied)!=0;
    caption[TEXT_CHARS-1]=0;++scan->printed;
    printf("GAME_DIALOG_CHILD hwnd=%p pid=%lu thread=%lu visible=%d enabled=%d class=",
           (void *)window,(unsigned long)pid,(unsigned long)thread,IsWindowVisible(window),IsWindowEnabled(window));
    quoted(class_name);printf(" caption_read=%s caption=",read ? "yes":"no");quoted(caption);putchar('\n');
    return TRUE;
}

typedef struct { DWORD pid;unsigned visited,printed,dialogs;BOOL truncated;ULONGLONG deadline; } WindowScan;
static BOOL CALLBACK top_window(HWND window,LPARAM context)
{
    WindowScan *scan=(WindowScan *)context;
    if(scan->visited==MAX_WINDOW_VISITS || GetTickCount64()>=scan->deadline) { scan->truncated=TRUE;return FALSE; }
    ++scan->visited;
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(pid!=scan->pid)return TRUE;
    if(scan->printed==MAX_WINDOWS) { scan->truncated=TRUE;return FALSE; }
    ++scan->printed;window_line("top-level",window,scan->pid);
    WCHAR class_name[128]={0};GetClassNameW(window,class_name,sizeof(class_name)/sizeof(*class_name));
    if(!lstrcmpiW(class_name,L"#32770")) {
        ++scan->dialogs;ChildScan child={.pid=scan->pid,.deadline=scan->deadline};
        EnumChildWindows(window,child_window,(LPARAM)&child);
        printf("GAME_DIALOG_SUMMARY hwnd=%p inspected=%u captions=%u truncated=%s\n",
               (void *)window,child.visited,child.printed,child.truncated ? "yes":"no");
    }
    return TRUE;
}

void entry(void)
{
    SetProcessDPIAware();HANDLE process=NULL;DWORD pid=target(&process);
    if(!pid) { puts("GAME_WINDOW_STATUS target_verified=no reason=missing-or-ambiguous-supported-game");fflush(NULL);ExitProcess(2); }
    printf("GAME_WINDOW_STATUS target_verified=yes pid=%lu read_only=yes\n",(unsigned long)pid);
    window_line("foreground",GetForegroundWindow(),pid);
    WindowScan scan={.pid=pid,.deadline=GetTickCount64()+5000};EnumWindows(top_window,(LPARAM)&scan);
    BOOL alive=WaitForSingleObject(process,0)==WAIT_TIMEOUT;CloseHandle(process);
    printf("GAME_WINDOW_STATUS windows=%u dialogs=%u truncated=%s process_alive=%s\n",
           scan.printed,scan.dialogs,scan.truncated ? "yes":"no",alive ? "yes":"no");
    fflush(NULL);ExitProcess(alive && !scan.truncated ? 0:2);
}
