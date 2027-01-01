#pragma once
/* Host ownership and final-completion handoff; no native pointers cross UDP. */
static struct {
    Experiment experiment;ModuleRoute route;IntegrityGuard guard;
    uint64_t frequency,epoch,revision;ULONGLONG published;
} solo_spawn_client;
static BOOL world_solo_spawn_bound(void)
{
    return net.authenticated && net_server_live() && !session_net.server_stopped &&
        !InterlockedCompareExchange(&stop_requested,0,0) && !sp_session_stop && !target_exited &&
        server_spawn.dedicated && server_spawn.received && !server_spawn.applied &&
        server_spawn.received_host==net.server_epoch && server_spawn.target.recipient_stream==net.stream &&
        dedicated_control_bound(&dedicated_control,net.server_epoch,net.stream) &&
        server_spawn.received_sequence==dedicated_control.desired.revision && dedicated_control.desired.spawn_enabled;
}
static void world_solo_spawn_close(void)
{
    Experiment *e=&solo_spawn_client.experiment;
    if(!e->process)return;
    if(e->allocation && !note_target_exit(e)) {
        uint32_t cancel=1;
        /* Cancel an unclaimed request. A claimed placement is synchronous;
         * module_release's PC/register/stack/active guards retain its mapping. */
        if(!write_exact(e->process,e->allocation+MODULE_CONTEXT+offsetof(SpawnCommand,cancel),&cancel,4)) {
            puts("SOLO_SPAWN_CANCEL_PENDING retaining_callback_mapping=yes");fflush(NULL);
        }
        for(;;) {
            if(sp_cleanup(e,&solo_spawn_client.guard) || note_target_exit(e))break;
            Sleep(20);
        }
    }
    /* module_release captured this only after vptr restoration and callback
     * quiescence, immediately before releasing the mapping. A request that was
     * already claimed at the first host read may have completed during drain. */
    const NativeJoinSpawn *final=&solo_spawn_client.route.final_join;
    if(solo_spawn_client.route.final_join_captured && final->state==3 && !final->error &&
       final->ticket==solo_spawn_client.revision && final->host_stream==solo_spawn_client.epoch &&
       world_solo_spawn_bound() && server_spawn.received_sequence==solo_spawn_client.revision &&
       server_spawn.received_host==solo_spawn_client.epoch) {
        server_spawn.applied=TRUE;server_spawn_ack();
        chat_ui_notice(L"[SPAWN] Arrived at the server spawn.",RGB(255,225,70));
        puts("SOLO_SPAWN_COMPLETED during_drain=yes same_revision_replay=no");fflush(NULL);
    }
    CloseHandle(e->process);memset(&solo_spawn_client,0,sizeof(solo_spawn_client));
    puts("SOLO_SPAWN_ROUTE restored=yes remote_car_created=no");fflush(NULL);
}
