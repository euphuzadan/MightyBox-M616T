#include "sound_mix.h"
#include <stdio.h>
#include <assert.h>
static struct sound_ring ring;
static int16_t src[2048],dst[480];
static void run(int delay){
 struct sound_mixer m={0};
 sound_ring_reset(&ring);ring.rate=55930;sound_mixer_attach(&m,&ring);
 for(int i=0;i<2048;i++)src[i]=4000;
 int f=0,zero=0,empty=0,first=-1;
 for(int t=0;t<6000;t+=5){
   while(1){
     int due=f*1001000/60000;
     int phase=due%1000;
     if(delay&&phase>=500&&phase<500+delay)due+=500+delay-phase;
     if(due>t)break;
     int count=(int)((f+1)*55930LL*1001/60000-f*55930LL*1001/60000);
     assert(sound_ring_write(&ring,src,count)==(unsigned)count);f++;
   }
   sound_mixer_render(&m,dst,240);
   int active=0;for(int j=0;j<480;j++)if(dst[j])active=1;
   if(active&&first<0)first=t;
   if(first>=0)for(int j=0;j<480;j+=2)if(!dst[j]&&!dst[j+1])zero++;
   if(!active&&first>=0)empty+=5;
 }
 printf("gap=%d first=%d underruns=%u drops=%u silent_ms=%d zero_samples=%d\n",delay,first,m.stream.underruns,m.stream.drops,empty,zero);
 assert(!m.stream.drops);
 assert(m.stream.underruns <= (delay == 0 ? 0u : delay == 55 ? 3u : 1u));
}
int main(void){run(0);run(25);run(35);run(55);return 0;}
