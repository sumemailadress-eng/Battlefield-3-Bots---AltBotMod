// A confirmed visible ground target is a firing position, not a point to
// drive into. Aircraft do not stop a tank's objective journey.
static int drive_combat_hold(int i,DriveState *d,const float *vp)
{
    if(g_armor[i].job!=ARMOR_NORMAL || d->manual || !g_enhanced.driverWeapons || !bm_armored(bm_vehicle_profile(vehicle_name(d->veh))) ||
       g_gunVeh[i]!=d->veh || !g_gunWeapon[i] || g_gunLostAt[i] ||
       H->frame<d->reverseUntil || H->frame<d->backOutUntil)return 0;
    char *target=g_gunTargetVeh[i],*soldier=NULL;float *tp=NULL;
    if(target){
        if(!vehicle_ok(target) || !vehicle_occupied(target) || bm_air_profile(vehicle_name(target)))return 0;
        char *crew=vehicle_occupant(target);if(!crew || player_team(crew)==player_team(H->bots[i]))return 0;
        tp=vehicle_pos(target,NULL);
    }else if(g_gunTarget[i] && player_exists(g_gunTarget[i]) && !player_vehicle(g_gunTarget[i]) &&
             player_team(g_gunTarget[i])!=player_team(H->bots[i])){
        soldier=*(char **)(g_gunTarget[i]+OFF_PLAYER_SOLDIER);
        if(soldier && *(float *)(soldier+OFF_SOLDIER_HEALTH)>0)tp=(float *)(soldier+OFF_SOLDIER_SPAWN_POSITION);
    }
    if(!tp)return 0;
    float distance=sqrtf(dist2(vp,tp));
    if(distance<=(target?35.0f:25.0f) || distance>=bm_gun_range(&g_enhanced,bm_vehicle_profile(vehicle_name(d->veh)),!target)){
        d->combatHoldAt=0;return 0;
    }
    if(H->frame<d->combatAdvanceUntil)return 0;
    if(!d->combatHoldAt)d->combatHoldAt=H->frame?H->frame:1;
    if(H->frame-d->combatHoldAt>=3*30){
        d->combatHoldAt=0;d->combatAdvanceUntil=H->frame+5*30;return 0;
    }
    return 1;
}
