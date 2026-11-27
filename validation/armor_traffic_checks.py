"""Actual bounded armor adapter with mocked engine observations. (Release 1.2: the old narrow-road lease code was
retired - drive_tick has waited only for a real lane blocker since V27 - so its checks went with it.)
Repair tools, health and hostile crew are observed through primitive fixtures;
no BF3 collision, repair rate or road physics is represented.
"""
from pathlib import Path
import argparse,re,subprocess,tempfile
from driver_departure_checks import PRE
ROOT=Path(__file__).resolve().parents[1];SRC=ROOT/'files/BotMod/src'
pre=PRE.replace('static void nav_cancel_path(int i){(void)i;}','')
for name in ['armor_tick','armor_arrive','armor_route_failed','tactic_segment']:
 pre=re.sub(r'^static [^\n]*\b'+name+r'\([^\n]*\n','',pre,flags=re.M)
armor=(SRC/'tactics_state.h').read_text().split('typedef struct VehicleDiagnostic')[0].replace('#pragma once','')
pre=pre.replace('static struct{int job;}g_armor[MAX_BOTS];\n#define ARMOR_NORMAL 0',armor)
pre=pre.replace('typedef struct {int enabled,task,targetFlag;}BotBrain;', 'typedef struct {int enabled,task,targetFlag,stepAt;unsigned taskUntil;char *serviceTarget;float postPos[3],postFacing;}BotBrain;')
pre=pre.replace('typedef struct {float maxSeen;}VehTrack;', 'typedef struct {float maxSeen,speed;}VehTrack;')
pre=pre.replace('static float soldiers[MAX_BOTS][3],vehicleHealth,xf[16],lastTarget[3];','static float soldiers[MAX_BOTS][3],xf[16],lastTarget[3],peerXf[16];\nstatic union {float health;char bytes[64];}storage;\n#define vehicleHealth storage.health\nstatic char peer[64];static const char *vehicleName="M1Abrams";')
pre=pre.replace('return v==(char*)&vehicleHealth && vehicleHealth>0;', 'return v && ((v==(char*)&vehicleHealth && vehicleHealth>0) || v==peer);')
pre=pre.replace('return "Growler";', 'return vehicleName;')
pre=pre.replace('(void)v;(void)team;return xf+12;', '(void)team;return v==peer?peerXf+12:xf+12;')
pre=pre.replace('(void)v;return xf;', 'return v==peer?peerXf:xf;')
pre=pre.replace('static VehTrack track={1000};','static VehTrack track={1000,0};')
for name in ['traffic_speed','traffic_controls']:
 pre=re.sub(r'^static [^\n]*\b'+name+r'\([^\n]*\n','',pre,flags=re.M)
