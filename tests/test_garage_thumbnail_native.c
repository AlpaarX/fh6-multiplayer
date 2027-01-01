/* Actual thumbnail headers, native boundaries mocked after live card proof. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
static uintptr_t image;
static unsigned reads,max_read,guard_ok=1,allocated,registered_calls,removed_calls,assigned;
static unsigned corrupt_cache;
static uintptr_t native_address(unsigned rva);
#define GPM_NATIVE_ADDRESS(base,rva) ((void)(base),native_address(rva))
#define GPM_NATIVE_GUARD(base) ((void)(base),guard_ok)
#define GPM_READ_OBSERVE(n) (++reads,max_read=(n)>max_read?(unsigned)(n):max_read)
#define GTC_NATIVE_ADDRESS(base,rva) ((void)(base),native_address(rva))
#define GTC_NATIVE_GUARD(base) ((void)(base),guard_ok)
#include "tools/native/thumbnail_private_mount.h"
#include "tools/native/garage_thumbnail_cells_native.h"
static void require(int yes,unsigned line)
{ if(!yes) {printf("thumbnail fixture failed line %u mode %u\n",line,GPM_FAST_VERIFY);fflush(NULL);ExitProcess(2);} }
#define check(value) require(!!(value),__LINE__)
enum { mounts=1024 };
static unsigned char manager[0x70],entries[mounts+2][56];
static unsigned char schemas[3][120],tables[3][48],cells[3][48],strings[3][2][32];
static uintptr_t row_array[3];
static char characters[3][2][512];
static void string_set(void *object,const char *text)
{
    unsigned char *s=object;size_t n=strlen(text);memset(s,0,32);
    if(n<=15)memcpy(s,text,n+1);
    else {char *p=HeapAlloc(GetProcessHeap(),0,n+1);check(p);memcpy(p,text,n+1);*(void **)s=p;}
    *(uint64_t *)(s+16)=n;*(uint64_t *)(s+24)=n<=15?15:n;
}
static void string_drop(void *object)
{ unsigned char *s=object;if(*(uint64_t *)(s+24)>15)HeapFree(GetProcessHeap(),0,*(void **)s);memset(s,0,32); }
static void *string_ctor(void *out,const char *text,size_t n)
{ check(strlen(text)==n);string_set(out,text);return out; }
static const char *text_of(const void *object)
{ const unsigned char *s=object;return *(const uint64_t *)(s+24)>15?*(const char *const *)s:(const char *)s; }
static uint32_t retain(uintptr_t fs) {return ++*(uint32_t *)(fs+0x20);}
static uint32_t release(uintptr_t fs)
{
    check(*(uint32_t *)(fs+0x20));uint32_t count=--*(uint32_t *)(fs+0x20);
    if(!count) {--allocated;HeapFree(GetProcessHeap(),0,(void *)fs);}return count;
}
static void *allocate(size_t n) {check(n==0x90);++allocated;return HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,n);}
static void *fs_ctor(uintptr_t fs,const void *base,unsigned char flag)
{check(flag==1 && !strcmp(text_of(base),gpm_base));*(uintptr_t *)fs=image+0x6bc8800;*(unsigned char *)(fs+9)=(unsigned char)corrupt_cache;return (void *)fs;}
static void bounds(unsigned n)
{ *(void **)(manager+0x30)=entries;*(void **)(manager+0x38)=entries+n; }
static unsigned char mount_add(uintptr_t self,const void *prefix,const uintptr_t *fs,uint32_t priority,unsigned char sort,unsigned char index,void *output)
{
    check(self==(uintptr_t)manager && gpm_prefix_valid(text_of(prefix)));
    check(priority==300 && sort==1 && !index && !output);++registered_calls;
    unsigned n=(unsigned)((*(uintptr_t *)(manager+0x38)-(uintptr_t)entries)/56);check(n>=mounts && n<mounts+2);
    *(uint32_t *)entries[n]=priority;*(uintptr_t *)(entries[n]+8)=*fs;
    string_set(entries[n]+16,text_of(prefix));retain(*fs);retain(*fs);bounds(n+1);return 1;
}
static void mount_remove(uintptr_t self,uintptr_t *consumed_fs,void *consumed_prefix)
{
    check(self==(uintptr_t)manager && gpm_prefix_valid(text_of(consumed_prefix)));
    unsigned n=(unsigned)((*(uintptr_t *)(manager+0x38)-(uintptr_t)entries)/56),found=n;
    for(unsigned i=mounts;i<n;i++)if(*(uintptr_t *)(entries[i]+8)==*consumed_fs &&
        !strcmp(text_of(entries[i]+16),text_of(consumed_prefix))) {check(found==n);found=i;}
    check(found<n && *(uint32_t *)(*consumed_fs+0x20)>=4);
    ++removed_calls;string_drop(entries[found]+16);
    memmove(entries[found],entries[found+1],(size_t)(n-found-1)*56);memset(entries[n-1],0,56);bounds(n-1);
    release(*consumed_fs);release(*consumed_fs);release(*consumed_fs);string_drop(consumed_prefix);
}
static void *cell_assign(void *object,const char *text,uint64_t n)
{
    check(n<512);uintptr_t p=*(uintptr_t *)object;check(*(uint64_t *)((char *)object+24)==511);
    memcpy((void *)p,text,(size_t)n+1);*(uint64_t *)((char *)object+16)=n;++assigned;return object;
}
static uintptr_t native_address(unsigned rva)
{
    switch(rva) {
    case 0x417a10:return (uintptr_t)string_ctor;
    case 0x4189f0:return (uintptr_t)string_drop;
    case 0x42e0b0:return (uintptr_t)allocate;
    case 0x2bbf910:return (uintptr_t)fs_ctor;
    case 0x5ae170:return (uintptr_t)retain;
    case 0x5a8600:return (uintptr_t)release;
    case 0x2bf5690:return (uintptr_t)mount_add;
    case 0x2bf6630:return (uintptr_t)mount_remove;
    case 0x429840:return (uintptr_t)cell_assign;
    default:check(0);return 0;
    }
}
static void setup_mounts(void)
{
    memset(manager,0,sizeof(manager));memset(entries,0,sizeof(entries));
    *(uintptr_t *)manager=image+0x6b9b490;*(void **)(image+0xa8aef68)=manager;
    for(unsigned i=0;i<mounts;i++) {*(uint32_t *)entries[i]=100;*(uintptr_t *)(entries[i]+8)=image+0x2000+i*8;string_set(entries[i]+16,"game:\\x\\");}
    bounds(mounts);
}
static void mount_checks(void)
{
    ThumbnailPrivateMount state={.image=image,.manager=(uintptr_t)manager};GpmSnapshot full,fast;
    reads=max_read=0;check(gpm_snapshot_full(&state,&full));unsigned full_reads=reads;
    reads=max_read=0;check(gpm_snapshot_fast(&state,&fast));
    check(full.count==fast.count && full.own==fast.own && full.prefix_count==fast.prefix_count);
    check(full_reads==2+2*mounts && reads==4+(mounts+72)/73 && max_read<=4096 && !fast.sum && !fast.xor_value);
    string_drop(entries[3]+16);string_set(entries[3]+16,gpm_prefix);
    unsigned before=allocated;check(!gpm_open(image,&state) && state.error==2 && allocated==before);
    string_drop(entries[3]+16);string_set(entries[3]+16,"game:\\x\\");
    check(gpm_open(image,&state) && state.refs_initial==1 && state.refs_mounted==3);
    check(state.during.count==mounts+1 && state.during.own==1 && state.during.prefix_count==1);
    *(uint32_t *)entries[mounts]=299;
    check(!gpm_snapshot_fast(&state,&fast) && !gpm_snapshot_full(&state,&full));*(uint32_t *)entries[mounts]=300;
    uintptr_t fs=*(uintptr_t *)(entries[mounts]+8);*(uintptr_t *)(entries[mounts]+8)=image+0x3000;
    check(gpm_snapshot_fast(&state,&fast) && !fast.own && fast.prefix_count==1);*(uintptr_t *)(entries[mounts]+8)=fs;
    check(gpm_close(&state) && state.removed && state.released && state.refs_after==1 && !allocated);
    check(gpm_open(image,&state));fs=state.filesystem;retain(fs);
    check(!gpm_close(&state) && state.error==7 && state.removed && state.filesystem==fs && state.refs_after==2);
    before=removed_calls;reads=max_read=0;check(!gpm_close(&state) && state.filesystem==fs && removed_calls==before);
#if GPM_FAST_VERIFY
    check(reads<=3);
#else
    check(reads>mounts);
#endif
    release(fs);reads=0;check(gpm_close(&state) && !state.filesystem && !allocated);
#if GPM_FAST_VERIFY
    check(reads<=3 && !state.error);
#endif
    corrupt_cache=1;check(!gpm_open(image,&state) && state.error==4 && !state.registered);
    corrupt_cache=0;*(unsigned char *)(state.filesystem+9)=0;check(gpm_close(&state) && !allocated);
    guard_ok=0;check(!gpm_open(image,&state) && state.error==1);guard_ok=1;
    GpmSnapshot wrong=state.before;wrong.count=10;wrong.own=11;check(!gpm_others_equal(wrong,wrong));
    GpmSnapshot a={.count=5,.own=1},b={.count=5,.own=0};check(!gpm_others_equal(a,b));
    a.own=0;b.sum=1;
#if GPM_FAST_VERIFY
    check(gpm_others_equal(a,b)); /* Fingerprints intentionally diagnostic only. */
