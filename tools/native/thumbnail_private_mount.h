#pragma once
/* Isolated diagnostic backup, not production. Native owner-thread calls only.
 * Mounts one new prefix through the game's registry; never changes an existing
 * filesystem's flags/index. Caller must close even when open reports failure.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <string.h>
#ifndef GPM_FAST_VERIFY
#define GPM_FAST_VERIFY 0
#endif
#ifndef GPM_READ_OBSERVE
#define GPM_READ_OBSERVE(bytes) ((void)(bytes))
#endif
#ifndef GPM_NATIVE_ADDRESS
#define GPM_NATIVE_ADDRESS(image,rva) ((image)+(rva))
#endif

static const char gpm_prefix[]="game:\\media\\fh6mp_live\\";
static const char gpm_base[]="C:\\users\\steamuser\\AppData\\Local\\Temp\\ForteTemp.scratch\\fh6mp_preview\\";
typedef struct { unsigned char bytes[32]; } GpmString;
typedef struct {
    uint32_t count,own,prefix_count; uint64_t sum,xor_value;
} GpmSnapshot;
typedef struct {
    uintptr_t image,manager,filesystem;
    GpmSnapshot before,during,after;
    uint32_t error,registered,removed,released;
    uint32_t refs_initial,refs_mounted,refs_after;
    unsigned char flags_initial[2],flags_after[2];
    char prefix[64]; /* Empty retains the diagnostic/default prefix contract. */
} ThumbnailPrivateMount;
static const char *gpm_state_prefix(const ThumbnailPrivateMount *state)
{ return state->prefix[0] ? state->prefix:gpm_prefix; }
static int gpm_prefix_valid(const char *prefix)
{
    static const char root[]="game:\\media\\fh6mp_";
    if(!prefix)return 0;
    size_t length=0;while(length<64 && prefix[length])++length;
    if(length<=sizeof(root) || length>63 || memcmp(prefix,root,sizeof(root)-1) || prefix[length-1]!='\\')return 0;
    /* Restrict native routing to private path components. No dots, escapes,
     * drive/scheme changes, empty components or parent traversal are allowed. */
    for(size_t i=sizeof(root)-1;i<length;i++) {
        unsigned char c=(unsigned char)prefix[i];
        if(c=='\\') {if(i==sizeof(root)-1 || prefix[i-1]=='\\')return 0;continue;}
        if(!((c>='a' && c<='z') || (c>='A' && c<='Z') ||
             (c>='0' && c<='9') || c=='_' || c=='-'))return 0;
    }
    return 1;
}
static int gpm_read(uintptr_t p,void *out,SIZE_T n)
{
    SIZE_T got=0;
    if(p<0x10000 || p>=UINT64_C(0x800000000000) || n>4096 ||
       n>UINT64_C(0x800000000000)-p)return 0;
    GPM_READ_OBSERVE(n);
    return ReadProcessMemory(GetCurrentProcess(),(void *)p,out,n,&got) && got==n;
}
static uintptr_t gpm_q(uintptr_t p)
{ uintptr_t value=0;gpm_read(p,&value,8);return value; }
static uint32_t gpm_u(uintptr_t p)
{ uint32_t value=0;gpm_read(p,&value,4);return value; }
static int gpm_guard(uintptr_t image)
{
#ifdef GPM_NATIVE_GUARD
    return GPM_NATIVE_GUARD(image);
#else
    static const struct {uint32_t rva;unsigned char head[16];} guards[]={
        {0x2bbf910,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x48}},
        {0x2bf5690,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x20,0x4c}},
        {0x2bf6630,{0x48,0x89,0x5c,0x24,0x20,0x4c,0x89,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10,0x55}},
        {0x42e0b0,{0xe9,0xab,0x06,0x00,0x00,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
        {0x417a10,{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x41}},
        {0x4189f0,{0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0x51,0x18,0x48,0x8b,0xd9,0x48,0x83,0xfa}},
        {0x5ae170,{0xb8,0x01,0x00,0x00,0x00,0xf0,0x0f,0xc1,0x41,0x20,0xff,0xc0,0xc3,0xcc,0xcc,0xcc}},
        {0x5a8600,{0x40,0x53,0x48,0x83,0xec,0x20,0xbb,0xff,0xff,0xff,0xff,0xf0,0x0f,0xc1,0x59,0x20}}
    };
    for(unsigned i=0;i<sizeof(guards)/sizeof(guards[0]);i++) {
        unsigned char bytes[16];
        if(!gpm_read(image+guards[i].rva,bytes,16) || memcmp(bytes,guards[i].head,16))return 0;
    }
    return gpm_q(image+0x6bc8800+0x10)==image+0x5ae170 &&
        gpm_q(image+0x6bc8800+0x18)==image+0x5a8600 &&
        gpm_q(image+0x6bc8800)==image+0x2bc3250 &&
        gpm_q(image+0x6b9b490+0x230)==image+0x2bf5690 &&
        gpm_q(image+0x6b9b490+0x238)==image+0x2bf6630;
#endif
}
static void gpm_string(uintptr_t image,GpmString *out,const char *text)
{ ((void *(*)(void *,const char *,size_t))GPM_NATIVE_ADDRESS(image,0x417a10))(out,text,strlen(text)); }
static void gpm_string_destroy(uintptr_t image,GpmString *value)
{ ((void (*)(void *))GPM_NATIVE_ADDRESS(image,0x4189f0))(value); }
static uint32_t gpm_ref(uintptr_t image,uintptr_t fs,int add)
{ return ((uint32_t (*)(uintptr_t))GPM_NATIVE_ADDRESS(image,(add?0x5ae170:0x5a8600)))(fs); }
static int gpm_snapshot_full(const ThumbnailPrivateMount *state,GpmSnapshot *out)
{
    memset(out,0,sizeof(*out));
    const char *wanted=gpm_state_prefix(state);if(!gpm_prefix_valid(wanted))return 0;
    size_t wanted_length=strlen(wanted);
    uintptr_t start=gpm_q(state->manager+0x30),end=gpm_q(state->manager+0x38);
    if(!start || end<start || (end-start)%0x38 || (end-start)/0x38>32768)return 0;
    out->count=(uint32_t)((end-start)/0x38);
    for(uint32_t i=0;i<out->count;i++) {
        uintptr_t entry=start+(uintptr_t)i*0x38;
        unsigned char raw[56];if(!gpm_read(entry,raw,56))return 0;
        uint64_t length=0,capacity=0;uintptr_t fs=0,chars=entry+16;
        memcpy(&fs,raw+8,8);memcpy(&length,raw+32,8);memcpy(&capacity,raw+40,8);
        if(!fs || length>511 || length>capacity || capacity>65536)return 0;
        if(capacity>15)memcpy(&chars,raw+16,8);
        char text[512];if(!gpm_read(chars,text,(SIZE_T)length+1) || text[length])return 0;
        int prefix=length==wanted_length && !memcmp(text,wanted,length);
        if(prefix)out->prefix_count++;
        if(fs==state->filesystem && state->filesystem) {
            if(!prefix || gpm_u(entry)!=300)return 0;
            out->own++;continue;
        }
        uint64_t hash=UINT64_C(14695981039346656037);
        for(unsigned j=0;j<16;j++) {
            if(j>=4 && j<8)continue; /* Native copies do not preserve padding. */
            hash^=raw[j];hash*=UINT64_C(1099511628211);
        }
        for(unsigned j=0;j<length;j++) {hash^=(unsigned char)text[j];hash*=UINT64_C(1099511628211);}
        for(unsigned j=48;j<52;j++) {hash^=raw[j];hash*=UINT64_C(1099511628211);}
        out->sum+=hash;out->xor_value^=hash;
    }
    return 1;
}
/* Read the descriptor array in bounded batches. Only the exact private prefix
 * or our own filesystem can require a string read; unrelated mount strings
 * and their diagnostic fingerprints stay off the production owner hot path. */
