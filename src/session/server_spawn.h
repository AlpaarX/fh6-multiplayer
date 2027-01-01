/* Host-only join spawn. Transport contains coordinates, never native pointers. */
#pragma once
static struct {
    BOOL initialized,host,valid,offering,received,applied,dedicated;
    WCHAR config[2200];NetSpawn point,target,offer_point;
    uint64_t offered_stream,offer_sequence,received_sequence,received_host;
    ULONGLONG sent,native_retry;
} server_spawn;
static void server_spawn_initialize(void)
{
    if(server_spawn.initialized)return;server_spawn.initialized=TRUE;
    char host[4];server_spawn.host=!net.authenticated && net.peer==1 && GetEnvironmentVariableA("FH6MP_IS_HOST",host,4) && host[0]=='1';
    if(!server_spawn.host || !GetEnvironmentVariableW(L"FH6MP_CONFIG_PATH",server_spawn.config,2200))return;
    WCHAR wide[768];char text[768];
    GetPrivateProfileStringW(L"server_spawn",L"pose",L"",wide,768,server_spawn.config);
    if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,text,768,NULL,NULL))return;
    NetSpawn point={.recipient_stream=1};float *p=point.position,*b=point.basis;
    int end=0,n=sscanf(text,"%f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %n",p,p+1,p+2,b,b+1,b+2,b+3,b+4,b+5,b+6,b+7,b+8,b+9,b+10,b+11,&end);
    if(n==15 && !text[end] && spawn_wire_valid(&point)) { server_spawn.point=point;server_spawn.valid=TRUE; }
}
static void server_spawn_dedicated(const DedicatedControl *state)
{
    server_spawn_initialize();server_spawn.dedicated=TRUE;server_spawn.host=FALSE;
    server_spawn.received=state->spawn_enabled!=0;server_spawn.applied=FALSE;
    server_spawn.received_host=state->epoch;server_spawn.received_sequence=state->revision;
    server_spawn.native_retry=0;server_spawn.target.recipient_stream=state->recipient_stream;
    memcpy(server_spawn.target.position,state->position,sizeof(state->position));
    memcpy(server_spawn.target.basis,state->basis,sizeof(state->basis));
    if(server_spawn.received)chat_ui_notice(L"[SPAWN] Server spawn queued until your car and native session are ready.",RGB(255,225,70));
}
static BOOL server_spawn_command(HANDLE process,const Player *player,const char *text)
{
    if(text[0]!='/')return FALSE;
    if(strcmp(text,"/setspawn")) { chat_ui_notice(L"[COMMAND] Use /setspawn, /npcs off, /npcs on, or /npcs status.",RGB(255,90,75));return TRUE; }
    if(!server_spawn.host) { chat_ui_notice(L"[SPAWN] Only the server host can use /setspawn.",RGB(255,90,75));return TRUE; }
    if(!server_spawn.config[0]) { chat_ui_notice(L"[SPAWN] Server settings path is unavailable.",RGB(255,90,75));return TRUE; }
    Player current;NetPose pose={0};
    if(!find_player(process,player->base,&current) || !net_local(process,&current,&pose,NULL,NULL) ||
       current.velocity[0]*current.velocity[0]+current.velocity[1]*current.velocity[1]+current.velocity[2]*current.velocity[2]>.25f) {
        chat_ui_notice(L"[SPAWN] Park your car before setting the join spawn.",RGB(255,90,75));return TRUE;
    }
    NetSpawn point={.recipient_stream=1};memcpy(point.position,pose.position,12);memcpy(point.basis,pose.basis,48);
    if(!spawn_wire_valid(&point)) { chat_ui_notice(L"[SPAWN] Position or heading is unavailable.",RGB(255,90,75));return TRUE; }
    const float *p=point.position,*b=point.basis;WCHAR value[768];
    swprintf(value,768,L"%.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g %.9g",p[0],p[1],p[2],b[0],b[1],b[2],b[3],b[4],b[5],b[6],b[7],b[8],b[9],b[10],b[11]);
    if(!WritePrivateProfileStringW(L"server_spawn",L"pose",value,server_spawn.config)) {
        chat_ui_notice(L"[SPAWN] Could not save the spawn point.",RGB(255,90,75));return TRUE;
    }
    server_spawn.point=point;server_spawn.valid=TRUE;
    chat_ui_notice(L"[SPAWN] Join spawn saved. It applies to the next player connection.",RGB(255,225,70));
    printf("SERVER_SPAWN saved=yes position=(%.3f,%.3f,%.3f) current_peer_moved=no\n",p[0],p[1],p[2]);fflush(NULL);return TRUE;
}
static void server_spawn_dedicated_status(uint32_t status)
{
    if(net.authenticated && net_server_live() &&
       dedicated_control_bound(&dedicated_control,net.server_epoch,net.stream) &&
       server_spawn.received_host==net.server_epoch)
        dedicated_control_spawn_complete(&dedicated_control,server_spawn.received_sequence,status);
    dedicated_ack_sent=0;
}
static void server_spawn_ack(void)
{
    if(server_spawn.dedicated) {
        server_spawn_dedicated_status(1);return;
    }
    NetAux ack={.kind=AUX_SPAWN_ACK,.sequence=++session_net.sequence,.bytes=sizeof(ChatAck)};
    ChatAck data={1,server_spawn.received_host,server_spawn.received_sequence};memcpy(ack.data,&data,sizeof(data));session_send(&ack);
}
static void server_spawn_receive(const NetAux *packet)
{
    if(net.authenticated)return;
    if(packet->kind==AUX_SPAWN_ACK && server_spawn.host && server_spawn.offering) {
        ChatAck ack;memcpy(&ack,packet->data,sizeof(ack));
        if(ack.peer==net.peer && ack.stream==net.stream && ack.sequence==server_spawn.offer_sequence) {
            server_spawn.offering=FALSE;chat_ui_notice(L"[SPAWN] Joining player reached the server spawn.",RGB(255,225,70));
        }
    } else if(packet->kind==AUX_SPAWN && !server_spawn.host && packet->peer==1) {
        NetSpawn spawn;memcpy(&spawn,packet->data,sizeof(spawn));
        if(spawn.recipient_stream!=net.stream || !spawn_wire_valid(&spawn))return;
        if(server_spawn.received && server_spawn.received_host==packet->stream) {
            if(server_spawn.applied && server_spawn.received_sequence==packet->sequence)server_spawn_ack();return;
        }
        server_spawn.target=spawn;server_spawn.received=TRUE;server_spawn.applied=FALSE;
        server_spawn.received_host=packet->stream;server_spawn.received_sequence=packet->sequence;
        chat_ui_notice(L"[SPAWN] Server spawn queued until your car is ready in free roam.",RGB(255,225,70));
    }
}
static void server_spawn_tick(void)
{
    server_spawn_initialize();
    if(net.authenticated) {
        if(!net_server_live() || session_net.server_stopped)server_spawn.received=FALSE;
        return;
    }
    if(server_spawn.host) {
        if(!net.active) { server_spawn.offering=FALSE;server_spawn.offered_stream=0;return; }
        if(server_spawn.offered_stream!=net.remote_stream) {
            server_spawn.offered_stream=net.remote_stream;
            server_spawn.offering=server_spawn.valid;server_spawn.offer_point=server_spawn.point;
            server_spawn.offer_sequence=++session_net.sequence;server_spawn.sent=0;
        }
        if(server_spawn.offering && GetTickCount64()-server_spawn.sent>=500) {
            NetAux offer={.kind=AUX_SPAWN,.sequence=server_spawn.offer_sequence,.bytes=sizeof(NetSpawn)};
            NetSpawn point=server_spawn.offer_point;point.recipient_stream=net.remote_stream;
            memcpy(offer.data,&point,sizeof(point));session_send(&offer);server_spawn.sent=GetTickCount64();
        }
    }
}
