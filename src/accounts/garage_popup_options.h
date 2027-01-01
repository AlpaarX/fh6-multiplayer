#pragma once
/* Extend only a typed, owned native car-actions popup. The original callback
 * still dispatches the actual row/native Id; no identity or save field changes.
 * Include with the native UI adapter and authenticated filter state available. */
static unsigned gpo_busy,gpo_programmatic;
static int gpo_last_result;
static uint32_t gpo_insertions;
static int gpo_guard(void)
{
#ifdef GARAGE_POPUP_OPTIONS_GUARD
    return GARAGE_POPUP_OPTIONS_GUARD();
#else
    static const struct { uintptr_t rva;unsigned bytes;unsigned char digest[32]; } contracts[]={
        {0x50FFE30,239,{0x83,0xb2,0x29,0xf5,0xb9,0x37,0x95,0x50,0x4e,0x4d,0x17,0x19,0xb7,0xf3,0xb8,0x88,0x02,0x01,0x2e,0x98,0xe3,0x2e,0xaf,0xb7,0x47,0x38,0x9e,0x00,0xb0,0x5c,0xc2,0xb4}},
        {0x3CEFBE0,433,{0xe1,0x41,0x48,0x9b,0xe7,0xb8,0x54,0x16,0x87,0x25,0xd1,0xad,0x4e,0x19,0x10,0x64,0x5f,0xef,0xbb,0xd5,0x03,0x76,0x72,0x14,0x80,0xa8,0x4f,0xf4,0x3e,0xca,0x9e,0xcb}},
        {0x9A9C70,415,{0x8b,0x66,0xe6,0x4d,0x54,0xc9,0xda,0x0c,0xdf,0x2f,0x08,0xb3,0x74,0xef,0xdd,0xfd,0x47,0xbc,0x78,0xd1,0xfe,0x13,0x4e,0xca,0xee,0x8a,0x76,0x05,0x6c,0x62,0x42,0xb6}},
        {0x4147630,184,{0x14,0xda,0x0d,0xea,0xa2,0x39,0xf3,0xfd,0xb3,0x29,0xc1,0x8e,0xfd,0xeb,0x15,0x5f,0x0a,0xc3,0xb1,0x97,0x7c,0x3a,0xf9,0x83,0xa0,0x3d,0x38,0x6b,0xa0,0x5d,0x24,0x06}},
        {0x4158D70,401,{0x10,0x97,0xca,0x99,0x86,0x83,0xc1,0x18,0xbc,0xde,0xb9,0x39,0x61,0x54,0x80,0x3f,0xaf,0xa8,0x3b,0x7a,0x1a,0x6c,0x1c,0xc2,0xcb,0xc4,0x97,0x62,0xb0,0xc4,0x38,0xc3}},
        {0x2F95C80,259,{0x8c,0x3a,0x94,0xc9,0xc6,0x18,0x40,0xea,0x15,0x42,0x67,0x59,0x3a,0x76,0x5e,0x1a,0x68,0xcd,0xc8,0x18,0xba,0x3d,0x36,0xaf,0xa6,0x33,0xd2,0x8a,0x7f,0xd2,0xb6,0x67}},
        {0x1821800,169,{179,138,159,180,175,187,9,223,237,174,0,90,149,131,71,212,117,21,205,90,204,55,110,28,74,9,152,94,52,105,51,252}}
    };
    unsigned char bytes[433],digest[32];
    for(unsigned i=0;i<sizeof(contracts)/sizeof(*contracts);i++) {
        SIZE_T got=0;
        if(!ReadProcessMemory(GetCurrentProcess(),(void *)(gf_image+contracts[i].rva),bytes,contracts[i].bytes,&got) ||
           got!=contracts[i].bytes)return 0;
        auth_sha256(bytes,contracts[i].bytes,digest);if(memcmp(digest,contracts[i].digest,32))return 0;
    }
    static const uintptr_t slots[][2]={
        {0x64B7528,0x9A9C70},{0x64B7598,0x4DAC00},{0x64B75A8,0x4EB450},
        {0x6E28600,0x414FA70}
    };
    for(unsigned i=0;i<sizeof(slots)/sizeof(*slots);i++) {
        uint64_t word=0;if(!gf_word(NULL,gf_image+slots[i][0],&word) || word!=gf_image+slots[i][1])return 0;
    }
    return 1;
#endif
}
static int gpo_count(void *collection,uint32_t *count)
{
    if(!collection || *(uintptr_t *)collection!=gf_image+0x64B74E0 ||
       *(uintptr_t *)((char *)collection+0x28)!=gf_image+0x64B7560)return 0;
    *count=((uint32_t (*)(void *))(GARAGE_FILTER_ADDRESS(0x4EB450)))((char *)collection+0x28);
    return *count<=32;
}
/* Return1 inserted,0 already available,-1 refused. Refusal is nonfatal and
 * leaves the original menu/callback behavior available. Never selects an item. */
