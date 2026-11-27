// Native spawn/input/navigation adapter. saved data supplies routing hints.
// Objective state is confirmed separately; input duration never fabricates it.
static const BMModeProfile *mode_profile(const char *level,const char *mode)
{
    if(!strcmp(mode,"TeamDeathMatchC0"))mode="TeamDeathMatch0";
    for(unsigned k=0;k<sizeof g_modeProfiles/sizeof g_modeProfiles[0];k++)
        if(!strcmp(level,g_modeProfiles[k].level)&&!strcmp(mode,g_modeProfiles[k].mode))return &g_modeProfiles[k];
    return NULL;
}
static void mode_reset(void)
{
    g_modeProfile=NULL;g_modeSpawnCount=0;g_rushStage=1;g_rushAdvanceAt=0;
    bm_rush_reset(&g_rush,1,2,H->frame);
    memset(g_modeSpawns,0,sizeof g_modeSpawns);memset(g_modeTeamSpawn,0,sizeof g_modeTeamSpawn);
    memset(g_modeFailedSpawn,0,sizeof g_modeFailedSpawn);
    memset(g_deployPending,0,sizeof g_deployPending);memset(g_deployChoice,0,sizeof g_deployChoice);
    memset(g_deployActive,0,sizeof g_deployActive);
    memset(g_modeBot,0,sizeof g_modeBot);memset(g_modePending,0,sizeof g_modePending);
    g_modeGoalProbeFrame=~0u;g_modeGoalProbeNext=0;
}
static int mode_inside(const float *p,float margin)
{
    if(!g_modeProfile||!p)return 0;
    for(int k=0;k<3;k++)if(!isfinite(p[k])||p[k]<g_modeProfile->low[k]-margin||p[k]>g_modeProfile->high[k]+margin)return 0;
    return 1;
}
static int mode_base_present(int stage,int team)
{
    return g_modeProfile && stage>=1 && stage<=g_modeProfile->stages && stage<=8 && team>=1 && team<=2 &&
        (g_modeProfile->baseMask[stage]&(1u<<team))!=0;
}
static int mode_discover(const char *level,const char *mode,float *low,float *high)
{
    g_modeProfile=mode_profile(level,mode);if(!g_modeProfile)return 0;
    memcpy(low,g_modeProfile->low,12);memcpy(high,g_modeProfile->high,12);
    g_modeSpawnCount=scan_objects(0x025bbbc0,g_modeSpawns,256);
    int valid=0;
    for(int k=0;k<g_modeSpawnCount;k++){
        int t=spawn_team(g_modeSpawns[k]);float *p=cse_valid(g_modeSpawns[k])?spawn_data_pos(g_modeSpawns[k]):NULL;
        if(t>=1&&t<=bm_mode_teams(bm_mode(mode)) && p && mode_inside(p,120))valid|=1<<(t-1);
    }
    return valid;
}
static int mode_has_spawns(void)
{
    for(int t=1;t<=mode_teams();t++)if(cse_valid(g_modeTeamSpawn[t].entity))return 1;
    for(int k=0;k<g_modeSpawnCount;k++){
        int t=spawn_team(g_modeSpawns[k]);
        if(t>=1&&t<=mode_teams() && cse_valid(g_modeSpawns[k]) && mode_inside(spawn_data_pos(g_modeSpawns[k]),120))return 1;
    }
    return 0;
}
static int objective_count(void)
{
    return mode_is_cq()?g_flagCount:g_mode==BM_MODE_RUSH && g_modeProfile?2:0;
}
static const float *objective_pos(int f)
{
    if(mode_is_cq())return flag_pos(f);
    int k=(g_rushStage-1)*2+1+f;
    return g_modeProfile && f>=0 && f<2 && k<=16 && g_modeProfile->mcom[k].present?g_modeProfile->mcom[k].pos:NULL;
}
static int objective_wanted(int team,int f)
{
    if(f<0 || f>=objective_count())return 0;
    if(mode_is_cq())return flag_owner(f)!=team;
    int k=(g_rushStage-1)*2+1+f;
    return objective_pos(f)!=NULL && bm_rush_active(&g_rush,k);
}
static int mode_vehicle_target(int i,const float *position)
{
    if(mode_is_cq())return -1;
    int team=player_team(H->bots[i]),best=-1;float score=INFINITY;
    for(int f=0;f<objective_count();f++)if(objective_wanted(team,f)){
        int cover=0;for(int j=0;j<H->botCount;j++)if(j!=i && player_team(H->bots[j])==team &&
            (g_drive[j].phase || g_air[j].phase) && bot_brain(j)->targetFlag==f)cover++;
        int k=(g_rushStage-1)*2+1+f;
        float value=sqrtf(dist2(position,objective_pos(f)))+cover*300;
        if(team==2 && g_rush.objective[k].status==BM_RUSH_ARMED)value-=1000;
        if(value<score){score=value;best=f;}
    }
    return best;
}
static void rush_sync_stage(int stage,const char *reason)
{
    if(g_mode!=BM_MODE_RUSH || !g_modeProfile || !bm_rush_set_stage(&g_rush,stage,H->frame))return;
    if(stage==g_rushStage)return;
    g_rushStage=stage;g_rushAdvanceAt=H->frame?H->frame:1;
    memset(g_modeBot,0,sizeof g_modeBot);memset(g_modeFailedSpawn,0,sizeof g_modeFailedSpawn);
    memset(g_modeTeamSpawn,0,sizeof g_modeTeamSpawn);
    memset(g_fleetBase,0,sizeof g_fleetBase);memset(H->teamSpawn,0,sizeof H->teamSpawn);
    for(int t=1;t<=2;t++)memcpy(g_hqPos[t],g_modeProfile->bases[stage][t],12);
    for(int i=0;i<H->botCount;i++)if(bot_brain(i)->task==TASK_NONE){
        bot_brain(i)->targetFlag=-1;bot_brain(i)->enroute=bot_brain(i)->waiting=0;
        nav_cancel_path(i);nav_cancel_path(i+MAX_BOTS);bot_nav(i)->mode=0;
        if(g_drive[i].phase && g_drive[i].phase!=1 && !g_drive[i].manual){
            const float *vp=vehicle_pos(g_drive[i].veh,NULL);int f=vp?mode_vehicle_target(i,vp):-1;
            if(f>=0){g_drive[i].flag=f;memcpy(g_drive[i].goal,objective_pos(f),12);g_drive[i].phase=2;
                g_drive[i].n=g_drive[i].next=g_drive[i].partial=0;g_drive[i].stageCandidate=0;g_drive[i].stageActive=0;
                bot_brain(i)->targetFlag=f;}
        }
        if(g_air[i].phase){g_air[i].flag=-1;g_air[i].patrolChosen=0;g_air[i].patrolAt=0;}
    }
    bot_log("rush: routing sector %d/%d (%s); native objectives/tickets remain engine-owned",stage,g_modeProfile->stages,reason);
}
static void mode_observe_spawn(void *entity,char *player,unsigned a2,unsigned a3,unsigned a4)
{
    if(mode_is_cq()||!player||IsBadReadPtr(entity,4)||*(unsigned *)entity!=0x025bbbc0)return;
    for(int k=0;k<64;k++)if(!g_modePending[k].at){
        g_modePending[k].entity=entity;g_modePending[k].player=player;
        g_modePending[k].a2=a2;g_modePending[k].a3=a3;g_modePending[k].a4=a4;
        g_modePending[k].at=H->frame?H->frame:1;break;
    }
}
static void mode_observation_tick(void)
{
    if(mode_is_cq()||!g_modeProfile)return;
    if(g_mode==BM_MODE_RUSH && g_rush.stages!=g_modeProfile->stages){
        bm_rush_reset(&g_rush,g_modeProfile->stages,2,H->frame);
        for(int t=1;t<=2;t++)memcpy(g_hqPos[t],g_modeProfile->bases[1][t],12);
    }
    for(int k=0;k<64;k++)if(g_modePending[k].at&&H->frame-g_modePending[k].at>=10){
        char *pl=g_modePending[k].player;g_modePending[k].at=0;if(!player_exists(pl))continue;int t=player_team(pl);
        char *s=*(char **)(pl+OFF_PLAYER_SOLDIER);if(t<1||t>mode_teams()||!s||player_vehicle(pl))continue;
        float *p=(float *)(s+OFF_SOLDIER_POSITION);if(!mode_inside(p,120)||!cse_valid(g_modePending[k].entity))continue;
        // Only a successful HUMAN deployment selected through the game's
        // normal menu can confirm a later sector. Never probe future spawns
        // with live bots or infer sector completion from elapsed time.
        if(g_mode==BM_MODE_RUSH && !is_bot(pl)){
            int stage=g_rushStage;float best=35*35;
            for(int n=g_rushStage+1;n<=g_modeProfile->stages&&n<9;n++){
                const float *base=g_modeProfile->bases[n][t];
                float d=dist2(p,base);
                if(mode_base_present(n,t) && d<best && dist2(p,g_modeProfile->bases[g_rushStage][t])>100*100){best=d;stage=n;}
            }
            if(stage>g_rushStage)rush_sync_stage(stage,"confirmed human menu deployment");
        }
        if(g_mode==BM_MODE_RUSH && dist2(p,g_modeProfile->bases[g_rushStage][t])>120*120)continue;
        g_modeTeamSpawn[t].entity=g_modePending[k].entity;
        g_modeTeamSpawn[t].a2=g_modePending[k].a2;g_modeTeamSpawn[t].a3=g_modePending[k].a3;
        g_modeTeamSpawn[t].a4=g_modePending[k].a4;g_modeTeamSpawn[t].stage=g_rushStage;
        if(g_mode==BM_MODE_RUSH){H->teamSpawn[t].entity=g_modePending[k].entity;
            H->teamSpawn[t].a2=g_modePending[k].a2;H->teamSpawn[t].a3=g_modePending[k].a3;H->teamSpawn[t].a4=g_modePending[k].a4;}
    }
    if(g_mode==BM_MODE_RUSH)for(int k=1;k<=16;k++){
        void *pl=g_rush.objective[k].operatorPlayer;
        if(pl && (!player_exists(pl) || !*(void **)((char *)pl+OFF_PLAYER_SOLDIER) ||
            H->frame>=g_rush.objective[k].leaseUntil)){
            g_rush.objective[k].operatorPlayer=NULL;g_rush.objective[k].leaseUntil=0;
        }
    }
}
static int mode_spawn(char *bot)
{
    int t=player_team(bot),i=bot_index(bot);if(t<1||t>mode_teams()||i<0||!g_modeProfile)return 0;
    // Squad assignment is asynchronous for all modes, including four-team DM.
    // The same bounded wait that fixes Conquest applies here as well.
    if(spawn_wait_for_squad(bot,t))return 0;
    void *bp=H->teamBlueprint[(t-1)%2+1];
    if(!*(void **)(bot+OFF_PLAYER_BLUEPRINT)){if(!bp)return 0;((SetPtr_t)ADDR_PLAYER_SET_BLUEPRINT)(bot,bp);}
    void *ent=NULL;unsigned a2=0xffffffff,a3=1,a4=0;int slot=-1;
    if(g_modeTeamSpawn[t].entity&&cse_valid(g_modeTeamSpawn[t].entity)&&
       (g_mode!=BM_MODE_RUSH||g_modeTeamSpawn[t].stage==g_rushStage)){
        ent=g_modeTeamSpawn[t].entity;a2=g_modeTeamSpawn[t].a2;a3=g_modeTeamSpawn[t].a3;a4=g_modeTeamSpawn[t].a4;
        for(int k=0;k<g_modeSpawnCount;k++)if(g_modeSpawns[k]==ent)slot=k;
        if(slot>=0 && H->frame<g_modeFailedSpawn[slot])ent=NULL;
    }
    if(!ent){
        float best=1e30f;const float *base=t<=2?g_modeProfile->bases[g_rushStage][t]:NULL;
        for(int k=0;k<g_modeSpawnCount;k++){
            char *e=g_modeSpawns[k];if(!cse_valid(e)||spawn_team(e)!=t || H->frame<g_modeFailedSpawn[k])continue;
            float *p=spawn_data_pos(e);if(!mode_inside(p,120))continue;
            if(g_mode==BM_MODE_RUSH && (!base||!mode_base_present(g_rushStage,t)||dist2(p,base)>120*120))continue;
            float score=g_mode==BM_MODE_RUSH?dist2(p,base):(float)((k+MAX_BOTS-i+H->frame/150)%256);
            if(score<best){best=score;ent=e;slot=k;}
        }
        a2=0xffffffff;a3=1;a4=0;
    }
    if(!ent)return 0;
    if(g_mode==BM_MODE_RUSH){H->teamSpawn[t].entity=ent;H->teamSpawn[t].a2=a2;H->teamSpawn[t].a3=a3;H->teamSpawn[t].a4=a4;
        memcpy(g_hqPos[t],g_modeProfile->bases[g_rushStage][t],12);
        if(deployment_spawn(bot))return 1;
        fleet_spawn(bot); // Reserve existing nearby vehicles for a natural base respawn.
    }
    apply_kit(bot);void *s=((CseSpawn_t)ADDR_CSE_SPAWN)(ent,bot,a2,a3,a4);
    if(!s)s=*(void **)(bot+OFF_PLAYER_SOLDIER);
    if(s){g_lastSpawnedBot[i]=bot;g_lastSpawnedAt[i]=H->frame;
        bm_rush_release(&g_rush,bot);memset(&g_modeBot[i],0,sizeof g_modeBot[i]);return 1;}
    if(slot>=0)g_modeFailedSpawn[slot]=H->frame+10*30;
    g_fleet[i].vehicle=NULL;g_fleet[i].until=0;g_fleet[i].queuedAt=0;
    return 0;
}
static int rush_target(int i,const float *me)
{
    int team=player_team(H->bots[i]),best=0;float bestScore=INFINITY;
    for(int k=(g_rushStage-1)*2+1;k<=g_rushStage*2;k++){
        if(k>16 || !g_modeProfile->mcom[k].present || !bm_rush_active(&g_rush,k))continue;
        int assigned=0;
        for(int j=0;j<H->botCount;j++)if(j!=i && player_team(H->bots[j])==team &&
            *(void **)(H->bots[j]+OFF_PLAYER_SOLDIER) && g_modeBot[j].target==k)assigned++;
        float score=sqrtf(dist2(me,g_modeProfile->mcom[k].pos))+assigned*80;
        if(team==2 && g_rush.objective[k].status==BM_RUSH_ARMED)score-=1000;
        if(team==1 && g_rush.objective[k].status==BM_RUSH_ARMED)score+=40;
        if(score<bestScore){bestScore=score;best=k;}
    }
    return best;
}
static int mode_goal_clear(int i,const float *goal)
{
    for(int j=0;j<H->botCount;j++)if(j!=i && player_team(H->bots[j])==player_team(H->bots[i])){
        char *s=*(char **)(H->bots[j]+OFF_PLAYER_SOLDIER);
        if(s && dist2((float *)(s+OFF_SOLDIER_POSITION),goal)<3*3)return 0;
        if(g_modeBot[j].goalReady && dist2(g_modeBot[j].goal,goal)<3*3)return 0;
    }
    return 1;
}
static void mode_brain_tick(int i,char *soldier)
{
    if(!g_modeProfile||player_vehicle(H->bots[i]) || g_drive[i].phase || g_air[i].phase)return;
    if(g_fleet[i].vehicle && H->frame<g_fleet[i].until)return;
    float *me=(float *)(soldier+OFF_SOLDIER_POSITION);int team=player_team(H->bots[i]);
    if(g_modeBot[i].soldier!=soldier){bm_rush_release(&g_rush,H->bots[i]);memset(&g_modeBot[i],0,sizeof g_modeBot[i]);g_modeBot[i].soldier=soldier;}
    int target=g_modeBot[i].target;const float *goal=NULL;int operator=0;
    if(g_mode==BM_MODE_RUSH){
        if(!target || !bm_rush_active(&g_rush,target) || g_modeBot[i].revision!=g_rush.revision){
            bm_rush_release(&g_rush,H->bots[i]);target=rush_target(i,me);
            g_modeBot[i].target=target;g_modeBot[i].goalReady=0;g_modeBot[i].routePending=0;
            g_modeBot[i].interactAt=0;g_modeBot[i].candidate=0;g_modeBot[i].plannedAt=0;
            g_modeBot[i].revision=g_rush.revision;nav_cancel_path(i);
        }
        if(!target){bot_nav(i)->mode=0;memset(H->botMove[i],0,sizeof H->botMove[i]);return;}
        goal=g_modeProfile->mcom[target].pos;
        if(dist2(me,goal)<60*60 && bm_rush_can_interact(&g_rush,target,team) && H->frame>=g_modeBot[i].retryAt &&
           !(g_hitAt[i] && H->frame-g_hitAt[i]<2*30))
            operator=bm_rush_acquire(&g_rush,target,team,H->bots[i],H->frame,9*30);
        if(operator){
            if(!g_modeBot[i].operatorAt)g_modeBot[i].operatorAt=H->frame?H->frame:1;
            if(H->frame-g_modeBot[i].operatorAt>=45*30){
                bm_rush_release(&g_rush,H->bots[i]);operator=0;g_modeBot[i].retryAt=H->frame+10*30;
            }
        }else g_modeBot[i].operatorAt=0;
        if(g_modeBot[i].goalRole!=operator){
            g_modeBot[i].goalRole=operator;g_modeBot[i].goalReady=0;g_modeBot[i].routePending=0;
            g_modeBot[i].plannedAt=0;nav_cancel_path(i);bot_nav(i)->mode=0;
        }
        if(operator && dist2(me,goal)<1.7f*1.7f && fabsf(me[1]-goal[1])<2){
            if(!g_modeBot[i].interactAt)g_modeBot[i].interactAt=H->frame?H->frame:1;
            bot_nav(i)->mode=0;memset(H->botMove[i],0,sizeof H->botMove[i]);
            if(H->frame-g_modeBot[i].interactAt>=6*30){
                g_modeBot[i].interactAt=0;g_modeBot[i].retryAt=H->frame+10*30;
                g_modeBot[i].goalReady=0;g_modeBot[i].routePending=0;g_modeBot[i].plannedAt=0;
                bm_rush_release(&g_rush,H->bots[i]);
            }
            return;
        }
        g_modeBot[i].interactAt=0;
        // One operator approaches the panel. Other bots hold distinct checked
        // positions around it rather than all stacking on the interaction point.
        if(operator){
            if(!g_modeBot[i].goalReady || dist2(g_modeBot[i].goal,goal)>1){
                memcpy(g_modeBot[i].goal,goal,12);g_modeBot[i].goalReady=1;g_modeBot[i].routePending=0;
                g_modeBot[i].plannedAt=0;nav_cancel_path(i);
            }
        }else if(!g_modeBot[i].goalReady || (H->frame>=g_modeBot[i].guardUntil && bot_nav(i)->mode!=3)){
            if(g_modeGoalProbeFrame==H->frame)return;
            if(g_modeGoalProbeFrame!=H->frame-1)g_modeGoalProbeNext=0;
            if(i<g_modeGoalProbeNext)return;
            g_modeGoalProbeFrame=H->frame;g_modeGoalProbeNext=i+1;
            if(g_modeGoalProbeNext>=H->botCount)g_modeGoalProbeNext=0;
            float angle=(i*2.399963f)+(g_modeBot[i].candidate++%8)*0.785398f;
            float radius=team==2?8+(i%4)*3:12+(i%4)*4;
            float candidate[3]={goal[0]+sinf(angle)*radius,goal[1],goal[2]+cosf(angle)*radius},floor;
            if(!ground_below(candidate[0],candidate[2],goal[1]+4,goal[1]-4,&floor))return;
            candidate[1]=floor;
            if(!nav_snap(*nav_slot(),candidate[0],floor,candidate[2],candidate) ||
               nav_is_water(*nav_slot(),candidate[0],candidate[1],candidate[2]) ||
               fabsf(candidate[1]-goal[1])>4 || !mode_goal_clear(i,candidate))return;
            memcpy(g_modeBot[i].goal,candidate,12);g_modeBot[i].goalReady=1;
            g_modeBot[i].routePending=0;g_modeBot[i].plannedAt=0;nav_cancel_path(i);
            g_modeBot[i].guardUntil=H->frame+(10+i%7)*30;
        }
        goal=g_modeBot[i].goal;
        bot_brain(i)->targetFlag=(target-1)%2;
    }else{
        if(!g_modeBot[i].goalReady || (H->frame>=g_modeBot[i].guardUntil && bot_nav(i)->mode!=3)){
            int n=(i*7+g_modeBot[i].candidate++*11)%32;
            memcpy(g_modeBot[i].goal,g_modeProfile->patrol[n],12);g_modeBot[i].goalReady=1;
            g_modeBot[i].routePending=0;g_modeBot[i].plannedAt=0;nav_cancel_path(i);
            g_modeBot[i].guardUntil=H->frame+(8+i%5)*30;
        }
        goal=g_modeBot[i].goal;
    }
    if(H->frame>=g_modeBot[i].plannedAt && plan_budget_left()){
        if(plan_path(i,soldier,goal[0],goal[1],goal[2])){
            bot_nav(i)->mode=3;g_modeBot[i].routePending=0;
            g_modeBot[i].plannedAt=H->frame+5*30;
        }else if(g_lastPlanDeferred){
            // Preserve the exact queued destination. A previous live route
            // remains usable while a replacement is pending.
            g_modeBot[i].routePending=1;g_modeBot[i].plannedAt=H->frame+3;
        }else{
            g_modeBot[i].goalReady=0;g_modeBot[i].routePending=0;g_modeBot[i].plannedAt=H->frame+3*30;
            if(operator)bm_rush_release(&g_rush,H->bots[i]);
        }
    }
}
static void mode_reassign_idle(int i,int objective)
{
    if(g_mode!=BM_MODE_RUSH || objective<0 || objective>=2)return;
    bm_rush_release(&g_rush,H->bots[i]);
    g_modeBot[i].target=(g_rushStage-1)*2+1+objective;
    g_modeBot[i].goalReady=g_modeBot[i].routePending=g_modeBot[i].goalRole=0;
    g_modeBot[i].interactAt=g_modeBot[i].operatorAt=g_modeBot[i].plannedAt=0;
    g_modeBot[i].revision=g_rush.revision;g_modeBot[i].candidate++;
}
static void mode_apply(int i,void *input)
{
    int target=g_modeBot[i].target,team=player_team(H->bots[i]);
    char *s=*(char **)(H->bots[i]+OFF_PLAYER_SOLDIER);
    int hold=g_mode==BM_MODE_RUSH && g_modeBot[i].interactAt && g_modeProfile && target>0 && target<=16 &&
        bm_rush_can_interact(&g_rush,target,team) && g_rush.objective[target].operatorPlayer==H->bots[i] &&
        H->frame<g_rush.objective[target].leaseUntil && H->frame-g_modeBot[i].interactAt<6*30 &&
        bot_brain(i)->enabled && bot_brain(i)->task==TASK_NONE && s && !player_vehicle(H->bots[i]) &&
        dist2((float *)(s+OFF_SOLDIER_POSITION),g_modeProfile->mcom[target].pos)<1.7f*1.7f &&
        fabsf(((float *)(s+OFF_SOLDIER_POSITION))[1]-g_modeProfile->mcom[target].pos[1])<2 &&
        !(g_hitAt[i] && H->frame-g_hitAt[i]<2*30);
    if(hold||g_modeBot[i].heldInteract)((SetLevel_t)ADDR_ENTRYINPUT_SET_LEVEL)(input,EIA_INTERACT,hold?1:0);
    g_modeBot[i].heldInteract=hold;
    if(!hold && g_modeBot[i].interactAt){g_modeBot[i].interactAt=0;bm_rush_release(&g_rush,H->bots[i]);}
    if(hold){
        ((SetLevel_t)ADDR_ENTRYINPUT_SET_LEVEL)(input,EIA_THROTTLE,0);
        ((SetLevel_t)ADDR_ENTRYINPUT_SET_LEVEL)(input,EIA_STRAFE,0);
        ((SetLevel_t)ADDR_ENTRYINPUT_SET_LEVEL)(input,EIA_YAW,0);
        ((SetLevel_t)ADDR_ENTRYINPUT_SET_LEVEL)(input,EIA_PITCH,0);
        *(int *)((char *)input+OFF_INPUT_AIM_VALID)=1;
        *(float *)((char *)input+OFF_INPUT_AIM_YAW)=g_modeProfile->mcom[target].yaw;
        *(float *)((char *)input+OFF_INPUT_AIM_PITCH)=g_modeProfile->mcom[target].pitch;
    }
}
static int rush_command(const char *who,const char *arg)
{
    if(g_mode!=BM_MODE_RUSH || !g_modeProfile){chat_say("[BotMod] Rush is not active");return 1;}
    char action[32]="";int value=0;sscanf(arg,"%31s %d",action,&value);
    if(!action[0] || !_stricmp(action,"status")){
        chat_say("[BotMod] Rush sector %d/%d. Native objective event binding: pending verification.",g_rushStage,g_modeProfile->stages);
        for(int k=(g_rushStage-1)*2+1;k<=g_rushStage*2;k++)
            chat_say("[BotMod] M-COM %d: %s",k,(const char *[]){"unknown","idle","armed","destroyed"}[g_rush.objective[k].status]);
        return 1;
    }
    if(!chat_is_admin(who)){chat_say("[BotMod] only admins can synchronize Rush observations");return 1;}
    if(!_stricmp(action,"stage")){
        if(value<g_rushStage || value>g_modeProfile->stages){chat_say("[BotMod] invalid Rush sector");return 1;}
        rush_sync_stage(value,"admin confirmed active sector");return 1;
    }
    enum BMRushStatus status=!_stricmp(action,"armed")?BM_RUSH_ARMED:!_stricmp(action,"disarmed")?BM_RUSH_IDLE:
        !_stricmp(action,"destroyed")?BM_RUSH_DESTROYED:BM_RUSH_UNKNOWN;
    if(status==BM_RUSH_UNKNOWN || !bm_rush_event(&g_rush,value,status,H->frame)){
        chat_say("[BotMod] !rush status | stage <n> | armed/disarmed/destroyed <global M-COM number>");return 1;
    }
    // Destruction can end the pair before the next combat zone is active.
    // Wait for actual new deployment confirmation instead of inventing a delay.
    if(bm_rush_sector_complete(&g_rush))chat_say("[BotMod] sector objectives complete; waiting for next active deployment sector");
    return 1;
}
static void rush_trace_message(const char *name,const void *message)
{
    (void)message;
    // Until native scoring payloads have been verified, collect TYPE NAMES
    // only. Similar names or a numeric 86 in an arbitrary payload are not
    // enough evidence to mark an M-COM armed. No guessed offsets or calls.
    static const char *seen[32];static LONG epoch=-1;static int count;
    if(g_mode!=BM_MODE_RUSH || !name)return;
    if(epoch!=g_roundEpoch){epoch=g_roundEpoch;count=0;}
    if(!strstr(name,"Scor")&&!strstr(name,"StatEvent")&&!strstr(name,"Crate")&&!strstr(name,"Objective")&&!strstr(name,"LifeCounter"))return;
    for(int k=0;k<count;k++)if(!strcmp(seen[k],name))return;
    if(count<32){seen[count++]=name;bot_log("rush-native-type: %s (payload unbound; no objective transition inferred)",name);}
}
#include "deployment_native.inc"
