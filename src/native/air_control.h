#pragma once
#include <stdint.h>
#include <math.h>

static inline uint64_t air_read_tsc(void)
{
    unsigned low,high;
    __asm__ volatile("rdtsc" : "=a"(low), "=d"(high));
    return ((uint64_t)high<<32)|low;
}
static inline int air_invariant_tsc(void)
{
    unsigned a,b,c,d;
    __asm__ volatile("cpuid" : "=a"(a),"=b"(b),"=c"(c),"=d"(d) : "a"(0x80000000u),"c"(0));
    if (a<0x80000007u) return 0;
    __asm__ volatile("cpuid" : "=a"(a),"=b"(b),"=c"(c),"=d"(d) : "a"(0x80000007u),"c"(0));
    return (d&(1u<<8))!=0;
}
/* Car-relative horizontal axes, world vertical, normalized diagonal speed. */
static inline void air_integrate(float target[4], const float forward[2],
                                 int front, int side, int vertical, float dt, float speed)
{
    if (dt<0) dt=0;
    if (dt>0.05f) dt=0.05f;
    float dx=forward[0]*front+forward[1]*side;
    float dy=(float)vertical;
    float dz=forward[1]*front-forward[0]*side;
    float length=sqrtf(dx*dx+dy*dy+dz*dz);
    if (length>0.001f) {
        float scale=speed*dt/length;
        target[0]+=dx*scale; target[1]+=dy*scale; target[2]+=dz*scale;
    }
}
/* Positive yaw turns toward the corrected right axis; Q supplies -1. */
static inline void air_rotate(float basis[12], float forward[2], int yaw, float dt)
{
    if (!yaw || dt<=0) return;
    if (dt>0.05f) dt=0.05f;
    float angle=(float)yaw*1.0471975512f*dt; /* 60 degrees/second */
    float sine=sinf(angle),cosine=cosf(angle);
    for (unsigned i=0;i<3;i++) {
        float x=basis[i*4],z=basis[i*4+2];
        basis[i*4]=cosine*x+sine*z;
        basis[i*4+2]=-sine*x+cosine*z;
    }
    float length=sqrtf(basis[8]*basis[8]+basis[10]*basis[10]);
    forward[0]=basis[8]/length; forward[1]=basis[10]/length;
}
static inline float air_adjust_speed(float speed, int direction)
{
    if (direction>0) speed*=2;
    if (direction<0) speed*=0.5f;
    if (speed<0.5f) speed=0.5f;
    if (speed>128) speed=128;
    return speed;
}
