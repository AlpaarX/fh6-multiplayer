#pragma once
/* Real process exit with a legacy query-only handle: no game is opened. */
static int world_exit_fixture(void)
{
    WCHAR path[2048],command[2200];GetModuleFileNameW(NULL,path,2048);
    swprintf(command,2200,L"\"%ls\" --world-exit-child",path);
    STARTUPINFOW startup={.cb=sizeof(startup)};PROCESS_INFORMATION child={0};
    if(!CreateProcessW(path,command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,NULL,&startup,&child))return 1;
    CloseHandle(child.hThread);
    HANDLE query=OpenProcess(PROCESS_QUERY_INFORMATION,FALSE,child.dwProcessId);
    BOOL ok=query!=NULL && WaitForSingleObject(query,0)==WAIT_FAILED;
    target_exited=TRUE; /* Another experiment already reported an earlier exit. */
    Experiment live={.process=child.hProcess,.allocation=0xdead0000,.installed=TRUE};
    ok=ok && !note_target_exit(&live) && live.allocation==0xdead0000 && live.installed;
    ok=ok && WaitForSingleObject(child.hProcess,5000)==WAIT_OBJECT_0;
    if(query) {
        Experiment ended={.process=query,.allocation=0xdead0000,.installed=TRUE};
        IntegrityGuard guard={.installed=TRUE};
        ok=ok && sp_cleanup(&ended,&guard) && !ended.allocation && !ended.installed && !guard.installed;
        world_client.experiment=(Experiment){.process=query,.allocation=0xdead0000,.installed=TRUE};
        ULONGLONG start=GetTickCount64();world_control_close();
        ok=ok && !world_client.experiment.process && !world_client.experiment.allocation && GetTickCount64()-start<1000;
        /* world_control_close owns/closes query. */
    }
    CloseHandle(child.hProcess);
    puts(ok ? "WORLD_EXIT_FIXTURE=PASS legacy_query_handle=yes per_experiment_exit=yes no_dead_target_cleanup=yes":"WORLD_EXIT_FIXTURE=FAIL");
    fflush(NULL);return ok ? 0:1;
}
