#define _GNU_SOURCE
#include <time.h>
#include <assert.h>
static struct timespec fake;
static int read_fake(clockid_t id,struct timespec *t){(void)id;*t=fake;return 0;}
#define clock_gettime read_fake
#define main games_entry
#include "freetvbox-games.c"
#undef main
int main(void){
 struct timespec d={1,980000000};
 fake=(struct timespec){2,1000000};
 sleep_until(&d,20000000);
 assert(d.tv_sec==2 && d.tv_nsec==0);
 fake=(struct timespec){2,60000000};
 sleep_until(&d,20000000);
 assert(d.tv_sec==2 && d.tv_nsec==50000000);
 assert(pacing.frames==2&&pacing.late==2&&pacing.rebased==1&&pacing.max_late_us==40000);
 printf("40ms late: remaining debt %ld us\n",(fake.tv_nsec-d.tv_nsec)/1000);
 fake=(struct timespec){3,2000000};
 sleep_until(&d,20000000);
 assert(d.tv_sec==2&&d.tv_nsec==992000000);
 report_pacing();
 puts("deadline checks passed");
 return 0;
}
