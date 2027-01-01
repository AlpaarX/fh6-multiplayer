/* Read-only exit evidence for one exact supported FH6 process.
 * No injection, thread access, input, native game calls, or memory writes.
 * Keeping the original process handle also prevents PID reuse from changing
 * which process is observed after validation.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>
#include <stdint.h>
#include "native/process_support.h"

enum { EXIT_OBSERVER_TIMEOUT_MS=240000, EXIT_OBSERVER_PATH_CHARS=32768 };
static HANDLE observed;

__declspec(noreturn) static void finish(unsigned code,const char *message,DWORD error)
{
    if(message)printf("STARTUP_EXIT_OBSERVER %s error=%lu\n",message,(unsigned long)error);
    fflush(NULL);
    if(observed)CloseHandle(observed);
    ExitProcess(code);
}

static int decimal_pid(const WCHAR *text,DWORD *out)
{
    uint32_t value=0;
    if(!text || !*text)return 0;
    for(;*text;++text) {
        if(*text<L'0' || *text>L'9')return 0;
        uint32_t digit=(uint32_t)(*text-L'0');
        if(value>(UINT32_MAX-digit)/10)return 0;
        value=value*10+digit;
    }
    if(!value || value==GetCurrentProcessId())return 0;
    *out=(DWORD)value;return 1;
}

static uint64_t filetime_value(FILETIME value)
{return ((uint64_t)value.dwHighDateTime<<32)|value.dwLowDateTime;}

static int absolute_game_path(const WCHAR *path)
{
    if(!path || lstrlenW(path)>=EXIT_OBSERVER_PATH_CHARS ||
       !((path[0]>=L'A' && path[0]<=L'Z') || (path[0]>=L'a' && path[0]<=L'z')) ||
       path[1]!=L':' || path[2]!=L'\\')return 0;
    const WCHAR *name=wcsrchr(path,L'\\');
    return name && !lstrcmpiW(name+1,L"forzahorizon6.exe");
}

void entry(void)
{
    int argc=0;DWORD pid=0;
    WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    if(!argv || argc!=3 || !decimal_pid(argv[1],&pid) || !absolute_game_path(argv[2])) {
        if(argv)LocalFree(argv);
        finish(2,"refused=usage-pid-absolute-supported-game-path",0);
    }

    /* Query + read + synchronize only: no write/operation/create-thread rights. */
    observed=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|PROCESS_VM_READ|SYNCHRONIZE,FALSE,pid);
    if(!observed) {DWORD error=GetLastError();LocalFree(argv);finish(2,"refused=open-read-only",error);}
    static WCHAR actual[EXIT_OBSERVER_PATH_CHARS];DWORD chars=EXIT_OBSERVER_PATH_CHARS;
    FILETIME created,ended,kernel,user;BYTE digest[32];
    if(!QueryFullProcessImageNameW(observed,0,actual,&chars) ||
       !GetProcessTimes(observed,&created,&ended,&kernel,&user)) {
        DWORD error=GetLastError();LocalFree(argv);finish(2,"refused=process-metadata",error);
    }
    if(!absolute_game_path(actual) || lstrcmpiW(actual,argv[2])) {
        LocalFree(argv);finish(2,"refused=exact-image-path",0);
    }
    LocalFree(argv);
    if(!hash_file(actual,digest) || memcmp(digest,expected_digest,sizeof(digest)))
        finish(2,"refused=supported-image-sha256",0);
    if(!known_header(observed,UINT64_C(0x140000000)))
        finish(2,"refused=supported-live-pe-header",0);

    DWORD initial=WaitForSingleObject(observed,0);
    if(initial!=WAIT_TIMEOUT)
        finish(2,"refused=target-not-live-after-validation",initial==WAIT_FAILED?GetLastError():0);
    uint64_t began=GetTickCount64(),born=filetime_value(created);
    SYSTEMTIME utc={0};
    if(!FileTimeToSystemTime(&created,&utc))finish(1,"failed=creation-time-format",GetLastError());
    printf("STARTUP_EXIT_OBSERVER attached pid=%lu creation_filetime=%llu creation_utc=%04u-%02u-%02uT%02u:%02u:%02u.%03uZ supported_image=yes access=read-only timeout_ms=%u\n",
        (unsigned long)pid,(unsigned long long)born,utc.wYear,utc.wMonth,utc.wDay,
        utc.wHour,utc.wMinute,utc.wSecond,utc.wMilliseconds,EXIT_OBSERVER_TIMEOUT_MS);
    fflush(NULL);

    for(;;) {
        uint64_t elapsed=GetTickCount64()-began;
        if(elapsed>=EXIT_OBSERVER_TIMEOUT_MS) {
            printf("STARTUP_EXIT_OBSERVER timeout pid=%lu elapsed_ms=%llu target_exit_not_observed=yes\n",
                (unsigned long)pid,(unsigned long long)elapsed);
            finish(3,NULL,0);
        }
        DWORD remaining=(DWORD)(EXIT_OBSERVER_TIMEOUT_MS-elapsed);
        DWORD wait=WaitForSingleObject(observed,remaining<1000?remaining:1000);
        if(wait==WAIT_TIMEOUT)continue;
        if(wait!=WAIT_OBJECT_0)finish(1,"failed=process-wait",GetLastError());
        DWORD code=0;
        if(!GetExitCodeProcess(observed,&code))finish(1,"failed=exit-code",GetLastError());
        uint64_t exit_filetime=0;
        if(GetProcessTimes(observed,&created,&ended,&kernel,&user))exit_filetime=filetime_value(ended);
        printf("STARTUP_EXIT_OBSERVER exit pid=%lu elapsed_ms=%llu code=0x%08lx creation_filetime=%llu exit_filetime=%llu signaled=yes\n",
            (unsigned long)pid,(unsigned long long)(GetTickCount64()-began),(unsigned long)code,
            (unsigned long long)born,(unsigned long long)exit_filetime);
        finish(0,NULL,0);
    }
}
