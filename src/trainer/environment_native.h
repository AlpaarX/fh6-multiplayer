#pragma once
#include <stdint.h>
#include <stddef.h>
#include "trainer/profile_native.h"
#define TRAINER_ABI __attribute__((ms_abi))
typedef void (TRAINER_ABI *TrainerWeatherSet)(void *,const void *);
typedef void (TRAINER_ABI *TrainerWeatherApply)(void *);
typedef struct {
    uint32_t clock_on,minutes,weather,preset,money_on,amount;
    uint64_t profile,context,cell;
} TrainerEnvironmentRequest;
typedef struct {
    uint64_t app,visual_vt,clock_vt,weather_vt;
    TrainerWeatherSet weather_set;TrainerWeatherApply weather_apply;
    TrainerProfileApi profile;
} TrainerEnvironmentApi;
typedef struct {
    uint32_t enabled,serial,ack,error;
    TrainerEnvironmentRequest request,latched;
    TrainerEnvironmentApi api;
    uint64_t clock,weather,frames,held_frames;
    uint32_t clock_owned,weather_owned,stopped,money_before,money_after,money_applied;
    float original_rate,observed_time,observed_rain;
    unsigned char original_clock_flags[3];
    _Alignas(16) unsigned char original_settings[100];
} TrainerEnvironmentNative;
static inline int trainer_environment_clock_confirmed(const TrainerEnvironmentNative *s,uint32_t revision,const float seconds[2])
{
    if(s->ack!=revision || s->error || !s->clock_owned || !s->latched.clock_on || s->latched.minutes>=1440)return 0;
    float target=(float)(s->latched.minutes*60);
    return seconds[0]>=target-.5f && seconds[0]<=target+.5f &&
        seconds[1]>=target-.5f && seconds[1]<=target+.5f;
}
#define TE_AT(p,t,o) (*(t *)((unsigned char *)(uintptr_t)(p)+(o)))
static inline int trainer_environment_identity(TrainerEnvironmentNative *s,uint64_t *clock,uint64_t *weather)
{
    uint64_t manager=TE_AT(s->api.app,uint64_t,0x1d0);
    uint64_t visual=manager ? TE_AT(manager,uint64_t,0x128):0;
    if(!visual || TE_AT(visual,uint64_t,0)!=s->api.visual_vt)return 0;
    *clock=TE_AT(visual,uint64_t,0x388);*weather=TE_AT(visual,uint64_t,0x58);
    return *clock && *weather && TE_AT(*clock,uint64_t,0)==s->api.clock_vt &&
        TE_AT(*weather,uint64_t,0)==s->api.weather_vt;
}
static inline void trainer_environment_restore(TrainerEnvironmentNative *s,uint64_t clock,uint64_t weather)
{
    if(s->clock_owned) {
        if(clock==s->clock) {
            TE_AT(clock,float,0x68)=s->original_rate;
            TE_AT(clock,unsigned char,0x78)=s->original_clock_flags[0];
            TE_AT(clock,unsigned char,0x7a)=s->original_clock_flags[1];
            TE_AT(clock,unsigned char,0x7d)=s->original_clock_flags[2];
        }
        s->clock_owned=0;
    }
    if(s->weather_owned) {
        if(weather==s->weather)s->api.weather_set((void *)(uintptr_t)weather,s->original_settings);
        s->weather_owned=0;
    }
}
static inline int trainer_environment_weather(TrainerEnvironmentNative *s,uint64_t weather)
{
    unsigned choice=s->latched.weather;
    if(!choice) {
        if(s->weather_owned && weather==s->weather)s->api.weather_set((void *)(uintptr_t)weather,s->original_settings);
        s->weather_owned=0;return 1;
    }
    uint64_t list=TE_AT(weather,uint64_t,0x1c0);
    if(!list)return 0;
    uint64_t begin=TE_AT(list,uint64_t,0),end=TE_AT(list,uint64_t,8);
    if(begin>end || end-begin>200*128 || (end-begin)%200 || s->latched.preset>=(end-begin)/200)return 0;
    if(!s->weather_owned) {
        for(unsigned i=0;i<100;i++)s->original_settings[i]=TE_AT(weather,unsigned char,0xf4+i);
        s->weather=weather;s->weather_owned=1;
    }
    _Alignas(16) unsigned char settings[100]={0};
    settings[0]=1;TE_AT(settings,uint32_t,4)=s->latched.preset;
    /* Environmental wetness, precipitation, wind, storm: native optionals. */
    settings[0x22]=1;TE_AT(settings,float,0x24)=choice>=4 ? 1.0f:0;
    settings[0x28]=1;TE_AT(settings,float,0x2c)=choice==4 ? .6f:choice==5 ? 1.0f:0;
    settings[0x38]=1;TE_AT(settings,float,0x3c)=choice==5 ? 1.0f:choice==4 ? .35f:.1f;
    settings[0x40]=1;TE_AT(settings,float,0x44)=choice==5 ? 1.0f:0;
    settings[0x20]=settings[0x21]=1;
    TE_AT(settings,float,0x34)=-1;
    settings[0x52]=1;TE_AT(settings,float,0x54)=1;
    for(unsigned i=0x5a;i<=0x5d;i++)settings[i]=1;
    settings[0x5f]=1;
    s->api.weather_set((void *)(uintptr_t)weather,settings);
    s->api.weather_apply((void *)(uintptr_t)weather);return 1;
}
static inline void trainer_environment_tick(TrainerEnvironmentNative *s,int stop,int paused,int lease)
{
    if(!s->enabled)return;
    uint64_t clock=0,weather=0;
    if(!trainer_environment_identity(s,&clock,&weather)) {
        s->error=1;s->clock_owned=s->weather_owned=0;s->stopped=stop || !lease;return;
    }
    if((s->clock_owned && clock!=s->clock) || (s->weather_owned && weather!=s->weather)) {
        trainer_environment_restore(s,clock,weather);s->error=2;s->latched.clock_on=s->latched.weather=0;
    }
    if(stop || !lease) { trainer_environment_restore(s,clock,weather);s->stopped=1;return; }
    uint32_t serial=__atomic_load_n(&s->serial,__ATOMIC_ACQUIRE);
    if(serial!=s->ack) {
        TrainerEnvironmentRequest request=s->request;
        if(paused && !request.money_on)return;
        if(request.minutes>=1440 || request.weather>5 || request.clock_on>1 || request.money_on>2 || request.amount>999999999) { s->error=3;s->ack=serial;return; }
        s->latched=request;s->error=0;s->held_frames=0;s->money_applied=0;
        if(request.money_on) {
            uint64_t context=0,cell=trainer_profile_credit_cell(request.profile,&s->api.profile,&context);
            if(!cell || cell!=request.cell || context!=request.context)s->error=5;
            else {
                s->money_before=s->api.profile.get((void *)(uintptr_t)cell);
                if(request.money_on==1)s->api.profile.set((void *)(uintptr_t)cell,request.amount);
                s->money_after=s->api.profile.get((void *)(uintptr_t)cell);
                if(request.money_on==2 || s->money_after==request.amount) {
                    s->money_applied=1;
                    if(request.money_on==1)TE_AT(request.profile,unsigned char,0x89)=1;
                } else s->error=6;
            }
        }
        if(!s->latched.clock_on && s->clock_owned) {
            TE_AT(clock,float,0x68)=s->original_rate;
            TE_AT(clock,unsigned char,0x78)=s->original_clock_flags[0];
            TE_AT(clock,unsigned char,0x7a)=s->original_clock_flags[1];
            TE_AT(clock,unsigned char,0x7d)=s->original_clock_flags[2];s->clock_owned=0;
        }
        if(!paused && !trainer_environment_weather(s,weather))s->error=4;
    }
    if(paused) { __atomic_store_n(&s->ack,serial,__ATOMIC_RELEASE);return; }
    if(s->latched.clock_on) {
        if(!s->clock_owned) {
            s->clock=clock;s->original_rate=TE_AT(clock,float,0x68);
            s->original_clock_flags[0]=TE_AT(clock,unsigned char,0x78);
            s->original_clock_flags[1]=TE_AT(clock,unsigned char,0x7a);
            s->original_clock_flags[2]=TE_AT(clock,unsigned char,0x7d);s->clock_owned=1;
        }
        s->observed_time=TE_AT(clock,float,0x64);
        float seconds=(float)(s->latched.minutes*60);
        if(s->observed_time>=seconds-.5f && s->observed_time<=seconds+.5f)++s->held_frames;
        else s->held_frames=0;
        TE_AT(clock,unsigned char,0x78)=1;TE_AT(clock,unsigned char,0x7a)=1;TE_AT(clock,unsigned char,0x7d)=0;
        TE_AT(clock,float,0x68)=0;TE_AT(clock,float,0x60)=seconds;TE_AT(clock,float,0x64)=seconds;
    }
    s->observed_rain=TE_AT(weather,float,0x50);++s->frames;
    /* Acknowledge only after this update has applied the clock too. */
    __atomic_store_n(&s->ack,serial,__ATOMIC_RELEASE);
}
#undef TE_AT
