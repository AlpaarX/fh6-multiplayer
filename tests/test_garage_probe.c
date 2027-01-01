#include <assert.h>
#include <stdio.h>
#include "accounts/garage_probe_core.h"
static uint64_t image=0x140000000ULL;
static unsigned reads;
static int read_word(void *ctx,uintptr_t at,uint64_t *out)
{
    (void)ctx;++reads;
    if(at==0x10000) { *out=image+0x70384C0;return 1; }
    if(at==0x20000) { *out=image+0x6C2CE28;return 1; }
    if(at>=image+0x6C2CE28 && at<image+0x6C2CE28+GARAGE_PROBE_METHODS*8) { *out=image+0x441840;return 1; }
    return 0;
}
int main(void)
{
    GarageProbeRow row={0};
    assert(garage_probe_observe(&row,image,0x10000,0x20000,read_word,NULL));
    assert(reads==2+GARAGE_PROBE_METHODS && row.reads==1 && row.page_type==0x70384C0 && row.collection_type==0x6C2CE28);
    for(unsigned i=0;i<GARAGE_PROBE_METHODS;i++)assert(row.methods[i]==0x441840);
    GarageProbeRow before=row;
    assert(!garage_probe_observe(&row,image,0x10000,0x30000,read_word,NULL));
    assert(!garage_probe_observe(&row,image,0x10001,0x20000,read_word,NULL));
    assert(row.reads==before.reads && row.page_type==before.page_type);
    puts("Garage probe metadata-only bounds: PASS");return 0;
}
