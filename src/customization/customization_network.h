#pragma once
#include "customization/car_spec.h"
/* Unfinished native appearance import is opt-in for bounded local diagnostics.
 * Normal launcher sessions retain the verified stock remote-model path. */
static BOOL customization_enabled(void)
{
    static int enabled=-1;
    if(enabled<0) {
        char value[8];enabled=GetEnvironmentVariableA("FH6MP_CUSTOMIZATION",value,sizeof(value)) && !strcmp(value,"1");
    }
    return enabled!=0;
}
static struct {
    unsigned char *local,*received,*assembling,*received_bits,*acked;
    uint32_t local_bytes,local_crc,receive_bytes,receive_crc,receive_chunks,received_count;
    uint64_t local_revision,receive_revision,receive_stream,complete_stream,complete_revision,generation;
    uint32_t completed_crc;BOOL manifest_acked,committed;
    uint64_t sending_stream;ULONGLONG capture_at,begin_at,send_at;uint32_t cursor;
} customization;
static void customization_free_buffer(void **p)
{ if(*p)HeapFree(GetProcessHeap(),0,*p);*p=NULL; }
static void customization_export(const unsigned char *bytes,uint32_t count)
{
    char path[2048],temporary[2100];
    if(!GetEnvironmentVariableA("FH6MP_SPEC_EXPORT",path,sizeof(path)))return;
    snprintf(temporary,sizeof(temporary),"%s.tmp",path);FILE *file=fopen(temporary,"wb");if(!file)return;
    BOOL ok=fwrite(bytes,1,count,file)==count;fclose(file);
    if(ok)MoveFileExA(temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
static void customization_capture(HANDLE process,const Player *expected)
{
    ULONGLONG now=GetTickCount64();if(now-customization.capture_at<1000)return;customization.capture_at=now;
    Player local;ULONG_PTR info=0,resource=0,stream=0,buffer=0;uint32_t type=0;
    BYTE parts[CAR_PART_BYTES],again[CAR_PART_BYTES];uint64_t appearance=0,capacity=0,vt=0;
    if(!find_player(process,expected->base,&local) || !read_pointer(process,local.owner+0x2e0,&info) ||
       !read_exact(process,info,parts,sizeof(parts)) || !read_pointer(process,info+0x298,&resource) ||
       !read_exact(process,resource+0x60,&type,4))return;
    if(type==2) {
        if(!read_pointer(process,resource+0xa8,&stream) || !read_pointer(process,stream,&vt) ||
           (vt!=expected->base+0x6bc9108 && vt!=expected->base+0x6bc9360) ||
           !read_pointer(process,stream+0x30,&buffer) || !read_exact(process,stream+0x38,&appearance,8) ||
           !appearance || appearance>CAR_SPEC_LIMIT-CAR_SPEC_BASE)return;
        /* Save-loaded read-only streams share buffer/length/cursor with the
         * editable stream, but have no capacity field at +70. */
        if(vt==expected->base+0x6bc9108 &&
           (!read_exact(process,stream+0x70,&capacity,8) || appearance>capacity))return;
    }
    uint32_t total=CAR_SPEC_BASE+(uint32_t)appearance;unsigned char *data=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,total);
    if(!data)return;
    CarSpecHeader h={.version=1,.car_id=*(uint32_t *)parts,.parts_bytes=CAR_PART_BYTES,.appearance_bytes=(uint32_t)appearance,.flags=appearance ? 1:0};
    memcpy(h.magic,"FH6SPEC1",8);memcpy(data,&h,sizeof(h));memcpy(data+CAR_SPEC_HEADER,parts,sizeof(parts));
    BOOL ok=(!appearance || read_exact(process,buffer,data+CAR_SPEC_BASE,(SIZE_T)appearance)) &&
        read_exact(process,info,again,sizeof(again)) && !memcmp(parts,again,sizeof(parts)) &&
        equal_memory(process,info+0x298,&resource,8) && car_spec_valid(data,total);
    if(ok && appearance)ok=equal_memory(process,resource+0xa8,&stream,8) &&
        equal_memory(process,stream+0x30,&buffer,8) && equal_memory(process,stream+0x38,&appearance,8);
    if(!ok) { HeapFree(GetProcessHeap(),0,data);return; }
    uint32_t crc=car_spec_crc(data,total);
    if(customization.local && customization.local_bytes==total && customization.local_crc==crc && !memcmp(customization.local,data,total)) { HeapFree(GetProcessHeap(),0,data);return; }
    customization_free_buffer((void **)&customization.local);customization.local=data;customization.local_bytes=total;customization.local_crc=crc;
    ++customization.local_revision;customization.sending_stream=0;customization_export(data,total);
    printf("CUSTOMIZATION_LOCAL car_id=%u parts_bytes=%u livery_bytes=%u revision=%llu\n",h.car_id,CAR_PART_BYTES,h.appearance_bytes,customization.local_revision);fflush(NULL);
}
static void customization_ack(uint64_t revision,uint32_t index,uint32_t crc)
{
    NetAux reply={.kind=AUX_SPEC_ACK,.sequence=++session_net.sequence,.bytes=sizeof(SpecAck)};
    SpecAck ack={revision,index,crc};memcpy(reply.data,&ack,sizeof(ack));session_send(&reply);
}
static void customization_receive(const NetAux *packet)
{
    if(!customization_enabled())return;
    if(packet->kind==AUX_SPEC_ACK) {
        SpecAck ack;memcpy(&ack,packet->data,sizeof(ack));
        if(ack.revision!=customization.local_revision || ack.crc!=customization.local_crc || !customization.acked)return;
        uint32_t chunks=(customization.local_bytes+CAR_CHUNK_BYTES-1)/CAR_CHUNK_BYTES;
        if(ack.index==UINT32_MAX)customization.manifest_acked=TRUE;
        else if(ack.index==UINT32_MAX-1) { customization.committed=TRUE;printf("CUSTOMIZATION_DELIVERED revision=%llu\n",ack.revision);fflush(NULL); }
        else if(ack.index<chunks)customization.acked[ack.index]=1;
        return;
    }
    if(packet->kind==AUX_SPEC_BEGIN) {
        SpecBegin begin;memcpy(&begin,packet->data,sizeof(begin));
        if(!begin.revision || !begin.car_id || begin.car_id>1000000 || begin.bytes<CAR_SPEC_BASE || begin.bytes>CAR_SPEC_LIMIT ||
           begin.chunks!=(begin.bytes+CAR_CHUNK_BYTES-1)/CAR_CHUNK_BYTES)return;
        if(customization.complete_stream==packet->stream && customization.complete_revision==begin.revision && customization.completed_crc==begin.crc) {
            customization_ack(begin.revision,UINT32_MAX,begin.crc);customization_ack(begin.revision,UINT32_MAX-1,begin.crc);return;
        }
        if(customization.receive_revision!=begin.revision || customization.receive_stream!=packet->stream) {
            customization_free_buffer((void **)&customization.assembling);customization_free_buffer((void **)&customization.received_bits);
            customization.assembling=HeapAlloc(GetProcessHeap(),0,begin.bytes);
            customization.received_bits=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,begin.chunks);
            if(!customization.assembling || !customization.received_bits)return;
            customization.receive_revision=begin.revision;customization.receive_stream=packet->stream;
            customization.receive_bytes=begin.bytes;customization.receive_crc=begin.crc;customization.receive_chunks=begin.chunks;customization.received_count=0;
        } else if(begin.bytes!=customization.receive_bytes || begin.crc!=customization.receive_crc)return;
        customization_ack(begin.revision,UINT32_MAX,begin.crc);return;
    }
    if(packet->kind!=AUX_SPEC_CHUNK)return;
    SpecChunk chunk;memcpy(&chunk,packet->data,sizeof(chunk));
    if(chunk.reserved || chunk.bytes!=packet->bytes-sizeof(chunk) || !chunk.bytes || chunk.bytes>CAR_CHUNK_BYTES)return;
    if(customization.complete_stream==packet->stream && customization.complete_revision==chunk.revision) {
        customization_ack(chunk.revision,chunk.index,customization.completed_crc);customization_ack(chunk.revision,UINT32_MAX-1,customization.completed_crc);return;
    }
    if(chunk.revision!=customization.receive_revision || packet->stream!=customization.receive_stream ||
       !customization.assembling || !customization.received_bits || chunk.index>=customization.receive_chunks)return;
    uint32_t offset=chunk.index*CAR_CHUNK_BYTES,expected=customization.receive_bytes-offset;if(expected>CAR_CHUNK_BYTES)expected=CAR_CHUNK_BYTES;
    if(chunk.bytes!=expected)return;
    if(!customization.received_bits[chunk.index]) {
        memcpy(customization.assembling+offset,packet->data+sizeof(chunk),chunk.bytes);
        customization.received_bits[chunk.index]=1;++customization.received_count;
    }
    customization_ack(chunk.revision,chunk.index,customization.receive_crc);
    if(customization.received_count==customization.receive_chunks) {
        if(car_spec_crc(customization.assembling,customization.receive_bytes)!=customization.receive_crc ||
           !car_spec_valid(customization.assembling,customization.receive_bytes)) {
            puts("CUSTOMIZATION_REJECTED reason=content-validation");fflush(NULL);return;
        }
        customization_free_buffer((void **)&customization.received);customization.received=customization.assembling;customization.assembling=NULL;
        customization.complete_stream=packet->stream;customization.complete_revision=chunk.revision;customization.completed_crc=customization.receive_crc;++customization.generation;
        CarSpecHeader *h=(CarSpecHeader *)customization.received;
        printf("CUSTOMIZATION_RECEIVED car_id=%u parts_bytes=%u livery_bytes=%u generation=%llu\n",h->car_id,h->parts_bytes,h->appearance_bytes,customization.generation);fflush(NULL);
        customization_ack(chunk.revision,UINT32_MAX-1,customization.completed_crc);
    }
}
static const unsigned char *customization_remote(uint32_t car_id,uint32_t *size,uint64_t *generation)
{
    if(!customization.received || customization.complete_stream!=net.remote_stream || ((CarSpecHeader *)customization.received)->car_id!=car_id)return NULL;
    *size=CAR_SPEC_BASE+((CarSpecHeader *)customization.received)->appearance_bytes;*generation=customization.generation;return customization.received;
}
static void customization_tick(HANDLE process,const Player *player)
{
    if(!customization_enabled())return;
    if(net.local_available)customization_capture(process,player);
    if(!net.active || !net.local_available || !customization.local)return;
    if(customization.sending_stream!=net.remote_stream) {
        customization_free_buffer((void **)&customization.acked);
        uint32_t chunks=(customization.local_bytes+CAR_CHUNK_BYTES-1)/CAR_CHUNK_BYTES;
        customization.acked=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,chunks);if(!customization.acked)return;
        customization.sending_stream=net.remote_stream;customization.manifest_acked=customization.committed=FALSE;customization.begin_at=customization.send_at=0;customization.cursor=0;
    }
    if(customization.committed)return;ULONGLONG now=GetTickCount64();
    if(now-customization.begin_at>=500) {
        NetAux packet={.kind=AUX_SPEC_BEGIN,.sequence=++session_net.sequence,.bytes=sizeof(SpecBegin)};
        SpecBegin begin={((CarSpecHeader *)customization.local)->car_id,customization.local_bytes,customization.local_crc,
            (customization.local_bytes+CAR_CHUNK_BYTES-1)/CAR_CHUNK_BYTES,customization.local_revision};
        memcpy(packet.data,&begin,sizeof(begin));session_send(&packet);customization.begin_at=now;
    }
    if(!customization.manifest_acked || now-customization.send_at<40)return;customization.send_at=now;
    uint32_t count=(customization.local_bytes+CAR_CHUNK_BYTES-1)/CAR_CHUNK_BYTES;unsigned sent=0;
    for(uint32_t scanned=0;scanned<count && sent<4;scanned++) {
        uint32_t i=customization.cursor++%count;if(customization.acked[i])continue;
        uint32_t offset=i*CAR_CHUNK_BYTES,bytes=customization.local_bytes-offset;if(bytes>CAR_CHUNK_BYTES)bytes=CAR_CHUNK_BYTES;
        NetAux packet={.kind=AUX_SPEC_CHUNK,.sequence=++session_net.sequence,.bytes=sizeof(SpecChunk)+bytes};
        SpecChunk chunk={customization.local_revision,i,(uint16_t)bytes,0};memcpy(packet.data,&chunk,sizeof(chunk));memcpy(packet.data+sizeof(chunk),customization.local+offset,bytes);session_send(&packet);++sent;
    }
}
static void customization_close(void)
{
    customization_free_buffer((void **)&customization.local);customization_free_buffer((void **)&customization.received);
    customization_free_buffer((void **)&customization.assembling);customization_free_buffer((void **)&customization.received_bits);customization_free_buffer((void **)&customization.acked);
}
