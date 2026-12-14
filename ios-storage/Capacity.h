// SPDX-License-Identifier: GPL-2.0-only
#pragma once
#include <stdbool.h>
#include <stdint.h>
// The P105 installer preserves at least 2 GiB of Data and 1 GiB free.
// A 256 MiB step moves exactly eight 32 MiB LwVM chunks.
struct Space { uint64_t blocks,freeBlocks; };
enum { STEP_MIB=256, BLOCKS_IN_MIB=256, SPARE_MIB=1024, DATA_MIN_MIB=2048 };
static inline bool geometry_ok(struct Space s,unsigned current){
 return current>=1024 && current<=28672 && current%32==0 &&
        s.blocks>=(uint64_t)DATA_MIN_MIB*BLOCKS_IN_MIB &&
        s.blocks<=((uint64_t)30518-current)*BLOCKS_IN_MIB && s.freeBlocks<=s.blocks;
}
static inline unsigned upper_mib(struct Space s,unsigned current){
 if(!geometry_ok(s,current)||s.freeBlocks<=SPARE_MIB*BLOCKS_IN_MIB)return current;
 uint64_t available=s.freeBlocks/BLOCKS_IN_MIB-SPARE_MIB;
 uint64_t room=s.blocks/BLOCKS_IN_MIB-DATA_MIN_MIB;
 uint64_t increase=available<room?available:room;
 return current+(unsigned)(increase/STEP_MIB)*STEP_MIB;
}
static inline bool allows(struct Space s,unsigned current,unsigned request){
 return geometry_ok(s,current)&&request>current&&(request-current)%STEP_MIB==0&&request<=upper_mib(s,current);
}
