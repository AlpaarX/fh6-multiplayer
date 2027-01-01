/* Exercise the actual host close lifecycle. Low-level target memory/drain is a
 * deterministic seam: claimed placement finishes only inside cleanup. */
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "vehicles/spawn_command.h"
#include "session/dedicated_control.h"
typedef int BOOL;typedef uintptr_t HANDLE;typedef uint64_t ULONGLONG;
#define TRUE 1
#define FALSE 0
#define MODULE_CONTEXT 4352
#define RGB(r,g,b) ((r)+(g)+(b))
typedef struct { HANDLE process;uintptr_t allocation; } Experiment;
typedef struct { unsigned callback_slot;BOOL capture_final_join,final_join_captured;NativeJoinSpawn final_join; } ModuleRoute;
typedef struct { int installed; } IntegrityGuard;
static struct { BOOL authenticated;uint64_t server_epoch,stream; } net;
static struct { BOOL server_stopped; } session_net;
static struct { BOOL dedicated,received,applied;uint64_t received_host,received_sequence;struct { uint64_t recipient_stream; } target; } server_spawn;
static DedicatedControlState dedicated_control;
static volatile long stop_requested;
static BOOL sp_session_stop,target_exited;
static unsigned closes,acknowledgements,cleanups;
static uint32_t drain_state,drain_error;
static uint64_t drain_epoch,drain_revision;
static BOOL live=TRUE,fail_first;
static BOOL net_server_live(void) { return live; }
static long InterlockedCompareExchange(volatile long *p,long value,long expected) { long old=*p;if(old==expected)*p=value;return old; }
static BOOL note_target_exit(Experiment *e) { (void)e;return FALSE; }
static BOOL write_exact(HANDLE p,uintptr_t a,const void *value,size_t n) { (void)p;(void)a;assert(n==4 && *(const uint32_t *)value==1);return TRUE; }
static void Sleep(unsigned ms) { assert(ms==20); }
static void CloseHandle(HANDLE p) { assert(p==1);++closes; }
static void server_spawn_ack(void) { assert(server_spawn.applied);++acknowledgements; }
static void chat_ui_notice(const wchar_t *text,int color) { (void)text;(void)color; }
static BOOL sp_cleanup(Experiment *,IntegrityGuard *);
#include "world/solo_spawn_lifecycle.h"
static BOOL sp_cleanup(Experiment *e,IntegrityGuard *g)
{
    (void)g;++cleanups;
    if(fail_first) { fail_first=FALSE;return FALSE; } /* In-flight native call still owns mapping. */
    assert(e->allocation && solo_spawn_client.route.capture_final_join);
    solo_spawn_client.route.final_join=(NativeJoinSpawn){.state=drain_state,.error=drain_error,.ticket=drain_revision,.host_stream=drain_epoch};
    solo_spawn_client.route.final_join_captured=TRUE;e->allocation=0;return TRUE;
}
static void setup(void)
{
    net.authenticated=TRUE;net.server_epoch=17;net.stream=23;session_net.server_stopped=FALSE;
    server_spawn.dedicated=server_spawn.received=TRUE;server_spawn.applied=FALSE;
    server_spawn.received_host=17;server_spawn.received_sequence=7;server_spawn.target.recipient_stream=23;
    dedicated_control_bind(&dedicated_control,17,23);
    DedicatedControl state={.magic={'F','H','6','C','T','L','0','2'},.epoch=17,.revision=7,.recipient_stream=23,.spawn_enabled=1,
        .position={10,100,20},.basis={1,0,0,0,0,1,0,0,0,0,1,0}};
    assert(dedicated_control_receive(&dedicated_control,&state,sizeof(state)));
    solo_spawn_client.experiment=(Experiment){.process=1,.allocation=0x10000};
    solo_spawn_client.route=(ModuleRoute){.capture_final_join=TRUE};solo_spawn_client.epoch=17;solo_spawn_client.revision=7;
    drain_state=3;drain_error=0;drain_epoch=17;drain_revision=7;live=TRUE;stop_requested=0;sp_session_stop=target_exited=FALSE;
}
int main(void)
{
    setup();fail_first=TRUE;world_solo_spawn_close();
    assert(cleanups==2 && closes==1 && acknowledgements==1 && server_spawn.applied);
    assert(!solo_spawn_client.experiment.process);world_solo_spawn_close();assert(acknowledgements==1 && closes==1);
    setup();server_spawn.received_sequence=8;world_solo_spawn_close();assert(!server_spawn.applied && acknowledgements==1);
    setup();drain_revision=6;world_solo_spawn_close();assert(!server_spawn.applied && acknowledgements==1);
    setup();drain_epoch=18;world_solo_spawn_close();assert(!server_spawn.applied && acknowledgements==1);
    setup();drain_state=4;drain_error=2;world_solo_spawn_close();assert(!server_spawn.applied && acknowledgements==1);
    setup();session_net.server_stopped=TRUE;world_solo_spawn_close();assert(!server_spawn.applied && acknowledgements==1);
    setup();stop_requested=1;world_solo_spawn_close();assert(!server_spawn.applied && acknowledgements==1);
    setup();live=FALSE;world_solo_spawn_close();assert(!server_spawn.applied && acknowledgements==1);
    puts("SOLO_SPAWN_HOST_LIFECYCLE=PASS claimed_completion_during_drain no_handoff_replay no_stale_epoch_revision_ack cancel_stop_lease");return 0;
}
