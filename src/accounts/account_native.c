/* Native pause-header presentation. No save fields or game code are patched.
 * Only verified property getter slots are interposed. DLL remains resident.
 * Object ownership/notifications/string creation run on the verified UI context. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#include "native/process_support.h"
#include "accounts/account_properties.h"
#include "accounts/account_string.h"
#include "accounts/account_shared.h"
#include "accounts/account_bar_locator.h"
#include "accounts/account_level.h"
#include "accounts/account_level_policy.h"
enum { native_level_projection_enabled=1 };
#ifdef ACCOUNT_NATIVE_FIXTURE_LEVEL
enum { native_level_enabled=1 };
#else
/* Quarantined after the live level trial exited the game. The name/money
 * adapter passed live acceptance. Do not enable level hooks in a game build. */
enum { native_level_enabled=0 };
#endif
static uintptr_t image;
#ifndef ACCOUNT_NATIVE_ADDRESS
#define ACCOUNT_NATIVE_ADDRESS(rva) (image+(rva))
#endif
static AccountProperties properties;
static AccountShared *shared;
static HANDLE mapping,mutex;
static volatile LONG pending,installed,retired,worker_running;
static volatile LONG64 credits_reads,name_reads;
static AccountGetter *slots[4];
static AccountGetter originals[4];
static uintptr_t xp_box_table[11]; /* Native RTTI locator + exact ten-entry UInt vtable. */
static void *native_string_type;
typedef void **(*AccountConverter)(void *,void **,void *,void *,void *);
static AccountConverter *converter_slot,original_converter;
static AccountLevelPolicy *level_policy;
static int native_context(void)
{
    if(!((unsigned char (*)(void))(ACCOUNT_NATIVE_ADDRESS(0x3D3CFE0)))())return 0;
    return ((void *(*)(unsigned))(ACCOUNT_NATIVE_ADDRESS(0x3C60150)))(1)==((void *(*)(void))(ACCOUNT_NATIVE_ADDRESS(0x3D354D0)))();
}
static int native_bar_read(void *context,uintptr_t address,uint64_t *value)
{
    (void)context;
#ifdef ACCOUNT_NATIVE_WORD
    return ACCOUNT_NATIVE_WORD(context,address,value);
#else
    SIZE_T bytes=0;return ReadProcessMemory(GetCurrentProcess(),(void *)address,value,8,&bytes) && bytes==8;
#endif
}
static void *native_find_bar(void)
{
    DWORD owning_thread=0;
#ifdef ACCOUNT_NATIVE_MAIN_THREAD
    owning_thread=ACCOUNT_NATIVE_MAIN_THREAD();
#else
    SIZE_T bytes=0;
    if(!ReadProcessMemory(GetCurrentProcess(),(void *)(image+0xA96EEAC),&owning_thread,4,&bytes) || bytes!=4)return NULL;
#endif
    /* Registration mutates this registry only on its verified OS owner thread;
     * the non-owner path in 2fc7bf0 queues to that same dispatcher. Require both
     * UI TLS context and OS owner identity before traversing/retaining a source. */
    if(!native_context() || GetCurrentThreadId()!=owning_thread)return NULL;
    AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));if(!search)return NULL;
    search->base=image;search->read=native_bar_read;
    void *bar=account_bar_locate(search) ? (void *)search->bar:NULL;
    HeapFree(GetProcessHeap(),0,search);return bar;
}
static void native_retain(void *p) { if(p)++*(uint32_t *)((char *)p+8); }
static void native_release(void *p)
{ if(p && !--*(uint32_t *)((char *)p+8))((void (*)(void *))(ACCOUNT_NATIVE_ADDRESS(0x441840)))(p); }
static int native_is_bar(void *p) { return p && *(uintptr_t *)p==image+0x6D3B310; }
static void source_dispose(AccountStringSource *s) { HeapFree(GetProcessHeap(),0,s); }
static void **native_string(void **out,const char *name)
{
    AccountStringSource *s=HeapAlloc(GetProcessHeap(),0,sizeof(*s));
    if(!s) { *out=NULL;return out; }
    if(!account_string_init(s,name,source_dispose)) { HeapFree(GetProcessHeap(),0,s);*out=NULL;return out; }
    void *source=s;void **result=((void **(*)(void **,void **))(ACCOUNT_NATIVE_ADDRESS(0x2F95C80)))(out,&source);
    account_string_release(s);return result;
}
static void **native_box(void **out,const uint32_t *value)
{ return ((void **(*)(void **,const uint32_t *))(ACCOUNT_NATIVE_ADDRESS(0x453AF0)))(out,value); }
static int native_policy_read(void *context,uintptr_t address,void *output,unsigned bytes)
{
    (void)context;
#ifdef ACCOUNT_NATIVE_POLICY_READ
    return ACCOUNT_NATIVE_POLICY_READ(context,address,output,bytes);
#else
    SIZE_T count=0;return ReadProcessMemory(GetCurrentProcess(),(void *)address,output,bytes,&count) && count==bytes;
#endif
}
static BOOL native_policy_load(void)
{
    if(level_policy)return TRUE;
    AccountLevelPolicy *first=HeapAlloc(GetProcessHeap(),0,sizeof(*first)),*second=HeapAlloc(GetProcessHeap(),0,sizeof(*second));
    BOOL ok=first && second && account_level_policy_read(first,native_policy_read,NULL,image) &&
        account_level_policy_read(second,native_policy_read,NULL,image) && !memcmp(first,second,sizeof(*first));
    if(second)HeapFree(GetProcessHeap(),0,second);
    if(ok)level_policy=first;else if(first)HeapFree(GetProcessHeap(),0,first);
    return ok;
}
static void **native_mapped_xp_box(void **out,const uint32_t *value)
{
    (void)value;uint32_t input=0;
    /* An unavailable projection still needs a numeric binding value. NULL is
     * not an empty UInt: native binding evaluation dereferences its state.
     * Zero uses the native base level without exposing stale server XP. */
    if(level_policy && account_properties_current(&properties,GetTickCount64()))
        account_level_policy_input(level_policy,&properties.view.snapshot,&input);
    /* Existing, live-proven numeric box factory. The native converter, native
     * boxed-value vtables, public thresholds and saved XP are unchanged. */
    return native_box(out,&input);
}
static void **native_xp_box(void **out,const uint32_t *value)
{
    /* Same native allocation/base construction/payload as 385cee0. A private
     * copy of the exact native UInt vtable marks provenance without changing
     * the UInt type, layout, equality, unboxing, RTTI or deleting destructor. */
    void *object=((void *(*)(size_t,void *))(ACCOUNT_NATIVE_ADDRESS(0x3C4FA00)))(0x28,(void *)(image+0xA9DC820));
    if(object) {
        ((void (*)(void *))(ACCOUNT_NATIVE_ADDRESS(0x3C4E260)))(object);
        *(void **)object=xp_box_table+1;memcpy((char *)object+0x20,value,4);
    }
    *out=object;return out;
}
static void native_notify(void *receiver,void *property)
{
    unsigned char args[0x28]={0};
    ((void (*)(void *))(ACCOUNT_NATIVE_ADDRESS(0x3C4E260)))(args);
    *(uintptr_t *)args=image+0x63F8D38;memcpy(args+0x20,&property,8);native_retain(property);
    ((void (*)(void *,void *,void *,void *))(ACCOUNT_NATIVE_ADDRESS(0x3B9D7B0)))(receiver,property,receiver,args);
    native_release(property);((void (*)(void *))(ACCOUNT_NATIVE_ADDRESS(0x3C4F490)))(args);
}
static void **hook_credits(void **out,void *property,void *receiver)
{
    if(properties.enabled && native_context() && native_is_bar(receiver)) {
        void *profile=NULL;account_properties_user(&properties,&profile,properties.api.user_property,receiver);native_release(profile);
        InterlockedIncrement64(&credits_reads);
    }
    return account_properties_credits(&properties,out,property,receiver,GetTickCount64());
}
static void **hook_user(void **out,void *property,void *receiver)
{ return account_properties_user(&properties,out,property,receiver); }
static void **hook_name(void **out,void *property,void *receiver)
{
    if(properties.enabled && native_context() && receiver && receiver==properties.profile)
        InterlockedIncrement64(&name_reads);
    return account_properties_name(&properties,out,property,receiver,GetTickCount64());
}
static void **hook_xp(void **out,void *property,void *receiver)
{ return account_properties_xp(&properties,out,property,receiver,GetTickCount64()); }
static void **hook_converter(void *receiver,void **out,void *input,void *target,void *parameter)
{
    if(properties.enabled && native_context() && receiver && input &&
       *(uintptr_t *)receiver==image+0x6D42E08) {
        char text[16];unsigned mode;memcpy(&mode,(char *)receiver+0x28,4);
        if(account_level_text(&properties.view,*(void **)input==xp_box_table+1,
                              target==native_string_type,mode,GetTickCount64(),text))
            return native_string(out,text);
    }
    return original_converter(receiver,out,input,target,parameter);
}
/* Native deferred-work callable ABI: clone / empty / invoke / type / destroy.
 * It carries no UI pointers. At execution it reads the latest locked account
 * session, so queued work cannot resurrect an old producer/session/revision. */
