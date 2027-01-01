#pragma once
#include <stdint.h>
/* Diagnostic timebase only. Values describe the extra car; no local input or
 * source state is modified. Keep wheel phase consistent with angular speed. */
static inline void presentation_sweep(uint64_t ticks,uint64_t frequency,
                                      float *phase,float *steering,float *engine)
{
    float t=(float)(ticks%(frequency*8))/(float)frequency;
    float ramp=t<4 ? t:8-t;
    *engine=(1000+1250*ramp)*0.10471975512f;
    *steering=(ramp-2)*.15f;
    *phase=(float)(ticks%(frequency*2))/(float)frequency*3.14159265359f-3.14159265359f;
}
