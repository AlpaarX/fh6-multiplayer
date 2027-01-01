#pragma once
/* Shared vehicle/native adapter implementation. Entry/session ownership belongs
 * to src/client; research fixtures remain guarded from production builds. */
/* Solo individual-car experiment. Native calls run in the existing engine
 * update context. The default preflight and fixtures never alter the game. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include "native/airbreak_support.h"
#ifndef FH6_CLIENT_PRODUCTION
#include "native_airbreak_fixture.h"
#endif
#include "vehicles/spawn_command.h"
#include "vehicles/remote_model.h"
#include "audio/audio_live.h"
#include "world/world_native.h"
#include "world/world_client.h"
#include "audio/audio_native_entries.h"
#include "map/native_map_entries.h"
#include "world/skid_entries.h"
#include "build/spawn_hook.h"
#include "build/module_hook.h"

_Static_assert(sizeof(SpawnCommand)<=1280,"command page capacity");
_Static_assert(SPAWN_ACTIVE==MOVE_ACTIVE,"shared quiescence offset");
_Static_assert(MODULE_ACTIVE==SPAWN_ACTIVE && MODULE_CONTEXT==SPAWN_CONTEXT,"module control layout");
static const BYTE spawn_original[5]={0x48,0x89,0x5c,0x24,0x18};
static DWORD sp_observe_ms=15000;
static DWORD sp_copy_trial_ms=10000;
static BOOL sp_session_stop;
static BOOL sp_model_changed;
static BOOL sp_restart_session,sp_can_retry;
static unsigned sp_test_cycles,sp_test_completed;
static BOOL sp_module_route;
static BOOL sp_coast_windows;
static BOOL sp_native_audio,sp_audio_sweep;
static AudioLiveApi sp_audio_api;
static BOOL sp_duration_allows(unsigned mode,ULONGLONG elapsed)
{ return mode==6 || elapsed<(mode>=3 ? 660000:150000); }
static BOOL sp_hold_expired(unsigned mode,ULONGLONG elapsed)
{ return mode!=6 && elapsed>=(mode>=3 ? 600000:sp_copy_trial_ms); }
static DWORD sp_cleanup_watch_ms(unsigned mode,BOOL final_watch,BOOL diagnostic)
{ return mode==4 || (mode==6 && (!final_watch || !diagnostic)) ? 1000:60000; }
static HANDLE sp_launcher_stop;
static void sp_poll_launcher_stop(void)
{
    if(sp_launcher_stop && WaitForSingleObject(sp_launcher_stop,0)==WAIT_OBJECT_0)
        InterlockedExchange(&stop_requested,1);
}

#include "session/chat_ui.h"
#include "motion/pose_network.h"
#include "ui/player_tag.h"
#include "session/session_network.h"
#include "audio/presentation_sweep.h"
#include "trainer/trainer_runtime.h"
#include "profiles/profile_session.h"
/* Edge-trigger spawning; holding F6 across a completed cycle cannot spawn
 * again. Keys pressed in another window are consumed without an action. */
static unsigned sp_hotkey_action(BOOL spawn_down, BOOL quit_down, BOOL focused, BOOL *was_down)
{
    BOOL edge=spawn_down && !*was_down;*was_down=spawn_down;
    return focused && quit_down ? 2 : focused && edge ? 1 : 0;
}

#include "vehicles/module_route.h"

static BOOL sp_patch(Experiment *e, BOOL install, const Player *player)
{
    if(sp_module_route)return module_patch(e,install,player);
    Paused *threads=HeapAlloc(GetProcessHeap(),0,sizeof(Paused)*MAX_THREADS); unsigned count=0;
    if (!threads) return FALSE;
    if (!pause_all(e,threads,&count)) { HeapFree(GetProcessHeap(),0,threads); return FALSE; }
    const BYTE *expected=install ? spawn_original : e->jump;
    const BYTE *replacement=install ? e->jump : spawn_original;
    BOOL ok=equal_memory(e->process,e->site,expected,5);
    if (ok && player) ok=same_player(e->process,player);
    DWORD old=0,ignored;
    if (ok) ok=VirtualProtectEx(e->process,(void *)e->site,5,PAGE_EXECUTE_READWRITE,&old);
    if (ok) {
        ok=write_exact(e->process,e->site,replacement,5) && equal_memory(e->process,e->site,replacement,5) &&
            FlushInstructionCache(e->process,(void *)e->site,5);
        if (ok) e->installed=install;
        else {
            BOOL rolled_back=write_exact(e->process,e->site,expected,5) && equal_memory(e->process,e->site,expected,5);
            FlushInstructionCache(e->process,(void *)e->site,5);
            printf("SPAWN_PATCH_FAILURE rollback=%s\n",rolled_back ? "verified" : "FAILED");
        }
        if (!VirtualProtectEx(e->process,(void *)e->site,5,old,&ignored)) ok=FALSE;
    }
    BOOL resumed=resume_all(threads,count); HeapFree(GetProcessHeap(),0,threads);
    return resumed && ok;
}
static BOOL sp_allocate(Experiment *e, const SpawnCommand *command)
{
    if(sp_module_route)return module_allocate(e,command);
    ULONG_PTR aligned=e->site & ~(ULONG_PTR)0xffff;
    for (ULONG_PTR d=0x10000;d<0x70000000 && !e->allocation;d+=0x10000) {
        ULONG_PTR candidate[2]={aligned-d,aligned+d};
        for (unsigned i=0;i<2 && !e->allocation;i++)
            if (candidate[i]>=0x10000) e->allocation=(ULONG_PTR)VirtualAllocEx(e->process,(void *)candidate[i],8192,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE);
    }
    if (!e->allocation) return FALSE;
    static BYTE bytes[sizeof(spawn_hook_bytes)]; memcpy(bytes,spawn_hook_bytes,sizeof(bytes));
    ULONG_PTR resume=e->site+5;
    memcpy(bytes+SPAWN_RESUME,&resume,8); memcpy(bytes+SPAWN_CONTEXT,command,sizeof(*command));
    DWORD old;
    if (!write_exact(e->process,e->allocation,bytes,sizeof(bytes)) ||
        !VirtualProtectEx(e->process,(void *)e->allocation,4096,PAGE_EXECUTE_READ,&old) ||
        !FlushInstructionCache(e->process,(void *)e->allocation,4096)) return FALSE;
    int64_t relative=(int64_t)e->allocation-(int64_t)(e->site+5);
    if (relative<INT32_MIN || relative>INT32_MAX) return FALSE;
    int32_t rel=(int32_t)relative; e->jump[0]=0xe9; memcpy(e->jump+1,&rel,4);
    return TRUE;
}
static BOOL sp_read(Experiment *e, SpawnCommand *c)
{ return read_exact(e->process,e->allocation+SPAWN_CONTEXT,c,sizeof(*c)); }
static BOOL sp_field(Experiment *e, SIZE_T offset, const void *value, SIZE_T size)
{ return write_exact(e->process,e->allocation+SPAWN_CONTEXT+offset,value,size); }
static BOOL sp_state(Experiment *e, unsigned state)
{ return sp_field(e,offsetof(SpawnCommand,state),&state,4); }
static BOOL sp_request_remove(Experiment *e)
{ unsigned cancel=1;return sp_field(e,offsetof(SpawnCommand,cancel),&cancel,4); }
static BOOL sp_unpatch(Experiment *e)
{
    for (unsigned i=0;e->installed && i<100;i++) { if (sp_patch(e,FALSE,NULL)) break; Sleep(10); }
    return !e->installed;
}
static BOOL sp_cleanup(Experiment *e, IntegrityGuard *g)
{
    /* Every retained experiment has its own handle/allocation. A different
     * experiment may already have reported this game's exit. */
    if(note_target_exit(e)) { g->installed=FALSE;return TRUE; }
    if(sp_module_route && e->allocation && !module_world_stop(e))return FALSE;
    if(sp_module_route && e->allocation && !module_skid_stop(e))return FALSE;
    if(sp_module_route && e->allocation && !module_map_stop(e))return FALSE;
    if(sp_module_route && e->allocation && !module_audio_stop(e))return FALSE;
    if (!sp_unpatch(e)) return FALSE;
    if (g->installed && !exchange_integrity_guard(e,g,FALSE)) return FALSE;
    if(sp_module_route && e->allocation) {
        if(!module_release(e))return FALSE;
    } else if (e->allocation && !VirtualFreeEx(e->process,(void *)e->allocation,0,MEM_RELEASE)) return FALSE;
    e->allocation=0;
    return equal_memory(e->process,e->site,spawn_original,5);
}

