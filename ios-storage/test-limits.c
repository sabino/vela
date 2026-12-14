// SPDX-License-Identifier: GPL-2.0-only
#include "Capacity.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
 struct Space sample={6111659,1405252};
 assert(geometry_ok(sample,4096)&&upper_mib(sample,4096)==8448);
 assert(allows(sample,4096,8192));
 assert(!allows(sample,4096,8704));
 assert(!allows(sample,4096,4096));
 assert(!allows(sample,4096,2048));
 assert(!allows(sample,4096,8000));
 for(unsigned current=4096;current<=12288;current+=256){
   sample.blocks=7160235-current*256u;
   for(unsigned free=0;free<=sample.blocks;free+=2957){
     sample.freeBlocks=free;
     unsigned top=upper_mib(sample,current);
     assert(top>=current&&top%256==0);
     if(top>current){
       assert(allows(sample,current,top));
       assert(free-(top-current)*256>=262144u);
       assert(sample.blocks-(top-current)*256>=524288u);
     }
     assert(!allows(sample,current,top+256));
   }
 }
 sample=(struct Space){6111659,1310719};
 assert(!allows(sample,4096,8192));
 sample.freeBlocks++;
 assert(allows(sample,4096,8192));
 sample.freeBlocks=sample.blocks+1;
 assert(!geometry_ok(sample,4096));
 puts("PASS size steps, exact 8 GiB threshold, minimum iOS volume, rejected invalid geometry");
}
