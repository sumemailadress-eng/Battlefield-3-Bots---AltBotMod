// Independent of traffic/crew/routing timers: none of those can refresh a
// motion watchdog without ACTUAL movement. Recover a stalled automatic driver.
static int drive_progress_tick(int i,DriveState *d,const float *position)
{
    if(d->manual || (d->phase!=2 && d->phase!=3 && d->phase!=8 && d->phase!=10))return 0;
    if(!d->progressAt || dist2(position,d->progressPosition)>3*3){
        memcpy(d->progressPosition,position,12);d->progressAt=H->frame?H->frame:1;return 0;
    }
    if(H->frame-d->progressAt<15*30)return 0;
    if(!tactic_probe_budget())return 0;
    int boat=vehicle_is_boat(d->veh);
    NavGrid *grid=*nav_slot();const unsigned char *mask=boat?boat_mask():drive_mask();
    if(!grid || !mask){
        float exit[3];
        if(!boat && drive_live_exit(i,d,position,exit)){
            nav_cancel_path(i+MAX_BOTS);memcpy(d->pts,exit,12);d->n=1;d->next=0;d->partial=1;d->phase=3;
            d->at=d->checkAt=H->frame;d->progressAt=H->frame;memcpy(d->lastPos,position,12);
            diagnostic_note(i,"missing driving cache: takes a live checked hull-width exit",d->veh);return 1;
        }
        return 0;
    }
    nav_cancel_path(i+MAX_BOTS);
    nav_set_path_owner(i+MAX_BOTS);nav_set_path_mask(mask);
    nav_set_vehicle_width(bm_vehicle_profile(vehicle_name(d->veh))->halfWidth+0.15f);
    nav_set_vehicle_avoid(NULL,0);
    float heading=atan2f(d->goal[0]-position[0],d->goal[2]-position[2]),point[3];
    static const float angles[]={0,0.7f,-0.7f,1.4f,-1.4f,2.4f,-2.4f,3.14159265f};
    int found=0;
    for(int k=0;k<8 && !found;k++){
        float x=position[0]+sinf(heading+angles[k])*10,z=position[2]+cosf(heading+angles[k])*10;
        if(!nav_drive_near(grid,mask,x,position[1],z,2,point) || fabsf(point[1]-position[1])>3 || dist2(position,point)<4*4 ||
           (boat && !nav_is_water(grid,point[0],point[1],point[2])))continue;
        found=nav_direct_route(grid,drive_nav_ray,position,point);
    }
    nav_set_path_mask(NULL);nav_set_vehicle_width(1.5f);nav_set_path_owner(-1);
    if(!found && !boat)found=drive_live_exit(i,d,position,point);
    d->progressAt=H->frame;memcpy(d->progressPosition,position,12);
    d->pickupUntil=0;d->pickupAskAt=H->frame;d->trafficSince=0;d->trafficWait=0;
    d->trafficLeaseBackoff=H->frame+5*30;d->routeRetryAt=0;d->routeFailures=0;
    d->reverseUntil=d->backOutUntil=0;d->reroutes=d->stuckCount=d->nudges=0;
    d->stageActive=d->stageCandidate=0;
    if(found){
        memcpy(d->pts,point,12);d->n=1;d->next=0;d->partial=1;d->phase=3;
        d->at=d->checkAt=H->frame;memcpy(d->lastPos,position,12);
        diagnostic_note(i,"15 s without motion: drives a checked clear exit then resumes enemy objective",d->veh);
    }else{
        d->phase=2;d->at=H->frame;memset(d->failedFlagUntil,0,sizeof d->failedFlagUntil);
        diagnostic_note(i,"15 s without motion: blocked exits; requests another checked route",d->veh);
    }
    return found;
}
