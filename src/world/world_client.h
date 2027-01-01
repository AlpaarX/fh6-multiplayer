#pragma once
#include "world/world_wire.h"
static uint32_t world_control_update(HANDLE,const Player *,uint32_t,uint32_t *);
static void world_control_close(void);

static void world_solo_spawn_update(HANDLE,const Player *);
static void world_solo_spawn_close(void);
