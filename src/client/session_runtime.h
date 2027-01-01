#pragma once
/* Network session orchestration, shared by production and research entry points. */
static int sp_network(void)
{
    char native_audio[8];sp_native_audio=GetEnvironmentVariableA("FH6MP_NATIVE_AUDIO",native_audio,sizeof(native_audio))==1 && native_audio[0]=='1';sp_audio_sweep=sp_native_audio;
    static const char *presentation_flags[]={"FH6MP_PRESENTATION_REFERENCE","FH6MP_PRESENTATION_SWEEP","FH6MP_PRESENTATION_ENGINE_ON"};
    for(unsigned i=0;i<sizeof(presentation_flags)/sizeof(presentation_flags[0]);i++) {
        char value[8];
        if(GetEnvironmentVariableA(presentation_flags[i],value,sizeof(value))==1 && value[0]=='1') {
            puts("NETWORK_REFUSED=presentation-trials-paused-after-crash no_game_writes=yes");return 1;
        }
    }
    Experiment monitor;Player player;
    char coast[8];sp_coast_windows=GetEnvironmentVariableA("FH6MP_COAST_WINDOWS",coast,sizeof(coast)) && !strcmp(coast,"1");
    if(!connect_game(&monitor,&player)) { puts("NETWORK_REFUSED=game-or-config");return 1; }
    if(!net_open()) { CloseHandle(monitor.process);puts("NETWORK_REFUSED=game-or-config");return 1; }
    if(!private_profile_session(monitor.pid,net.room)) { net_close();CloseHandle(monitor.process);return 1; }
    chat_ui_start(monitor.pid);
    net_anchor(monitor.process,&player);
    char cycles[12];if(GetEnvironmentVariableA("FH6MP_TEST_CYCLES",cycles,sizeof(cycles)))sp_test_cycles=strtoul(cycles,NULL,10);
    BOOL waiting=FALSE;int result=0;uint32_t rejected_model=0;uint64_t rejected_generation=0;ULONGLONG joined_at=0;uint64_t waiting_stream=0;
    for(;;) {
        sp_poll_launcher_stop();
        if(InterlockedCompareExchange(&stop_requested,0,0) || sp_session_stop)break;
        if(note_target_exit(&monitor)) { puts("NETWORK_GAME_CLOSED session_ended=yes");result=0;break; }
        if(!chat_ui.typing && foreground(monitor.pid) && key(VK_F7)) { sp_session_stop=TRUE;break; }
        if(!net_poll(monitor.process,&player)) { result=1;break; }
        player_tag_tick(monitor.process,player.base,0);
        if(chat_ui.paused || !net.active || !net.local_available || (rejected_model && rejected_model==net.remote.car_id && rejected_generation==customization.generation)) {
            if(!waiting) { puts("NETWORK_WAITING remote_vehicle_work=idle world_policy=monitored timeout_seconds=none reconnect=automatic");fflush(NULL);waiting=TRUE; }
            Sleep(10);continue;
        }
        if(waiting_stream!=net.remote_stream) { waiting_stream=net.remote_stream;joined_at=GetTickCount64(); }
        uint32_t spec_bytes=0;uint64_t generation=0;
        if(!customization_remote(net.remote.car_id,&spec_bytes,&generation) && GetTickCount64()-joined_at<1000) { Sleep(10);continue; }
        waiting=FALSE;sp_model_changed=sp_restart_session=sp_can_retry=FALSE;
        while(!trainer_air_stop())Sleep(20);
        int attempt=sp_live(6);
        if(!sp_can_retry) { result=attempt ? attempt:1;break; }
        if(sp_session_stop) { result=attempt;break; }
        if(!net.active) {
            ++sp_test_completed;
            if(sp_test_cycles && sp_test_completed>=sp_test_cycles) { result=attempt;break; }
        }
        if(attempt && !sp_restart_session) {
            rejected_model=net.remote.car_id;rejected_generation=customization.generation;
            printf("NETWORK_MODEL_UNAVAILABLE car_id=%u waiting_for_change=yes\n",rejected_model);fflush(NULL);
        } else rejected_model=0;
    }
    unsigned retired_presentations=net_retire_presentations();
    printf("PRESENTATION_RETIRE account=%s garage=%s cleanup=cooperative\n",
        (retired_presentations&1u) ? "ready":"retry",
        (retired_presentations&2u) ? "ready":"retry");fflush(NULL);
    while(!trainer_air_stop())Sleep(20);
    trainer_profile_close();world_control_close();
    CloseHandle(monitor.process);
    chat_ui_notice(L"[SERVER] Disconnected; session stopped.",RGB(255,225,70));
    puts("SESSION_EVENT session-stopped");fflush(NULL);
    chat_ui_stop();customization_close();net_close();return result;
}

