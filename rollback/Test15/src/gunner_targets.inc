// Shared native gunner selection. Main guns favor nearby ground threats over
// distant aircraft; scores include distance and retain a modest aim hysteresis.
static void gunner_pick_target(int i,const float *gp)
{
    char *pl=H->bots[i],*own=g_gunVeh[i],*bestPl=NULL,*bestVeh=NULL;
    int team=player_team(pl);const BMVehicleProfile *profile=bm_vehicle_profile(vehicle_name(own));
    float bestScore=INFINITY,bestDistance=0,bestHeight=0,currentScore=INFINITY;
    char **vehs; int n=vehicle_list(&vehs);
    for (int k=0;k<n;k++) {
        char *v=vehs[k]; int vt=0;
        if (v==own || !vehicle_ok(v) || !vehicle_occupied(v)) continue;
        float *tp=vehicle_pos(v,&vt);
        char *crew=vehicle_occupant(v);
        if (crew) vt=player_team(crew);
        if (!tp || !vt || vt==team) continue;
        float d=sqrtf(dist2(tp,gp)+(tp[1]-gp[1])*(tp[1]-gp[1]));
        float aim[3]={tp[0],tp[1]+1,tp[2]};
        float score=bm_vehicle_target_score(profile,bm_air_profile(vehicle_name(v)) ? BM_TARGET_AIR : BM_TARGET_GROUND,d);
        if (d>=GUN_VEHICLE_RANGE || (score>=bestScore && g_gunTargetVeh[i]!=v) || !gun_can_see(gp,aim,1)) continue;
        if (g_gunTargetVeh[i]==v) currentScore=score;
        if (score<bestScore) { bestScore=score; bestDistance=d; bestVeh=v; bestPl=vehicle_occupant(v); }
    }
    char *pm=player_manager(); void **arr=NULL; unsigned count=0;
    if (pm) { memcpy(&arr,pm+0xac,sizeof arr); memcpy(&count,pm+8,sizeof count); }
    for (unsigned k=0;arr && k<count && k<64;k++) {
        char *t=arr[k],*ts;
        if (!t || player_team(t)==team || player_vehicle(t) || !(ts=*(char **)(t+OFF_PLAYER_SOLDIER)) ||
            *(float *)(ts+OFF_SOLDIER_HEALTH)<=0) continue;
        float *tp=(float *)(ts+OFF_SOLDIER_SPAWN_POSITION);
        float d=sqrtf(dist2(tp,gp)+(tp[1]-gp[1])*(tp[1]-gp[1]));
        if (d>=GUN_INFANTRY_RANGE) continue;
        float score=bm_vehicle_target_score(profile,player_is_engineer(t) ? BM_TARGET_ENGINEER : BM_TARGET_INFANTRY,d);
        if (score>=bestScore && (g_gunTargetVeh[i] || g_gunTarget[i]!=t)) continue;
        float h=gun_clear_height(gp,tp); if (h<0) continue;
        if (!g_gunTargetVeh[i] && g_gunTarget[i]==t) currentScore=score;
        if (score<bestScore) { bestScore=score; bestDistance=d; bestVeh=NULL; bestPl=t; bestHeight=h; }
    }
    if (isfinite(currentScore) && currentScore<=bestScore+50 && gunner_target_ok(i,gp)) return;
    if (bestVeh==g_gunTargetVeh[i] && bestPl==g_gunTarget[i]) return;
    if (bestVeh || bestPl) {
        bot_log("gunner: %s engages %s%s at %.0f m (threat score %.0f)",pl+OFF_PLAYER_ONLINE_NAME,
            bestPl ? bestPl+OFF_PLAYER_ONLINE_NAME : "a vehicle",bestVeh ? " (vehicle)" : "",bestDistance,bestScore);
        if (bestPl) bot_spot(pl,bestPl);
    }
    g_gunAimH[i]=bestHeight; g_gunBurstAt[i]=H->frame; g_gunLostAt[i]=0;
    g_gunTarget[i]=bestPl; g_gunTargetVeh[i]=bestVeh;
}
