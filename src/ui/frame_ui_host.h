#pragma once
#include <tlhelp32.h>
#include "ui/frame_ui.h"
#include "build/frame_renderer_blob.h"
static struct {
    HANDLE mapping,mutex;FrameUI *view;HDC dc;HBITMAP bitmap;HGDIOBJ previous;unsigned char *pixels;
} frame_host;
static BOOL frame_retire_previous(DWORD pid,const WCHAR *current,ULONG_PTR *resident)
{
    *resident=0;
    HANDLE modules=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);if(modules==INVALID_HANDLE_VALUE)return FALSE;
    struct { ULONG_PTR entry; } targets[8];unsigned count=0;BOOL ok=TRUE;
    MODULEENTRY32W module={.dwSize=sizeof(module)};
    if(Module32FirstW(modules,&module))do {
        if(wcsncmp(module.szModule,L"fh6-frame-",10))continue;
        if(!lstrcmpiW(module.szExePath,current)) { *resident=(ULONG_PTR)module.modBaseAddr;continue; }
        /* Map only for export lookup: do not run another renderer in the helper. */
        HMODULE image=LoadLibraryExW(module.szExePath,NULL,DONT_RESOLVE_DLL_REFERENCES);
        FARPROC disable=image ? GetProcAddress(image,"FrameRendererDisable"):NULL;
        if(disable) {
            if(count==8)ok=FALSE;
            else targets[count++].entry=(ULONG_PTR)module.modBaseAddr+(ULONG_PTR)disable-(ULONG_PTR)image;
        } else if(lstrcmpiW(module.szModule,L"fh6-frame-dac273818a2fc560b7759bce6a708afdcc9a9bdaec4d9671fb42345e1d99c491.dll")) {
            /* The one pre-release diagnostic above was already retired and
             * verified restored. Unknown old renderers require a game restart. */
            ok=FALSE;
        }
        if(image)FreeLibrary(image);
    } while(Module32NextW(modules,&module));
    CloseHandle(modules);if(!ok)return FALSE;
    if(!count)return TRUE;
    HANDLE process=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_WRITE|PROCESS_VM_READ,FALSE,pid);if(!process)return FALSE;
    for(unsigned i=0;i<count && ok;i++) {
        HANDLE thread=CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)targets[i].entry,NULL,0,NULL);DWORD result=99;
        ok=thread && WaitForSingleObject(thread,10000)==WAIT_OBJECT_0 && GetExitCodeThread(thread,&result) && result==0;
        if(thread)CloseHandle(thread);
    }
    CloseHandle(process);printf("FRAME_UI previous_renderers_retired=%u result=%s\n",count,ok ? "PASS":"FAIL");fflush(NULL);return ok;
}
static BOOL frame_inject(DWORD pid)
{
    WCHAR directory[MAX_PATH],path[MAX_PATH];
    DWORD n=GetTempPathW(MAX_PATH,directory);if(!n || n+90>=MAX_PATH)return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-frame-%ls.dll",directory,FRAME_RENDERER_SHA);
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
    BOOL exact=FALSE;
    if(file!=INVALID_HANDLE_VALUE) {
        DWORD size=GetFileSize(file,NULL),read=0;unsigned char *existing=HeapAlloc(GetProcessHeap(),0,sizeof(frame_renderer_blob));
        exact=existing && size==sizeof(frame_renderer_blob) && ReadFile(file,existing,size,&read,NULL) && read==size && !memcmp(existing,frame_renderer_blob,size);
        if(existing)HeapFree(GetProcessHeap(),0,existing);CloseHandle(file);
        if(!exact)return FALSE; /* Never replace an unknown or loaded image. */
    } else {
        file=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(file==INVALID_HANDLE_VALUE)return FALSE;
        DWORD written=0;BOOL ok=WriteFile(file,frame_renderer_blob,sizeof(frame_renderer_blob),&written,NULL) && written==sizeof(frame_renderer_blob);
        CloseHandle(file);if(!ok)return FALSE;
    }
    ULONG_PTR resident=0;
    if(!frame_retire_previous(pid,path,&resident))return FALSE;
    if(resident) {
        HMODULE image=LoadLibraryExW(path,NULL,DONT_RESOLVE_DLL_REFERENCES);
        FARPROC enable=image ? GetProcAddress(image,"FrameRendererEnable"):NULL;
        ULONG_PTR entry=enable ? resident+(ULONG_PTR)enable-(ULONG_PTR)image:0;
        if(image)FreeLibrary(image);
        if(!entry) { puts("FRAME_UI resume=unsupported resident_renderer=yes");fflush(NULL);return FALSE; }
        HANDLE process=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_WRITE|PROCESS_VM_READ,FALSE,pid);
        if(!process)return FALSE;
        HANDLE thread=CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)entry,NULL,0,NULL);DWORD result=99;
        DWORD create_error=thread ? 0:GetLastError(),waited=thread ? WaitForSingleObject(thread,10000):WAIT_FAILED;
        BOOL got=thread && GetExitCodeThread(thread,&result);
        BOOL ok=thread && waited==WAIT_OBJECT_0 && got && result==0;
        printf("FRAME_RESUME target=%llx thread=%s create_error=%lu wait=%lu exit_read=%u exit=%lu\n",
            (unsigned long long)entry,thread ? "yes":"no",create_error,waited,(unsigned)got,result);fflush(NULL);
        if(thread)CloseHandle(thread);CloseHandle(process);
        printf("FRAME_UI resume=%s resident_renderer=yes\n",ok ? "PASS":"FAIL");fflush(NULL);return ok;
    }
    /* Resolve the real containing module (LoadLibraryW may forward to KernelBase).
     * Never assume DLL addresses match between the helper and the game. */
    HMODULE local=NULL;FARPROC load=GetProcAddress(GetModuleHandleW(L"kernel32.dll"),"LoadLibraryW");
    if(!load || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCWSTR)load,&local))return FALSE;
    WCHAR local_path[MAX_PATH];if(!GetModuleFileNameW(local,local_path,MAX_PATH))return FALSE;
    WCHAR *basename=wcsrchr(local_path,L'\\');basename=basename ? basename+1:local_path;
    ULONG_PTR remote_load=0;HANDLE modules=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE,pid);
    if(modules==INVALID_HANDLE_VALUE)return FALSE;
    MODULEENTRY32W module={.dwSize=sizeof(module)};
    if(Module32FirstW(modules,&module))do {
        if(!lstrcmpiW(module.szModule,basename) && (ULONG_PTR)load-(ULONG_PTR)local<module.modBaseSize) {
            remote_load=(ULONG_PTR)module.modBaseAddr+(ULONG_PTR)load-(ULONG_PTR)local;break;
        }
    } while(Module32NextW(modules,&module));
    CloseHandle(modules);if(!remote_load)return FALSE;
    HANDLE process=OpenProcess(PROCESS_CREATE_THREAD|PROCESS_QUERY_INFORMATION|PROCESS_VM_OPERATION|PROCESS_VM_WRITE|PROCESS_VM_READ,FALSE,pid);if(!process)return FALSE;
    SIZE_T bytes=(wcslen(path)+1)*sizeof(WCHAR),written=0;
    void *remote=VirtualAllocEx(process,NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    BOOL ok=remote && WriteProcessMemory(process,remote,path,bytes,&written) && written==bytes;
    HANDLE thread=ok ? CreateRemoteThread(process,NULL,0,(LPTHREAD_START_ROUTINE)remote_load,remote,0,NULL):NULL;
    BOOL finished=thread && WaitForSingleObject(thread,5000)==WAIT_OBJECT_0;
    DWORD code=0;ok=finished && GetExitCodeThread(thread,&code) && code;
    /* A timed-out loader may still read its path; retain that small allocation. */
    if(remote && (!thread || finished))VirtualFreeEx(process,remote,0,MEM_RELEASE);
    if(thread)CloseHandle(thread);CloseHandle(process);return ok;
}
static BOOL frame_host_start(DWORD pid,BOOL inject)
{
    WCHAR name[80],lock_name[80];frame_ui_names(pid,name,lock_name);
    frame_host.mutex=CreateMutexW(NULL,FALSE,lock_name);
    frame_host.mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(FrameUI),name);
    if(!frame_host.mapping || !frame_host.mutex)return FALSE;
    frame_host.view=MapViewOfFile(frame_host.mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(FrameUI));if(!frame_host.view)return FALSE;
    if(!frame_ui_lock(frame_host.mutex,1000))return FALSE;
    memset(frame_host.view,0,sizeof(FrameUI));frame_host.view->magic=FRAME_UI_MAGIC;frame_host.view->bytes=sizeof(FrameUI);frame_host.view->status=FRAME_UI_WAITING;
    ReleaseMutex(frame_host.mutex);
    frame_host.dc=CreateCompatibleDC(NULL);
    BITMAPINFO info={.bmiHeader={.biSize=sizeof(BITMAPINFOHEADER),.biWidth=FRAME_UI_WIDTH,.biHeight=-FRAME_UI_HEIGHT,.biPlanes=1,.biBitCount=32,.biCompression=BI_RGB}};
    frame_host.bitmap=CreateDIBSection(frame_host.dc,&info,DIB_RGB_COLORS,(void**)&frame_host.pixels,NULL,0);
    if(!frame_host.dc || !frame_host.bitmap)return FALSE;
    frame_host.previous=SelectObject(frame_host.dc,frame_host.bitmap);
    BOOL ok=!inject || frame_inject(pid);
    printf("FRAME_UI loader=%s game_pid=%lu desktop_overlay=no\n",ok ? "ready":"FAILED",pid);fflush(NULL);return ok;
}
static void frame_host_tick(HWND game,BOOL visible,RECT area)
{
    if(!frame_host.view || !frame_host.pixels)return;
    unsigned lines;BOOL tag;float tag_x,tag_y;
    EnterCriticalSection(&chat_ui.lock);lines=chat_ui.players ? 3:chat_ui.line_count;
    tag=(chat_ui.tag_owner || chat_ui.tag_valid) && chat_ui.remote_present && !chat_ui.players && GetTickCount64()-chat_ui.tag_at<250;
    tag_x=chat_ui.tag_x;tag_y=chat_ui.tag_y;LeaveCriticalSection(&chat_ui.lock);
    RECT placement={0};if(!visible || !chat_layout(area,lines,&placement))visible=FALSE;
    int width=placement.right-placement.left,height=placement.bottom-placement.top;
    /* Clear the atlas, then paint the existing Unicode/GDI text into it. */
    HBRUSH clear=CreateSolidBrush(RGB(1,2,3));RECT atlas={0,0,FRAME_UI_WIDTH,FRAME_UI_HEIGHT};FillRect(frame_host.dc,&atlas,clear);DeleteObject(clear);
    if(visible && !trainer_ui.enabled) {
        chat_paint(frame_host.dc,(RECT){0,0,width,height});
        if(tag) {
            WCHAR label[100];EnterCriticalSection(&chat_ui.lock);
            swprintf(label,100,L"%ls (%u)",chat_ui.remote_name[0] ? chat_ui.remote_name:L"Player",chat_ui.remote_id);LeaveCriticalSection(&chat_ui.lock);
            chat_outlined(frame_host.dc,label,(RECT){0,FRAME_UI_TAG_Y,300,FRAME_UI_TAG_Y+28},DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX,RGB(255,255,255));
        }
    }
    EnterCriticalSection(&chat_ui.lock);
    BOOL trainer_visible=visible && trainer_ui.enabled && trainer_ui.open;
    if(trainer_visible)trainer_paint(frame_host.dc);
    LeaveCriticalSection(&chat_ui.lock);
    GdiFlush();
    for(unsigned i=0;i<FRAME_UI_BYTES;i+=4) {
        unsigned char *p=frame_host.pixels+i;p[3]=(p[0]==3 && p[1]==2 && p[2]==1) ? 0:255;
        if(i/4/FRAME_UI_WIDTH>=TRAINER_ATLAS_Y && p[3] && !(p[0]==0 && p[1]==202 && p[2]==0))p[3]=235;
    }
    if(!frame_ui_lock(frame_host.mutex,0))return;
    FrameUI *v=frame_host.view;v->heartbeat=GetTickCount64();v->window=(UINT_PTR)game;v->visible=visible;
    chat_ui.rendering=v->status==FRAME_UI_DRAWING;
    v->trainer_visible=trainer_visible;v->panel_width=width;v->panel_height=height;v->tag_visible=visible && tag;v->tag_x=tag_x;v->tag_y=tag_y;
    EnterCriticalSection(&chat_ui.lock);v->tag_base=chat_ui.tag_base;v->tag_owner=chat_ui.tag_owner;v->tag_source_at=chat_ui.tag_at;LeaveCriticalSection(&chat_ui.lock);
    memcpy(v->pixels,frame_host.pixels,FRAME_UI_BYTES);
    static unsigned previous=0;if(previous!=v->status) { previous=v->status;printf("FRAME_UI status=%u frames=%u error=0x%08x\n",v->status,v->frames,v->error);fflush(NULL); }
    ReleaseMutex(frame_host.mutex);
}
static void frame_host_stop(void)
{
    if(frame_host.view && frame_ui_lock(frame_host.mutex,1000)) { frame_host.view->visible=FALSE;frame_host.view->heartbeat=0;ReleaseMutex(frame_host.mutex); }
    if(frame_host.dc && frame_host.previous)SelectObject(frame_host.dc,frame_host.previous);
    if(frame_host.bitmap)DeleteObject(frame_host.bitmap);if(frame_host.dc)DeleteDC(frame_host.dc);
    if(frame_host.view)UnmapViewOfFile(frame_host.view);if(frame_host.mapping)CloseHandle(frame_host.mapping);if(frame_host.mutex)CloseHandle(frame_host.mutex);
    memset(&frame_host,0,sizeof(frame_host));
}
