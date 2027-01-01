#pragma once
static struct {
    BOOL initialized,host;
    WCHAR config[2200];
    uint32_t desired,local_status,local_actual;
    uint64_t revision,peer_stream;
    uint32_t peer_status;
    ULONGLONG sent,ack_sent;
    WorldPolicy policy;
} world_net;

static void world_network_initialize(void)
{
    if(world_net.initialized)return;
    world_net.initialized=TRUE;world_net.revision=1;world_net.local_status=WORLD_PENDING;
    char host[4];world_net.host=!net.authenticated && net.peer==1 && GetEnvironmentVariableA("FH6MP_IS_HOST",host,4) && host[0]=='1';
    GetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",world_net.config,2200);
    if(world_net.host && world_net.config[0] && GetPrivateProfileIntW(L"server",L"disable_npcs",0,world_net.config))
        world_net.desired=WORLD_DISABLE_AI;
}
static void world_network_ack(void)
{
    if(!world_net.policy.received || !net.active)return;
    NetAux packet={.kind=AUX_WORLD_RULES_ACK,.sequence=++session_net.sequence,.bytes=sizeof(WorldRulesAck)};
    WorldRulesAck ack=world_policy_ack(&world_net.policy);
    memcpy(packet.data,&ack,sizeof(ack));session_send(&packet);world_net.ack_sent=GetTickCount64();
}
static void world_network_receive(const NetAux *packet)
{
    if(net.authenticated)return;
    world_network_initialize();
    if(packet->kind==AUX_WORLD_RULES && !world_net.host && packet->peer==1) {
        WorldRules rules;memcpy(&rules,packet->data,sizeof(rules));
        if(!world_rules_valid(&rules) || rules.recipient_stream!=net.stream)return;
        if(world_net.policy.host_stream!=packet->stream)
            world_policy_bind(&world_net.policy,packet->stream,net.stream);
        if(world_policy_receive(&world_net.policy,packet->stream,&rules)) {
            world_net.desired=world_net.policy.desired_flags;world_network_ack();
        }
    } else if(packet->kind==AUX_WORLD_RULES_ACK && world_net.host) {
        WorldRulesAck ack;memcpy(&ack,packet->data,sizeof(ack));
        if(ack.host_stream!=net.stream || ack.revision!=world_net.revision || ack.flags!=world_net.desired)return;
        if(world_net.peer_status!=ack.status && ack.status==WORLD_APPLIED)
            chat_ui_notice(world_net.desired ? L"[WORLD] AI disabled on the joining player's PC.":L"[WORLD] AI spawning restored on the joining player's PC.",RGB(255,225,70));
        if(world_net.peer_status!=ack.status && ack.status>=WORLD_UNSUPPORTED)
            chat_ui_notice(L"[WORLD] Joining player's PC could not apply the AI setting. Check its client version and log.",RGB(255,90,75));
        world_net.peer_status=ack.status;
    }
}
static BOOL world_network_command(const char *text)
{
    if(strncmp(text,"/npcs",5) || (text[5] && text[5]!=' '))return FALSE;
    world_network_initialize();
    if(!strcmp(text,"/npcs status")) {
        WCHAR notice[200];
        const WCHAR *local=world_net.local_status==WORLD_APPLIED ? L"applied":world_net.local_status==WORLD_PENDING ? L"pending":L"failed";
        if(world_net.host)
            swprintf(notice,200,L"[WORLD] AI: %ls. This PC: %ls. Joining player: %ls.",
                world_net.desired ? L"disabled":L"enabled",local,
                !net.active ? L"not connected":world_net.peer_status==WORLD_APPLIED ? L"applied":world_net.peer_status==WORLD_PENDING ? L"pending":L"failed");
        else swprintf(notice,200,net.authenticated ? L"[WORLD] Server AI setting: %ls. This PC: %ls.":L"[WORLD] Host AI setting: %ls. This PC: %ls.",world_net.desired ? L"disabled":L"enabled",local);
        chat_ui_notice(notice,RGB(255,225,70));return TRUE;
    }
    if(strcmp(text,"/npcs off") && strcmp(text,"/npcs on")) {
        chat_ui_notice(L"[WORLD] Host commands: /npcs off, /npcs on, /npcs status.",RGB(255,225,70));return TRUE;
    }
    if(!world_net.host) { chat_ui_notice(L"[WORLD] Only the server host can change AI spawning.",RGB(255,90,75));return TRUE; }
    if(!world_net.config[0] || !WritePrivateProfileStringW(L"server",L"disable_npcs",
        !strcmp(text,"/npcs off") ? L"1":L"0",world_net.config)) {
        chat_ui_notice(L"[WORLD] Could not save the server AI setting.",RGB(255,90,75));return TRUE;
    }
    uint32_t flags=!strcmp(text,"/npcs off") ? WORLD_DISABLE_AI:0;
    if(flags!=world_net.desired) {
        world_net.desired=flags;++world_net.revision;world_net.peer_status=WORLD_PENDING;world_net.sent=0;
    }
    chat_ui_notice(flags ? L"[WORLD] Disabling traffic and Drivatars; waiting for native confirmation.":L"[WORLD] Restoring normal AI spawning.",RGB(255,225,70));
    return TRUE;
}
static void world_network_tick(HANDLE process,const Player *player)
{
    world_network_initialize();
    if(session_net.server_stopped && !world_net.host) {
        world_policy_bind(&world_net.policy,0,net.stream);world_net.desired=0;
    }
    if(!net.authenticated && !world_net.host && world_net.policy.received &&
       (!net.active || net.remote_peer!=1 || net.remote_stream!=world_net.policy.host_stream)) {
        world_policy_bind(&world_net.policy,0,net.stream);world_net.desired=0;
    }
    if(net.authenticated) {
        BOOL live=net_server_live() && !session_net.server_stopped &&
            dedicated_control_bound(&dedicated_control,net.server_epoch,net.stream);
        world_net.desired=live ? dedicated_control.desired.flags:0;
    }
    uint32_t desired=session_net.server_stopped ? 0:world_net.desired;
    uint32_t actual=0,status=world_control_update(process,player,desired,&actual);
    if(status!=world_net.local_status || actual!=world_net.local_actual) {
        if(status==WORLD_APPLIED)
            chat_ui_notice(actual ? L"[WORLD] Traffic and Drivatars are disabled on this PC.":L"[WORLD] Normal AI spawning is restored on this PC.",RGB(255,225,70));
        else if(status>=WORLD_UNSUPPORTED)
            chat_ui_notice(L"[WORLD] Native AI setting could not be confirmed. Check the client log.",RGB(255,90,75));
        printf("WORLD_POLICY_LOCAL flags=%u status=%u\n",actual,status);fflush(NULL);
    }
    world_net.local_status=status;world_net.local_actual=actual;
    if(net.authenticated) {
        if(net_server_live() && !session_net.server_stopped &&
           dedicated_control_bound(&dedicated_control,net.server_epoch,net.stream))
            dedicated_control_world_complete(&dedicated_control,dedicated_control.desired.revision,actual,status);
        return;
    }
    if(!world_net.host && world_net.policy.received) {
        if(status>=WORLD_APPLIED)world_policy_complete(&world_net.policy,world_net.policy.revision,actual,status);
        else world_net.policy.status=WORLD_PENDING;
        if(GetTickCount64()-world_net.ack_sent>=250)world_network_ack();
    }
    if(world_net.host && net.active && !session_net.server_stopped) {
        if(world_net.peer_stream!=net.remote_stream) {
            world_net.peer_stream=net.remote_stream;world_net.peer_status=WORLD_PENDING;world_net.sent=0;
        }
        if(GetTickCount64()-world_net.sent>=250) {
            NetAux packet={.kind=AUX_WORLD_RULES,.sequence=++session_net.sequence,.bytes=sizeof(WorldRules)};
            WorldRules rules={WORLD_RULES_VERSION,desired,world_net.revision,net.remote_stream};
            memcpy(packet.data,&rules,sizeof(rules));session_send(&packet);world_net.sent=GetTickCount64();
        }
    }
}
