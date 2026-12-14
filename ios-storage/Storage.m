// SPDX-License-Identifier: GPL-2.0-only
// Storage picker bridge for Cascadia on iOS 9.3.5. This is an unprivileged
// request, never a block-device writer. No shell arguments come from the page.
#import <Foundation/Foundation.h>
#import <UIKit/UIKit.h>
#include <sys/mount.h>
#include <sys/sysctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "Capacity.h"

static NSString *const fileName = @"org.cascadia.storage-request.json";
static NSString *requestPath(void){
 return [[[NSHomeDirectory() stringByAppendingPathComponent:@"Library/Preferences"]
   stringByStandardizingPath] stringByAppendingPathComponent:fileName];
}
static BOOL supportedDevice(void){
 char machine[48]={0},build[48]={0};
 size_t m=sizeof machine,n=sizeof build;
 return sysctlbyname("hw.machine",machine,&m,NULL,0)==0 &&
        sysctlbyname("kern.osversion",build,&n,NULL,0)==0 &&
        !strcmp(machine,"iPad2,5") && !strcmp(build,"13G36");
}
static BOOL dataSpace(struct Space *space){
 struct statfs v={0};
 if(!supportedDevice() || statfs("/private/var",&v) || strcmp(v.f_fstypename,"hfs") ||
    v.f_bsize!=4096 || v.f_bavail>v.f_blocks || v.f_bfree>v.f_blocks)return NO;
 space->blocks=(uint64_t)v.f_blocks;
 space->freeBlocks=MIN((uint64_t)v.f_bavail,(uint64_t)v.f_bfree);
 return YES;
}
static BOOL validBoot(NSDictionary *status){
 if(![status isKindOfClass:[NSDictionary class]] ||
   ![status[@"model"] isEqual:@"iPad2,5"] || ![status[@"build"] isEqual:@"13G36"] ||
   ![status[@"manifest"] boolValue] || ![status[@"root"] boolValue] ||
   ![status[@"files"] isKindOfClass:[NSArray class]]||[status[@"files"] count]!=5)return NO;
 for(NSDictionary *item in status[@"files"])
  if(![item isKindOfClass:[NSDictionary class]]||![item[@"ok"] boolValue])return NO;
 return YES;
}
static NSDictionary *decode(NSData *data){
 if(!data||![data length]||[data length]>8192)return nil;
 id value=[NSJSONSerialization JSONObjectWithData:data options:0 error:NULL];
 return [value isKindOfClass:[NSDictionary class]]?value:nil;
}
static char *jsonString(id value){
 NSData *encoded=[NSJSONSerialization dataWithJSONObject:value options:0 error:NULL];
 if(!encoded)return NULL;
 return strndup((const char*)encoded.bytes,encoded.length);
}
// Called on the same background queue as the base app's status query.
char *storageReport(const char *raw,unsigned selection, int clear){
 @autoreleasepool{
   NSDictionary *status=decode(raw?[NSData dataWithBytes:raw length:strlen(raw)]:nil);
   struct Space s={0};
   unsigned current=[status[@"volumeMiB"] unsignedIntValue];
   BOOL data=dataSpace(&s);
   BOOL valid=data&&validBoot(status)&&geometry_ok(s,current);
   unsigned upper=valid?upper_mib(s,current):current;
   NSString *path=requestPath();
   NSString *result=@"";
   if(clear){
     NSError *error=nil;
     BOOL deleted=![[NSFileManager defaultManager] fileExistsAtPath:path] ||
       [[NSFileManager defaultManager] removeItemAtPath:path error:&error];
     result=deleted?@"cleared":@"error";
   } else if(selection){
     if(!valid||!allows(s,current,selection))result=@"stale";
     else{
       NSDictionary *record=@{@"schema":@1,@"model":@"iPad2,5",@"build":@"13G36",
         @"currentMiB":@(current),@"targetMiB":@(selection),@"availableKiB":@(s.freeBlocks*4),
         @"dataBlocks":@(s.blocks),@"selectedAt":@((long long)[[NSDate date] timeIntervalSince1970])};
       NSData *encoded=[NSJSONSerialization dataWithJSONObject:record options:0 error:NULL];
       BOOL done=[encoded writeToFile:path options:NSDataWritingAtomic error:NULL];
       result=done?@"saved":@"error";
     }
   }
   NSDictionary *existing=decode([NSData dataWithContentsOfFile:path]);
   unsigned saved=0;
   if([existing[@"schema"] intValue]==1 && [existing[@"currentMiB"] intValue]==(int)current &&
      [existing[@"targetMiB"] isKindOfClass:[NSNumber class]])
    saved=[existing[@"targetMiB"] unsignedIntValue];
   return jsonString(@{@"available":@(data),@"ready":@(valid),@"current":@(current),
     @"blocks":@(s.blocks),@"freeBlocks":@(s.freeBlocks),@"upper":@(upper),
     @"saved":@(saved),@"result":result});
 }
}
// The system's own Storage page owns any app-removal decision.
void storageApps(void){
 @autoreleasepool{
   NSURL *url=[NSURL URLWithString:@"prefs:root=General&path=STORAGE_ICLOUD_USAGE"];
   if(![[UIApplication sharedApplication] openURL:url]){
    NSURL *fallback=[NSURL URLWithString:@"prefs:root=General&path=USAGE"];
    [[UIApplication sharedApplication] openURL:fallback];
   }
 }
}
