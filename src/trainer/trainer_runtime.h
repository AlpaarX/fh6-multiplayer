#pragma once
/* Runs on the existing helper polling thread, never in the input callback. */
static BOOL trainer_standalone;
static HANDLE trainer_stop_event;
static struct {
    Experiment experiment;Player player;BOOL active;
    float target[4],forward[2],basis[12];uint64_t frequency;
    ULONGLONG last,window,expires;
} trainer_air;
static void trainer_result(const WCHAR *);
#include "trainer/environment_runtime.h"
/* Native module routes never own the trainer's temporary guard. Preserve the
 * existing build checks while accepting only this process's active airbreak. */
static BOOL trainer_prepare_world_guard(Experiment *e,ULONG_PTR base,IntegrityGuard *guard)
{
    if(prepare_integrity_guard(e,base,guard))return TRUE;
    IntegrityGuard *owner=trainer_air.active && active_guard.installed ? &active_guard:NULL;
    return owner && guard->address==owner->address && guard->original==owner->original &&
        guard->replacement==owner->replacement && equal_memory(e->process,guard->address,&guard->replacement,8);
}
static void trainer_result(const WCHAR *text)
{
    EnterCriticalSection(&chat_ui.lock);trainer_ui.busy=FALSE;lstrcpynW(trainer_ui.status,text,160);LeaveCriticalSection(&chat_ui.lock);
}
static BOOL trainer_air_stop(void)
{
    if(!trainer_air.experiment.process)return TRUE;
    if(!end_airbreak(&trainer_air.experiment,"trainer"))return FALSE;
    CloseHandle(trainer_air.experiment.process);memset(&trainer_air,0,sizeof(trainer_air));
    EnterCriticalSection(&chat_ui.lock);trainer_ui.airbreak=FALSE;LeaveCriticalSection(&chat_ui.lock);return TRUE;
}
static BOOL trainer_air_start(void)
{
    if(!sp_module_route)return FALSE; /* legacy route owns the integrity callback */
    if(trainer_air.experiment.process && !trainer_air_stop())return FALSE;
    if(!connect_game(&trainer_air.experiment,&trainer_air.player))return FALSE;
    trainer_air.frequency=calibrate_tsc();
    if(!trainer_air.frequency || !begin_airbreak(&trainer_air.experiment,&trainer_air.player,
        trainer_air.target,trainer_air.forward,trainer_air.basis,trainer_air.frequency)) {
        if(!trainer_air_stop())InterlockedExchange(&stop_requested,1);return FALSE;
    }
    trainer_air.active=TRUE;trainer_air.last=GetTickCount64();trainer_air.window=trainer_air.last+10000;trainer_air.expires=trainer_air.last+600000;
    EnterCriticalSection(&chat_ui.lock);trainer_ui.airbreak=TRUE;LeaveCriticalSection(&chat_ui.lock);return TRUE;
}
static void trainer_air_tick(void)
{
    if(!trainer_air.active)return;
    Experiment *e=&trainer_air.experiment;ULONGLONG now=GetTickCount64();
    if(!foreground(e->pid) || chat_ui.paused || now>=trainer_air.expires ||
       !same_player(e->process,&trainer_air.player) || InterlockedCompareExchange(&stop_requested,0,0)) {
        if(trainer_air_stop())trainer_result(L"Airbreak OFF: focus, pause, car change, or session limit.");
        else { InterlockedExchange(&stop_requested,1);trainer_result(L"Airbreak cleanup pending. Check the helper log."); }return;
    }
    if(now>=trainer_air.window) {
        BOOL ok=refresh_integrity_window(e,&active_guard) && resume_air_after_window(e,trainer_air.frequency);
        trainer_air.window=GetTickCount64()+10000;trainer_air.last=GetTickCount64();
        if(!ok) { if(!trainer_air_stop())InterlockedExchange(&stop_requested,1);trainer_result(L"Airbreak stopped: maintenance failed."); }return;
    }
    float dt=(float)(now-trainer_air.last)/1000;trainer_air.last=now;if(dt>.05f)dt=.05f;
    EnterCriticalSection(&chat_ui.lock);BOOL input=trainer_ui.open || chat_ui.typing;LeaveCriticalSection(&chat_ui.lock);
    if(!input) {
        air_rotate(trainer_air.basis,trainer_air.forward,(int)key('E')-(int)key('Q'),dt);
        air_integrate(trainer_air.target,trainer_air.forward,(int)key('W')-(int)key('S'),
            (int)key('D')-(int)key('A'),(int)key(VK_SHIFT)-(int)key(VK_CONTROL),dt,8);
    }
    LONG state=0,enabled=0,pending=1;uint64_t lease=air_read_tsc()+trainer_air.frequency*2;
    BOOL ok=read_exact(e->process,e->allocation+AIR_ENABLED,&enabled,4) && enabled &&
        read_exact(e->process,e->allocation+MOVE_STATE,&state,4) && put_control(e,AIR_DEADLINE,&lease,8);
    if(ok && (state==0 || state==3))ok=put_control(e,MOVE_DELTA,trainer_air.target,16) &&
        put_control(e,AIR_COMMAND_BASIS,trainer_air.basis,48) && put_control(e,MOVE_STATE,&pending,4);
    if(!ok) { if(!trainer_air_stop())InterlockedExchange(&stop_requested,1);trainer_result(L"Airbreak stopped: native lease or movement failed."); }
}
static void trainer_tick(HANDLE process,const Player *player)
{
    if(!trainer_standalone)return;
    trainer_air_tick();trainer_profile_poll();
    EnterCriticalSection(&chat_ui.lock);
    trainer_ui.host=world_net.host;trainer_ui.npcs=!(world_net.local_actual&WORLD_DISABLE_AI);
    unsigned action=trainer_ui.pending,value=trainer_ui.value;trainer_ui.pending=0;
    LeaveCriticalSection(&chat_ui.lock);
    if(!action)return;
    if((chat_ui.paused && action!=1) || InterlockedCompareExchange(&stop_requested,0,0)) { trainer_result(L"Resume free roam before applying.");return; }
    if(action==1 || action==2 || action==3 || action==6) {
        if(!trainer_environment_request(process,player,action,value))trainer_result(L"Setting refused. Load free roam and try again.");
    }
    if(action==4) {
        BOOL was=trainer_air.active,ok=(was ? trainer_air_stop():trainer_air_start());
        trainer_result(ok ? (was ? L"Airbreak OFF; normal physics restored.":L"Airbreak ON. Close menu with F6 to fly."):L"Airbreak refused. Park on level ground; check the helper log.");
    }
    if(action==5) {
        uint32_t before=world_net.desired;
        world_net.desired=before ? 0:WORLD_DISABLE_AI;
        trainer_result(world_net.desired!=before ? L"NPC change requested; waiting for native confirmation.":L"NPC setting could not be saved. Check chat for details.");
    }
}

