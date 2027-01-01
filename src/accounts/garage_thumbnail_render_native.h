#pragma once
/* Owner-queue thumbnail cache. Include after garage_delivery_native.h (GPN)
 * and GaragePresentation. `live` must already include current authentication.
 * One caller-owned native memory render at a time, never a CGarage/save call.
 * Cached pixels depend only on the executable/renderer version, model, paint.
 */
#include <stdio.h>
#include <wchar.h>
#include "tools/native/garage_thumbnail_memory.h"
enum { GTR_KEYS=4096,GTR_PATH=2048,GTR_BYTES=2*1024*1024 };
enum { GTR_EMPTY=0,GTR_PENDING=1,GTR_RUNNING=2,GTR_READY=3,GTR_FAILED=4 };
typedef struct {uint32_t model,index,state,error,cache_checked;uint64_t wanted;} GarageThumbnailRenderEntry;
typedef struct {uint32_t state,error,model,index,ready,failed,keys;} GarageThumbnailRenderStatus;
static struct GarageThumbnailRender {
    uintptr_t image;
    GarageThumbnailRenderEntry *entries;
    unsigned char *pixels,*description;
    GarageThumbnailMemory request;
    uintptr_t painted;
    uint64_t started,epoch,generation,revision;
    unsigned char session[16];
    uint32_t active,colour_live,guard,keys,error,last_model,last_index;
    WCHAR base_w[GTR_PATH];char base[GTR_PATH];
} gtr={.active=GTR_KEYS};
static int gtr_key_valid(const GarageEntry *car)
{ return car && car->paint_kind==1 && car->model && car->model<=1000000 && car->paint_index<=65535; }
static unsigned gtr_find(uint32_t model,uint32_t index,int create)
{
    if(!gtr.entries)return GTR_KEYS;
    uint32_t slot=((model*UINT32_C(2654435761))^(index*UINT32_C(2246822519)))&(GTR_KEYS-1);
    for(unsigned n=0;n<GTR_KEYS;n++,slot=(slot+1)&(GTR_KEYS-1)) {
        GarageThumbnailRenderEntry *entry=gtr.entries+slot;
        if(entry->state && entry->model==model && entry->index==index)return slot;
        if(!entry->state) {
            if(!create)return GTR_KEYS;
            entry->model=model;entry->index=index;entry->state=GTR_PENDING;++gtr.keys;return slot;
        }
    }
    return GTR_KEYS;
}
static int gtr_directory(const WCHAR *path)
{
    if(!CreateDirectoryW(path,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    DWORD flags=GetFileAttributesW(path);
    return flags!=INVALID_FILE_ATTRIBUTES && (flags&FILE_ATTRIBUTE_DIRECTORY);
}
static int gtr_init_base(void)
{
    if(gtr.base[0])return 1;
    WCHAR path[GTR_PATH];DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,GTR_PATH);
    int persistent=n>0 && n<GTR_PATH;
    if(!persistent)n=GetTempPathW(GTR_PATH,path);
    if(!n || n>=GTR_PATH || n+64>=GTR_PATH)return 0;
    if(path[n-1]!=L'\\') {path[n++]=L'\\';path[n]=0;}
    if(persistent) {
        const WCHAR parent[]=L"FH6MP\\",folder[]=L"GarageThumbnails\\";
        memcpy(path+n,parent,sizeof(parent));n+=(DWORD)(sizeof(parent)/sizeof(WCHAR)-1);
        if(!gtr_directory(path))return 0;
        memcpy(path+n,folder,sizeof(folder));
    } else {
        const WCHAR folder[]=L"FH6MP_GarageThumbnails\\";memcpy(path+n,folder,sizeof(folder));
    }
    if(!gtr_directory(path))return 0;
    int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,path,-1,gtr.base,sizeof(gtr.base),NULL,NULL);
    if(!bytes) {gtr.base[0]=0;return 0;}
    memcpy(gtr.base_w,path,(wcslen(path)+1)*sizeof(WCHAR));return 1;
}
static const char *gtr_base(void)
{ return gtr.base[0] ? gtr.base:NULL; }
static int gtr_name(uint32_t model,uint32_t index,char name[80])
{
    int n=snprintf(name,80,"v2-b8c18ec8-m%u-f%u.webp",model,index);
    return n>0 && n<80;
}
static int gtr_path(uint32_t model,uint32_t index,WCHAR path[GTR_PATH])
{
    char name[80];WCHAR wide[80];size_t base=wcslen(gtr.base_w);
    if(!base || !gtr_name(model,index,name) || !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,wide,80) ||
       base+wcslen(wide)+1>GTR_PATH)return 0;
    memcpy(path,gtr.base_w,base*sizeof(WCHAR));memcpy(path+base,wide,(wcslen(wide)+1)*sizeof(WCHAR));return 1;
}
static uint32_t gtr_le32(const unsigned char *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24; }
static uint32_t gtr_le24(const unsigned char *p)
{ return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16; }
static int gtr_dimensions(uint32_t width,uint32_t height)
{
    /* The requested native size enum0/Big is the live-proven 670x376 contract.
     * Keep both an explicit sanity bound and the exact cache-layout dimensions. */
    return width && height && width<=4096 && height<=4096 && width==670 && height==376;
}
static int gtr_webp(const unsigned char *bytes,size_t count)
{
    if(count<20 || count>GTR_BYTES || memcmp(bytes,"RIFF",4) || memcmp(bytes+8,"WEBP",4) ||
       (uint64_t)gtr_le32(bytes+4)+8!=count)return 0;
    size_t at=12;unsigned chunks=0,image=0;uint32_t canvas_width=0,canvas_height=0;
    while(at<count && ++chunks<=256) {
        if(count-at<8)return 0;
        uint64_t size=gtr_le32(bytes+at+4),end=(uint64_t)at+8+size+(size&1);
        if(end>count || end<=at)return 0;
        const unsigned char *data=bytes+at+8;
        uint32_t width=0,height=0;
        if(!memcmp(bytes+at,"VP8X",4)) {
            if(size!=10)return 0;
            canvas_width=1+gtr_le24(data+4);canvas_height=1+gtr_le24(data+7);
            if(!gtr_dimensions(canvas_width,canvas_height))return 0;
        } else if(!memcmp(bytes+at,"VP8L",4)) {
            if(size<5 || data[0]!=0x2f || (data[4]>>5))return 0;
            width=1+(uint32_t)data[1]+((uint32_t)(data[2]&63)<<8);
            height=1+((uint32_t)data[2]>>6)+((uint32_t)data[3]<<2)+((uint32_t)(data[4]&15)<<10);
            if(!gtr_dimensions(width,height))return 0;
            ++image;
        } else if(!memcmp(bytes+at,"VP8 ",4)) {
            if(size<10 || (data[0]&1) || data[3]!=0x9d || data[4]!=0x01 || data[5]!=0x2a)return 0;
            width=((uint32_t)data[6]|(uint32_t)data[7]<<8)&0x3fff;
            height=((uint32_t)data[8]|(uint32_t)data[9]<<8)&0x3fff;
            if(!gtr_dimensions(width,height))return 0;
            ++image;
        }
        if(width && canvas_width && (width!=canvas_width || height!=canvas_height))return 0;
        at=(size_t)end;
    }
    return at==count && image==1;
}
static int gtr_buffer(void)
{
    if(!gtr.pixels)gtr.pixels=HeapAlloc(GetProcessHeap(),0,GTR_BYTES);
    return gtr.pixels!=NULL;
}
/* Invoked once per newly discovered key, not once per frame. */
static int gtr_cached(uint32_t model,uint32_t index)
{
    WCHAR path[GTR_PATH];if(!gtr_path(model,index,path))return 0;
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return 0;
    LARGE_INTEGER size;DWORD got=0;int ok=GetFileSizeEx(file,&size) && size.QuadPart>=20 && size.QuadPart<=GTR_BYTES &&
        gtr_buffer() && ReadFile(file,gtr.pixels,(DWORD)size.QuadPart,&got,NULL) && got==(DWORD)size.QuadPart &&
        gtr_webp(gtr.pixels,got);
    CloseHandle(file);return ok;
}
static int gtr_write(uint32_t model,uint32_t index,const void *bytes,size_t length)
{
    WCHAR path[GTR_PATH],temp[GTR_PATH];
    if(!gtr_path(model,index,path))return 0;
    size_t n=wcslen(path);if(n+5>GTR_PATH)return 0;
    memcpy(temp,path,n*sizeof(WCHAR));memcpy(temp+n,L".tmp",5*sizeof(WCHAR));
    HANDLE file=CreateFileW(temp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_TEMPORARY,NULL);
    if(file==INVALID_HANDLE_VALUE)return 0;
    DWORD written=0;int ok=length<=GTR_BYTES && WriteFile(file,bytes,(DWORD)length,&written,NULL) && written==length;
    if(!CloseHandle(file))ok=0;
    if(ok)ok=MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING)!=0;
    if(!ok)DeleteFileW(temp);return ok;
}
static int gtr_guard(uintptr_t image)
{
    static const struct {uint32_t rva;unsigned char head[16];} code[]={
        {0xBCC320,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xc7,0x01,0x01,0x00,0x00,0x00,0x48}},
        {0x7EB190,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x48,0x8b,0xd1,0x48,0x8b,0x0d,0x65}},
        {0x4918610,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57}}
    };
    unsigned char bytes[16];
    for(unsigned i=0;i<sizeof(code)/sizeof(code[0]);i++)
        if(!gtm_read(image+code[i].rva,bytes,16) || memcmp(bytes,code[i].head,16))return 0;
    return gtm_guard(image) && gpn_guard();
}
static void gtr_drop_job(void)
{
    if(gtr.request.resource || gtr.request.started)gtm_release(gtr.image,&gtr.request);
    memset(&gtr.request,0,sizeof(gtr.request));
    if(gtr.colour_live && gtr.description)gpn_destroy_colour(gtr.description+0x290);
    gtr.colour_live=0;
    if(gtr.description)HeapFree(GetProcessHeap(),0,gtr.description);
    gtr.description=NULL;gtr.painted=0;gtr.active=GTR_KEYS;
}
static int gtr_retained(const GarageThumbnailRenderEntry *entry,int materials)
{
    uintptr_t resource=(uintptr_t)gtr.request.resource,description=gtm_q(resource+0x80);
    return resource && gtm_q(resource)==gtr.image+0x649C288 && description &&
        gtm_u(description+0x8C)==entry->model && gtm_q(description+0xA0)==gtr.painted &&
        gtm_u(gtr.painted+0x88)==1 &&
        (!materials || gtm_paint_valid(gtr.image,gtr.painted,entry->model,entry->index,0,0));
}
static int gtr_start(GarageThumbnailRenderEntry *entry)
{
    uintptr_t image=gtr.image;
    gtr.description=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,0x6E0);
    if(!gtr.description)return 0;
    *(uint32_t *)gtr.description=entry->model;
    ((void (*)(void *))(image+0xBCC320))(gtr.description+8);
    uintptr_t hub=gtm_q(image+0xA8AC0C8),database=gtm_q(hub+0x160);
    if(!database || gtm_q(database)!=image+0x6C944B0 || gtm_q(gtm_q(database)+0x10)!=image+0x53FDB0)return 0;
    ((void (*)(void *))gtm_q(gtm_q(database)+0x10))((void *)database);
    /* Stock parts are POD; this native routine consumes the database ref. */
    ((void (*)(void *,void *,uint32_t))(image+0x7EB190))(gtr.description+0xC,&database,entry->model);
    ((void *(*)(void *))(image+0x4910FE0))(gtr.description+0x290);gtr.colour_live=1;
    const uint64_t guid[2]={0,0};
    ((void (*)(void *,uint32_t,const void *,int,unsigned char))(image+0x4918610))
        (gtr.description+0x290,entry->model,guid,0x7FFFFFFF,0);
    if(!gpn_apply_with_priority(gtr.description,entry->model,1,entry->index,1))return 0;
    gtr.painted=gtm_q((uintptr_t)gtr.description+0x298);
    if(!gtm_start_paint(image,&gtr.request,gtr.description,entry->model,entry->index))return 0;
    return gtr_retained(entry,1);
}
/* Native render infrastructure can become available after authentication.
 * Do not allocate/load a source or permanently fail a key while it is absent. */
