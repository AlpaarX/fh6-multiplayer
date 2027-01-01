#pragma once
/* These controls manage a detached standalone server, never the game helper.
 * Disconnect, update, and WM_CLOSE intentionally have no server-stop path. */
static HANDLE local_host_command;
static WCHAR local_host_result[2400],local_host_bridge[2400],local_host_state[2400];
static ULONGLONG local_host_deadline;
static BOOL local_host_pending,local_host_is_bridge;
static void local_host_path(WCHAR *out,int capacity,const WCHAR *name)
{
    lstrcpynW(out,config_path,capacity);WCHAR *slash=wcsrchr(out,L'\\');
    if(slash)*slash=0;else out[0]=0;
    size_t used=wcslen(out);if(used+1+wcslen(name)>=(size_t)capacity) { out[0]=0;return; }
    lstrcatW(out,L"\\");lstrcatW(out,name);
}
static BOOL local_host_safe_path(const WCHAR *path)
{
    if(!path[0] || path[1]!=L':' || (path[2]!=L'\\' && path[2]!=L'/'))return FALSE;
    for(const WCHAR *p=path;*p;p++)if(*p<32 || *p==L'"')return FALSE;
    return TRUE;
}
static void local_host_read(const WCHAR *key,WCHAR *value,int capacity)
{ GetPrivateProfileStringW(L"local_server",key,L"",value,capacity,config_path); }
static void local_host_choose(const WCHAR *key,const WCHAR *title,const WCHAR *filter)
{
    WCHAR path[2048]={0};local_host_read(key,path,2048);
    OPENFILENAMEW dialog={.lStructSize=sizeof(dialog),.hwndOwner=window,.lpstrFilter=filter,
        .lpstrFile=path,.nMaxFile=2048,.lpstrTitle=title,.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR};
    if(GetOpenFileNameW(&dialog)) {
        if(!local_host_safe_path(path)) { error(L"Select an absolute file path without quotation marks.");return; }
        WritePrivateProfileStringW(L"local_server",key,path,config_path);
        status(L"Local server setting saved",L"Use Local server to check the configuration, start the server, or view its logs.");
    }
}
static void local_host_log_directory(void)
{
    local_host_path(local_host_state,2400,L"local-server");
    if((INT_PTR)ShellExecuteW(window,L"open",local_host_state,NULL,NULL,SW_SHOWNORMAL)<=32)
        status(L"No server logs yet",L"Check or start the standalone server first. Its logs are separate from player session logs.");
}
static void local_host_complete(void)
{
    WCHAR state[32],message[256];
    GetPrivateProfileStringW(L"result",L"state",L"error",state,32,local_host_result);
    GetPrivateProfileStringW(L"result",L"message",L"The local server controller did not return a result. Open its logs.",message,256,local_host_result);
    if(!wcscmp(state,L"running"))status(L"Local server running",message);
    else if(!wcscmp(state,L"stopped"))status(L"Local server stopped",message);
    else if(!wcscmp(state,L"stopping"))status(L"Local server stopping",message);
    else if(!wcscmp(state,L"valid"))status(L"Server configuration valid",message);
    else status(L"Local server needs attention",message);
    local_host_pending=FALSE;
    if(local_host_command)CloseHandle(local_host_command);local_host_command=NULL;
}
static void local_host_tick(void)
{
    if(!local_host_pending)return;
    if(local_host_is_bridge) {
        if(GetFileAttributesW(local_host_result)!=INVALID_FILE_ATTRIBUTES) { local_host_complete();return; }
    } else if(local_host_command && WaitForSingleObject(local_host_command,0)==WAIT_OBJECT_0) { local_host_complete();return; }
    if(GetTickCount64()>=local_host_deadline) {
        /* Losing a controller response never terminates its server process. */
        if(local_host_command)CloseHandle(local_host_command);local_host_command=NULL;local_host_pending=FALSE;
        status(L"Local server response delayed",L"Open Local server logs or check server status. No process was stopped; do not start another copy while startup is pending.");
    }
}
static BOOL local_host_write_request(const WCHAR *path,const WCHAR *operation,const WCHAR *controller,const WCHAR *config,const WCHAR *secret)
{
    WCHAR text[7200],temporary[2500];
    int count=swprintf(text,7200,L"[request]\nschema=1\noperation=%ls\ncontroller=%ls\nconfig=%ls\nsecrets_file=%ls\n",operation,controller,config,secret);
    if(count<0)return FALSE;
    int needed=WideCharToMultiByte(CP_UTF8,0,text,count,NULL,0,NULL,NULL);
    if(needed<=0 || needed>22000)return FALSE;
    char *bytes=HeapAlloc(GetProcessHeap(),0,(size_t)needed);if(!bytes)return FALSE;
    BOOL ok=WideCharToMultiByte(CP_UTF8,0,text,count,bytes,needed,NULL,NULL)==needed;
    swprintf(temporary,2500,L"%ls.tmp-%lu",path,GetCurrentProcessId());
    HANDLE output=CreateFileW(temporary,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);DWORD written=0;
    ok=ok && output!=INVALID_HANDLE_VALUE && WriteFile(output,bytes,(DWORD)needed,&written,NULL) && written==(DWORD)needed;
    if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);HeapFree(GetProcessHeap(),0,bytes);
    if(ok)ok=MoveFileExW(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
    if(!ok)DeleteFileW(temporary);return ok;
}
static void local_host_run(const WCHAR *operation)
{
    if(local_host_pending) { status(L"Local server operation pending",L"Wait for the current server operation to finish, then try again.");return; }
    WCHAR config[2048],secret[2048],controller[2048],python[2048];
    local_host_read(L"config",config,2048);local_host_read(L"secrets_file",secret,2048);
    local_host_read(L"controller",controller,2048);local_host_read(L"python",python,2048);
    if((config[0] && !local_host_safe_path(config)) || ((!wcscmp(operation,L"start") || !wcscmp(operation,L"check")) && !config[0])) {
        error(L"Choose the standalone server configuration from Local server first.");return;
    }
    if(secret[0] && !local_host_safe_path(secret)) { error(L"Choose an absolute path to the private server secrets file.");return; }
    local_host_is_bridge=GetEnvironmentVariableW(L"FH6MP_LOCAL_SERVER_BRIDGE",local_host_bridge,2400)>0;
    local_host_path(local_host_state,2400,L"local-server");
    if(local_host_is_bridge) {
        if(!GetEnvironmentVariableW(L"FH6MP_LOCAL_SERVER_RESULT",local_host_result,2400)) {
            error(L"The Linux local server bridge is not configured. Reopen the launcher using its desktop entry.");return;
        }
        if(controller[0] && !local_host_safe_path(controller)) { error(L"Choose an absolute path to the standalone server controller.");return; }
        DeleteFileW(local_host_result);
        if(!local_host_write_request(local_host_bridge,operation,controller,config,secret)) { error(L"Could not send the local server request. Check launcher-state permissions.");return; }
    } else {
        if(!controller[0])swprintf(controller,2048,L"%ls\\server\\local_host.py",directory);
        if(!local_host_safe_path(python) || !local_host_safe_path(controller) || GetFileAttributesW(python)==INVALID_FILE_ATTRIBUTES || GetFileAttributesW(controller)==INVALID_FILE_ATTRIBUTES) {
            error(L"Choose python.exe and the server's local_host.py controller from Local server. Download the standalone server separately if needed.");return;
        }
        CreateDirectoryW(local_host_state,NULL);
        swprintf(local_host_result,2400,L"%ls\\launcher-result.ini",local_host_state);DeleteFileW(local_host_result);
        WCHAR command[11000],log[2500];
        int count=swprintf(command,11000,L"\"%ls\" \"%ls\" %ls --state-dir \"%ls\" --result \"%ls\"",python,controller,operation,local_host_state,local_host_result);
        if(count<0)return;
        if(config[0]) { int next=swprintf(command+count,11000-count,L" --config \"%ls\"",config);if(next<0)return;count+=next; }
        if(secret[0] && swprintf(command+count,11000-count,L" --secrets-file \"%ls\"",secret)<0)return;
        swprintf(log,2500,L"%ls\\controller.log",local_host_state);
        SECURITY_ATTRIBUTES security={.nLength=sizeof(security),.bInheritHandle=TRUE};
        HANDLE output=CreateFileW(log,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,0,NULL);
        STARTUPINFOW startup={.cb=sizeof(startup),.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW,.hStdOutput=output,.hStdError=output,.hStdInput=input,.wShowWindow=SW_HIDE};
        PROCESS_INFORMATION process={0};
        BOOL created=output!=INVALID_HANDLE_VALUE && input!=INVALID_HANDLE_VALUE && CreateProcessW(python,command,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,NULL,&startup,&process);
        if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);
        if(!created) { error(L"Could not start the local server controller. Check the selected Python installation and server files.");return; }
        CloseHandle(process.hThread);local_host_command=process.hProcess;
    }
    local_host_pending=TRUE;local_host_deadline=GetTickCount64()+12000;
    status(L"Local server request sent",L"The server is independent of player Disconnect and launcher Close. Waiting for the controller result.");
}
static void local_host_menu(void)
{
    enum { LOCAL_CONFIG=1300,LOCAL_SECRETS,LOCAL_CONTROLLER,LOCAL_PYTHON,LOCAL_CHECK,LOCAL_START,LOCAL_STATUS,LOCAL_STOP,LOCAL_LOGS };
    HMENU menu=CreatePopupMenu();if(!menu)return;
    AppendMenuW(menu,MF_STRING,LOCAL_CONFIG,L"Choose server configuration...");
    AppendMenuW(menu,MF_STRING,LOCAL_SECRETS,L"Choose private server secrets...");
    AppendMenuW(menu,MF_STRING,LOCAL_CONTROLLER,L"Choose server controller (local_host.py)...");
    WCHAR bridge[2400];BOOL linux_bridge=GetEnvironmentVariableW(L"FH6MP_LOCAL_SERVER_BRIDGE",bridge,2400)>0;
    if(!linux_bridge)AppendMenuW(menu,MF_STRING,LOCAL_PYTHON,L"Choose Python executable...");
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING,LOCAL_CHECK,L"Check server configuration");
    AppendMenuW(menu,MF_STRING,LOCAL_START,L"Start standalone server");
    AppendMenuW(menu,MF_STRING,LOCAL_STATUS,L"Local server status");
    AppendMenuW(menu,MF_STRING,LOCAL_STOP,L"Stop standalone server...");
    AppendMenuW(menu,MF_STRING,LOCAL_LOGS,L"Open standalone server logs");
    RECT anchor;GetWindowRect(local_server_button,&anchor);
    UINT selected=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,anchor.left,anchor.bottom,0,window,NULL);DestroyMenu(menu);
    switch(selected) {
    case LOCAL_CONFIG:local_host_choose(L"config",L"Choose standalone server configuration",L"Server configuration\0*.ini\0All files\0*.*\0");break;
    case LOCAL_SECRETS:local_host_choose(L"secrets_file",L"Choose private server secrets JSON",L"Private server secrets\0*.json\0All files\0*.*\0");break;
    case LOCAL_CONTROLLER:local_host_choose(L"controller",L"Choose the standalone server's local_host.py",L"Server controller\0local_host.py\0Python files\0*.py\0");break;
    case LOCAL_PYTHON:local_host_choose(L"python",L"Choose installed python.exe",L"Python executable\0python.exe;python3.exe\0Executables\0*.exe\0");break;
    case LOCAL_CHECK:local_host_run(L"check");break;
    case LOCAL_START:local_host_run(L"start");break;
    case LOCAL_STATUS:local_host_run(L"status");break;
    case LOCAL_STOP:if(MessageBoxW(window,L"Stop this standalone server? Connected players will disconnect. Your game helper will follow its normal cleanup path.",L"Stop standalone server",MB_YESNO|MB_ICONQUESTION)==IDYES)local_host_run(L"stop");break;
    case LOCAL_LOGS:local_host_log_directory();break;
    }
}
static void local_host_detach(void)
{
    /* Releasing a short-lived controller handle does not stop the detached server. */
    if(local_host_command)CloseHandle(local_host_command);local_host_command=NULL;
}
