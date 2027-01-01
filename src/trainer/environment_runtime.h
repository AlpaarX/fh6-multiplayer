#pragma once
#include "trainer/profile_runtime.h"
static struct {
    TrainerEnvironmentRequest desired;uint32_t revision,published,ack,notified;
    BOOL waiting;unsigned action;
} trainer_environment;
static BOOL trainer_world_needed(void)
{ return trainer_environment.desired.clock_on || trainer_environment.desired.weather || trainer_environment.desired.money_on || trainer_environment.revision!=trainer_environment.ack; }
static BOOL trainer_environment_profile(HANDLE process,const Player *p,TrainerEnvironmentApi *api)
{
    ULONG_PTR app=0,manager=0,visual=0,clock=0,weather=0;
    static const BYTE set_prefix[]={0x48,0x8b,0xc4,0x55,0x53,0x48,0x8d,0x68,0xe8,0x48,0x81,0xec,8,1,0,0};
    static const BYTE apply_prefix[]={0x48,0x89,0x5c,0x24,8,0x55,0x48,0x8d,0x6c,0x24,0xa9};
    static const BYTE pause_getter[]={0x80,0x79,0x78,0,0x75,9,0x80,0x79,0x79,0};
    float state[4];
    if(!read_pointer(process,p->base+0xa82a8c0,&app) || !read_pointer(process,app+0x1d0,&manager) ||
       !read_pointer(process,manager+0x128,&visual) || !equal_memory(process,visual,&(ULONG_PTR){p->base+0x64b0cf0},8) ||
       !read_pointer(process,visual+0x388,&clock) || !equal_memory(process,clock,&(ULONG_PTR){p->base+0x6c70c98},8) ||
       !read_pointer(process,visual+0x58,&weather) || !equal_memory(process,weather,&(ULONG_PTR){p->base+0x6b3d8d0},8) ||
       !equal_memory(process,p->base+0x2727f90,set_prefix,sizeof(set_prefix)) ||
       !equal_memory(process,p->base+0x27284c0,apply_prefix,sizeof(apply_prefix)) ||
       !equal_memory(process,p->base+0x3335410,pause_getter,sizeof(pause_getter)) ||
       !read_exact(process,clock+0x60,state,sizeof(state)))return FALSE;
    if(!isfinite(state[0]) || !isfinite(state[1]) || state[0]<0 || state[0]>86400 || state[1]<0 || state[1]>86400 ||
       !isfinite(state[2]) || state[2]<0 || state[2]>20)return FALSE;
    static const BYTE original_getter[]={0x48,0x8b,0x4f,8,0x33,0xd2};
    static const BYTE setter[]={0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x20,0x8b,0xda,0x48,0x8b,0xf9,0x48,0x8b,0x49,8,0x33,0xd2,0xe8,0xd6,0x80,0x53,4};
    if(!equal_memory(process,p->base+0xe23050,setter,sizeof(setter)) || !equal_memory(process,p->base+0x5f3398,original_getter,6))return FALSE;
    *api=(TrainerEnvironmentApi){.app=app,.visual_vt=p->base+0x64b0cf0,.clock_vt=p->base+0x6c70c98,.weather_vt=p->base+0x6b3d8d0,
        .weather_set=(TrainerWeatherSet)(p->base+0x2727f90),.weather_apply=(TrainerWeatherApply)(p->base+0x27284c0),
        .profile={.profile_vt=p->base+0x64a8d18,.map_vt=p->base+0x64a8cf0,.value_vt=p->base+0x6c96ca8,
            .get=(TrainerCreditGet)(p->base+0x5f3380),.set=(TrainerCreditSet)(p->base+0xe23050)}};return TRUE;
}
static BOOL trainer_weather_preset(HANDLE process,const Player *p,unsigned choice,unsigned *index)
{
    TrainerEnvironmentApi api;if(choice>5 || !trainer_environment_profile(process,p,&api))return FALSE;
    static const char *names[]={"Clear","Clear","CloudyA","ThreateningStormACloudyA","StormBCloudyA","StormBCloudyA"};
    ULONG_PTR manager=0,visual=0,weather=0,list=0;uint64_t bounds[3];
    if(!read_pointer(process,api.app+0x1d0,&manager) || !read_pointer(process,manager+0x128,&visual) ||
       !read_pointer(process,visual+0x58,&weather) || !read_pointer(process,weather+0x1c0,&list) ||
       !read_exact(process,list,bounds,sizeof(bounds)) || bounds[0]>bounds[1] || bounds[1]>bounds[2] ||
       bounds[1]-bounds[0]>200*128 || (bounds[1]-bounds[0])%200)return FALSE;
    for(unsigned i=0;i<(bounds[1]-bounds[0])/200;i++) {
        ULONG_PTR entry=bounds[0]+200*i,text=entry;uint64_t length=0,capacity=0;char name[128];
        if(!read_exact(process,entry+16,&length,8) || !read_exact(process,entry+24,&capacity,8) ||
           !length || length>=sizeof(name) || length>capacity)return FALSE;
        if(capacity>15 && !read_pointer(process,entry,&text))return FALSE;
        if(!read_exact(process,text,name,length+1))return FALSE;
        if(length==strlen(names[choice]) && !memcmp(name,names[choice],length+1)) { *index=i;return TRUE; }
    }
    return FALSE;
}
static BOOL trainer_world_prepare(HANDLE process,const Player *p,WorldNativeState *state)
{
    if(!trainer_world_needed())return TRUE;
    if(!trainer_environment_profile(process,p,&state->trainer.api))return FALSE;
    state->trainer.enabled=1;trainer_environment.published=0;return TRUE;
}
static void trainer_world_publish(Experiment *e,const Player *p,const WorldNativeState *state)
{
    const TrainerEnvironmentNative *native=&state->trainer;
    if(!native->enabled)return;
    if(native->ack==trainer_environment.published)trainer_environment.ack=native->ack;
    if(trainer_environment.revision!=trainer_environment.published && native->ack==trainer_environment.published) {
        TrainerEnvironmentApi api;
        if(!trainer_environment_profile(e->process,p,&api)) { trainer_result(L"World setting refused: free-roam objects changed.");return; }
        ULONG_PTR offset=e->allocation+MODULE_WORLD_CONTROL+offsetof(WorldNativeState,trainer);
        if(write_exact(e->process,offset+offsetof(TrainerEnvironmentNative,request),&trainer_environment.desired,sizeof(trainer_environment.desired)) &&
           write_exact(e->process,offset+offsetof(TrainerEnvironmentNative,serial),&trainer_environment.revision,4))
            trainer_environment.published=trainer_environment.revision;
    }
    if(native->error && trainer_environment.waiting) {
        trainer_result(L"Setting could not be applied; native ownership check failed.");trainer_environment.waiting=FALSE;trainer_environment.desired.money_on=0;
    }
    BOOL time_confirmed=trainer_environment.action!=2;
    if(!time_confirmed && trainer_environment.waiting && native->ack==trainer_environment.revision && native->clock_owned) {
        float seconds[2];
        time_confirmed=read_exact(e->process,native->clock+0x60,seconds,sizeof(seconds)) &&
            trainer_environment_clock_confirmed(native,trainer_environment.revision,seconds);
    }
    if(trainer_environment.waiting && native->ack==trainer_environment.revision && !native->error && time_confirmed) {
        trainer_environment.waiting=FALSE;
        if(trainer_environment.action==1 || trainer_environment.action==7) {
            WCHAR notice[160];swprintf(notice,160,trainer_environment.action==1 ? L"Money set to %u CR; native balance verified.":L"Native balance: %u CR.",native->money_after);
            trainer_result(notice);
            trainer_money_last_applied=trainer_environment.action==1 && native->money_applied;
            trainer_money_probe_observed=trainer_environment.action==7 && native->money_applied;
            printf("TRAINER_MONEY_NATIVE before=%u after=%u operation=%u dirty=%u\n",native->money_before,native->money_after,native->latched.money_on,native->latched.money_on==1 && native->money_applied);fflush(NULL);
            trainer_environment.desired.money_on=0;
        } else trainer_result(trainer_environment.action==2 ? L"Time held at the selected hour. Delete resumes the clock.":
            trainer_environment.action==6 ? L"Clock released; normal time progression restored.":
            trainer_environment.desired.weather ? L"Weather applied through the game's native controls.":L"Original weather controls restored.");
        printf("TRAINER_ENVIRONMENT_APPLIED clock=%u minutes=%u weather=%u frames=%llu held_frames=%llu rain=%.3f\n",
            native->latched.clock_on,native->latched.minutes,native->latched.weather,native->frames,native->held_frames,native->observed_rain);fflush(NULL);
    }
}
static BOOL trainer_environment_request(HANDLE process,const Player *p,unsigned action,unsigned value)
{
    TrainerEnvironmentApi api;
    if(!trainer_environment_profile(process,p,&api))return FALSE;
    if(action==1 || action==7) {
        if(value>999999999 || !trainer_profile_start(process,p->base,value,action==7 ? 2:1))return FALSE;
        trainer_environment.action=action;trainer_environment.waiting=TRUE;
        EnterCriticalSection(&chat_ui.lock);
        lstrcpynW(trainer_ui.status,L"Resolving loaded profile (up to 120 seconds). Keep free roam running.",160);
        LeaveCriticalSection(&chat_ui.lock);return TRUE;
    }
    trainer_environment.desired.money_on=0;
    if(action==2) {
        if(value>=1440)return FALSE;trainer_environment.desired.clock_on=1;trainer_environment.desired.minutes=value;
    } else if(action==6)trainer_environment.desired.clock_on=0;
    else {
        unsigned preset=0;if(!trainer_weather_preset(process,p,value,&preset))return FALSE;
        trainer_environment.desired.weather=value;trainer_environment.desired.preset=preset;
    }
    ++trainer_environment.revision;if(!trainer_environment.revision)++trainer_environment.revision;
    trainer_environment.action=action;trainer_environment.waiting=TRUE;return TRUE;
}

static void trainer_profile_poll(void)
{
    if(!trainer_profile_scan.thread || WaitForSingleObject(trainer_profile_scan.thread,0)!=WAIT_OBJECT_0)return;
    ULONG_PTR context=0,cell=0;
    BOOL valid=trainer_profile_scan.success && trainer_profile_candidate(trainer_profile_scan.process,trainer_profile_scan.base,
        trainer_profile_scan.profile,&context,&cell) && context==trainer_profile_scan.context && cell==trainer_profile_scan.cell;
    if(valid) {
        trainer_environment.desired.money_on=trainer_profile_scan.operation;
        trainer_environment.desired.amount=trainer_profile_scan.amount;
        trainer_environment.desired.profile=trainer_profile_scan.profile;
        trainer_environment.desired.context=context;trainer_environment.desired.cell=cell;
        ++trainer_environment.revision;if(!trainer_environment.revision)++trainer_environment.revision;
        printf("TRAINER_PROFILE_RESOLVED matches=1 native_field=Main/Credits metadata_identity=verified\n");fflush(NULL);
    } else { trainer_environment.waiting=FALSE;trainer_result(L"Could not resolve exactly one loaded profile. Load free roam and retry."); }
    trainer_profile_close();
}
