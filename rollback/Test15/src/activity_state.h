#pragma once
// Independent clocks: task changes, route retries and reversing cannot claim
// physical progress. These are module-owned, not part of the host brain ABI.
typedef struct ActivityState {
    char *soldier,*vehicle;
    float position[3],travelAnchor[3],escape[3];
    unsigned progressAt,travelAt,actionAt,absentAt,escapeUntil;
    int candidate,attempts;
} ActivityState;
static ActivityState g_activity[MAX_BOTS];
static unsigned g_activityProbeFrame,g_activityRetireAt;
static int activity_grid_tick(int i,char *soldier);