static int gpm_snapshot_fast(const ThumbnailPrivateMount *state,GpmSnapshot *out)
{
    memset(out,0,sizeof(*out));
    const char *wanted=gpm_state_prefix(state);if(!gpm_prefix_valid(wanted))return 0;
    size_t wanted_length=strlen(wanted);
    uintptr_t start=gpm_q(state->manager+0x30),end=gpm_q(state->manager+0x38);
    if(!start || end<start || (end-start)%0x38 || (end-start)/0x38>32768)return 0;
    out->count=(uint32_t)((end-start)/0x38);
    enum { batch_entries=4096/56 };
    unsigned char batch[batch_entries*56];
    for(uint32_t at=0;at<out->count;) {
        uint32_t count=out->count-at;
        if(count>batch_entries)count=batch_entries;
        if(!gpm_read(start+(uintptr_t)at*56,batch,(SIZE_T)count*56))return 0;
        for(uint32_t i=0;i<count;i++) {
            const unsigned char *raw=batch+i*56;
            uint64_t length=0,capacity=0;uintptr_t fs=0;
            memcpy(&fs,raw+8,8);memcpy(&length,raw+32,8);memcpy(&capacity,raw+40,8);
            if(!fs || length>capacity || capacity>65536)return 0;
            int own=state->filesystem && fs==state->filesystem;
            if(length!=wanted_length && !own)continue;
            if(length!=wanted_length)return 0;
            uintptr_t chars=start+(uintptr_t)(at+i)*56+16;
            if(capacity>15)memcpy(&chars,raw+16,8);
            char text[64];
            if(!gpm_read(chars,text,wanted_length+1) || text[wanted_length])return 0;
            int prefix=!memcmp(text,wanted,wanted_length+1);
            if(prefix)out->prefix_count++;
            if(own) {
                uint32_t priority=0;memcpy(&priority,raw,4);
                if(!prefix || priority!=300)return 0;
                out->own++;
            }
        }
        at+=count;
    }
    /* Registry mutations belong to native lock-protected calls. Reject a
     * concurrent descriptor-array replacement rather than mixing snapshots. */
    return start==gpm_q(state->manager+0x30) && end==gpm_q(state->manager+0x38);
}
static int gpm_snapshot(const ThumbnailPrivateMount *state,GpmSnapshot *out)
{
#if GPM_FAST_VERIFY
    return gpm_snapshot_fast(state,out);
#else
    return gpm_snapshot_full(state,out);
#endif
}
static int gpm_others_equal(GpmSnapshot a,GpmSnapshot b)
{
    if(a.own>a.count || b.own>b.count || a.count-a.own!=b.count-b.own)return 0;
#if GPM_FAST_VERIFY
    return 1;
#else
    return a.sum==b.sum && a.xor_value==b.xor_value;
#endif
}
static int gpm_open_prefix(uintptr_t image,ThumbnailPrivateMount *state,const char *base,const char *mount_prefix)
{
    memset(state,0,sizeof(*state));state->image=image;
    if(!gpm_prefix_valid(mount_prefix)) {state->error=3;return 0;}
    memcpy(state->prefix,mount_prefix,strlen(mount_prefix)+1);
    state->manager=gpm_q(image+0xa8aef68);
    if(!gpm_guard(image) || gpm_q(state->manager)!=image+0x6b9b490) {state->error=1;return 0;}
    if(!base) {state->error=3;return 0;}
    size_t base_length=strlen(base);
    if(!base_length || base_length>2047 || base[base_length-1]!='\\') {state->error=3;return 0;}
    if(!gpm_snapshot(state,&state->before) || state->before.prefix_count) {state->error=2;return 0;}
    GpmString path;gpm_string(image,&path,base);
    uintptr_t fs=(uintptr_t)((void *(*)(size_t))GPM_NATIVE_ADDRESS(image,0x42e0b0))(0x90);
    if(!fs) {gpm_string_destroy(image,&path);state->error=3;return 0;}
    ((void *(*)(uintptr_t,const void *,unsigned char))GPM_NATIVE_ADDRESS(image,0x2bbf910))(fs,&path,1);
    gpm_string_destroy(image,&path);state->filesystem=fs;
    state->refs_initial=gpm_ref(image,fs,1);
    if(gpm_q(fs)!=image+0x6bc8800 || state->refs_initial!=1 ||
       !gpm_read(fs+8,state->flags_initial,2) || state->flags_initial[0] || state->flags_initial[1]) {
        state->error=4;return 0;
    }
    GpmString prefix;gpm_string(image,&prefix,gpm_state_prefix(state));
    int ok=((unsigned char (*)(uintptr_t,const void *,const uintptr_t *,uint32_t,unsigned char,unsigned char,void *))
        GPM_NATIVE_ADDRESS(image,0x2bf5690))(state->manager,&prefix,&fs,300,1,0,NULL);
    gpm_string_destroy(image,&prefix);
    state->registered=ok!=0;state->refs_mounted=gpm_u(fs+0x20);
    unsigned char mounted_flags[2]={0xff,0xff};
    if(!gpm_snapshot(state,&state->during) || !ok || state->during.own!=1 ||
       state->during.prefix_count!=1 || state->refs_mounted!=3 ||
       !gpm_others_equal(state->before,state->during) ||
       !gpm_read(fs+8,mounted_flags,2) || mounted_flags[0] || mounted_flags[1]) {
        state->error=5;return 0;
    }
    return 1;
}
static int gpm_open_base(uintptr_t image,ThumbnailPrivateMount *state,const char *base)
{ return gpm_open_prefix(image,state,base,gpm_prefix); }
static int gpm_open(uintptr_t image,ThumbnailPrivateMount *state)
{ return gpm_open_base(image,state,gpm_base); }
static int gpm_close(ThumbnailPrivateMount *state)
{
    uintptr_t fs=state->filesystem;if(!fs)return state->error==0;
#if GPM_FAST_VERIFY
    if(state->removed) {
        /* The first close already verified the registry after unregistering.
         * Native readers can outlive it; retries need only the retained object. */
        if(gpm_q(fs)!=state->image+0x6bc8800 || state->after.own ||
           state->after.prefix_count || !gpm_others_equal(state->before,state->after)) {
            state->error=6;return 0;
        }
        state->refs_after=gpm_u(fs+0x20);
        if(!gpm_read(fs+8,state->flags_after,2) || state->flags_after[0] || state->flags_after[1]) {
            state->error=8;return 0;
        }
        if(state->refs_after!=1) {state->error=7;return 0;}
        state->released=gpm_ref(state->image,fs,0)==0;state->filesystem=0;
        if(!state->released) {state->error=8;return 0;}
        state->error=0;return 1;
    }
#endif
    GpmSnapshot current;int readable=gpm_snapshot(state,&current);
    if(!readable || current.own>1 || gpm_q(fs)!=state->image+0x6bc8800) {state->error=6;return 0;}
    if(current.own) {
        GpmString consumed_prefix;gpm_string(state->image,&consumed_prefix,gpm_state_prefix(state));
        uintptr_t consumed_fs=fs;gpm_ref(state->image,fs,1);
        /* Native unregister consumes this ref and the string; no second destroy. */
        ((void (*)(uintptr_t,uintptr_t *,void *))GPM_NATIVE_ADDRESS(state->image,0x2bf6630))
            (state->manager,&consumed_fs,&consumed_prefix);
        state->removed=1;
    }
    state->refs_after=gpm_u(fs+0x20);
    int valid=gpm_snapshot(state,&state->after) && !state->after.own &&
        !state->after.prefix_count && gpm_others_equal(state->before,state->after) &&
        state->refs_after==1 && gpm_read(fs+8,state->flags_after,2) &&
        !state->flags_after[0] && !state->flags_after[1];
    if(state->refs_after!=1) {state->error=7;return 0;}
    state->released=gpm_ref(state->image,fs,0)==0;state->filesystem=0;
    if(!valid || !state->released) {state->error=8;return 0;}
#if GPM_FAST_VERIFY
    state->error=0;
#endif
    return 1;
}