#include "world/world_runtime.h"
#ifndef FH6_CLIENT_PRODUCTION
#include "world_exit_fixture.h"
#include "world_network_fixture.h"
#endif

/* Reuse the separately fixture-tested physics trampoline, filtered to the
 * newly retained car. The local player's receiver is never published here. */
static BOOL sp_physics_begin(Experiment *e, const Player *player, SpawnCommand *c,
                             const float basis[12], uint64_t frequency)
{
    ULONG_PTR physics=0,vt=0;
    if(!c->car || (ULONG_PTR)c->car==player->owner ||
       !read_pointer(e->process,(ULONG_PTR)c->car+0x7740,&physics) || physics==player->physics ||
       !read_pointer(e->process,physics,&vt) || vt!=player->base+0x6c4b5f0)return FALSE;
    e->receiver=physics-0x570;e->interface_vtable=vt;e->setter=player->base+0x31d7280;
    if(!allocate_hook(e))return FALSE;
    LONG one=1,zero=0;uint64_t lease=air_read_tsc()+frequency*2;
    ULONG_PTR linear=player->base+0x31d7ce0,angular=player->base+0x3182b20,orientation=player->base+0x31d7110;
    BOOL ok=put_control(e,AIR_MODE,&one,4) && put_control(e,AIR_TARGET,c->target,16) &&
        put_control(e,AIR_BASIS,basis,48) && put_control(e,AIR_COMMAND_BASIS,basis,48) &&
        put_control(e,AIR_LINEAR_SETTER,&linear,8) && put_control(e,AIR_ANGULAR_SETTER,&angular,8) &&
        put_control(e,AIR_ORIENTATION_SETTER,&orientation,8) && put_control(e,AIR_DEADLINE,&lease,8) &&
        put_control(e,AIR_EXPIRED,&zero,4) && patch(e,TRUE,player) && put_control(e,AIR_ENABLED,&one,4);
    printf("SPAWN_PHYSICS_HOLD_BEGIN verified=%s owner=0x%llx receiver=0x%llx local_player_untouched=yes\n",
        ok ? "yes":"NO",(ULONGLONG)c->car,(ULONGLONG)e->receiver);fflush(NULL);return ok;
}
static BOOL sp_physics_stop(Experiment *e)
{
    if(!e->allocation)return TRUE;
    LONG zero=0;uint64_t frames=0;read_exact(e->process,e->allocation+AIR_FRAMES,&frames,8);
    BOOL ok=put_control(e,AIR_ENABLED,&zero,4) && remove_hook(e);
    printf("SPAWN_PHYSICS_HOLD_END frames=%llu original_code=%s allocation_released=%s\n",
        frames,ok ? "yes":"NO",e->allocation ? "NO":"yes");fflush(NULL);return ok;
}

#ifndef FH6_CLIENT_PRODUCTION
#include "vehicle_lifecycle_fixture.h"
#endif

