#pragma once
#include "session/dedicated_control.h"
static DedicatedControlState dedicated_control;
static ULONGLONG dedicated_ack_sent;
static struct {
    uint64_t sequence,pending_token,pending_remote_stream;
    NetAux pending;BOOL waiting;ULONGLONG sent;unsigned attempts;
    struct { uint64_t stream,sequence; } seen[32];unsigned seen_at;
    ULONGLONG identity_sent,ping_sent,pong_seen,stats_seen;uint64_t announced_stream;uint32_t announced_peer;BOOL local_started,remote_announced,server_stopped;
} session_net;
static void session_send(NetAux *packet)
{
    if(net.authenticated && net.car.supported && net.car.enforced &&
       (packet->kind==AUX_SPEC_BEGIN || packet->kind==AUX_SPEC_CHUNK))return;
    memcpy(packet->magic,"FH6AUX01",8);memcpy(packet->room,net.room,16);
    packet->peer=net.peer;packet->stream=net.stream;
    net_send(packet,52+packet->bytes);
}
#include "customization/customization_network.h"
#include "session/server_spawn.h"
#include "world/world_network.h"
#include "world/skid_network.h"
/* Called only after the authenticated transport validates source, session,
 * sequence, length and HMAC. Never reached through a peer auxiliary packet. */
static void net_server_control_receive(const void *bytes,unsigned count)
{
    if(!net.authenticated || !net_server_live() || session_net.server_stopped)return;
    if(dedicated_control.epoch!=net.server_epoch || dedicated_control.local_stream!=net.stream)
        dedicated_control_bind(&dedicated_control,net.server_epoch,net.stream);
    int accepted=dedicated_control_receive(&dedicated_control,bytes,count);
    if(!accepted)return;
    if(accepted==2) {
        world_network_initialize();world_net.desired=dedicated_control.desired.flags;
        server_spawn_dedicated(&dedicated_control.desired);
        printf("DEDICATED_CONTROL revision=%llu flags=%u spawn=%u\n",dedicated_control.desired.revision,
            dedicated_control.desired.flags,dedicated_control.desired.spawn_enabled);fflush(NULL);
    }
    dedicated_ack_sent=0;
}
static void session_dedicated_tick(void)
{
    if(!net.authenticated || !net_server_live() || session_net.server_stopped ||
       !dedicated_control_bound(&dedicated_control,net.server_epoch,net.stream))return;
    ULONGLONG now=GetTickCount64();
    if(now-dedicated_ack_sent>=250) {
        DedicatedControlAck ack;
        if(dedicated_control_ack(&dedicated_control,&ack))net_send(&ack,sizeof(ack));
        dedicated_ack_sent=now;
    }
}
static void net_aux_receive(const NetAux *packet,int bytes)
{
    (void)bytes;
    if(packet->kind==AUX_SERVER_STOP && packet->peer==net.peer && packet->stream==net.stream) {
        if(!session_net.server_stopped)chat_ui_notice(L"[SERVER] Server stopped.",RGB(255,90,75));
        chat_ui.ping_valid=FALSE;chat_ui.remote_ping_valid=FALSE;
        session_net.server_stopped=TRUE;if(net.authenticated)InterlockedExchange(&stop_requested,1);
        puts("SESSION_EVENT server-stopped");fflush(NULL);return;
    }
    if(packet->kind==AUX_PONG && packet->peer==net.peer && packet->stream==net.stream) {
        uint64_t sent;memcpy(&sent,packet->data,8);ULONGLONG now=GetTickCount64();
        if(sent==session_net.ping_sent && now>=sent && now-sent<=10000) {
            EnterCriticalSection(&chat_ui.lock);chat_ui.ping=(uint32_t)(now-sent);chat_ui.ping_valid=TRUE;session_net.pong_seen=now;LeaveCriticalSection(&chat_ui.lock);
            if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE);
        }
        return;
    }
    if(!net.active || packet->peer!=net.remote_peer || packet->stream!=net.remote_stream)return;
    if(packet->kind==AUX_SKID) { skid_network_receive(packet);return; }
    if(packet->kind==AUX_WORLD_RULES || packet->kind==AUX_WORLD_RULES_ACK) { if(!net.authenticated)world_network_receive(packet);return; }
    if(packet->kind==AUX_SPAWN || packet->kind==AUX_SPAWN_ACK) { if(!net.authenticated)server_spawn_receive(packet);return; }
    if(packet->kind>=AUX_SPEC_BEGIN && packet->kind<=AUX_SPEC_ACK) { customization_receive(packet);return; }
    if(packet->kind==AUX_IDENTITY) {
        chat_ui_identity(net.peer,packet->peer,packet->data,packet->bytes,TRUE);
        if(!session_net.remote_announced) {
            WCHAR notice[160];swprintf(notice,160,L"[CONNECTION] %ls (%u) has connected!",chat_ui.remote_name,packet->peer);
            chat_ui_notice(notice,RGB(100,235,110));session_net.remote_announced=TRUE;
        }
        return;
    }
    if(packet->kind==AUX_STATS) {
        uint32_t ping;memcpy(&ping,packet->data,4);
        if(ping<=10000) { EnterCriticalSection(&chat_ui.lock);chat_ui.remote_ping=ping;chat_ui.remote_ping_valid=TRUE;session_net.stats_seen=GetTickCount64();LeaveCriticalSection(&chat_ui.lock);if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE); }return;
    }
    if(packet->kind==AUX_CHAT_ACK) {
        ChatAck ack;memcpy(&ack,packet->data,sizeof(ack));
        if(session_net.waiting && ack.peer==net.peer && ack.stream==net.stream && ack.sequence==session_net.pending.sequence) {
            chat_ui_delivery(session_net.pending_token,TRUE);session_net.waiting=FALSE;
            printf("CHAT_DELIVERED sequence=%llu\n",ack.sequence);fflush(NULL);
        }
    } else if(packet->kind==AUX_CHAT) {
        NetAux response={.kind=AUX_CHAT_ACK,.sequence=++session_net.sequence,.bytes=sizeof(ChatAck)};
        ChatAck ack={packet->peer,packet->stream,packet->sequence};memcpy(response.data,&ack,sizeof(ack));session_send(&response);
        for(unsigned i=0;i<32;i++)if(session_net.seen[i].stream==packet->stream && session_net.seen[i].sequence==packet->sequence)return;
        unsigned at=session_net.seen_at++%32;session_net.seen[at].stream=packet->stream;session_net.seen[at].sequence=packet->sequence;
        chat_ui_received(packet->peer,packet->data,packet->bytes);
        printf("CHAT_RECEIVED peer=%u sequence=%llu bytes=%u\n",packet->peer,packet->sequence,packet->bytes);fflush(NULL);
    }
}
/* IsGamePaused's native evaluator (471f0a0) reads app->manager->38.
 * Observe that byte; no calls or writes into the game are needed. */