typedef struct NativeWork { const void *vtable; } NativeWork;
static NativeWork *work_clone(NativeWork *,void *);
static void work_empty(NativeWork *w) { (void)w; }
static void work_invoke(NativeWork *w)
{
    (void)w;AccountView view={0};BOOL live=FALSE;
    if(WaitForSingleObject(mutex,10)==WAIT_OBJECT_0) {
        ULONGLONG now=GetTickCount64();
        live=!retired && shared->magic==ACCOUNT_SHARED_MAGIC && shared->bytes==sizeof(*shared) &&
            shared->heartbeat && now>=shared->heartbeat && now-shared->heartbeat<=ACCOUNT_VIEW_TTL;
        if(live)view=shared->view;ReleaseMutex(mutex);
    }
    if(native_context()) {
        properties.enabled=live;
        if(live && view.active && !properties.bar) {
            void *bar=native_find_bar();
            if(bar) {
                void *profile=NULL;
                account_properties_user(&properties,&profile,properties.api.user_property,bar);
                native_release(profile);
            }
        }
        if(live && view.active && properties.bar && native_level_projection_enabled)native_policy_load();
        account_properties_apply(&properties,&view,GetTickCount64());
        if(!live)account_properties_disable(&properties);
        if(WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) {
            shared->status=live ? (view.active && !properties.bar ? 4:2):3;++shared->applies;
            shared->credits_reads=(uint64_t)credits_reads;shared->name_reads=(uint64_t)name_reads;ReleaseMutex(mutex);
        }
    }
    InterlockedExchange(&pending,0);
}
static const void *work_type(NativeWork *w) { (void)w;return &work_type; }
static void work_destroy(NativeWork *w,unsigned char free_memory)
{ if(free_memory)HeapFree(GetProcessHeap(),0,w); }
static const struct {
    NativeWork *(*clone)(NativeWork *,void *);void (*empty)(NativeWork *);
    void (*invoke)(NativeWork *);const void *(*type)(NativeWork *);void (*destroy)(NativeWork *,unsigned char);
} work_vtable={work_clone,work_empty,work_invoke,work_type,work_destroy};
static NativeWork *work_clone(NativeWork *source,void *buffer)
{
    (void)source;(void)buffer;NativeWork *w=HeapAlloc(GetProcessHeap(),0,sizeof(*w));
    if(w)w->vtable=&work_vtable;return w;
}
static void queue_update(void)
{
    if(InterlockedCompareExchange(&pending,1,0))return;
    /* The source callable is inline at the container start. The native wrapper
     * passes destroy(false) only for this exact address; a separate stack
     * object's address would incorrectly request heap destruction. */
    struct { NativeWork inline_work;unsigned char storage[0x30];NativeWork *work; } function={.inline_work={&work_vtable}};
    function.work=&function.inline_work;
    ((void (*)(void *,unsigned char))(ACCOUNT_NATIVE_ADDRESS(0x38D2730)))(&function,0);
}
static int metadata_writable(DWORD protection)
{ return protection==PAGE_READWRITE || protection==PAGE_WRITECOPY; }
static int native_guard(void)
{
    WCHAR path[MAX_PATH];BYTE digest[32];image=(uintptr_t)GetModuleHandleW(NULL);
    if(!GetModuleFileNameW(NULL,path,MAX_PATH) || !hash_file(path,digest) || memcmp(digest,expected_digest,32))return 0;
    IMAGE_DOS_HEADER *dos=(void *)image;if(dos->e_magic!=IMAGE_DOS_SIGNATURE)return 0;
    IMAGE_NT_HEADERS64 *nt=(void *)(image+dos->e_lfanew);
    if(nt->Signature!=IMAGE_NT_SIGNATURE || nt->OptionalHeader.SizeOfImage!=0xB3C0000)return 0;
    /* Live metadata must match every registration field before any mutation. */
    static const uintptr_t rows[4][6]={
        {0xA9B8560,0x39A3EB0,0x39B0200,0x6518720,0xA9B8EF0,0},
        {0xA9B84E0,0x39A4BC0,0x39B0D30,0x6CFA1F8,0xA9B8EF0,0},
        {0xAA851D0,0x4306830,0x4314520,0x6E551B8,0xAA89DB0,0},
        {0xA98FC40,0x385CEE0,0x3865090,0x64C7240,0xAA89DB0,0xA9DC820}};
    for(unsigned i=0;i<((native_level_enabled || native_level_projection_enabled) ? 4u:3u);i++) {
        uintptr_t *p=(void *)(image+rows[i][0]);MEMORY_BASIC_INFORMATION info;
        if(!VirtualQuery(p,&info,sizeof(info)) || info.State!=MEM_COMMIT || !metadata_writable(info.Protect) ||
           p[0]!=image+0x63F8CF8 || p[4]!=image+rows[i][1] || p[5]!=image+rows[i][2] ||
           p[7]!=image+rows[i][3] || p[9]!=image+rows[i][4] || (rows[i][5] && p[8]!=image+rows[i][5]))return 0;
        slots[i]=(AccountGetter *)(p+4);originals[i]=(AccountGetter)(image+rows[i][1]);
    }
    if(!native_level_enabled)return 1;
    static const uintptr_t box[11]={0x80A48F8,0x43F310,0x468DB0,0x3C83A10,0x2FC0A30,0x46B380,
        0x417760,0x443D40,0x430050,0x430050,0x2FBD8E0};
    for(unsigned i=0;i<11;i++) {
        uintptr_t p=*(uintptr_t *)(image+0x6C175F0+i*8);
        if(p!=image+box[i])return 0;xp_box_table[i]=p;
    }
    native_string_type=*(void **)(image+0xAA85210);
    uintptr_t *conversion=(void *)(image+0x6D42E08);MEMORY_BASIC_INFORMATION info;
    if(!native_string_type || !VirtualQuery(conversion,&info,sizeof(info)) || info.State!=MEM_COMMIT ||
       !(info.Protect==PAGE_READONLY || metadata_writable(info.Protect)) ||
       conversion[0]!=image+0x39BE060 || conversion[1]!=image+0x2F95C60 || conversion[2]!=image+0x4EB55C)return 0;
    converter_slot=(AccountConverter *)conversion;original_converter=(AccountConverter)(image+0x39BE060);
    return 1;
}
static BOOL converter_exchange(AccountConverter replacement,AccountConverter expected)
{
    if(!converter_slot)return FALSE;
    MEMORY_BASIC_INFORMATION info;if(!VirtualQuery(converter_slot,&info,sizeof(info)))return FALSE;
    DWORD old=0,ignored=0;BOOL protect=!metadata_writable(info.Protect);
    if(protect && (info.Protect!=PAGE_READONLY || !VirtualProtect(converter_slot,8,PAGE_READWRITE,&old)))return FALSE;
    BOOL ok=InterlockedCompareExchangePointer((void *volatile *)converter_slot,(void *)replacement,(void *)expected)==(void *)expected;
    if(protect && !VirtualProtect(converter_slot,8,old,&ignored))ok=FALSE;
    return ok;
}
static void restore_slots(void)
{
    AccountGetter hooks[4]={hook_credits,hook_user,hook_name,hook_xp};
    for(unsigned i=0;i<((native_level_enabled || native_level_projection_enabled) ? 4u:3u);i++)if(slots[i])
        InterlockedCompareExchangePointer((void *volatile *)slots[i],(void *)originals[i],(void *)hooks[i]);
    if(converter_slot)converter_exchange(original_converter,hook_converter);
    InterlockedExchange(&installed,0);
}
static DWORD worker_failed(DWORD error)
{
    if(shared) {
        if(WaitForSingleObject(mutex,1000)==WAIT_OBJECT_0) { shared->error=error;ReleaseMutex(mutex); }
        UnmapViewOfFile(shared);shared=NULL;
    }
    if(mapping) { CloseHandle(mapping);mapping=NULL; }
    if(mutex) { CloseHandle(mutex);mutex=NULL; }
    InterlockedExchange(&worker_running,0);return error;
}
static DWORD WINAPI native_worker(void *unused)
{
    (void)unused;WCHAR name[80],lock[80];account_shared_names(GetCurrentProcessId(),name,lock);
    mutex=OpenMutexW(SYNCHRONIZE|MUTEX_MODIFY_STATE,FALSE,lock);
    mapping=OpenFileMappingW(FILE_MAP_ALL_ACCESS,FALSE,name);
    if(!mutex || !mapping)return worker_failed(ERROR_NOT_READY);
    shared=MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(*shared));if(!shared)return worker_failed(ERROR_NOT_READY);
    if(!native_guard())return worker_failed(ERROR_REVISION_MISMATCH);
    properties.api=(AccountPropertyAPI){.retain=native_retain,.release=native_release,.box=native_box,.string=native_string,
        .notify=native_notify,.context=native_context,.is_bar=native_is_bar,.credits=originals[0],.user=originals[1],.name=originals[2],
        .credits_property=(void *)(image+0xA9B8560),.user_property=(void *)(image+0xA9B84E0),.name_property=(void *)(image+0xAA851D0),
        .xp=(native_level_enabled || native_level_projection_enabled) ? originals[3]:NULL,
        .box_xp=native_level_enabled ? native_xp_box:native_level_projection_enabled ? native_mapped_xp_box:NULL,
        .xp_property=(native_level_enabled || native_level_projection_enabled) ? (void *)(image+0xA98FC40):NULL};
    if(native_level_enabled && !converter_exchange(hook_converter,original_converter)) { restore_slots();return worker_failed(ERROR_BUSY); }
    AccountGetter hooks[4]={hook_credits,hook_user,hook_name,hook_xp};
    for(unsigned i=0;i<((native_level_enabled || native_level_projection_enabled) ? 4u:3u);i++)if(InterlockedCompareExchangePointer((void *volatile *)slots[i],(void *)hooks[i],(void *)originals[i])!=(void *)originals[i]) {
        restore_slots();return worker_failed(ERROR_BUSY);
    }
    InterlockedExchange(&installed,1);
    for(;;) {
        queue_update();Sleep(100);
        BOOL gone=FALSE;
        if(WaitForSingleObject(mutex,0)==WAIT_OBJECT_0) {
            ULONGLONG now=GetTickCount64();
            gone=shared->status==3 && (!shared->heartbeat || (now>=shared->heartbeat && now-shared->heartbeat>ACCOUNT_VIEW_TTL));
            ReleaseMutex(mutex);
        }
        if((retired || gone) && !pending) { restore_slots();break; }
    }
    UnmapViewOfFile(shared);shared=NULL;CloseHandle(mapping);mapping=NULL;CloseHandle(mutex);mutex=NULL;
    InterlockedExchange(&worker_running,0);
    return 0;
}
__declspec(dllexport) DWORD WINAPI AccountBridgeDisable(void *unused)
{ (void)unused;InterlockedExchange(&retired,1);return 0; }
__declspec(dllexport) DWORD WINAPI AccountBridgeEnable(void *unused)
{
    (void)unused;
    if(InterlockedCompareExchange(&worker_running,1,0))return retired ? ERROR_BUSY:0;
    InterlockedExchange(&retired,0);HANDLE thread=CreateThread(NULL,0,native_worker,NULL,0,NULL);
    if(!thread) { InterlockedExchange(&worker_running,0);return GetLastError(); }
    CloseHandle(thread);return 0;
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,void *reserved)
{
    (void)reserved;
    if(reason==DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(instance);AccountBridgeEnable(NULL); }
    return TRUE;
}