static BOOL sp_native_entries(Experiment *e, ULONG_PTR base)
{
    static const struct { ULONG_PTR rva; BYTE bytes[16]; } entries[]={
        {0x29849e0,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x4c,0x24,0x08,0x55,0x56,0x57,0x41,0x54,0x41}},
        {0x2987b10,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x81,0xc1,0xc8,0x06,0,0}},
        {0x42e0b0,{0xe9,0xab,0x06,0,0,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
        {0x42e0d0,{0x48,0x85,0xc9,0x74,0x22,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0xfe,0x04}},
        {0x2a07ab0,{0x48,0x89,0x5c,0x24,0x20,0x4c,0x89,0x44,0x24,0x18,0x48,0x89,0x54,0x24,0x10,0x55}},
        {0x2abd8d0,{0x48,0x8b,0xc4,0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x18,0x57,0x48,0x81,0xec,0xe0}},
        {0x2ac3e10,{0x40,0x53,0x48,0x83,0xec,0x60,0x48,0x8b,0x81,0xe0,0x02,0,0,0x48,0x8d,0x54}},
        {0x2aa3cc0,{0x40,0x57,0x48,0x83,0xec,0x30,0x80,0xb9,0x61,0x93,0,0,0,0x48,0x8b,0xf9}},
        {0x8f5170,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57}},
        {0x1a662d0,{0x48,0x89,0x5c,0x24,0x08,0x4c,0x89,0x4c,0x24,0x20,0x4c,0x89,0x44,0x24,0x18,0x48}}};
    for(unsigned i=0;i<sizeof(entries)/sizeof(entries[0]);i++)
        if(!equal_memory(e->process,base+entries[i].rva,entries[i].bytes,16)) {
            printf("SPAWN_NATIVE_ENTRY_MISMATCH rva=0x%llx\n",(ULONGLONG)entries[i].rva);
            return FALSE;
        }
    return TRUE;
}
static BOOL sp_window(Experiment *e, Experiment *physics, IntegrityGuard *g, uint64_t frequency, const Player *network_player)
{
    LONG zero=0,one=1;
    BOOL coast_armed=FALSE;
    if(network_player && sp_coast_windows) {
        SpawnCommand before;PoseFrame frame={0};_Alignas(16) float velocity[4]={0},p0[4],p1[4],basis[12];
        uint64_t now=air_read_tsc();
        if(sp_read(e,&before) && before.state==SP_READY && before.coast_set_velocity &&
           pose_buffer_frame(&net.poses,now,&frame) && pose_frame_sample(&frame,now,p0,basis) &&
           pose_frame_sample(&frame,now+frequency/100,p1,basis)) {
            float speed2=0;
            for(unsigned i=0;i<3;i++) { velocity[i]=(p1[i]-p0[i])*100;speed2+=velocity[i]*velocity[i]; }
            /* Deliberately bounded experiment, not general road-speed prediction. */
            if(isfinite(speed2) && speed2<=25 && speed2>.0001f) {
                if(!sp_field(e,offsetof(SpawnCommand,coast_velocity),velocity,16) ||
                   !sp_field(e,offsetof(SpawnCommand,window_coast),&one,4))return FALSE;
                ULONGLONG until=GetTickCount64()+250;
                do {
                    SpawnCommand current;if(!sp_read(e,&current))return FALSE;
                    if(current.coast_updates>before.coast_updates) { coast_armed=TRUE;break; }
                    Sleep(2);
                }while(GetTickCount64()<until);
            }
        }
    }
    if(physics->installed && (!put_control(physics,AIR_ENABLED,&zero,4) || !patch(physics,FALSE,NULL)))return FALSE;
    if(!sp_unpatch(e) || !exchange_integrity_guard(e,g,FALSE))return FALSE;
    puts("SPAWN_CLEAN_WINDOW_BEGIN original_code=yes original_callback=yes");fflush(NULL);
    SpawnCommand diagnostic={0};float previous_position[3]={0},previous_remote[3]={0};
    BOOL measuring=network_player && sp_read(e,&diagnostic) && diagnostic.car &&
        read_physics_position(e->process,network_player->base,(ULONG_PTR)diagnostic.car,previous_position);
    ULONG_PTR measured_physics=0;float measured_velocity[3]={0},initial_speed=0,final_speed=0;
    if(measuring) {
        memcpy(previous_remote,net.remote.position,12);
        if(read_pointer(e->process,(ULONG_PTR)diagnostic.car+0x7740,&measured_physics) &&
           read_xyz(e->process,measured_physics-0x550,measured_velocity)) {
            for(unsigned i=0;i<3;i++)initial_speed+=measured_velocity[i]*measured_velocity[i];
            initial_speed=sqrtf(initial_speed);
        }
    }
    uint64_t received_before=net.received,updates_before=diagnostic.pose_applied;
    ULONGLONG window_started=GetTickCount64(),end=window_started+1000;
    float observed_path=0,remote_path=0;
    while(GetTickCount64()<end) {
        Sleep(10);if(note_target_exit(e))return FALSE;
        if(network_player) { sp_poll_launcher_stop();if(!net_poll(e->process,network_player))return FALSE; }
        if(measuring) {
            float position[3],distance=0,remote_distance=0;
            if(read_physics_position(e->process,network_player->base,(ULONG_PTR)diagnostic.car,position)) {
                for(unsigned i=0;i<3;i++) {
                    float d=position[i]-previous_position[i];distance+=d*d;
                    d=net.remote.position[i]-previous_remote[i];remote_distance+=d*d;
                }
                observed_path+=sqrtf(distance);remote_path+=sqrtf(remote_distance);
                memcpy(previous_position,position,12);memcpy(previous_remote,net.remote.position,12);
            }
        }
    }
    if(measuring && sp_read(e,&diagnostic)) {
        if(measured_physics && read_xyz(e->process,measured_physics-0x550,measured_velocity)) {
            for(unsigned i=0;i<3;i++)final_speed+=measured_velocity[i]*measured_velocity[i];
            final_speed=sqrtf(final_speed);
        }
        printf("NETWORK_WINDOW_DIAGNOSTIC duration_ms=%llu packets=%llu native_pose_updates=%llu observed_path_m=%.4f remote_path_m=%.4f coast_armed=%u initial_speed_m_s=%.4f final_speed_m_s=%.4f\n",
            GetTickCount64()-window_started,net.received-received_before,diagnostic.pose_applied-updates_before,observed_path,remote_path,coast_armed,initial_speed,final_speed);fflush(NULL);
    }
    if(network_player && !sp_field(e,offsetof(SpawnCommand,window_coast),&zero,4))return FALSE;
    uint64_t lease=air_read_tsc()+frequency*3;
    if(!sp_field(e,offsetof(SpawnCommand,deadline),&lease,8) || !exchange_integrity_guard(e,g,TRUE))return FALSE;
    if(physics->allocation) {
        uint64_t physics_lease=air_read_tsc()+frequency*2,started=air_read_tsc();
        SpawnCommand c;
        if(!sp_read(e,&c))return FALSE;
        if(c.car && (c.state==SP_READY || c.state==SP_PLACING)) {
            if(!sp_field(e,offsetof(SpawnCommand,placement_started),&started,8) ||
               !sp_field(e,offsetof(SpawnCommand,placement_updates),&zero,4) || !sp_state(e,SP_PLACING) ||
               !put_control(physics,AIR_DEADLINE,&physics_lease,8) || !patch(physics,TRUE,NULL) ||
               !put_control(physics,AIR_ENABLED,&one,4))return FALSE;
        }
    }
    if(!sp_patch(e,TRUE,NULL))return FALSE;
    puts("SPAWN_CLEAN_WINDOW_END");fflush(NULL);return TRUE;
}
static BOOL sp_find_module(HANDLE process, ULONG_PTR base, ULONG_PTR *module)
{
    ULONG_PTR root=0,table=0,slots=0;*module=0;
    if(!read_pointer(process,base+0xa882a18,&root) || !read_pointer(process,root+8,&table) ||
       !read_pointer(process,table+0xe8,&slots))return FALSE;
    for(unsigned i=0;i<1024;i++) {
        ULONG_PTR object=0,vt=0;
        if(read_pointer(process,slots+i*16ULL,&object) && read_pointer(process,object,&vt) && vt==base+0x694ee88) {
            if(*module && *module!=object)return FALSE;
            *module=object;
        }
    }
    return *module!=0;
}
static BOOL sp_asset_name(HANDLE process,ULONG_PTR object,char name[64])
{
    ULONG_PTR data=0;uint64_t length=0,capacity=0;
    if(!read_pointer(process,object+0x2f0,&data) || !read_exact(process,data+16,&length,8) ||
       !read_exact(process,data+24,&capacity,8) || !length || length>=64 || length>capacity)return FALSE;
    ULONG_PTR text=data;if(capacity>15 && !read_pointer(process,data,&text))return FALSE;
    if(!read_exact(process,text,name,(SIZE_T)length))return FALSE;name[length]=0;return TRUE;
}
static BOOL sp_verify_customization(HANDLE process,ULONG_PTR car,ULONG_PTR spec,uint32_t bytes)
{
    CarSpecHeader header;ULONG_PTR info=0;
    if(bytes<CAR_SPEC_BASE || !read_exact(process,spec,&header,sizeof(header)) || header.parts_bytes!=CAR_PART_BYTES ||
       !read_pointer(process,car+0x2e0,&info))return FALSE;
    BYTE expected[CAR_PART_BYTES],actual[CAR_PART_BYTES];
    if(!read_exact(process,spec+CAR_SPEC_HEADER,expected,sizeof(expected)) || !read_exact(process,info,actual,sizeof(actual)) ||
       memcmp(expected,actual,sizeof(actual)))return FALSE;
    if(!header.appearance_bytes)return TRUE;
    ULONG_PTR resource=0,stream=0,buffer=0;uint32_t type=0;uint64_t size=0;
    if(!read_pointer(process,info+0x298,&resource) || !read_exact(process,resource+0x60,&type,4) || type!=2 ||
       !read_pointer(process,resource+0xa8,&stream) || !read_pointer(process,stream+0x30,&buffer) ||
       !read_exact(process,stream+0x38,&size,8) || size!=header.appearance_bytes)return FALSE;
    BYTE a[512],b[512];
    for(uint32_t at=0;at<header.appearance_bytes;at+=sizeof(a)) {
        SIZE_T count=header.appearance_bytes-at;if(count>sizeof(a))count=sizeof(a);
        if(!read_exact(process,spec+CAR_SPEC_BASE+at,a,count) || !read_exact(process,buffer+at,b,count) || memcmp(a,b,count))return FALSE;
    }
    return TRUE;
}
#include "audio/presentation_host.h"
/* A peer can move/teleport between native activation and this host check.
 * Verify against accepted playback as well as the initial placement target. */
