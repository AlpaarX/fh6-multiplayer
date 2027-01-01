#define NATIVE_MAP_IMPLEMENTATION
#include "vehicles/remote_model.h"
#include "audio/presentation_sweep.h"
#define AT(p,t,o) (*(t *)((unsigned char *)(p)+(int64_t)(o)))
/* Runs only inside the existing engine callback, on a deep-copied descriptor.
 * Native string/resource operations keep their ordinary ownership rules. */
__attribute__((section(".remote")))
int SPAWN_ABI spawn_prepare_remote(void *context,void *parameters)
{
    SpawnCommand *c=context;RemoteModelApi *api=c->remote_api;
    if(!api || !c->requested_car_id || c->requested_car_id>1000000 ||
       !api->builder || AT(api->builder,uint64_t,0)!=api->builder_vt)return 16;
    /* The native lookup constructs a string and returns empty for an unknown
     * or unavailable ID. Do not send that descriptor to the factory. */
    api->string_destroy((unsigned char *)parameters+0x310);
    api->name((void *)api->builder,(unsigned char *)parameters+0x310,c->requested_car_id);
    uint64_t length=AT(parameters,uint64_t,0x320),capacity=AT(parameters,uint64_t,0x328);
    if(!length || length>=sizeof(c->resolved_model) || length>capacity)return 17;
    const char *name=capacity<=15 ? (char *)parameters+0x310:AT(parameters,const char *,0x310);
    for(unsigned i=0;i<length;i++) {
        char ch=name[i];
        if(!((ch>='A' && ch<='Z') || (ch>='a' && ch<='z') || (ch>='0' && ch<='9') || ch=='_'))return 17;
        c->resolved_model[i]=ch;
    }
    c->resolved_model[length]=0;
    if(length>=4 && name[0]=='N' && name[1]=='U' && name[2]=='L' && name[3]=='_')return 17;
    api->assign((unsigned char *)parameters+0x330,name,length);
    /* Rebuild stock parts/tuning for this ID, rather than transplanting local
     * upgrades to a different chassis. The temporary native car-data reference
     * is replaced by its normal loader, then destroyed with the descriptor. */
    AT(parameters,uint32_t,0)=c->requested_car_id;
    api->stock_upgrades((unsigned char *)parameters+8);
    uint64_t hub=AT(api->database_global,uint64_t,0);
    void *database=hub ? AT(hub,void *,0x160):0;
    if(!database)return 18;
    /* Stock-parts entry 0x7eb190 CONSUMES its by-value database reference
     * through vtable +0x18. Mirror native caller 0x2a06235: retain before
     * passing the temporary, and do not release it again on return. */
    ((SpRef)AT(AT(database,void *,0),void *,0x10))(database);
    api->stock_parts((unsigned char *)parameters+0xc,&database,c->requested_car_id);
    const uint64_t guid[2]={0,0};
    api->stock_data((unsigned char *)parameters+0x290,c->requested_car_id,guid,0x7fffffff,0);
    if(c->remote_spec && c->remote_spec_bytes) {
        const unsigned char *spec=c->remote_spec;
        if(!car_spec_valid(spec,c->remote_spec_bytes) || ((const CarSpecHeader *)spec)->car_id!=c->requested_car_id)return 20;
        const CarSpecHeader *header=(const CarSpecHeader *)spec;
        for(unsigned i=0;i<CAR_PART_BYTES;i++)AT(parameters,unsigned char,i)=spec[CAR_SPEC_HEADER+i];
        if(header->appearance_bytes) {
            if(!api->memory_stream || !api->payload_load)return 21;
            void *stream=c->allocate(0x78);if(!stream)return 2;
            api->memory_stream(stream,header->appearance_bytes,1);
            ((SpRef)AT(AT(stream,void *,0),void *,0x10))(stream);
            unsigned char *buffer=AT(stream,unsigned char *,0x30);
            for(unsigned i=0;i<header->appearance_bytes;i++)buffer[i]=spec[CAR_SPEC_BASE+i];
            AT(stream,uint64_t,0x38)=header->appearance_bytes;AT(stream,uint64_t,0x40)=0;
            _Alignas(16) unsigned char stream_name[0x20];
            for(unsigned i=0;i<sizeof(stream_name);i++)stream_name[i]=0;
            AT(stream_name,uint64_t,0x18)=15;
            unsigned length=0;while(length<sizeof(api->cache_name) && api->cache_name[length])++length;
            api->assign(stream_name,api->cache_name,length);
            /* The native stream entry point constructs sentinel/sequence
             * fields and CONSUMES the supplied stream reference at 4912edc.
             * The cache keeps its own reference. Never release stream again. */
            api->payload_load((unsigned char *)parameters+0x290,stream_name,&stream);
            api->string_destroy(stream_name);
            uint64_t loaded=AT(parameters,uint64_t,0x298);
            if(!loaded || !api->resource_load || !api->resource_manager_global || !api->livery_render)return 22;
            void *manager=AT(api->resource_manager_global,void *,0);
            if(!manager)return 22;
            /* Mirror the complete stock wrapper: submit/wait for resource
             * loading before exposing it to native model initialization. */
            api->resource_load(manager,(void *)loaded,0x7fffffff);
            if(!AT(loaded,void *,0xd0+0x50))return 22;
            /* Deserialization creates decal vectors. Submit their texture
             * render through the native queue, which retains its own refs. */
            api->livery_render((unsigned char *)loaded+0xd0,1);
        }
    }
    uint64_t resource=AT(parameters,uint64_t,0x298);
    if(!resource || AT(resource,uint32_t,0x8c)!=c->requested_car_id)return 19;
    return 0;
}

