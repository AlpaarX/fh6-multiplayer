#pragma once
#include "audio/audio_completion_bridge.h"

/* Supported engine std::function ABI: 56-byte inline storage, active at +0x38.
 * Runtime/table/type-info must remain allocated until cancellation, zero leases,
 * zero active calls, and the existing helper PC/register/stack guards all pass.
 * Submission is managed by audio_live.c. */
typedef struct AudioCallbackRuntime AudioCallbackRuntime;
typedef struct AudioCallbackFunctor AudioCallbackFunctor;
typedef struct {
    AudioCallbackFunctor *(SPAWN_ABI *copy)(const AudioCallbackFunctor *,void *);
    AudioCallbackFunctor *(SPAWN_ABI *move)(const AudioCallbackFunctor *,void *);
    void (SPAWN_ABI *invoke)(AudioCallbackFunctor *,const AudioNativeCompletion *);
    const void *(SPAWN_ABI *type)(const AudioCallbackFunctor *);
    void (SPAWN_ABI *destroy)(AudioCallbackFunctor *,unsigned char);
    void *(SPAWN_ABI *target)(AudioCallbackFunctor *);
} AudioCallbackTable;
struct AudioCallbackFunctor {
    const AudioCallbackTable *table;
    AudioCallbackRuntime *runtime;
    uint64_t generation;
};
typedef union {
    AudioCallbackFunctor functor;
    unsigned char storage[0x38];
} AudioCallbackStorage;
typedef struct { AudioCallbackStorage local;AudioCallbackFunctor *active; } AudioCallbackHolder;
_Static_assert(sizeof(AudioCallbackFunctor)==24,"callback fits native inline storage");
_Static_assert(offsetof(AudioCallbackHolder,active)==0x38,"native active functor slot");
_Static_assert(sizeof(AudioCallbackHolder)==0x40,"native function holder size");
typedef struct {
    const void *vtable;
    void *undecorated;
    char name[40];
} AudioCallbackTypeInfo;
struct AudioCallbackRuntime {
    AudioCompletionBridge bridge;
    AudioCallbackTable table;
    AudioCallbackTypeInfo type_info;
    SpFree free_functor;
    uint32_t refused_reason,completion_status,result_mask,occupied_offset;
    uint64_t result_interface_vtable;
};

/* runtime must initially be zeroed. Reuse requires bridge quiescence AND the
 * external PC/register/stack guard; initialization alone cannot prove the latter.
 * type_info_vtable is the validated supported-build MSVC type_info vtable.
 * The custom name prevents a native target<original-lambda> type collision. */
int SPAWN_ABI audio_callback_initialize(AudioCallbackRuntime *,uint64_t generation,
                              const void *type_info_vtable,SpFree free_functor);
int SPAWN_ABI audio_callback_make(AudioCallbackRuntime *,AudioCallbackHolder *empty);
int SPAWN_ABI audio_callback_copy(AudioCallbackHolder *empty,const AudioCallbackHolder *);
void SPAWN_ABI audio_callback_destroy(AudioCallbackHolder *);

/* Called only by the verified engine callback. Checks simulation membership
 * before dereferencing the candidate car, then descriptor identity/generation.
 * current_thread must be obtained by that callback, not supplied by a peer.
 * attach matches native 0x2aa3140 and must be fingerprinted before installation. */
typedef void (SPAWN_ABI *AudioNativeAttach)(void **,const AudioNativeCompletion *);
typedef struct { uint64_t audio_interface_vtable;AudioNativeAttach attach; } AudioAttachApi;
enum { AUDIO_ATTACH_WAITING, AUDIO_ATTACH_DONE, AUDIO_ATTACH_REFUSED };
int SPAWN_ABI audio_callback_attach(AudioCallbackRuntime *,const SpawnCommand *,uint64_t current_thread,
                          const AudioAttachApi *);
