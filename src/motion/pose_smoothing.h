#pragma once
#include <stdint.h>
#include <math.h>
/* Shared host/native math. No imports are needed in the game trampoline. */
static inline float pose_sqrt(float v)
{
    float result;
    __asm__("sqrtss %1,%0":"=x"(result):"x"(v));
    return result;
}
typedef struct {
    _Alignas(16) float position[3][4];
    _Alignas(16) float quaternion[3][4]; /* x,y,z,w */
    uint64_t at[3];
    uint32_t count;
} PoseFrame;
static inline void pose_basis_from_quaternion(const float q[4],float b[12])
{
    float x=q[0],y=q[1],z=q[2],w=q[3];
    b[0]=1-2*(y*y+z*z);b[1]=2*(x*y-z*w);b[2]=2*(x*z+y*w);b[3]=0;
    b[4]=2*(x*y+z*w);b[5]=1-2*(x*x+z*z);b[6]=2*(y*z-x*w);b[7]=0;
    b[8]=2*(x*z-y*w);b[9]=2*(y*z+x*w);b[10]=1-2*(x*x+y*y);b[11]=0;
}
static inline int pose_quaternion_from_basis(const float b[12],float q[4])
{
    float trace=b[0]+b[5]+b[10],s;
    if(trace>0) {
        s=pose_sqrt(trace+1)*2;q[3]=s*.25f;q[0]=(b[9]-b[6])/s;q[1]=(b[2]-b[8])/s;q[2]=(b[4]-b[1])/s;
    } else if(b[0]>b[5] && b[0]>b[10]) {
        s=pose_sqrt(1+b[0]-b[5]-b[10])*2;q[3]=(b[9]-b[6])/s;q[0]=s*.25f;q[1]=(b[1]+b[4])/s;q[2]=(b[2]+b[8])/s;
    } else if(b[5]>b[10]) {
        s=pose_sqrt(1+b[5]-b[0]-b[10])*2;q[3]=(b[2]-b[8])/s;q[0]=(b[1]+b[4])/s;q[1]=s*.25f;q[2]=(b[6]+b[9])/s;
    } else {
        s=pose_sqrt(1+b[10]-b[0]-b[5])*2;q[3]=(b[4]-b[1])/s;q[0]=(b[2]+b[8])/s;q[1]=(b[6]+b[9])/s;q[2]=s*.25f;
    }
    float norm=0;for(unsigned i=0;i<4;i++)norm+=q[i]*q[i];
    if(!(norm>1e-8f && norm<4))return 0;
    norm=1/pose_sqrt(norm);for(unsigned i=0;i<4;i++)q[i]*=norm;return 1;
}
static inline int pose_frame_sample(const PoseFrame *f,uint64_t now,float position[4],float basis[12])
{
    if(!f->count || f->count>3)return 0;
    unsigned a=0,b=0;
    if(f->count>1) { a=f->count>2 && now>f->at[1] ? 1:0;b=a+1; }
    float alpha=0;
    if(a!=b && f->at[b]>f->at[a] && now>f->at[a])
        alpha=now>=f->at[b] ? 1:(float)(now-f->at[a])/(float)(f->at[b]-f->at[a]);
    float dot=0;for(unsigned i=0;i<4;i++)dot+=f->quaternion[a][i]*f->quaternion[b][i];
    float q[4],norm=0,sign=dot<0 ? -1:1;
    for(unsigned i=0;i<4;i++) {
        position[i]=f->position[a][i]+alpha*(f->position[b][i]-f->position[a][i]);
        q[i]=f->quaternion[a][i]+alpha*(sign*f->quaternion[b][i]-f->quaternion[a][i]);norm+=q[i]*q[i];
    }
    if(!(norm>1e-8f && norm<4))return 0;
    norm=1/pose_sqrt(norm);for(unsigned i=0;i<4;i++)q[i]*=norm;
    pose_basis_from_quaternion(q,basis);return 1;
}
#define POSE_HISTORY 32
typedef struct { float position[4],quaternion[4];uint64_t at; } PoseSample;
typedef struct {
    uint64_t source_origin,local_origin,last_source,last_arrival;
    int64_t offset,transit[32];unsigned count,cursor;
} PoseClock;
typedef struct {
    PoseSample samples[POSE_HISTORY];unsigned count;
    PoseClock clock;
    uint64_t frequency,delay,resets,accepted,future_clamps;
} PoseBuffer;
static inline void pose_buffer_init(PoseBuffer *b,uint64_t frequency)
{
    b->count=0;b->frequency=frequency;b->delay=frequency/10;b->resets=0;b->accepted=0;b->future_clamps=0;b->clock=(PoseClock){0};
}
static inline int pose_buffer_push(PoseBuffer *b,uint64_t now,const float position[3],const float basis[12])
{
    PoseSample sample={.position={position[0],position[1],position[2],0},.at=now};
    if(!pose_quaternion_from_basis(basis,sample.quaternion))return 0;
    if(b->count) {
        const PoseSample *last=&b->samples[b->count-1];float distance=0;
        for(unsigned i=0;i<3;i++) { float d=position[i]-last->position[i];distance+=d*d; }
        if(now<=last->at)return 0;
        if(now-last->at>b->frequency/4 || distance>75*75) { b->count=0;++b->resets; }
    }
    if(b->count==POSE_HISTORY) {
        for(unsigned i=1;i<POSE_HISTORY;i++)b->samples[i-1]=b->samples[i];
        --b->count;
    }
    b->samples[b->count++]=sample;++b->accepted;return 1;
}
/* Map sender monotonic microseconds into this receiver's TSC domain. The
 * clocks need neither the same epoch nor synchronized wall time. A rolling
 * minimum removes variable transit delay; bounded phase correction tracks
 * clock drift without treating a late packet as a change in vehicle speed. */
