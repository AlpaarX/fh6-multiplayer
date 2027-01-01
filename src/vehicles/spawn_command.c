/* Executes only from the application update trampoline. No OS imports, global
 * pointers, runtime relocations, target threads, or direct queue writes. */
#include "vehicles/spawn_command.h"
#define AT(p,t,o) (*(t *)((unsigned char *)(p)+(o)))
static __attribute__((always_inline)) inline uint64_t tsc(void)
{
    unsigned lo,hi;
    __asm__ volatile("rdtsc":"=a"(lo),"=d"(hi));
    return ((uint64_t)hi<<32)|lo;
}
static __attribute__((always_inline)) inline void reference(void *object, unsigned offset)
{ ((SpRef)AT(AT(object,void *,0),void *,offset))(object); }
static __attribute__((always_inline)) inline void state(SpawnCommand *c, unsigned value)
{ __atomic_store_n(&c->state,value,__ATOMIC_RELEASE); }

/* Run on the application thread: select from the simulation's retained cars,
 * then retain the source across its native descriptor copy. Slot/generation
 * allocation remains entirely inside the native constructor/loader. */
static int traffic_source(SpawnCommand *c)
{
    uint64_t vector=AT(c->simulation,uint64_t,0xd0);
    if (!vector) return 0;
    uint64_t begin=AT(vector,uint64_t,0),end=AT(vector,uint64_t,8),capacity=AT(vector,uint64_t,16);
    if (!begin || end<begin || capacity<end || (end-begin)%8 || capacity-begin>8192) return 0;
    for (uint64_t at=begin;at<end;at+=8) {
        uint64_t owner=AT(at,uint64_t,0);
        if (!owner || AT(owner,uint64_t,0)!=c->vehicle_vt ||
            AT(owner,uint64_t,0x9450)!=c->simulation || !AT(owner,unsigned char,0x300) ||
            !AT(owner,uint64_t,0x7740) || !AT(owner,uint64_t,0x7918)) continue;
        uint64_t info=AT(owner,uint64_t,0x2e0);
        if (!info || AT(owner,uint64_t,0x2d8)!=info || AT(info,uint32_t,0x6b4)!=2) continue;
        uint16_t slot=AT(info,uint16_t,0x304);
        if (slot<16 || slot>41) continue;
        c->source_owner=owner;c->source_info=info;
        return 1;
    }
    return 0;
}

