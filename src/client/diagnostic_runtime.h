#pragma once
/* Host diagnostic commands and compatibility solo tools. Requires the vehicle
 * adapter first; entry_runtime dispatches these commands. Kept available in
 * production for existing CLI compatibility, with synthetic fixtures separate. */
static int sp_hotkeys(void)
{
    Experiment monitor;Player player;
    ULONGLONG wait_until=GetTickCount64()+600000;BOOL connected=FALSE;
    puts("SPAWN_HOTKEYS_WAITING_FOR_PLAYER no_game_writes=yes timeout_seconds=600");fflush(NULL);
    while(!InterlockedCompareExchange(&stop_requested,0,0) && GetTickCount64()<wait_until) {
        if(connect_game(&monitor,&player)) { connected=TRUE;break; }
        Sleep(1000);
    }
    if(!connected) { puts("SPAWN_HOTKEYS_REFUSED=game-or-player-unavailable");return 1; }
    BOOL was_down=key(VK_F6),ok=TRUE;unsigned cycles=0;
    puts("SPAWN_HOTKEYS_READY F6=spawn_current_car_8m_ahead F10=remove F7=stop one_car_at_a_time=yes idle_game_writes=no");fflush(NULL);
    while(!sp_session_stop && !InterlockedCompareExchange(&stop_requested,0,0)) {
        if(note_target_exit(&monitor)) { ok=FALSE;break; }
        unsigned action=sp_hotkey_action(key(VK_F6),key(VK_F7),foreground(monitor.pid),&was_down);
        if(action==2)break;
        if(action==1) {
            printf("SPAWN_HOTKEY_TRIGGER cycle=%u\n",cycles+1);fflush(NULL);
            int result=sp_live(4);
            /* Each invocation re-resolves the player's current descriptor,
             * position and heading. A refused spawn returns to idle only
             * after confirming all live code/callbacks are original. */
            if(!equal_memory(monitor.process,player.base+0x2a83760,spawn_original,5) ||
               !equal_memory(monitor.process,player.base+0x31cf327,original_instruction,5) ||
               !equal_memory(monitor.process,player.base+0x7175d30,&(ULONG_PTR){player.base+0x53fda10},8)) {
                puts("SPAWN_HOTKEYS_STOPPED=cleanup-or-game-state-check-failed");ok=FALSE;break;
            }
            if(!result)++cycles;
            printf("SPAWN_HOTKEYS_IDLE completed_cycles=%u last_cycle=%s no_hooks_installed=yes\n",cycles,result ? "refused-or-failed":"PASS");fflush(NULL);
        }
        Sleep(20);
    }
    BOOL survived=ok && observe_after_cleanup(&monitor,60000);
    printf("SPAWN_HOTKEYS_RESULT completed_cycles=%u survived_60s=%s\n",cycles,survived ? "yes":"NO");fflush(NULL);
    CloseHandle(monitor.process);return ok && survived ? 0:1;
}

/* Recover only this exact trampoline after its owner has exited and the
 * native command has already released all requests/car ownership. The entry
 * mutex excludes a live helper; unknown code or active resources fail closed. */
static int sp_recover_idle(void)
{
    Experiment e;Player p;SpawnCommand c;BYTE jump[5];ULONG_PTR resume=0,app=0,sim=0,gm=0;
    if(!connect_game(&e,&p))return 1;
    e.site=p.base+0x2a83760;
    BOOL ok=read_exact(e.process,e.site,jump,5) && jump[0]==0xe9;
    int32_t relative=0;memcpy(&relative,jump+1,4);
    e.allocation=e.site+5+(int64_t)relative;memcpy(e.jump,jump,5);e.installed=TRUE;
    if(ok)ok=sp_read(&e,&c) && c.magic==SPAWN_MAGIC &&
        (c.state==SP_REMOVED || c.state==SP_IDLE || c.state==SP_CANCELLED) &&
        !c.car && !c.request && !c.unload_request &&
        read_pointer(e.process,p.base+0xa82a8c0,&app) && c.app==app &&
        read_pointer(e.process,app+0x1d0,&gm) && read_pointer(e.process,gm+0x20,&sim) && c.simulation==sim &&
        read_pointer(e.process,e.allocation+SPAWN_RESUME,&resume) && resume==e.site+5;
    for(unsigned offset=0;ok && offset<4096;offset+=512)
        ok=equal_memory(e.process,e.allocation+offset,spawn_hook_bytes+offset,512);
    IntegrityGuard g={.address=p.base+0x7175d30,.original=p.base+0x53fda10,.replacement=p.base+0x42ea40,.installed=TRUE};
    if(ok)ok=equal_memory(e.process,g.address,&g.replacement,8) && sp_cleanup(&e,&g);
    printf("SPAWN_IDLE_RECOVERY=%s original_code=%s callback_original=%s allocation_released=%s\n",
        ok ? "PASS":"REFUSED",ok ? "yes":"unconfirmed",!g.installed ? "yes":"unconfirmed",e.allocation ? "no":"yes");fflush(NULL);
    CloseHandle(e.process);return ok ? 0:1;
}

