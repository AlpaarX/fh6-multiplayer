#pragma once
/* Launcher-only persistence and nonblocking discovery. No room keys are stored
 * in bookmarks or emitted by the public status query. */
static LauncherEndpoints favorite_servers,recent_servers;
static struct {
    SOCKET socket;
    ULONGLONG deadline;
    unsigned char nonce[16];
    LauncherEndpoint endpoint;
} public_probe={.socket=INVALID_SOCKET};
static int endpoint_current(LauncherEndpoint *endpoint)
{
    WCHAR number[16],*end=NULL;
    read_text(server,endpoint->address,LAUNCHER_ADDRESS_LIMIT);
    read_text(port,number,16);unsigned long n=wcstoul(number,&end,10);
    if(!number[0] || *end || n<1 || n>65535)return 0;
    endpoint->port=(unsigned short)n;return launcher_endpoint_valid(endpoint);
}
static void endpoint_list_load(const WCHAR *section,LauncherEndpoints *list)
{
    memset(list,0,sizeof(*list));
    for(unsigned i=0;i<LAUNCHER_SAVED_LIMIT;i++) {
        WCHAR key[24],number[16],*end=NULL;LauncherEndpoint endpoint={0};
        swprintf(key,24,L"address%u",i);GetPrivateProfileStringW(section,key,L"",endpoint.address,LAUNCHER_ADDRESS_LIMIT,config_path);
        swprintf(key,24,L"port%u",i);GetPrivateProfileStringW(section,key,L"",number,16,config_path);
        unsigned long n=wcstoul(number,&end,10);
        if(number[0] && !*end && n>0 && n<=65535) { endpoint.port=(unsigned short)n;launcher_endpoints_add(list,&endpoint,0); }
    }
}
static void endpoint_list_save(const WCHAR *section,const LauncherEndpoints *list)
{
    for(unsigned i=0;i<LAUNCHER_SAVED_LIMIT;i++) {
        WCHAR key[24],number[16];
        swprintf(key,24,L"address%u",i);WritePrivateProfileStringW(section,key,i<list->count ? list->items[i].address:NULL,config_path);
        swprintf(key,24,L"port%u",i);
        if(i<list->count) { swprintf(number,16,L"%u",list->items[i].port);WritePrivateProfileStringW(section,key,number,config_path); }
        else WritePrivateProfileStringW(section,key,NULL,config_path);
    }
}
static void public_probe_close(void)
{
    if(public_probe.socket!=INVALID_SOCKET)closesocket(public_probe.socket);
    public_probe.socket=INVALID_SOCKET;
}
static void public_status_start(void)
{
    LauncherEndpoint endpoint={0};public_probe_close();
    if(!endpoint_current(&endpoint)) { error(L"Enter a server IPv4 address or ASCII hostname and a port from 1 to 65535 before checking status.");return; }
    unsigned char request[SERVER_STATUS_REQUEST_SIZE];memcpy(request,"FH6STAT1",8);
    HCRYPTPROV provider=0;
    BOOL random=CryptAcquireContextW(&provider,NULL,NULL,PROV_RSA_FULL,CRYPT_VERIFYCONTEXT) && CryptGenRandom(provider,16,request+8);
    if(provider)CryptReleaseContext(provider,0);
    if(!random) { status(L"Status unavailable",L"Could not create the server query. Try again.");return; }
    SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);u_long nonblocking=1;
    struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons(endpoint.port)};
    char transport[64];
    if(!hostname_transport(&endpoint,transport,sizeof(transport)) || InetPtonA(AF_INET,transport,&address.sin_addr)!=1) {
        if(s!=INVALID_SOCKET)closesocket(s);status(L"Resolve server address first",L"Choose Status again to resolve the selected hostname.");return;
    }
    if(s==INVALID_SOCKET || ioctlsocket(s,FIONBIO,&nonblocking) ||
       connect(s,(const struct sockaddr *)&address,sizeof(address)) || send(s,(const char *)request,sizeof(request),0)!=sizeof(request)) {
        if(s!=INVALID_SOCKET)closesocket(s);
        status(L"Status unavailable",L"Could not send the server query. Check the address and port.");return;
    }
    public_probe.socket=s;public_probe.deadline=GetTickCount64()+1500;public_probe.endpoint=endpoint;
    memcpy(public_probe.nonce,request+8,16);
    status(L"Checking server",L"Waiting up to 1.5 seconds for public status. This does not connect to the game.");
}
static void public_status_tick(void)
{
    if(public_probe.socket==INVALID_SOCKET)return;
    LauncherEndpoint selected={0};
    if(child || !endpoint_current(&selected) || !launcher_endpoint_equal(&selected,&public_probe.endpoint)) { public_probe_close();return; }
    for(unsigned i=0;i<8;i++) {
        unsigned char response[SERVER_STATUS_LIMIT+1];
        int bytes=recv(public_probe.socket,(char *)response,sizeof(response),0);
        if(bytes==SOCKET_ERROR) {
            int error_code=WSAGetLastError();
            if(error_code==WSAEWOULDBLOCK)break;
            if(error_code==WSAEMSGSIZE)continue;
            public_probe_close();status(L"Status unavailable",L"The server did not answer this query. Legacy LAN hosts may not support public status.");return;
        }
        ServerStatus info;
        if(!server_status_read(response,(size_t)bytes,public_probe.nonce,&info))continue;
        WCHAR name[100],detail[256];
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,info.name,-1,name,100))continue;
        public_probe_close();
        if(info.protocol!=1 && info.protocol!=2) { status(L"Server version mismatch",L"This launcher does not support the server's advertised protocol. Check client/server versions.");return; }
        if(info.protocol==2)swprintf(detail,256,L"%ls — %u/%u players. Select Authenticated and use the owner's private player credentials.",name,info.players,info.capacity);
        else swprintf(detail,256,L"%ls — %u/%u players. Private access; select a different legacy slot on each PC.",name,info.players,info.capacity);
        status(L"Server available",detail);return;
    }
    if(GetTickCount64()>=public_probe.deadline) {
        public_probe_close();status(L"No status response",L"Check the address and port. Legacy LAN hosts may still accept connections without public status.");
    }
}
static void endpoint_select(const LauncherEndpoint *selected)
{
    LauncherEndpoint previous={0};BOOL same=endpoint_current(&previous) && launcher_endpoint_equal(&previous,selected);
    WCHAR number[16];swprintf(number,16,L"%u",selected->port);
    public_probe_close();SetWindowTextW(server,selected->address);SetWindowTextW(port,number);
    if(!same)SetWindowTextW(room,L"");
    save_settings();
    status(L"Server selected",same ? L"Choose Status to check availability, or Connect when parked in Solo.":
        L"Enter this server's room key under Room key, then connect. Saved servers contain addresses only.");
}
static void server_menu(void)
{
    enum { MENU_SAVE=1000,MENU_REMOVE,MENU_FAVORITE=1100,MENU_RECENT=1200 };
    HMENU menu=CreatePopupMenu(),favorites=CreatePopupMenu(),recent=CreatePopupMenu();
    if(!menu || !favorites || !recent) { if(menu)DestroyMenu(menu);if(favorites)DestroyMenu(favorites);if(recent)DestroyMenu(recent);return; }
    WCHAR label[100];
    for(unsigned i=0;i<favorite_servers.count;i++) {
        swprintf(label,100,L"%ls:%u",favorite_servers.items[i].address,favorite_servers.items[i].port);
        AppendMenuW(favorites,MF_STRING,MENU_FAVORITE+i,label);
    }
    for(unsigned i=0;i<recent_servers.count;i++) {
        swprintf(label,100,L"%ls:%u",recent_servers.items[i].address,recent_servers.items[i].port);
        AppendMenuW(recent,MF_STRING,MENU_RECENT+i,label);
    }
    if(!favorite_servers.count)AppendMenuW(favorites,MF_STRING|MF_GRAYED,0,L"No favorites yet");
    if(!recent_servers.count)AppendMenuW(recent,MF_STRING|MF_GRAYED,0,L"No recent servers yet");
    AppendMenuW(menu,MF_POPUP,(UINT_PTR)favorites,L"Favorites");AppendMenuW(menu,MF_POPUP,(UINT_PTR)recent,L"Recent servers");
    LauncherEndpoint selected={0};BOOL valid=endpoint_current(&selected);
    AppendMenuW(menu,MF_SEPARATOR,0,NULL);
    AppendMenuW(menu,MF_STRING|(valid ? 0:MF_GRAYED),MENU_SAVE,L"Save current address as favorite");
    AppendMenuW(menu,MF_STRING|(valid && launcher_endpoints_find(&favorite_servers,&selected)>=0 ? 0:MF_GRAYED),MENU_REMOVE,L"Remove current favorite");
    RECT anchor;GetWindowRect(saved_button,&anchor);
    UINT result=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,anchor.left,anchor.bottom,0,window,NULL);
    if(result>=MENU_FAVORITE && result<MENU_FAVORITE+favorite_servers.count)endpoint_select(&favorite_servers.items[result-MENU_FAVORITE]);
    else if(result>=MENU_RECENT && result<MENU_RECENT+recent_servers.count)endpoint_select(&recent_servers.items[result-MENU_RECENT]);
    else if(result==MENU_SAVE && valid) {
        if(launcher_endpoints_add(&favorite_servers,&selected,0)) { endpoint_list_save(L"favorites",&favorite_servers);status(L"Favorite saved",L"Use Servers to select it later. The address and port are saved without the room key."); }
        else status(L"Favorites full",L"Remove one of the eight saved favorites before adding another.");
    } else if(result==MENU_REMOVE && valid) { launcher_endpoints_remove(&favorite_servers,&selected);endpoint_list_save(L"favorites",&favorite_servers); }
    DestroyMenu(menu);
}