#else
    check(!gpm_others_equal(a,b));
#endif
    *(uintptr_t *)(manager+0x38)=(uintptr_t)entries+1;check(!gpm_snapshot_fast(&state,&fast));bounds(mounts);
}
static void prefix_checks(void)
{
    const char *bar="game:\\media\\fh6mp_bar\\";
    ThumbnailPrivateMount outer,inner,collision;GpmSnapshot snapshot;
    const char *bad[]={NULL,"","game:\\media\\fh6mp_\\","game:\\media\\other\\",
        "game:\\media\\fh6mp_bar", "game:\\media\\fh6mp_bar\\..\\",
        "game:\\media\\fh6mp_bar\\.\\", "game:\\media\\fh6mp_bar\\\\x\\",
        "game:\\media\\fh6mp_bar/escape\\", "game:\\media\\fh6mp_bar:c\\"};
    unsigned calls=registered_calls;
    for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++) {
        check(!gpm_open_prefix(image,&collision,gpm_base,bad[i]) && collision.error==3);
        check(!collision.filesystem && !allocated && registered_calls==calls);
    }
    char long_prefix[65];strcpy(long_prefix,"game:\\media\\fh6mp_");
    memset(long_prefix+strlen(long_prefix),'a',64-strlen(long_prefix));long_prefix[63]='\\';long_prefix[64]=0;
    check(!gpm_open_prefix(image,&collision,gpm_base,long_prefix) && collision.error==3 && !allocated);
    long_prefix[62]='\\';long_prefix[63]=0;
    check(gpm_open_prefix(image,&outer,gpm_base,long_prefix) && strlen(outer.prefix)==63);
    check(gpm_close(&outer) && !allocated);
    /* Separate prefixes nest without treating each other as collisions. */
    check(gpm_open_prefix(image,&outer,gpm_base,bar));
    check(!strcmp(outer.prefix,bar) && outer.refs_initial==1 && outer.refs_mounted==3);
    calls=registered_calls;
    check(!gpm_open_prefix(image,&collision,gpm_base,bar) && collision.error==2 && !collision.filesystem && registered_calls==calls);
    check(gpm_open_base(image,&inner,gpm_base));check(!strcmp(inner.prefix,gpm_prefix));
    check(outer.filesystem!=inner.filesystem && allocated==2 && inner.before.count==mounts+1 && inner.during.count==mounts+2);
    check(gpm_snapshot_full(&outer,&snapshot) && snapshot.own==1 && snapshot.prefix_count==1);
    check(gpm_snapshot_fast(&outer,&snapshot) && snapshot.own==1 && snapshot.prefix_count==1);
    check(gpm_snapshot_fast(&inner,&snapshot) && snapshot.own==1 && snapshot.prefix_count==1);
    check(gpm_close(&inner) && inner.removed && inner.released && allocated==1);
    check(gpm_snapshot_fast(&outer,&snapshot) && snapshot.count==mounts+1 && snapshot.own==1);
    /* Already removed bar mount keeps its exact prefix and owned object while
     * image refs drain; repeated close must never unregister another mount. */
    uintptr_t fs=outer.filesystem;retain(fs);calls=removed_calls;
    check(!gpm_close(&outer) && outer.removed && outer.error==7 && outer.filesystem==fs && removed_calls==calls+1);
    check(!strcmp(outer.prefix,bar) && outer.after.count==mounts && !outer.after.own && !outer.after.prefix_count);
    calls=removed_calls;reads=max_read=0;
    check(!gpm_close(&outer) && outer.filesystem==fs && removed_calls==calls && !strcmp(outer.prefix,bar));
