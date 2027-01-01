#pragma once
#include "trainer/independent_native.h"
#include "build/trainer_independent.h"
#include "trainer/independent_overlay.h"
_Static_assert(sizeof(TrainerIndependentNative)<12288-TRAINER_INDEPENDENT_CONTROL,"private control/table separation");
static struct {
    Experiment experiment;ModuleRoute route;uint64_t frequency;ULONG_PTR base;
    TrainerIndependentRequest desired;uint32_t published;ULONGLONG lease_at,last,air_expires;
    Player air_player;float forward[2];BOOL air;
} trainer_private;
static BOOL trainer_private_world(HANDLE process,const Player *p,TrainerIndependentNative *state,ULONG_PTR *weather_owner)
{
    ULONG_PTR root=0,table=0,slots=0,population=0,spawning=0;
    if(!read_pointer(process,p->base+0xa882a18,&root) || !read_pointer(process,root+8,&table) || !read_pointer(process,table+0xe8,&slots))return FALSE;
    for(unsigned i=0;i<1024;i++) {
        ULONG_PTR owner=0,vt=0;if(!read_exact(process,slots+i*16,&owner,8))return FALSE;if(!owner || !read_exact(process,owner,&vt,8))continue;
        if(vt==p->base+0x6a55a98) { if(*weather_owner)return FALSE;*weather_owner=owner; }
        if(vt==p->base+0x6a5cd58)population=owner;
        /* Match unchanged base methods, accepting another tool's private
         * shadow table without changing or depending on that tool. */
        uint64_t methods[2],expected[2];
        if(read_exact(process,vt,methods,16) && read_exact(process,p->base+0x6a5d010,expected,16) && !memcmp(methods,expected,16)) {
            if(spawning)return FALSE;spawning=owner;state->gate_slot=slots+i*16;
        }
    }
    static const BYTE update[]={0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57};
    static const BYTE insert[]={0x40,0x53,0x48,0x83,0xec,0x30,0x48,0x8b,0xd9};
    static const BYTE erase[]={0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9};
    if(!*weather_owner || !spawning || !population || !equal_memory(process,p->base+0x2141d30,update,sizeof(update)) ||
       !equal_memory(process,p->base+0x6a55a98+21*8,&(ULONG_PTR){p->base+0x2141d30},8) ||
       !equal_memory(process,p->base+0x3e6d190,insert,sizeof(insert)) || !equal_memory(process,p->base+0x3e6e5c0,erase,sizeof(erase)))return FALSE;
    WorldSpawnGateApi *a=&state->gate.api;a->owner=(void *)spawning;a->gate_vtable=p->base+0x6dd7870;
    a->block=(WorldGateChange)(p->base+0x3e6d190);a->unblock=(WorldGateChange)(p->base+0x3e6e5c0);
    for(unsigned i=0;i<2;i++) {
        ULONG_PTR gate=0;if(!read_pointer(process,spawning+0x1a0+i*8,&gate) || !equal_memory(process,gate,&a->gate_vtable,8))return FALSE;
        a->gates[i]=(void *)gate;
    }
    snprintf(state->gate.key.text,16,"F6T_%08lx",GetCurrentProcessId());state->gate.key.length=strlen(state->gate.key.text);state->gate.key.capacity=15;
    WorldAiCleanup *c=&state->cleanup;ULONG_PTR festival=0,traffic=0;
    if(!read_pointer(process,population+0x120,&festival) || !read_pointer(process,population+0x128,&traffic) ||
       !equal_memory(process,festival,&(ULONG_PTR){p->base+0x6501c68},8) || !equal_memory(process,traffic,&(ULONG_PTR){p->base+0x6ddf780},8))return FALSE;
    *c=(WorldAiCleanup){.owner=(void *)population,.festival=(void *)festival,.traffic=(void *)traffic,
        .owner_vtable=p->base+0x6a5cd58,.festival_vtable=p->base+0x6501c68,.traffic_vtable=p->base+0x6ddf780,
        .clear_traffic=(WorldAiClear)(p->base+0x2174f10),.clear_festival=(WorldAiClear)(p->base+0x2174d20)};
    return TRUE;
}
static BOOL trainer_private_open(HANDLE process,const Player *p)
{
    if(trainer_private.experiment.allocation)return TRUE;
    TrainerIndependentNative state={0};ULONG_PTR owner=0,app=0;
    if(!trainer_private_world(process,p,&state,&owner) || !read_pointer(process,p->base+0xa82a8c0,&app) ||
       !trainer_environment_profile(process,p,&state.environment.api))return FALSE;
    trainer_private.frequency=calibrate_tsc();if(!trainer_private.frequency)return FALSE;
    HANDLE duplicate=NULL;
    if(!DuplicateHandle(GetCurrentProcess(),process,GetCurrentProcess(),&duplicate,0,FALSE,DUPLICATE_SAME_ACCESS))return FALSE;
    Experiment *e=&trainer_private.experiment;trainer_private.route=(ModuleRoute){.owner=owner,.original=p->base+0x6a55a98,.callback=p->base+0x2141d30,.callback_slot=21};
    *e=(Experiment){.process=duplicate,.pid=GetProcessId(duplicate),.module_route_context=&trainer_private.route};
    e->allocation=(ULONG_PTR)VirtualAllocEx(process,NULL,32768,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    if(!e->allocation) { CloseHandle(duplicate);memset(e,0,sizeof(*e));return FALSE; }
    trainer_private.route.clone=e->allocation+12288+8;uint64_t vtable[65];
    BOOL ok=read_exact(process,p->base+0x6a55a98-8,vtable,sizeof(vtable));vtable[22]=e->allocation;
    state.app=app;state.deadline=air_read_tsc()+trainer_private.frequency*3;state.environment.enabled=1;
    state.position=(TrainerMove)(p->base+0x31d7280);state.linear=(TrainerMove)(p->base+0x31d7ce0);
    state.angular=(TrainerMove)(p->base+0x3182b20);state.orientation=(TrainerMove)(p->base+0x31d7110);
    state.pending=trainer_private.desired;
    DWORD old;
    ok=ok && write_exact(process,e->allocation,trainer_independent_bytes,sizeof(trainer_independent_bytes)) &&
        write_exact(process,e->allocation+TRAINER_INDEPENDENT_RESUME,&trainer_private.route.callback,8) &&
        write_exact(process,e->allocation+TRAINER_INDEPENDENT_CONTROL,&state,sizeof(state)) &&
        write_exact(process,e->allocation+12288,vtable,sizeof(vtable)) &&
        VirtualProtectEx(process,(void *)e->allocation,8192,PAGE_EXECUTE_READ,&old) && FlushInstructionCache(process,(void *)e->allocation,8192) && module_patch(e,TRUE,NULL);
    if(!ok && !e->installed) { VirtualFreeEx(process,(void *)e->allocation,0,MEM_RELEASE);CloseHandle(duplicate);memset(e,0,sizeof(*e)); }
    if(ok) { trainer_private.published=state.pending.serial;trainer_private.base=p->base;puts("TRAINER_PRIVATE_ROUTE WeatherModule=yes graphics_hooks=no integrity_writes=no");fflush(NULL); }
    return ok;
}
static void trainer_private_close(void)
{
    Experiment *e=&trainer_private.experiment;if(!e->process)return;
    if(e->allocation && WaitForSingleObject(e->process,0)!=WAIT_OBJECT_0) {
        uint32_t stop=1;write_exact(e->process,e->allocation+TRAINER_INDEPENDENT_CONTROL+offsetof(TrainerIndependentNative,stop),&stop,4);
        for(;;) {
            if(WaitForSingleObject(e->process,0)==WAIT_OBJECT_0)break;
            TrainerIndependentNative state;
            if(read_exact(e->process,e->allocation+TRAINER_INDEPENDENT_CONTROL,&state,sizeof(state)) && state.stopped) {
                if(e->installed && !module_patch(e,FALSE,NULL)) { Sleep(10);continue; }
                Paused *threads=HeapAlloc(GetProcessHeap(),0,sizeof(Paused)*MAX_THREADS);unsigned count=0;
                BOOL quiet=threads && module_pause(e,threads,&count,TRUE);
                if(quiet) {
                    uint32_t active=1;quiet=read_exact(e->process,e->allocation+TRAINER_INDEPENDENT_ACTIVE,&active,4) && !active;
                    if(quiet)quiet=VirtualFreeEx(e->process,(void *)e->allocation,0,MEM_RELEASE);
                    resume_all(threads,count);
                }
                if(threads)HeapFree(GetProcessHeap(),0,threads);if(quiet)break;
            }
            Sleep(20);
        }
    }
    CloseHandle(e->process);memset(&trainer_private,0,sizeof(trainer_private));puts("TRAINER_PRIVATE_CLEANUP restored=yes");fflush(NULL);
}
static BOOL trainer_private_publish(const Player *p,TrainerIndependentNative *state)
{
    Experiment *e=&trainer_private.experiment;ULONG_PTR at=e->allocation+TRAINER_INDEPENDENT_CONTROL;
    uint64_t deadline=air_read_tsc()+trainer_private.frequency*3;
    if(!write_exact(e->process,at+offsetof(TrainerIndependentNative,deadline),&deadline,8) || !read_exact(e->process,at,state,sizeof(*state)))return FALSE;
    if(state->ack==trainer_private.published && trainer_private.desired.serial!=trainer_private.published) {
        ULONG_PTR pending=at+offsetof(TrainerIndependentNative,pending);
        if(!write_exact(e->process,pending+4,(unsigned char *)&trainer_private.desired+4,sizeof(trainer_private.desired)-4) ||
           !write_exact(e->process,pending,&trainer_private.desired.serial,4))return FALSE;
        trainer_private.published=trainer_private.desired.serial;
    }
    TrainerEnvironmentNative *native=&state->environment;
    if(native->ack==trainer_environment.published)trainer_environment.ack=native->ack;
    if(trainer_environment.revision!=trainer_environment.published && native->ack==trainer_environment.published) {
        TrainerEnvironmentApi api;if(!trainer_environment_profile(e->process,p,&api))return FALSE;
        ULONG_PTR env=at+offsetof(TrainerIndependentNative,environment);
        if(!write_exact(e->process,env+offsetof(TrainerEnvironmentNative,request),&trainer_environment.desired,sizeof(trainer_environment.desired)) ||
           !write_exact(e->process,env+offsetof(TrainerEnvironmentNative,serial),&trainer_environment.revision,4))return FALSE;
        trainer_environment.published=trainer_environment.revision;
    }
    if(native->error && trainer_environment.waiting) { trainer_environment.waiting=FALSE;trainer_result(L"Native identity changed; setting refused."); }
    BOOL confirmed=trainer_environment.action!=2;
    if(!confirmed && native->ack==trainer_environment.revision && native->clock_owned) {
        float seconds[2];confirmed=read_exact(e->process,native->clock+0x60,seconds,8) && trainer_environment_clock_confirmed(native,trainer_environment.revision,seconds);
    }
    if(trainer_environment.waiting && native->ack==trainer_environment.revision && !native->error && confirmed) {
        trainer_environment.waiting=FALSE;
        if(trainer_environment.action==1 || trainer_environment.action==7) {
            WCHAR text[160];swprintf(text,160,trainer_environment.action==1 ? L"Money set: %u CR; native readback verified.":L"Native balance: %u CR.",native->money_after);trainer_result(text);
            trainer_money_last_applied=trainer_environment.action==1 && native->money_applied;
            trainer_money_probe_observed=trainer_environment.action==7 && native->money_applied;trainer_environment.desired.money_on=0;
        }else trainer_result(L"Setting applied and verified through the private trainer callback.");
    }
    return TRUE;
}
static BOOL trainer_private_air_start(HANDLE process,const Player *p)
{
    Player current;if(!find_player(process,p->base,&current))return FALSE;
    float speed2=0;for(unsigned i=0;i<3;i++)speed2+=current.velocity[i]*current.velocity[i];if(speed2>=.25f)return FALSE;
    TrainerIndependentRequest *r=&trainer_private.desired;
    if(!read_exact(process,current.physics-0x530,r->position,16) || !read_exact(process,current.physics-0x4f0,r->basis,48))return FALSE;
    for(unsigned i=0;i<3;i++) { float *a=r->basis+i*4,n=a[0]*a[0]+a[1]*a[1]+a[2]*a[2];if(!isfinite(n) || n<.9f || n>1.1f)return FALSE; }
    float length=sqrtf(r->basis[8]*r->basis[8]+r->basis[10]*r->basis[10]);if(length<.5f)return FALSE;
    trainer_private.forward[0]=r->basis[8]/length;trainer_private.forward[1]=r->basis[10]/length;
    r->controller=current.controller;r->shared=current.shared;r->car=current.owner;r->physics=current.physics;
    r->physics_vt=p->base+0x6c4b5f0;r->car_vt=p->base+0x64a3d38;r->air=1;++r->serial;
    trainer_private.air_player=current;trainer_private.air=TRUE;trainer_private.last=GetTickCount64();trainer_private.air_expires=trainer_private.last+600000;return TRUE;
}
static BOOL trainer_private_poll(HANDLE process,const Player *p)
{
    trainer_profile_poll();
    if(trainer_private.air) {
        ULONGLONG now=GetTickCount64();
        if(chat_ui.paused || !foreground(GetProcessId(process)) || now>=trainer_private.air_expires || !same_player(process,&trainer_private.air_player)) {
            trainer_private.air=FALSE;trainer_private.desired.air=0;++trainer_private.desired.serial;
            EnterCriticalSection(&chat_ui.lock);trainer_ui.airbreak=FALSE;LeaveCriticalSection(&chat_ui.lock);
        }else {
            float dt=(float)(now-trainer_private.last)/1000;trainer_private.last=now;
            EnterCriticalSection(&chat_ui.lock);BOOL input=trainer_ui.open;LeaveCriticalSection(&chat_ui.lock);
            if(!input) { air_rotate(trainer_private.desired.basis,trainer_private.forward,(int)key('E')-(int)key('Q'),dt);
                air_integrate(trainer_private.desired.position,trainer_private.forward,(int)key('W')-(int)key('S'),(int)key('D')-(int)key('A'),(int)key(VK_SHIFT)-(int)key(VK_CONTROL),dt,8); }
            ++trainer_private.desired.serial;
        }
    }
    EnterCriticalSection(&chat_ui.lock);unsigned action=trainer_ui.pending,value=trainer_ui.value;trainer_ui.pending=0;trainer_ui.npcs=!trainer_private.desired.npcs;LeaveCriticalSection(&chat_ui.lock);
    if(action) {
        printf("TRAINER_MENU_REQUEST action=%u value=%u paused=%u\n",action,value,chat_ui.paused);fflush(NULL);
        if(chat_ui.paused)trainer_result(L"Resume free roam before applying.");
        else if(action==1 || action==2 || action==3 || action==6 || action==7) {
            if(!trainer_environment_request(process,p,action,value))trainer_result(L"Setting refused: load free roam and retry.");
        }else if(action==4) {
            BOOL ok=TRUE;
            if(trainer_private.air) { trainer_private.air=FALSE;trainer_private.desired.air=0;++trainer_private.desired.serial; }
            else ok=trainer_private_air_start(process,p);
            EnterCriticalSection(&chat_ui.lock);trainer_ui.airbreak=trainer_private.air;LeaveCriticalSection(&chat_ui.lock);
            trainer_result(ok ? L"Airbreak changed. Close F6 to fly; F8 stops the trainer.":L"Park on level ground before enabling airbreak.");
        }else if(action==5) { trainer_private.desired.npcs=!trainer_private.desired.npcs;++trainer_private.desired.serial;trainer_result(L"Local NPC blocker changed; other tools retain their own blockers."); }
    }
    if(!trainer_private.experiment.allocation && !trainer_world_needed() && !trainer_private.desired.air && !trainer_private.desired.npcs)return TRUE;
    if(!trainer_private_open(process,p)) { trainer_result(L"Private engine callback unavailable; no other hooks were changed.");return FALSE; }
    TrainerIndependentNative state;
    if(!trainer_private_publish(p,&state))return FALSE;
    if(state.error && state.ack==trainer_private.published && trainer_private.air) { trainer_private.air=FALSE;trainer_private.desired.air=0;++trainer_private.desired.serial;trainer_result(L"Airbreak stopped: local car changed."); }
    return TRUE;
}
static int trainer_independent_run(void)
{
    Experiment monitor;Player player;trainer_ui.enabled=TRUE;
    trainer_stop_event=CreateEventW(NULL,TRUE,FALSE,L"Local\\FH6TrainerStop");if(!trainer_stop_event)return 1;ResetEvent(trainer_stop_event);
    if(!connect_game(&monitor,&player)) { CloseHandle(trainer_stop_event);return 1; }
    if(!trainer_overlay_start(monitor.pid)) { trainer_overlay_stop();CloseHandle(monitor.process);CloseHandle(trainer_stop_event);return 1; }
    puts("TRAINER_READY F6=menu F8=exit independent_overlay=yes client_support_required=no");fflush(NULL);
    BOOL ok=TRUE;
    while(!InterlockedCompareExchange(&stop_requested,0,0) && WaitForSingleObject(trainer_stop_event,0)!=WAIT_OBJECT_0 && !note_target_exit(&monitor)) {
        chat_ui.paused=session_game_paused(monitor.process,player.base);
        if(!trainer_private_poll(monitor.process,&player)) { ok=FALSE;break; }Sleep(8);
    }
    trainer_profile_close();trainer_private_close();trainer_overlay_stop();CloseHandle(monitor.process);CloseHandle(trainer_stop_event);return ok ? 0:1;
}
static int trainer_independent_diagnostic(unsigned mode,unsigned amount)
{
    Experiment monitor;Player player;if(!connect_game(&monitor,&player))return 1;
    InitializeCriticalSection(&chat_ui.lock);chat_ui.initialized=TRUE;
    if(mode==12) {
        BOOL ok=trainer_private_air_start(monitor.process,&player) && trainer_private_open(monitor.process,&player);
        ULONGLONG until=GetTickCount64()+3000;uint64_t frames=0;float worst=0;
        while(ok && GetTickCount64()<until) {
            TrainerIndependentNative state;ok=trainer_private_publish(&player,&state) && !state.error;
            float position[4];if(ok)ok=read_exact(monitor.process,player.physics-0x530,position,16);
            if(ok) { float d=0;for(unsigned i=0;i<3;i++) { float a=position[i]-trainer_private.desired.position[i];d+=a*a; }if(d>worst)worst=d;frames=state.air_frames; }
            Sleep(8);
        }
        ok=ok && frames>30 && worst<1;
        printf("TRAINER_INDEPENDENT_AIR_CHECK=%s frames=%llu max_drift2=%.6f\n",ok ? "PASS":"FAIL",frames,worst);
        trainer_private_close();CloseHandle(monitor.process);DeleteCriticalSection(&chat_ui.lock);fflush(NULL);return ok ? 0:1;
    }
    BOOL check=mode==9,ok=TRUE;ULONGLONG until=GetTickCount64()+180000;
    unsigned action=mode==10 ? 1:7;
    if(check) { action=2;amount=1033; }
    if(check) {
        /* Exercise the same input queue as Enter, after the private route has
         * already been opened by an unrelated menu action. */
        trainer_ui.open=TRUE;trainer_ui.row=4;
        trainer_input(VK_RETURN,TRUE);trainer_input(VK_RETURN,FALSE);
        ok=trainer_private_poll(monitor.process,&player);
        trainer_ui.row=1;trainer_ui.minutes=amount;
        trainer_input(VK_RETURN,TRUE);trainer_input(VK_RETURN,FALSE);
        ok=ok && trainer_ui.busy && trainer_ui.pending==2 && trainer_private_poll(monitor.process,&player);
    }else ok=trainer_environment_request(monitor.process,&player,action,amount);
    while(ok && trainer_environment.waiting && GetTickCount64()<until) {
        chat_ui.paused=session_game_paused(monitor.process,player.base);ok=trainer_private_poll(monitor.process,&player);Sleep(8);
    }
    ok=ok && !trainer_environment.waiting;
    if(check && ok) {
        ok=trainer_environment_request(monitor.process,&player,3,4);until=GetTickCount64()+10000;
        unsigned samples=0;
        while(ok && GetTickCount64()<until) {
            chat_ui.paused=session_game_paused(monitor.process,player.base);ok=trainer_private_poll(monitor.process,&player);
            TrainerIndependentNative state;
            if(ok && read_exact(monitor.process,trainer_private.experiment.allocation+TRAINER_INDEPENDENT_CONTROL,&state,sizeof(state)) &&
               !trainer_environment.waiting && state.environment.clock_owned && state.environment.weather_owned &&
               state.environment.observed_time>=61979.5f && state.environment.observed_time<=61980.5f &&
               state.environment.observed_rain>.59f && state.environment.observed_rain<.61f)++samples;
            Sleep(8);
        }
        ok=ok && samples>100;printf("TRAINER_INDEPENDENT_WORLD_CHECK=%s samples=%u\n",ok ? "PASS":"FAIL",samples);
    }else ok=ok && (mode==10 ? trainer_money_last_applied:trainer_money_probe_observed);
    trainer_profile_close();trainer_private_close();CloseHandle(monitor.process);DeleteCriticalSection(&chat_ui.lock);
    printf("TRAINER_INDEPENDENT_DIAGNOSTIC=%s\n",ok ? "PASS":"FAIL");fflush(NULL);return ok ? 0:1;
}