void SPAWN_ABI spawn_tick(SpawnCommand *c, void *app)
{
    if (c->magic!=SPAWN_MAGIC || (uint64_t)app!=c->app) return;
    ++c->ticks;
    __asm__ volatile("movq %%gs:0x48,%0":"=r"(c->thread_id));
    unsigned current=__atomic_load_n(&c->state,__ATOMIC_ACQUIRE);
    if (current==SP_PLACING) {
        if (tsc()>c->deadline) c->cancel=1;
        void *physics=c->car ? AT(c->car,void *,0x7740) : 0;
        if (!physics || AT(physics,uint64_t,0)!=c->physics_vt) {
            c->error=13;state(c,SP_REMOVE);return;
        }
        ++c->placement_updates;
        for (unsigned i=0;i<4;i++) c->placement_after[i]=AT(physics,float,(int64_t)-0x530+i*4);
        float dx=c->placement_after[0]-c->target[0];
        float dy=c->placement_after[1]-c->target[1];
        float dz=c->placement_after[2]-c->target[2];
        if (!c->cancel && c->placement_updates>=3 && dx*dx+dy*dy+dz*dz<100.0f) {
            state(c,SP_READY);return;
        }
        if (c->cancel || (c->clock_frequency && tsc()-c->placement_started>c->clock_frequency*3)) {
            c->error=13;state(c,SP_REMOVE);
        }
        return;
    }
    if (current==SP_UNLOADING) {
        if (!c->unload_request) { c->error=9; state(c,SP_FAILED); return; }
        void *weak=AT(c->unload_request,void *,0x10);
        if (weak && ((SpDone)AT(AT(weak,void *,0),void *,0x38))(weak)) {
            c->unload_complete=1;
            reference(c->unload_request,0x18);c->unload_request=0;
            state(c,SP_REMOVED);
        }
        return;
    }
    /* SP_LOCAL_ONLY is deliberately inert in the remote lifecycle. Its
     * separate join controller executes after this command returns. */
    if (current==SP_IDLE || current==SP_BUSY || current>=SP_REMOVED) return;
    if (tsc()>c->deadline) c->cancel=1;
    if (current==SP_READY && c->activate && !c->cancel) {
        void *physics=c->car ? AT(c->car,void *,0x7740) : 0;
        if (!physics || AT(physics,uint64_t,0)!=c->physics_vt) {
            c->error=15;state(c,SP_REMOVE);return;
        }
        for (unsigned i=0;i<4;i++) c->placement_after[i]=AT(physics,float,(int64_t)-0x530+i*4);
        float dx=c->placement_after[0]-c->target[0],dy=c->placement_after[1]-c->target[1],dz=c->placement_after[2]-c->target[2];
        if ((!c->remote_motion && !(dx*dx+dy*dy+dz*dz<100.0f)) || !AT(c->car,unsigned char,0x9361)) {
            c->error=15;state(c,SP_REMOVE);return;
        }
    }
    if (current==SP_READY && c->remote_motion && c->move && !c->cancel) {
        uint32_t expected=1;
        if (__atomic_compare_exchange_n(&c->pose_state,&expected,2,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)) {
            for(unsigned i=0;i<sizeof(EngineFrame);i++)
                ((unsigned char *)&c->playback_engine)[i]=((const unsigned char *)&c->pending_engine)[i];
            if(c->smooth_motion) {
                for(unsigned i=0;i<3;i++) {
                    for(unsigned j=0;j<4;j++) {
                        c->playback_frame.position[i][j]=c->pending_frame.position[i][j];
                        c->playback_frame.quaternion[i][j]=c->pending_frame.quaternion[i][j];
                    }
                    c->playback_frame.at[i]=c->pending_frame.at[i];
                }
                c->playback_frame.count=c->pending_frame.count;
            } else { c->move(c->car,c->remote_target,c->remote_basis);++c->pose_applied; }
            __atomic_store_n(&c->pose_state,3,__ATOMIC_RELEASE);
        }
        if(c->smooth_motion && c->playback_frame.count) {
            _Alignas(16) float position[4],basis[12];
            if(!pose_frame_sample(&c->playback_frame,tsc(),position,basis)) {
                c->error=16;state(c,SP_REMOVE);return;
            }
            c->move(c->car,position,basis);++c->pose_applied;
        }
        if(c->window_coast && c->coast_set_velocity) {
            c->coast_set_velocity(AT(c->car,void *,0x7740),c->coast_velocity);++c->coast_updates;
        }
    }
    if (current==SP_CREATE) {
        if (c->cancel) { state(c,SP_CANCELLED); return; }
        state(c,SP_BUSY);
        if (c->select_traffic_source &&
            (AT(c->simulation,uint64_t,0)!=c->simulation_vt || !traffic_source(c))) {
            c->error=10;state(c,SP_FAILED);return;
        }
        if (AT(c->source_owner,uint64_t,0)!=c->vehicle_vt ||
            AT(c->source_owner,uint64_t,0x9450)!=c->simulation ||
            AT(c->source_owner,uint64_t,0x2e0)!=c->source_info ||
            AT(c->simulation,uint64_t,0)!=c->simulation_vt || !c->module_create ||
            !c->car_module || AT(c->car_module,uint64_t,0)!=c->car_module_vt) {
            c->error=1; state(c,SP_FAILED); return;
        }
        void *parameters=c->allocate(0x6e0);
        if (!parameters) { c->error=2; state(c,SP_FAILED); return; }
        if (c->select_traffic_source) reference((void *)c->source_owner,0x10);
        c->copy(parameters,(void *)c->source_info);
        if (c->select_traffic_source) reference((void *)c->source_owner,0x18);
        if(c->requested_car_id) {
            int error=c->prepare_remote ? c->prepare_remote(c,parameters):16;
            if(error) { c->destroy(parameters);c->free(parameters,0x6e0);c->error=error;state(c,SP_FAILED);return; }
        }
        /* Native no-driver descriptor construction (2a06a1f) selects type 7;
         * its allocator owns slots 42/43. Never edit an allocated handle. */
        if (c->descriptor_type_override==8) AT(parameters,uint32_t,0x6b4)=7;
        for (unsigned i=0;i<4;i++) AT(parameters,float,0x3f0+i*4)=c->target[i];
        AT(parameters,unsigned char,0x422)=1;
        c->role_word=AT(parameters,uint16_t,0x304);
        c->role_dword=AT(parameters,uint32_t,0x308);
        /* Factory deep-copies the temporary descriptor synchronously. The
         * returned native request owns its model throughout asynchronous load. */
        /* Mirror the engine's existing debug spawn caller (0x474bf3b): native
         * CarModule bookkeeping/tag 1, load class 3, immediate-load flag 1. */
        c->module_create((void *)c->car_module,&c->request,parameters,(void *)c->simulation,1,3,1,c->label);
        c->destroy(parameters);
        c->free(parameters,0x6e0);
        if (!c->request) { c->error=3; state(c,SP_FAILED); return; }
        if (AT(c->request,uint64_t,0)!=c->task_vt) {
            c->error=4; state(c,SP_FAILED); return;
        }
        c->last_car=AT(c->request,void *,0x28);
        if (c->last_car && AT(c->last_car,uint64_t,0)==c->vehicle_vt) {
            void *created_info=AT(c->last_car,void *,0x2e0);
            c->new_generation=AT(created_info,uint32_t,0x308);
        }
        state(c,SP_LOADING);
        return;
    }
    if (current==SP_LOADING) {
        if (!c->request || AT(c->request,uint64_t,0)!=c->task_vt) {
            c->error=5; state(c,SP_FAILED); return;
        }
        c->load_state=AT(c->request,uint32_t,0x20);
        /* Native submit selects 13 when its slot allocator returns 0xffff.
         * No usable vehicle can follow; release through the normal unload. */
        if (c->load_state==13) { c->error=11;c->cancel=1; }
        if (c->cancel) {
            /* Submit native unload while the loading request still owns its
             * model. This also cancels an in-flight load under the engine lock. */
            void *model=AT(c->request,void *,0x28);
            c->unload((void *)c->loader_manager,&c->unload_request,&model);
            reference(c->request,0x18); c->request=0;
            state(c,SP_UNLOADING); return;
        }
        if (c->load_state==10 || c->load_state==11) {
            reference(c->request,0x18); c->request=0;
            c->error=6; state(c,SP_FAILED); return;
        }
        if (c->load_state!=12) return;
        void *car=AT(c->request,void *,0x28);
        if (!car || AT(car,uint64_t,0)!=c->vehicle_vt ||
            AT(car,uint64_t,0x9450)!=c->simulation ||
            !AT(car,void *,0x7740) || !AT(car,void *,0x7918)) {
            c->error=7; state(c,SP_FAILED); return;
        }
        state(c,SP_BUSY);
        reference(car,0x10);
        c->car=car;
        reference(c->request,0x18); c->request=0;
        if (c->place || c->physics_placement) {
            uint64_t info=AT(car,uint64_t,0x2e0),physics=AT(car,uint64_t,0x7740);
            if (!info || (info&15) || !physics || AT(physics,uint64_t,0)!=c->physics_vt) {
                c->error=12;state(c,SP_REMOVE);return;
            }
            float dx=AT(info,float,0x3f0)-c->target[0];
            float dy=AT(info,float,0x3f4)-c->target[1];
            float dz=AT(info,float,0x3f8)-c->target[2];
            if (!(dx*dx+dy*dy+dz*dz<=0.01f)) {
                c->error=12;state(c,SP_REMOVE);return;
            }
            uint32_t expected_type=c->descriptor_type_override==8 ? 7:2;
            if (c->activate && (AT(info,uint32_t,0x6b4)!=expected_type ||
                AT(car,uint32_t,0x78e8)!=expected_type || AT(car,unsigned char,0x9361) ||
                !c->traffic_manager_global || !AT(c->traffic_manager_global,uint64_t,0))) {
                c->error=14;state(c,SP_REMOVE);return;
            }
            if (c->reset) {
                /* Mirror ResetPlayerCarInPlace's 12-byte descriptor: preserve
                 * current pose (mode 0), reset_ai false, other flags true.
                 * Reinitialize physics/state through the vehicle virtual
                 * method before supplying the requested destination. */
                unsigned char descriptor[12]={0,0,0,0,0,1,1,1,1,1,1,1};
                ++c->reset_calls;c->reset(car,descriptor);
                physics=AT(car,uint64_t,0x7740);
                if (!physics || AT(physics,uint64_t,0)!=c->physics_vt) {
                    c->error=16;state(c,SP_REMOVE);return;
                }
            }
            if (c->place) { ++c->placement_calls;c->place(car); }
            for (unsigned i=0;i<4;i++) c->observed[i]=AT(physics,float,(int64_t)-0x530+i*4);
            /* Place before creating the traffic actor so its initial physics
             * pose is the requested world pose, not the pool staging pose.
             * Native shutdown (2acd080 -> 2ac2ee0) removes this actor. */
            if (c->activate) {
                ++c->activation_calls;c->activate(car);
                c->active_after=AT(car,unsigned char,0x9361);
                if (!c->active_after) { c->error=14;state(c,SP_REMOVE);return; }
            }
            c->placement_started=tsc();c->placement_updates=0;
            state(c,SP_PLACING);return;
        } else {
            for (unsigned i=0;i<4;i++) c->observed[i]=AT(car,float,0x9000+i*4);
        }
        state(c,SP_READY); return;
    }
    if (current==SP_REMOVE || (current==SP_READY && c->cancel)) {
        state(c,SP_BUSY);
        if (!c->car || AT(c->car,uint64_t,0)!=c->vehicle_vt ||
            AT(c->simulation,uint64_t,0)!=c->simulation_vt) {
            c->error=8; state(c,SP_FAILED); return;
        }
        /* The native unload API posts the engine's deactivate/remove work,
         * deduplicates requests, and supplies a weak completion guard. */
        c->unload((void *)c->loader_manager,&c->unload_request,&c->car);
        reference(c->car,0x18); c->car=0;
        state(c,SP_UNLOADING);
    }
}
