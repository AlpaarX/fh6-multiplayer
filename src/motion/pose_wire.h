#pragma once
#include <stdint.h>
#include <string.h>
#include <math.h>
#pragma pack(push,1)
typedef struct {
    char magic[8]; unsigned char room[16];
    uint32_t kind,peer; uint64_t stream,sequence; uint32_t car_id;
    float position[3],basis[12];
} NetPose;
typedef struct { NetPose pose;uint64_t sampled_us; } NetPoseTimed;
typedef struct { char magic[4];float rpm;uint32_t running; } NetEngine;
typedef struct { char magic[4];float steering,phase[4],speed[4]; } NetWheels;
typedef struct { NetPose pose;uint64_t sampled_us;NetEngine engine; } NetPoseEngine;
typedef struct { NetPose pose;uint64_t sampled_us;NetEngine engine;NetWheels wheels; } NetPosePacket;
#pragma pack(pop)
_Static_assert(sizeof(NetPose)==112,"legacy wire ABI");
_Static_assert(sizeof(NetPoseTimed)==120,"timestamp extension ABI");
_Static_assert(sizeof(NetPoseEngine)==132,"engine extension ABI");
_Static_assert(sizeof(NetPosePacket)==172,"wheel extension ABI");
static int wheels_wire_valid(const NetWheels *w)
{
    if(memcmp(w->magic,"WHE1",4) || !isfinite(w->steering) || fabsf(w->steering)>1.6f)return 0;
    for(unsigned i=0;i<4;i++)if(!isfinite(w->phase[i]) || fabsf(w->phase[i])>3.142f || !isfinite(w->speed[i]) || fabsf(w->speed[i])>2000)return 0;
    return 1;
}
static int engine_wire_valid(const NetEngine *e)
{ return !memcmp(e->magic,"ENG1",4) && isfinite(e->rpm) && e->rpm>=0 && e->rpm<=30000 && e->running<=1; }
static int pose_wire_valid(const NetPose *p,const unsigned char room[16])
{
    if(memcmp(p->magic,"FH6POSE1",8) || memcmp(p->room,room,16) || !p->peer ||
       !p->stream || !p->sequence || (p->kind!=1 && p->kind!=2))return 0;
    for(unsigned i=0;i<3;i++)if(!isfinite(p->position[i]) || fabsf(p->position[i])>1000000)return 0;
    if(p->position[1]<=-1000)return 0;
    for(unsigned i=0;i<12;i++)if(!isfinite(p->basis[i]))return 0;
    for(unsigned i=0;i<3;i++) {
        if(fabsf(p->basis[i*4+3])>.01f)return 0;
        float norm=0;for(unsigned j=0;j<3;j++)norm+=p->basis[i*4+j]*p->basis[i*4+j];
        if(fabsf(norm-1)>.05f)return 0;
        for(unsigned k=i+1;k<3;k++) {
            float dot=0;for(unsigned j=0;j<3;j++)dot+=p->basis[i*4+j]*p->basis[k*4+j];
            if(fabsf(dot)>.05f)return 0;
        }
    }
    const float *b=p->basis;
    return b[0]*(b[5]*b[10]-b[6]*b[9])-b[1]*(b[4]*b[10]-b[6]*b[8])+b[2]*(b[4]*b[9]-b[5]*b[8])>=.95f;
}
static int pose_packet_read(const void *bytes,size_t size,const unsigned char room[16],NetPosePacket *packet)
{
    if(size!=sizeof(NetPose) && size!=sizeof(NetPoseTimed) && size!=sizeof(NetPoseEngine) && size!=sizeof(NetPosePacket))return 0;
    memset(packet,0,sizeof(*packet));memcpy(packet,bytes,size);
    if(size>=sizeof(NetPoseTimed) && (!packet->sampled_us || packet->sampled_us>9007199254740992ULL))return 0;
    return (size<sizeof(NetPoseEngine) || engine_wire_valid(&packet->engine)) && (size!=sizeof(NetPosePacket) || wheels_wire_valid(&packet->wheels)) && pose_wire_valid(&packet->pose,room);
}
static int pose_room_parse(const char *text,unsigned char room[16])
{
    if(strlen(text)!=32)return 0;
    for(unsigned i=0;i<16;i++) {
        unsigned value=0;
        for(unsigned j=0;j<2;j++) {
            unsigned char ch=(unsigned char)text[i*2+j];
            unsigned n=ch>='0'&&ch<='9' ? ch-'0':ch>='a'&&ch<='f' ? ch-'a'+10:ch>='A'&&ch<='F' ? ch-'A'+10:255;
            if(n>15)return 0;value=value*16+n;
        }
        room[i]=(unsigned char)value;
    }
    return 1;
}
