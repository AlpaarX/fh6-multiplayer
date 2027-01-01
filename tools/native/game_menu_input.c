/* One bounded menu-input experiment for the exact supported game.
 * No remote memory, injection, game-native calls, or save/profile changes.
 * Synchronize Wine foreground ownership with the verified game window before
 * one whitelisted menu key or one client-bounded left click. Every attempted
 * down is followed by an unconditional up, even if foreground focus changes.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include <stdio.h>
#include "native/process_support.h"

typedef struct {
    const WCHAR *name;WORD scan,vk;DWORD flags;BOOL click,close;LONG x,y;unsigned hold_ms;
} MenuCommand;

static void skip_space(const WCHAR **p)
{ while(**p==L' ' || **p==L'\t')++*p; }

static BOOL pixel_argument(const WCHAR **p,LONG *out)
{
    skip_space(p);if(**p<L'0' || **p>L'9')return FALSE;
    LONG value=0;
    while(**p>=L'0' && **p<=L'9') {
        value=value*10+(**p-L'0');++*p;if(value>32767)return FALSE;
    }
    if(**p && **p!=L' ' && **p!=L'\t')return FALSE;
    *out=value;return TRUE;
}

static BOOL menu_command(MenuCommand *command)
{
    const WCHAR *p=GetCommandLineW();
    if(*p==L'"') {
        ++p;while(*p && *p!=L'"')++p;
        if(!*p)return FALSE;
        ++p;
    } else while(*p && *p!=L' ' && *p!=L'\t')++p;
    skip_space(&p);WCHAR word[16]={0};unsigned size=0;
    while(*p && *p!=L' ' && *p!=L'\t') {
        if(size==15)return FALSE;word[size++]=*p++;
    }
    if(!lstrcmpiW(word,L"click")) {
        command->name=L"click";command->click=TRUE;
        if(!pixel_argument(&p,&command->x) || !pixel_argument(&p,&command->y))return FALSE;
        skip_space(&p);return !*p;
    }
    skip_space(&p);if(*p)return FALSE;
    /* Bounded ordinary controls used only AFTER startup for the live driving
     * check. Never used by the launcher/startup implementation. */
    if(!lstrcmpiW(word,L"accelerate")) {command->name=L"accelerate";command->scan=0x11;command->vk='W';command->hold_ms=2000;return TRUE;}
    if(!lstrcmpiW(word,L"brake")) {command->name=L"brake";command->scan=0x1F;command->vk='S';command->hold_ms=1000;return TRUE;}
    if(!lstrcmpiW(word,L"steer-left")) {command->name=L"steer-left";command->scan=0x1E;command->vk='A';command->hold_ms=300;return TRUE;}
    if(!lstrcmpiW(word,L"steer-right")) {command->name=L"steer-right";command->scan=0x20;command->vk='D';command->hold_ms=300;return TRUE;}
    if(!lstrcmpiW(word,L"close")) { command->name=L"close";command->close=TRUE;return TRUE; }
    static const struct { const WCHAR *name;WORD scan,vk;DWORD flags; } keys[]={
        {L"return",0x1C,VK_RETURN,0},{L"escape",0x01,VK_ESCAPE,0},
        {L"up",0x48,VK_UP,KEYEVENTF_EXTENDEDKEY},{L"down",0x50,VK_DOWN,KEYEVENTF_EXTENDEDKEY},
        {L"left",0x4B,VK_LEFT,KEYEVENTF_EXTENDEDKEY},{L"right",0x4D,VK_RIGHT,KEYEVENTF_EXTENDEDKEY},
        {L"pageup",0x49,VK_PRIOR,KEYEVENTF_EXTENDEDKEY},{L"pagedown",0x51,VK_NEXT,KEYEVENTF_EXTENDEDKEY},
        {L"tab",0x0F,VK_TAB,0}
    };
    for(unsigned i=0;i<sizeof(keys)/sizeof(*keys);i++)if(!lstrcmpiW(word,keys[i].name)) {
        command->name=keys[i].name;command->scan=keys[i].scan;
        command->vk=keys[i].vk;command->flags=keys[i].flags;return TRUE;
    }
    return FALSE;
}

