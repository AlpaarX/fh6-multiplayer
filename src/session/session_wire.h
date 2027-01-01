#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "motion/pose_wire.h"
#include "world/world_wire.h"
#include "world/skid_wire.h"
enum { AUX_CHAT=1,AUX_CHAT_ACK=2,AUX_SPEC_BEGIN=3,AUX_SPEC_CHUNK=4,AUX_SPEC_ACK=5,AUX_IDENTITY=6,AUX_PING=7,AUX_PONG=8,AUX_STATS=9,AUX_SERVER_STOP=10,AUX_SPAWN=11,AUX_SPAWN_ACK=12,AUX_WORLD_RULES=13,AUX_WORLD_RULES_ACK=14,AUX_SKID=15,AUX_MAX=1024,CHAT_MAX=512 };
#pragma pack(push,1)
typedef struct {
    char magic[8];unsigned char room[16];uint32_t kind,peer;
    uint64_t stream,sequence;uint32_t bytes;unsigned char data[AUX_MAX];
} NetAux;
typedef struct { uint32_t peer;uint64_t stream,sequence; } ChatAck;
typedef struct { uint64_t recipient_stream;float position[3],basis[12]; } NetSpawn;
#pragma pack(pop)
_Static_assert(offsetof(NetAux,data)==52,"aux wire header");
static int chat_text_valid(const unsigned char *s,unsigned n)
{
    if(!n || n>CHAT_MAX)return 0;
    for(unsigned i=0;i<n;) {
        uint32_t c=s[i++],minimum=0;unsigned more=0;
        if(c<0x80) { if(c<32 || c==127)return 0;continue; }
        if(c>=0xc2 && c<=0xdf) { c&=31;more=1;minimum=0x80; }
        else if(c>=0xe0 && c<=0xef) { c&=15;more=2;minimum=0x800; }
        else if(c>=0xf0 && c<=0xf4) { c&=7;more=3;minimum=0x10000; }
        else return 0;
        if(i+more>n)return 0;
        while(more--) { unsigned next=s[i++];if((next&0xc0)!=0x80)return 0;c=(c<<6)|(next&63); }
        if(c<minimum || c>0x10ffff || (c>=0xd800 && c<=0xdfff))return 0;
    }
    return 1;
}
static int spawn_wire_valid(const NetSpawn *spawn)
{
    NetPose pose={.kind=1,.peer=1,.stream=1,.sequence=1};unsigned char room[16]={0};
    memcpy(pose.magic,"FH6POSE1",8);memcpy(pose.position,spawn->position,12);memcpy(pose.basis,spawn->basis,48);
    return spawn->recipient_stream && pose_wire_valid(&pose,room);
}
static int aux_valid(const NetAux *p,size_t bytes,const unsigned char room[16])
{
    if(bytes<52 || bytes>sizeof(*p) || p->bytes>AUX_MAX || bytes!=52+p->bytes ||
       memcmp(p->magic,"FH6AUX01",8) || memcmp(p->room,room,16) || !p->peer || !p->stream || !p->sequence)return 0;
    if(p->kind==AUX_SKID) { SkidFrame frame;if(p->bytes!=sizeof(frame))return 0;memcpy(&frame,p->data,sizeof(frame));return skid_frame_valid(&frame); }
    if(p->kind==AUX_WORLD_RULES) { WorldRules rules;if(p->peer!=1 || p->bytes!=sizeof(rules))return 0;memcpy(&rules,p->data,sizeof(rules));return world_rules_valid(&rules); }
    if(p->kind==AUX_WORLD_RULES_ACK) { WorldRulesAck ack;if(p->peer!=2 || p->bytes!=sizeof(ack))return 0;memcpy(&ack,p->data,sizeof(ack));return world_ack_valid(&ack); }
    if(p->kind==AUX_SPAWN) { NetSpawn spawn;if(p->bytes!=sizeof(spawn) || p->peer!=1)return 0;memcpy(&spawn,p->data,sizeof(spawn));return spawn_wire_valid(&spawn); }
    if(p->kind==AUX_SPAWN_ACK) { ChatAck ack;if(p->bytes!=sizeof(ack))return 0;memcpy(&ack,p->data,sizeof(ack));return ack.peer==1 && ack.stream && ack.sequence; }
    if(p->kind==AUX_SERVER_STOP)return p->bytes==0;
    if(p->kind==AUX_STATS)return p->bytes==4;
    if(p->kind==AUX_IDENTITY)return p->bytes<=96 && chat_text_valid(p->data,p->bytes);
    if(p->kind==AUX_PING || p->kind==AUX_PONG)return p->bytes==8;
    if(p->kind==AUX_CHAT)return chat_text_valid(p->data,p->bytes);
    if(p->kind==AUX_CHAT_ACK) {
        ChatAck ack;if(p->bytes!=sizeof(ack))return 0;memcpy(&ack,p->data,sizeof(ack));
        return ack.peer && ack.stream && ack.sequence;
    }
    return p->kind==AUX_SPEC_BEGIN ? p->bytes==24:
           p->kind==AUX_SPEC_CHUNK ? p->bytes>=16:
           p->kind==AUX_SPEC_ACK ? p->bytes==16:0;
}