static BOOL sp_ready_position(unsigned mode,const SpawnCommand *c,const float position[3],const PoseFrame *published,uint64_t stamp)
{
    float distance=0;
    for(unsigned i=0;i<3;i++) { if(!isfinite(position[i]))return FALSE;float d=position[i]-c->target[i];distance+=d*d; }
    if(distance<100)return TRUE;
    if(mode!=6 || !c->remote_motion)return FALSE;
    const PoseFrame *frames[]={&c->playback_frame,published};
    for(unsigned frame=0;frame<2;frame++) {
        _Alignas(16) float expected[4],basis[12];
        if(!frames[frame] || !pose_frame_sample(frames[frame],stamp,expected,basis))continue;
        distance=0;for(unsigned i=0;i<3;i++) { float d=position[i]-expected[i];distance+=d*d; }
        if(distance<100)return TRUE;
    }
    return FALSE;
}
static BOOL server_spawn_native_tick(Experiment *e,const Player *player,const SpawnCommand *command,BOOL stopping)
{
    BOOL bound=server_spawn.dedicated ?
        (net.authenticated && net_server_live() && !session_net.server_stopped &&
         server_spawn.received_host==net.server_epoch && server_spawn.target.recipient_stream==net.stream &&
         dedicated_control_bound(&dedicated_control,net.server_epoch,net.stream) &&
         server_spawn.received_sequence==dedicated_control.desired.revision):
        (net.active && net.remote_stream==server_spawn.received_host);
    if(!server_spawn.received || server_spawn.applied || server_spawn.host || !bound)return TRUE;
    if(command->join_spawn.state==3 && command->join_spawn.ticket==server_spawn.received_sequence &&
       command->join_spawn.host_stream==server_spawn.received_host) {
        server_spawn.applied=TRUE;server_spawn_ack();chat_ui_notice(L"[SPAWN] Arrived at the server spawn.",RGB(255,225,70));
        printf("SERVER_SPAWN native_placement=applied owner=0x%llx\n",command->join_spawn.owner);fflush(NULL);return TRUE;
    }
    /* A completed placement remains complete if pause begins or a peer joins
     * before the host observes it; never replay the same revision on handoff. */
    if(stopping || chat_ui.paused || (command->state!=SP_READY && command->state!=SP_LOCAL_ONLY))return TRUE;
    if(server_spawn.dedicated && command->join_spawn.state==4 &&
       command->join_spawn.ticket==server_spawn.received_sequence && command->join_spawn.host_stream==server_spawn.received_host) {
        server_spawn_dedicated_status(3);server_spawn.received=FALSE;
        chat_ui_notice(L"[SPAWN] Native server placement was refused; check the client log.",RGB(255,90,75));return TRUE;
    }
    if(command->join_spawn.state==1 || command->join_spawn.state==2 || GetTickCount64()-server_spawn.native_retry<250)return TRUE;
    Player current;ULONG_PTR info=0;uint32_t generation=0;
    if(!find_player(e->process,player->base,&current) || !read_pointer(e->process,current.owner+0x2e0,&info) ||
       !read_exact(e->process,info+0x308,&generation,4) || !same_player(e->process,&current))return TRUE;
    NativeJoinSpawn join={.owner=current.owner,.physics=current.physics,.info=info,.generation=generation,
        .apply=(SpMove)(player->base+0x2abd8d0),.ticket=server_spawn.received_sequence,.host_stream=server_spawn.received_host};
    memcpy(join.position,server_spawn.target.position,12);memcpy(join.basis,server_spawn.target.basis,48);
    uint32_t pending=1;server_spawn.native_retry=GetTickCount64();
    return sp_field(e,offsetof(SpawnCommand,join_spawn),&join,sizeof(join)) &&
        sp_field(e,offsetof(SpawnCommand,join_spawn)+offsetof(NativeJoinSpawn,state),&pending,4);
}
#include "world/solo_spawn_runtime.h"