static BOOL same_foreground(HWND window,DWORD pid)
{
    (void)window;DWORD current=0;HWND foreground=GetForegroundWindow();
    /* The game can focus another HWND in its own verified process. Refuse
     * other processes, rather than requiring a stale exact top-level handle. */
    return foreground && GetWindowThreadProcessId(foreground,&current) && current==pid;
}

static BOOL conflicting_key_down(const MenuCommand *command)
{
    static const int modifiers[]={VK_SHIFT,VK_CONTROL,VK_MENU,VK_LWIN,VK_RWIN};
    for(unsigned i=0;i<sizeof(modifiers)/sizeof(*modifiers);i++)
        if(GetAsyncKeyState(modifiers[i])&0x8000)return TRUE;
    return (GetAsyncKeyState(command->click ? VK_LBUTTON:command->vk)&0x8000)!=0;
}

static DWORD mouse_click(HWND window,DWORD pid,const MenuCommand *command)
{
    RECT outer={0},client={0};POINT origin={0},cursor={0};
    if(!GetWindowRect(window,&outer) || !GetClientRect(window,&client) || !ClientToScreen(window,&origin)) {
        puts("GAME_MENU_INPUT target_verified=yes refused=geometry-unavailable");return 2;
    }
    /* The live Cua PNG is the CLIENT image: 1028x753, while the observed
     * Win32 outer frame is 1036x780. Screenshot pixels therefore start at
     * ClientToScreen(0,0), not GetWindowRect.left/top. Report both geometries
     * so subsequent screenshots can be checked against native image size. */
    LONG client_x=client.left+command->x,client_y=client.top+command->y;
    LONG screen_x=origin.x+client_x,screen_y=origin.y+client_y;
    printf("GAME_MENU_GEOMETRY image_basis=client image_width=%ld image_height=%ld outer_x=%ld outer_y=%ld outer_width=%ld outer_height=%ld client_screen_x=%ld client_screen_y=%ld client_width=%ld client_height=%ld image_x=%ld image_y=%ld client_x=%ld client_y=%ld screen_x=%ld screen_y=%ld\n",
           client.right-client.left,client.bottom-client.top,
           outer.left,outer.top,outer.right-outer.left,outer.bottom-outer.top,origin.x,origin.y,
           client.right-client.left,client.bottom-client.top,command->x,command->y,client_x,client_y,screen_x,screen_y);
    fflush(NULL);
    if(client_x<client.left || client_x>=client.right || client_y<client.top || client_y>=client.bottom) {
        puts("GAME_MENU_INPUT target_verified=yes refused=outside-client");return 2;
    }
    int vx=GetSystemMetrics(SM_XVIRTUALSCREEN),vy=GetSystemMetrics(SM_YVIRTUALSCREEN);
    int width=GetSystemMetrics(SM_CXVIRTUALSCREEN),height=GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if(width<2 || height<2 || screen_x<vx || screen_y<vy ||
       (LONGLONG)screen_x-vx>=width || (LONGLONG)screen_y-vy>=height || !same_foreground(window,pid)) {
        puts("GAME_MENU_INPUT target_verified=yes refused=screen-or-focus");return 2;
    }
    INPUT event={0};event.type=INPUT_MOUSE;
    event.mi.dx=(LONG)(((LONGLONG)(screen_x-vx)*65535)/(width-1));
    event.mi.dy=(LONG)(((LONGLONG)(screen_y-vy)*65535)/(height-1));
    event.mi.dwFlags=MOUSEEVENTF_MOVE|MOUSEEVENTF_ABSOLUTE|MOUSEEVENTF_VIRTUALDESK;
    SetLastError(0);UINT moved=SendInput(1,&event,sizeof(event));DWORD move_error=GetLastError();
    Sleep(20);BOOL cursor_known=GetCursorPos(&cursor);
    RECT current={0},current_client={0};POINT current_origin={0};
    if(moved!=1 || !cursor_known || cursor.x<origin.x+client.left || cursor.x>=origin.x+client.right ||
       cursor.y<origin.y+client.top || cursor.y>=origin.y+client.bottom ||
       cursor.x<screen_x-1 || cursor.x>screen_x+1 || cursor.y<screen_y-1 || cursor.y>screen_y+1 ||
       !GetWindowRect(window,&current) || !EqualRect(&current,&outer) ||
       !GetClientRect(window,&current_client) || !EqualRect(&current_client,&client) ||
       !ClientToScreen(window,&current_origin) || current_origin.x!=origin.x || current_origin.y!=origin.y ||
       !same_foreground(window,pid) || conflicting_key_down(command)) {
        printf("GAME_MENU_INPUT target_verified=yes moved=%u move_error=%lu cursor_known=%s cursor_x=%ld cursor_y=%ld refused=move-or-focus-verification\n",
               (unsigned)moved,(unsigned long)move_error,cursor_known ? "yes":"no",cursor.x,cursor.y);
        return 2;
    }
    event.mi.dwFlags=MOUSEEVENTF_LEFTDOWN;
    SetLastError(0);UINT down=SendInput(1,&event,sizeof(event));DWORD down_error=GetLastError();
    if(down==1)Sleep(200);
    event.mi.dwFlags=MOUSEEVENTF_LEFTUP;
    SetLastError(0);UINT up=SendInput(1,&event,sizeof(event));DWORD up_error=GetLastError();
    BOOL still_target=same_foreground(window,pid);
    printf("GAME_MENU_INPUT target_verified=yes pid=%lu action=click moved=%u cursor_x=%ld cursor_y=%ld down=%u down_error=%lu held_ms=%u release=%u release_error=%lu foreground_same=%s\n",
           (unsigned long)pid,(unsigned)moved,cursor.x,cursor.y,(unsigned)down,(unsigned long)down_error,
           down==1 ? 200u:0u,(unsigned)up,(unsigned long)up_error,still_target ? "yes":"no");
    return down==1 && up==1 && still_target ? 0:2;
}