static int gtr_native_ready(uintptr_t image)
{
    uintptr_t manager=gtm_q(image+0xA7D9E28),hub=gtm_q(image+0xA8AC0C8);
    unsigned char enabled=0;
    if(!manager || !gtm_read(manager+0xE8,&enabled,1) || !enabled || !hub)return 0;
    uintptr_t database=gtm_q(hub+0x160);
    return database && gtm_q(database)==image+0x6C944B0 && gtm_q(gtm_q(database)+0x10)==image+0x53FDB0 &&
        gdn_api.builder && gdn_api.builder_vt==image+0x64B1870 &&
        gtm_q(gdn_api.builder)==gdn_api.builder_vt && gtm_q(gdn_api.builder_vt+0x40)==image+0x96CAD0 &&
        (uintptr_t)gdn_api.name==image+0x96CAD0 && (uintptr_t)gdn_api.string_destroy==image+0x4189F0;
}
/* Same registered-model lookup boundary as spawn_prepare_remote. Unknown IDs
 * must never reach native stock-parts/data construction. The native lookup
 * constructs its result; destroy that local string exactly once on every path. */
static int gtr_model_name_valid(uint32_t model)
{
    _Alignas(16) unsigned char native_name[32]={0};
    *(uint64_t *)(native_name+24)=15;
    gdn_api.name((void *)(uintptr_t)gdn_api.builder,native_name,model);
    uint64_t length=0,capacity=0;uintptr_t text=(uintptr_t)native_name;
    memcpy(&length,native_name+16,8);memcpy(&capacity,native_name+24,8);
    if(capacity>15)memcpy(&text,native_name,8);
    char name[64];int valid=length && length<sizeof(name) && length<=capacity && capacity<=1048576 &&
        gtm_read(text,name,(SIZE_T)length+1) && !name[length];
    if(valid)for(unsigned i=0;i<length;i++) {
        unsigned char c=(unsigned char)name[i];
        if(!((c>='A' && c<='Z') || (c>='a' && c<='z') || (c>='0' && c<='9') || c=='_')) {valid=0;break;}
    }
    if(valid && length>=4 && !memcmp(name,"NUL_",4))valid=0;
    gdn_api.string_destroy(native_name);return valid;
}
static int gtr_idle(void)
{ return !gtr.request.resource && !gtr.request.started && !gtr.description; }
static GarageThumbnailRenderStatus gtr_status(void)
{
    GarageThumbnailRenderStatus status={.error=gtr.error,.model=gtr.last_model,.index=gtr.last_index,.keys=gtr.keys};
    if(gtr.active<GTR_KEYS)status.state=GTR_RUNNING;
    if(gtr.entries)for(unsigned i=0;i<GTR_KEYS;i++) {
        if(gtr.entries[i].wanted!=gtr.epoch)continue;
        if(gtr.entries[i].state==GTR_READY)++status.ready;
        if(gtr.entries[i].state==GTR_FAILED)++status.failed;
        if(gtr.entries[i].state==GTR_PENDING && status.state!=GTR_RUNNING)status.state=GTR_PENDING;
    }
    if(!status.state)status.state=status.ready ? GTR_READY:status.failed ? GTR_FAILED:GTR_EMPTY;
    return status;
}
static int gtr_uri(const GarageEntry *car,char out[256])
{
    out[0]=0;if(!gtr_key_valid(car) || !gtr.entries)return 0;
    unsigned at=gtr_find(car->model,car->paint_index,0);
    if(at==GTR_KEYS || gtr.entries[at].state!=GTR_READY || gtr.entries[at].wanted!=gtr.epoch)return 0;
    char name[80];if(!gtr_name(car->model,car->paint_index,name))return 0;
    int count=snprintf(out,256,"game:\\media\\fh6mp_live\\%s",name);return count>0 && count<256;
}
static int gtr_tick(uintptr_t image,int live,const GaragePresentation *view)
{
    if(!gtm_owner(image) || !gf_context())return 0;
    uint64_t now=GetTickCount64();
    live=live && view && view->ready==1 && view->count<=GARAGE_LIMIT && now<view->deadline;
    if(!live) {
        gtr_drop_job();
        if(gtr.entries)HeapFree(GetProcessHeap(),0,gtr.entries);
        if(gtr.pixels)HeapFree(GetProcessHeap(),0,gtr.pixels);
        gtr.entries=NULL;gtr.pixels=NULL;gtr.keys=0;gtr.epoch=0;gtr.generation=gtr.revision=0;
        memset(gtr.session,0,16);return 1;
    }
    if(gtr.image && gtr.image!=image)return 0;gtr.image=image;
    if(!gtr.guard)gtr.guard=gtr_guard(image)?1:2;
    if(gtr.guard!=1 || !gtr_init_base()) {gtr.error=1;return 0;}
    if(!gtr.entries) {
        gtr.entries=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,GTR_KEYS*sizeof(*gtr.entries));
        if(!gtr.entries) {gtr.error=2;return 0;}
    }
    if(!gtr.epoch || gtr.generation!=view->generation || gtr.revision!=view->revision || memcmp(gtr.session,view->session,16)) {
        if(!garage_presentation_rows_valid(view)) {gtr.error=3;return 0;}
        ++gtr.epoch;gtr.generation=view->generation;gtr.revision=view->revision;memcpy(gtr.session,view->session,16);
        for(unsigned i=0;i<view->count;i++)if(gtr_key_valid(view->cars+i)) {
            unsigned at=gtr_find(view->cars[i].model,view->cars[i].paint_index,1);
            if(at<GTR_KEYS)gtr.entries[at].wanted=gtr.epoch;
            else gtr.error=4;
        }
    }
    if(gtr.active<GTR_KEYS) {
        GarageThumbnailRenderEntry *entry=gtr.entries+gtr.active;
        if(entry->wanted!=gtr.epoch) {entry->state=GTR_PENDING;gtr_drop_job();return 1;}
        if(now-gtr.started>30000 || !gtr_retained(entry,0)) {
            entry->state=GTR_FAILED;entry->error=gtr.error=5;gtr_drop_job();return 1;
        }
        if(!gtr_buffer()) {entry->state=GTR_FAILED;entry->error=gtr.error=2;gtr_drop_job();return 1;}
        size_t bytes=0;int result=gtm_copy_image(image,&gtr.request,gtr.pixels,GTR_BYTES,&bytes);
        if(!result)return 1;
        if(result<0 || !gtr_retained(entry,1) || !gtr_webp(gtr.pixels,bytes) ||
           !gtr_write(entry->model,entry->index,gtr.pixels,bytes)) {
            entry->state=GTR_FAILED;entry->error=gtr.error=6;
        } else {entry->state=GTR_READY;entry->error=0;gtr.error=0;}
        gtr_drop_job();return 1;
    }
    for(unsigned i=0;i<GTR_KEYS;i++) {
        GarageThumbnailRenderEntry *entry=gtr.entries+i;
        if(entry->state!=GTR_PENDING || entry->wanted!=gtr.epoch)continue;
        gtr.last_model=entry->model;gtr.last_index=entry->index;
        if(!entry->cache_checked) {
            entry->cache_checked=1;
            if(gtr_cached(entry->model,entry->index)) {entry->state=GTR_READY;return 1;}
        }
        if(!gtr_native_ready(image))return 1;
        if(!gtr_model_name_valid(entry->model)) {
            entry->state=GTR_FAILED;entry->error=gtr.error=8;return 1;
        }
        gtr.active=i;gtr.started=now;entry->state=GTR_RUNNING;
        if(!gtr_start(entry)) {entry->state=GTR_FAILED;entry->error=gtr.error=7;gtr_drop_job();}
        return 1;
    }
    return 1;
}
