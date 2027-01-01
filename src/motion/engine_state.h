#pragma once
#include <stdint.h>
#include <math.h>
/* Values only: no peer-supplied addresses or native selectors. at is local TSC. */
typedef struct { float rpm; uint32_t running; uint64_t at; uint32_t wheels;float steering,phase[4],speed[4]; } EngineFrame;
static inline int engine_frame_fresh(const EngineFrame *f,uint64_t now,uint64_t frequency)
{
    return frequency && f->at && now>=f->at && now-f->at<=frequency/2 &&
        isfinite(f->rpm) && f->rpm>=0 && f->rpm<=30000 && f->running<=1;
}