static int trainer_run(void)
{
    Experiment monitor;Player player;sp_module_route=TRUE;trainer_standalone=TRUE;trainer_ui.enabled=TRUE;
    trainer_stop_event=CreateEventW(NULL,TRUE,FALSE,L"Local\\FH6TrainerStop");
    if(!trainer_stop_event)return 1;ResetEvent(trainer_stop_event);
    if(!connect_game(&monitor,&player)) { puts("TRAINER_REFUSED=game-or-build");CloseHandle(trainer_stop_event);return 1; }
    if(!chat_ui_start(monitor.pid)) { chat_ui_stop();CloseHandle(monitor.process);CloseHandle(trainer_stop_event);return 1; }
    world_net.initialized=TRUE;world_net.host=TRUE;world_net.desired=0;
    puts("TRAINER_READY F6=menu F7=exit game_frame=yes");fflush(NULL);
    while(!InterlockedCompareExchange(&stop_requested,0,0) &&
          (!sp_launcher_stop || WaitForSingleObject(sp_launcher_stop,0)!=WAIT_OBJECT_0) &&
          WaitForSingleObject(trainer_stop_event,0)!=WAIT_OBJECT_0 && !note_target_exit(&monitor)) {
        if(foreground(monitor.pid) && !chat_ui.typing && key(VK_F7))break;
        chat_ui.paused=session_game_paused(monitor.process,player.base);
        world_net.local_status=world_control_update(monitor.process,&player,world_net.desired,&world_net.local_actual);
        trainer_tick(monitor.process,&player);Sleep(8);
    }
    while(!trainer_air_stop())Sleep(20);
    trainer_profile_close();world_control_close();chat_ui_stop();CloseHandle(monitor.process);CloseHandle(trainer_stop_event);return 0;
}

static int trainer_money_apply_run(unsigned amount,BOOL probe)
{
    Experiment monitor;Player player;sp_module_route=TRUE;
    if(!connect_game(&monitor,&player))return 1;
    InitializeCriticalSection(&chat_ui.lock);
    BOOL ok=trainer_environment_request(monitor.process,&player,probe ? 7:1,amount);
    ULONGLONG expires=GetTickCount64()+180000;
    while(ok && trainer_environment.waiting && GetTickCount64()<expires && !InterlockedCompareExchange(&stop_requested,0,0)) {
        trainer_profile_poll();uint32_t actual;
        uint32_t status=world_control_update(monitor.process,&player,0,&actual);
        if(status>=WORLD_UNSUPPORTED) { ok=FALSE;break; }
        Sleep(8);
    }
    trainer_profile_close();world_control_close();CloseHandle(monitor.process);DeleteCriticalSection(&chat_ui.lock);
    BOOL applied=probe ? trainer_money_probe_observed:trainer_money_last_applied;
    printf(probe ? "TRAINER_MONEY_PROBE=%s\n":"TRAINER_MONEY_SET=%s\n",applied ? "PASS":"FAIL");fflush(NULL);return applied ? 0:1;
}
