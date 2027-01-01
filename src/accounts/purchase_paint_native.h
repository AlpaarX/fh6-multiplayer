#pragma once
/* Factory paint is a model-bound palette index, not an AVUI pointer or saved
 * asset. Read the accepted native ColourVM and cross-check its actual livery. */
#ifndef PURCHASE_PAINT_READ
#define PURCHASE_PAINT_READ(at,value,bytes) read_exact(GetCurrentProcess(),at,value,bytes)
#endif
static int pp_read(uintptr_t at,void *value,SIZE_T bytes)
{
    return at>=0x10000 && at<UINT64_C(0x800000000000) && bytes<=1024 &&
        at<=UINTPTR_MAX-bytes && PURCHASE_PAINT_READ(at,value,bytes);
}
static int pp_q(uintptr_t at,uintptr_t *out)
{ return pp_read(at,out,sizeof(*out)); }
static int pp_u(uintptr_t at,uint32_t *out)
{ return pp_read(at,out,sizeof(*out)); }
static int purchase_paint_capture(void *page,PurchasePaint *out)
{
    uintptr_t p=(uintptr_t)page,type=0,resource=0,livery=0,map=0,begin=0,end=0;
    uint32_t model=0,resource_model=0,mode=0,index=0;
    unsigned char active=0;
    *out=(PurchasePaint){0};
    if(!native_context() || !pp_q(p,&type) || type!=image+0x7031328 ||
       !pp_read(p+0x3E1,&active,1) || !active || !pp_u(p+0x50C,&model) || !model ||
       !pp_u(p+0x598,&mode) || mode!=2 || !pp_u(p+0x51C,&index) || index>65535 ||
       !pp_q(p+0x530,&resource) || !pp_q(resource,&type) || type!=image+0x6F91918 ||
       !pp_u(resource+0x8C,&resource_model) || resource_model!=model ||
       !pp_q(resource+0xD0,&type) || type!=image+0x6F91E00 ||
       !pp_q(resource+0x120,&livery) || !pp_q(livery,&type) || type!=image+0x6F92058 ||
       !pp_q(livery+0xA0,&map) || !pp_q(map+0x10,&begin) || !pp_q(map+0x18,&end) ||
       !begin || (begin|end)&7 || end<=begin || (end-begin)%24 || (end-begin)/24>256)return 0;
    unsigned count=(unsigned)((end-begin)/24);
    unsigned enabled=0;
    for(unsigned i=0;i<count;i++) {
        uintptr_t colour=0;uint32_t selected=0,rgba[2],special=0;
        if(!pp_q(begin+i*24+8,&colour) || !pp_q(colour,&type) || type!=image+0x6F91E18 ||
           /* Native4936180/49363A0 clear/store this DWORD, not the adjacent
            * bytes at +24, which need not be initialized by factory paint. */
           !pp_u(colour+0x1C,&selected) || !pp_u(colour+0x20,&special) ||
           !pp_read(colour+0x14,rgba,sizeof(rgba)))return 0;
        if(selected==UINT32_MAX)continue;
        if(selected!=index || special || rgba[0] || rgba[1])return 0;
        ++enabled;
    }
    uintptr_t stable=0;uint32_t final_model=0,final_mode=0,final_index=0;
    if(!enabled || !pp_q(p+0x530,&stable) || stable!=resource ||
       !pp_u(p+0x50C,&final_model) || final_model!=model ||
       !pp_u(p+0x598,&final_mode) || final_mode!=mode ||
       !pp_u(p+0x51C,&final_index) || final_index!=index ||
       !pp_q(resource+0x120,&stable) || stable!=livery ||
       !pp_q(map+0x10,&stable) || stable!=begin || !pp_q(map+0x18,&stable) || stable!=end)return 0;
    *out=(PurchasePaint){1,index};return 1;
}