pre=pre.replace('static int nav_drive_near(', 'static int narrowRoad;\nstatic int nav_drive_near(')
pre=pre.replace('(void)g;(void)m;(void)r;out[0]=x;', '(void)g;(void)m;if(narrowRoad && r==2)return 0;out[0]=x;')
extra=r'''
#define TASK_REPAIR 1
#define TASK_DEFEND 2
static char *g_gunTargetVeh[MAX_BOTS];static int repairs,assigned,engineerIndex=1,navCancels;
static int vehicle_occupied(char*v){return v==peer || controlled[0]==v;}
static char *vehicle_occupant(char*v){return v==peer?players[3]:players[0];}
static int vehicle_list(char***out){static char *list[2];list[0]=(char*)&vehicleHealth;list[1]=peer;*out=list;return 2;}
static int bot_index(char*p){for(int i=0;i<H->botCount;i++)if(p==players[i])return i;return -1;}
static int is_bot(char*p){return bot_index(p)>=0;}
static int bot_gadget_slot(int i,const char*a,const char*b){(void)a;(void)b;return i==engineerIndex?2:-1;}
static void start_repair(int i,char*v,int slot){assert(slot==2);brains[i].task=TASK_REPAIR;brains[i].serviceTarget=v;repairs++;}
static void assign_task(int i,int task,char*commander){(void)commander;brains[i].task=task;assigned++;}
static float yaw_towards(float x,float z){return atan2f(x,z);}
static void nav_cancel_path(int owner){(void)owner;navCancels++;}
static int gun_can_see(const float*a,const float*b,int v){(void)a;(void)b;(void)v;return 1;}
static int solid_between(const float*a,const float*b,float*h){(void)a;(void)b;(void)h;return 1;}
'''
MAIN=r'''
#ifndef RESET_LEASES
#define RESET_LEASES ((void)0)   /* (old sources with road leases - test13's Test12 baseline - clear them) */
#endif
static void reset(int team){
 memset(&host,0,sizeof host);memset(g_drive,0,sizeof g_drive);memset(g_armor,0,sizeof g_armor);memset(brains,0,sizeof brains);memset(controlled,0,sizeof controlled);memset(xf,0,sizeof xf);memset(peerXf,0,sizeof peerXf);memset(g_gunTargetVeh,0,sizeof g_gunTargetVeh);RESET_LEASES;memset(g_fleet,0,sizeof g_fleet);
 H->frame=1000;H->botCount=4;bm_defaults(&g_enhanced);g_enhanced.armored=1;g_enhanced.armorEscort=0;
 vehicleHealth=1000;xf[0]=xf[5]=xf[10]=xf[15]=peerXf[0]=peerXf[5]=peerXf[10]=peerXf[15]=1;xf[13]=peerXf[13]=77;peerXf[14]=300;
 vehicleName="M1Abrams";repairs=assigned=navCancels=narrowRoad=0;engineerIndex=1;g_tacticProbeFrame=0;g_tacticProbes=0;
 for(int i=0;i<4;i++){H->bots[i]=players[i];*(int*)(players[i]+8)=team;*(float**)(players[i]+16)=soldiers[i];memset(soldiers[i],0,12);soldiers[i][1]=77;brains[i].enabled=1;}
 *(int*)(players[3]+8)=3-team;controlled[0]=(char*)&vehicleHealth;controlled[3]=peer;
 DriveState*d=&g_drive[0];d->phase=3;d->at=H->frame;d->veh=controlled[0];d->goal[1]=77;d->goal[2]=1000;g_gunTargetVeh[0]=peer;
}
int main(void){
 for(int team=1;team<=2;team++){
  reset(team);vehicleHealth=250;assert(armor_tick(0,xf+12));assert(g_armor[0].job==ARMOR_RETREAT && g_drive[0].phase==2 && controlled[0] && !exits);
  assert(g_armor[0].original[2]==1000 && g_drive[0].goal[2]<0 && navCancels==1);
  memcpy(xf+12,g_armor[0].destination,12);assert(armor_arrive(0,xf+12));assert(g_armor[0].job==ARMOR_REPAIR && g_drive[0].phase==4);
  H->frame++;assert(armor_tick(0,xf+12));assert(repairs==1 && brains[1].task==TASK_REPAIR && brains[1].serviceTarget==controlled[0]);
  vehicleHealth=700;H->frame++;assert(armor_tick(0,xf+12));assert(g_armor[0].job==ARMOR_NORMAL && g_drive[0].phase==2 && g_drive[0].goal[2]==1000 && controlled[0]);
  reset(team);assert(!armor_tick(0,xf+12)&&g_armor[0].job==ARMOR_NORMAL);g_drive[0].goal[2]=60;peerXf[14]=120;H->frame+=10*30;assert(armor_tick(0,xf+12));assert(g_armor[0].job==ARMOR_COVER && g_drive[0].phase==2);
  assert(armor_route_failed(0));assert(g_armor[0].job==ARMOR_NORMAL && g_drive[0].goal[2]==60 && controlled[0] && !exits);
  reset(team);vehicleHealth=250;assert(armor_tick(0,xf+12));memcpy(xf+12,g_armor[0].destination,12);armor_arrive(0,xf+12);engineerIndex=-1;
  H->frame+=9*30;assert(armor_tick(0,xf+12));assert(g_armor[0].job==ARMOR_NORMAL && g_drive[0].phase==2 && !exits);
 }
 puts("PASS: actual armor on BOTH teams seeks checked cover, retreats on observed damage, requests a real repair-tool engineer, resumes with crew after repair/no-engineer timeout and restores objective after route failure");
 reset(1);g_enhanced.armorEscort=1;brains[2].task=99;armor_escort(0,xf+12,peerXf+12);
 assert(assigned==1 && brains[1].task==TASK_DEFEND && brains[1].taskUntil==H->frame+12*30 && brains[2].task==99);
 reset(1);assert(tactic_probe_budget() && tactic_probe_budget() && !tactic_probe_budget());H->frame++;assert(tactic_probe_budget());
 puts("PASS: nearby infantry support uses brief actual defend tasks, respects existing orders, and tactical jobs share a two-probe-per-frame budget");
 return 0;
}
'''
def main():
 p=argparse.ArgumentParser();p.add_argument('--sanitize',action='store_true');a=p.parse_args()
 with tempfile.TemporaryDirectory(prefix='bf3-armor-traffic-') as tmp:
  f=Path(tmp)/'checks.c';f.write_text(pre+extra+(SRC/'ground_tactics_native.inc').read_text()+MAIN);exe=f.with_suffix('')
  opts=['-g','-fsanitize=address,undefined','-fno-sanitize-recover=all'] if a.sanitize else ['-O2']
  subprocess.run(['gcc','-std=c11','-Wall','-Wextra','-Werror','-Wno-unused-function','-Wno-unused-variable',*opts,'-I',str(SRC),str(f),str(SRC/'enhanced.c'),str(SRC/'air.c'),'-lm','-o',str(exe)],check=True)
  subprocess.run([str(exe)],check=True)
if __name__=='__main__':main()
