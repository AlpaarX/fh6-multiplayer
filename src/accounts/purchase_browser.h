#pragma once
/* Autoshow item prices are CarRecord properties, not CarSelect page fields.
 * Only mutable property getter slots are changed. The selected record remains
 * owned until notifications complete; no catalog/save record value is changed.
 * Include after refresh_input and the native helpers in purchase_native.c. */
typedef void **(*PurchaseBrowserGetter)(void **,void *,void *);
static void *browser_row;
static uint32_t browser_model,browser_price;
static unsigned browser_projecting,browser_hooks;
static const uintptr_t browser_descriptors[2]={0xAA46E50,0xAA46F50};
static const uintptr_t browser_getters[2]={0x411E9C0,0x41213B0};
static int browser_quote_current(uint64_t now)
{
    return input && !retired && input->magic==PURCHASE_SHARED_MAGIC &&
        input->bytes==sizeof(*input) && input->enabled && input->heartbeat &&
        now>=input->heartbeat && now-input->heartbeat<=PURCHASE_SHARED_TTL &&
        browser_row && browser_model && input->quote.model==browser_model &&
        purchase_quote_current(&input->quote,&input->account,now);
}
static void **browser_get(unsigned index,void **out,void *property,void *receiver)
{
    if(receiver==browser_row && browser_row && native_context() &&
       browser_quote_current(GetTickCount64())) {
        uint32_t price=input->quote.price;
        return ((void **(*)(void **,const uint32_t *))(image+0x453AF0))(out,&price);
    }
    return ((PurchaseBrowserGetter)(image+browser_getters[index]))(out,property,receiver);
}
static void **browser_credit(void **out,void *property,void *receiver)
{ return browser_get(0,out,property,receiver); }
static void **browser_original_credit(void **out,void *property,void *receiver)
{ return browser_get(1,out,property,receiver); }
static uintptr_t browser_hook(unsigned index)
{ return index ? (uintptr_t)browser_original_credit:(uintptr_t)browser_credit; }
static int browser_writable(void *at)
{
    MEMORY_BASIC_INFORMATION info;
    return VirtualQuery(at,&info,sizeof(info)) && info.State==MEM_COMMIT &&
        (info.Protect==PAGE_READWRITE || info.Protect==PAGE_WRITECOPY) &&
        (uintptr_t)at>=((uintptr_t)info.BaseAddress) &&
        (uintptr_t)at+sizeof(uintptr_t)<=(uintptr_t)info.BaseAddress+info.RegionSize;
}
static int browser_metadata(unsigned index)
{
    uintptr_t descriptor=image+browser_descriptors[index];
    uintptr_t slot=*(uintptr_t *)(descriptor+0x20);
    return browser_writable((void *)(descriptor+0x20)) &&
        *(uintptr_t *)descriptor==image+0x63F8CF8 &&
        (slot==image+browser_getters[index] || slot==browser_hook(index)) &&
        !*(uintptr_t *)(descriptor+0x28) &&
        *(uintptr_t *)(descriptor+0x38)==image+(index ? 0x6E25438:0x6E25418) &&
        *(uintptr_t *)(descriptor+0x48)==image+0xAA47D30;
}
static int browser_guard(void)
{
    static const unsigned char digest[2][32]={
        {82,249,17,235,8,86,238,67,115,102,196,36,77,140,164,86,220,36,95,243,33,119,18,252,230,84,94,90,244,228,181,47},
        {252,206,113,141,116,167,9,182,118,8,120,82,74,63,166,157,64,142,84,161,127,27,212,213,0,100,87,30,23,103,104,204}
    };
    unsigned char code[157],actual[32];
    for(unsigned i=0;i<2;i++) {
        SIZE_T got=0;
        if(!browser_metadata(i) || !ReadProcessMemory(GetCurrentProcess(),
            (void *)(image+browser_getters[i]),code,sizeof(code),&got) || got!=sizeof(code))return 0;
        auth_sha256(code,sizeof(code),actual);if(memcmp(actual,digest[i],32))return 0;
    }
    return 1;
}
static int browser_install(void)
{
    if(browser_hooks==3)return 1;
    if(!browser_guard())return 0;
    for(unsigned i=0;i<2;i++) {
        void *original=(void *)(image+browser_getters[i]),*hook=(void *)browser_hook(i);
        void *prior=InterlockedCompareExchangePointer((void *volatile *)(image+browser_descriptors[i]+0x20),hook,original);
        if(prior!=original && prior!=hook)return 0;
        browser_hooks|=1u<<i;
    }
    return 1;
}
static void browser_notify_row(void *row)
{
    if(row)for(unsigned i=0;i<2;i++)native_notify(row,(void *)(image+browser_descriptors[i]));
}
static void browser_replace_row(void *row,uint32_t model)
{
    void *previous=browser_row;
    if(row)native_retain(row);
    browser_row=row;browser_model=model;browser_price=0;browser_projecting=0;
    browser_notify_row(previous);
    if(previous)native_release(previous);
}
static uint32_t browser_tick(void)
{
    if(!native_context())return 0;
    AccountBarSearch *search=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*search));
    if(!search)return 0;
    search->base=image;search->garage=1;search->page_type=0x703EF20;search->read=native_word;
    void *page=account_bar_locate(search) ? (void *)search->bar:NULL;
    int complete=!search->failed;HeapFree(GetProcessHeap(),0,search);
    if(!complete)return 0; /* Incomplete lookup does not prove detachment. */
    if(page && !*((unsigned char *)page+0x3E1))page=NULL;
    void *row=page ? *(void **)((char *)page+0x4C0):NULL;
    if(!row) { if(browser_row)browser_replace_row(NULL,0);return 0; }
    /* This is the exact selected-record Id dispatch in BuyPage+588 4DC8C50.
     * Call on the serialized UI thread only, while the page owns SelectedItem. */
    uintptr_t table=*(uintptr_t *)row;
    if(table!=image+0x6E25248) {
        if(browser_row)browser_replace_row(NULL,0);return 0;
    }
    uintptr_t target=*(uintptr_t *)(table+0xA0);
    if(target!=image+0x30B3B70) {
        if(browser_row)browser_replace_row(NULL,0);return 0;
    }
    uint32_t model=((uint32_t (*)(void *,const char *))target)(row,(const char *)(image+0x6480138));
    if(!model || !browser_install()) {
        if(browser_row)browser_replace_row(NULL,0);return 0;
    }
    if(row!=browser_row || model!=browser_model)browser_replace_row(row,model);
    unsigned projecting=browser_quote_current(GetTickCount64());
    uint32_t price=projecting ? input->quote.price:0;
    if(projecting!=browser_projecting || price!=browser_price) {
        browser_projecting=projecting;browser_price=price;browser_notify_row(browser_row);
    }
    return model;
}
static int browser_retire(void)
{
    if(!native_context())return 0;
    if(browser_row)browser_replace_row(NULL,0);
    for(unsigned i=0;i<2;i++)if(browser_hooks&(1u<<i)) {
        void *hook=(void *)browser_hook(i),*original=(void *)(image+browser_getters[i]);
        void *slot=(void *)(image+browser_descriptors[i]+0x20);
        if(!browser_writable(slot))continue;
        void *prior=InterlockedCompareExchangePointer((void *volatile *)slot,original,hook);
        if(prior==hook || prior==original)browser_hooks&=~(1u<<i);
    }
    return !browser_hooks;
}
