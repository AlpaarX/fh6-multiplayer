#pragma once
#include <stdint.h>
#include <stddef.h>

/* Value types only. A receiver chooses its OWN registered car slot. */
typedef struct {
    float edges[2][3],normal[3],center[3],tangent[3];
    uint32_t color,material,layer;
    float tilt;
} SkidGeometry;
typedef struct {
    uint32_t active;uint16_t vertex;unsigned char reserved[10];
    float normal[4],center[4],tangent[4],distance;
    unsigned char tail[12];
} SkidTrailRecord;
typedef struct {
    float position[3],normal[3],tangent[3],layer,u,distance,tilt;
    uint32_t color;
} SkidVertex;
typedef struct {
    _Alignas(16) uint32_t slot;unsigned char wheel,reserved[11];
    float edges[2][4];uint32_t color,material,layer;float tilt;
    float normal[4],center[4],tangent[4];
    unsigned char reset,tail[15];
} NativeSkidCommand;
_Static_assert(sizeof(SkidGeometry)==76,"skid geometry value ABI");
_Static_assert(sizeof(SkidTrailRecord)==80,"captured native wheel record");
_Static_assert(sizeof(SkidVertex)==56,"captured native skid vertex");
_Static_assert(sizeof(NativeSkidCommand)==128,"native queued payload");
_Static_assert(_Alignof(NativeSkidCommand)==16,"native producer uses aligned SSE loads");
_Static_assert(offsetof(NativeSkidCommand,normal)==0x40,"native normal");
_Static_assert(offsetof(NativeSkidCommand,reset)==0x70,"native reset");

static inline float skid_abs(float v) { return v<0 ? -v:v; }
static inline int skid_geometry_valid(const SkidGeometry *g)
{
    if(g->material>=4 || g->layer>255 || !(g->tilt>=0 && g->tilt<=1.01f))return 0;
    float width=0,normal=0,tangent=0,dot=0;
    for(unsigned i=0;i<3;i++) {
        float a=g->edges[0][i],b=g->edges[1][i],c=g->center[i];
        if(!(a>=-1000000 && a<=1000000 && b>=-1000000 && b<=1000000 &&
             c>=-1000000 && c<=1000000 && skid_abs(a-c)<=2 && skid_abs(b-c)<=2 &&
             g->normal[i]>=-1.1f && g->normal[i]<=1.1f &&
             g->tangent[i]>=-1.1f && g->tangent[i]<=1.1f))return 0;
        width+=(a-b)*(a-b);normal+=g->normal[i]*g->normal[i];
        tangent+=g->tangent[i]*g->tangent[i];dot+=g->normal[i]*g->tangent[i];
    }
    return g->center[1]>-1000 && width>=.0001f && width<=4 &&
        normal>=.95f && normal<=1.05f && tangent>=.95f && tangent<=1.05f && skid_abs(dot)<=.2f;
}

/* Decode the game's generated geometry, including its atlas selection. Never
 * infer a skid from speed, wheel rotation, or a nearby car's marks. The caller
 * must verify source ownership and re-read the trail record after its vertices. */
static inline int skid_geometry_decode(const SkidTrailRecord *r,const SkidVertex v[2],
                                       const float atlas[8],SkidGeometry *out)
{
    if(r->vertex>=17999 || (r->vertex&1) || r->active>1 || v[0].color!=v[1].color ||
       v[0].tilt!=v[1].tilt || v[0].layer!=v[1].layer ||
       !(v[0].layer>=0 && v[0].layer<=255))return 0;
    SkidGeometry g={0};unsigned material=4;
    for(unsigned i=0;i<4;i++)if(skid_abs(v[0].u-atlas[i*2])<.000001f &&
        skid_abs(v[1].u-atlas[i*2+1])<.000001f) {
        if(material!=4)return 0;
        material=i;
    }
    g.material=material;g.color=v[0].color;g.layer=(uint32_t)v[0].layer;g.tilt=v[0].tilt;
    if((float)g.layer!=v[0].layer)return 0;
    for(unsigned i=0;i<3;i++) {
        if(skid_abs(v[0].normal[i]-v[1].normal[i])>.0001f ||
           skid_abs(v[0].normal[i]-r->normal[i])>.0001f)return 0;
        g.edges[0][i]=v[0].position[i];g.edges[1][i]=v[1].position[i];
        g.normal[i]=v[0].normal[i];g.center[i]=r->center[i];g.tangent[i]=r->tangent[i];
    }
    if(!skid_geometry_valid(&g))return 0;
    *out=g;return 1;
}

static inline int skid_native_command(const SkidGeometry *g,unsigned local_slot,
                                      unsigned wheel,unsigned reset,NativeSkidCommand *out)
{
    if(local_slot>=42 || wheel>=4 || reset>1 || !skid_geometry_valid(g))return 0;
    NativeSkidCommand c={0};c.slot=local_slot;c.wheel=(unsigned char)wheel;c.reset=(unsigned char)reset;
    c.color=g->color;c.material=g->material;c.layer=g->layer;c.tilt=g->tilt;
    for(unsigned i=0;i<3;i++) {
        c.edges[0][i]=g->edges[0][i];c.edges[1][i]=g->edges[1][i];
        c.normal[i]=g->normal[i];c.center[i]=g->center[i];c.tangent[i]=g->tangent[i];
    }
    *out=c;return 1;
}