static inline int pose_buffer_push_timed(PoseBuffer *b,uint64_t arrival,uint64_t source_us,const float position[3],const float basis[12])
{
    if(!b->frequency || b->frequency>1000000000000ULL)return 0;
    if(!source_us) {
        if(b->clock.last_source) { b->clock=(PoseClock){0};b->count=0;++b->resets; }
        return pose_buffer_push(b,arrival,position,basis);
    }
    if(source_us>9007199254740992ULL)return 0;
    PoseClock *c=&b->clock;
    if(c->last_source && arrival<c->last_arrival)return 0;
    int gap=c->last_source && arrival-c->last_arrival>b->frequency/4;
    if(c->last_source && source_us<=c->last_source && !gap)return 0;
    if(!c->last_source || gap || source_us-c->last_source>250000) {
        if(b->count) { b->count=0;++b->resets; }
        *c=(PoseClock){.source_origin=source_us,.local_origin=arrival};
    }
    uint64_t delta=source_us-c->source_origin,seconds=delta/1000000;
    if(seconds>UINT64_MAX/b->frequency)return 0;
    uint64_t relative=seconds*b->frequency+(delta%1000000)*b->frequency/1000000;
    if(relative>INT64_MAX || arrival<c->local_origin)return 0;
    int64_t transit=(int64_t)(arrival-c->local_origin)-(int64_t)relative;
    c->transit[c->cursor++%32]=transit;if(c->count<32)++c->count;
    int64_t target=c->transit[0];for(unsigned i=1;i<c->count;i++)if(c->transit[i]<target)target=c->transit[i];
    int64_t correction=target-c->offset,limit=(int64_t)(b->frequency/20000); /* 0.05 ms per packet. */
    if(!limit)limit=1;
    if(b->count>=3) { if(correction>limit)correction=limit;if(correction<-limit)correction=-limit; }
    c->offset+=correction;
    int64_t mapped=(int64_t)c->local_origin+(int64_t)relative+c->offset;
    if(mapped<0)return 0;
    /* A received sample cannot originate in the receiver's future. A clock
     * rate/calibration error can outrun the gentle phase correction and build
     * seconds of playback delay. Enforce this physical bound immediately,
     * shifting the existing timeline together to preserve source intervals. */
    if((uint64_t)mapped>arrival) {
        int64_t extra=(int64_t)arrival-mapped;
        c->offset+=extra;correction+=extra;mapped=(int64_t)arrival;++b->future_clamps;
    }
    for(unsigned i=0;i<b->count;i++)b->samples[i].at=(uint64_t)((int64_t)b->samples[i].at+correction);
    c->last_source=source_us;c->last_arrival=arrival;
    return pose_buffer_push(b,(uint64_t)mapped,position,basis);
}
static inline int pose_buffer_frame(const PoseBuffer *b,uint64_t now,PoseFrame *out)
{
    if(!b->count)return 0;
    uint64_t render=now>b->delay ? now-b->delay:0;
    unsigned first=0;
    while(first+1<b->count && b->samples[first+1].at<=render)++first;
    if(first+1>=b->count && first) --first;
    unsigned count=b->count-first;if(count>3)count=3;
    for(unsigned i=0;i<count;i++) {
        const PoseSample *sample=&b->samples[first+i];
        for(unsigned j=0;j<4;j++) { out->position[i][j]=sample->position[j];out->quaternion[i][j]=sample->quaternion[j]; }
        out->at[i]=sample->at+b->delay;
    }
    /* Cover at most one 50 ms send interval during a short missing/batched
     * update. Prediction is sender-timed only, capped at 5 m, and then holds;
     * it never drives an absent peer indefinitely or alters the local car. */
    if(b->clock.last_source && first+count==b->count && count<3 && b->count>=2) {
        const PoseSample *last=&b->samples[b->count-1],*previous=&b->samples[b->count-2];
        uint64_t interval=last->at-previous->at,predict=b->frequency/20;
        if(interval>=b->frequency/100 && interval<=b->frequency/4 && predict) {
            float ratio=(float)predict/(float)interval,step[3],distance=0;
            for(unsigned i=0;i<3;i++) { step[i]=(last->position[i]-previous->position[i])*ratio;distance+=step[i]*step[i]; }
            if(isfinite(distance) && distance<=25) {
                for(unsigned i=0;i<4;i++) {
                    out->position[count][i]=last->position[i]+(i<3 ? step[i]:0);
                    out->quaternion[count][i]=last->quaternion[i];
                }
                float dot=0;for(unsigned i=0;i<4;i++)dot+=last->quaternion[i]*previous->quaternion[i];
                float sign=dot<0 ? -1:1,q[4],norm=0,alignment=0;
                for(unsigned i=0;i<4;i++) {
                    q[i]=last->quaternion[i]+ratio*(last->quaternion[i]-sign*previous->quaternion[i]);
                    norm+=q[i]*q[i];alignment+=q[i]*last->quaternion[i];
                }
                if(norm>1e-8f && norm<4 && alignment/pose_sqrt(norm)>.92388f) {
                    norm=1/pose_sqrt(norm);for(unsigned i=0;i<4;i++)out->quaternion[count][i]=q[i]*norm;
                }
                out->at[count]=last->at+b->delay+predict;++count;
            }
        }
    }
    out->count=count;return 1;
}
