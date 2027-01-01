#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "trainer/environment_native.h"
static unsigned char app[0x200],manager[0x200],visual[0x400],clock_data[0x200],weather_data[0x400];
static unsigned char presets[200*9];static uint64_t vector[3];static unsigned set_calls,apply_calls;
#define V(p,t,o) (*(t *)((unsigned char *)(p)+(o)))
static void TRAINER_ABI set_weather(void *owner,const void *settings)
{ ++set_calls;memcpy((unsigned char *)owner+0xf4,settings,100);V(owner,float,0x50)=V(settings,float,0x2c); }
static void TRAINER_ABI apply_weather(void *owner)
{ (void)owner;++apply_calls; }
static TrainerEnvironmentNative setup(void)
{
    memset(app,0,sizeof(app));memset(manager,0,sizeof(manager));memset(visual,0,sizeof(visual));
    memset(clock_data,0,sizeof(clock_data));memset(weather_data,0,sizeof(weather_data));set_calls=apply_calls=0;
    V(app,uint64_t,0x1d0)=(uintptr_t)manager;V(manager,uint64_t,0x128)=(uintptr_t)visual;
    V(visual,uint64_t,0)=100;V(visual,uint64_t,0x388)=(uintptr_t)clock_data;V(visual,uint64_t,0x58)=(uintptr_t)weather_data;
    V(clock_data,uint64_t,0)=200;V(clock_data,float,0x68)=1;V(clock_data,float,0x64)=5000;
    V(weather_data,uint64_t,0)=300;vector[0]=(uintptr_t)presets;vector[1]=(uintptr_t)(presets+sizeof(presets));vector[2]=vector[1];
    V(weather_data,uint64_t,0x1c0)=(uintptr_t)vector;
    return (TrainerEnvironmentNative){.enabled=1,.serial=1,.request={.clock_on=1,.minutes=1080,.weather=4,.preset=7},
        .api={.app=(uintptr_t)app,.visual_vt=100,.clock_vt=200,.weather_vt=300,.weather_set=set_weather,.weather_apply=apply_weather}};
}
static _Alignas(16) unsigned char profile_data[0x100],root_map[24],main_map[24],root_head[0x90],main_head[0x90],main_node[0x90],credits_node[0x90];
static uint64_t credit_cell[2];static unsigned credit_sets,credit_gets;
static uint32_t PROFILE_ABI credit_get(void *cell) { ++credit_gets;return *(uint32_t *)cell; }
static void PROFILE_ABI credit_set(void *cell,uint32_t amount) { ++credit_sets;*(uint32_t *)cell=amount; }
static void profile_tree(unsigned char *map,unsigned char *head,unsigned char *node,const char *name,unsigned kind,void *value)
{
    memset(map,0,24);memset(head,0,0x90);memset(node,0,0x90);
    V(map,uint64_t,0)=500;V(map,uint64_t,8)=(uintptr_t)head;V(map,uint64_t,16)=1;
    V(head,uint64_t,0)=V(head,uint64_t,8)=V(head,uint64_t,16)=(uintptr_t)node;head[24]=head[25]=1;
    V(node,uint64_t,0)=V(node,uint64_t,8)=V(node,uint64_t,16)=(uintptr_t)head;node[24]=1;
    memcpy(node+36,name,strlen(name)+1);V(node,uint64_t,0x70)=600;V(node,uint64_t,0x78)=(uintptr_t)value;V(node,uint32_t,0x80)=kind;
}
static int profile_fixture(void)
{
    TrainerEnvironmentNative state=setup();memset(profile_data,0,sizeof(profile_data));
    profile_tree(root_map,root_head,main_node,"Main",15,main_map);
    profile_tree(main_map,main_head,credits_node,"Credits",17,credit_cell);
    V(profile_data,uint64_t,0)=400;V(profile_data,uint64_t,0x58)=(uintptr_t)root_map;profile_data[0x88]=1;
    credit_cell[0]=38500;credit_cell[1]=1;credit_sets=credit_gets=0;
    state.api.profile=(TrainerProfileApi){400,500,600,credit_get,credit_set};
    state.request=(TrainerEnvironmentRequest){.money_on=1,.amount=99999999,.profile=(uintptr_t)profile_data,
        .context=(uintptr_t)(credits_node+0x70),.cell=(uintptr_t)credit_cell};
    trainer_environment_tick(&state,0,1,1);
    int ok=state.money_applied && !state.error && state.money_before==38500 && state.money_after==99999999 &&
        credit_sets==1 && credit_gets==2 && profile_data[0x89]==1;
    *(uint32_t *)credit_cell=99999998;trainer_environment_tick(&state,0,1,1);
    ok=ok && *(uint32_t *)credit_cell==99999998 && credit_sets==1;
    state.serial=2;state.request.money_on=2;trainer_environment_tick(&state,0,1,1);
    ok=ok && state.money_after==99999998 && credit_sets==1;
    state.serial=3;state.request.money_on=1;state.request.cell++;
    trainer_environment_tick(&state,0,1,1);ok=ok && state.error==5 && credit_sets==1;
    state.serial=4;state.request.cell--;profile_data[0x88]=0;
    trainer_environment_tick(&state,0,1,1);ok=ok && state.error==5 && credit_sets==1;
    printf("TRAINER_PROFILE_CURRENT_MAIN_CREDITS_NATIVE_TRANSACTION_READBACK_DIRTY_ONCE_AND_OWNERSHIP=%s\n",ok ? "PASS":"FAIL");return ok;
}
int main(void)
{
    TrainerEnvironmentNative state=setup();int ok=1;
    /* The engine can reset its source every frame while our displayed pair is
     * correct. That must not leave the menu waiting for 30 stable source frames. */
    for(unsigned i=0;i<60;i++) {
        V(clock_data,float,0x64)=5000+i;
        trainer_environment_tick(&state,0,0,1);
        float seconds[2]={V(clock_data,float,0x60),V(clock_data,float,0x64)};
        ok=ok && !state.held_frames && trainer_environment_clock_confirmed(&state,1,seconds);
        seconds[1]=5000;
        ok=ok && !trainer_environment_clock_confirmed(&state,1,seconds);
        seconds[1]=64800;
        ok=ok && !trainer_environment_clock_confirmed(&state,2,seconds);
    }
    printf("TRAINER_CLOCK_CONFIRM_FIRST_UPDATE_WITH_REPEATED_SOURCE_RESET=%s\n",ok ? "PASS":"FAIL");
    state=setup();
    for(unsigned i=0;i<240;i++) {
        /* Simulate the native setter/network update that caused the report. */
        if(!V(clock_data,unsigned char,0x7a))V(clock_data,float,0x64)=5000+i;
        if(!V(clock_data,unsigned char,0x78))V(clock_data,float,0x64)+=1;
        trainer_environment_tick(&state,0,0,1);
        ok=ok && V(clock_data,float,0x64)==64800;
    }
    ok=ok && state.held_frames==239 && set_calls==1 && apply_calls==1 && state.ack==1 && state.weather_owned;
    ok=ok && V(weather_data,unsigned char,0xf4)==1 && V(weather_data,uint32_t,0xf8)==7 &&
        V(weather_data,float,0x120)==.6f && V(weather_data,float,0x138)==0 && V(weather_data,float,0x148)==1;
    trainer_environment_tick(&state,0,0,0);
    ok=ok && !state.clock_owned && !state.weather_owned && state.stopped && V(clock_data,float,0x68)==1 &&
        !V(clock_data,unsigned char,0x78) && !V(clock_data,unsigned char,0x7a) && set_calls==2;
    state=setup();state.request.minutes=1440;trainer_environment_tick(&state,0,0,1);ok=ok && state.error==3 && !set_calls && !state.clock_owned;
    state=setup();V(weather_data,uint64_t,0)=301;trainer_environment_tick(&state,0,0,1);ok=ok && state.error==1 && !set_calls;
    state=setup();state.request.preset=9;trainer_environment_tick(&state,0,0,1);ok=ok && state.error==4 && !set_calls;
    state=setup();trainer_environment_tick(&state,0,1,1);ok=ok && !set_calls && !state.clock_owned && !state.ack;
    ok=profile_fixture() && ok;
    printf("TRAINER_ENVIRONMENT_HOLD_240_FRAMES_NATIVE_WEATHER_LEASE_RESTORE_AND_REFUSAL=%s\n",ok ? "PASS":"FAIL");return ok ? 0:1;
}
