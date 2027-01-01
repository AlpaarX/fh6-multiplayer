/* Exercise the actual Windows adapter with typed engine substitutes. This
 * executable neither finds nor opens the game. Native addresses cannot run. */
#include <stdint.h>
static uintptr_t fixture_address(unsigned);
static int read_word(void *,uintptr_t,uint64_t *);
static int read_policy(void *,uintptr_t,void *,unsigned);
#define ACCOUNT_NATIVE_ADDRESS(rva) fixture_address(rva)
#define ACCOUNT_NATIVE_WORD(context,address,value) read_word(context,address,value)
#define ACCOUNT_NATIVE_POLICY_READ(context,address,output,bytes) read_policy(context,address,output,bytes)
#define ACCOUNT_NATIVE_MAIN_THREAD() GetCurrentThreadId()
#define DllMain account_fixture_dllmain
#include "accounts/account_native.c"
#undef DllMain
#include <assert.h>
#include "account_bar_memory_fixture.h"
typedef struct { uintptr_t vtable;uint32_t refs,value;AccountStringSource *source; } Object;
static Object bar,profile,credit_property,name_property,xp_property;
static NativeWork *queued;
static unsigned cloned,destroyed,notified,allocated;
static char last_text[193];
static unsigned char context_available=1;
static unsigned char fake_available(void) { return context_available; }
static void *fake_current(unsigned slot) { assert(slot==1);return (void *)42; }
static void *fake_target(void) { return (void *)42; }
static void fake_base(void *p) { memset(p,0,0x20);((Object *)p)->refs=1; }
static void fake_base_destroy(void *p) { assert(((Object *)p)->refs==1); }
static void fake_notify(void *receiver,void *property,void *sender,void *args)
{
    assert(native_context() && receiver==sender && *(void **)((char *)args+0x20)==property);
    assert(((Object *)property)->refs==2);notified++;
}
static void fake_release(void *p)
{
    Object *o=p;assert(!o->refs);
    if(o->source)o->source->vtable->release(o->source);
    HeapFree(GetProcessHeap(),0,o);destroyed++;
}
static void **fake_box(void **out,const uint32_t *value)
{
    Object *o=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*o));assert(o);
    allocated++;
    o->refs=1;o->value=*value;*out=o;return out;
}
static void **fake_wrap(void **out,void **source)
{
    AccountStringSource *s=*source;assert(s && s->references==1);
    Object *o=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*o));assert(o);
    allocated++;
    o->refs=1;o->source=s;s->vtable->retain(s);
    strcpy(last_text,s->vtable->text(s));assert(strlen(s->vtable->text(s))<193);*out=o;return out;
}
static int read_policy(void *context,uintptr_t at,void *out,unsigned bytes)
{
    (void)context;
    if(bytes!=4 && bytes!=8 && bytes!=16)return 0;
    for(unsigned b=0;b<bytes;b++) {
        unsigned i=0;for(;i<words;i++)if(at+b>=memory[i].address && at+b<memory[i].address+8)break;
        if(i==words)return 0;
        ((unsigned char *)out)[b]=(unsigned char)(memory[i].value>>((at+b-memory[i].address)*8));
    }
    return 1;
}
static void policy_fixture(void)
{
    put(image+0xA810C20,0x150000);put(image+0xA810C28,0x1500A0);
    put(0x150004,0);put(0x150010,0x160000);put(0x150018,0x16003C);
    put(0x150054,UINT64_C(50000)<<32|1);put(0x150060,0x170000);put(0x150068,0x170014);
    for(unsigned i=0;i<3;i++)put(0x160004+i*20,(uint64_t)(i*15000)<<32|(i+1));
    put(0x170004,UINT64_C(50000)<<32|1);
}
static void fake_dispatch(void *container,unsigned char inline_allowed)
{
    assert(!inline_allowed && !queued);
    NativeWork **source=(void *)((char *)container+0x38);assert(*source==(void *)container);
    const typeof(work_vtable) *v=(*source)->vtable;unsigned char storage[0x38];
    NativeWork *temporary=v->clone(*source,storage);assert(temporary);cloned++;
    queued=v->clone(temporary,storage);assert(queued);cloned++;
    v->destroy(temporary,temporary!=(void *)storage);
    v->destroy(*source,*source!=container);*source=NULL;
}
static uintptr_t fixture_address(unsigned rva)
{
    switch(rva) {
    case 0x3D3CFE0:return (uintptr_t)fake_available;
    case 0x3C60150:return (uintptr_t)fake_current;
    case 0x3D354D0:return (uintptr_t)fake_target;
    case 0x441840:return (uintptr_t)fake_release;
    case 0x2F95C80:return (uintptr_t)fake_wrap;
    case 0x453AF0:return (uintptr_t)fake_box;
    case 0x3C4E260:return (uintptr_t)fake_base;
    case 0x3C4F490:return (uintptr_t)fake_base_destroy;
    case 0x3B9D7B0:return (uintptr_t)fake_notify;
    case 0x38D2730:return (uintptr_t)fake_dispatch;
    default:assert(0);return 0;
    }
}
static void **original_user(void **out,void *property,void *receiver)
{ (void)property;assert(receiver==&bar);native_retain(&profile);*out=&profile;return out; }
static void **original_credit(void **out,void *property,void *receiver)
{ (void)property;(void)receiver;uint32_t credit=17;return fake_box(out,&credit); }
static void **original_name(void **out,void *property,void *receiver)
{ (void)property;(void)receiver;*out=NULL;return out; }
static void **original_xp(void **out,void *property,void *receiver)
{
    (void)property;(void)receiver;uint32_t value=8000;return fake_box(out,&value);
}
static void run_queued(void)
{
    assert(queued);NativeWork *work=queued;queued=NULL;
    const typeof(work_vtable) *v=work->vtable;v->invoke(work);v->destroy(work,1);
    assert(!pending);
}
void entry(void)
{
    assert(metadata_writable(PAGE_READWRITE) && metadata_writable(PAGE_WRITECOPY));
    assert(!metadata_writable(PAGE_READONLY) && !metadata_writable(PAGE_EXECUTE_READWRITE) && !metadata_writable(PAGE_READWRITE|PAGE_GUARD));
    image=0x140000000;bar=(Object){.vtable=image+0x6D3B310,.refs=1};profile.refs=credit_property.refs=name_property.refs=xp_property.refs=1;
    fixture(image,(uintptr_t)&bar);policy_fixture();assert(!native_level_enabled && native_level_projection_enabled);
    properties.api=(AccountPropertyAPI){.retain=native_retain,.release=native_release,.box=native_box,.string=native_string,
        .notify=native_notify,.context=native_context,.is_bar=native_is_bar,.credits=original_credit,.user=original_user,
        .name=original_name,.credits_property=&credit_property,.name_property=&name_property,
        .xp=original_xp,.box_xp=native_mapped_xp_box,.xp_property=&xp_property};
    mutex=CreateMutexW(NULL,FALSE,NULL);assert(mutex);AccountShared state={.magic=ACCOUNT_SHARED_MAGIC,.bytes=sizeof(state)};shared=&state;
    unsigned char session[16]={1},room[16]={2};AccountSnapshot s={.schema=1,.revision=7,.credits=450,.xp=2000,.level=3,.xp_per_level=1000,.name="Server Racer"};
    memset(s.account,'a',64);assert(account_view_begin(&state.view,session,room,s.account));
    uint64_t now=GetTickCount64();assert(account_view_offer(&state.view,state.view.generation,session,&s,now));state.heartbeat=now;
    queue_update();queue_update();assert(cloned==2);run_queued();assert(properties.enabled && properties.bar==&bar && properties.profile==&profile);
    void *out;hook_user(&out,NULL,&bar);native_release(out);assert(bar.refs==2 && profile.refs==2);
    hook_credits(&out,NULL,&bar);assert(((Object *)out)->value==450);native_release(out);
    hook_name(&out,NULL,&profile);assert(((Object *)out)->source->references==1);native_release(out);
    void *xp=NULL;hook_xp(&xp,NULL,&profile);assert(((Object *)xp)->value==30000);native_release(xp);
    uint64_t updated=properties.view.updated;properties.view.updated=GetTickCount64()-ACCOUNT_VIEW_TTL-1;
    /* Reproduce the live expiry failure: the stock binding validator needs
     * a retained numeric object even when the server snapshot is unavailable.
     * Returning NULL here caused ACCESS_VIOLATION_READ at game RVA3C85F20. */
    hook_xp(&xp,NULL,&profile);assert(xp && ((Object *)xp)->value==0 && ((Object *)xp)->refs==1);
    native_release(xp);xp=NULL;properties.view.updated=updated;
    /* Missing or unusable public level policy must likewise emit base XP,
     * rather than NULL, stale server XP, or an incompletely mapped value. */
    AccountLevelPolicy *saved_policy=level_policy;assert(saved_policy);level_policy=NULL;
    hook_xp(&xp,NULL,&profile);assert(xp && ((Object *)xp)->value==0 && ((Object *)xp)->refs==1);
    native_release(xp);xp=NULL;level_policy=saved_policy;
    AccountLevelRange saved_range=level_policy->levels[properties.view.snapshot.level];
    level_policy->levels[properties.view.snapshot.level].end_exclusive=0;
    hook_xp(&xp,NULL,&profile);assert(xp && ((Object *)xp)->value==0 && ((Object *)xp)->refs==1);
    native_release(xp);xp=NULL;level_policy->levels[properties.view.snapshot.level]=saved_range;
    hook_xp(&xp,NULL,&profile);assert(xp && ((Object *)xp)->value==30000);
    native_release(xp);xp=NULL;
    Object other={.refs=1};hook_xp(&xp,NULL,&other);
    assert(((Object *)xp)->value==8000);native_release(xp);
    /* Work captures no stale data: a session leave before invocation wins. */
    queue_update();account_view_leave(&state.view);state.heartbeat=0;run_queued();
    assert(!properties.enabled && !properties.view.active && bar.refs==1 && profile.refs==1 && notified==6);
    hook_credits(&out,NULL,&bar);assert(((Object *)out)->value==17);native_release(out);
    assert(credit_property.refs==1 && name_property.refs==1 && xp_property.refs==1 && destroyed==allocated);
    assert(profile.value==0 && !converter_slot); /* No source fields or converter tables changed. */
    HeapFree(GetProcessHeap(),0,level_policy);level_policy=NULL;
    context_available=0;assert(!native_context());CloseHandle(mutex);
    puts("ACCOUNT_NATIVE_FIXTURE=PASS owner-bootstrap/queue/string-lifetime/stock-level-policy/numeric-expiry-and-policy-fallback/session-leave");
    ExitProcess(0);
}
