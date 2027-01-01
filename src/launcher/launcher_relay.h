#pragma once
#include "motion/pose_wire.h"
#include "session/session_wire.h"
typedef struct { BOOL used; struct sockaddr_in address; NetPose pose; NetEngine engine; NetWheels wheels; uint64_t sampled_us; ULONGLONG seen,auxiliary_window;unsigned auxiliary_count; } RelayPeer;
typedef struct { SOCKET socket; unsigned char room[16]; RelayPeer peers[2]; } LauncherRelay;
static BOOL relay_address_equal(const struct sockaddr_in *a,const struct sockaddr_in *b)
{ return a->sin_family==b->sin_family && a->sin_port==b->sin_port && a->sin_addr.s_addr==b->sin_addr.s_addr; }
static BOOL relay_role_allowed(unsigned peer,const struct sockaddr_in *address)
{
    /* Host connects to this launcher through 127.0.0.1. The room key is
     * shared with guests and must never grant the host role over LAN. */
    return address->sin_family==AF_INET && (peer==2 ||
        (peer==1 && (ntohl(address->sin_addr.s_addr)>>24)==127));
}
static void relay_send_pose(LauncherRelay *r,const NetPose *p,uint64_t sampled_us,const struct sockaddr_in *address,BOOL timed,const NetEngine *engine,BOOL engine_capable,const NetWheels *wheels,BOOL wheels_capable)
{
    NetPosePacket packet={.pose=*p,.sampled_us=sampled_us};
    if(engine)packet.engine=*engine;
    if(wheels)packet.wheels=*wheels;
    unsigned bytes=sizeof(NetPose);
    if(timed && sampled_us)bytes=engine_capable && engine_wire_valid(&packet.engine) ? (wheels_capable && wheels_wire_valid(&packet.wheels) ? sizeof(packet):sizeof(NetPoseEngine)):sizeof(NetPoseTimed);
    sendto(r->socket,(const char *)&packet,bytes,0,(const struct sockaddr *)address,sizeof(*address));
}
static void relay_forward(LauncherRelay *r,const NetPose *p,uint64_t sampled_us,const NetEngine *engine,const NetWheels *wheels,int excluded)
{
    for(int i=0;i<2;i++)if(i!=excluded && r->peers[i].used)
        relay_send_pose(r,p,sampled_us,&r->peers[i].address,r->peers[i].sampled_us!=0,engine,engine_wire_valid(&r->peers[i].engine),wheels,wheels_wire_valid(&r->peers[i].wheels));
}
static void relay_step(LauncherRelay *r)
{
    if(r->socket==INVALID_SOCKET)return;
    ULONGLONG now=GetTickCount64();
    for(int i=0;i<2;i++)if(r->peers[i].used && now-r->peers[i].seen>3000) {
        NetPose bye=r->peers[i].pose;bye.kind=2;++bye.sequence;
        r->peers[i].used=FALSE;relay_forward(r,&bye,0,NULL,NULL,i);
    }
    for(unsigned iteration=0;iteration<128;iteration++) {
        char data[2048];struct sockaddr_in address;int size=sizeof(address);
        int got=recvfrom(r->socket,data,sizeof(data),0,(struct sockaddr *)&address,&size);
        if(got==SOCKET_ERROR)break;
        if(got>=52 && !memcmp(data,"FH6AUX01",8)) {
            NetAux packet;memset(&packet,0,sizeof(packet));
            if((size_t)got>sizeof(packet))continue;memcpy(&packet,data,got);
            if(!aux_valid(&packet,got,r->room))continue;
            int sender=-1;for(int i=0;i<2;i++)if(r->peers[i].used && r->peers[i].pose.peer==packet.peer &&
                r->peers[i].pose.stream==packet.stream && relay_address_equal(&address,&r->peers[i].address))sender=i;
            if(sender<0)continue;RelayPeer *owner=&r->peers[sender];
            if(now-owner->auxiliary_window>=1000) { owner->auxiliary_window=now;owner->auxiliary_count=0; }
            if(owner->auxiliary_count++>=256)continue;
            if(packet.kind==AUX_PING) {
                packet.kind=AUX_PONG;
                sendto(r->socket,(const char *)&packet,got,0,(const struct sockaddr *)&address,sizeof(address));continue;
            }
            if(packet.kind==AUX_PONG || packet.kind==AUX_SERVER_STOP)continue;
            for(int i=0;i<2;i++)if(i!=sender && r->peers[i].used)
                sendto(r->socket,data,got,0,(const struct sockaddr *)&r->peers[i].address,sizeof(r->peers[i].address));
            continue;
        }
        NetPosePacket packet;if(!pose_packet_read(data,got,r->room,&packet))continue;
        NetPose p=packet.pose;
        if(!relay_role_allowed(p.peer,&address))continue;
        int old=-1,empty=-1;
        for(int i=0;i<2;i++) {
            if(!r->peers[i].used)empty=i;
            else if(r->peers[i].pose.peer==p.peer)old=i;
        }
        if(old>=0 && (!relay_address_equal(&address,&r->peers[old].address) ||
           r->peers[old].pose.stream!=p.stream || p.sequence<=r->peers[old].pose.sequence))continue;
        if(p.kind==2) { if(old>=0) { r->peers[old].used=FALSE;relay_forward(r,&p,packet.sampled_us,&packet.engine,&packet.wheels,old); }continue; }
        if(old<0) {
            if(empty<0)continue;
            old=empty;
            for(int i=0;i<2;i++)if(r->peers[i].used)
                relay_send_pose(r,&r->peers[i].pose,r->peers[i].sampled_us,&address,packet.sampled_us!=0,&r->peers[i].engine,engine_wire_valid(&packet.engine),&r->peers[i].wheels,wheels_wire_valid(&packet.wheels));
        }
        ULONGLONG window=r->peers[old].auxiliary_window;unsigned count=r->peers[old].auxiliary_count;
        r->peers[old]=(RelayPeer){.used=TRUE,.address=address,.pose=p,.engine=packet.engine,.wheels=packet.wheels,.sampled_us=packet.sampled_us,.seen=now,.auxiliary_window=window,.auxiliary_count=count};
        relay_forward(r,&p,packet.sampled_us,&packet.engine,&packet.wheels,old);
    }
}
static BOOL relay_open(LauncherRelay *r,unsigned short port,const unsigned char room[16])
{
    memset(r,0,sizeof(*r));r->socket=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(r->socket==INVALID_SOCKET)return FALSE;
    BOOL exclusive=TRUE;setsockopt(r->socket,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,(const char *)&exclusive,sizeof(exclusive));
    struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr={.s_addr=htonl(INADDR_ANY)}};
    u_long nonblocking=1;
    if(bind(r->socket,(struct sockaddr *)&address,sizeof(address)) || ioctlsocket(r->socket,FIONBIO,&nonblocking)) {
        closesocket(r->socket);r->socket=INVALID_SOCKET;return FALSE;
    }
    memcpy(r->room,room,16);return TRUE;
}
static void relay_close(LauncherRelay *r)
{
    if(r->socket!=INVALID_SOCKET) {
        for(int i=0;i<2;i++)if(r->peers[i].used) {
            NetAux stopped={.kind=AUX_SERVER_STOP,.peer=r->peers[i].pose.peer,.stream=r->peers[i].pose.stream,.sequence=1};
            memcpy(stopped.magic,"FH6AUX01",8);memcpy(stopped.room,r->room,16);
            for(int retry=0;retry<3;retry++)sendto(r->socket,(const char *)&stopped,52,0,(const struct sockaddr *)&r->peers[i].address,sizeof(r->peers[i].address));
        }
        closesocket(r->socket);
    }
    r->socket=INVALID_SOCKET;memset(r->peers,0,sizeof(r->peers));
}
