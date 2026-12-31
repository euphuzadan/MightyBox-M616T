#include <stdint.h>
#include <stdio.h>
#include "adjust_identity.h"
#include <string.h>
#include "maker_library.h"
#include "picture_shape.h"
#include "adjust.h"

// M616T 1.0.2622 only. Copy the entire 16-byte settings block, including padding.
typedef union { uint32_t align[4]; unsigned char bytes[16]; } Block;
static const unsigned offset[6]={6,0,2,4,14,10};
static Block initial, kept, shown;
static void *owner;
static int dirty, fault;
static int verified;

int adjust_picture_supported(void) {
  unsigned char header[128];
  char version[128];
  verified = 0;
  FILE *file = fopen("/dev/mmcblk0p3", "rb");
  if (!file) return 0;
  const size_t count = fread(header, 1, sizeof header, file);
  fclose(file);
  if (count != sizeof header) return 0;
  file = fopen("/etc/version", "r");
  if (!file) return 0;
  if (fgets(version, sizeof version, file)) verified = adjust_identity_matches(header, version);
  fclose(file);
  return verified;
}
static int value(const Block *b,int i) {
  int16_t n;
  memcpy(&n,b->bytes+offset[i],2);
  return n;
}
static int update(int action,int row,int delta,int *values) {
  typedef void (*Read)(void *,void *);
  typedef int (*Write)(void *,const void *);
  if(fault) return -4;
  if (!maker_can(MAKER_PICTURE_SHAPE)) return -1;
  void *w=maker_handle(MAKER_WINDOW);
  Read read=(Read)maker_function("NEXUS_PictureCtrl_GetCommonSettings");
  Write write=(Write)maker_function("NEXUS_PictureCtrl_SetCommonSettings");
  if(!w || !read || !write) return -1;
  Block now={{0}};
  read(w,&now);
  if(owner!=w || memcmp(&now,&shown,sizeof now)) {
    owner=w;
    initial=kept=shown=now;
    dirty=0;
    if(action!=ADJ_OPEN) return -2;
  }
  Block next=shown;
  if(action==ADJ_KEEP) {kept=shown;dirty=0;}
  if(action==ADJ_UNDO || action==ADJ_OPEN) next=kept;
  if(action==ADJ_RESET) next=initial;
  if(action==ADJ_STEP) {
    if(row<0 || row>=6 || (delta!=1 && delta!=-1)) return -1;
    int n=value(&shown,row)+delta, base=value(&initial,row);
    if(n<INT16_MIN || n>INT16_MAX || n<base-10 || n>base+10) return -3;
    const int16_t raw=(int16_t)n;
    memcpy(next.bytes+offset[row],&raw,2);
    if(row>=4) {
      int flag=row==4?12:8;
      next.bytes[flag]=n==base?initial.bytes[flag]:1;
    }
  }
  if(memcmp(&shown,&next,sizeof next)) {
    int failed=write(w,&next);
    read(w,&now);
    if(failed || memcmp(&now,&next,sizeof now)) {
      int bad=write(w,&kept);
      read(w,&shown);
      dirty=memcmp(&shown,&kept,sizeof shown)!=0;
      if(bad || dirty) {fault=1;return -4;}
      return -5;
    }
    shown=next;
    dirty=memcmp(&shown,&kept,sizeof shown)!=0;
  }
  for(int i=0;i<6;i++) values[i]=value(&shown,i)-value(&initial,i);
  return dirty;
}
int adjust_picture(int action,int row,int delta,int *values) {
  if (!verified) return -1;
  picture_shape_hold_window();
  int result=update(action,row,delta,values);
  picture_shape_let_window_go();
  return result;
}