static BOOL session_game_paused(HANDLE process,ULONG_PTR base)
{
    static const unsigned char getter[]={0x48,0x8b,0x81,0xd0,0x01,0,0,0xc3};
    static const unsigned char flag_read[]={0x0f,0xb6,0x58,0x38};
    ULONG_PTR app=0,manager=0,simulation=0,vt=0;unsigned char paused=1;
    return !equal_memory(process,base+0xebc210,getter,sizeof(getter)) ||
        !equal_memory(process,base+0x471f0ca,flag_read,sizeof(flag_read)) ||
        !read_pointer(process,base+0xa82a8c0,&app) || !read_pointer(process,app+0x1d0,&manager) ||
        !read_pointer(process,manager+0x20,&simulation) || !read_pointer(process,simulation,&vt) ||
        vt!=base+0x64b0cf0 || !read_exact(process,manager+0x38,&paused,1) || paused!=0;
}
static void net_aux_tick(HANDLE process,const Player *player)
{
    chat_ui.paused=session_game_paused(process,player->base);
    customization_tick(process,player);
    server_spawn_tick();
    world_network_tick(process,player);
    session_dedicated_tick();
    skid_network_tick(process,player);
    ULONGLONG now=GetTickCount64();
    if(!session_net.local_started) {
        chat_ui_identity(net.peer,0,NULL,0,FALSE);
        char host[4];BOOL hosting=!net.authenticated && GetEnvironmentVariableA("FH6MP_IS_HOST",host,4) && host[0]=='1';
        chat_ui_notice(hosting ? L"[SERVER] Server started.":L"[SERVER] Connected to server.",RGB(255,225,70));
        printf("SESSION_EVENT %s peer=%u\n",hosting ? "server-started":"connected",net.peer);fflush(NULL);session_net.local_started=TRUE;
    }
    if(session_net.announced_stream && (!net.active || session_net.announced_stream!=net.remote_stream)) {
        WCHAR notice[160];swprintf(notice,160,L"[CONNECTION] %ls (%u) has disconnected.",chat_ui.remote_name[0] ? chat_ui.remote_name:L"Player",session_net.announced_peer);
        chat_ui_notice(notice,RGB(255,90,75));
        if(!net.authenticated && session_net.announced_peer==1)chat_ui_notice(L"[SERVER] Host disconnected or server stopped.",RGB(255,225,70));
        chat_ui_identity(net.peer,0,NULL,0,FALSE);session_net.announced_stream=0;session_net.remote_announced=FALSE;
    }
    if(net.active && !session_net.announced_stream) {
        session_net.server_stopped=FALSE;session_net.announced_stream=net.remote_stream;session_net.announced_peer=net.remote_peer;
        chat_ui_identity(net.peer,net.remote_peer,NULL,0,TRUE);session_net.identity_sent=0;
    }
    if(chat_ui.ping_valid && now-session_net.pong_seen>3000) { chat_ui.ping_valid=FALSE;if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE); }
    if(chat_ui.remote_ping_valid && now-session_net.stats_seen>3000) { chat_ui.remote_ping_valid=FALSE;if(chat_ui.window)InvalidateRect(chat_ui.window,NULL,FALSE); }
    if(net.local_available && now-session_net.identity_sent>=1000) {
        NetAux identity={.kind=AUX_IDENTITY,.sequence=++session_net.sequence};
        identity.bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,chat_ui.local_name,-1,(char *)identity.data,97,NULL,NULL);
        if(identity.bytes>1) { --identity.bytes;session_send(&identity); }
        if(chat_ui.ping_valid) {
            NetAux stats={.kind=AUX_STATS,.sequence=++session_net.sequence,.bytes=4};memcpy(stats.data,&chat_ui.ping,4);session_send(&stats);
        }
        session_net.identity_sent=now;
    }
    if(net.local_available && now-session_net.ping_sent>=1000) {
        NetAux ping={.kind=AUX_PING,.sequence=++session_net.sequence,.bytes=8};session_net.ping_sent=now;memcpy(ping.data,&session_net.ping_sent,8);session_send(&ping);
    }
    chat_ui.enabled=net.local_available;
    if(session_net.waiting && (!net.active || net.remote_stream!=session_net.pending_remote_stream)) {
        chat_ui_delivery(session_net.pending_token,FALSE);session_net.waiting=FALSE;
    }
    if(!session_net.waiting) {
        char text[CHAT_MAX+1];uint64_t token;
        if(chat_ui_dequeue(text,&token)) {
            if(world_network_command(text) || server_spawn_command(process,player,text))chat_ui_delivery(token,TRUE);
            else if(!net.active)chat_ui_delivery(token,FALSE);
            else {
                session_net.pending=(NetAux){.kind=AUX_CHAT,.sequence=++session_net.sequence,.bytes=(uint32_t)strlen(text)};
                memcpy(session_net.pending.data,text,session_net.pending.bytes);session_net.pending_token=token;
                session_net.pending_remote_stream=net.remote_stream;session_net.waiting=TRUE;session_net.sent=0;session_net.attempts=0;
            }
        }
    }
    if(session_net.waiting && GetTickCount64()-session_net.sent>=250) {
        if(session_net.attempts>=12) { chat_ui_delivery(session_net.pending_token,FALSE);session_net.waiting=FALSE; }
        else { session_send(&session_net.pending);session_net.sent=GetTickCount64();++session_net.attempts; }
    }
}
