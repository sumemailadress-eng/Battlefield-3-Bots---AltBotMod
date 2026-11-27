/* AltBotMod Release 1.2: walk a saved server walking map (BotMod_nav_*.bin) between pairs of points.
   joinc <grid> sx sy sz tx ty tz [...] -> per pair: "PATH n length endgap" then n lines "x y z" (or "PATH 0 ...") */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "nav.h"
static float out[8192*3];
int main(int c,char**v){
  NavGrid*g=nav_load(v[1]); if(!g){printf("LOADFAIL %s\n",nav_last_error());return 1;}
  for(int a=2;a+5<c;a+=6){float s[3],t[3];for(int k=0;k<3;k++){s[k]=atof(v[a+k]);t[k]=atof(v[a+3+k]);}
    int cov=nav_covers(g,s[0],s[2],0)&&nav_covers(g,t[0],t[2],0);
    int n=0;nav_set_path_owner(0);
    for(int polls=0;polls<20000;polls++){n=nav_find_path(g,NULL,s[0],s[1],s[2],t[0],t[1],t[2],out,8192);if(!nav_last_deferred())break;nav_process_paths(1000);}
    float L=0;for(int q=1;q<n;q++)L+=hypotf(out[q*3]-out[q*3-3],out[q*3+2]-out[q*3-1]);
    float e0=n?hypotf(out[0]-s[0],out[2]-s[2]):-1,e1=n?hypotf(out[(n-1)*3]-t[0],out[(n-1)*3+2]-t[2]):-1;
    int dense=n;for(int q=1;q<n;q++)dense+=(int)(hypotf(out[q*3]-out[q*3-3],out[q*3+2]-out[q*3-1])/2.5f);
    printf("PATH %d %.1f %.1f %.1f cover=%d %s\n",n?dense:0,L,e0,e1,cov,n?"":nav_last_error());
    /* print with a waypoint every ~2.5 m (as recorded routes are), each snapped onto the walking map */
    for(int q=0;q<n;q++){
      if(q){float*a=&out[q*3-3],*b=&out[q*3];float d=hypotf(b[0]-a[0],b[2]-a[2]);int k=(int)(d/2.5f);
        for(int j=1;j<=k;j++){float t=j/(float)(k+1),p[3]={a[0]+(b[0]-a[0])*t,a[1]+(b[1]-a[1])*t,a[2]+(b[2]-a[2])*t},o[3];
          if(nav_snap(g,p[0],p[1],p[2],o)&&hypotf(o[0]-p[0],o[2]-p[2])<1.0f&&fabsf(o[1]-p[1])<1.0f)memcpy(p,o,12);
          printf("%.2f %.2f %.2f\n",p[0],p[1],p[2]);}}
      printf("%.2f %.2f %.2f\n",out[q*3],out[q*3+1],out[q*3+2]);}}
  return 0;}
