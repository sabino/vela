// SPDX-License-Identifier: GPL-2.0-only
// Host-only fixture. Every pathname is below a newly created test directory.
// No iPad images or elevated privileges are needed.
#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <openssl/sha.h>
#define PROFILE_FIXTURE 1
#define DIR_ "."
#define MANIFEST "manifest"
#define KC "kernelcache"
#define KC_PREV "spare"
#define KLOADER "/loader-test"
#define IBEC "/boot-test"
static struct file { char path[64], want[41], have[41]; int ok; } files[5];
static int nfiles = 5, cut, moves;
static int interrupt_move(void){ return ++moves==cut; }
static int file_ok(const char *path) {
 for(int i=0;i<nfiles;i++) if(!strcmp(path,files[i].path))return files[i].ok;
 return 0;
}
static const char *const sample[]={"verified stock","verified alternate"};
static char sums[2][65], legacy[2][41];
static struct kd {long length; const char *sha256,*sha1;} kernels[2];
#include "Profiles.h"
static void put(const char *p,const char *s) {
 int f=open(p,O_WRONLY|O_CREAT|O_TRUNC|O_NOFOLLOW,0600);
 assert(f>=0);assert(write(f,s,strlen(s))==(ssize_t)strlen(s));assert(!close(f));
}
static void digest(const char *in,char *large,char *small) {
 unsigned char hash[32];
 if(large){ SHA256((const unsigned char*)in,strlen(in),hash);for(int i=0;i<32;i++)snprintf(large+2*i,3,"%02x",hash[i]);}
 SHA1((const unsigned char*)in,strlen(in),hash);
 for(int i=0;i<20;i++)snprintf(small+2*i,3,"%02x",hash[i]);
}
static void refresh(void) {
 FILE *f=fopen(MANIFEST,"r");assert(f);
 for(int i=0;i<nfiles;i++){
  assert(fscanf(f,"%40s %63s",files[i].want,files[i].path)==2);
  files[i].ok=1;
 }
 fclose(f);
 char image[64]={0};
 f=fopen(KC,"r");
 if(f){assert(fgets(image,sizeof image,f));fclose(f);}
 digest(image,NULL,files[0].have);
 files[0].ok=!strcmp(files[0].have,files[0].want);
}
static void seed(int current){
 for(int i=0;i<3;i++)unlink(slots[i]);
 put(KC,sample[current]);
 put(KC_PREV,sample[1-current]);
 const char *names[]={KC,"/ramdisk","/devicetree",KLOADER,IBEC};
 for (int i=0;i<nfiles;i++) {
  strcpy(files[i].path,names[i]);
  strcpy(files[i].want,legacy[current]);
 }
 assert(!store_profile(current));refresh();
 assert(active_profile()==current);
 moves=cut=0;
}
int main(void) {
 assert(!strcmp(profile_name(0),"original") && !strcmp(profile_name(1),"vela"));
 assert(!strcmp(profile_name(SLOT_INVALID),"unknown"));
 char dir[]="./profiles-XXXXXX";
 assert(mkdtemp(dir)&&!chdir(dir));
 for(int i=0;i<2;i++){
  digest(sample[i],sums[i],legacy[i]);
  kernels[i]=(struct kd){(long)strlen(sample[i]),sums[i],legacy[i]};
 }
 int fd=profile_lock();assert(fd>=0);
 for(int a=0;a<2;a++) {
  seed(a);assert(!select_local_profile(-1));
  assert(!select_local_profile(a)&&!moves);
  assert(!select_local_profile(1-a)&&moves==3);refresh();
  assert(active_profile()==1-a && !select_local_profile(-1));
  for(int step=1;step<=3;step++)for(int dest=0;dest<2;dest++){
    seed(a);cut=step;
    assert(select_local_profile(1-a)!=0);
    refresh();assert(select_local_profile(-1)!=0);
    cut=moves=0;
    assert(!select_local_profile(dest));refresh();
    assert(active_profile()==dest && !select_local_profile(-1));
    assert(image_slot(1,1)==1-dest && image_slot(2,1)==SLOT_EMPTY);
  }
 }
 seed(0);files[1].ok=0;assert(select_local_profile(1)!=0&&!moves);
 seed(0);strcpy(files[2].path,IBEC);assert(select_local_profile(1)!=0&&!moves);
 seed(0);put(KC_PREV,"verified alternatX");
 assert(select_local_profile(1)!=0 && !moves && !access(KC,F_OK));
 seed(0);assert(!chmod(KC_PREV,0666));assert(select_local_profile(1)!=0&&!moves);
 seed(0);assert(!unlink(KC_PREV)&&!symlink(KC,KC_PREV));
 assert(select_local_profile(1)!=0&&!moves);
 seed(1);assert(!unlink(KC_PREV)&&!link(KC,KC_PREV));
 assert(select_local_profile(0)!=0&&!moves);
 seed(1);put(slots[2],sample[0]);assert(select_local_profile(0)!=0&&!moves);
 for(int i=0;i<3;i++)assert(!unlink(slots[i]));
 assert(!close(fd));assert(!unlink("vela.lock"));assert(!unlink(MANIFEST));
 assert(!chdir("..")&&!rmdir(dir));
 puts("PASS both profiles, 12 interrupted-switch recoveries, corrupt image, changed verification list, unsafe permissions, duplicate file and link refusal");
}