static BOOL CALLBACK sp_inspect_window(HWND window, LPARAM target)
{
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(pid!=(DWORD)target)return TRUE;
    WCHAR name[160]={0},title[160]={0};RECT rect={0};
    GetClassNameW(window,name,160);GetWindowTextW(window,title,160);GetWindowRect(window,&rect);
    printf("GAME_WINDOW hwnd=0x%llx parent=0x%llx visible=%u enabled=%u foreground=%u class=%ls title=%ls rect=(%ld,%ld,%ld,%ld)\n",
        (ULONGLONG)(ULONG_PTR)window,(ULONGLONG)(ULONG_PTR)GetParent(window),IsWindowVisible(window),IsWindowEnabled(window),
        GetForegroundWindow()==window,name,title,rect.left,rect.top,rect.right,rect.bottom);
    return TRUE;
}
static BOOL CALLBACK sp_inspect_top(HWND window, LPARAM target)
{
    DWORD pid=0;GetWindowThreadProcessId(window,&pid);
    if(pid==(DWORD)target) { sp_inspect_window(window,target);EnumChildWindows(window,sp_inspect_window,target); }
    return TRUE;
}
static int sp_windows(void)
{
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);PROCESSENTRY32W item;item.dwSize=sizeof(item);DWORD pid=0;
    if(snapshot==INVALID_HANDLE_VALUE)return 1;
    if(Process32FirstW(snapshot,&item))do {
        if(!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe"))pid=item.th32ProcessID;
    }while(Process32NextW(snapshot,&item));
    CloseHandle(snapshot);if(!pid)return 1;
    printf("GAME_WINDOW_INSPECTION pid=%lu read_only=yes\n",pid);EnumWindows(sp_inspect_top,(LPARAM)pid);return 0;
}

static int trainer_world_check(void)
{
    Experiment monitor;Player player;sp_module_route=TRUE;
    if(!connect_game(&monitor,&player))return 1;
    InitializeCriticalSection(&chat_ui.lock);TrainerEnvironmentApi api;
    BOOL ok=trainer_environment_profile(monitor.process,&player,&api);ULONG_PTR manager=0,visual=0,clock=0;float original[2]={0};
    if(ok)ok=read_pointer(monitor.process,api.app+0x1d0,&manager) && read_pointer(monitor.process,manager+0x128,&visual) &&
        read_pointer(monitor.process,visual+0x388,&clock) && read_exact(monitor.process,clock+0x60,original,sizeof(original));
    unsigned minutes=ok ? ((unsigned)(original[1]/60)+720)%1440:0;
    ULONGLONG confirmation_started=GetTickCount64();
    if(ok) {
        trainer_ui.busy=TRUE;
        ok=trainer_environment_request(monitor.process,&player,2,minutes);
        while(ok && trainer_environment.waiting && GetTickCount64()-confirmation_started<2000) {
            uint32_t actual=0;
            ok=world_control_update(monitor.process,&player,0,&actual)<WORLD_UNSUPPORTED;
            Sleep(8);
        }
        ok=ok && !trainer_environment.waiting && !trainer_ui.busy;
        printf("TRAINER_CLOCK_CONFIRMATION=%s elapsed_ms=%llu busy=%u\n",ok ? "PASS":"FAIL",GetTickCount64()-confirmation_started,trainer_ui.busy);fflush(NULL);
        if(ok)ok=trainer_environment_request(monitor.process,&player,3,4);
    }
    ULONGLONG started=GetTickCount64(),report=started;unsigned passed=0;
    while(ok && GetTickCount64()-started<8000) {
        uint32_t actual=0,status=world_control_update(monitor.process,&player,0,&actual);
        if(status>=WORLD_UNSUPPORTED || note_target_exit(&monitor)) { ok=FALSE;break; }
        TrainerEnvironmentNative native={0};
        if(world_client.experiment.allocation && read_exact(monitor.process,world_client.experiment.allocation+MODULE_WORLD_CONTROL+
            offsetof(WorldNativeState,trainer),&native,sizeof(native))) {
            if(native.error) { ok=FALSE;break; }
            float observed=0;
            if(!read_exact(monitor.process,clock+0x64,&observed,4)) { ok=FALSE;break; }
            if(native.held_frames>30 && fabsf(observed-(float)minutes*60)<1 && fabsf(native.observed_rain-.6f)<.01f)++passed;
            if(GetTickCount64()>=report) {
                printf("TRAINER_WORLD_CHECK minutes=%u observed=%.3f frames=%llu held=%llu rain=%.3f checks=%u\n",minutes,observed,native.frames,native.held_frames,native.observed_rain,passed);
                fflush(NULL);report=GetTickCount64()+500;
            }
        }
        Sleep(10);
    }
    trainer_environment.desired.clock_on=trainer_environment.desired.weather=0;++trainer_environment.revision;
    ULONGLONG cleanup=GetTickCount64()+10000;
    while(world_client.experiment.allocation && GetTickCount64()<cleanup) {
        uint32_t actual;world_control_update(monitor.process,&player,0,&actual);Sleep(10);
    }
    world_control_close();
    if(clock && !target_exited)write_exact(monitor.process,clock+0x60,original,sizeof(original));
    ok=ok && passed>100 && !target_exited && !world_client.experiment.allocation;
    CloseHandle(monitor.process);DeleteCriticalSection(&chat_ui.lock);
    printf("TRAINER_WORLD_LIVE_CHECK=%s samples=%u cleanup=complete\n",ok ? "PASS":"FAIL",passed);fflush(NULL);return ok ? 0:1;
}

