#pragma once
#include "session/session_wire.h"
enum { CHAT_LINES=12,CHAT_QUEUE=8 };
#include "trainer/trainer_ui.h"
static struct {
    CRITICAL_SECTION lock;HANDLE thread,ready;DWORD game_pid,thread_id;
    HWND window;HHOOK keyboard;HFONT font;BOOL running,typing,initialized,enabled,paused,players,rendering;
    WCHAR local_name[49],remote_name[49];uint32_t local_id,remote_id,ping,remote_ping;BOOL remote_present,ping_valid,remote_ping_valid,tag_valid;float tag_x,tag_y;ULONGLONG tag_at;
    uint64_t tag_base,tag_owner;
    WCHAR input[257];unsigned length;
    struct { WCHAR text[600],speaker[49];uint64_t token;uint32_t peer;unsigned state;COLORREF color; } lines[CHAT_LINES];
    unsigned line_count;
    struct { char text[CHAT_MAX+1];uint64_t token; } outgoing[CHAT_QUEUE];
    unsigned queued;uint64_t next_token;
} chat_ui;
static void chat_append_locked(const WCHAR *text,uint32_t peer,uint64_t token,unsigned state)
{
    if(chat_ui.line_count==CHAT_LINES) {
        memmove(chat_ui.lines,chat_ui.lines+1,sizeof(chat_ui.lines[0])*(CHAT_LINES-1));--chat_ui.line_count;
    }
    unsigned at=chat_ui.line_count++;lstrcpynW(chat_ui.lines[at].text,text,600);
    chat_ui.lines[at].peer=peer;chat_ui.lines[at].token=token;chat_ui.lines[at].state=state;
    lstrcpynW(chat_ui.lines[at].speaker,peer ? (chat_ui.remote_name[0] ? chat_ui.remote_name:L"Player"):chat_ui.local_name,49);
}
static void chat_ui_notice(const WCHAR *text,COLORREF color)
{
    if(!chat_ui.initialized)return;
    EnterCriticalSection(&chat_ui.lock);chat_append_locked(text,0,0,4);
    chat_ui.lines[chat_ui.line_count-1].color=color;LeaveCriticalSection(&chat_ui.lock);
    if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE);
}
static void chat_ui_identity(uint32_t local,uint32_t remote,const unsigned char *name,unsigned bytes,BOOL present)
{
    if(!chat_ui.initialized)return;
    WCHAR wide[49]={0};int n=0;
    if(name && bytes<=96 && chat_text_valid(name,bytes))n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char *)name,bytes,wide,48);
    EnterCriticalSection(&chat_ui.lock);
    chat_ui.local_id=local;chat_ui.remote_id=remote;chat_ui.remote_present=present;
    if(n) { wide[n]=0;lstrcpyW(chat_ui.remote_name,wide); }
    else if(!present) { chat_ui.remote_name[0]=0;chat_ui.remote_ping_valid=FALSE; }
    LeaveCriticalSection(&chat_ui.lock);
    if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE);
}
static void chat_outlined(HDC dc,const WCHAR *text,RECT rect,UINT flags,COLORREF color)
{
    SetTextColor(dc,RGB(0,0,0));
    for(int x=-1;x<=1;x++)for(int y=-1;y<=1;y++)if(x || y) {
        RECT shadow=rect;OffsetRect(&shadow,x,y);DrawTextW(dc,text,-1,&shadow,flags);
    }
    SetTextColor(dc,color);DrawTextW(dc,text,-1,&rect,flags);
}
static void chat_ui_received(uint32_t peer,const unsigned char *text,unsigned bytes)
{
    if(!chat_ui.initialized || !chat_text_valid(text,bytes))return;
    WCHAR wide[513];int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,(const char *)text,bytes,wide,512);
    if(!n)return;wide[n]=0;EnterCriticalSection(&chat_ui.lock);chat_append_locked(wide,peer,0,0);LeaveCriticalSection(&chat_ui.lock);
    if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE);
}
static void chat_ui_delivery(uint64_t token,BOOL delivered)
{
    if(!chat_ui.initialized)return;EnterCriticalSection(&chat_ui.lock);
    for(unsigned i=0;i<chat_ui.line_count;i++)if(chat_ui.lines[i].token==token)chat_ui.lines[i].state=delivered ? 2:3;
    LeaveCriticalSection(&chat_ui.lock);if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE);
}
static BOOL chat_ui_dequeue(char text[CHAT_MAX+1],uint64_t *token)
{
    if(!chat_ui.initialized)return FALSE;EnterCriticalSection(&chat_ui.lock);
    BOOL found=chat_ui.queued!=0;
    if(found) {
        memcpy(text,chat_ui.outgoing[0].text,CHAT_MAX+1);*token=chat_ui.outgoing[0].token;
        --chat_ui.queued;memmove(chat_ui.outgoing,chat_ui.outgoing+1,chat_ui.queued*sizeof(chat_ui.outgoing[0]));
    }
    LeaveCriticalSection(&chat_ui.lock);return found;
}
static BOOL chat_game_rect(HWND window,RECT *screen)
{
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    RECT client;POINT origin={0,0};
    if(!window || window==chat_ui.window || pid!=chat_ui.game_pid || !IsWindowVisible(window) || IsIconic(window) ||
       !GetClientRect(window,&client) || client.right-client.left<320 || client.bottom-client.top<200 ||
       !ClientToScreen(window,&origin))return FALSE;
    *screen=(RECT){origin.x,origin.y,origin.x+client.right-client.left,origin.y+client.bottom-client.top};return TRUE;
}
typedef struct { HWND window;uint64_t area; } ChatWindowSearch;
static BOOL CALLBACK chat_find_window(HWND window,LPARAM argument)
{
    ChatWindowSearch *search=(ChatWindowSearch *)argument;RECT rect;
    if(chat_game_rect(window,&rect)) {
        uint64_t area=(uint64_t)(rect.right-rect.left)*(uint64_t)(rect.bottom-rect.top);
        if(area>search->area) { search->area=area;search->window=window; }
    }
    return TRUE;
}
static HWND chat_select_game(HWND focused)
{
    RECT rect;HWND root=focused ? GetAncestor(focused,GA_ROOT):NULL;
    if(chat_game_rect(root,&rect))return root;
    ChatWindowSearch search={0};EnumWindows(chat_find_window,(LPARAM)&search);return search.window;
}
static BOOL chat_layout(RECT game,unsigned lines,RECT *overlay)
{
    int width=game.right-game.left,height=game.bottom-game.top;
    if(width<320 || height<200 || lines>CHAT_LINES)return FALSE;
    int panel_width=width>800 ? 700:width-40,panel_height=(int)lines*28+38;
    if(panel_height>height-48)panel_height=height-48;
    *overlay=(RECT){game.right-20-panel_width,game.top+24,game.right-20,game.top+24+panel_height};return TRUE;
}
static void chat_input_key(DWORD vk,DWORD scan,BOOL extended)
{
    EnterCriticalSection(&chat_ui.lock);
    if(!chat_ui.typing) {
        if(vk=='Y' && !(GetAsyncKeyState(VK_CONTROL)&0x8000) && !(GetAsyncKeyState(VK_MENU)&0x8000)) {
            chat_ui.players=FALSE;chat_ui.typing=TRUE;chat_ui.length=0;chat_ui.input[0]=0;
        }
    } else if(vk==VK_ESCAPE) { chat_ui.typing=FALSE;chat_ui.length=0; }
    else if(vk==VK_RETURN) {
        char utf8[CHAT_MAX+1];int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,chat_ui.input,chat_ui.length,utf8,CHAT_MAX,NULL,NULL);
        if(n>0 && chat_text_valid((unsigned char *)utf8,n) && chat_ui.queued<CHAT_QUEUE) {
            uint64_t token=++chat_ui.next_token;unsigned at=chat_ui.queued++;
            memcpy(chat_ui.outgoing[at].text,utf8,n);chat_ui.outgoing[at].text[n]=0;chat_ui.outgoing[at].token=token;
            chat_append_locked(chat_ui.input,0,token,1);
        }
        chat_ui.typing=FALSE;chat_ui.length=0;
    } else if(vk==VK_BACK) {
        if(chat_ui.length) { --chat_ui.length;if(chat_ui.length && chat_ui.input[chat_ui.length]>=0xdc00 && chat_ui.input[chat_ui.length]<=0xdfff)--chat_ui.length; }
        chat_ui.input[chat_ui.length]=0;
    } else {
        BYTE keys[256];GetKeyboardState(keys);
        keys[VK_SHIFT]=(GetAsyncKeyState(VK_SHIFT)&0x8000) ? 0x80:0;
        keys[VK_CONTROL]=(GetAsyncKeyState(VK_CONTROL)&0x8000) ? 0x80:0;
        keys[VK_MENU]=(GetAsyncKeyState(VK_MENU)&0x8000) ? 0x80:0;
        WCHAR text[8];DWORD input_scan=scan|(extended ? 0xe000:0);
        int n=ToUnicodeEx(vk,input_scan,keys,text,8,0,GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(),NULL)));
        if(n>0 && chat_ui.length+(unsigned)n<=256) {
            BOOL printable=TRUE;for(int i=0;i<n;i++)if(text[i]<32 || text[i]==127)printable=FALSE;
            if(printable) { memcpy(chat_ui.input+chat_ui.length,text,n*2);chat_ui.length+=n;chat_ui.input[chat_ui.length]=0; }
        }
    }
    LeaveCriticalSection(&chat_ui.lock);if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE);
}
static LRESULT CALLBACK chat_keyboard(int code,WPARAM message,LPARAM argument)
{
    if(code==HC_ACTION && chat_ui.running) {
        KBDLLHOOKSTRUCT *event=(KBDLLHOOKSTRUCT *)argument;
        BOOL down=message==WM_KEYDOWN || message==WM_SYSKEYDOWN;
        BOOL available=chat_ui.rendering && chat_ui.enabled && !chat_ui.paused && foreground(chat_ui.game_pid);
        EnterCriticalSection(&chat_ui.lock);
        BOOL consumed=(!down || available) && trainer_input(event->vkCode,down);
        if(trainer_ui.open) { chat_ui.typing=FALSE;chat_ui.players=FALSE; }
        LeaveCriticalSection(&chat_ui.lock);
        if(consumed)return 1;
    }
    if(code==HC_ACTION && !trainer_ui.enabled && chat_ui.running && chat_ui.rendering && chat_ui.enabled && !chat_ui.paused && foreground(chat_ui.game_pid)) {
        KBDLLHOOKSTRUCT *key=(KBDLLHOOKSTRUCT *)argument;BOOL down=message==WM_KEYDOWN || message==WM_SYSKEYDOWN;
        if(!chat_ui.typing && (key->vkCode==VK_OEM_3 || key->scanCode==0x29)) {
            EnterCriticalSection(&chat_ui.lock);chat_ui.players=down;LeaveCriticalSection(&chat_ui.lock);
            if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE);return 1;
        }
        BOOL consumed=chat_ui.typing || (key->vkCode=='Y' && !(GetAsyncKeyState(VK_CONTROL)&0x8000) && !(GetAsyncKeyState(VK_MENU)&0x8000));
        if(consumed) { if(down)chat_input_key(key->vkCode,key->scanCode,(key->flags&LLKHF_EXTENDED)!=0);return 1; }
    }
    return CallNextHookEx(chat_ui.keyboard,code,message,argument);
}
static void chat_player_row(HDC dc,int y,int width,const WCHAR *id,const WCHAR *name,const WCHAR *ping,COLORREF color)
{
    RECT cell={8,y,72,y+28};chat_outlined(dc,id,cell,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX,color);
    cell.left=80;cell.right=width-120;chat_outlined(dc,name,cell,DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX,color);
    cell.left=width-110;cell.right=width-8;chat_outlined(dc,ping,cell,DT_RIGHT|DT_SINGLELINE|DT_NOPREFIX,color);
}
static void chat_paint(HDC dc,RECT full)
{
        HBRUSH background=CreateSolidBrush(RGB(1,2,3));FillRect(dc,&full,background);DeleteObject(background);
        SelectObject(dc,chat_ui.font);SetBkMode(dc,TRANSPARENT);
        EnterCriticalSection(&chat_ui.lock);
        if(chat_ui.players) {
            chat_player_row(dc,4,full.right,L"ID",L"PLAYER",L"PING",RGB(255,225,70));
            WCHAR id[20],ping[32];
            if(chat_ui.ping_valid)swprintf(ping,32,L"%u ms",chat_ui.ping);else lstrcpyW(ping,L"--");
            swprintf(id,20,L"%u",chat_ui.local_id);chat_player_row(dc,40,full.right,id,chat_ui.local_name,ping,RGB(255,255,255));
            if(chat_ui.remote_present) {
                if(chat_ui.remote_ping_valid)swprintf(ping,32,L"%u ms",chat_ui.remote_ping);else lstrcpyW(ping,L"--");
                swprintf(id,20,L"%u",chat_ui.remote_id);chat_player_row(dc,72,full.right,id,chat_ui.remote_name[0] ? chat_ui.remote_name:L"Player",ping,RGB(255,255,255));
            }
        } else {
            unsigned fit=full.bottom>38 ? (unsigned)(full.bottom-38)/28:0;
            unsigned first=chat_ui.line_count>fit ? chat_ui.line_count-fit:0;
            int y=4;for(unsigned i=first;i<chat_ui.line_count;i++) {
                WCHAR line[800],prefix[100];
                if(chat_ui.lines[i].state==4)prefix[0]=0;
                else if(chat_ui.lines[i].peer)swprintf(prefix,100,L"%ls (%u): ",chat_ui.lines[i].speaker,chat_ui.lines[i].peer);
                else swprintf(prefix,100,L"%ls (%u): ",chat_ui.lines[i].speaker,chat_ui.local_id);
                swprintf(line,800,L"%ls%ls",prefix,chat_ui.lines[i].text);
                COLORREF color=chat_ui.lines[i].state==4 ? chat_ui.lines[i].color:RGB(255,255,255);
                RECT row={4,y,full.right-4,y+27};chat_outlined(dc,line,row,DT_LEFT|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX,color);y+=28;
            }
            if(chat_ui.typing) {
                WCHAR input[300];swprintf(input,300,L"> %ls_",chat_ui.input);
                RECT row={4,y+4,full.right-4,y+34};chat_outlined(dc,input,row,DT_LEFT|DT_SINGLELINE|DT_NOPREFIX,RGB(255,255,255));
            }
        }
        LeaveCriticalSection(&chat_ui.lock);
}
#include "ui/frame_ui_host.h"
static LRESULT CALLBACK chat_window(HWND window,UINT message,WPARAM w,LPARAM l)
{
    if(message==WM_PAINT) {
        PAINTSTRUCT paint;HDC dc=BeginPaint(window,&paint);RECT full;GetClientRect(window,&full);
        chat_paint(dc,full);EndPaint(window,&paint);return 0;
    }
    if(message==WM_TIMER) {
        HWND game=chat_select_game(GetForegroundWindow());RECT empty={0},area;
        unsigned reason=!game ? 1:!foreground(chat_ui.game_pid) ? 2:InterlockedCompareExchange(&stop_requested,0,0) ? 3:chat_ui.paused ? 6:0;
        BOOL visible=!reason && chat_game_rect(game,&area);
        if(!visible) {
            area=empty;EnterCriticalSection(&chat_ui.lock);chat_ui.typing=FALSE;chat_ui.players=FALSE;trainer_ui.open=FALSE;trainer_ui.editing=FALSE;LeaveCriticalSection(&chat_ui.lock);
        }
        frame_host_tick(game,visible,area);
        return 0;
    }
    if(message==WM_DESTROY) { PostQuitMessage(0);return 0; }
    return DefWindowProcW(window,message,w,l);
}
static DWORD WINAPI chat_thread(void *unused)
{
    (void)unused;
    typedef HANDLE (WINAPI *SetDpiContext)(HANDLE);
    SetDpiContext set_dpi=(SetDpiContext)GetProcAddress(GetModuleHandleW(L"user32.dll"),"SetThreadDpiAwarenessContext");
    if(set_dpi)set_dpi((HANDLE)(INT_PTR)-4); /* Per-monitor V2, this UI thread only. */
    HINSTANCE instance=GetModuleHandleW(NULL);WNDCLASSW cls={.lpfnWndProc=chat_window,.hInstance=instance,.lpszClassName=L"FH6MPChatFrameTimer"};
    RegisterClassW(&cls);
    chat_ui.font=CreateFontW(-17,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Arial");
    /* Message-only window owns the timer. It never paints on the desktop. */
    chat_ui.window=CreateWindowExW(0,cls.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,NULL,instance,NULL);
    DWORD window_error=chat_ui.window ? 0:GetLastError();
    BOOL renderer=frame_host_start(chat_ui.game_pid,TRUE);
    chat_ui.keyboard=SetWindowsHookExW(WH_KEYBOARD_LL,chat_keyboard,instance,0);
    DWORD hook_error=chat_ui.keyboard ? 0:GetLastError();
    chat_ui.running=chat_ui.window && chat_ui.keyboard && renderer;
    UINT_PTR timer=chat_ui.running ? SetTimer(chat_ui.window,1,33,NULL):0;
    DWORD timer_error=timer ? 0:GetLastError();
    chat_ui.running=chat_ui.running && timer;
    printf("CHAT_FRAME_UI window=%s window_error=%lu keyboard=%s hook_error=%lu renderer=%s timer=%s timer_error=%lu\n",chat_ui.window ? "yes":"NO",window_error,chat_ui.keyboard ? "yes":"NO",hook_error,renderer ? "yes":"NO",timer ? "yes":"NO",timer_error);fflush(NULL);
    SetEvent(chat_ui.ready);
    if(chat_ui.running) { MSG message;while(GetMessageW(&message,NULL,0,0)>0) { TranslateMessage(&message);DispatchMessageW(&message); } }
    if(chat_ui.keyboard)UnhookWindowsHookEx(chat_ui.keyboard);chat_ui.keyboard=NULL;
    if(chat_ui.window)DestroyWindow(chat_ui.window);chat_ui.window=NULL;
    frame_host_stop();
    if(chat_ui.font)DeleteObject(chat_ui.font);chat_ui.running=FALSE;return 0;
}
static BOOL chat_ui_start(DWORD game_pid)
{
    memset(&chat_ui,0,sizeof(chat_ui));InitializeCriticalSection(&chat_ui.lock);chat_ui.initialized=TRUE;chat_ui.game_pid=game_pid;chat_ui.enabled=TRUE;
    if(!GetEnvironmentVariableW(L"FH6MP_PLAYER_NAME",chat_ui.local_name,49))lstrcpyW(chat_ui.local_name,L"Player");
    chat_ui.ready=CreateEventW(NULL,TRUE,FALSE,NULL);if(!chat_ui.ready)return FALSE;
    chat_ui.thread=CreateThread(NULL,0,chat_thread,NULL,0,&chat_ui.thread_id);
    BOOL ok=chat_ui.thread && WaitForSingleObject(chat_ui.ready,15000)==WAIT_OBJECT_0 && chat_ui.running;
    printf("CHAT_FRAME_UI ready=%s key=Y focus_unchanged=yes\n",ok ? "yes":"NO");fflush(NULL);return ok;
}
static void chat_ui_stop(void)
{
    if(chat_ui.thread) { PostThreadMessageW(chat_ui.thread_id,WM_QUIT,0,0);WaitForSingleObject(chat_ui.thread,5000);CloseHandle(chat_ui.thread);chat_ui.thread=NULL; }
    if(chat_ui.ready)CloseHandle(chat_ui.ready);chat_ui.ready=NULL;
    if(chat_ui.initialized)DeleteCriticalSection(&chat_ui.lock);chat_ui.initialized=FALSE;
}
