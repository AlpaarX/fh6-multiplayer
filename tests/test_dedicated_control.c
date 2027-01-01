/* Actual codec/state and native-policy/spawn glue with deterministic I/O seams. */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "session/dedicated_control.h"
typedef int BOOL;
typedef void *HANDLE;
typedef wchar_t WCHAR;
typedef uint64_t ULONGLONG,ULONG_PTR;
#define TRUE 1
#define FALSE 0
#define CP_UTF8 65001
#define WC_ERR_INVALID_CHARS 128
#define RGB(r,g,b) ((unsigned)(r)|(unsigned)(g)<<8|(unsigned)(b)<<16)
typedef struct { uint64_t base,owner,physics;float velocity[3]; } Player;
static struct { BOOL authenticated,active;uint32_t peer,remote_peer;uint64_t stream,remote_stream,server_epoch; } net;
static struct { BOOL server_stopped;uint64_t sequence; } session_net;
static DedicatedControlState dedicated_control;
static ULONGLONG dedicated_ack_sent;
static BOOL server_live;
static uint32_t native_status,native_actual,requested_flags;
static unsigned sent_packets,notices;
static ULONGLONG GetTickCount64(void) { return 10000; }
static BOOL net_server_live(void) { return server_live; }
static unsigned GetEnvironmentVariableA(const char *name,char *out,unsigned count)
{ (void)name;(void)out;(void)count;return 0; }
static unsigned GetEnvironmentVariableW(const WCHAR *name,WCHAR *out,unsigned count)
{ (void)name;if(count)out[0]=0;return 0; }
static unsigned GetPrivateProfileStringW(const WCHAR *a,const WCHAR *b,const WCHAR *c,WCHAR *out,unsigned count,const WCHAR *d)
{ (void)a;(void)b;(void)c;(void)d;if(count)out[0]=0;return 0; }
static int GetPrivateProfileIntW(const WCHAR *a,const WCHAR *b,int fallback,const WCHAR *c)
{ (void)a;(void)b;(void)c;return fallback; }
static BOOL WritePrivateProfileStringW(const WCHAR *a,const WCHAR *b,const WCHAR *c,const WCHAR *d)
{ (void)a;(void)b;(void)c;(void)d;return FALSE; }
static int WideCharToMultiByte(unsigned a,unsigned b,const WCHAR *c,int d,char *out,int capacity,void *e,void *f)
{ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;if(capacity)out[0]=0;return 0; }
static void chat_ui_notice(const WCHAR *text,unsigned color) { (void)text;(void)color;++notices; }
static void session_send(NetAux *packet) { (void)packet;++sent_packets; }
static BOOL find_player(HANDLE p,uint64_t base,Player *out) { (void)p;(void)base;(void)out;return FALSE; }
static BOOL net_local(HANDLE p,const Player *player,NetPose *pose,void *engine,void *wheels)
{ (void)p;(void)player;(void)pose;(void)engine;(void)wheels;return FALSE; }
static uint32_t world_control_update(HANDLE process,const Player *player,uint32_t flags,uint32_t *actual)
{ (void)process;(void)player;requested_flags=flags;*actual=native_actual;return native_status; }
#include "session/server_spawn.h"
#include "world/world_network.h"
static DedicatedControl control(uint64_t revision,uint32_t flags,uint32_t spawn)
{
    DedicatedControl value={.epoch=100,.revision=revision,.recipient_stream=200,.flags=flags,.spawn_enabled=spawn};
    memcpy(value.magic,"FH6CTL02",8);value.position[1]=100;value.basis[0]=value.basis[5]=value.basis[10]=1;return value;
}
static void test_codec(void)
{
    DedicatedControlState state;dedicated_control_bind(&state,100,200);
    DedicatedControl packet=control(10,1,1),bad=packet,out;
    assert(dedicated_control_receive(&state,&packet,sizeof(packet))==2);
    assert(dedicated_control_receive(&state,&packet,sizeof(packet))==1);
    assert(!dedicated_control_decode(&packet,sizeof(packet)-1,&out));
    assert(!dedicated_control_decode(&packet,sizeof(packet)+1,&out));
    bad.flags=0;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.revision=9;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.epoch=101;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.recipient_stream=201;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.revision=0;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.flags=2;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.spawn_enabled=2;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.position[0]=NAN;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.basis[0]=-1;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.position[1]=-1000;assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    bad=packet;bad.magic[7]='3';assert(!dedicated_control_receive(&state,&bad,sizeof(bad)));
    DedicatedControlAck ack;
    assert(dedicated_control_ack(&state,&ack) && ack.world_status==WORLD_PENDING && ack.spawn_status==0);
    assert(!dedicated_control_world_complete(&state,9,1,WORLD_APPLIED));
    assert(!dedicated_control_world_complete(&state,10,0,WORLD_APPLIED));
    assert(!dedicated_control_world_complete(&state,10,1,4));
    assert(dedicated_control_world_complete(&state,10,0,WORLD_PENDING));
    assert(dedicated_control_world_complete(&state,10,1,WORLD_APPLIED));
    assert(!dedicated_control_spawn_complete(&state,9,1));
    assert(dedicated_control_spawn_complete(&state,10,1));
    assert(!dedicated_control_spawn_complete(&state,10,0));
    assert(dedicated_control_receive(&state,&packet,sizeof(packet))==1 && state.spawn_status==1);
    assert(dedicated_control_ack(&state,&ack) && !memcmp(ack.magic,"FH6ACK02",8) && ack.epoch==100 &&
        ack.revision==10 && ack.recipient_stream==200 && ack.world_status==1 && ack.actual_flags==1 && ack.spawn_status==1);
    packet.revision=11;packet.spawn_enabled=0;assert(dedicated_control_receive(&state,&packet,sizeof(packet))==2);
    assert(state.spawn_status==0 && state.world_status==0 && !dedicated_control_spawn_complete(&state,11,1));
    assert(dedicated_control_world_complete(&state,11,0,WORLD_UNSUPPORTED));
    assert(dedicated_control_ack(&state,&ack) && ack.world_status==WORLD_UNSUPPORTED && ack.spawn_status==0);
    dedicated_control_bind(&state,101,201);
    assert(!dedicated_control_ack(&state,&ack));assert(!dedicated_control_receive(&state,&packet,sizeof(packet)));
    packet.epoch=101;packet.recipient_stream=201;packet.revision=1;
    assert(dedicated_control_receive(&state,&packet,sizeof(packet))==2);
}
static void test_dedicated_glue(unsigned peer)
{
    memset(&net,0,sizeof(net));memset(&session_net,0,sizeof(session_net));
    memset(&world_net,0,sizeof(world_net));memset(&server_spawn,0,sizeof(server_spawn));
    net.authenticated=TRUE;net.peer=peer;net.stream=200;net.server_epoch=100;server_live=TRUE;sent_packets=0;
    dedicated_control_bind(&dedicated_control,100,200);DedicatedControl packet=control(1,1,1);
    assert(dedicated_control_receive(&dedicated_control,&packet,sizeof(packet))==2);
    server_spawn_dedicated(&packet);assert(server_spawn.dedicated && !server_spawn.host && server_spawn.received && !server_spawn.applied);
    assert(server_spawn.received_host==100 && server_spawn.received_sequence==1 && server_spawn.target.recipient_stream==200);
    Player player={0};native_status=WORLD_PENDING;native_actual=0;
    world_network_tick(NULL,&player);assert(requested_flags==1 && !world_net.host && dedicated_control.world_status==0 && !net.active);
    server_spawn_tick();assert(server_spawn.received && dedicated_control.spawn_status==0);
    native_status=WORLD_APPLIED;native_actual=1;world_network_tick(NULL,&player);
    assert(requested_flags==1 && dedicated_control.world_status==1 && dedicated_control.actual_flags==1);
    /* A remote client cannot supply an authenticated server's policy or spawn. */
    NetAux forged={.kind=AUX_WORLD_RULES,.peer=1,.stream=999};WorldRules rules={1,0,99,200};
    memcpy(forged.data,&rules,sizeof(rules));world_network_receive(&forged);assert(world_net.desired==1);
    forged.kind=AUX_SPAWN;server_spawn_receive(&forged);assert(server_spawn.received_host==100);
    assert(world_network_command("/npcs on") && world_net.desired==1);
    assert(server_spawn_command(NULL,&player,"/setspawn") && server_spawn.received_host==100);
    /* Peer enters and leaves: server ownership and queued spawn remain. */
    net.active=TRUE;net.remote_peer=peer==1 ? 2:1;net.remote_stream=777;world_network_tick(NULL,&player);
    net.active=FALSE;world_network_tick(NULL,&player);server_spawn_tick();assert(requested_flags==1 && server_spawn.received);
    assert(!sent_packets);
    /* Native completion is the only path that acknowledges placement. */
    dedicated_ack_sent=999;server_spawn.applied=TRUE;server_spawn_ack();
    assert(dedicated_control.spawn_status==1 && !sent_packets && dedicated_ack_sent==0 && notices>0);
    packet.revision=2;assert(dedicated_control_receive(&dedicated_control,&packet,sizeof(packet))==2);
    server_spawn_dedicated(&packet);server_spawn_dedicated_status(3);
    assert(dedicated_control.spawn_status==3);
    server_spawn_ack();assert(dedicated_control.spawn_status==3);
    assert(dedicated_control_receive(&dedicated_control,&packet,sizeof(packet))==1 && dedicated_control.spawn_status==3);
    server_live=FALSE;native_actual=0;world_network_tick(NULL,&player);server_spawn_tick();
    assert(requested_flags==0 && !server_spawn.received);
    server_live=TRUE;session_net.server_stopped=TRUE;world_network_tick(NULL,&player);
    assert(requested_flags==0);
    session_net.server_stopped=FALSE;net.server_epoch=101;world_network_tick(NULL,&player);
    assert(requested_flags==0 && !dedicated_control_bound(&dedicated_control,101,200));
}
int main(void)
{
    test_codec();test_dedicated_glue(1);test_dedicated_glue(2);
    puts("DEDICATED_CONTROL_CODEC_REVISION_NATIVE_STATUS_AND_SERVER_OWNERSHIP=PASS");return 0;
}
/* Host shared-library seam for byte parity against the actual Python server. */
int dedicated_control_roundtrip(uint64_t epoch,uint64_t stream,const void *bytes,unsigned count,void *out)
{
    DedicatedControlState state;dedicated_control_bind(&state,epoch,stream);
    int accepted=dedicated_control_receive(&state,bytes,count);DedicatedControlAck ack;
    if(accepted && dedicated_control_ack(&state,&ack))memcpy(out,&ack,sizeof(ack));
    return accepted;
}
