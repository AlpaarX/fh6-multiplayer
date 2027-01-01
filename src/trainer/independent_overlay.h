#pragma once
/* A private, nonactivating layered window. It does not inject a renderer or
 * open another application's graphics mapping, hooks, windows or IPC. */
static struct {
    HANDLE thread,ready;DWORD thread_id,pid;HWND window;HHOOK keyboard;
    HDC dc;HBITMAP bitmap;HGDIOBJ previous;unsigned char *pixels;BOOL running;
} trainer_overlay;
static LRESULT CALLBACK trainer_overlay_keyboard(int code,WPARAM message,LPARAM argument)
{
    if(code==HC_ACTION) {
        KBDLLHOOKSTRUCT *event=(KBDLLHOOKSTRUCT *)argument;
        BOOL down=message==WM_KEYDOWN || message==WM_SYSKEYDOWN;
        BOOL available=foreground(trainer_overlay.pid) && !chat_ui.paused;
        if(available && event->vkCode==VK_F8) { if(down)InterlockedExchange(&stop_requested,1);return 1; }
        EnterCriticalSection(&chat_ui.lock);
        BOOL was_open=trainer_ui.open;
        BOOL consumed=(!down || available) && trainer_input(event->vkCode,down);
        BOOL opened=!was_open && trainer_ui.open;
        LeaveCriticalSection(&chat_ui.lock);
        /* Own keyboard priority only while our menu is open. A later-started
         * overlay can otherwise consume our menu's typing before it reaches us. */
        if(opened) {
            HHOOK previous=trainer_overlay.keyboard;
            HHOOK replacement=SetWindowsHookExW(WH_KEYBOARD_LL,trainer_overlay_keyboard,GetModuleHandleW(NULL),0);
            if(replacement) { trainer_overlay.keyboard=replacement;UnhookWindowsHookEx(previous); }
        }
        if(consumed)return 1;
    }
    return CallNextHookEx(trainer_overlay.keyboard,code,message,argument);
}
static BOOL trainer_overlay_image(POINT destination)
{
    RECT atlas={0,0,1024,1024};HBRUSH clear=CreateSolidBrush(RGB(1,2,3));FillRect(trainer_overlay.dc,&atlas,clear);DeleteObject(clear);
    EnterCriticalSection(&chat_ui.lock);trainer_paint(trainer_overlay.dc);LeaveCriticalSection(&chat_ui.lock);GdiFlush();
    for(unsigned y=512;y<942;y++)for(unsigned x=0;x<740;x++) {
        unsigned char *p=trainer_overlay.pixels+(y*1024+x)*4;
        unsigned alpha=(p[0]==3 && p[1]==2 && p[2]==1) ? 0:(p[0]==0 && p[1]==202 && p[2]==0) ? 255:235;
        for(unsigned c=0;c<3;c++)p[c]=(unsigned char)((p[c]*alpha+127)/255);p[3]=(unsigned char)alpha;
    }
    POINT source={0,512};SIZE size={740,430};
    BLENDFUNCTION blend={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    return UpdateLayeredWindow(trainer_overlay.window,NULL,&destination,&size,trainer_overlay.dc,&source,0,&blend,ULW_ALPHA);
}
static void trainer_overlay_draw(void)
{
    EnterCriticalSection(&chat_ui.lock);BOOL open=trainer_ui.open;LeaveCriticalSection(&chat_ui.lock);
    HWND game=chat_select_game(GetForegroundWindow());RECT area;
    if(!open || chat_ui.paused || !foreground(trainer_overlay.pid) || !game || !chat_game_rect(game,&area)) {
        ShowWindow(trainer_overlay.window,SW_HIDE);return;
    }
    POINT destination={area.left+56,area.top+24};
    if(trainer_overlay_image(destination))SetWindowPos(trainer_overlay.window,HWND_TOPMOST,destination.x,destination.y,740,430,SWP_NOACTIVATE|SWP_SHOWWINDOW);
}
static LRESULT CALLBACK trainer_overlay_procedure(HWND window,UINT message,WPARAM w,LPARAM l)
{
    if(message==WM_TIMER) { trainer_overlay_draw();return 0; }
    if(message==WM_APP+1)return trainer_overlay_image((POINT){0,0});
    if(message==WM_NCHITTEST)return HTTRANSPARENT;
    if(message==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    return DefWindowProcW(window,message,w,l);
}
static DWORD WINAPI trainer_overlay_thread(void *unused)
{
    (void)unused;HINSTANCE instance=GetModuleHandleW(NULL);
    WNDCLASSW cls={.lpfnWndProc=trainer_overlay_procedure,.hInstance=instance,.lpszClassName=L"ForzaTrainer.PrivateOverlay"};RegisterClassW(&cls);
    trainer_overlay.dc=CreateCompatibleDC(NULL);
    BITMAPINFO info={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=1024,.biHeight=-1024,.biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
    trainer_overlay.bitmap=CreateDIBSection(trainer_overlay.dc,&info,DIB_RGB_COLORS,(void **)&trainer_overlay.pixels,NULL,0);
    if(trainer_overlay.bitmap)trainer_overlay.previous=SelectObject(trainer_overlay.dc,trainer_overlay.bitmap);
    trainer_overlay.window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOPMOST|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
        cls.lpszClassName,L"Forza Trainer",WS_POPUP,0,0,740,430,NULL,NULL,instance,NULL);
    trainer_overlay.keyboard=SetWindowsHookExW(WH_KEYBOARD_LL,trainer_overlay_keyboard,instance,0);
    trainer_overlay.running=trainer_overlay.dc && trainer_overlay.bitmap && trainer_overlay.window && trainer_overlay.keyboard;
    if(trainer_overlay.running)trainer_overlay.running=SetTimer(trainer_overlay.window,1,33,NULL)!=0;
    SetEvent(trainer_overlay.ready);
    if(trainer_overlay.running) { MSG message;while(GetMessageW(&message,NULL,0,0)>0) { TranslateMessage(&message);DispatchMessageW(&message); } }
    if(trainer_overlay.keyboard)UnhookWindowsHookEx(trainer_overlay.keyboard);
    if(trainer_overlay.window)DestroyWindow(trainer_overlay.window);
    if(trainer_overlay.previous)SelectObject(trainer_overlay.dc,trainer_overlay.previous);
    if(trainer_overlay.bitmap)DeleteObject(trainer_overlay.bitmap);if(trainer_overlay.dc)DeleteDC(trainer_overlay.dc);
    trainer_overlay.running=FALSE;return 0;
}
static BOOL trainer_overlay_start(DWORD pid)
{
    memset(&chat_ui,0,sizeof(chat_ui));InitializeCriticalSection(&chat_ui.lock);chat_ui.initialized=TRUE;
    chat_ui.game_pid=pid;trainer_overlay.pid=pid;
    trainer_overlay.ready=CreateEventW(NULL,TRUE,FALSE,NULL);if(!trainer_overlay.ready)return FALSE;
    trainer_overlay.thread=CreateThread(NULL,0,trainer_overlay_thread,NULL,0,&trainer_overlay.thread_id);
    return trainer_overlay.thread && WaitForSingleObject(trainer_overlay.ready,15000)==WAIT_OBJECT_0 && trainer_overlay.running;
}
static void trainer_overlay_stop(void)
{
    if(trainer_overlay.thread) {
        PostThreadMessageW(trainer_overlay.thread_id,WM_QUIT,0,0);WaitForSingleObject(trainer_overlay.thread,INFINITE);CloseHandle(trainer_overlay.thread);
    }
    if(trainer_overlay.ready)CloseHandle(trainer_overlay.ready);
    if(chat_ui.initialized)DeleteCriticalSection(&chat_ui.lock);
    memset(&trainer_overlay,0,sizeof(trainer_overlay));memset(&chat_ui,0,sizeof(chat_ui));
}
