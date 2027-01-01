/* Bounded transparent getter observer. No native values, retains, notifications,
 * selection, save/garage mutations, executable code patches or vtable writes.
 * Code remains resident after the three mutable getter slots are restored. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#include "native/process_support.h"
#include "accounts/garage_probe_core.h"
typedef void **(*Getter)(void **,void *,void *);
static uintptr_t image;
static Getter *slots[3],originals[3];
static GarageProbeRow rows[3];
static GarageProbeStats stats[3];
static volatile LONG sequence,running,retired;
static int read_word(void *context,uintptr_t at,uint64_t *out)
{ (void)context;SIZE_T got=0;return ReadProcessMemory(GetCurrentProcess(),(void *)at,out,8,&got) && got==8; }
static DWORD owner_thread(void)
{
#ifdef GARAGE_PROBE_FIXTURE_THREAD
    return GARAGE_PROBE_FIXTURE_THREAD();
#else
    DWORD owner=0;SIZE_T got=0;
    return ReadProcessMemory(GetCurrentProcess(),(void *)(image+0xA96EEAC),&owner,4,&got) && got==4 ? owner:0;
#endif
}
static void **forward(unsigned index,void **out,void *property,void *receiver)
{
    InterlockedIncrement64((volatile LONG64 *)&stats[index].raw);
    void **result=originals[index](out,property,receiver);
    if(!InterlockedCompareExchange(&retired,0,0) && out && *out && receiver) {
        if(owner_thread()==GetCurrentThreadId()) {
            InterlockedIncrement64((volatile LONG64 *)&stats[index].owner);
            InterlockedIncrement(&sequence);
            if(!garage_probe_observe(&rows[index],image,(uintptr_t)receiver,(uintptr_t)*out,read_word,NULL))
                InterlockedIncrement64((volatile LONG64 *)&stats[index].rejected);
            InterlockedIncrement(&sequence);
        }
    } else if(!out || !*out || !receiver)InterlockedIncrement64((volatile LONG64 *)&stats[index].missing);
    return result;
}
static void **collection(void **out,void *property,void *receiver) { return forward(0,out,property,receiver); }
static void **groups(void **out,void *property,void *receiver) { return forward(1,out,property,receiver); }
static void **selected(void **out,void *property,void *receiver) { return forward(2,out,property,receiver); }
static Getter hooks[3]={collection,groups,selected};
static const uintptr_t descriptors[3][5]={
    {0xAB13800,0x4D6E250,0,0x65AC3E8,0xAB13A70},
    {0xAB13400,0x4D6EA00,0,0x651B420,0xAB13A70},
    {0xAB13980,0x4D70F20,0x4D96DB0,0x6C2AA28,0xAB13A70}};
static BOOL guard(void)
{
    HMODULE module=GetModuleHandleW(L"forzahorizon6.exe");WCHAR path[2048];BYTE digest[32];
    if(!module || !GetModuleFileNameW(module,path,2048) || !hash_file(path,digest) || memcmp(digest,expected_digest,32))return FALSE;
    image=(uintptr_t)module;
    IMAGE_DOS_HEADER *dos=(void *)image;IMAGE_NT_HEADERS64 *nt=(void *)(image+dos->e_lfanew);
    if(dos->e_magic!=IMAGE_DOS_SIGNATURE || nt->Signature!=IMAGE_NT_SIGNATURE ||
       nt->FileHeader.TimeDateStamp!=0x6ABA8552 || nt->OptionalHeader.SizeOfImage!=0xB3C0000)return FALSE;
    const unsigned offsets[5]={0,0x20,0x28,0x38,0x48};
    for(unsigned i=0;i<3;i++) {
        for(unsigned j=0;j<5;j++) {
            uint64_t actual=0;uintptr_t expected=j ? descriptors[i][j]:0x63F8CF8;
            if(expected)expected+=image;
            if(!read_word(NULL,image+descriptors[i][0]+offsets[j],&actual) || actual!=expected)return FALSE;
        }
        MEMORY_BASIC_INFORMATION info;
        slots[i]=(Getter *)(image+descriptors[i][0]+0x20);originals[i]=(Getter)(image+descriptors[i][1]);
        if(VirtualQuery(slots[i],&info,sizeof(info))!=sizeof(info) || info.State!=MEM_COMMIT ||
           (info.Protect!=PAGE_READWRITE && info.Protect!=PAGE_WRITECOPY))return FALSE;
    }
    return TRUE;
}
static DWORD WINAPI worker(void *unused)
{
    (void)unused;WCHAR name[96];swprintf(name,96,L"Local\\FH6GarageProbe-%lu",GetCurrentProcessId());
    HANDLE mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    GarageProbeShared *shared=mapping ? MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared)):NULL;
    if(!shared || shared->magic!=GARAGE_PROBE_MAGIC || shared->bytes!=sizeof(*shared))goto done;
    if(!guard()) { shared->error=1;shared->status=4;goto done; }
    InterlockedExchange(&retired,0);memset(rows,0,sizeof(rows));memset(stats,0,sizeof(stats));
    for(unsigned i=0;i<3;i++) {
        if(InterlockedCompareExchangePointer((void *volatile *)slots[i],(void *)hooks[i],(void *)originals[i])!=(void *)originals[i]) {
            shared->error=2;goto restore;
        }
    }
    shared->status=2;
    ULONGLONG start=GetTickCount64();
    while(GetTickCount64()-start<GARAGE_PROBE_SECONDS*1000ULL && shared->heartbeat && GetTickCount64()-shared->heartbeat<2000) {
        GarageProbeRow sample[3];LONG before=InterlockedCompareExchange(&sequence,0,0);
        if(!(before&1)) {
            memcpy(sample,rows,sizeof(sample));MemoryBarrier();
            if(before==InterlockedCompareExchange(&sequence,0,0))memcpy(shared->rows,sample,sizeof(sample));
        }
        for(unsigned i=0;i<3;i++) {
            shared->stats[i].raw=InterlockedCompareExchange64((volatile LONG64 *)&stats[i].raw,0,0);
            shared->stats[i].owner=InterlockedCompareExchange64((volatile LONG64 *)&stats[i].owner,0,0);
            shared->stats[i].missing=InterlockedCompareExchange64((volatile LONG64 *)&stats[i].missing,0,0);
            shared->stats[i].rejected=InterlockedCompareExchange64((volatile LONG64 *)&stats[i].rejected,0,0);
        }
        Sleep(50);
    }
restore:
    InterlockedExchange(&retired,1);
    for(unsigned i=0;i<3;i++)InterlockedCompareExchangePointer((void *volatile *)slots[i],(void *)originals[i],(void *)hooks[i]);
    shared->status=shared->error ? 4:3;
done:
    if(shared)UnmapViewOfFile(shared);if(mapping)CloseHandle(mapping);
    InterlockedExchange(&running,0);return 0;
}
__declspec(dllexport) DWORD WINAPI GarageProbeEnable(void *unused)
{
    (void)unused;if(InterlockedCompareExchange(&running,1,0))return 1;
    HANDLE thread=CreateThread(NULL,0,worker,NULL,0,NULL);
    if(!thread) { InterlockedExchange(&running,0);return 2; }
    CloseHandle(thread);return 0;
}
BOOL WINAPI DllMain(HINSTANCE module,DWORD reason,void *reserved)
{ (void)reserved;if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(module);GarageProbeEnable(NULL); }return TRUE; }
