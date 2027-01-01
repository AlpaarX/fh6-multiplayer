#pragma once
/* Host orchestration only. Actual placement stays on the previously validated
 * CarModule PostPhysicsUpdate slot, independent of remote-car existence. */
#include "world/solo_spawn_lifecycle.h"
static uint32_t world_solo_spawn_open(HANDLE process,const Player *player)
{
    Experiment *e=&solo_spawn_client.experiment;Player current;ULONG_PTR app=0,manager=0,sim=0,module=0;
    static const BYTE place[]={0x48,0x8b,0xc4,0x48,0x89,0x68,0x10,0x48,0x89,0x70,0x18,0x57,0x48,0x81,0xec,0xe0};
    ULONG_PTR callback=player->base+0x1a6c6e0;
    if(!sp_module_route || !find_player(process,player->base,&current) || !same_player(process,&current) ||
       !read_pointer(process,player->base+0xa82a8c0,&app) || !read_pointer(process,app+0x1d0,&manager) ||
       !read_pointer(process,manager+0x20,&sim) || !equal_memory(process,sim,&(ULONG_PTR){player->base+0x64b0cf0},8) ||
       !equal_memory(process,current.owner+0x9450,&sim,8) || !sp_find_module(process,player->base,&module) ||
       !equal_memory(process,player->base+0x694ee88+7*8,&callback,8) ||
       !equal_memory(process,player->base+0x2abd8d0,place,sizeof(place)) ||
       !equal_memory(process,player->base+0x2a83760,spawn_original,sizeof(spawn_original)))return 2;
    HANDLE duplicate=NULL;
    if(!DuplicateHandle(GetCurrentProcess(),process,GetCurrentProcess(),&duplicate,0,FALSE,DUPLICATE_SAME_ACCESS))return 3;
    solo_spawn_client.route=(ModuleRoute){.callback_slot=7,.capture_final_join=TRUE};
    *e=(Experiment){.process=duplicate,.pid=GetProcessId(duplicate),.site=player->base+0x2a83760,
        .module_route_context=&solo_spawn_client.route};
    solo_spawn_client.frequency=calibrate_tsc();
    if(!solo_spawn_client.frequency) { world_solo_spawn_close();return 3; }
    SpawnCommand command={.magic=SPAWN_MAGIC,.app=app,.simulation=sim,.simulation_vt=player->base+0x64b0cf0,
        .vehicle_vt=player->base+0x64a3d38,.physics_vt=player->base+0x6c4b5f0,
        .car_module=module,.car_module_vt=player->base+0x694ee88,.state=SP_LOCAL_ONLY,
        .clock_frequency=solo_spawn_client.frequency,.deadline=air_read_tsc()+solo_spawn_client.frequency*3};
    BOOL audio=sp_native_audio;sp_native_audio=FALSE;
    BOOL ok=module_allocate(e,&command);sp_native_audio=audio;
    if(ok)ok=module_patch(e,TRUE,&current);
    if(!ok) { world_solo_spawn_close();return 3; }
    solo_spawn_client.epoch=server_spawn.received_host;solo_spawn_client.revision=server_spawn.received_sequence;
    puts("SOLO_SPAWN_ROUTE installed=yes callback=CarModule.PostPhysicsUpdate remote_car_created=no");fflush(NULL);return 0;
}
static void world_solo_spawn_update(HANDLE process,const Player *player)
{
    Experiment *e=&solo_spawn_client.experiment;SpawnCommand command;
    BOOL bound=world_solo_spawn_bound();
    if(e->allocation) {
        if(note_target_exit(e)) { world_solo_spawn_close();return; }
        if(!read_exact(e->process,e->allocation+MODULE_CONTEXT,&command,sizeof(command))) {
            world_solo_spawn_close();if(bound) { server_spawn_dedicated_status(3);server_spawn.received=FALSE; }return;
        }
        BOOL matching=bound && solo_spawn_client.epoch==server_spawn.received_host &&
            solo_spawn_client.revision==server_spawn.received_sequence;
        /* Observe completion before peer-join handoff, so an already completed
         * local placement is never replayed through the new remote route. */
        if(matching && command.join_spawn.state==3)server_spawn_native_tick(e,player,&command,FALSE);
        if(!matching || !world_solo_spawn_bound() || net.active) { world_solo_spawn_close();return; }
        if(!server_spawn_native_tick(e,player,&command,FALSE)) {
            world_solo_spawn_close();server_spawn_dedicated_status(3);server_spawn.received=FALSE;return;
        }
        if(!world_solo_spawn_bound()) { world_solo_spawn_close();return; }
        if(GetTickCount64()-solo_spawn_client.published>=50) {
            uint64_t deadline=air_read_tsc()+solo_spawn_client.frequency*3;
            if(!write_exact(e->process,e->allocation+MODULE_CONTEXT+offsetof(SpawnCommand,deadline),&deadline,8)) {
                world_solo_spawn_close();server_spawn_dedicated_status(3);server_spawn.received=FALSE;return;
            }
            solo_spawn_client.published=GetTickCount64();
        }
        return;
    }
    if(!bound || net.active || chat_ui.paused || !net.local_available ||
       GetTickCount64()-server_spawn.native_retry<250)return;
    server_spawn.native_retry=GetTickCount64();
    uint32_t failure=world_solo_spawn_open(process,player);
    if(failure) {
        server_spawn_dedicated_status(failure);server_spawn.received=FALSE;
        printf("SOLO_SPAWN_REFUSED status=%u no_placement=yes\n",failure);fflush(NULL);
    }
}
