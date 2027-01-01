/* One bounded UI-context inventory observation. No metadata hooks, collection
 * writes, notifications, selections, save writes or game inputs. Permanent DLL. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include "native/process_support.h"
#include "accounts/account_bar_locator.h"
#include "accounts/garage_rows_shared.h"
static uintptr_t image;
static GarageRowsShared *shared;
static volatile LONG running,pending,retired;
static ULONGLONG started;
#ifndef GARAGE_ROWS_ADDRESS
#define GARAGE_ROWS_ADDRESS(rva) (image+(rva))
#endif
static int word(void *unused,uintptr_t at,uint64_t *out)
{ (void)unused;SIZE_T bytes=0;return ReadProcessMemory(GetCurrentProcess(),(void *)at,out,8,&bytes) && bytes==8; }
static int context(void *unused)
{
#ifdef GARAGE_ROWS_CONTEXT
    return GARAGE_ROWS_CONTEXT(unused);
#else
    (void)unused;DWORD owner=0;SIZE_T bytes=0;
    if(!ReadProcessMemory(GetCurrentProcess(),(void *)(image+0xA96EEAC),&owner,4,&bytes) || bytes!=4 || owner!=GetCurrentThreadId())return 0;
    if(!((unsigned char (*)(void))(GARAGE_ROWS_ADDRESS(0x3D3CFE0)))())return 0;
    return ((void *(*)(unsigned))(GARAGE_ROWS_ADDRESS(0x3C60150)))(1)==
           ((void *(*)(void))(GARAGE_ROWS_ADDRESS(0x3D354D0)))();
#endif
}
static void release(void *unused,void *p)
{ (void)unused;if(p && !--*(uint32_t *)((char *)p+8))((void (*)(void *))(GARAGE_ROWS_ADDRESS(0x441840)))(p); }
static int count(void *unused,void *collection,uint32_t *out)
{
    (void)unused;
    if(*(uintptr_t *)collection!=image+0x7031DB0 || *(uintptr_t *)((char *)collection+0x28)!=image+0x7031E30)return 0;
    *out=((uint32_t (*)(void *))(GARAGE_ROWS_ADDRESS(0x4EB450)))((char *)collection+0x28);
    return *out<=GARAGE_ROWS_LIMIT;
}
static int get(void *unused,void *collection,uint32_t index,void **out)
{
    (void)unused;
    if(GetTickCount64()-started>100)return 0;
    void **returned=((void **(*)(void *,void **,uint32_t))(GARAGE_ROWS_ADDRESS(0x4DAC00)))((char *)collection+0x28,out,index);
    return returned==out && *out;
}
static int kind(void *unused,void *row)
{
    (void)unused;
    /* Other exact native types remain uninspected; this observation exports
     * aggregate counts only. No inference that other rows are owned cars. */
    return *(uintptr_t *)row==image+0x6E25248 ? 1:0;
}
static int model(void *unused,void *row,uint32_t *out)
{
    (void)unused;
    if(*(uintptr_t *)row!=image+0x6E25248)return 0;
    *out=((uint32_t (*)(void *,const char *))(GARAGE_ROWS_ADDRESS(0x30B3B70)))(row,(const char *)(image+0x64802F8));return *out!=0;
}
typedef struct Work { const void *vtable; } Work;
static Work *clone(Work *,void *);
static void empty(Work *w) { (void)w; }
static void invoke(Work *w)
{
    (void)w;uint32_t error=1;GarageRowsResult result={0};
    ULONGLONG now=GetTickCount64(),heartbeat=shared->heartbeat;
    if(!retired && heartbeat && now>=heartbeat && now-heartbeat<2000 && context(NULL)) {
        AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));
        if(search) {
            search->base=image;search->read=word;search->garage=1;
            if(account_bar_locate(search)) {
                void *page=(void *)search->bar,*collection=NULL;
                ++*(uint32_t *)((char *)page+8);
                ((void **(*)(void **,void *,void *))(GARAGE_ROWS_ADDRESS(0x4D6E250)))(&collection,(void *)(image+0xAB13800),page);
                if(collection) {
                    GarageRowsAPI api={context,count,get,kind,model,release,NULL};started=GetTickCount64();
                    error=garage_rows_observe(&api,collection,3176,&result) ? 0:3;
                    release(NULL,collection);
                } else error=2;
                release(NULL,page);
            } else error=2;
            HeapFree(GetProcessHeap(),0,search);
        }
    }
    shared->result=result;shared->error=error;MemoryBarrier();InterlockedExchange((volatile LONG *)&shared->status,error ? 4:3);
    InterlockedExchange(&pending,0);
}
static const void *type(Work *w) { (void)w;return &type; }
static void destroy(Work *w,unsigned char free_memory) { if(free_memory)HeapFree(GetProcessHeap(),0,w); }
static const struct {
    Work *(*clone)(Work *,void *);void (*empty)(Work *);void (*invoke)(Work *);
    const void *(*type)(Work *);void (*destroy)(Work *,unsigned char);
} table={clone,empty,invoke,type,destroy};
static Work *clone(Work *w,void *buffer)
{ (void)w;(void)buffer;Work *copy=HeapAlloc(GetProcessHeap(),0,sizeof(*copy));if(copy)copy->vtable=&table;return copy; }
static BOOL guard(void)
{
    WCHAR path[2048];BYTE digest[32];image=(uintptr_t)GetModuleHandleW(NULL);
    if(!GetModuleFileNameW(NULL,path,2048) || !hash_file(path,digest) || memcmp(digest,expected_digest,32))return FALSE;
    IMAGE_DOS_HEADER *dos=(void *)image;IMAGE_NT_HEADERS64 *nt=(void *)(image+dos->e_lfanew);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || nt->Signature!=IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp!=0x6ABA8552 || nt->OptionalHeader.SizeOfImage!=0xB3C0000)return FALSE;
    static const uintptr_t checks[][2]={
        {0xAB13800,0x63F8CF8},{0xAB13820,0x4D6E250},{0xAB13828,0},
        {0xAB13838,0x65AC3E8},{0xAB13848,0xAB13A70},
        {0x7031E68,0x4DAC00},{0x7031E78,0x4EB450},{0x6E252E8,0x30B3B70}};
    for(unsigned i=0;i<sizeof(checks)/sizeof(checks[0]);i++) {
        uint64_t actual=0,expected=checks[i][1] ? image+checks[i][1]:0;
        if(!word(NULL,image+checks[i][0],&actual) || actual!=expected)return FALSE;
    }
    return TRUE;
}
static DWORD WINAPI worker(void *unused)
{
    (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6GarageRows-%lu",GetCurrentProcessId());
    HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
    if(!shared || shared->magic!=GARAGE_ROWS_MAGIC || shared->bytes!=sizeof(*shared))goto done;
    if(!guard()) { shared->error=4;shared->status=4;goto done; }
    InterlockedExchange(&retired,0);InterlockedExchange(&pending,1);shared->status=2;
    struct { Work inline_work;unsigned char storage[0x30];Work *work; } function={.inline_work={&table}};
    function.work=&function.inline_work;
    ((void (*)(void *,unsigned char))(GARAGE_ROWS_ADDRESS(0x38D2730)))(&function,0);
    ULONGLONG start=GetTickCount64();
    while(pending) {
        ULONGLONG now=GetTickCount64(),heartbeat=shared->heartbeat;
        if(now-start>GARAGE_ROWS_SECONDS*1000ULL || !heartbeat || now<heartbeat || now-heartbeat>2000)InterlockedExchange(&retired,1);
        Sleep(20);
    }
done:
    if(shared)UnmapViewOfFile(shared);shared=NULL;if(mapping)CloseHandle(mapping);
    InterlockedExchange(&running,0);return 0;
}
__declspec(dllexport) DWORD WINAPI GarageRowsEnable(void *unused)
{
    (void)unused;if(InterlockedCompareExchange(&running,1,0))return 1;
    HANDLE thread=CreateThread(NULL,0,worker,NULL,0,NULL);
    if(!thread) { InterlockedExchange(&running,0);return 2; }CloseHandle(thread);return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved)
{ (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);GarageRowsEnable(NULL); }return TRUE; }
