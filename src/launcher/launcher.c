/* Compact native Win32 frontend; runs unchanged on Windows and under Proton.
 * Never terminates a live native helper: disconnect uses its named stop event. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "launcher/launcher_relay.h"
#include "launcher/server_status.h"
#include "launcher/server_bookmarks.h"
#include "launcher/server_credentials.h"

enum { ID_GAME=101,ID_BROWSE,ID_START,ID_SERVER,ID_PORT,ID_CONNECT,ID_HOST,ID_DISCONNECT,ID_ADVANCED,ID_ROOM,ID_LOGS,ID_CHECK,ID_UPDATE,ID_NAME,ID_SAVED,ID_PUBLIC_STATUS,ID_SLOT,ID_LOCAL_SERVER };
static HWND update_button,player_name,saved_button,public_status_button,slot_label,slot_choice,local_server_button;
static HWND window,game,server,port,room,status_text,detail_text,connect_button,host_button,stop_button,start_button,browse_button,check_button,room_label,advanced_button;
static HFONT font,title_font,small_font;
static HBRUSH surface_brush,input_brush;
static WNDPROC original_button;
#define UI_BG RGB(13,18,26)
#define UI_CARD RGB(22,30,41)
#define UI_INPUT RGB(14,21,31)
#define UI_TEXT RGB(231,238,247)
#define UI_MUTED RGB(149,166,187)
#define UI_ACCENT RGB(87,220,190)
static WCHAR directory[2048],config_path[2200],log_folder[2200],game_request[2200],log_path[2400];
static HANDLE child,stop_event,log_reader;
static LauncherRelay relay={.socket=INVALID_SOCKET};
static BOOL closing,stopping,checking,advanced,had_ready,had_result,had_failure,had_game_exit;
static BOOL local_preview;
#ifdef FH6_LAUNCHER_PRODUCTION
#define fixture_mode FALSE
#else
static BOOL fixture_mode;
#endif
static const WCHAR *launcher_title(void)
{ return fixture_mode ? L"Forza Multiplayer - UI test":local_preview ? L"Forza Multiplayer - Account preview":L"Forza Multiplayer"; }
enum { FAIL_NONE,FAIL_PARK,FAIL_GAME,FAIL_BUSY,FAIL_PROFILE,FAIL_AUTH,FAIL_AUTH_EXPIRED,FAIL_CAPABILITIES };
static unsigned failure_reason;
static ULONGLONG log_position;
static char line_buffer[8192];static unsigned line_length;
static int dpi=96;
static int px(int value) { return MulDiv(value,dpi,96); }
static void status(const WCHAR *title,const WCHAR *detail)
{ SetWindowTextW(status_text,title);SetWindowTextW(detail_text,detail); }
static void error(const WCHAR *text)
{
#ifndef FH6_LAUNCHER_PRODUCTION
    if(fixture_mode) { fwprintf(stderr,L"LAUNCHER_FIXTURE_ERROR=%ls\n",text);return; }
#endif
    MessageBoxW(window,text,L"Forza Multiplayer",MB_OK|MB_ICONERROR);
}
static LRESULT CALLBACK button_procedure(HWND h,UINT message,WPARAM w,LPARAM l)
{
    if(message==WM_MOUSEMOVE) {
        if(!GetPropW(h,L"hover")) {
            SetPropW(h,L"hover",(HANDLE)1);InvalidateRect(h,NULL,FALSE);
            TRACKMOUSEEVENT track={.cbSize=sizeof(track),.dwFlags=TME_LEAVE,.hwndTrack=h};TrackMouseEvent(&track);
        }
    }
    if(message==WM_MOUSELEAVE) { RemovePropW(h,L"hover");InvalidateRect(h,NULL,FALSE); }
    if(message==WM_SETCURSOR) { SetCursor(LoadCursorW(NULL,IDC_HAND));return TRUE; }
    return CallWindowProcW(original_button,h,message,w,l);
}
static HWND control(const WCHAR *class,const WCHAR *text,DWORD style,int x,int y,int w,int h,int id)
{
    BOOL button=!wcscmp(class,L"BUTTON"),edit=!wcscmp(class,L"EDIT");
    if(button)style=(style&~BS_TYPEMASK)|BS_OWNERDRAW;
    HWND hnd=CreateWindowExW(0,class,text,WS_CHILD|WS_VISIBLE|style,
        px(x),px(y),px(w),px(h),window,(HMENU)(UINT_PTR)id,GetModuleHandleW(NULL),NULL);
    SendMessageW(hnd,WM_SETFONT,(WPARAM)font,TRUE);
    if(button) {
        WNDPROC prior=(WNDPROC)SetWindowLongPtrW(hnd,GWLP_WNDPROC,(LONG_PTR)button_procedure);
        if(!original_button)original_button=prior;
    }
    if(edit)SendMessageW(hnd,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(px(10),px(10)));
    return hnd;
}
static void rounded(HDC dc,RECT rect,COLORREF fill,COLORREF edge,int radius)
{
    HBRUSH brush=CreateSolidBrush(fill);HPEN pen=CreatePen(PS_SOLID,1,edge);
    HGDIOBJ previous_brush=SelectObject(dc,brush),previous_pen=SelectObject(dc,pen);
    RoundRect(dc,rect.left,rect.top,rect.right,rect.bottom,px(radius),px(radius));
    SelectObject(dc,previous_brush);SelectObject(dc,previous_pen);DeleteObject(brush);DeleteObject(pen);
}
static void draw_button(const DRAWITEMSTRUCT *item)
{
    BOOL enabled=!(item->itemState&ODS_DISABLED),hover=GetPropW(item->hwndItem,L"hover")!=NULL;
    BOOL primary=item->CtlID==ID_CONNECT,destructive=item->CtlID==ID_DISCONNECT;
    COLORREF fill=RGB(35,47,63),edge=RGB(52,68,89),text=UI_TEXT;
    if(primary) { fill=UI_ACCENT;edge=UI_ACCENT;text=RGB(12,36,32); }
    if(destructive && enabled) { fill=RGB(65,35,43);edge=RGB(117,58,71);text=RGB(255,185,192); }
    if(enabled && hover) { fill=primary ? RGB(120,238,211):destructive ? RGB(85,41,51):RGB(47,63,82); }
    if(enabled && (item->itemState&ODS_SELECTED))fill=primary ? RGB(56,175,151):RGB(27,39,54);
    if(!enabled) { fill=RGB(26,35,47);edge=RGB(35,45,59);text=RGB(100,116,137); }
    FillRect(item->hDC,&item->rcItem,surface_brush);rounded(item->hDC,item->rcItem,fill,edge,10);
    SetBkMode(item->hDC,TRANSPARENT);SetTextColor(item->hDC,text);SelectObject(item->hDC,font);
    WCHAR label[100];GetWindowTextW(item->hwndItem,label,100);RECT area=item->rcItem;
    DrawTextW(item->hDC,label,-1,&area,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);
    if((item->itemState&ODS_FOCUS) && !(item->itemState&ODS_NOFOCUSRECT)) {
        InflateRect(&area,-px(4),-px(4));DrawFocusRect(item->hDC,&area);
    }
}
static void paint_background(HWND h)
{
    PAINTSTRUCT paint;HDC dc=BeginPaint(h,&paint);RECT full;GetClientRect(h,&full);
    HBRUSH bg=CreateSolidBrush(UI_BG);FillRect(dc,&full,bg);DeleteObject(bg);
    const RECT cards[]={{24,110,696,286},{24,306,696,506},{24,526,696,620}};
    for(unsigned i=0;i<3;i++) {
        RECT r={px(cards[i].left),px(cards[i].top),px(cards[i].right),px(cards[i].bottom)};
        rounded(dc,r,UI_CARD,RGB(38,51,68),16);
    }
    RECT accent={px(28),px(20),px(65),px(24)};HBRUSH mint=CreateSolidBrush(UI_ACCENT);FillRect(dc,&accent,mint);DeleteObject(mint);
    EndPaint(h,&paint);
}
static void fields(BOOL enabled)
{
    EnableWindow(player_name,enabled);EnableWindow(server,enabled);EnableWindow(port,enabled);EnableWindow(room,enabled);
    EnableWindow(game,enabled && !game_request[0]);EnableWindow(browse_button,enabled && !game_request[0]);
    EnableWindow(start_button,enabled);
    EnableWindow(connect_button,enabled);EnableWindow(host_button,enabled);EnableWindow(check_button,enabled);
    EnableWindow(update_button,enabled);EnableWindow(saved_button,enabled);EnableWindow(public_status_button,enabled);EnableWindow(slot_choice,enabled);
    EnableWindow(stop_button,!enabled && !stopping);
}
static void read_text(HWND edit,WCHAR *out,int capacity) { GetWindowTextW(edit,out,capacity); }
static void save_settings(void)
{
    WCHAR value[2048];
    read_text(game,value,2048);if(!game_request[0])WritePrivateProfileStringW(L"launcher",L"game",value,config_path);
    read_text(server,value,2048);WritePrivateProfileStringW(L"launcher",L"server",value,config_path);
    read_text(port,value,2048);WritePrivateProfileStringW(L"launcher",L"port",value,config_path);
    read_text(room,value,2048);WritePrivateProfileStringW(L"launcher",L"room",value,config_path);
    read_text(player_name,value,2048);WritePrivateProfileStringW(L"launcher",L"name",value,config_path);
    WritePrivateProfileStringW(L"launcher",L"client_slot",SendMessageW(slot_choice,CB_GETCURSEL,0,0)==1 ? L"1":L"2",config_path);
    LRESULT connection=SendMessageW(slot_choice,CB_GETCURSEL,0,0);
    if(connection>=0 && connection<=2)WritePrivateProfileStringW(L"launcher",L"client_mode",connection==2 ? L"authenticated":L"legacy",config_path);
}
#include "launcher/hostname_resolution.h"

static BOOL connection_config(char *address,unsigned short *number,unsigned char key[16],char *hex,BOOL authenticated)
{
    WCHAR text[128];LauncherEndpoint selected={0};
    if(!endpoint_current(&selected) || !hostname_transport(&selected,address,64)) {
        error(L"Enter a valid IPv4 address or hostname and port. Use Connect or Status to resolve a hostname before connecting.");return FALSE;
    }
    *number=selected.port;
    if(authenticated) { memset(key,0,16);hex[0]=0;return TRUE; }
    read_text(room,text,128);
    if(!WideCharToMultiByte(CP_UTF8,0,text,-1,hex,40,NULL,NULL) || !pose_room_parse(hex,key)) {
        error(L"The room key must contain 32 hexadecimal digits. Both players need the same key.");return FALSE;
    }
    for(unsigned i=0;i<32;i++)if(hex[i]>='A' && hex[i]<='F')hex[i]=(char)(hex[i]-'A'+'a');
    return TRUE;
}
static BOOL load_server_credentials(const char *address,unsigned short number,LauncherCredentials *credentials)
{
    WCHAR path[2200],configured[2200];
    GetPrivateProfileStringW(L"launcher",L"auth_file",L"",configured,2200,config_path);
    if(configured[0]) {
        if(!((configured[0] && configured[1]==L':' && (configured[2]==L'\\' || configured[2]==L'/')) ||
             (configured[0]==L'\\' && configured[1]==L'\\'))) {
            error(L"The auth_file setting must be an absolute path to a private server credential file.");return FALSE;
        }
        lstrcpyW(path,configured);
    } else {
        lstrcpyW(path,config_path);WCHAR *slash=wcsrchr(path,L'\\');
        if(!slash) { error(L"Could not find the launcher settings directory.");return FALSE; }
        *slash=0;size_t used=wcslen(path);
        if(used+1+wcslen(LAUNCHER_AUTH_BASENAME)>=2200)return FALSE;
        path[used++]=L'\\';path[used]=0;lstrcatW(path,LAUNCHER_AUTH_BASENAME);
    }
    HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    unsigned char bytes[LAUNCHER_AUTH_FILE_LIMIT];LARGE_INTEGER size;DWORD got=0;
    BOOL ok=file!=INVALID_HANDLE_VALUE && GetFileSizeEx(file,&size) && size.QuadPart>0 && size.QuadPart<=(LONGLONG)sizeof(bytes) &&
        ReadFile(file,bytes,(DWORD)size.QuadPart,&got,NULL) && got==(DWORD)size.QuadPart &&
        launcher_credentials_read(bytes,got,address,number,credentials);
    if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);launcher_credentials_clear(bytes,sizeof(bytes));
    if(!ok)error(L"Authenticated connection needs a valid private server-auth.ini beside launcher.ini, or an absolute auth_file setting. Its server address and port must match. See launcher sessions documentation.");
    return ok;
}
static void clear_auth_environment(void)
{
    SetEnvironmentVariableA("FH6MP_AUTH_REQUIRED",NULL);SetEnvironmentVariableA("FH6MP_AUTH_ID",NULL);SetEnvironmentVariableA("FH6MP_AUTH_KEY",NULL);
}
#include "launcher/server_browser.h"
#include "launcher/local_hosting.h"

static BOOL game_running(void)
{
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snapshot==INVALID_HANDLE_VALUE)return FALSE;
    PROCESSENTRY32W item={.dwSize=sizeof(item)};BOOL found=FALSE;
    if(Process32FirstW(snapshot,&item))do {
        if(!lstrcmpiW(item.szExeFile,L"forzahorizon6.exe")) { found=TRUE;break; }
    }while(Process32NextW(snapshot,&item));
    CloseHandle(snapshot);return found;
}
static void start_game(void)
{
    if(game_running()) { status(L"Game is already running",L"Enter Horizon Solo free roam, park, then choose Host or Connect.");return; }
    if(game_request[0]) {
        HANDLE request=CreateFileW(game_request,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if(request==INVALID_HANDLE_VALUE) { error(L"Could not request game launch. Reopen the launcher from the Linux shortcut.");return; }
        DWORD written;WriteFile(request,"start\n",6,&written,NULL);CloseHandle(request);
    } else {
        WCHAR path[2048];read_text(game,path,2048);
        if(!*path) { error(L"Choose your game executable or shortcut first.");return; }
        WCHAR working[2048];lstrcpyW(working,path);WCHAR *slash=wcsrchr(working,L'\\');if(slash)*slash=0;else *working=0;
        FILETIME launched;GetSystemTimeAsFileTime(&launched);
        if((INT_PTR)ShellExecuteW(window,L"open",path,NULL,*working ? working:NULL,SW_SHOWNORMAL)<=32) {
            error(L"The game could not be opened. Choose its installed executable or shortcut.");return;
        }
        WCHAR helper[MAX_PATH],startup_command[4096];
        if(GetModuleFileNameW(NULL,helper,MAX_PATH)) {
            WCHAR *name=wcsrchr(helper,L'\\');
            if(name && (size_t)(name-helper)+16<MAX_PATH) {
                lstrcpyW(name+1,L"fh6-client.exe");
                unsigned long long stamp=((unsigned long long)launched.dwHighDateTime<<32)|launched.dwLowDateTime;
                swprintf(startup_command,4096,L"\"%ls\" --startup %llu",helper,stamp);
                STARTUPINFOW info={.cb=sizeof(info)};PROCESS_INFORMATION process={0};
                if(CreateProcessW(helper,startup_command,NULL,NULL,FALSE,CREATE_NO_WINDOW,NULL,*working ? working:NULL,&info,&process)) {
                    CloseHandle(process.hThread);CloseHandle(process.hProcess);
                }
            }
        }
        save_settings();
    }
    status(L"Starting game",L"Enter Horizon Solo free roam and park before connecting.");
}
static void choose_game(void)
{
    WCHAR path[2048]={0};OPENFILENAMEW dialog={.lStructSize=sizeof(dialog),.hwndOwner=window,
        .lpstrFilter=L"Game or shortcut\0*.exe;*.lnk\0All files\0*.*\0",.lpstrFile=path,.nMaxFile=2048,
        .lpstrTitle=L"Choose your installed game",.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR};
    if(GetOpenFileNameW(&dialog)) { SetWindowTextW(game,path);save_settings(); }
}
static void stop_session(void)
{
    if(!child)return;
    stopping=TRUE;EnableWindow(stop_button,FALSE);
    if(stop_event)SetEvent(stop_event);
    status(L"Disconnecting",L"Removing the extra car safely, then finishing the final one-second check.");
}
static void parse_line(const char *line)
{
    if(strstr(line,"NETWORK_REFUSED=auth") || strstr(line,"NETWORK_AUTH_REFUSED")) { had_failure=TRUE;failure_reason=FAIL_AUTH; }
    if(strstr(line,"NETWORK_AUTH_EXPIRED")) { had_failure=TRUE;failure_reason=FAIL_AUTH_EXPIRED; }
    if(strstr(line,"NETWORK_AUTH_REFUSED=server-capabilities-incompatible") ||
       strstr(line,"NETWORK_AUTH_REFUSED=capability-timeout-or-invalid-response")) {
        had_failure=TRUE;failure_reason=FAIL_CAPABILITIES;
    }

    if(strstr(line,"AIRBREAK_GAME_EXIT"))had_game_exit=TRUE;
    if(strstr(line,"SPAWN_REFUSED=preflight-or-not-parked") && strstr(line,"native_checks=1"))failure_reason=FAIL_PARK;
    else if(strstr(line,"another-spawn-helper-is-running"))failure_reason=FAIL_BUSY;
    else if((strstr(line,"SPAWN_REFUSED=build-player") || strstr(line,"NETWORK_REFUSED=game-or-config")) && failure_reason!=FAIL_AUTH && failure_reason!=FAIL_AUTH_EXPIRED && failure_reason!=FAIL_CAPABILITIES)failure_reason=FAIL_GAME;
    else if(strstr(line,"NETWORK_REFUSED=server-profile"))failure_reason=FAIL_PROFILE;
    if(strstr(line,"SPAWN_PREFLIGHT=PASS"))status(L"Game ready",L"Supported game build found. You can Host or Connect while parked in Solo.");
    if(strstr(line,"NETWORK_WAITING")) {
        BOOL authenticated=SendMessageW(slot_choice,CB_GETCURSEL,0,0)==2;
        status(relay.socket!=INVALID_SOCKET ? L"Server running":authenticated ? L"Connected to server":L"Waiting for the host",relay.socket!=INVALID_SOCKET ?
            L"Waiting for another player. In the game, press Y for chat and host commands.":authenticated ?
            L"Waiting for another player. The dedicated server stays online when players leave.":
            L"The remote car appears when the host joins. Disconnect cancels the wait.");
    }
    if(strstr(line,"NETWORK_CAR_POLICY enforced=1 status=403"))
        status(L"Car not owned on this server",L"Your server account is connected. Select a server-owned car to join driving.");
    if(strstr(line,"NETWORK_CAR_POLICY enforced=1 status=503"))
        status(L"Car ownership check unavailable",L"Your car is withheld from multiplayer until the server can verify ownership.");
    if(strstr(line,"NETWORK_CAR_AUTHORIZED"))
        status(L"Car authorized",L"The server confirmed your owned car instance. Waiting for another player.");
    if(strstr(line,"NETWORK_PEER_JOINED") || strstr(line,"SPAWN_REQUEST_SUBMITTED"))
        status(L"Joining session",L"Loading the other player's car. Keep the game in Solo free roam.");
    if(strstr(line,"SPAWN_READY verified=yes")) { had_ready=TRUE;status(L"Connected",L"The other player's car is visible at their position. F7 or Disconnect ends the session."); }
    if(strstr(line,"NETWORK_PEER_LEFT") || strstr(line,"NETWORK_PEER_TIMEOUT") || strstr(line,"SPAWN_REMOVE_REQUESTED")) {
        if(stopping)status(L"Ending session",L"Removing the extra car and checking the game. Keep the launcher open.");
        else { EnableWindow(stop_button,TRUE);status(L"Updating session",L"Removing the previous car. Reconnects and car changes are automatic."); }
    }
    if(strstr(line,"GUARD_POINTER operation=restore") && stopping)
        status(L"Finishing session",L"The car is removed. Restoring the client and finishing cleanup.");
    if(strstr(line,"SPAWN_CLEANUP_CHECK seconds=1") && stopping)
        status(L"Finishing session",L"The car is removed. Finishing the final one-second check.");
    if(strstr(line,"SPAWN_RESULT")) {
        had_result=TRUE;
        if(!strstr(line,"original_code=yes callback_original=yes allocation_released=yes") || (!strstr(line,"survived_60s=yes") && !strstr(line,"survived_1s=yes")))had_failure=TRUE;
    }
    if(strstr(line,"SPAWN_REFUSED") || strstr(line,"NETWORK_REFUSED") || strstr(line,"FAILED") || strstr(line,"verified=NO"))had_failure=TRUE;
}
static void read_log(void)
{
    if(!log_reader)return;
    LARGE_INTEGER offset;offset.QuadPart=(LONGLONG)log_position;
    if(!SetFilePointerEx(log_reader,offset,NULL,FILE_BEGIN))return;
    char data[4096];DWORD count;
    for(unsigned batch=0;batch<16 && ReadFile(log_reader,data,sizeof(data),&count,NULL) && count;batch++) {
        log_position+=count;
        for(DWORD i=0;i<count;i++) {
            if(data[i]=='\n') { line_buffer[line_length]=0;parse_line(line_buffer);line_length=0; }
            else if(data[i]!='\r' && line_length<sizeof(line_buffer)-1)line_buffer[line_length++]=data[i];
        }
    }
}
static BOOL create_client(BOOL host,BOOL check)
{
    char address[64],hex[40],port_text[16];unsigned short number;unsigned char key[16];
    if(child)return FALSE;
    clear_auth_environment();
    LRESULT connection=SendMessageW(slot_choice,CB_GETCURSEL,0,0);
    if(!check && (connection<0 || connection>2)) { error(L"Select a connection mode before connecting. Unsupported saved settings were not changed to legacy.");return FALSE; }
    BOOL authenticated=!check && connection==2;
    if(host && authenticated) { error(L"Authenticated mode connects to a standalone server. Start that server separately and choose Connect.");return FALSE; }
    public_probe_close();
    if(!check) {
        WCHAR selected[33];read_text(player_name,selected,33);
        BOOL valid=selected[0]!=0;for(unsigned i=0;selected[i];i++)if(selected[i]<32 || selected[i]==127)valid=FALSE;
        if(!valid) { error(L"Enter a player name using printable characters.");return FALSE; }
    }
    if(!check && !connection_config(address,&number,key,hex,authenticated))return FALSE;
    WCHAR helper[2200];swprintf(helper,2200,L"%ls\\fh6-client.exe",directory);
    if(!fixture_mode && GetFileAttributesW(helper)==INVALID_FILE_ATTRIBUTES) {
        error(L"The client file is missing. Extract the whole launcher ZIP into one folder.");return FALSE;
    }
    if(!check && host) {
        /* Choose this PC's routed LAN address for the address shown to guests. */
        SOCKET probe=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
        if(probe!=INVALID_SOCKET) {
            struct sockaddr_in destination={.sin_family=AF_INET,.sin_port=htons(number)};
            destination.sin_addr.s_addr=inet_addr(address);
            struct sockaddr_in local;int length=sizeof(local);
            if(!connect(probe,(const struct sockaddr *)&destination,sizeof(destination)) &&
               !getsockname(probe,(struct sockaddr *)&local,&length) && local.sin_addr.s_addr!=INADDR_ANY &&
               local.sin_addr.s_addr!=htonl(INADDR_LOOPBACK)) {
                char own[64];WCHAR wide[64];
                if(InetNtopA(AF_INET,&local.sin_addr,own,sizeof(own))) {
                    MultiByteToWideChar(CP_UTF8,0,own,-1,wide,64);SetWindowTextW(server,wide);
                }
            }
            closesocket(probe);
        }
        if(!relay_open(&relay,number,key)) { error(L"Could not start the server. Its UDP port may already be in use. Stop the previous server or choose another port.");return FALSE; }
    }
    WCHAR event_name[128];swprintf(event_name,128,L"Local\\FH6MPStop-%lu-%llu",GetCurrentProcessId(),GetTickCount64());
    stop_event=CreateEventW(NULL,TRUE,FALSE,event_name);
    if(!stop_event) { relay_close(&relay);error(L"Could not create the disconnect control.");return FALSE; }
    SetEnvironmentVariableW(L"FH6MP_STOP_EVENT",event_name);
    SetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",config_path);
    SetEnvironmentVariableW(L"FH6MP_REQUIRE_SERVER_PROFILE",GetPrivateProfileIntW(L"launcher",L"server_profiles",0,config_path) ? L"1":NULL);
    if(!check) {
        snprintf(port_text,sizeof(port_text),"%u",number);
        WCHAR selected_name[33];read_text(player_name,selected_name,33);
        if(!selected_name[0])lstrcpyW(selected_name,host ? L"Host":L"Player");
        SetEnvironmentVariableW(L"FH6MP_PLAYER_NAME",selected_name);
        SetEnvironmentVariableA("FH6MP_IS_HOST",host ? "1":"0");
        SetEnvironmentVariableA("FH6MP_ROOM",authenticated ? NULL:hex);SetEnvironmentVariableA("FH6MP_RELAY_IP",host ? "127.0.0.1":address);
        SetEnvironmentVariableA("FH6MP_RELAY_PORT",port_text);
        SetEnvironmentVariableA("FH6MP_PEER_ID",host || SendMessageW(slot_choice,CB_GETCURSEL,0,0)==1 ? "1":"2");
    }
    SYSTEMTIME now;GetLocalTime(&now);
    swprintf(log_path,2400,L"%ls\\session-%04u%02u%02u-%02u%02u%02u-%llu.log",log_folder,now.wYear,now.wMonth,now.wDay,
             now.wHour,now.wMinute,now.wSecond,GetTickCount64());
    SECURITY_ATTRIBUTES security={.nLength=sizeof(security),.bInheritHandle=TRUE};
    HANDLE output=CreateFileW(log_path,GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    HANDLE input=CreateFileW(L"NUL",GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,&security,OPEN_EXISTING,0,NULL);
    WCHAR command[2400];
#ifndef FH6_LAUNCHER_PRODUCTION
    if(fixture_mode) { GetModuleFileNameW(NULL,helper,2200);swprintf(command,2400,L"\"%ls\" --worker-fixture",helper); }
    else
#endif
    swprintf(command,2400,L"\"%ls\" %ls",helper,check ? L"--preflight":L"--network");
    STARTUPINFOW startup={.cb=sizeof(startup),.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW,
        .hStdOutput=output,.hStdError=output,.hStdInput=input,.wShowWindow=SW_HIDE};
    PROCESS_INFORMATION process={0};
    LauncherCredentials credentials={0};
    char credential_address[64]={0};WCHAR credential_name[64];read_text(server,credential_name,64);
    BOOL admission_ready=WideCharToMultiByte(CP_UTF8,0,credential_name,-1,credential_address,sizeof(credential_address),NULL,NULL)>0 &&
        (!authenticated || load_server_credentials(credential_address,number,&credentials));
    if(authenticated && admission_ready) {
        admission_ready=SetEnvironmentVariableA("FH6MP_AUTH_REQUIRED","1") &&
            SetEnvironmentVariableA("FH6MP_AUTH_ID",credentials.identity) && SetEnvironmentVariableA("FH6MP_AUTH_KEY",credentials.key);
    }
    BOOL created=admission_ready && output!=INVALID_HANDLE_VALUE && input!=INVALID_HANDLE_VALUE &&
        CreateProcessW(helper,command,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,directory,&startup,&process);
    clear_auth_environment();launcher_credentials_clear(&credentials,sizeof(credentials));
    if(output!=INVALID_HANDLE_VALUE)CloseHandle(output);if(input!=INVALID_HANDLE_VALUE)CloseHandle(input);
    if(!created) { CloseHandle(stop_event);stop_event=NULL;relay_close(&relay);if(admission_ready)error(L"The client could not start. Extract all launcher files into a writable folder.");return FALSE; }
    CloseHandle(process.hThread);child=process.hProcess;
    if(!check) {
        LauncherEndpoint endpoint={0};
        if(endpoint_current(&endpoint)) { launcher_endpoints_add(&recent_servers,&endpoint,1);endpoint_list_save(L"recent",&recent_servers); }
    }
    log_reader=CreateFileW(log_path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(log_reader==INVALID_HANDLE_VALUE)log_reader=NULL;
    log_position=0;line_length=0;failure_reason=FAIL_NONE;checking=check;stopping=had_ready=had_result=had_failure=had_game_exit=FALSE;fields(FALSE);save_settings();
    status(check ? L"Checking game":L"Connecting",check ? L"Checking the installed game and your parked Solo session.":L"Keep both games in Horizon Solo free roam.");
    return TRUE;
}
static void tick(void)
{
    relay_step(&relay);hostname_tick();public_status_tick();local_host_tick();
    if(!child)return;
    read_log();DWORD code=STILL_ACTIVE;
    if(!GetExitCodeProcess(child,&code) || code==STILL_ACTIVE)return;
    read_log();CloseHandle(child);child=NULL;
    if(stop_event)CloseHandle(stop_event);stop_event=NULL;
    if(log_reader)CloseHandle(log_reader);log_reader=NULL;
    relay_close(&relay);fields(TRUE);
    if(had_game_exit)status(L"Game closed",L"Server disconnected. Start the game again before hosting or connecting.");
    else if((code || had_failure) && failure_reason==FAIL_PARK)status(L"Park your car first",L"Stop the car in Horizon Solo free roam, then choose Check game, Host or Connect again.");
    else if((code || had_failure) && failure_reason==FAIL_BUSY)status(L"Another helper is running",L"Stop the previous multiplayer or spawn helper with F7 in the game, then try again.");
    else if((code || had_failure) && failure_reason==FAIL_GAME)status(L"Game not ready",L"Start the supported game build, enter Horizon Solo free roam, and park before connecting.");
    else if((code || had_failure) && failure_reason==FAIL_AUTH_EXPIRED)status(L"Server session ended",L"The authenticated session expired or the server stopped responding. Reconnect after native cleanup completes.");
    else if((code || had_failure) && failure_reason==FAIL_CAPABILITIES)status(L"Server version incompatible",L"The server did not confirm required session features. Update client and server to the matching version. Check reachability if both are current.");
    else if((code || had_failure) && failure_reason==FAIL_AUTH)status(L"Authentication failed",L"Check the private credential file, server access, and supported game/client versions. No legacy fallback was attempted.");
    else if((code || had_failure) && failure_reason==FAIL_PROFILE)status(L"Server profile unavailable",L"Runtime server-profile switching is not available in this build. Keep normal Xbox startup; see the session log.");
    else if(code || had_failure)status(L"Session could not finish",L"Open the session log for details. Check the game is running in Solo and parked before retrying.");
    else if(checking)status(L"Game ready",L"Choose Host on one PC, then Connect on the other.");
    else if(had_ready && had_result)status(L"Disconnected safely",L"The extra car was removed and the game check passed. You can connect again.");
    else status(L"Disconnected",L"No active session. Choose Host or Connect when you are ready.");
    stopping=FALSE;
    if(closing)DestroyWindow(window);
}
static void advanced_toggle(void)
{
    advanced=!advanced;ShowWindow(room,advanced ? SW_SHOW:SW_HIDE);ShowWindow(room_label,advanced ? SW_SHOW:SW_HIDE);
    ShowWindow(saved_button,advanced ? SW_HIDE:SW_SHOW);ShowWindow(public_status_button,advanced ? SW_HIDE:SW_SHOW);
    ShowWindow(slot_label,advanced ? SW_HIDE:SW_SHOW);ShowWindow(slot_choice,advanced ? SW_HIDE:SW_SHOW);
    SetWindowTextW(advanced_button,advanced ? L"Hide room key":L"Room key...");
}
static void build_ui(void)
{
    HWND title=control(L"STATIC",L"Forza Multiplayer",SS_LEFT,28,36,500,38,0);SendMessageW(title,WM_SETFONT,(WPARAM)title_font,TRUE);
    HWND subtitle=control(L"STATIC",L"Drive together. Your private LAN.",SS_LEFT,29,79,500,22,0);SendMessageW(subtitle,WM_SETFONT,(WPARAM)small_font,TRUE);
    HWND badge=control(L"STATIC",L"2 PLAYERS / LAN",SS_RIGHT,516,48,176,22,0);SendMessageW(badge,WM_SETFONT,(WPARAM)small_font,TRUE);
    control(L"STATIC",L"GAME",SS_LEFT,44,127,180,20,0);
    game=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,44,157,500,32,ID_GAME);
    browse_button=control(L"BUTTON",L"Choose game",BS_PUSHBUTTON|WS_TABSTOP,556,153,120,40,ID_BROWSE);
    start_button=control(L"BUTTON",L"Start game",BS_PUSHBUTTON|WS_TABSTOP,44,211,150,42,ID_START);
    check_button=control(L"BUTTON",L"Check game",BS_PUSHBUTTON|WS_TABSTOP,206,211,150,42,ID_CHECK);
    control(L"STATIC",L"PLAYER NAME",SS_LEFT,380,205,270,20,0);
    player_name=control(L"EDIT",L"Player",ES_AUTOHSCROLL|WS_TABSTOP,380,233,296,32,ID_NAME);
    SendMessageW(player_name,EM_SETLIMITTEXT,24,0);
    control(L"STATIC",L"SERVER ADDRESS",SS_LEFT,44,323,360,20,0);
    control(L"STATIC",L"PORT",SS_LEFT,556,323,100,20,0);
    server=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,44,355,500,32,ID_SERVER);
    port=control(L"EDIT",L"20067",ES_NUMBER|ES_AUTOHSCROLL|WS_TABSTOP,556,355,120,32,ID_PORT);
    SendMessageW(server,EM_SETLIMITTEXT,63,0);SendMessageW(port,EM_SETLIMITTEXT,5,0);
    connect_button=control(L"BUTTON",L"Connect",BS_DEFPUSHBUTTON|WS_TABSTOP,44,407,202,44,ID_CONNECT);
    host_button=control(L"BUTTON",L"Host server",BS_PUSHBUTTON|WS_TABSTOP,260,407,202,44,ID_HOST);
    stop_button=control(L"BUTTON",L"Disconnect",BS_PUSHBUTTON|WS_TABSTOP,476,407,200,44,ID_DISCONNECT);
    advanced_button=control(L"BUTTON",L"Room key...",BS_PUSHBUTTON|WS_TABSTOP,44,466,122,28,ID_ADVANCED);
    saved_button=control(L"BUTTON",L"Servers...",BS_PUSHBUTTON|WS_TABSTOP,180,466,118,28,ID_SAVED);
    public_status_button=control(L"BUTTON",L"Status",BS_PUSHBUTTON|WS_TABSTOP,310,466,100,28,ID_PUBLIC_STATUS);
    slot_label=control(L"STATIC",L"Connection",SS_LEFT,426,471,100,22,0);
    slot_choice=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,536,466,140,120,ID_SLOT);
    SendMessageW(slot_choice,CB_ADDSTRING,0,(LPARAM)L"Slot 2 (default)");SendMessageW(slot_choice,CB_ADDSTRING,0,(LPARAM)L"Slot 1");
    SendMessageW(slot_choice,CB_ADDSTRING,0,(LPARAM)L"Authenticated");
    WCHAR client_mode[32];GetPrivateProfileStringW(L"launcher",L"client_mode",L"legacy",client_mode,32,config_path);
    LRESULT connection=!wcscmp(client_mode,L"authenticated") ? 2:!wcscmp(client_mode,L"legacy") ?
        (GetPrivateProfileIntW(L"launcher",L"client_slot",2,config_path)==1 ? 1:0):-1;
    SendMessageW(slot_choice,CB_SETCURSEL,connection,0);
    room_label=control(L"STATIC",L"Shared key",SS_LEFT,182,471,100,22,0);
    room=control(L"EDIT",L"",ES_PASSWORD|ES_AUTOHSCROLL|WS_TABSTOP,284,467,392,26,ID_ROOM);
    SendMessageW(room,EM_SETLIMITTEXT,32,0);ShowWindow(room,SW_HIDE);ShowWindow(room_label,SW_HIDE);
    status_text=control(L"STATIC",L"Ready to drive",SS_LEFT,44,542,620,26,0);
    detail_text=control(L"STATIC",L"Enter Horizon Solo and park. Host on one PC, then connect on the other.",SS_LEFT,44,577,620,38,0);
    SendMessageW(detail_text,WM_SETFONT,(WPARAM)small_font,TRUE);
    control(L"BUTTON",L"Open logs",BS_PUSHBUTTON|WS_TABSTOP,24,640,112,34,ID_LOGS);
    local_server_button=control(L"BUTTON",L"Local server...",BS_PUSHBUTTON|WS_TABSTOP,150,640,166,34,ID_LOCAL_SERVER);
    update_button=control(L"BUTTON",L"Check updates",BS_PUSHBUTTON|WS_TABSTOP,534,640,162,34,ID_UPDATE);
    WCHAR release[80]={0},label[120];GetEnvironmentVariableW(L"FH6MP_RELEASE",release,80);
    if(release[0])swprintf(label,120,L"Build %.12ls",release);else lstrcpyW(label,L"In-game text / 2026-11-03");
    if(local_preview)swprintf(label,120,L"Preview %.12ls",release);
    HWND footer=control(L"STATIC",label,SS_LEFT,330,649,190,22,0);SendMessageW(footer,WM_SETFONT,(WPARAM)small_font,TRUE);
    WCHAR value[2048];
    GetPrivateProfileStringW(L"launcher",L"name",L"Player",value,2048,config_path);SetWindowTextW(player_name,value);
    GetPrivateProfileStringW(L"launcher",L"server",L"127.0.0.1",value,2048,config_path);SetWindowTextW(server,value);
    GetPrivateProfileStringW(L"launcher",L"port",L"20067",value,2048,config_path);SetWindowTextW(port,value);
    GetPrivateProfileStringW(L"launcher",L"room",L"",value,2048,config_path);SetWindowTextW(room,value);
    if(game_request[0])SetWindowTextW(game,L"Steam - Forza Horizon 6");
    else { GetPrivateProfileStringW(L"launcher",L"game",L"",value,2048,config_path);SetWindowTextW(game,value); }
    endpoint_list_load(L"favorites",&favorite_servers);endpoint_list_load(L"recent",&recent_servers);
    fields(TRUE);
    if(local_preview)status(L"Server account preview",L"Connect, then open Solo pause: Server Preview / level 3 / 123,456.");
    WCHAR result[256];if(GetEnvironmentVariableW(L"FH6MP_UPDATE_RESULT",result,256))status(L"Ready",result);
}
static void check_updates(void)
{
    if(child) { error(L"Disconnect and wait for cleanup before updating.");return; }
    WCHAR updater[1800];
    if(!GetEnvironmentVariableW(L"FH6MP_UPDATER_PATH",updater,1800)) {
        WCHAR reload[2200];
        if(!GetEnvironmentVariableW(L"FH6MP_RELOAD_REQUEST",reload,2200)) {
#ifdef FH6_LAUNCHER_PRODUCTION
            status(L"Manual update",L"This standalone preview has no automatic updater. Download and extract the next complete client preview to update.");
#else
            status(L"Local build",L"Close and reopen this launcher to load the latest local build.");
#endif
            return;
        }
        HANDLE request=CreateFileW(reload,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
        if(request==INVALID_HANDLE_VALUE) { error(L"Could not request the launcher update.");return; }
        CloseHandle(request);save_settings();DestroyWindow(window);return;
    }
    if(GetFileAttributesW(updater)==INVALID_FILE_ATTRIBUTES) {
        status(L"Manual update",L"The updater is not installed. Download and extract the next complete client package to update.");return;
    }
    WCHAR command[2000];swprintf(command,2000,L"\"%ls\" --wait %lu",updater,GetCurrentProcessId());
    STARTUPINFOW startup={.cb=sizeof(startup)};PROCESS_INFORMATION process={0};
    save_settings();
    if(!CreateProcessW(updater,command,NULL,NULL,FALSE,0,NULL,NULL,&startup,&process)) { error(L"Could not open the updater. Reopen ForzaMultiplayer.exe from its original folder.");return; }
    CloseHandle(process.hThread);CloseHandle(process.hProcess);DestroyWindow(window);
}
static LRESULT CALLBACK procedure(HWND h,UINT message,WPARAM w,LPARAM l)
{
    switch(message) {
    case WM_APP+41:
        if(child)return 0;
        hostname_cancel();
        save_settings();DestroyWindow(h);return 1;
    case WM_CREATE:window=h;build_ui();SetTimer(h,1,20,NULL);return 0;
    case WM_TIMER:tick();return 0;
    case WM_PAINT:paint_background(h);return 0;
    case WM_ERASEBKGND:return 1;
    case WM_DRAWITEM:if(w) { draw_button((const DRAWITEMSTRUCT *)l);return TRUE; }break;
    case WM_COMMAND:
        if(((LOWORD(w)==ID_SERVER || LOWORD(w)==ID_PORT) && HIWORD(w)==EN_CHANGE) ||
           (LOWORD(w)==ID_SLOT && HIWORD(w)==CBN_SELCHANGE))hostname_cancel();
        if(HIWORD(w)!=BN_CLICKED)return 0;
        switch(LOWORD(w)) {
        case ID_BROWSE:choose_game();break;case ID_START:start_game();break;
        case ID_CHECK:hostname_cancel();create_client(FALSE,TRUE);break;case ID_CONNECT:hostname_begin(HOSTNAME_CONNECT);break;
        case ID_HOST:hostname_begin(HOSTNAME_HOST);break;case ID_DISCONNECT:stop_session();break;
        case ID_ADVANCED:advanced_toggle();break;
        case ID_SAVED:server_menu();break;case ID_PUBLIC_STATUS:hostname_begin(HOSTNAME_STATUS);break;
        case ID_LOCAL_SERVER:local_host_menu();break;
        case ID_LOGS:ShellExecuteW(window,L"open",log_folder,NULL,NULL,SW_SHOWNORMAL);break;
        case ID_UPDATE:check_updates();break;
        }return 0;
    case WM_CTLCOLORSTATIC: {
        RECT r;GetWindowRect((HWND)l,&r);MapWindowPoints(NULL,h,(POINT *)&r,2);
        BOOL on_card=(r.top>=px(110) && r.top<px(620));
        SetTextColor((HDC)w,(HWND)l==status_text ? UI_ACCENT:UI_MUTED);
        if(GetWindowLongPtrW((HWND)l,GWLP_ID)==0 && r.top==px(36))SetTextColor((HDC)w,UI_TEXT);
        SetBkColor((HDC)w,on_card ? UI_CARD:UI_BG);SetDCBrushColor((HDC)w,on_card ? UI_CARD:UI_BG);
        return (LRESULT)GetStockObject(DC_BRUSH);
    }
    case WM_CTLCOLOREDIT:
        SetTextColor((HDC)w,UI_TEXT);SetBkColor((HDC)w,UI_INPUT);return (LRESULT)input_brush;
    case WM_CLOSE:
        hostname_cancel();save_settings();
        if(child) { closing=TRUE;stop_session();return 0; }
        DestroyWindow(h);return 0;
    case WM_DESTROY:hostname_detach();local_host_detach();public_probe_close();relay_close(&relay);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(h,message,w,l);
}
#ifndef FH6_LAUNCHER_PRODUCTION
static int worker_fixture(void)
{
    WCHAR name[128];if(!GetEnvironmentVariableW(L"FH6MP_STOP_EVENT",name,128))return 1;
    HANDLE event=OpenEventW(SYNCHRONIZE,FALSE,name);if(!event)return 1;
    puts("NETWORK_READY fixture=yes");puts("NETWORK_WAITING fixture=yes");fflush(NULL);
    Sleep(200);puts("SPAWN_READY verified=yes fixture=yes");fflush(NULL);
    DWORD result=WaitForSingleObject(event,300000);CloseHandle(event);
    if(result!=WAIT_OBJECT_0)return 2;
    puts("SPAWN_REMOVE_REQUESTED fixture=yes");fflush(NULL);Sleep(300);
    puts("SPAWN_RESULT mode=6 ready=yes removed=yes original_code=yes callback_original=yes allocation_released=yes survived_60s=yes fixture=yes");fflush(NULL);return 0;
}
#include "launcher_tests.h"
#else
/* Reject research requests before socket initialization, settings, window
 * messages, or helper dispatch. Parsing arguments avoids treating an executable
 * directory name as a fixture request. */
static BOOL production_arguments_allowed(const WCHAR *command)
{
    int count=0;WCHAR **arguments=CommandLineToArgvW(command,&count);
    if(!arguments || count<1) { if(arguments)LocalFree(arguments);return FALSE; }
    BOOL allowed=TRUE;
    for(int i=1;i<count;i++) {
        const WCHAR *argument=arguments[i];
        if(!wcsncmp(argument,L"--",2) && (wcsstr(argument,L"fixture") || !wcsncmp(argument,L"--self-test",11))) {
            allowed=FALSE;break;
        }
    }
    LocalFree(arguments);return allowed;
}
#endif
void entry(void)
{
    const WCHAR *command=GetCommandLineW();
    WCHAR preview[4]={0};local_preview=GetEnvironmentVariableW(L"FH6MP_LOCAL_PREVIEW",preview,4)==1 && preview[0]==L'1';
#ifdef FH6_LAUNCHER_PRODUCTION
    if(!production_arguments_allowed(command))ExitProcess(64);
#endif
    WSADATA data;if(WSAStartup(MAKEWORD(2,2),&data))ExitProcess(1);
    if(wcsstr(command,L"--yield-for-game")) {
        HWND existing=FindWindowW(L"FH6MultiplayerLauncher",wcsstr(command,L"--fixture-ui") ? L"Forza Multiplayer - UI test":launcher_title());DWORD_PTR yielded=0;
        BOOL sent=existing && SendMessageTimeoutW(existing,WM_APP+41,0,0,SMTO_ABORTIFHUNG,3000,&yielded);
        ExitProcess(sent && yielded ? 0:3);
    }
    if(wcsstr(command,L"--close-launcher")) {
        HWND existing=FindWindowW(L"FH6MultiplayerLauncher",wcsstr(command,L"--fixture-ui") ? L"Forza Multiplayer - UI test":launcher_title());
        /* WM_CLOSE follows the existing cooperative helper cleanup path. */
        ExitProcess(existing && PostMessageW(existing,WM_CLOSE,0,0) ? 0:2);
    }
    if(wcsstr(command,L"--activate")) {
        HWND existing=FindWindowW(L"FH6MultiplayerLauncher",wcsstr(command,L"--fixture-ui") ? L"Forza Multiplayer - UI test":launcher_title());
        if(!existing)ExitProcess(2);
        ShowWindow(existing,SW_RESTORE);BringWindowToTop(existing);SetForegroundWindow(existing);ExitProcess(0);
    }
#ifndef FH6_LAUNCHER_PRODUCTION
    if(wcsstr(command,L"--worker-fixture"))ExitProcess(worker_fixture());
    if(wcsstr(command,L"--self-test"))ExitProcess(launcher_self_test());
    fixture_mode=wcsstr(command,L"--fixture-ui")!=NULL;
#endif
    HANDLE singleton=CreateMutexW(NULL,FALSE,fixture_mode ? L"Local\\FH6MPLauncherFixture":local_preview ? L"Local\\FH6MPLauncherAccountPreview":L"Local\\FH6MPLauncher");
    if(GetLastError()==ERROR_ALREADY_EXISTS) {
        HWND existing=FindWindowW(L"FH6MultiplayerLauncher",launcher_title());
        if(existing) { ShowWindow(existing,SW_RESTORE);BringWindowToTop(existing);SetForegroundWindow(existing); }
        ExitProcess(0);
    }
    GetModuleFileNameW(NULL,directory,2048);WCHAR *slash=wcsrchr(directory,L'\\');if(!slash)ExitProcess(1);*slash=0;
    swprintf(config_path,2200,L"%ls\\launcher.ini",directory);swprintf(log_folder,2200,L"%ls\\logs",directory);
    GetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",config_path,2200);
    GetEnvironmentVariableW(L"FH6MP_LOG_PATH",log_folder,2200);
    CreateDirectoryW(log_folder,NULL);GetEnvironmentVariableW(L"FH6MP_GAME_REQUEST",game_request,2200);
    SetProcessDPIAware();HDC dc=GetDC(NULL);dpi=GetDeviceCaps(dc,LOGPIXELSY);ReleaseDC(NULL,dc);
    const WCHAR *face=game_request[0] ? L"DejaVu Sans":L"Segoe UI";
    font=CreateFontW(-px(16),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,face);
    title_font=CreateFontW(-px(30),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,face);
    small_font=CreateFontW(-px(13),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_SWISS,face);
    HBRUSH background=CreateSolidBrush(UI_BG);surface_brush=CreateSolidBrush(UI_CARD);input_brush=CreateSolidBrush(UI_INPUT);
    WNDCLASSW type={.lpfnWndProc=procedure,.hInstance=GetModuleHandleW(NULL),.lpszClassName=L"FH6MultiplayerLauncher",
        .hCursor=LoadCursorW(NULL,IDC_ARROW),.hIcon=LoadIconW(NULL,IDI_APPLICATION),.hbrBackground=background};
    RegisterClassW(&type);RECT rect={0,0,px(720),px(696)};AdjustWindowRectEx(&rect,WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,FALSE,0);
    window=CreateWindowExW(0,type.lpszClassName,launcher_title(),
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,NULL,NULL,type.hInstance,NULL);
    if(!window)ExitProcess(1);ShowWindow(window,wcsstr(command,L"--background") ? SW_SHOWNOACTIVATE:SW_SHOW);UpdateWindow(window);
    MSG message;while(GetMessageW(&message,NULL,0,0)>0)if(!IsDialogMessageW(window,&message)) { TranslateMessage(&message);DispatchMessageW(&message); }
    DeleteObject(font);DeleteObject(title_font);DeleteObject(small_font);DeleteObject(background);DeleteObject(surface_brush);DeleteObject(input_brush);CloseHandle(singleton);WSACleanup();ExitProcess(0);
}
