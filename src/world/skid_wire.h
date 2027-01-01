#pragma once
#include "world/skid_marks.h"
enum { SKID_POINT=1,SKID_RESET=2,SKID_STOP=4,SKID_SEED=8 };
typedef struct { uint32_t flags;SkidGeometry geometry,seed; } SkidWheelUpdate;
typedef struct { uint64_t recipient_stream,sampled_us;SkidWheelUpdate wheels[4]; } SkidFrame;
_Static_assert(sizeof(SkidFrame)==640,"pointer-free skid frame ABI");
static inline int skid_frame_valid(const SkidFrame *f)
{
    if(!f->recipient_stream || !f->sampled_us || f->sampled_us>9007199254740992ULL)return 0;
    unsigned updates=0;
    for(unsigned i=0;i<4;i++) {
        const SkidWheelUpdate *w=&f->wheels[i];updates|=w->flags;
        if(w->flags&~15u || ((w->flags&(SKID_RESET|SKID_SEED)) && !(w->flags&SKID_POINT)))return 0;
        if(w->flags&SKID_POINT) { if(!skid_geometry_valid(&w->geometry))return 0; }
        else {
            const unsigned char *p=(const unsigned char *)&w->geometry;
            for(unsigned j=0;j<sizeof(w->geometry);j++)if(p[j])return 0;
        }
        if(w->flags&SKID_SEED) {
            if(!skid_geometry_valid(&w->seed))return 0;
            float distance=0;
            for(unsigned j=0;j<3;j++)distance+=(w->geometry.center[j]-w->seed.center[j])*(w->geometry.center[j]-w->seed.center[j]);
            if(!(distance<=36))return 0;
        } else {
            const unsigned char *p=(const unsigned char *)&w->seed;
            for(unsigned j=0;j<sizeof(w->seed);j++)if(p[j])return 0;
        }
    }
    return updates!=0;
}
