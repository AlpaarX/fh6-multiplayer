/* Server-owned world policy. No native addresses are part of this ABI. */
#pragma once
#include <stdint.h>

enum { WORLD_RULES_VERSION=1, WORLD_DISABLE_AI=1 };
enum { WORLD_PENDING=0, WORLD_APPLIED=1, WORLD_UNSUPPORTED=2, WORLD_FAILED=3 };
#pragma pack(push,1)
typedef struct {
    uint32_t version,flags;
    uint64_t revision,recipient_stream;
} WorldRules;
typedef struct {
    uint64_t revision,host_stream;
    uint32_t flags,status;
} WorldRulesAck;
#pragma pack(pop)
_Static_assert(sizeof(WorldRules)==24,"world rules wire ABI");
_Static_assert(sizeof(WorldRulesAck)==24,"world acknowledgement wire ABI");
static int world_rules_valid(const WorldRules *rules)
{
    return rules->version==WORLD_RULES_VERSION && !(rules->flags & ~WORLD_DISABLE_AI) &&
        rules->revision && rules->recipient_stream;
}
static int world_ack_valid(const WorldRulesAck *ack)
{
    return ack->revision && ack->host_stream && !(ack->flags & ~WORLD_DISABLE_AI) && ack->status<=WORLD_FAILED;
}
/* Bound by the established pose session before accepting policy packets. */
typedef struct {
    uint64_t host_stream,local_stream,revision;
    uint32_t desired_flags,applied_flags,status;
    int received;
} WorldPolicy;
static void world_policy_bind(WorldPolicy *policy,uint64_t host_stream,uint64_t local_stream)
{
    *policy=(WorldPolicy){.host_stream=host_stream,.local_stream=local_stream,.status=WORLD_PENDING};
}
static int world_policy_receive(WorldPolicy *policy,uint64_t sender_stream,const WorldRules *rules)
{
    if(!world_rules_valid(rules) || !policy->host_stream || !policy->local_stream ||
       sender_stream!=policy->host_stream || rules->recipient_stream!=policy->local_stream ||
       rules->revision<policy->revision)return 0;
    if(policy->received && rules->revision==policy->revision)return rules->flags==policy->desired_flags;
    policy->revision=rules->revision;policy->desired_flags=rules->flags;
    policy->status=WORLD_PENDING;policy->received=1;return 1;
}
/* Call only after the native backend has applied (or refused) this revision. */
static int world_policy_complete(WorldPolicy *policy,uint64_t revision,uint32_t applied_flags,uint32_t status)
{
    if(!policy->received || revision!=policy->revision || status<WORLD_APPLIED || status>WORLD_FAILED ||
       (applied_flags & ~WORLD_DISABLE_AI) || (status==WORLD_APPLIED && applied_flags!=policy->desired_flags))return 0;
    policy->applied_flags=applied_flags;policy->status=status;return 1;
}
static WorldRulesAck world_policy_ack(const WorldPolicy *policy)
{
    return (WorldRulesAck){policy->revision,policy->host_stream,policy->desired_flags,policy->status};
}
