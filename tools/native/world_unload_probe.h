#pragma once
#include "../../src/world/world_ai_cleanup.h"
typedef WorldAiCleanup WorldUnloadProbe;
typedef WorldAiClear WorldProbeClear;
#define world_unload_probe_tick world_ai_cleanup_tick
