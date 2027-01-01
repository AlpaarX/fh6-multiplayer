#pragma once
#include "world/skid_source.h"
static struct {
    SkidSource source;SkidFrame received;
    uint64_t stream,rx_stream,rx_sequence,published,received_at,sent_frames,received_frames;
    ULONGLONG sampled;
} skid_network;
static int skid_network_read(void *process,uint64_t address,void *out,size_t bytes)
{ return read_exact((HANDLE)process,(ULONG_PTR)address,out,bytes); }
static void skid_network_receive(const NetAux *packet)
{
    SkidFrame frame;memcpy(&frame,packet->data,sizeof(frame));
    if(frame.recipient_stream!=net.stream || !skid_frame_valid(&frame))return;
    if(skid_network.rx_stream==packet->stream && packet->sequence<=skid_network.rx_sequence)return;
    skid_network.rx_stream=packet->stream;skid_network.rx_sequence=packet->sequence;
    skid_network.received=frame;skid_network.received_at=air_read_tsc();++skid_network.received_frames;
}
static void skid_network_tick(HANDLE process,const Player *player)
{
    if(skid_network.stream!=net.remote_stream || !net.active || !net.local_available || chat_ui.paused) {
        memset(&skid_network.source,0,sizeof(skid_network.source));skid_network.stream=net.active ? net.remote_stream:0;
        if(!net.active) { skid_network.rx_stream=0;skid_network.rx_sequence=0;skid_network.published=0; }
        return;
    }
    ULONGLONG now=GetTickCount64();
    if(now-skid_network.sampled<50)return;
    skid_network.sampled=now;
    Player current;ULONG_PTR manager=0,vt=0;
    if(!find_player(process,player->base,&current) ||
       !read_pointer(process,player->base+0xa8ac050,&manager) ||
       !read_exact(process,manager,&vt,8) || vt!=player->base+0x6b91b78)return;
    SkidFrame frame={.recipient_stream=net.remote_stream,.sampled_us=(uint64_t)now*1000};
    if(!skid_source_sample(&skid_network.source,skid_network_read,process,manager,current.physics,&frame) ||
       !skid_frame_valid(&frame))return;
    NetAux packet={.kind=AUX_SKID,.sequence=++session_net.sequence,.bytes=sizeof(frame)};
    memcpy(packet.data,&frame,sizeof(frame));session_send(&packet);++skid_network.sent_frames;
}
static BOOL skid_network_publish(Experiment *e,const SpawnCommand *c,BOOL stop)
{
    if(stop || c->state!=SP_READY || !c->remote_api || !skid_network.rx_sequence ||
       skid_network.rx_sequence==skid_network.published || skid_network.rx_stream!=net.remote_stream)return TRUE;
    ULONG_PTR address=e->allocation+7000+offsetof(RemoteModelApi,skid);uint32_t enabled=0,pending=0;
    if(!read_exact(e->process,address+offsetof(SkidNative,enabled),&enabled,4))return FALSE;
    if(!enabled)return TRUE;
    if(!read_exact(e->process,address+offsetof(SkidNative,pending),&pending,4))return FALSE;
    if(pending!=0 && pending!=3)return TRUE;
    uint32_t publish=1;
    BOOL ok=write_exact(e->process,address+offsetof(SkidNative,frame),&skid_network.received,sizeof(SkidFrame)) &&
        write_exact(e->process,address+offsetof(SkidNative,received_at),&skid_network.received_at,8) &&
        write_exact(e->process,address+offsetof(SkidNative,pending),&publish,4);
    if(ok)skid_network.published=skid_network.rx_sequence;
    return ok;
}