void entry(void)
{
    /* Ground geometry in physical pixels like the exact window screenshot. */
    SetProcessDPIAware();
    MenuCommand command={0};
    if(!menu_command(&command)) {
        puts("GAME_MENU_INPUT refused=arguments allowed=return,escape,up,down,left,right,pageup,pagedown,tab,click-X-Y");
        fflush(NULL);ExitProcess(2);
    }
    /* XWayland focus and Wine's foreground HWND can disagree. Locate only the
     * screenshot-confirmed game title, then verify its image before focusing. */
    HWND window=FindWindowW(NULL,L"Forza Horizon 6");DWORD pid=0;
    if(!window || !GetWindowThreadProcessId(window,&pid) || !pid) {
        puts("GAME_MENU_INPUT target_verified=no reason=no-foreground-process");
        fflush(NULL);ExitProcess(2);
    }
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,pid);
    WCHAR path[2048]={0};DWORD length=sizeof(path)/sizeof(*path);BYTE digest[32];
    BOOL verified=process && QueryFullProcessImageNameW(process,0,path,&length);
    BOOL image_is_game=FALSE,digest_matches=FALSE;
    if(verified) {
        const WCHAR *base=wcsrchr(path,L'\\');base=base ? base+1:path;
        image_is_game=!lstrcmpiW(base,L"forzahorizon6.exe");
        digest_matches=image_is_game && hash_file(path,digest) && !memcmp(digest,expected_digest,sizeof(digest));
        verified=image_is_game && digest_matches;
    }
    verified=verified && WaitForSingleObject(process,0)==WAIT_TIMEOUT;
    if(!verified) {
        if(process)CloseHandle(process);
        printf("GAME_MENU_INPUT target_verified=no pid=%lu image_is_game=%s digest_matches=%s reason=foreground-identity\n",
               (unsigned long)pid,image_is_game ? "yes":"no",digest_matches ? "yes":"no");
        fflush(NULL);ExitProcess(2);
    }
    if(command.close) {
        HWND error_window=FindWindowW(NULL,L"Forza Horizon 6 has hit an unexpected error");
        DWORD error_pid=0;
        if(error_window && GetWindowThreadProcessId(error_window,&error_pid) && error_pid==pid) {
            HWND exit_button=FindWindowExW(error_window,NULL,L"Button",L"Exit");DWORD button_pid=0;
            BOOL sent=exit_button && GetParent(exit_button)==error_window &&
                GetWindowThreadProcessId(exit_button,&button_pid) && button_pid==pid &&
                PostMessageW(exit_button,BM_CLICK,0,0);CloseHandle(process);
            printf("GAME_MENU_INPUT target_verified=yes pid=%lu action=normal-error-dialog-close sent=%s\n",
                   (unsigned long)pid,sent ? "yes":"no");
            fflush(NULL);ExitProcess(sent ? 0:2);
        }
    }
    if(!same_foreground(window,pid)) {
        DWORD own_thread=GetCurrentThreadId();
        DWORD foreground_thread=GetWindowThreadProcessId(GetForegroundWindow(),NULL);
        BOOL attached=foreground_thread && foreground_thread!=own_thread &&
                      AttachThreadInput(own_thread,foreground_thread,TRUE);
        ShowWindow(window,SW_RESTORE);BringWindowToTop(window);SetForegroundWindow(window);
        if(attached)AttachThreadInput(own_thread,foreground_thread,FALSE);
        Sleep(200);
        if(!same_foreground(window,pid)) {
            DWORD foreground_pid=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground_pid);
            CloseHandle(process);printf("GAME_MENU_INPUT target_verified=yes target_pid=%lu foreground_pid=%lu refused=foreground-not-acquired\n",
                                       (unsigned long)pid,(unsigned long)foreground_pid);
            fflush(NULL);ExitProcess(2);
        }
    }
    if(command.close) {
        BOOL sent=PostMessageW(window,WM_CLOSE,0,0);CloseHandle(process);
        printf("GAME_MENU_INPUT target_verified=yes pid=%lu action=normal-window-close sent=%s\n",(unsigned long)pid,sent ? "yes":"no");
        fflush(NULL);ExitProcess(sent ? 0:2);
    }
    if(conflicting_key_down(&command)) {
        CloseHandle(process);
        printf("GAME_MENU_INPUT target_verified=yes pid=%lu refused=key-already-held\n",(unsigned long)pid);
        fflush(NULL);ExitProcess(2);
    }
    /* The verified game was deliberately activated above. Refuse if focus
     * changes again before the OS input; always release after attempted down. */
    if(!same_foreground(window,pid)) {
        CloseHandle(process);
        puts("GAME_MENU_INPUT target_verified=no reason=foreground-changed-before-down");
        fflush(NULL);ExitProcess(2);
    }
    if(command.click) {
        DWORD result=mouse_click(window,pid,&command);CloseHandle(process);fflush(NULL);ExitProcess(result);
    }
    INPUT event={0};event.type=INPUT_KEYBOARD;
    event.ki.wVk=command.vk;event.ki.wScan=command.scan;event.ki.dwFlags=KEYEVENTF_SCANCODE|command.flags;
    unsigned hold_ms=command.hold_ms ? command.hold_ms:(command.vk==VK_RETURN ? 500u:200u);
    SetLastError(0);UINT down=SendInput(1,&event,sizeof(event));DWORD down_error=GetLastError();
    if(down==1)Sleep(hold_ms);
    event.ki.dwFlags=KEYEVENTF_SCANCODE|KEYEVENTF_KEYUP|command.flags;
    SetLastError(0);UINT up=SendInput(1,&event,sizeof(event));DWORD up_error=GetLastError();
    BOOL still_target=same_foreground(window,pid);
    CloseHandle(process);
    printf("GAME_MENU_INPUT target_verified=yes pid=%lu key=%ls scan=0x%02x down=%u down_error=%lu held_ms=%u release=%u release_error=%lu foreground_same=%s\n",
           (unsigned long)pid,command.name,(unsigned)command.scan,(unsigned)down,(unsigned long)down_error,
           down==1 ? hold_ms:0u,(unsigned)up,(unsigned long)up_error,still_target ? "yes":"no");
    fflush(NULL);ExitProcess(down==1 && up==1 && still_target ? 0:2);
}
