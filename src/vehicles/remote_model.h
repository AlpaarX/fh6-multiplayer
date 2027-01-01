#pragma once
#include "vehicles/spawn_command.h"
#include "customization/car_spec.h"
#include "map/native_map.h"
#include "world/skid_native.h"
typedef void *(SPAWN_ABI *SpModelName)(void *,void *,uint32_t);
typedef void (SPAWN_ABI *SpStockData)(void *,uint32_t,const void *,int32_t,unsigned char);
/* Consumes one database reference, including when the temporary stays nonnull. */
typedef void (SPAWN_ABI *SpStockParts)(void *,void **,uint32_t);
typedef void *(SPAWN_ABI *SpStringAssign)(void *,const char *,uint64_t);
typedef void *(SPAWN_ABI *SpMemoryStream)(void *,uint64_t,unsigned char);
typedef void (SPAWN_ABI *SpPayloadLoad)(void *,void *,void *);
typedef void (SPAWN_ABI *SpResourceLoad)(void *,void *,int32_t);
typedef void (SPAWN_ABI *SpLiveryRender)(void *,unsigned char);
typedef struct {
    uint64_t builder,builder_vt,database_global;
    SpModelName name;
    SpDestroy string_destroy;
    SpStringAssign assign;
    SpDestroy stock_upgrades;
    SpStockParts stock_parts;
    SpStockData stock_data;
    SpMemoryStream memory_stream;
    SpPayloadLoad payload_load;
    SpResourceLoad resource_load;
    uint64_t resource_manager_global;
    SpLiveryRender livery_render;
    char cache_name[48];
    NativeMapApi map;
    NativeMapState map_state;
    NativeMapState map_world_state;
    SkidNative skid;
} RemoteModelApi;
_Static_assert(sizeof(RemoteModelApi)<=1192,"remote API stays within control page");
int SPAWN_ABI spawn_prepare_remote(void *,void *);