static int sp_live(unsigned mode)
{
    /* CarModule has one callback owner: drain the solo observer before the
     * ordinary remote-car route can clone that same instance. */
    world_solo_spawn_close();
    Experiment e;Player p;SpawnCommand c;memset(&c,0,sizeof(c));IntegrityGuard g={0};RemoteModelApi model_api={0};uint64_t configuration_generation=0;
    if(!connect_game(&e,&p)) { puts("SPAWN_REFUSED=build-player-or-airbreak-state");return 1; }
    e.site=p.base+0x2a83760;
    Experiment physics={.process=e.process,.pid=e.pid,.site=p.base+0x31cf327};
    ULONG_PTR app=0,gm=0,sim=0,svt=0,info=0,alias=0,vt=0,method=0,loader=0,module=0;
    BOOL ok=read_pointer(e.process,p.base+0xa82a8c0,&app) && read_pointer(e.process,app+0x1d0,&gm) &&
        read_pointer(e.process,gm+0x20,&sim) && read_pointer(e.process,sim,&svt) && svt==p.base+0x64b0cf0 &&
        read_pointer(e.process,svt+0x78,&method) && method==p.base+0x9526b0 &&
        read_pointer(e.process,svt+0x88,&method) && method==p.base+0x9688c0 &&
        read_pointer(e.process,svt+0x1e0,&method) && method==p.base+0x29b9f50 &&
        read_pointer(e.process,p.owner+0x9450,&method) && method==sim &&
        read_pointer(e.process,p.owner+0x2e0,&info) && read_pointer(e.process,p.owner+0x2d8,&alias) && info==alias &&
        read_pointer(e.process,p.base+0xa8ab268,&loader) && read_pointer(e.process,loader,&method) && method==p.base+0x6b86270 &&
        read_pointer(e.process,app,&vt) && read_pointer(e.process,vt+0x110,&method) && method==p.base+0xeca570 &&
        equal_memory(e.process,e.site,spawn_original,5) && sp_native_entries(&e,p.base) && sp_find_module(e.process,p.base,&module);
    float speed2=p.velocity[0]*p.velocity[0]+p.velocity[1]*p.velocity[1]+p.velocity[2]*p.velocity[2];
    if(mode==6 && sp_module_route)sp_native_audio=TRUE; /* Wait for capability/data inside the native controller. */
    if(sp_native_audio && (mode!=6 || !sp_module_route || (sp_audio_sweep && speed2>=.25f) || !sp_audio_preflight(e.process,p.base))) {
        puts("NATIVE_AUDIO_REFUSED=methods-route-or-not-parked no_game_writes=yes");CloseHandle(e.process);return 1;
    }
    uint64_t frequency=calibrate_tsc();float basis[12];
    if(!ok || (mode!=6 && speed2>=0.25f) || !frequency || !read_exact(e.process,p.physics-0x570+0x80,basis,48)) {
        printf("SPAWN_REFUSED=preflight-or-not-parked native_checks=%u speed_m_s=%.6f tsc_hz=%llu\n",
            ok,sqrtf(speed2),(ULONGLONG)frequency);CloseHandle(e.process);return 1;
    }
    float length=sqrtf(basis[8]*basis[8]+basis[10]*basis[10]);
    if(!isfinite(length) || length<0.5f) { CloseHandle(e.process);return 1; }
    c=(SpawnCommand){.magic=SPAWN_MAGIC,.app=app,.simulation=sim,.source_owner=p.owner,.source_info=info,
        .vehicle_vt=p.base+0x64a3d38,.task_vt=p.base+0x6b861f0,.allocate=(SpAlloc)(p.base+0x42e0b0),
        .copy=(SpCopy)(p.base+0x29849e0),.destroy=(SpDestroy)(p.base+0x2987b10),.free=(SpFree)(p.base+0x42e0d0),
        .factory=(SpFactory)(p.base+0x9526b0),.deadline=air_read_tsc()+frequency*3,.simulation_vt=svt,
        .loader_manager=loader,.unload=(SpUnload)(p.base+0x2a07ab0),.car_module=module,
        .car_module_vt=p.base+0x694ee88,.module_create=(SpModuleCreate)(p.base+0x1a662d0),.select_traffic_source=0,
        .descriptor_type_override=8,.place=(SpPlace)(p.base+0x2ac3e10),.physics_vt=p.base+0x6c4b5f0,.clock_frequency=frequency,
        .activate=(SpPlace)(p.base+0x2aa3cc0),.traffic_manager_global=p.base+0xa8e9d50,
        .reset=NULL,.coast_set_velocity=(SpVelocity)(p.base+0x31d7ce0)};
    if(mode==6 && sp_module_route) {
        ULONG_PTR builder=0,builder_vt=0,name=0;
        if(!read_pointer(e.process,app+0x1d8,&builder) || !read_pointer(e.process,builder,&builder_vt) ||
           builder_vt!=p.base+0x64b1870 || !read_pointer(e.process,builder_vt+0x40,&name) || name!=p.base+0x96cad0) {
            puts("NETWORK_REFUSED=remote-model-builder");CloseHandle(e.process);return 1;
        }
        model_api=(RemoteModelApi){.builder=builder,.builder_vt=builder_vt,.database_global=p.base+0xa8ac0c8,
            .name=(SpModelName)name,.string_destroy=(SpDestroy)(p.base+0x4189f0),
            .assign=(SpStringAssign)(p.base+0x429840),.stock_upgrades=(SpDestroy)(p.base+0xbcc320),
            .stock_parts=(SpStockParts)(p.base+0x7eb190),.stock_data=(SpStockData)(p.base+0x4918610),
            .memory_stream=(SpMemoryStream)(p.base+0x2bbf760),.payload_load=(SpPayloadLoad)(p.base+0x4912ce0),
            .resource_load=(SpResourceLoad)(p.base+0x332f5a0),.resource_manager_global=p.base+0xa967ef8,
            .livery_render=(SpLiveryRender)(p.base+0x4937160)};
        if(!sp_map_preflight(&e,p.base,&model_api.map)) {
            puts("NATIVE_MAP_UNAVAILABLE reason=entry-preflight car_presentation_unchanged=yes");
        }
        if(!skid_native_preflight(&e,p.base,&model_api.skid)) {
            puts("NATIVE_SKID_UNAVAILABLE reason=entry-preflight");
        }
        c.requested_car_id=net.remote.car_id;c.remote_api=&model_api;
        if(sp_audio_sweep) {
            uint32_t local_id=0;
            if(!read_exact(e.process,info,&local_id,4) || local_id==c.requested_car_id) {
                puts("NATIVE_AUDIO_REFUSED=independent-model-required no_game_writes=yes");CloseHandle(e.process);return 1;
            }
        }
        c.remote_spec=customization_remote(c.requested_car_id,&c.remote_spec_bytes,&configuration_generation);
        if(c.remote_spec) {
            uint64_t identity=1469598103934665603ULL;for(uint32_t i=0;i<c.remote_spec_bytes;i++)identity=(identity^c.remote_spec[i])*1099511628211ULL;
            snprintf(model_api.cache_name,sizeof(model_api.cache_name),"FH6MP_%08x_%016llx",c.requested_car_id,identity);
        }
        if(!c.requested_car_id || c.requested_car_id>1000000) { puts("NETWORK_REFUSED=remote-car-id");CloseHandle(e.process);return 1; }
    }
    if(mode==6) { pose_buffer_init(&net.poses,frequency);pose_buffer_push_timed(&net.poses,air_read_tsc(),net.remote_sampled_us,net.remote.position,net.remote.basis); }
    /* Spawn eight metres forward, 0.4 m above the player's wheel-contact
     * height. This is a separate vehicle, with no local controller attached. */
    c.target[0]=p.position[0]+basis[8]/length*8.0f;
    c.target[1]=p.position[1]+0.4f;
    c.target[2]=p.position[2]+basis[10]/length*8.0f;
    c.target[3]=0;
    if(mode==6) {
        if(!net.active) { CloseHandle(e.process);return 1; }
        memcpy(c.target,net.remote.position,12);
        c.remote_motion=1;c.smooth_motion=1;c.move=(SpMove)(p.base+0x2abd8d0);
        char strategy[8];
        if(GetEnvironmentVariableA("FH6MP_CONTINUOUS_POSE",strategy,sizeof(strategy))==1 && strategy[0]=='1') {
            static const BYTE position_entry[16]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x30,0x0f,0x10,0x0a,0x33,0xff,0x48};
            static const BYTE orientation_entry[16]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x0f};
            if(!equal_memory(e.process,p.base+0x31d7280,position_entry,16) || !equal_memory(e.process,p.base+0x31d7110,orientation_entry,16)) {
                puts("NETWORK_REFUSED=continuous-setter-entry");CloseHandle(e.process);return 1;
            }
            ULONG_PTR position_setter=p.base+0x31d7280,orientation_setter=p.base+0x31d7110;
            if(!sp_module_route || !equal_memory(e.process,c.physics_vt+0x590,&position_setter,8) ||
               !equal_memory(e.process,c.physics_vt+0x600,&orientation_setter,8)) {
                puts("NETWORK_REFUSED=continuous-setter-vtable");CloseHandle(e.process);return 1;
            }
            c.move=(SpMove)(ULONG_PTR)1; /* Resolved by module_allocate into RX helper page. */
            char reference[8];
            if(GetEnvironmentVariableA("FH6MP_LOCAL_REFERENCE",reference,sizeof(reference))==1 && reference[0]=='1') {
                c.move=(SpMove)(ULONG_PTR)2;
                if(GetEnvironmentVariableA("FH6MP_PRESENTATION_REFERENCE",reference,sizeof(reference))==1 && reference[0]=='1') {
                    static const struct { unsigned slot,rva,length;BYTE entry[16]; } methods[]={
                        {0x208,0x31c6350,7,{0x8b,0x81,0x10,0x68,0,0,0xc3}},
                        {0x300,0x31dbc70,10,{0x0f,0xb6,0xc2,0x48,0x69,0xd0,0xc0,0x0a,0,0}},
                        {0x308,0x31dbc50,10,{0x0f,0xb6,0xc2,0x48,0x69,0xd0,0xc0,0x0a,0,0}},
                        {0x668,0x31d5f50,9,{0xf3,0x0f,0x11,0x89,0xb0,1,0,0,0xc3}},
                        {0x928,0x31dc860,13,{0x0f,0xb6,0xc2,0x4c,0x8b,0xc1,0x48,0x69,0xd0,0xc0,0x0a,0,0}},
                        {0x950,0x31dc820,14,{0x0f,0xc6,0xd2,0,0x0f,0xb6,0xc2,0x48,0x69,0xd0,0xc0,0x0a,0,0}},
                        {0x1358,0x31d7920,10,{0x48,0x89,0x5c,0x24,8,0x57,0x48,0x83,0xec,0x40}}
                    };
                    BOOL valid=TRUE;
                    for(unsigned i=0;i<sizeof(methods)/sizeof(methods[0]);i++) {
                        ULONG_PTR target=p.base+methods[i].rva;
                        if(!equal_memory(e.process,c.physics_vt+methods[i].slot,&target,8) ||
                           !equal_memory(e.process,target,methods[i].entry,methods[i].length))valid=FALSE;
                    }
                    if(!valid) { puts("NETWORK_REFUSED=presentation-native-methods");CloseHandle(e.process);return 1; }
                    c.move=(SpMove)(ULONG_PTR)3;
                    if(GetEnvironmentVariableA("FH6MP_PRESENTATION_SWEEP",reference,sizeof(reference))==1 && reference[0]=='1')c.move=(SpMove)(ULONG_PTR)4;
                    if(GetEnvironmentVariableA("FH6MP_PRESENTATION_ENGINE_ON",reference,sizeof(reference))==1 && reference[0]=='1') {
                        puts("NETWORK_REFUSED=presentation-engine-on-disabled-after-crash");CloseHandle(e.process);return 1;
                    }
                }
            }
        }
        printf("NETWORK_NATIVE_MOTION strategy=%s\n",(ULONG_PTR)c.move==5 ? "presentation-native-engine-on-diagnostic":(ULONG_PTR)c.move==4 ? "presentation-isolated-sweep-diagnostic":(ULONG_PTR)c.move==3 ? "presentation-reference-diagnostic":(ULONG_PTR)c.move==2 ? "local-reference-no-network-sampling":(ULONG_PTR)c.move==1 ? "continuous-setters-diagnostic":"reset-wrapper");fflush(NULL);
    }
    memcpy(c.label,"FH6MP",6);uint64_t label_len=5,label_cap=15;
    memcpy(c.label+16,&label_len,8);memcpy(c.label+24,&label_cap,8);
    printf("SPAWN_PREFLIGHT player=0x%llx app=0x%llx simulation=0x%llx target=(%.3f,%.3f,%.3f) mode=%u\n",
        (ULONGLONG)p.owner,(ULONGLONG)app,(ULONGLONG)sim,c.target[0],c.target[1],c.target[2],mode);fflush(NULL);
    if(!mode) { puts("SPAWN_PREFLIGHT=PASS no_game_writes=yes");CloseHandle(e.process);return 0; }
    if(mode==6) { sp_poll_launcher_stop();if(InterlockedCompareExchange(&stop_requested,0,0)) { CloseHandle(e.process);return 0; } }
    if(sp_module_route && !equal_memory(e.process,p.base+0x694ee88+0x38,&(ULONG_PTR){p.base+0x1a6c6e0},8)) { CloseHandle(e.process);return 1; }
    if(!prepare_integrity_guard(&e,p.base,&g)) { CloseHandle(e.process);return 1; }
    ok=sp_allocate(&e,&c);
    if(ok && !sp_module_route) { ok=exchange_integrity_guard(&e,&g,TRUE);if(ok)Sleep(300); }
    if(ok)ok=sp_patch(&e,TRUE,&p);
    if(sp_module_route) { printf("MODULE_ROUTE_BEGIN installed=%s owner=0x%llx original_vtable=0x%llx clone=0x%llx instruction_bytes_unchanged=yes callback_original=%s\n",ok ? "yes":"NO",(ULONGLONG)module_route.owner,(ULONGLONG)module_route.original,(ULONGLONG)module_route.clone,g.installed ? "NO":"yes");fflush(NULL); }
    ULONGLONG start=GetTickCount64(),next_window=start+10000,last_log=start,ready_at=0;
    unsigned previous=UINT32_MAX;BOOL submitted=FALSE,ready=FALSE,removed=FALSE,stop=FALSE;
    uint64_t last_deadline=0;PoseFrame published_frame={0};
    ULONGLONG loading_elapsed=0,loading_last=start;
    uint64_t last_pose_count=0,gap_samples=0;ULONGLONG last_pose_at=0,max_pose_gap=0;
    float motion_min[3]={1e9f,1e9f,1e9f},motion_max[3]={-1e9f,-1e9f,-1e9f};
    float yaw_min=1e9f,yaw_max=-1e9f;
    while(ok && sp_duration_allows(mode,GetTickCount64()-start)) {
        if(mode==6)sp_poll_launcher_stop();
        ULONGLONG loading_now=GetTickCount64();
        if(mode!=6 || !chat_ui.paused)loading_elapsed+=loading_now-loading_last;
        loading_last=loading_now;
        if(note_target_exit(&e)) { ok=FALSE;break; }
        if(!sp_module_route && GetTickCount64()>=next_window && e.installed) {
            ok=sp_window(&e,&physics,&g,frequency,mode==6 ? &p:NULL);next_window+=10000;if(!ok)break;
        }
        if(!e.installed)next_window=GetTickCount64()+10000;
        last_deadline=air_read_tsc()+frequency*3;
        ok=sp_field(&e,offsetof(SpawnCommand,deadline),&last_deadline,8) && sp_read(&e,&c);
        if(!ok)break;
        if(mode==6 && c.state==SP_READY && c.pose_applied!=last_pose_count) {
            ULONGLONG now=GetTickCount64();
            if(last_pose_at) { ULONGLONG gap=now-last_pose_at;if(gap>max_pose_gap)max_pose_gap=gap;++gap_samples; }
            last_pose_at=now;last_pose_count=c.pose_applied;
        }
        if(c.physics_placement && c.state==SP_PLACING && c.car && !physics.allocation) {
            ok=sp_physics_begin(&physics,&p,&c,basis,frequency);if(!ok)break;
        }
        if(physics.allocation && physics.installed) {
            uint64_t physics_lease=air_read_tsc()+frequency*2;
            ok=put_control(&physics,AIR_DEADLINE,&physics_lease,8);if(!ok)break;
        }
        if(c.state!=previous || GetTickCount64()-last_log>5000) {
            if(sp_module_route && c.requested_car_id && model_api.map.enabled) {
                NativeMapState marker,world;
                if(read_exact(e.process,e.allocation+7000+offsetof(RemoteModelApi,map_state),&marker,sizeof(marker)) &&
                   read_exact(e.process,e.allocation+7000+offsetof(RemoteModelApi,map_world_state),&world,sizeof(world)))
                    printf("NATIVE_MAP_STATUS registered=%u error=%u updates=%llu item=0x%llx world_registered=%u world_error=%u world_updates=%llu native=yes\n",
                        marker.registered,marker.error,marker.updates,(ULONGLONG)marker.item,world.registered,world.error,world.updates);
            }
            if(sp_native_audio) {
                AudioLiveState audio;
                if(read_exact(e.process,e.allocation+MODULE_AUDIO_CONTROL,&audio,sizeof(audio))) {
                    printf("NATIVE_AUDIO_STATUS state=%u error=%u updates=%llu callbacks=%u active=%u safe_to_unhook=%u private_owner=0x%llx private_synth=0x%llx private_interface=0x%llx\n",
                        audio.status,audio.error,audio.updates,audio.callback.bridge.callback_leases,audio.callback.bridge.active_calls,audio.safe_to_unhook,
                        audio.owner,(ULONGLONG)audio.telemetry.data,(ULONGLONG)audio.instance_ref.data);fflush(NULL);
                    printf("NATIVE_WHEELS active=%u controlled=%u source_progress_age_ms=%.3f\n",
                        audio.wheel_audio_active,audio.wheel_initialized,audio.wheel_progress && frequency ?
                        ((double)air_read_tsc()-(double)audio.wheel_progress)*1000/(double)frequency:-1.);
                    if(audio.error) { ok=FALSE;stop=TRUE;sp_session_stop=TRUE; }
                }
            }
            printf("SPAWN_STATUS state=%u error=%u load=%u ticks=%llu windows_tid=%llu request=0x%llx car=0x%llx last_car=0x%llx unload=0x%llx source_gen=%u created_gen=%u placement_calls=%u elapsed_ms=%llu\n",
                c.state,c.error,c.load_state,c.ticks,c.thread_id,(ULONGLONG)c.request,(ULONGLONG)c.car,(ULONGLONG)c.last_car,(ULONGLONG)c.unload_request,c.role_dword,c.new_generation,c.placement_calls,GetTickCount64()-start);
            if(sp_module_route) {
                ULONG_PTR callback=trainer_air.active && active_guard.installed ? active_guard.replacement:g.original;
                BOOL pristine=equal_memory(e.process,e.site,spawn_original,5) && equal_memory(e.process,g.address,&callback,8);
                printf("MODULE_ROUTE_HEALTH original_code=%s callback_original=%s trainer_airbreak=%s\n",pristine ? "yes":"NO",callback==g.original ? "yes":"NO",trainer_air.active ? "yes":"no");
                if(!pristine) { ok=FALSE;break; }
            }
            if(mode==6)printf("NETWORK_SMOOTHING delay_ms=100 received=%llu buffered=%u batched=%llu resets=%llu native_updates=%llu timed=%llu prediction_ms=50\n",
                net.received,net.poses.count,net.batched,net.poses.resets,c.pose_applied,net.timed);
            if(mode==6 && net.poses.count && frequency) {
                uint64_t now=air_read_tsc(),latest=net.poses.samples[net.poses.count-1].at;
                double age=((double)now-(double)latest)*1000/(double)frequency;
                double tail=c.playback_frame.count && c.playback_frame.count<=3 ?
                    ((double)c.playback_frame.at[c.playback_frame.count-1]-(double)now)*1000/(double)frequency:0;
                printf("NETWORK_TIMING latest_sample_age_ms=%.3f playback_tail_ahead_ms=%.3f clock_future_clamps=%llu tsc_hz=%llu\n",
                    age,tail,net.poses.future_clamps,frequency);
            }
            fflush(NULL);previous=c.state;last_log=GetTickCount64();
            if(c.placement_calls) {
                printf("SPAWN_ACTIVATION calls=%u active_after=%u reset_calls=%u\n",c.activation_calls,c.active_after,c.reset_calls);
                printf("SPAWN_PLACEMENT calls=%u updates=%u immediate=(%.3f,%.3f,%.3f) settled=(%.3f,%.3f,%.3f)\n",
                    c.placement_calls,c.placement_updates,c.observed[0],c.observed[1],c.observed[2],
                    c.placement_after[0],c.placement_after[1],c.placement_after[2]);fflush(NULL);
            }
        }
        if(mode==6) {
            if(c.state==SP_READY && c.pose_applied) {
                for(unsigned i=0;i<3;i++) {
                    if(c.placement_after[i]<motion_min[i])motion_min[i]=c.placement_after[i];
                    if(c.placement_after[i]>motion_max[i])motion_max[i]=c.placement_after[i];
                }
                ULONG_PTR physical=0;float actual_basis[12];
                if(read_pointer(e.process,(ULONG_PTR)c.car+0x7740,&physical) &&
                   read_exact(e.process,physical-0x570+0x80,actual_basis,48)) {
                    float yaw=atan2f(actual_basis[8],actual_basis[10]);
                    if(yaw<yaw_min)yaw_min=yaw;if(yaw>yaw_max)yaw_max=yaw;
                }
            }
            if(!net_poll(e.process,&p) || !net.active)stop=TRUE;
            player_tag_tick(e.process,p.base,c.state==SP_READY ? (ULONG_PTR)c.car:0);
            if(!server_spawn_native_tick(&e,&p,&c,stop)) { ok=FALSE;break; }
            if(!skid_network_publish(&e,&c,stop)) { ok=FALSE;break; }
            if(!net.local_available) { sp_restart_session=TRUE;stop=TRUE; }
            uint32_t updated_bytes=0;uint64_t updated_generation=0;
            const unsigned char *updated_spec=customization_remote(c.requested_car_id,&updated_bytes,&updated_generation);
            if(net.active && updated_spec && updated_generation!=configuration_generation && c.state==SP_READY) {
                puts("NETWORK_CUSTOMIZATION_CHANGED native_reload=yes");sp_model_changed=TRUE;stop=TRUE;
            }
            if(net.active && c.requested_car_id && net.remote.car_id!=c.requested_car_id && c.state==SP_READY) {
                if(!sp_model_changed)printf("NETWORK_MODEL_CHANGED old_id=%u new_id=%u native_reload=yes\n",c.requested_car_id,net.remote.car_id);
                sp_model_changed=TRUE;stop=TRUE;
            }
            if(c.state==SP_READY && !stop && (c.pose_state==0 || c.pose_state==3)) {
                PoseFrame frame={0};unsigned pending=1;
                if(pose_buffer_frame(&net.poses,air_read_tsc(),&frame) && memcmp(&frame,&published_frame,sizeof(frame))) {
                    EngineFrame engine={.rpm=net.remote_engine.rpm,.running=net.remote_engine.running,.at=net.remote_engine_at,
                        .wheels=wheels_wire_valid(&net.remote_wheels),.steering=net.remote_wheels.steering};
                    memcpy(engine.phase,net.remote_wheels.phase,sizeof(engine.phase));memcpy(engine.speed,net.remote_wheels.speed,sizeof(engine.speed));
                    ok=sp_field(&e,offsetof(SpawnCommand,pending_engine),&engine,sizeof(engine)) &&
                       sp_field(&e,offsetof(SpawnCommand,pending_frame),&frame,sizeof(frame)) &&
                       sp_field(&e,offsetof(SpawnCommand,pose_state),&pending,4);
                    if(ok)published_frame=frame;
                }
                if(!ok)break;
            }
        }
        if(!same_player(e.process,&p)) { puts("SPAWN_LOCAL_PLAYER_CHANGED");sp_restart_session=(mode==6);stop=TRUE; }
        if((mode==4 || mode==6) && !chat_ui.typing && foreground(e.pid) && key(VK_F7)) { sp_session_stop=TRUE;stop=TRUE; }
        if((!chat_ui.typing && key(VK_F10) && (mode!=4 || foreground(e.pid))) || InterlockedCompareExchange(&stop_requested,0,0))stop=TRUE;
        if(mode==1) { if(GetTickCount64()-start>=sp_observe_ms)break; }
        else if(stop && !submitted && c.state==SP_IDLE)break;
        else if(!submitted && c.ticks>=2 && !stop) {
            ok=sp_state(&e,SP_CREATE);submitted=TRUE;puts("SPAWN_REQUEST_SUBMITTED");fflush(NULL);
        }
        if(c.state==SP_READY && !ready) {
            ready_at=GetTickCount64();
            float position[3]={0};ULONG_PTR car_physics=0;
            uint64_t frames=0;
            BOOL placed=c.physics_placement ? physics.allocation && read_exact(e.process,physics.allocation+AIR_FRAMES,&frames,8) && frames>0 : c.placement_calls==1;
            ok=placed && read_physics_position(e.process,p.base,(ULONG_PTR)c.car,position) &&
                c.activation_calls==1 && c.active_after==1 &&
                read_pointer(e.process,(ULONG_PTR)c.car+0x7740,&car_physics) && same_player(e.process,&p) && c.new_generation!=c.role_dword;
            ok=ok && sp_ready_position(mode,&c,position,&published_frame,air_read_tsc());
            if(ok && c.requested_car_id) {
                ULONG_PTR created_info=0;uint32_t created_id=0;char loaded_asset[64]={0};
                ok=read_pointer(e.process,(ULONG_PTR)c.car+0x2e0,&created_info) && read_exact(e.process,created_info,&created_id,4) && created_id==c.requested_car_id &&
                    sp_asset_name(e.process,(ULONG_PTR)c.car,loaded_asset) && !lstrcmpiA(loaded_asset,c.resolved_model);
                if(c.remote_spec_bytes) {
                    BOOL matching=sp_verify_customization(e.process,(ULONG_PTR)c.car,(ULONG_PTR)c.remote_spec,c.remote_spec_bytes);
                    printf("NETWORK_CUSTOMIZATION_PAYLOAD verified=%s bytes=%u generation=%llu visual_match=unverified\n",matching ? "yes":"NO",c.remote_spec_bytes,configuration_generation);ok=ok && matching;
                }
                printf("NETWORK_MODEL_LOADED asset=%s\n",loaded_asset);
                printf("NETWORK_MODEL_RESULT requested_id=%u created_id=%u asset=%s verified=%s\n",c.requested_car_id,created_id,c.resolved_model,ok ? "yes":"NO");fflush(NULL);
            }
            ready=ok;
            printf("SPAWN_READY verified=%s owner=0x%llx physics=0x%llx position=(%.3f,%.3f,%.3f) target=(%.3f,%.3f,%.3f) F10=remove\n",
                ok ? "yes":"NO",(ULONGLONG)c.car,(ULONGLONG)car_physics,position[0],position[1],position[2],c.target[0],c.target[1],c.target[2]);fflush(NULL);
            if(ok && mode==4 && !c.physics_placement) {
                ok=sp_unpatch(&e) && exchange_integrity_guard(&e,&g,FALSE);
                printf("SPAWN_HOTKEY_HOLD original_code=%s callback_original=%s car_retained=yes\n",
                    ok ? "yes":"NO",!g.installed ? "yes":"NO");fflush(NULL);
            }
        }
        if(ready && (stop || sp_hold_expired(mode,GetTickCount64()-ready_at)) && c.state==SP_READY) {
            if(!sp_physics_stop(&physics)) { ok=FALSE;break; }
            if(!e.installed) {
                uint64_t lease=air_read_tsc()+frequency*3;
                ok=sp_field(&e,offsetof(SpawnCommand,deadline),&lease,8) &&
                    (sp_module_route || exchange_integrity_guard(&e,&g,TRUE)) && sp_patch(&e,TRUE,NULL);
                if(!ok)break;
            }
            /* A native-side cancellation may already have started unloading
             * since this host snapshot. Never overwrite that state. */
            ok=sp_request_remove(&e);
            puts("SPAWN_REMOVE_REQUESTED");fflush(NULL);
        }
        if((stop || loading_elapsed>120000) && (c.state==SP_LOADING || c.state==SP_PLACING)) {
            unsigned cancel=1;ok=sp_field(&e,offsetof(SpawnCommand,cancel),&cancel,4);
        }
        if(c.state==SP_REMOVED) { removed=c.unload_complete && !c.unload_request;break; }
        if(c.state==SP_FAILED || c.state==SP_CANCELLED) { ok=FALSE;break; }
        Sleep(mode==6 ? 10:20);
    }
    if(target_exited) { physics.allocation=0;physics.installed=FALSE; }
    else if(!sp_physics_stop(&physics)) {
        puts("SPAWN_PHYSICS_CLEANUP_PENDING: retaining native owner and both helpers.");fflush(NULL);
        while(!sp_physics_stop(&physics) && !note_target_exit(&e))Sleep(20);
        ok=FALSE;
    }
    /* Never free a trampoline while a native command owns a car/request. On a
     * host error, ask the native side to clean up and keep the handle alive. */
    if(!target_exited && e.allocation && sp_read(&e,&c) && (c.car || c.request || c.unload_request || c.state==SP_BUSY)) {
        if(!e.installed) {
            BOOL reinstalled=(sp_module_route || g.installed || exchange_integrity_guard(&e,&g,TRUE)) && sp_patch(&e,TRUE,NULL);
            printf("SPAWN_CLEANUP_HOOK_REINSTALL=%s\n",reinstalled ? "yes":"FAILED");fflush(NULL);
        }
        unsigned cancel=1;sp_field(&e,offsetof(SpawnCommand,cancel),&cancel,4);
        ULONGLONG end=GetTickCount64()+15000;
        while(GetTickCount64()<end) {
            if(!sp_read(&e,&c))break;
            if(!c.car && !c.request && !c.unload_request && c.state!=SP_BUSY)break;
            Sleep(20);
        }
        if(c.car || c.request || c.unload_request || c.state==SP_BUSY) {
            puts("SPAWN_CLEANUP_PENDING: keep this helper alive; native command still owns resources.");fflush(NULL);
            /* Continue giving the engine time; never unmap live native code. */
            while(!note_target_exit(&e)) {
                if(sp_read(&e,&c) && !c.car && !c.request && !c.unload_request && c.state!=SP_BUSY)break;
                Sleep(20);
            }
        }
    }
    if(mode==6) { printf("NETWORK_UPDATE_CADENCE route=%s max_observed_gap_ms=%llu samples=%llu maintenance_windows=%s\n",sp_module_route ? "module":"application",max_pose_gap,gap_samples,sp_module_route ? "none":"periodic");fflush(NULL); }
    if(mode==6) {
        printf("NETWORK_MOTION_RESULT applied=%llu last_sequence=%llu observed_span=(%.3f,%.3f,%.3f) observed_yaw_span=%.3f\n",c.pose_applied,net.last_sequence,motion_max[0]-motion_min[0],motion_max[1]-motion_min[1],motion_max[2]-motion_min[2],yaw_max-yaw_min);
        printf("NETWORK_SKID_FRAMES sent=%llu received=%llu published=%llu\n",skid_network.sent_frames,skid_network.received_frames,skid_network.published);fflush(NULL);
    }
    if(c.error) { ok=FALSE;ready=FALSE; }
    if(!target_exited && c.state==SP_REMOVED && c.unload_complete &&
       !c.car && !c.request && !c.unload_request)removed=TRUE;
    /* Capture late exit rather than misreporting an already-dying process as
     * a surviving process whose hook could not be restored. */
    if(!ok && !target_exited && !sp_restart_session) {
        ULONGLONG end=GetTickCount64()+4000;
        while(GetTickCount64()<end && !note_target_exit(&e))Sleep(20);
    }
    if(sp_module_route && (!c.ticks || !c.thread_id))ok=FALSE;
    BOOL final_watch=mode!=6 || sp_session_stop || InterlockedCompareExchange(&stop_requested,0,0) ||
        (sp_test_cycles && !net.active && sp_test_completed+1>=sp_test_cycles);
    DWORD watch_ms=sp_cleanup_watch_ms(mode,final_watch,sp_test_cycles!=0);
    BOOL short_watch=watch_ms==1000;
    BOOL cleaned=FALSE,survived=FALSE;
    if(target_exited)g.installed=FALSE;
    else {
        cleaned=sp_cleanup(&e,&g);
        if(cleaned) {
            printf("SPAWN_CLEANUP_CHECK seconds=%lu\n",watch_ms/1000);fflush(NULL);
            survived=observe_after_cleanup(&e,watch_ms);
        }
    }
    printf("SPAWN_RESULT mode=%u ready=%s removed=%s original_code=%s callback_original=%s allocation_released=%s %s=%s\n",
        mode,ready ? "yes":"no",removed ? "yes":"no",cleaned ? "yes":"NO",g.installed ? "NO":"yes",e.allocation ? "NO":"yes",short_watch ? "survived_1s":"survived_60s",survived ? "yes":"NO");fflush(NULL);
    sp_can_retry=cleaned && survived && !target_exited;
    CloseHandle(e.process);return ok && cleaned && survived && (mode==1 || (ready && removed)) ? 0:1;
}

#ifndef FH6_CLIENT_PRODUCTION
#include "vehicle_module_fixture.h"
#endif

