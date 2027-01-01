#pragma once
#include <stdint.h>
#include <stddef.h>
#include "motion/pose_smoothing.h"
#include "motion/engine_state.h"

#define SPAWN_ABI __attribute__((ms_abi))
enum { SP_IDLE, SP_CREATE, SP_BUSY, SP_LOADING, SP_READY, SP_REMOVE, SP_REMOVED,
       SP_FAILED, SP_CANCELLED, SP_UNLOADING, SP_PLACING, SP_LOCAL_ONLY };
typedef void *(SPAWN_ABI *SpAlloc)(uint64_t);
typedef void *(SPAWN_ABI *SpCopy)(void *, const void *);
typedef void (SPAWN_ABI *SpDestroy)(void *);
typedef void (SPAWN_ABI *SpFree)(void *, uint64_t);
typedef void *(SPAWN_ABI *SpFactory)(void *, void **, void *, unsigned char,
                                    unsigned char, const void *);
typedef void (SPAWN_ABI *SpRef)(void *);
typedef void (SPAWN_ABI *SpRemove)(void *, void **);
typedef void *(SPAWN_ABI *SpUnload)(void *, void **, void **);
typedef unsigned char (SPAWN_ABI *SpDone)(void *);
typedef void (SPAWN_ABI *SpPlace)(void *);
typedef void (SPAWN_ABI *SpMove)(void *, const float *, const float *);
typedef void (SPAWN_ABI *SpVelocity)(void *,const float *);
typedef void (SPAWN_ABI *SpReset)(void *,const void *);
typedef void *(SPAWN_ABI *SpModuleCreate)(void *,void **,void *,void *,uint32_t,
                                        unsigned char,unsigned char,const void *);
typedef int (SPAWN_ABI *SpPrepare)(void *,void *);
typedef struct {
    volatile uint32_t state;uint32_t error;
    uint64_t owner,physics,info;uint32_t generation,reserved;
    SpMove apply;
    _Alignas(16) float position[4],basis[12];
    uint64_t ticket,host_stream;
} NativeJoinSpawn;
typedef struct {
    uint64_t magic, app, simulation, source_owner, source_info, vehicle_vt, task_vt;
    SpAlloc allocate;
    SpCopy copy;
    SpDestroy destroy;
    SpFree free;
    SpFactory factory;
    volatile uint32_t state, cancel;
    uint32_t error, load_state;
    uint64_t ticks, thread_id, deadline;
    void *request, *car, *last_car;
    uint64_t physics_after_remove, scene_after_remove;
    float target[4], observed[4];
    unsigned char label[32];
    uint64_t simulation_vt;
    uint32_t role_word, role_dword;
    uint64_t loader_manager;
    SpUnload unload;
    void *unload_request;
    uint32_t new_generation, unload_complete;
    uint64_t car_module, car_module_vt;
    SpModuleCreate module_create;
    uint32_t select_traffic_source;
    SpPlace place;
    uint64_t physics_vt;
    uint32_t placement_calls;
    float placement_after[4];
    uint64_t placement_started, clock_frequency;
    uint32_t placement_updates;
    SpPlace activate;
    uint64_t traffic_manager_global;
    uint32_t activation_calls, active_after;
    SpReset reset;
    uint32_t reset_calls;
    uint32_t physics_placement;
    uint32_t descriptor_type_override;
    SpMove move;
    uint32_t remote_motion;
    volatile uint32_t pose_state; /* 0/3 host writable, 1 pending, 2 native claimed */
    uint64_t pose_applied;
    _Alignas(16) float remote_target[4];
    _Alignas(16) float remote_basis[12];
    uint32_t smooth_motion;
    PoseFrame pending_frame,playback_frame;
    SpVelocity coast_set_velocity;
    volatile uint32_t window_coast;
    uint64_t coast_updates;
    _Alignas(16) float coast_velocity[4];
    SpPrepare prepare_remote;
    void *remote_api;
    uint32_t requested_car_id;
    char resolved_model[64];
    const unsigned char *remote_spec;
    uint32_t remote_spec_bytes;
    EngineFrame pending_engine,playback_engine;
    NativeJoinSpawn join_spawn;
} SpawnCommand;

#define SPAWN_MAGIC UINT64_C(0x534f4c4f5350574e)
void SPAWN_ABI spawn_tick(SpawnCommand *, void *);
