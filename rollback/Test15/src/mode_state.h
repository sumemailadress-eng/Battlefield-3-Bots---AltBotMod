#pragma once
static enum BMMode g_mode=BM_MODE_UNKNOWN;
static char g_modeName[64]="";
static int mode_teams(void){return bm_mode_teams(g_mode);}
static int mode_is_cq(void){return g_mode==BM_MODE_CQ;}
typedef struct BMModeProfile {
 const char *level,*mode; float low[3],high[3],patrol[32][3]; int stages;
 unsigned baseMask[9];float bases[9][3][3]; struct {float pos[3],yaw,pitch;int present;}mcom[17];
} BMModeProfile;
#include "mode_profiles.inc"
static const BMModeProfile *g_modeProfile;
static char *g_modeSpawns[256];static int g_modeSpawnCount;
static struct {void *entity;unsigned a2,a3,a4;int stage;} g_modeTeamSpawn[5];
#include "rush_policy.h"
static BMRushState g_rush;
static struct {int target,heldInteract,goalReady,candidate,routePending,goalRole;unsigned plannedAt,interactAt,retryAt,revision,guardUntil,operatorAt;float goal[3];char *soldier;} g_modeBot[MAX_BOTS];
static unsigned g_modeFailedSpawn[256];
static unsigned g_modeGoalProbeFrame;
static int g_modeGoalProbeNext;
static struct {void *entity;char *player;unsigned a2,a3,a4,at;} g_modePending[64];
static int g_rushStage=1;
static unsigned g_rushAdvanceAt;
static volatile LONG g_roundCleanup,g_roundEpoch,g_roundForceReset,g_compEpoch=-1;
static unsigned g_createdAt[MAX_BOTS];
static unsigned char g_silentRemove[MAX_BOTS];
static const BMModeProfile *mode_profile(const char *level,const char *mode);
static int mode_discover(const char *level,const char *mode,float *low,float *high);
static int mode_has_spawns(void);
static void mode_reset(void);
static int mode_spawn(char *bot);
static void mode_brain_tick(int i,char *soldier);
static void mode_apply(int i,void *input);
static void mode_observe_spawn(void *entity,char *player,unsigned a2,unsigned a3,unsigned a4);
static void mode_observation_tick(void);
static int deployment_spawn(char *bot);

static int level_ready(void);
static int mode_uses_vehicles(void){return mode_is_cq() || g_mode==BM_MODE_RUSH;}
static int objective_count(void);
static const float *objective_pos(int f);
static int objective_wanted(int team,int f);
static int mode_base_present(int stage,int team);
static int mode_vehicle_target(int i,const float *position);
static void mode_reassign_idle(int i,int objective);
static int rush_command(const char *who,const char *arg);
static void rush_trace_message(const char *name,const void *message);


static struct {void *target;char *player,*beforeSoldier,*beforeVehicle;unsigned vt,function,arg,at,epoch;int team;}g_deployPending[32];
static struct {void *target;char *vehicle;unsigned vt,function,arg,retryAt,epoch;int team,virtualSpawn,failures;const BMAirProfile *profile;}g_deployChoice[32];
static struct {unsigned at,epoch;int choice,team;}g_deployActive[MAX_BOTS];
static void deployment_observe(void *target,char *player,unsigned arg);
static void deployment_tick(void);