/* Diagnostic motion callable through the existing SpMove ABI. Host preflight
 * validates both native setter entries and vtable slots. The ordinary retained
 * car/physics guard in spawn_tick still runs before this call. */
__attribute__((section(".remote")))
void SPAWN_ABI spawn_move_continuous(void *owner,const float *position,const float *basis)
{
    void *physics=AT(owner,void *,0x7740),*table=AT(physics,void *,0);
    ((SpVelocity)AT(table,void *,0x600))(physics,basis);
    ((SpVelocity)AT(table,void *,0x590))(physics,position);
}

/* Read-only local-reference control: bypass host sampling and network timing.
 * The simulation's retained list validates source membership, and its ordinary
 * reference is held for the copy. Only the extra car receives setters. */
extern unsigned char spawn_context[];
__attribute__((section(".remote")))
static void SPAWN_ABI spawn_reference_impl(void *owner,int presentation)
{
    SpawnCommand *c=(SpawnCommand *)spawn_context;
    uint64_t vector=AT(c->simulation,uint64_t,0xd0);
    if(!vector) { c->cancel=1;return; }
    uint64_t begin=AT(vector,uint64_t,0),end=AT(vector,uint64_t,8),capacity=AT(vector,uint64_t,16);
    if(!begin || end<begin || capacity<end || (end-begin)%8 || capacity-begin>8192) { c->cancel=1;return; }
    void *source=0;
    for(uint64_t at=begin;at<end;at+=8)if(AT(at,uint64_t,0)==c->source_owner) { source=(void *)c->source_owner;break; }
    if(!source || source==owner || AT(source,uint64_t,0)!=c->vehicle_vt || AT(source,uint64_t,0x9450)!=c->simulation) { c->cancel=1;return; }
    ((SpRef)AT(AT(source,void *,0),void *,0x10))(source);
    void *physics=AT(source,void *,0x7740);
    _Alignas(16) float position[4],basis[12];float phase[4],speed[4],steering=0,rpm=0;
    int valid=physics && AT(physics,uint64_t,0)==c->physics_vt;
    if(valid) {
        for(unsigned i=0;i<12;i++)basis[i]=AT(physics,float,(int64_t)-0x4f0+i*4);
        for(unsigned i=0;i<3;i++)position[i]=AT(physics,float,(int64_t)-0x530+i*4)+basis[8+i]*12+basis[i]*4;
        position[3]=0;
    }
    if(valid && presentation) {
        valid=AT(physics,uint32_t,0x6810)==4;
        steering=AT(physics,float,0x21a8);rpm=AT(physics,float,0x1b0);
        valid=valid && steering>=-1.6f && steering<=1.6f && rpm>=0 && rpm<=5000;
        for(unsigned i=0;i<4;i++) {
            phase[i]=AT(physics,float,0x253c+i*0xac0);
            speed[i]=AT(physics,float,0x2540+i*0xac0);
            valid=valid && phase[i]>=-3.142f && phase[i]<=3.142f && speed[i]>=-2000 && speed[i]<=2000;
        }
    }
    ((SpRef)AT(AT(source,void *,0),void *,0x18))(source);
    if(!valid) { c->cancel=1;return; }
    if(presentation>=2) {
        if(!c->clock_frequency || c->clock_frequency>1000000000000ULL) { c->cancel=1;return; }
        unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
        uint64_t now=((uint64_t)hi<<32)|lo;
        float angle;presentation_sweep(now-c->placement_started,c->clock_frequency,&angle,&steering,&rpm);
        for(unsigned i=0;i<4;i++) { phase[i]=angle;speed[i]=3.14159265359f; }
    }
    typedef uint32_t (SPAWN_ABI *Count)(void *);
    typedef void (SPAWN_ABI *Scalar)(void *,float);
    typedef void (SPAWN_ABI *Wheel)(void *,unsigned char,float);
    void *target=AT(owner,void *,0x7740),*table=AT(target,void *,0);
    if(presentation && ((Count)AT(table,void *,0x208))(target)!=4) { c->cancel=1;return; }
    spawn_move_continuous(owner,position,basis);
    if(presentation) {
        /* Native steering setter rebuilds wheel orientations for THIS chassis.
         * Do not transplant source wheel matrices, suspension, or controls. */
        ((Scalar)AT(table,void *,0x1358))(target,steering);
        ((Scalar)AT(table,void *,0x668))(target,rpm);
        for(unsigned i=0;i<4;i++) {
            ((Wheel)AT(table,void *,0x928))(target,i,phase[i]);
            ((Wheel)AT(table,void *,0x950))(target,i,speed[i]);
        }
    }
}

