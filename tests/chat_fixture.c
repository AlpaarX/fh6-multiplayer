/* UI-only regression fixture: no game access and no keyboard hook installation. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
static volatile LONG stop_requested;
static BOOL foreground(DWORD pid)
{ DWORD actual=0;GetWindowThreadProcessId(GetForegroundWindow(),&actual);return actual==pid; }
#include "session/chat_ui.h"
/* Render to an offscreen bitmap; never focus a window or send input. */
static BOOL preview(void)
{
    InitializeCriticalSection(&chat_ui.lock);chat_ui.initialized=TRUE;
    lstrcpyW(chat_ui.local_name,L"Linux Driver");chat_ui.local_id=1;
    chat_ui_identity(1,2,(const unsigned char *)"Windows Driver",14,TRUE);
    chat_ui.font=CreateFontW(-17,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Arial");
    chat_ui_notice(L"[SERVER] Server started.",RGB(255,225,70));
    chat_ui_notice(L"[CONNECTION] Windows Driver (2) has connected!",RGB(100,235,110));
    chat_ui_received(2,(const unsigned char *)"Hello from Windows!",19);
    EnterCriticalSection(&chat_ui.lock);chat_append_locked(L"Ready to drive.",0,42,2);LeaveCriticalSection(&chat_ui.lock);
    HDC dc=CreateCompatibleDC(NULL);BITMAPINFO info={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=700,.biHeight=-180,.biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
    void *pixels=NULL;HBITMAP bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&pixels,NULL,0);HGDIOBJ previous=SelectObject(dc,bmp);
    chat_paint(dc,(RECT){0,0,700,180});GdiFlush();
    BITMAPFILEHEADER header={.bfType=0x4d42,.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER),.bfSize=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+700*180*4};
    FILE *out=fopen("recordings/chat-social-preview.bmp","wb");BOOL ok=out && pixels;
    if(out) { fwrite(&header,sizeof(header),1,out);fwrite(&info.bmiHeader,sizeof(BITMAPINFOHEADER),1,out);fwrite(pixels,700*180*4,1,out);fclose(out); }
    chat_ui_identity(1,2,(const unsigned char *)"Renamed",7,TRUE);
    ok=ok && !wcscmp(chat_ui.lines[2].speaker,L"Windows Driver");
    SelectObject(dc,previous);DeleteObject(bmp);DeleteDC(dc);DeleteObject(chat_ui.font);DeleteCriticalSection(&chat_ui.lock);chat_ui.initialized=FALSE;
    printf("CHAT_FIXTURE_SOCIAL_RENDER_AND_HISTORICAL_NAME=%s\n",ok ? "PASS":"FAIL");return ok;
}
static BOOL trainer_fixture(void)
{
    BOOL ok=!trainer_input(VK_F6,TRUE) && !trainer_ui.open;
    trainer_ui.enabled=TRUE;
    ok=trainer_input(VK_F6,TRUE) && trainer_ui.open && ok;
    trainer_input(VK_F6,TRUE);ok=ok && trainer_ui.open; /* OS repeat */
    trainer_input(VK_F6,FALSE);trainer_input(VK_F6,TRUE);ok=ok && !trainer_ui.open;
    trainer_input(VK_F6,FALSE);trainer_input(VK_F6,TRUE);trainer_input(VK_F6,FALSE);
    trainer_input(VK_UP,TRUE);ok=ok && trainer_ui.row==4;
    trainer_input(VK_DOWN,TRUE);ok=ok && trainer_ui.row==0;
    for(unsigned i=0;i<12;i++)trainer_input('9',TRUE);
    ok=ok && trainer_ui.money==999999999;
    trainer_input(VK_RETURN,TRUE);ok=ok && trainer_ui.pending==1 && trainer_ui.value==999999999 && trainer_ui.busy;
    trainer_input(VK_DOWN,TRUE);trainer_input(VK_RETURN,TRUE);ok=ok && trainer_ui.row==0 && trainer_ui.pending==1;
    trainer_ui.pending=0;trainer_ui.busy=FALSE;trainer_input(VK_DOWN,TRUE);trainer_ui.minutes=0;
    trainer_input(VK_LEFT,TRUE);ok=ok && trainer_ui.minutes==1425;
    trainer_input(VK_RIGHT,TRUE);ok=ok && trainer_ui.minutes==0;
    trainer_input(VK_DOWN,TRUE);trainer_input(VK_LEFT,TRUE);ok=ok && trainer_ui.weather==5;
    trainer_input(VK_RIGHT,TRUE);ok=ok && trainer_ui.weather==0;
    trainer_input(VK_ESCAPE,TRUE);ok=ok && !trainer_ui.open && trainer_input(VK_ESCAPE,FALSE);
    ok=ok && !trainer_input('W',TRUE) && !trainer_input('W',FALSE);
    printf("TRAINER_FIXTURE_F6_REPEAT_WRAP_RANGE_BUSY_AND_KEY_RELEASE=%s\n",ok ? "PASS":"FAIL");return ok;
}
void entry(void)
{
    HINSTANCE instance=GetModuleHandleW(NULL);HWND before=GetForegroundWindow();
    WNDCLASSW cls={.lpfnWndProc=DefWindowProcW,.hInstance=instance,.lpszClassName=L"FH6MPChatFixtureGame"};
    RegisterClassW(&cls);chat_ui.game_pid=GetCurrentProcessId();
    HWND owner=CreateWindowExW(WS_EX_NOACTIVATE,cls.lpszClassName,L"Chat fixture owner",WS_POPUP,20,20,640,480,NULL,NULL,instance,NULL);
    HWND render=CreateWindowExW(WS_EX_NOACTIVATE,cls.lpszClassName,L"Chat fixture owned render",WS_POPUP,30,30,800,600,owner,NULL,instance,NULL);
    HWND tiny=CreateWindowExW(WS_EX_NOACTIVATE,cls.lpszClassName,L"Chat fixture tiny utility",WS_POPUP,40,40,24,24,NULL,NULL,instance,NULL);
    HWND hidden=CreateWindowExW(WS_EX_NOACTIVATE,cls.lpszClassName,L"Chat fixture hidden utility",WS_POPUP,0,0,2000,1500,NULL,NULL,instance,NULL);
    HWND child=CreateWindowExW(0,L"STATIC",L"render child",WS_CHILD|WS_VISIBLE,0,0,100,100,render,NULL,instance,NULL);
    BOOL ok=owner && render && tiny && hidden && child;
    ShowWindow(owner,SW_SHOWNOACTIVATE);ShowWindow(render,SW_SHOWNOACTIVATE);ShowWindow(tiny,SW_SHOWNOACTIVATE);
    RECT rect;
    BOOL selected=ok && GetWindow(render,GW_OWNER)==owner && chat_select_game(child)==render && chat_select_game(NULL)==render;
    printf("CHAT_FIXTURE_OWNED_RENDER_AND_FOCUSED_CHILD=%s\n",selected ? "PASS":"FAIL");ok=ok && selected;
    BOOL rejected=!chat_game_rect(tiny,&rect) && !chat_game_rect(hidden,&rect);
    DWORD previous=chat_ui.game_pid;chat_ui.game_pid=0;rejected=rejected && !chat_game_rect(render,&rect);chat_ui.game_pid=previous;
    printf("CHAT_FIXTURE_REJECT_TINY_HIDDEN_OTHER_PID=%s\n",rejected ? "PASS":"FAIL");ok=ok && rejected;
    RECT monitor={-1600,100,-800,700};BOOL layout=chat_layout(monitor,8,&rect) && rect.left==-1580 && rect.top==124 && rect.right-rect.left==760 && rect.bottom-rect.top==262;
    RECT small={0,0,320,200};layout=layout && chat_layout(small,8,&rect) && rect.right==300 && rect.bottom==176;
    small.right=20;layout=layout && !chat_layout(small,0,&rect);
    printf("CHAT_FIXTURE_SMALL_AND_NEGATIVE_MONITOR_LAYOUT=%s\n",layout ? "PASS":"FAIL");ok=ok && layout;
    ShowWindow(render,SW_SHOWMINNOACTIVE);BOOL minimized=!chat_game_rect(render,&rect);
    printf("CHAT_FIXTURE_REJECT_MINIMIZED=%s\n",minimized ? "PASS":"FAIL");ok=ok && minimized;
    DestroyWindow(child);DestroyWindow(hidden);DestroyWindow(tiny);DestroyWindow(render);DestroyWindow(owner);
    BOOL focus=GetForegroundWindow()==before;printf("CHAT_FIXTURE_FOCUS_UNCHANGED=%s\n",focus ? "PASS":"FAIL");ok=ok && focus;
    ok=preview() && trainer_fixture() && ok;fflush(NULL);ExitProcess(ok ? 0:1);
}
