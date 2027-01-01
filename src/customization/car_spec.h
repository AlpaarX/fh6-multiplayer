#pragma once
#include <stdint.h>
#include <stddef.h>
enum { CAR_PART_BYTES=0x258,CAR_SPEC_HEADER=32,CAR_SPEC_BASE=32+0x258,CAR_SPEC_LIMIT=16*1024*1024,CAR_CHUNK_BYTES=1008 };
#pragma pack(push,1)
typedef struct { char magic[8];uint32_t version,car_id,parts_bytes,appearance_bytes,flags,reserved; } CarSpecHeader;
typedef struct { uint32_t car_id,bytes,crc,chunks;uint64_t revision; } SpecBegin;
typedef struct { uint64_t revision;uint32_t index;uint16_t bytes,reserved; } SpecChunk;
typedef struct { uint64_t revision;uint32_t index,crc; } SpecAck;
#pragma pack(pop)
_Static_assert(sizeof(CarSpecHeader)==32 && sizeof(SpecBegin)==24 && sizeof(SpecChunk)==16 && sizeof(SpecAck)==16,"spec wire layout");
static inline int car_spec_valid(const unsigned char *bytes,uint32_t size)
{
    if(size<CAR_SPEC_BASE || size>CAR_SPEC_LIMIT)return 0;
    const CarSpecHeader *h=(const CarSpecHeader *)bytes;
    const char expected[8]={'F','H','6','S','P','E','C','1'};
    for(unsigned i=0;i<8;i++)if(h->magic[i]!=expected[i])return 0;
    if(h->version!=1 || !h->car_id || h->car_id>1000000 || h->parts_bytes!=CAR_PART_BYTES || h->reserved ||
       h->appearance_bytes!=size-CAR_SPEC_BASE || h->flags!=(h->appearance_bytes ? 1u:0u))return 0;
    const uint32_t *parts=(const uint32_t *)(bytes+CAR_SPEC_HEADER);
    if(parts[0]!=h->car_id)return 0;
    for(unsigned i=2;i<0x1a0/4;i++)if(parts[i]>0x10000000 && parts[i]!=UINT32_MAX)return 0;
    const float *tuning=(const float *)(bytes+CAR_SPEC_HEADER+0x1a0);
    for(unsigned i=0;i<(CAR_PART_BYTES-0x1a0)/4;i++)if(!(tuning[i]>=-1000000.f && tuning[i]<=1000000.f))return 0;
    if(h->appearance_bytes) {
        if(h->appearance_bytes<24)return 0;const unsigned char *p=bytes+CAR_SPEC_BASE;
        if(p[0]!='v' || p[1]!='l' || p[2]!='r' || p[3]!='c' || *(const uint32_t *)(p+4)!=2 ||
           *(const uint32_t *)(p+16)!=h->car_id)return 0;
    }
    return 1;
}
static inline uint32_t car_spec_crc(const unsigned char *bytes,uint32_t size)
{
    uint32_t crc=UINT32_MAX;
    for(uint32_t i=0;i<size;i++) { crc^=bytes[i];for(unsigned j=0;j<8;j++)crc=(crc>>1)^(0xedb88320u & (0u-(crc&1))); }
    return ~crc;
}
