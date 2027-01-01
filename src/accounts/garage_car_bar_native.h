#pragma once
/* Presentation-only PlayerBar getters. The caller supplies the currently
 * authorized physical car; native profile/current-car/save fields never move. */
typedef void **(*GarageCarBarGetter)(void **,void *,void *);
static struct {
    void *bar,*thumbnail;
    GarageEntry car;
    uint32_t model,class_id,error,installed;
    float pi;
    unsigned active,updating;uint64_t deadline;
    char uri[256];
} gcb;
static const uintptr_t gcb_descriptors[4]={0xA9B82E0,0xA9B8360,0xA9B8060,0xA9B80E0};
static const uintptr_t gcb_getters[4]={0x39A3AB0,0x39A3CA0,0x39A3E10,0x39A4500};
static const uintptr_t gcb_setters[4]={0x39AFF00,0x39B00B0,0x39B0150,0x39B0770};
static const uintptr_t gcb_labels[4]={0x64AE0A4,0x6D3B3C0,0x64873E8,0x643C660};
static void **gcb_get(unsigned index,void **out,void *property,void *receiver)
{
    if(gf_context() && gcb.active && GetTickCount64()<gcb.deadline && receiver==gcb.bar) {
        if(index==1) { *out=gcb.thumbnail;gf_retain(*out);return out; }
        if(index==3)return ((void **(*)(void **,const float *))(GARAGE_FILTER_ADDRESS(0x5511C0)))(out,&gcb.pi);
        const uint32_t *value=index==0 ? &gcb.model:&gcb.class_id;
        return ((void **(*)(void **,const uint32_t *))(GARAGE_FILTER_ADDRESS(0x453AF0)))(out,value);
    }
    return ((GarageCarBarGetter)(GARAGE_FILTER_ADDRESS(gcb_getters[index])))(out,property,receiver);
}
static void **gcb_model_get(void **out,void *property,void *receiver) {return gcb_get(0,out,property,receiver);}
static void **gcb_thumbnail_get(void **out,void *property,void *receiver) {return gcb_get(1,out,property,receiver);}
static void **gcb_class_get(void **out,void *property,void *receiver) {return gcb_get(2,out,property,receiver);}
static void **gcb_pi_get(void **out,void *property,void *receiver) {return gcb_get(3,out,property,receiver);}
static uintptr_t gcb_hook(unsigned i)
{
    static GarageCarBarGetter const hooks[4]={gcb_model_get,gcb_thumbnail_get,gcb_class_get,gcb_pi_get};
    return (uintptr_t)hooks[i];
}
static int gcb_slot_writable(uintptr_t slot)
{
    MEMORY_BASIC_INFORMATION info;
    return VirtualQuery((void *)slot,&info,sizeof(info)) && info.State==MEM_COMMIT &&
        (info.Protect==PAGE_READWRITE || info.Protect==PAGE_WRITECOPY) &&
        slot>=(uintptr_t)info.BaseAddress && slot+8<=(uintptr_t)info.BaseAddress+info.RegionSize;
}
static int gcb_guard(void)
{
    static const struct {uintptr_t rva;unsigned char head[16];} code[]={
        {0x39A3AB0,{0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x30,0x49,0x8b,0xf8,0x48,0x8b,0xd9}},
        {0x39A3CA0,{0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x30,0x49}},
        {0x39A3E10,{0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x30,0x49,0x8b,0xf8,0x48,0x8b,0xd9}},
        {0x39A4500,{0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x30,0x49,0x8b,0xf8,0x48,0x8b,0xd9}},
        {0x453AF0,{0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x30,0x48}},
        {0x5511C0,{0x48,0x89,0x5c,0x24,8,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x40,0x0f}},
        {0x3CC7810,{0x40,0x53,0x48,0x83,0xec,0x30,0x41,0xb8,0xff,0xff,0xff,0xff,0x48,0x8b,0xd9,0xe8}}
    };
    unsigned char bytes[16];
    for(unsigned i=0;i<sizeof(code)/sizeof(*code);i++)
        if(!gdn_read(gf_image+code[i].rva,bytes,sizeof(bytes)) || memcmp(bytes,code[i].head,sizeof(bytes)))return 0;
    for(unsigned i=0;i<4;i++) {
        uintptr_t d=gf_image+gcb_descriptors[i],getter=gdn_q(d+0x20);
        if(!gcb_slot_writable(d+0x20) || gdn_q(d)!=gf_image+0x63F8CF8 ||
           (getter!=gf_image+gcb_getters[i] && getter!=gcb_hook(i)) ||
           gdn_q(d+0x28)!=gf_image+gcb_setters[i] || gdn_q(d+0x38)!=gf_image+gcb_labels[i] ||
           gdn_q(d+0x48)!=gf_image+0xA9B8EF0)return 0;
    }
    return 1;
}
static void gcb_notify(void *bar)
{if(bar)for(unsigned i=0;i<4;i++)gf_notify(bar,(void *)(gf_image+gcb_descriptors[i]));}
/* Called while updating is held. Disable before notifications, restore every
 * installed slot before releasing receiver/string owners. A conflict retains
 * recovery state so the DLL cannot unload with a live callback. */
