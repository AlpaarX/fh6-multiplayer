#pragma once
#include <string.h>
#include "world/skid_wire.h"
typedef int (*SkidRead)(void *,uint64_t,void *,size_t);
typedef struct {
    uint64_t manager,physics;unsigned initialized;
    SkidTrailRecord previous[4];
} SkidSource;
static inline int skid_source_seed(SkidRead read,void *context,uint64_t manager,
                                   const SkidTrailRecord *record,const float atlas[8],SkidGeometry *out)
{
    uint64_t node=0;
    if(!read(context,manager+0x151228,&node,8))return 0;
    for(unsigned visited=0;node && visited<512;visited++) {
        uint64_t data[4];
        if(node<manager+0x112a10 || node>=manager+0x151210 ||
           (node-manager-0x112a10)%32 || !read(context,node,data,sizeof(data)))return 0;
        uint16_t current=(uint16_t)data[0],previous=(uint16_t)(data[0]>>16);
        if(current==record->vertex) {
            if(previous==current || previous>=17999 || (previous&1))return 0;
            SkidVertex vertices[2];
            if(!read(context,manager+0x5190+(uint64_t)previous*56,vertices,sizeof(vertices)))return 0;
            SkidTrailRecord seed=*record;seed.vertex=previous;
            for(unsigned i=0;i<3;i++) {
                seed.normal[i]=vertices[0].normal[i];seed.tangent[i]=vertices[0].tangent[i];
                seed.center[i]=(vertices[0].position[i]+vertices[1].position[i])*.5f-vertices[0].normal[i]*.02f;
            }
            SkidGeometry geometry;
            if(!skid_geometry_decode(&seed,vertices,atlas,&geometry))return 0;
            float distance=0;
            for(unsigned i=0;i<3;i++)distance+=(geometry.center[i]-record->center[i])*(geometry.center[i]-record->center[i]);
            if(!(distance<=36))return 0;
            *out=geometry;return 1;
        }
        uint64_t older=data[2];if(older==node)return 0;node=older;
    }
    return 0;
}
/* The caller owns the process handle and validates the supported build. No
 * native call or write callback is provided by this sampler. */
static inline int skid_source_sample(SkidSource *s,SkidRead read,void *context,
                                     uint64_t manager,uint64_t physics,SkidFrame *frame)
{
    uint64_t slots[84];float atlas[8];unsigned slot=42,matches=0;
    SkidTrailRecord records[4];
    if(!manager || !physics || !read(context,manager+8,slots,sizeof(slots)))return 0;
    for(unsigned i=0;i<42;i++)if(slots[i*2]==physics) { slot=i;++matches; }
    if(matches!=1 || !read(context,manager+0x5170,atlas,sizeof(atlas)) ||
       !read(context,manager+0x2b0+slot*480,records,sizeof(records)))return 0;
    if(s->manager!=manager || s->physics!=physics) {
        memset(s,0,sizeof(*s));s->manager=manager;s->physics=physics;
    }
    unsigned updates=0;
    for(unsigned i=0;i<4;i++) {
        const SkidTrailRecord *r=&records[i],*old=&s->previous[i];
        SkidWheelUpdate update={0};
        int point=(s->initialized ? r->vertex!=old->vertex:r->active!=0);
        if(point && r->vertex<17999 && !(r->vertex&1)) {
            SkidVertex vertices[2];SkidTrailRecord check;
            if(read(context,manager+0x5190+(uint64_t)r->vertex*56,vertices,sizeof(vertices)) &&
               read(context,manager+0x2b0+slot*480+i*80,&check,sizeof(check)) &&
               !memcmp(r,&check,sizeof(check)) && skid_geometry_decode(r,vertices,atlas,&update.geometry)) {
                update.flags=SKID_POINT;
                if(!s->initialized || !old->active) {
                    update.flags|=SKID_RESET;
                    if(skid_source_seed(read,context,manager,r,atlas,&update.seed))update.flags|=SKID_SEED;
                }
                if(!r->active)update.flags|=SKID_STOP;
            }
        }
        if(!r->active && s->initialized && old->active)update.flags|=SKID_STOP;
        if(!(update.flags&SKID_POINT))memset(&update.geometry,0,sizeof(update.geometry));
        frame->wheels[i]=update;updates|=update.flags;s->previous[i]=*r;
    }
    uint64_t owner=0;
    if(!read(context,manager+8+slot*16,&owner,8) || owner!=physics)return 0;
    s->initialized=1;return updates!=0;
}
