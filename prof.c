/* prof ROM STATE FRAMES [echo 0/1] [skip 0/1]: a Mega Drive game's frame, by its parts */
#include "src/game/pinball.h"
#include "src/md/md.h"
#include "src/md/mdtall.h"
#include "src/md/mdecho.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double now(void){struct timespec s;clock_gettime(CLOCK_MONOTONIC,&s);return s.tv_sec*1e3+s.tv_nsec/1e6;}
static uint8_t*rd(const char*p,size_t*n){FILE*f=fopen(p,"rb");if(!f){perror(p);exit(1);}fseek(f,0,2);*n=ftell(f);rewind(f);uint8_t*d=malloc(*n);if(fread(d,1,*n,f)!=*n)exit(1);fclose(f);return d;}
int main(int c,char**v){
  size_t n,m;uint8_t*rom=rd(v[1],&n),*st=rd(v[2],&m);int N=atoi(v[3]);
  Pinball*pb=pb_create(rom,n,48000);if(!pb){puts("no");return 1;}
  pb_set_full_width(pb,true);
  if(pb_snapshot_load(pb,st,m)){puts("bad state");return 1;}
  double t=now(),worst=0;uint64_t h=1469598103934665603ull;int16_t au[8192];
  for(int i=0;i<N;i++){double a=now();
    pb_run_frame(pb,(i/7)%5==0?GBC_LEFT|GBC_A:0);
    a=now()-a;if(a>worst)worst=a;
    int w,hh,s;const uint32_t*p=pb_frame(pb,&w,&hh,&s);
    for(int y=0;y<hh;y++)for(int x=0;x<w;x++)h=(h^p[y*s+x])*1099511628211ull;
    int k;while((k=pb_audio(pb,au,2048))>0)for(int j=0;j<k*2;j++)h=(h^(uint16_t)au[j])*1099511628211ull;
    for(uint32_t q=0;q<65536;q+=2)h=(h^md_ram16(0xFF0000+q))*1099511628211ull;
  }
  char b[900];int al=mde_info(b,sizeof b);
  printf("%.3f ms a frame, worst %.2f, sum %016llx, echoes %d\n",(now()-t)/N,worst,(unsigned long long)h,al);
}