#if GPM_FAST_VERIFY
    check(reads<=3);
#endif
    release(fs);check(gpm_close(&outer) && outer.released && !outer.filesystem && !allocated && removed_calls==calls);
#if GPM_FAST_VERIFY
    check(!outer.error);
#endif
    /* Blank legacy snapshot state continues to select the unchanged default. */
    ThumbnailPrivateMount legacy={.image=image,.manager=(uintptr_t)manager};
    check(!strcmp(gpm_state_prefix(&legacy),gpm_prefix));
    check(gpm_snapshot_full(&legacy,&snapshot) && snapshot.count==mounts && !snapshot.prefix_count);
}
static void setup_cells(void)
{
    static const char *names[]={"ModelId","BigThumbnail","SmallThumbnail"};
    memset(schemas,0,sizeof(schemas));memset(tables,0,sizeof(tables));memset(cells,0,sizeof(cells));
    for(unsigned i=0;i<3;i++) {
        for(unsigned j=0;j<3;j++)string_set(schemas[i]+j*40,names[j]);
        *(uintptr_t *)tables[i]=image+0x6c94a30;*(void **)(tables[i]+8)=schemas[i];*(void **)(tables[i]+16)=schemas[i]+120;
        row_array[i]=(uintptr_t)cells[i];*(void **)(tables[i]+32)=row_array+i;*(void **)(tables[i]+40)=row_array+i+1;
        cells[i][0]=2;*(uint64_t *)(cells[i]+8)=342;
        for(unsigned j=0;j<2;j++) {
            strcpy(characters[i][j],"game:\\Media\\Stripped\\RC0\\Thumbnail_342_Big.png");
            memset(strings[i][j],0,32);*(void **)strings[i][j]=characters[i][j];
            *(uint64_t *)(strings[i][j]+16)=strlen(characters[i][j]);*(uint64_t *)(strings[i][j]+24)=511;
            cells[i][16+j*16]=4;*(void **)(cells[i]+24+j*16)=strings[i][j];
        }
    }
}
static void cell_checks(void)
{
    setup_cells();GarageThumbnailTableRow rows[3]={{(uintptr_t)tables[0],0},{(uintptr_t)tables[1],0},{(uintptr_t)tables[2],0}};
    GarageThumbnailCellEvidence evidence;char reference[2][2][512];memcpy(reference,characters+1,sizeof(reference));
    unsigned char original_cells[sizeof(cells)],original_tables[sizeof(tables)];memcpy(original_cells,cells,sizeof(cells));memcpy(original_tables,tables,sizeof(tables));
    const char *uri="game:\\media\\fh6mp_live\\yellow-compiled-v6.png";
    check(gtc_prepare(image,rows,uri,&evidence) && evidence.assigned==2 && assigned==2);
    check(!strcmp(characters[0][0],uri) && !strcmp(characters[0][1],uri));
    check(!memcmp(reference,characters+1,sizeof(reference)) && !memcmp(original_cells,cells,sizeof(cells)) && !memcmp(original_tables,tables,sizeof(tables)));
    const char *bad[]={"game:\\media\\fh6mp_liveevil\\x.png","game:\\media\\fh6mp_live\\","temp:\\x.png","game:\\media\\Stripped\\RC0\\x.png"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++)check(!gtc_prepare(image,rows,bad[i],&evidence));
    check(assigned==2);
    uintptr_t saved=*(uintptr_t *)(strings[1][0]);*(uintptr_t *)strings[1][0]=*(uintptr_t *)strings[0][0];
    check(!gtc_prepare(image,rows,uri,&evidence) && assigned==2);*(uintptr_t *)strings[1][0]=saved;
    void *object=*(void **)(cells[1]+24);*(void **)(cells[1]+24)=strings[0][0];
    check(!gtc_prepare(image,rows,uri,&evidence) && assigned==2);*(void **)(cells[1]+24)=object;
    saved=*(uintptr_t *)strings[0][1];*(uintptr_t *)strings[0][1]=*(uintptr_t *)strings[0][0];
    check(!gtc_prepare(image,rows,uri,&evidence) && assigned==2);*(uintptr_t *)strings[0][1]=saved;
    cells[0][16]=2;check(!gtc_prepare(image,rows,uri,&evidence) && assigned==2);cells[0][16]=4;
    rows[2]=rows[1];check(!gtc_prepare(image,rows,uri,&evidence) && assigned==2);rows[2].table=(uintptr_t)tables[2];
    *(uint64_t *)(cells[0]+8)=3176;check(!gtc_prepare(image,rows,uri,&evidence));*(uint64_t *)(cells[0]+8)=342;
    guard_ok=0;check(!gtc_prepare(image,rows,uri,&evidence));guard_ok=1;
}
void entry(void)
{
    image=(uintptr_t)VirtualAlloc(NULL,0xb400000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);check(image);
    setup_mounts();mount_checks();prefix_checks();cell_checks();check(!allocated && registered_calls==5 && removed_calls==5);
    VirtualFree((void *)image,0,MEM_RELEASE);
    printf("thumbnail native snapshot/mount/cell fixtures passed mode %u\n",GPM_FAST_VERIFY);fflush(NULL);ExitProcess(0);
}