static int gcb_restore(void)
{
    gcb.active=0;
    for(unsigned i=0;i<4;i++)if(gcb.installed&(1u<<i)) {
        uintptr_t slot=gf_image+gcb_descriptors[i]+0x20;
        if(!gcb_slot_writable(slot))continue;
        void *original=(void *)(gf_image+gcb_getters[i]),*hook=(void *)gcb_hook(i);
        void *prior=InterlockedCompareExchangePointer((void *volatile *)slot,original,hook);
        if(prior==original || prior==hook)gcb.installed&=~(1u<<i);
    }
    gcb_notify(gcb.bar);
    if(gcb.installed) {gcb.error=5;return 0;}
    if(gcb.bar)gf_release(gcb.bar);
    if(gcb.thumbnail)gf_release(gcb.thumbnail);
    gcb.bar=gcb.thumbnail=NULL;gcb.model=gcb.class_id=0;gcb.pi=0;gcb.uri[0]=0;
    memset(&gcb.car,0,sizeof(gcb.car));return 1;
}
static int gcb_idle(void) {return !gcb.bar && !gcb.thumbnail && !gcb.installed;}
static int gcb_tick(int live,const GarageEntry *car,uint32_t class_id,float pi,const char *uri)
{
    if(!gf_context() || gcb.updating)return 0;
    gcb.updating=1;int ok=0;void *thumbnail=NULL;
    if(!live || !car) {ok=gcb_restore();if(ok)gcb.error=0;goto done;}
    size_t length=0;if(uri)while(length<sizeof(gcb.uri) && uri[length])++length;
    if(!car->model || class_id>32 || !(pi>=0 && pi<=1) || !length || length==sizeof(gcb.uri)) {gcb.error=1;goto fail;}
    if(!gcb_guard()) {gcb.error=2;goto fail;}
    AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));
    if(!search) {gcb.error=3;goto fail;}
    search->base=gf_image;search->read=gf_word;
    void *bar=account_bar_locate(search) ? (void *)search->bar:NULL;
    int complete=!search->failed;HeapFree(GetProcessHeap(),0,search);
    if(!complete || !bar || gdn_q((uintptr_t)bar)!=gf_image+0x6D3B310) {gcb.error=3;goto fail;}
    unsigned changed=gcb.bar!=bar || !gcb.active || gcb.model!=car->model || gcb.class_id!=class_id ||
        memcmp(&gcb.pi,&pi,sizeof(pi)) || strcmp(gcb.uri,uri);
    if(!changed) {gcb.car=*car;gcb.error=0;ok=1;goto done;}
    if(!gcb.thumbnail || strcmp(gcb.uri,uri)) {
        void **result=((void **(*)(void **,const char *))(GARAGE_FILTER_ADDRESS(0x3CC7810)))(&thumbnail,uri);
        if(result!=&thumbnail || !thumbnail || gdn_q((uintptr_t)thumbnail)!=gf_image+0x6C11170) {gcb.error=4;goto fail;}
    } else {thumbnail=gcb.thumbnail;gf_retain(thumbnail);}
    for(unsigned i=0;i<4;i++) {
        void *original=(void *)(gf_image+gcb_getters[i]),*hook=(void *)gcb_hook(i);
        void *prior=InterlockedCompareExchangePointer((void *volatile *)(gf_image+gcb_descriptors[i]+0x20),hook,original);
        if(prior!=original && prior!=hook) {gcb.error=5;goto fail;}
        gcb.installed|=1u<<i;
    }
    void *previous_bar=gcb.bar,*previous_thumbnail=gcb.thumbnail;
    gf_retain(bar);gcb.bar=bar;gcb.thumbnail=thumbnail;thumbnail=NULL;
    gcb.car=*car;gcb.model=car->model;gcb.class_id=class_id;gcb.pi=pi;
    memcpy(gcb.uri,uri,length+1);gcb.active=1;gcb.error=0;
    if(previous_bar && previous_bar!=bar)gcb_notify(previous_bar);
    gcb_notify(bar);
    if(previous_bar)gf_release(previous_bar);
    if(previous_thumbnail)gf_release(previous_thumbnail);
    ok=1;goto done;
fail:
    (void)gcb_restore();
done:
    if(thumbnail)gf_release(thumbnail);
    gcb.updating=0;return ok;
}
