// Complete an escape before a queued route can take control. Every reverse
// step checks the rear corridor; retained crew never receive blind throttle.
static int drive_reverse_tick(int i,DriveState *d,const float *vp)
{
    if((d->phase!=2 && d->phase!=3 && d->phase!=10) || vehicle_is_boat(d->veh) || (H->frame>=d->reverseUntil && H->frame>=d->backOutUntil))return 0;
    float *xf=vehicle_xf(d->veh);if(!xf)return 0;
    float length=hypotf(xf[8],xf[10]);if(length<0.1f)return 0;
    float back[3]={vp[0]-xf[8]/length*2.5f,vp[1],vp[2]-xf[10]/length*2.5f};
    if(!tactic_segment(i,vp,back)){
        d->reverseUntil=d->backOutUntil=0;d->awayOn=0;
        d->phase=2;nav_cancel_path(i+MAX_BOTS);
        memset(H->botMove[i],0,sizeof H->botMove[i]);
        diagnostic_note(i,"rear blocked; cancels reverse and replans with crew seated",d->veh);
        return 1;
    }
    float heading=atan2f(xf[8],xf[10]);
    float want=d->awayOn?d->awayHeading:
        (d->next>=0 && d->next<d->n?atan2f(d->pts[d->next*3]-vp[0],d->pts[d->next*3+2]-vp[2]):heading);
    float error=remainderf(want-heading,6.2831853f);
    H->botMove[i][0]=-0.55f;H->botMove[i][1]=0;
    H->botMove[i][2]=H->frame<d->backOutUntil?0:fmaxf(-1,fminf(1,error*1.5f));
    d->checkAt=H->frame;memcpy(d->lastPos,vp,12);
    return 1;
}
