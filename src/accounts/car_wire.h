#pragma once
#include "session/auth_wire.h"
enum { CAR_USE_REQUEST=52,CAR_USE_REPLY=84,CAR_USE_TTL=2000 };
typedef struct {
    unsigned supported,pending,allowed,enforced,status;
    uint32_t model;uint64_t stream,deadline;
    unsigned char nonce[16],instance[16],chosen[16],requested[16];
} CarUse;
static int car_use_allowed(const CarUse *s,uint64_t stream,uint32_t model,uint64_t now)
{ return !s->supported || (s->allowed && s->stream==stream && s->model==model && now<s->deadline); }
static int car_use_request_instance(CarUse *s,uint64_t stream,uint32_t model,const unsigned char nonce[16],
                                    const unsigned char chosen[16],unsigned char out[CAR_USE_REQUEST])
{
    if(!s->supported || !stream || !model || !auth_nonzero(nonce,16))return 0;
    unsigned char desired[16]={0};if(chosen)memcpy(desired,chosen,16);
    if(s->stream!=stream || s->model!=model || !auth_equal(s->chosen,desired,16)) {
        unsigned supported=s->supported;*s=(CarUse){.supported=supported};
    }
    memcpy(s->chosen,desired,16);
    s->stream=stream;s->model=model;s->pending=1;memcpy(s->nonce,nonce,16);
    memcpy(out,"FH6CUQ01",8);memcpy(out+8,nonce,16);auth_put64(out+24,stream);auth_put32(out+32,model);
    /* Reconfirm the exact granted instance, rather than silently switching copies. */
    memcpy(s->requested,auth_nonzero(s->chosen,16) ? s->chosen:s->instance,16);
    memcpy(out+36,s->requested,16);return 1;
}
static int car_use_request(CarUse *s,uint64_t stream,uint32_t model,const unsigned char nonce[16],unsigned char out[CAR_USE_REQUEST])
{ return car_use_request_instance(s,stream,model,nonce,NULL,out); }
static int car_use_receive(CarUse *s,const unsigned char session[16],const void *input,unsigned bytes,uint64_t now)
{
    const unsigned char *raw=input;
    if(!s->supported || !s->pending || bytes!=CAR_USE_REPLY || memcmp(raw,"FH6CUP01",8) ||
       !auth_equal(raw+8,session,16) || !auth_equal(raw+24,s->nonce,16) || auth_u64(raw+40)!=s->stream ||
       now>UINT64_MAX-CAR_USE_TTL)return 0;
    uint64_t revision=auth_u64(raw+48);uint32_t model=auth_u32(raw+56),status=auth_u32(raw+76),enforced=auth_u32(raw+80);
    /* The wire has no platform padding and must end immediately after policy. */
    if(enforced>1 || revision>INT64_MAX || (status!=0 && status!=403 && status!=409 && status!=503))return 0;
    if(status==0 && enforced) {
        if(model!=s->model || !auth_nonzero(raw+60,16) ||
           (auth_nonzero(s->requested,16) && !auth_equal(raw+60,s->requested,16)))return 0;
    } else if(revision || model || auth_nonzero(raw+60,16))return 0;
    s->pending=0;s->status=status;s->enforced=enforced;s->allowed=status==0;s->deadline=now+CAR_USE_TTL;
    memcpy(s->instance,raw+60,16);return 1;
}