static int gpo_get_in_car(void *popup)
{
    if(gpo_busy || !gf_context() || !popup || *(uintptr_t *)popup!=gf_image+0x70EAF38 ||
       !*((unsigned char *)popup+0x3E1) || !gpo_guard())return -1;
    gpo_busy=1;int result=-1;
    void *collection=NULL,*item=NULL,*label=NULL;uint32_t count=0,after=0;
    uint64_t property=0,kind=0;
    if(!gf_word(NULL,gf_image+0xAAFE038,&property) || !account_bar_address(property) ||
       !gf_word(NULL,(uintptr_t)property,&kind) || kind!=gf_image+0x6D8B710)goto done;
    /* 50FFE30 stores this exact native collection owner under the popup's
     * Options source DP. The inverse getter returns a retained AVUI object. */
    if(((void **(*)(void *,void **,void *))(GARAGE_FILTER_ADDRESS(0x3CEFBE0)))(
          popup,&collection,(void *)(uintptr_t)property)!=&collection || !gpo_count(collection,&count))goto done;
    for(uint32_t i=0;i<count;i++) {
        void *existing=NULL;
        if(((void **(*)(void *,void **,uint32_t))(GARAGE_FILTER_ADDRESS(0x4DAC00)))(
              (char *)collection+0x28,&existing,i)!=&existing || !existing) { if(existing)gf_release(existing);goto done; }
        int valid=*(uintptr_t *)existing==gf_image+0x6E285E8;
        int found=valid && *(uint32_t *)((char *)existing+0x48)==0;
        gf_release(existing);if(!valid)goto done;
        if(found) { result=0;goto done; }
    }
    if(count==32)goto done;
    ((void **(*)(void **,void *,uint32_t))(GARAGE_FILTER_ADDRESS(0x1821800)))(
        &label,(void *)(gf_image+0x68F9E60),0xD603515E);
    if(!label)goto done;
    void *type=((void *(*)(unsigned))(GARAGE_FILTER_ADDRESS(0x414FA70)))(0);
    if(!type)goto done;
    item=((void *(*)(size_t,void *))(GARAGE_FILTER_ADDRESS(0x3C4FA00)))(0x60,type);
    if(!item)goto done;
    void *description=NULL;
    ((void *(*)(void *,uint32_t,void *,const char *,unsigned char,void *))(GARAGE_FILTER_ADDRESS(0x4147630)))(
        item,0,&label,(const char *)(gf_image+0x651D2B0),0,&description);
    if(*(uintptr_t *)item!=gf_image+0x6E285E8 || *(uint32_t *)((char *)item+0x48) ||
       !*((unsigned char *)popup+0x3E1) || !gpo_count(collection,&after) || after!=count)goto done;
    /* CollectionChanged can synchronously reenter popup callbacks. The owned
     * callback observer suppresses both commits and native activation only for
     * this UI-thread mutation; genuine later input is dispatched normally. */
    ++gpo_programmatic;
    ((void (*)(void *,uint32_t,void *))(GARAGE_FILTER_ADDRESS(0x9A9C70)))(collection,0,item);
    --gpo_programmatic;
    if(gpo_count(collection,&after) && after==count+1) { result=1;++gpo_insertions; }
done:
    if(label)((void (*)(void *))(*(uintptr_t **)label)[3])(label);
    if(item)gf_release(item);if(collection)gf_release(collection);
    gpo_busy=0;return result;
}
