/* Deliver one normal button click to our exact unpublished account-preview
 * launcher. No game calls, process-memory access, or arbitrary HWND/messages.
 * Delivery is not proof of connection; verify launcher/session output after. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <wchar.h>
#include <stdio.h>
#include <string.h>
#include "native/process_support.h"

enum { PREVIEW_PATH_CHARS=32768, PREVIEW_START=103, PREVIEW_CONNECT=106, PREVIEW_DISCONNECT=108 };
static const WCHAR preview_class[]=L"FH6MultiplayerLauncher";
static const WCHAR preview_title[]=L"Forza Multiplayer - Account preview";
static struct {
    WCHAR expected_path[PREVIEW_PATH_CHARS],expected_title[128];
    BYTE expected_hash[32];
    HWND window;HANDLE process;DWORD pid;unsigned matches;
} target;

static int hex_digit(WCHAR c)
{
    if(c>=L'0' && c<=L'9')return c-L'0';
    if(c>=L'a' && c<=L'f')return c-L'a'+10;
    if(c>=L'A' && c<=L'F')return c-L'A'+10;
    return -1;
}

static BOOL identity(HANDLE process)
{
    WCHAR path[PREVIEW_PATH_CHARS];DWORD length=PREVIEW_PATH_CHARS;BYTE hash[32];
    return QueryFullProcessImageNameW(process,0,path,&length) &&
        !lstrcmpiW(path,target.expected_path) && hash_file(path,hash) &&
        !memcmp(hash,target.expected_hash,sizeof(hash));
}

static BOOL preview_window(HWND window)
{
    WCHAR class_name[64],title[128];
    return GetClassNameW(window,class_name,64) && !lstrcmpW(class_name,preview_class) &&
        GetWindowTextLengthW(window)==lstrlenW(target.expected_title) &&
        GetWindowTextW(window,title,128) && !lstrcmpW(title,target.expected_title);
}

static BOOL CALLBACK find_preview(HWND window,LPARAM unused)
{
    (void)unused;DWORD pid=0;
    if(!preview_window(window) || !GetWindowThreadProcessId(window,&pid) || !pid)return TRUE;
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
    if(!process)return TRUE;
    if(!identity(process)) { CloseHandle(process);return TRUE; }
    ++target.matches;
    if(target.matches==1) { target.window=window;target.pid=pid;target.process=process; }
    else CloseHandle(process);
    return TRUE;
}

static void finish(unsigned code,const char *message)
{
    if(target.process)CloseHandle(target.process);
    puts(message);fflush(NULL);ExitProcess(code);
}

void entry(void)
{
    int argc=0;WCHAR **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
    unsigned id=0;const WCHAR *label=NULL;const char *action=NULL;
    if(argv && argc==2) {
        if(!lstrcmpW(argv[1],L"start")) { id=PREVIEW_START;label=L"Start game";action="start"; }
        else if(!lstrcmpW(argv[1],L"connect")) { id=PREVIEW_CONNECT;label=L"Connect";action="connect"; }
        else if(!lstrcmpW(argv[1],L"disconnect")) { id=PREVIEW_DISCONNECT;label=L"Disconnect";action="disconnect"; }
        else if(!lstrcmpW(argv[1],L"close")) { id=WM_CLOSE;action="close"; }
    }
    if(argv)LocalFree(argv);
    if(!id)finish(2,"PREVIEW_CONTROL refused=usage-connect-disconnect-or-close");
    DWORD length=GetEnvironmentVariableW(L"FH6MP_PREVIEW_GUI_PATH",target.expected_path,PREVIEW_PATH_CHARS);
    if(length<4 || length>=PREVIEW_PATH_CHARS || target.expected_path[1]!=L':' ||
       target.expected_path[2]!=L'\\')finish(2,"PREVIEW_CONTROL refused=expected-path");
    DWORD title_length=GetEnvironmentVariableW(L"FH6MP_PREVIEW_GUI_TITLE",target.expected_title,128);
    if(!title_length)lstrcpyW(target.expected_title,preview_title);
    else if(title_length>=128 || (lstrcmpW(target.expected_title,preview_title) &&
            lstrcmpW(target.expected_title,L"Forza Multiplayer")))
        finish(2,"PREVIEW_CONTROL refused=expected-local-launcher-title");
    WCHAR sha[65];
    if(GetEnvironmentVariableW(L"FH6MP_PREVIEW_GUI_SHA",sha,65)!=64)
        finish(2,"PREVIEW_CONTROL refused=expected-sha256");
    for(unsigned i=0;i<32;i++) {
        int high=hex_digit(sha[i*2]),low=hex_digit(sha[i*2+1]);
        if(high<0 || low<0)finish(2,"PREVIEW_CONTROL refused=expected-sha256");
        target.expected_hash[i]=(BYTE)((high<<4)|low);
    }
    if(!EnumWindows(find_preview,0) || target.matches!=1)
        finish(2,"PREVIEW_CONTROL refused=unique-matching-preview-required");
    if(id==WM_CLOSE) {
        if(WaitForSingleObject(target.process,0)!=WAIT_TIMEOUT || !identity(target.process) ||
           !preview_window(target.window) || !PostMessageW(target.window,WM_CLOSE,0,0))
            finish(2,"PREVIEW_CONTROL refused=normal-close");
        finish(0,"PREVIEW_CONTROL action=close delivery=sent outcome=unverified");
    }
    DWORD pid=0;HWND button=GetDlgItem(target.window,(int)id);WCHAR text[32],class_name[32];
    if(WaitForSingleObject(target.process,0)!=WAIT_TIMEOUT || !identity(target.process) ||
       !preview_window(target.window) || !GetWindowThreadProcessId(target.window,&pid) || pid!=target.pid ||
       !button || GetParent(button)!=target.window || GetDlgCtrlID(button)!=(int)id ||
       !GetWindowThreadProcessId(button,&pid) || pid!=target.pid ||
       !GetClassNameW(button,class_name,32) || lstrcmpiW(class_name,L"BUTTON") ||
       GetWindowTextLengthW(button)!=(int)wcslen(label) ||
       !GetWindowTextW(button,text,32) || lstrcmpW(text,label) ||
       !IsWindowEnabled(target.window) || !IsWindowEnabled(button) ||
       !IsWindowVisible(target.window) || !IsWindowVisible(button))
        finish(2,"PREVIEW_CONTROL refused=preview-or-button-state");
    DWORD_PTR result=0;
    if(!SendMessageTimeoutW(button,BM_CLICK,0,0,SMTO_ABORTIFHUNG|SMTO_BLOCK|SMTO_ERRORONEXIT,3000,&result))
        finish(2,"PREVIEW_CONTROL refused=click-delivery-timeout-or-exit");
    printf("PREVIEW_CONTROL action=%s delivery=sent outcome=unverified\n",action);
    if(target.process)CloseHandle(target.process);
    fflush(NULL);ExitProcess(0);
}