__attribute__((section(".remote")))
void SPAWN_ABI spawn_move_reference(void *owner,const float *position,const float *basis)
{ (void)position;(void)basis;spawn_reference_impl(owner,0); }

/* Diagnostic ONLY: direct engine-thread mirror establishes whether existing
 * no-driver cars render native wheels and produce audio with live RPM. */
__attribute__((section(".remote")))
void SPAWN_ABI spawn_move_presentation_reference(void *owner,const float *position,const float *basis)
{ (void)position;(void)basis;spawn_reference_impl(owner,1); }

__attribute__((section(".remote")))
void SPAWN_ABI spawn_move_presentation_sweep(void *owner,const float *position,const float *basis)
{ (void)position;(void)basis;spawn_reference_impl(owner,2); }


/* Single-use local join placement, executed only in PostPhysicsUpdate. The
 * pointer identity comes from the local reader; only coordinates cross UDP. */
__attribute__((section(".remote")))
void SPAWN_ABI spawn_join_tick(SpawnCommand *c)
{
    RemoteModelApi *api=c->remote_api;
    if(api && api->skid.enabled) {
        int ready=c->state==SP_READY && !c->cancel;
        void *physics=ready && c->car && AT(c->car,uint64_t,0)==c->vehicle_vt ? AT(c->car,void *,0x7740):0;
        ready=ready && physics && AT(physics,uint64_t,0)==c->physics_vt;
        float position[3]={0,0,0};
        if(ready)for(unsigned i=0;i<3;i++)position[i]=AT(physics,float,(int64_t)-0x530+i*4);
        unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
        skid_native_tick(&api->skid,physics,ready,((uint64_t)hi<<32)|lo,c->clock_frequency,position);
    }
    if(api && api->map.enabled) {
        int ready=c->state==SP_READY && !c->cancel;
        _Alignas(16) float point[4]={0,0,0,0};float angle=0;
        void *physics=ready && c->car && AT(c->car,uint64_t,0)==c->vehicle_vt ? AT(c->car,void *,0x7740):0;
        ready=ready && physics && AT(physics,uint64_t,0)==c->physics_vt;
        if(ready) {
            for(unsigned i=0;i<3;i++)point[i]=AT(physics,float,(int64_t)-0x530+i*4);
            /* Bounded atan2 approximation; no CRT import or game math call.
             * Native map angles use radians, with forward on the X/Z plane. */
            float x=AT(physics,float,(int64_t)-0x4f0+8*4),z=AT(physics,float,(int64_t)-0x4f0+10*4);
            float ax=x<0 ? -x:x,az=z<0 ? -z:z;
            if(!(ax<=1.1f && az<=1.1f) || ax+az<.01f)ready=0;
            else {
                float ratio=ax>az ? az/ax:ax/az;
                angle=(.785398163f+.273f*(1-ratio))*ratio;
                if(ax>az)angle=1.570796327f-angle;
                if(z<0)angle=3.141592654f-angle;
                if(x<0)angle=-angle;
            }
        }
        native_map_tick(&api->map,&api->map_state,ready,point,angle,0);
        native_map_tick(&api->map,&api->map_world_state,ready,point,angle,1);
    }
    NativeJoinSpawn *j=&c->join_spawn;
    int local_only=c->state==SP_LOCAL_ONLY;
    if((c->state!=SP_READY && !local_only) || !j->apply)return;
    if(local_only) {
        unsigned lo,hi;__asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
        uint64_t stamp=((uint64_t)hi<<32)|lo;
        if(c->cancel || !c->deadline || stamp>c->deadline) {
            uint32_t pending=1;
            if(__atomic_compare_exchange_n(&j->state,&pending,2,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) {
                j->error=2;__atomic_store_n(&j->state,4,__ATOMIC_RELEASE);
            }
            return;
        }
    } else if(c->cancel)return;
    if(local_only) {
        /* The caller is the already-verified CarModule PostPhysicsUpdate, not
         * a world/Weather Update callback. No remote object is synthesized. */
        if(c->car || c->request || c->remote_api || c->module_create || c->requested_car_id ||
           !c->car_module || AT(c->car_module,uint64_t,0)!=c->car_module_vt || !c->app)return;
        void *manager=AT(c->app,void *,0x1d0);
        if(!manager || AT(manager,unsigned char,0x38))return;
    }
    uint32_t expected=1;
    if(!__atomic_compare_exchange_n(&j->state,&expected,2,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return;
    j->error=1;
    if(!c->simulation || AT(c->simulation,uint64_t,0)!=c->simulation_vt)goto refused;
    if(local_only && AT(AT(c->app,void *,0x1d0),uint64_t,0x20)!=c->simulation)goto refused;
    for(unsigned i=0;i<3;i++)if(!(j->position[i]>=-1000000 && j->position[i]<=1000000))goto refused;
    if(j->position[1]<=-1000)goto refused;
    for(unsigned i=0;i<12;i++)if(!(j->basis[i]>=-1.1f && j->basis[i]<=1.1f))goto refused;
    for(unsigned i=0;i<3;i++) {
        if(!(j->basis[i*4+3]>=-.01f && j->basis[i*4+3]<=.01f))goto refused;
        float norm=0;for(unsigned k=0;k<3;k++)norm+=j->basis[i*4+k]*j->basis[i*4+k];
        if(!(norm>=.95f && norm<=1.05f))goto refused;
        for(unsigned k=i+1;k<3;k++) {
            float dot=0;for(unsigned axis=0;axis<3;axis++)dot+=j->basis[i*4+axis]*j->basis[k*4+axis];
            if(!(dot>=-.05f && dot<=.05f))goto refused;
        }
    }
    const float *b=j->basis;
    if(!(b[0]*(b[5]*b[10]-b[6]*b[9])-b[1]*(b[4]*b[10]-b[6]*b[8])+b[2]*(b[4]*b[9]-b[5]*b[8])>=.95f))goto refused;
    uint64_t vector=AT(c->simulation,uint64_t,0xd0);
    if(!vector)goto refused;
    uint64_t begin=AT(vector,uint64_t,0),end=AT(vector,uint64_t,8),capacity=AT(vector,uint64_t,16);
    if(!begin || end<begin || capacity<end || (end-begin)%8 || capacity-begin>8192)goto refused;
    void *owner=0;
    for(uint64_t at=begin;at<end;at+=8)if(AT(at,uint64_t,0)==j->owner) { owner=(void *)j->owner;break; }
    if(!owner || owner==c->car || AT(owner,uint64_t,0)!=c->vehicle_vt ||
       AT(owner,uint64_t,0x9450)!=c->simulation || AT(owner,uint64_t,0x7740)!=j->physics ||
       !j->physics || AT(j->physics,uint64_t,0)!=c->physics_vt ||
       AT(owner,uint64_t,0x2e0)!=j->info || AT(owner,uint64_t,0x2d8)!=j->info ||
       !j->info || AT(j->info,uint32_t,0x308)!=j->generation || !AT(owner,unsigned char,0x9361))goto refused;
    ((SpRef)AT(AT(owner,void *,0),void *,0x10))(owner);
    j->apply(owner,j->position,j->basis);
    ((SpRef)AT(AT(owner,void *,0),void *,0x18))(owner);
    j->error=0;__atomic_store_n(&j->state,3,__ATOMIC_RELEASE);return;
refused:
    __atomic_store_n(&j->state,4,__ATOMIC_RELEASE);
}
