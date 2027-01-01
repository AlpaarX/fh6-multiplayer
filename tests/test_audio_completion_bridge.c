#define _XOPEN_SOURCE 700
#include "audio/audio_completion_bridge.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define AT(p,t,o) (*(t *)((unsigned char *)(p)+(o)))
static unsigned destroyed,freed;
static void *table[2];
static void SPAWN_ABI destroy(void *control)
{ assert(AT(control,uint32_t,8)==0);++destroyed; }
static void SPAWN_ABI delete_control(void *control)
{ assert(AT(control,uint32_t,8)==0 && AT(control,uint32_t,12)==0);++freed;free(control); }
static AudioRequestRef make_reference(void)
{
    unsigned char *control=calloc(1,32);assert(control);
    AT(control,void *,0)=table;AT(control,uint32_t,8)=AT(control,uint32_t,12)=1;
    return (AudioRequestRef){control+16,control};
}
typedef struct {
    AudioCompletionBridge *bridge;
    AudioNativeCompletion result;
    pthread_barrier_t *barrier;
    int accepted;
} Producer;
static void *publish(void *context)
{
    Producer *producer=context;
    if(producer->barrier)pthread_barrier_wait(producer->barrier);
    producer->accepted=audio_bridge_publish(producer->bridge,42,&producer->result);
    audio_bridge_release_callback(producer->bridge);return NULL;
}
int main(void)
{
    table[0]=(void *)destroy;table[1]=(void *)delete_control;
    AudioCompletionBridge bridge;audio_bridge_initialize(&bridge,42);
    AudioRequestRef references[3]={make_reference(),make_reference(),make_reference()};
    AudioNativeCompletion input={.status=17,.resource=&references[0],.audio_interface=references[1],.telemetry=references[2]};
    AudioCompletionCapture capture={0};
    audio_bridge_acquire_callback(&bridge);
    assert(!audio_bridge_publish(&bridge,41,&input));
    assert(!audio_bridge_publish(&bridge,42,NULL));
    assert(!audio_bridge_take(&bridge,42,&capture));
    for(unsigned i=0;i<3;i++)assert(AT(references[i].control,uint32_t,8)==1);
    assert(audio_bridge_publish(&bridge,42,&input));
    assert(!audio_bridge_publish(&bridge,42,&input));
    assert(audio_bridge_take(&bridge,42,&capture) && capture.status==17);
    for(unsigned i=0;i<3;i++)assert(capture.result[i].data==references[i].data && AT(references[i].control,uint32_t,8)==2);
    audio_bridge_release_capture(&capture);
    audio_bridge_cancel(&bridge);assert(!audio_bridge_quiescent(&bridge));
    audio_bridge_release_callback(&bridge);assert(audio_bridge_quiescent(&bridge));
    for(unsigned i=0;i<3;i++)audio_request_release(&references[i]);
    assert(destroyed==3 && freed==3);
    puts("AUDIO_BRIDGE_RESULT_INDIRECTION_RETAIN_TRANSFER_DUPLICATE_AND_GENERATION=PASS");

    audio_bridge_initialize(&bridge,42);
    for(unsigned i=0;i<3;i++)references[i]=make_reference();
    input=(AudioNativeCompletion){.status=19,.resource=&references[0],.audio_interface=references[1],.telemetry=references[2]};
    audio_bridge_acquire_callback(&bridge);
    assert(audio_bridge_publish(&bridge,42,&input));
    assert(!audio_bridge_take(&bridge,43,&capture));
    for(unsigned i=0;i<3;i++)assert(AT(references[i].control,uint32_t,8)==1);
    assert(!audio_bridge_take(&bridge,42,&capture));
    audio_bridge_release_callback(&bridge);assert(audio_bridge_quiescent(&bridge));
    for(unsigned i=0;i<3;i++)audio_request_release(&references[i]);
    puts("AUDIO_BRIDGE_STALE_IDENTITY_CANCELS_AND_DISCARDS_READY_RESULT=PASS");

    for(unsigned iteration=0;iteration<256;iteration++) {
        audio_bridge_initialize(&bridge,42);
        for(unsigned i=0;i<3;i++)references[i]=make_reference();
        input=(AudioNativeCompletion){.status=iteration,.resource=&references[0],.audio_interface=references[1],.telemetry=references[2]};
        pthread_barrier_t barrier;assert(!pthread_barrier_init(&barrier,NULL,3));
        Producer producers[2]={{.bridge=&bridge,.result=input,.barrier=&barrier},{.bridge=&bridge,.result=input,.barrier=&barrier}};
        pthread_t threads[2];
        audio_bridge_acquire_callback(&bridge); /* Original functor. */
        for(unsigned i=0;i<2;i++) {
            audio_bridge_acquire_callback(&bridge); /* Native clone lifetime. */
            assert(!pthread_create(&threads[i],NULL,publish,&producers[i]));
        }
        audio_bridge_release_callback(&bridge);
        pthread_barrier_wait(&barrier);
        audio_bridge_cancel(&bridge);
        for(unsigned i=0;i<2;i++)assert(!pthread_join(threads[i],NULL));
        assert(!pthread_barrier_destroy(&barrier));
        audio_bridge_cancel(&bridge); /* Collect a racing writer's late result. */
        assert(producers[0].accepted+producers[1].accepted<=1);
        assert(audio_bridge_quiescent(&bridge) && !audio_bridge_take(&bridge,42,&capture));
        for(unsigned i=0;i<3;i++) {
            assert(AT(references[i].control,uint32_t,8)==1);
            audio_request_release(&references[i]);
        }
    }
    assert(destroyed==freed && freed==774);
    puts("AUDIO_BRIDGE_256_TWO_PRODUCER_CANCEL_RACES_ALL_REFERENCES_RELEASED=PASS");
    return 0;
}
