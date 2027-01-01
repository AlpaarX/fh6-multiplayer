#pragma once
#include "audio/audio_request_prototype.h"

/* OFFLINE ONLY until integrated with native functor clone/destruction tracking.
 * One engine-thread consumer; producers must hold a callback lease. The bridge
 * contains no vehicle pointer. Retained results never escape to the car off-thread. */
typedef struct {
    uint32_t status,padding;
    AudioRequestRef *resource;
    AudioRequestRef audio_interface,telemetry;
} AudioNativeCompletion;
_Static_assert(offsetof(AudioNativeCompletion,resource)==8,"native completion resource indirection");
_Static_assert(offsetof(AudioNativeCompletion,audio_interface)==0x10,"native interface pair");
_Static_assert(offsetof(AudioNativeCompletion,telemetry)==0x20,"native telemetry pair");
_Static_assert(sizeof(AudioNativeCompletion)==0x30,"native completion layout");
typedef struct {
    uint64_t generation;
    uint32_t callback_leases,active_calls,cancelled,phase;
    uint32_t status;
    AudioRequestRef result[3];
} AudioCompletionBridge;
typedef struct { uint32_t status;AudioRequestRef result[3]; } AudioCompletionCapture;

void audio_bridge_initialize(AudioCompletionBridge *,uint64_t generation);
void audio_bridge_acquire_callback(AudioCompletionBridge *);
void audio_bridge_release_callback(AudioCompletionBridge *);
int audio_bridge_publish(AudioCompletionBridge *,uint64_t generation,const AudioNativeCompletion *);
/* Engine thread only: transfer owned results when identity still matches. */
int audio_bridge_take(AudioCompletionBridge *,uint64_t generation,AudioCompletionCapture *);
/* Engine thread only: cancel and discard ready results, including late publish.
 * Call again while a producer is finishing; cancellation is never reversed. */
void audio_bridge_cancel(AudioCompletionBridge *);
void audio_bridge_release_capture(AudioCompletionCapture *);
/* Engine consumer only. Requires cancellation and all native functor leases
 * to have been dropped.
 * Before freeing executable helper memory, also apply existing thread PC/stack
 * guards: a callback's final instructions may still be running after release. */
int audio_bridge_quiescent(const AudioCompletionBridge *);
