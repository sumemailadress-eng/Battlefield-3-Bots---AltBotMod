// AltBotMod V35.3: Rush / Squad Rush M-COM reachability audit (offline, shipped data, production trace_nav.c / zone_nav.c).
// usage: v353_rush_mcom_audit <BotMod_traces folder>   (the profiles come from mode_profiles.inc)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "trace_nav.h"
#include "zone_nav.h"
typedef struct BMModeProfile {
 const char *level,*mode; float low[3],high[3],patrol[32][3]; int stages;
 unsigned baseMask[9];float bases[9][3][3]; struct {float pos[3],yaw,pitch;int present;}mcom[17];
} BMModeProfile;
#include "mode_profiles.inc"
static const char *T;
static int exists(const char *p){FILE*f=fopen(p,"rb");if(f)fclose(f);return f!=NULL;}
static float h(const float*a,const float*b){float dx=a[0]-b[0],dz=a[2]-b[2];return sqrtf(dx*dx+dz*dz);}
static float pts[4096*3]; static unsigned char fl[4096];
int main(int argc,char**argv){
  T=argv[1]; int bad=0,weak=0,total=0;
  for(unsigned k=0;k<sizeof g_modeProfiles/sizeof g_modeProfiles[0];k++){
    const BMModeProfile*p=&g_modeProfiles[k];
    if(strcmp(p->mode,"RushLarge0")&&strcmp(p->mode,"SquadRush0"))continue;
    char file[512],comp[512],zon[512];
    snprintf(file,sizeof file,"%s/%s_%s.map",T,p->level,p->mode);
    const char*used=p->mode;
    if(!exists(file)){used="RushLarge0";snprintf(file,sizeof file,"%s/%s_RushLarge0.map",T,p->level);}
    snprintf(comp,sizeof comp,"%s/companions/%s_%s.map",T,p->level,p->mode);
    TraceNet t; memset(&t,0,sizeof t);
    int ok=exists(comp)?tn_load_with_companion(&t,file,comp):tn_load(&t,file);
    snprintf(zon,sizeof zon,"%s/navzones/%s_%s.zon",T,p->level,p->mode);
    ZoneNet z; memset(&z,0,sizeof z); int zok=zn_load(&z,zon);
    printf("== %s %s: routes %s (%d waypoints%s), mesh %s\n",p->level,p->mode,ok?used:"NONE",t.count,exists(comp)?", +companion":"",zok?"yes":"no");
    for(int m=1;m<=16;m++){
      if(!p->mcom[m].present)continue;
      total++; int s=(m+1)/2; const float*g=p->mcom[m].pos;
      char line[1024]; int n=0; int fail=0,warn=0;
      n+=snprintf(line+n,sizeof line-n,"  %s %s M-COM %d (stage %d, %s):",p->level,p->mode,m,s,p->mcom[m].present==1?"recorded arming spot":"aim sweep");
      int fid=TN_FLAG_FIELDS;
      int field=ok&&tn_field(&t,fid,g,15.0f); int fid3=TN_FLAG_FIELDS+1; int field3=ok&&tn_field(&t,fid3,g,3.0f);
      int act=ok?tn_action_near(&t,TN_ACT_MCOM,g,3.0f,2.5f):-1;
      if(act>=0)n+=snprintf(line+n,sizeof line-n," saved arm action;");
      int mp=zok?zn_closest(&z,g,5.0f,3.0f):-1, mz=zok?zn_zone_near(&z,g,ZN_KIND_MCOM,12.0f):-1;
      n+=snprintf(line+n,sizeof line-n," mesh %s%s;",mp>=0?"point":"NO point",mz>=0?"+zone":"");
      if(!field){n+=snprintf(line+n,sizeof line-n," NO waypoint within 15 m;");} else if(!field3) n+=snprintf(line+n,sizeof line-n," no waypoint within 3 m;");
      for(int team=1;team<=2;team++){
        const char*who=team==1?"team1":"team2";
        if(!(p->baseMask[s]&(1u<<team))){n+=snprintf(line+n,sizeof line-n," %s no base;",who);warn=1;continue;}
        const float*b=p->bases[s][team];
        if(!field){fail|= (mp<0); continue;}
        int use=field3?fid3:fid; int cand[8]; int nc=tn_candidates(&t,use,b,90.0f,15.0f,cand,8);
        float bestEnd=1e9f,len=0; int got=0;
        for(int c=0;c<nc;c++){int tr=0;float L=0;int cnt=tn_route(&t,use,cand[c],4.0f,pts,fl,4096,&tr,&L);
          if(cnt<1)continue; float e=sqrtf((pts[(cnt-1)*3]-g[0])*(pts[(cnt-1)*3]-g[0])+(pts[(cnt-1)*3+1]-g[1])*(pts[(cnt-1)*3+1]-g[1])+(pts[(cnt-1)*3+2]-g[2])*(pts[(cnt-1)*3+2]-g[2]));
          if(!tr&&e<bestEnd){bestEnd=e;len=L;got=1;
            // last leg: on the mesh from the route end to the arming spot?
          }}
        if(!got){ float nr=1e9f; int nn=-1; const TNField*F=&t.field[use];
          for(int q=0;q<t.count;q++){ if(!(F->dist[q]<1e29f))continue; float d=h(t.nodes[q].p,b); if(d<nr){nr=d;nn=q;} }
          n+=snprintf(line+n,sizeof line-n," %s NO route from base (%.0f m away; nearest waypoint that leads there %.0f m from the base, %.0f m from the spot);",who,h(b,g),nr,nn>=0?h(t.nodes[nn].p,g):-1.0f);fail=1;continue;}
        int leg=0; if(bestEnd>4.0f&&zok&&mp>=0){ // route end -> mesh -> spot
          // recompute end
          for(int c=0;c<nc;c++){int tr=0;float L=0;int cnt=tn_route(&t,use,cand[c],4.0f,pts,fl,4096,&tr,&L);if(cnt<1||tr)continue;
            int a=zn_closest(&z,&pts[(cnt-1)*3],15.0f,4.0f); if(a<0)continue; int pr=0;float l2=0; static float o[2048*3];
            if(a==mp||zn_route(&z,a,mp,o,NULL,2048,&pr,&l2)>0){leg=1;break;}}
        }
        n+=snprintf(line+n,sizeof line-n," %s route %.0f m, ends %.1f m from spot%s;",who,len,bestEnd,bestEnd<=4.0f?"":leg?" (mesh last leg)":" (GRID last leg)");
        if(bestEnd>4.0f&&!leg)warn=1;
      }
      if(fail){bad++;printf("%s  => FAIL\n",line);} else if(warn){weak++;printf("%s  => WEAK\n",line);} else printf("%s  => ok\n",line);
    }
    tn_free(&t); if(zok)zn_free(&z);
  }
  printf("\n%d M-COMs: %d ok, %d weak, %d fail\n",total,total-weak-bad,weak,bad);
  return 0;
}
