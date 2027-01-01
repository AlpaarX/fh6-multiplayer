#pragma once
/* Normal Back notifies the enclosing native paint flow. Direct VM removal
 * bypasses that notification and leaves its loading state unresolved. */
static int purchase_back_guard(void)
{
#ifdef PURCHASE_BACK_GUARD
    return PURCHASE_BACK_GUARD();
#else
    static const unsigned char back_code[]={
        0x48,0x83,0xec,0x28,0x48,0x83,0xb9,0x28,0x03,0x00,0x00,0x00,
        0x74,0x13,0x48,0x8d,0x15,0x7b,0x33,0xcb,0x05,0xe8,0x46,0xb2,
        0x1a,0xfe,0xb0,0x01,0x48,0x83,0xc4,0x28,0xc3,0x48,0x8b,0x05,
        0x58,0x33,0xcb,0x05,0x48,0x8b,0xd1,0x48,0x8d,0x0d,0x4e,0x33,
        0xcb,0x05,0xff,0x50,0x10,0xb0,0x01,0x48,0x83,0xc4,0x28,0xc3
    };
    static const unsigned char dispatch_code[]={0x48,0x8b,0x89,0x28,0x03,0x00,0x00,0xe9,0x34,0x7e,0xfb,0xff};
    unsigned char actual[sizeof(back_code)];uintptr_t method=0;
    return read_exact(GetCurrentProcess(),image+0x4E715A0,actual,sizeof(back_code)) &&
        !memcmp(actual,back_code,sizeof(back_code)) &&
        read_exact(GetCurrentProcess(),image+0x301C800,actual,sizeof(dispatch_code)) &&
        !memcmp(actual,dispatch_code,sizeof(dispatch_code)) &&
        read_exact(GetCurrentProcess(),image+0x7031328+0x450,&method,8) && method==image+0x4E715A0;
#endif
}
#ifndef PURCHASE_BACK_ADDRESS
#define PURCHASE_BACK_ADDRESS(rva) (image+(rva))
#endif
static int purchase_back_request(void *page)
{
    if(!native_context() || !page || *(uintptr_t *)page!=image+0x7031328 ||
       !*((unsigned char *)page+0x3E1) || !purchase_back_guard())return 0;
    unsigned char name[32];uintptr_t event_type=0;uint64_t length=0,capacity=0;
    if(!read_exact(GetCurrentProcess(),image+0xAB24930,name,sizeof(name)) ||
       !read_exact(GetCurrentProcess(),image+0xAB24920,&event_type,8))return 0;
    memcpy(&length,name+16,8);memcpy(&capacity,name+24,8);
    if(event_type!=image+0x706DD90 || length!=4 || capacity!=15 || memcmp(name,"back",5))return 0;
    return ((unsigned char (*)(void *))(PURCHASE_BACK_ADDRESS(0x4E715A0)))(page)!=0;
}
