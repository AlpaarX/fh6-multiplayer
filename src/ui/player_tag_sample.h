/* Bounds-checked, read-only native projection shared by helper and renderer. */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include "ui/player_projection.h"
typedef int (*PlayerTagRead)(void *context,uint64_t address,void *out,size_t bytes);
static int player_tag_pointer(PlayerTagRead read,void *context,uint64_t address,uint64_t *out)
{
    return read(context,address,out,8) && *out>=0x10000 && *out<0x800000000000ULL && !(*out&7);
}
static int player_tag_sample(PlayerTagRead read,void *context,uint64_t base,uint64_t owner,float point[2])
{
    uint64_t app=0,manager=0,simulation=0,begin=0,end=0,env=0,vt=0,camera=0,physics=0,fn=0;
    float world[3],snapshot[120];
    if(!base || !owner ||
       !player_tag_pointer(read,context,base+0xa82a8c0,&app) || !player_tag_pointer(read,context,app+0x1d0,&manager) ||
       !player_tag_pointer(read,context,manager+0x128,&simulation) || !player_tag_pointer(read,context,simulation,&vt) || vt!=base+0x64b0cf0 ||
       !player_tag_pointer(read,context,simulation+0xe0,&begin) || !read(context,simulation+0xe8,&end,8) || end<=begin || end-begin>128 ||
       !player_tag_pointer(read,context,begin,&env) || !player_tag_pointer(read,context,env,&vt) || vt!=base+0x64cbe50 ||
       !player_tag_pointer(read,context,vt+0x40,&fn) || fn!=base+0x56a680 || !player_tag_pointer(read,context,env+0x150,&camera) ||
       !player_tag_pointer(read,context,camera,&vt) || vt!=base+0x64df160 ||
       !player_tag_pointer(read,context,vt+0x1b8,&fn) || fn!=base+0x2a44e10 || !read(context,camera+0x4b0,snapshot,sizeof(snapshot)) ||
       !player_tag_pointer(read,context,owner,&vt) || vt!=base+0x64a3d38 || !player_tag_pointer(read,context,owner+0x7740,&physics) ||
       !player_tag_pointer(read,context,physics,&vt) || vt!=base+0x6c4b5f0 || physics<0x530 || !read(context,physics-0x530,world,sizeof(world)))return 0;
    world[1]+=2.2f;
    return player_project(snapshot+(0x650-0x4b0)/4,snapshot,world,point);
}
