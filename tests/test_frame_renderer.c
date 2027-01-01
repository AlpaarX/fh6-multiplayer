/* Real hidden-window DX12 fixture. No game access, input, or focus changes. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#define COBJMACROS
#define WIDL_C_INLINE_WRAPPERS
#define INITGUID
#include <windows.h>
#include <dxgi1_4.h>
#include <d3d12.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
static volatile LONG stop_requested;
static BOOL foreground(DWORD pid) { (void)pid;return TRUE; }
#include "session/chat_ui.h"
static ID3D12Device *d;
static ID3D12CommandQueue *q;
static ID3D12CommandAllocator *a;
static ID3D12GraphicsCommandList *list;
static ID3D12DescriptorHeap *heap;
static ID3D12Fence *f;
static UINT64 value;
static IDXGISwapChain3 *swap;
static HWND window;
static BOOL use_present1;
static BOOL expect_trainer;
static DWORD WINAPI release_delayed_gpu(void *argument)
{ Sleep(800);ID3D12Fence_Signal((ID3D12Fence *)argument,1);return 0; }
static float expected_tag_x=.5f;
#define FX(call) do { HRESULT hr_=(call);if(FAILED(hr_)) { printf("FRAME_FIXTURE_ERROR line=%d hr=0x%08lx\n",__LINE__,(DWORD)hr_);return FALSE; } } while(0)
#define DROP(p) do { if(p)IUnknown_Release((IUnknown*)p); } while(0)
static D3D12_RESOURCE_BARRIER barrier(ID3D12Resource *r,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after)
{ D3D12_RESOURCE_BARRIER b={.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION};b.Transition.pResource=r;b.Transition.StateBefore=before;b.Transition.StateAfter=after;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;return b; }
static BOOL submit(void)
{
    FX(ID3D12GraphicsCommandList_Close(list));ID3D12CommandList *base=(ID3D12CommandList*)list;ID3D12CommandQueue_ExecuteCommandLists(q,1,&base);
    FX(ID3D12CommandQueue_Signal(q,f,++value));ULONGLONG start=GetTickCount64();
    while(ID3D12Fence_GetCompletedValue(f)<value) { if(GetTickCount64()-start>5000)return FALSE;Sleep(1); }return TRUE;
}
static BOOL render(BOOL expect_panel,BOOL expect_tag,BOOL save)
{
    ID3D12Resource *back=NULL,*readback=NULL;
    FX(IDXGISwapChain3_GetBuffer(swap,IDXGISwapChain3_GetCurrentBackBufferIndex(swap),&IID_ID3D12Resource,(void**)&back));
    D3D12_RESOURCE_DESC bd=ID3D12Resource_GetDesc(back);unsigned width=bd.Width,height=bd.Height;
    FX(ID3D12CommandAllocator_Reset(a));FX(ID3D12GraphicsCommandList_Reset(list,a,NULL));
    D3D12_RESOURCE_BARRIER b=barrier(back,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_RENDER_TARGET);ID3D12GraphicsCommandList_ResourceBarrier(list,1,&b);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv=ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(heap);ID3D12Device_CreateRenderTargetView(d,back,NULL,rtv);
    const float color[4]={0.05f,0.15f,0.25f,1};ID3D12GraphicsCommandList_ClearRenderTargetView(list,rtv,color,0,NULL);
    b=barrier(back,D3D12_RESOURCE_STATE_RENDER_TARGET,D3D12_RESOURCE_STATE_PRESENT);ID3D12GraphicsCommandList_ResourceBarrier(list,1,&b);if(!submit())return FALSE;
    if(use_present1) { DXGI_PRESENT_PARAMETERS present={0};FX(IDXGISwapChain3_Present1(swap,0,0,&present)); }
    else FX(IDXGISwapChain3_Present(swap,0,0));
    /* Read the presented buffer through a real GPU copy, not the shared atlas. */
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint;UINT rows;UINT64 row_bytes,total;
    ID3D12Device_GetCopyableFootprints(d,&bd,0,1,0,&footprint,&rows,&row_bytes,&total);
    D3D12_HEAP_PROPERTIES hp={.Type=D3D12_HEAP_TYPE_READBACK,.CreationNodeMask=1,.VisibleNodeMask=1};
    D3D12_RESOURCE_DESC rd={.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER,.Width=total,.Height=1,.DepthOrArraySize=1,.MipLevels=1,.SampleDesc={1,0},.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR};
    FX(ID3D12Device_CreateCommittedResource(d,&hp,D3D12_HEAP_FLAG_NONE,&rd,D3D12_RESOURCE_STATE_COPY_DEST,NULL,&IID_ID3D12Resource,(void**)&readback));
    FX(ID3D12CommandAllocator_Reset(a));FX(ID3D12GraphicsCommandList_Reset(list,a,NULL));
    b=barrier(back,D3D12_RESOURCE_STATE_PRESENT,D3D12_RESOURCE_STATE_COPY_SOURCE);ID3D12GraphicsCommandList_ResourceBarrier(list,1,&b);
    D3D12_TEXTURE_COPY_LOCATION src={.pResource=back,.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX},dst={.pResource=readback,.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,.PlacedFootprint=footprint};
    ID3D12GraphicsCommandList_CopyTextureRegion(list,&dst,0,0,0,&src,NULL);
    b=barrier(back,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_PRESENT);ID3D12GraphicsCommandList_ResourceBarrier(list,1,&b);if(!submit())return FALSE;
    unsigned char *pixels=NULL;FX(ID3D12Resource_Map(readback,0,NULL,(void**)&pixels));
    unsigned panel=0,tag=0,outside=0,trainer=0,green=0,white=0,dark=0;unsigned pitch=footprint.Footprint.RowPitch;unsigned char *background=pixels+pitch*(height-1);
    for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++) {
        unsigned char *p=pixels+y*pitch+4*x;
        if(memcmp(p,background,3)) {
            if(expect_trainer && x>=56 && x<796 && y>=24 && y<454) {
                ++trainer;if(p[1]>180 && p[0]<30 && p[2]<30)++green;
                if(p[0]>220 && p[1]>220 && p[2]>220)++white;
                if(p[0]<70 && p[1]<70 && p[2]<70)++dark;
            }
            else if(x>=width-780 && y>=24 && y<200)++panel;
            else if((float)x>=width*expected_tag_x-150 && (float)x<width*expected_tag_x+150 && y>=height/2-26 && y<height/2+2)++tag;
            else ++outside;
        }
    }
    if(expect_trainer)printf("TRAINER_GPU_PIXELS count=%u green=%u white=%u dark=%u\n",trainer,green,white,dark);
    BOOL ok=(expect_panel ? panel>100:panel==0) && (expect_tag ? tag>30:tag==0) && outside==0 && (!expect_trainer || (trainer>10000 && green>1000 && white<20000 && dark>100000));
    printf("FRAME_FIXTURE_READBACK panel=%u tag=%u outside=%u expected=%u/%u status=%u frames=%u error=0x%08x result=%s\n",panel,tag,outside,expect_panel,expect_tag,frame_host.view ? frame_host.view->status:0,frame_host.view ? frame_host.view->frames:0,frame_host.view ? frame_host.view->error:0,ok ? "PASS":"FAIL");
    if(save) {
        static unsigned saved;
        FILE *out=fopen(expect_trainer ? "recordings/trainer-frame-fixture.bmp":saved++ ? "recordings/frame-ui-players-fixture.bmp":"recordings/frame-ui-fixture.bmp","wb");
        BITMAPFILEHEADER header={.bfType=0x4d42,.bfOffBits=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER),.bfSize=sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+width*height*4};
        BITMAPINFOHEADER info={.biSize=sizeof(info),.biWidth=width,.biHeight=-(LONG)height,.biPlanes=1,.biBitCount=32,.biCompression=BI_RGB};
        if(out) { fwrite(&header,sizeof(header),1,out);fwrite(&info,sizeof(info),1,out);
            for(unsigned y=0;y<height;y++)for(unsigned x=0;x<width;x++) { unsigned char *p=pixels+y*pitch+4*x,bgra[4]={p[2],p[1],p[0],255};fwrite(bgra,4,1,out); }fclose(out); }
    }
    ID3D12Resource_Unmap(readback,0,NULL);DROP(readback);DROP(back);return ok;
}
static HANDLE lock_ready,lock_release;
static DWORD WINAPI hold_publication(void *unused)
{
    (void)unused;
    if(frame_ui_lock(frame_host.mutex,1000)) {
        SetEvent(lock_ready);WaitForSingleObject(lock_release,5000);ReleaseMutex(frame_host.mutex);
    }
    return 0;
}
static BOOL contention_fixture(void)
{
    BOOL ok=TRUE;lock_ready=CreateEventW(NULL,TRUE,FALSE,NULL);lock_release=CreateEventW(NULL,TRUE,FALSE,NULL);
    for(unsigned i=0;i<8 && ok;i++) {
        chat_ui.tag_valid=TRUE;chat_ui.tag_at=GetTickCount64();
        frame_host_tick(window,TRUE,(RECT){0,0,1600,900});ok=render(TRUE,TRUE,FALSE);
        ResetEvent(lock_ready);ResetEvent(lock_release);HANDLE thread=CreateThread(NULL,0,hold_publication,NULL,0,NULL);
        ok=thread && WaitForSingleObject(lock_ready,1000)==WAIT_OBJECT_0 && render(TRUE,TRUE,FALSE) && ok;
        SetEvent(lock_release);if(thread) { WaitForSingleObject(thread,5000);CloseHandle(thread); }
    }
    CloseHandle(lock_ready);CloseHandle(lock_release);
    printf("FRAME_FIXTURE_NO_FLICKER_DURING_PUBLICATION_CONTENTION=%s\n",ok ? "PASS":"FAIL");return ok;
}
static void set_pointer(void *where,const void *value)
{ uint64_t v=(UINT_PTR)value;memcpy(where,&v,8); }
static unsigned char *scene_object(SIZE_T bytes)
{ return VirtualAlloc(NULL,bytes,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE); }
static BOOL native_projection_fixture(void)
{
    /* Sparse fake engine with real readable/unreadable pages. The renderer
     * samples it through the same safe reader used in the actual game. */
    unsigned char *base=VirtualAlloc(NULL,0xb000000,MEM_RESERVE,PAGE_NOACCESS);
    unsigned char *app=scene_object(0x1000),*manager=scene_object(0x1000),*simulation=scene_object(0x1000),*array=scene_object(0x1000),*env=scene_object(0x1000),*camera=scene_object(0x1000),*owner=scene_object(0x8000),*physics=scene_object(0x1000);
    if(!base || !app || !manager || !simulation || !array || !env || !camera || !owner || !physics)return FALSE;
    if(!VirtualAlloc(base+0xa82a000,0x1000,MEM_COMMIT,PAGE_READWRITE) || !VirtualAlloc(base+0x64cb000,0x1000,MEM_COMMIT,PAGE_READWRITE) || !VirtualAlloc(base+0x64df000,0x1000,MEM_COMMIT,PAGE_READWRITE))return FALSE;
    set_pointer(base+0xa82a8c0,app);set_pointer(app+0x1d0,manager);set_pointer(manager+0x128,simulation);
    set_pointer(simulation,base+0x64b0cf0);set_pointer(simulation+0xe0,array);set_pointer(simulation+0xe8,array+8);set_pointer(array,env);
    set_pointer(env,base+0x64cbe50);set_pointer(base+0x64cbe50+0x40,base+0x56a680);set_pointer(env+0x150,camera);
    set_pointer(camera,base+0x64df160);set_pointer(base+0x64df160+0x1b8,base+0x2a44e10);
    set_pointer(owner,base+0x64a3d38);set_pointer(owner+0x7740,physics+0x530);set_pointer(physics+0x530,base+0x6c4b5f0);
    float frustum[16]={-500,250,1000,1,500,250,1000,1,-500,-250,1000,1,500,-250,1000,1};memcpy(camera+0x4b0,frustum,sizeof(frustum));
    float view[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};memcpy(camera+0x650,view,sizeof(view));
    float world[3]={0,-2.2f,10};memcpy(physics,world,sizeof(world));
    chat_ui.tag_base=(UINT_PTR)base;chat_ui.tag_owner=(UINT_PTR)owner;chat_ui.tag_at=GetTickCount64();
    frame_host_tick(window,TRUE,(RECT){0,0,1600,900});BOOL ok=render(TRUE,TRUE,FALSE);
    /* No host tick or atlas publication between these presents. */
    world[0]=3;memcpy(physics,world,sizeof(world));expected_tag_x=.8f;ok=render(TRUE,TRUE,FALSE) && ok;
    view[12]=-6;memcpy(camera+0x650,view,sizeof(view));expected_tag_x=.2f;ok=render(TRUE,TRUE,FALSE) && ok;
    set_pointer(physics+0x530,NULL);ok=render(TRUE,FALSE,FALSE) && ok;
    set_pointer(physics+0x530,base+0x6c4b5f0);
    frame_host.view->tag_source_at=GetTickCount64()-1000;ok=render(TRUE,FALSE,FALSE) && ok;
    chat_ui.tag_base=chat_ui.tag_owner=0;chat_ui.tag_valid=FALSE;expected_tag_x=.5f;
    void *objects[]={base,app,manager,simulation,array,env,camera,owner,physics};
    for(unsigned i=0;i<sizeof(objects)/sizeof(objects[0]);i++)VirtualFree(objects[i],0,MEM_RELEASE);
    printf("FRAME_FIXTURE_NATIVE_CAR_AND_CAMERA_MOVE_EVERY_PRESENT_WITHOUT_HOST_TICK=%s\n",ok ? "PASS":"FAIL");return ok;
}
static BOOL previous_renderer_fixture(void)
{
    WCHAR path[1024],name[80],lock_name[80];
    if(!GetEnvironmentVariableW(L"FH6MP_TEST_PREVIOUS_RENDERER",path,1024))return TRUE;
    swprintf(name,80,L"Local\\FH6MP.FrameUI.1.%lu",GetCurrentProcessId());
    swprintf(lock_name,80,L"Local\\FH6MP.FrameUI.Lock.1.%lu",GetCurrentProcessId());
    HANDLE lock=CreateMutexW(NULL,FALSE,lock_name);
    HANDLE map=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(FrameUI)-24,name);
    FrameUI *legacy=map ? MapViewOfFile(map,FILE_MAP_ALL_ACCESS,0,0,sizeof(FrameUI)-24):NULL;
    if(!lock || !legacy)return FALSE;
    legacy->magic=FRAME_UI_MAGIC;legacy->bytes=sizeof(FrameUI)-24;legacy->status=FRAME_UI_WAITING;
    if(!LoadLibraryW(path))return FALSE;
    ULONGLONG start=GetTickCount64();while(legacy->status==FRAME_UI_WAITING && GetTickCount64()-start<10000)Sleep(10);
    BOOL ok=legacy->status==FRAME_UI_HOOKED;
    printf("FRAME_FIXTURE_PREVIOUS_RELEASE_HOOKS_INSTALLED=%s\n",ok ? "PASS":"FAIL");
    /* Deliberately retain the old mapping and module: the real upgrade also
     * encounters a resident previous renderer in the same running game. */
    return ok;
}
static BOOL retired_reconnect_fixture(void)
{
    WCHAR directory[MAX_PATH],path[MAX_PATH];
    if(!GetTempPathW(MAX_PATH,directory))return FALSE;
    swprintf(path,MAX_PATH,L"%lsfh6-frame-%ls.dll",directory,FRAME_RENDERER_SHA);
    HMODULE module=GetModuleHandleW(path);
    FARPROC disable=module ? GetProcAddress(module,"FrameRendererDisable"):NULL;
    if(!disable)return FALSE;
    BOOL ok=TRUE;
    for(unsigned i=0;i<3 && ok;i++) {
        HANDLE thread=CreateThread(NULL,0,(LPTHREAD_START_ROUTINE)disable,NULL,0,NULL);DWORD result=99;
        ok=thread && WaitForSingleObject(thread,10000)==WAIT_OBJECT_0 && GetExitCodeThread(thread,&result) && !result;
        if(thread)CloseHandle(thread);
        chat_ui.tag_valid=TRUE;chat_ui.tag_at=GetTickCount64();
        frame_host_tick(window,TRUE,(RECT){0,0,1600,900});ok=render(FALSE,FALSE,FALSE) && ok;
        frame_host_stop();
        ok=frame_host_start(GetCurrentProcessId(),TRUE) && ok;
        chat_ui.tag_at=GetTickCount64();frame_host_tick(window,TRUE,(RECT){0,0,1600,900});
        ok=render(TRUE,TRUE,FALSE) && frame_host.view->frames>0 && ok;
    }
    printf("FRAME_FIXTURE_RETIRED_RESIDENT_RECONNECT_REENABLES_HOOKS=%s\n",ok ? "PASS":"FAIL");return ok;
}
static BOOL nonblocking_present_fixture(void)
{
    chat_ui.tag_valid=TRUE;chat_ui.tag_base=chat_ui.tag_owner=0;
    chat_ui.tag_x=.5f;chat_ui.tag_y=.5f;chat_ui.remote_present=TRUE;
    /* Warm both swap buffers, then stall only GPU execution. An overlay must
     * enqueue its work and return instead of waiting for this external gate. */
    for(unsigned i=0;i<3;i++) {
        chat_ui.tag_at=GetTickCount64();frame_host_tick(window,TRUE,(RECT){0,0,1600,900});
        if(!render(TRUE,TRUE,FALSE))return FALSE;
    }
    ID3D12Fence *gate=NULL;
    FX(ID3D12Device_CreateFence(d,0,D3D12_FENCE_FLAG_NONE,&IID_ID3D12Fence,(void **)&gate));
    HANDLE release=CreateThread(NULL,0,release_delayed_gpu,gate,0,NULL);if(!release) { DROP(gate);return FALSE; }
    FX(ID3D12CommandQueue_Wait(q,gate,1));
    ULONGLONG start=GetTickCount64();HRESULT hr=IDXGISwapChain3_Present(swap,0,0);
    ULONGLONG elapsed=GetTickCount64()-start;
    BOOL early=ID3D12Fence_GetCompletedValue(gate)==0;
    UINT nodes[2]={1,1};IUnknown *queues[2]={(IUnknown *)q,(IUnknown *)q};
    /* Resize must drain the pending overlay and release every backbuffer
     * reference. This is the lifecycle boundary allowed to wait for the GPU. */
    HRESULT resized=IDXGISwapChain3_ResizeBuffers1(swap,2,1600,900,DXGI_FORMAT_UNKNOWN,0,nodes,queues);
    WaitForSingleObject(release,5000);CloseHandle(release);
    FX(ID3D12CommandQueue_Signal(q,f,++value));
    start=GetTickCount64();while(ID3D12Fence_GetCompletedValue(f)<value && GetTickCount64()-start<5000)Sleep(1);
    BOOL ok=SUCCEEDED(hr) && SUCCEEDED(resized) && early && elapsed<500 && ID3D12Fence_GetCompletedValue(f)>=value;
    printf("FRAME_FIXTURE_NONBLOCKING_PRESENT=%s present_ms=%llu returned_before_gpu_release=%u\n",ok ? "PASS":"FAIL",elapsed,early);
    printf("FRAME_FIXTURE_PENDING_GPU_RESIZEBUFFERS1=%s hr=%08lx\n",SUCCEEDED(resized) ? "PASS":"FAIL",(unsigned long)resized);
    DROP(gate);return ok;
}
static BOOL run(void)
{
    IDXGIFactory4 *factory=NULL;IDXGISwapChain1 *s1=NULL;
    WNDCLASSW wc={.lpfnWndProc=DefWindowProcW,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"FH6MP.FrameFixture"};RegisterClassW(&wc);
    window=CreateWindowExW(WS_EX_NOACTIVATE,wc.lpszClassName,L"",WS_POPUP,0,0,1280,720,NULL,NULL,wc.hInstance,NULL);if(!window)return FALSE;
    FX(CreateDXGIFactory1(&IID_IDXGIFactory4,(void**)&factory));FX(D3D12CreateDevice(NULL,D3D_FEATURE_LEVEL_11_0,&IID_ID3D12Device,(void**)&d));
    D3D12_COMMAND_QUEUE_DESC qd={.Type=D3D12_COMMAND_LIST_TYPE_DIRECT};FX(ID3D12Device_CreateCommandQueue(d,&qd,&IID_ID3D12CommandQueue,(void**)&q));
    DXGI_SWAP_CHAIN_DESC1 sd={.Width=1280,.Height=720,.Format=DXGI_FORMAT_R8G8B8A8_UNORM,.SampleDesc={1,0},.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT,.BufferCount=2,.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD};
    FX(IDXGIFactory4_CreateSwapChainForHwnd(factory,(IUnknown*)q,window,&sd,NULL,NULL,&s1));FX(IDXGISwapChain1_QueryInterface(s1,&IID_IDXGISwapChain3,(void**)&swap));DROP(s1);DROP(factory);
    FX(ID3D12Device_CreateCommandAllocator(d,D3D12_COMMAND_LIST_TYPE_DIRECT,&IID_ID3D12CommandAllocator,(void**)&a));
    FX(ID3D12Device_CreateCommandList(d,0,D3D12_COMMAND_LIST_TYPE_DIRECT,a,NULL,&IID_ID3D12GraphicsCommandList,(void**)&list));FX(ID3D12GraphicsCommandList_Close(list));
    FX(ID3D12Device_CreateFence(d,0,D3D12_FENCE_FLAG_NONE,&IID_ID3D12Fence,(void**)&f));
    D3D12_DESCRIPTOR_HEAP_DESC hd={.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV,.NumDescriptors=1};FX(ID3D12Device_CreateDescriptorHeap(d,&hd,&IID_ID3D12DescriptorHeap,(void**)&heap));
    InitializeCriticalSection(&chat_ui.lock);chat_ui.initialized=TRUE;chat_ui.local_id=1;lstrcpyW(chat_ui.local_name,L"Linux Driver");
    chat_ui.font=CreateFontW(-17,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Arial");
    chat_ui_identity(1,2,(const unsigned char*)"Windows Driver",14,TRUE);chat_ui_notice(L"[SERVER] Server started.",RGB(255,225,70));
    chat_ui_received(2,(const unsigned char*)"Hello from inside the game frame!",33);
    chat_ui.tag_valid=TRUE;chat_ui.tag_at=GetTickCount64();chat_ui.tag_x=0.5f;chat_ui.tag_y=0.5f;
    if(!previous_renderer_fixture() || !frame_host_start(GetCurrentProcessId(),TRUE))return FALSE;
    ULONGLONG start=GetTickCount64();while(frame_host.view->status==FRAME_UI_WAITING && GetTickCount64()-start<10000)Sleep(10);
    printf("FRAME_FIXTURE_HOOK status=%u error=0x%08x\n",frame_host.view->status,frame_host.view->error);if(frame_host.view->status!=FRAME_UI_HOOKED)return FALSE;
    /* A fresh standalone process has never called chat_paint. Its memory DC
     * still has opaque white text backgrounds and the stock system font. */
    SetBkMode(frame_host.dc,OPAQUE);SetBkColor(frame_host.dc,RGB(255,255,255));
    trainer_ui.enabled=TRUE;trainer_ui.open=TRUE;expect_trainer=TRUE;chat_ui.tag_valid=FALSE;
    frame_host_tick(window,TRUE,(RECT){0,0,1280,720});BOOL ok=render(FALSE,FALSE,TRUE);
    ok=ok && GetBkMode(frame_host.dc)==OPAQUE;
    printf("TRAINER_FIXTURE_COLD_START_DARK_TEXT_BACKGROUNDS=%s\n",ok ? "PASS":"FAIL");
    trainer_ui.enabled=FALSE;trainer_ui.open=FALSE;expect_trainer=FALSE;chat_ui.tag_valid=TRUE;
    chat_ui.tag_at=GetTickCount64();frame_host_tick(window,TRUE,(RECT){0,0,1280,720});ok=render(TRUE,TRUE,TRUE) && ok;
    trainer_ui.enabled=TRUE;trainer_ui.open=TRUE;expect_trainer=TRUE;chat_ui.tag_valid=FALSE;
    frame_host_tick(window,TRUE,(RECT){0,0,1280,720});ok=render(FALSE,FALSE,TRUE) && ok;
    printf("TRAINER_FIXTURE_REAL_GPU_GREEN_HEADER_AND_CLOSE_RESTORES_CHAT=%s\n",ok ? "PASS":"FAIL");
    trainer_ui.enabled=FALSE;trainer_ui.open=FALSE;expect_trainer=FALSE;chat_ui.tag_valid=TRUE;chat_ui.tag_at=GetTickCount64();
    frame_host_tick(window,TRUE,(RECT){0,0,1280,720});ok=render(TRUE,TRUE,FALSE) && ok;
    use_present1=TRUE;
    chat_ui.players=TRUE;chat_ui.ping_valid=TRUE;chat_ui.ping=12;frame_host_tick(window,TRUE,(RECT){0,0,1280,720});ok=render(TRUE,FALSE,TRUE) && ok;
    frame_host_tick(window,FALSE,(RECT){0});ok=render(FALSE,FALSE,FALSE) && ok;
    FX(IDXGISwapChain3_ResizeBuffers(swap,0,1600,900,DXGI_FORMAT_UNKNOWN,0));
    chat_ui.players=FALSE;chat_ui.tag_at=GetTickCount64();frame_host_tick(window,TRUE,(RECT){0,0,1600,900});ok=render(TRUE,TRUE,FALSE) && ok;
    frame_host.view->heartbeat=GetTickCount64()-1000;ok=render(FALSE,FALSE,FALSE) && ok;
    frame_host_stop();ok=render(FALSE,FALSE,FALSE) && ok;
    if(!frame_host_start(GetCurrentProcessId(),TRUE))return FALSE;
    chat_ui.tag_at=GetTickCount64();frame_host_tick(window,TRUE,(RECT){0,0,1600,900});ok=render(TRUE,TRUE,FALSE) && ok;
    frame_host.view->window=0;ok=render(FALSE,FALSE,FALSE) && ok;
    chat_ui.tag_valid=FALSE;frame_host_tick(window,TRUE,(RECT){0,0,1600,900});ok=render(TRUE,FALSE,FALSE) && ok;
    ok=retired_reconnect_fixture() && ok;
    ok=contention_fixture() && ok;
    ok=native_projection_fixture() && ok;
    ok=nonblocking_present_fixture() && ok;
    frame_host_stop();
    return ok;
}
void entry(void)
{
    freopen("recordings/frame-ui-results.log","w",stdout);
    HWND before=GetForegroundWindow();BOOL ok=run();BOOL focus=GetForegroundWindow()==before;
    printf("FRAME_FIXTURE_GRAPHICS_CHAT_TAG_LIST_RESIZE_STALE_DISCONNECT_RECONNECT_PRESENT1=%s focus_unchanged=%s\n",ok ? "PASS":"FAIL",focus ? "yes":"NO");fflush(NULL);ExitProcess(ok && focus ? 0:1);
}
