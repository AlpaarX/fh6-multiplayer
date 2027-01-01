#pragma once
#include "accounts/garage_probe_shared.h"
typedef int (*GarageProbeRead)(void *,uintptr_t,uint64_t *);
/* Strong receiver/result lifetimes come from the unchanged original getter.
 * Record ONLY vtable RVAs and static method RVAs; no car entries or field values. */
static int garage_probe_observe(GarageProbeRow *out,uintptr_t image,uintptr_t receiver,uintptr_t collection,
                                GarageProbeRead read,void *context)
{
    uint64_t page=0,type=0;
    if(!out || !read || !receiver || (receiver&7) || !collection || (collection&7) ||
       !read(context,receiver,&page) || !read(context,collection,&type) ||
       page<image || page-image>=0xB3C0000 || (page&7) ||
       type<image || type-image>0xB3C0000-GARAGE_PROBE_METHODS*8 || (type&7))return 0;
    GarageProbeRow row={0};row.page_type=page-image;row.collection_type=type-image;
    for(unsigned i=0;i<GARAGE_PROBE_METHODS;i++) {
        uint64_t method=0;
        if(!read(context,(uintptr_t)type+i*8,&method))return 0;
        row.methods[i]=method>=image && method-image<0xB3C0000 ? method-image:0;
    }
    row.reads=out->reads+1;*out=row;return 1;
}
