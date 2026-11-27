#include "air.h"
#include <ctype.h>
#include <math.h>
#include <string.h>

#define PI 3.14159265359f
static float clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static float dot(const float a[3], const float b[3]) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
static int finite3(const float v[3]) { return isfinite(v[0]) && isfinite(v[1]) && isfinite(v[2]); }
static float wrap(float x) { return remainderf(x, 2*PI); }
static void cross(const float a[3], const float b[3], float r[3])
{ r[0]=a[1]*b[2]-a[2]*b[1]; r[1]=a[2]*b[0]-a[0]*b[2]; r[2]=a[0]*b[1]-a[1]*b[0]; }

void bm_air_defaults(BMAirConfig *c)
{
    memset(c, 0, sizeof *c);
    c->jets=c->helicopters=1;
    c->landings=c->deploymentMenu=1;
    c->pilotsPerTeam=6; c->findRadius=120; c->jetSpeed=86.9444f;
    c->jetHeight=350; c->jetCeiling=600; c->chopperHeight=110; c->jetOrbit=300; c->chopperOrbit=70;
    c->waitSeconds=8; c->attackSeconds=8;
    c->yawSign=c->pitchSign=c->rollSign=1;
}
// Primary weapons and muzzle offsets from supplied VehicleData. VU part
// indexes are deliberately absent: they are not native object offsets.
static const BMAirProfile profiles[] = {
    {"F/A-18E",BM_AIR_JET,900,0,{0,0.880f,6.540f},1},
    {"A-10",BM_AIR_JET,900,0,{0,1.534f,5.110f},1},
    {"Su-25TM",BM_AIR_JET,900,0,{0,1.031f,3.853f},1},
    {"Su-35/Su-37",BM_AIR_JET,900,0,{0,1.549f,8.190f},1},
    {"F-35B",BM_AIR_JET,900,0,{-0.001f,1.025f,5.963f},1},
    {"AH-1Z",BM_AIR_ATTACK,300,0,{3.374f,0.258f,1.802f},2},
    {"Mi-28",BM_AIR_ATTACK,300,0,{0.006f,0.499f,1.427f},2},
    {"AH-6",BM_AIR_SCOUT,900,0,{0.453f,-0.062f,0.848f},1},
    {"Z-11W",BM_AIR_SCOUT,900,0,{0.495f,-0.199f,2.158f},1},
    {"Ka-60",BM_AIR_TRANSPORT,0,0,{0,0,0},3},
    {"UH-1Y",BM_AIR_TRANSPORT,0,0,{0,0,0},3}
};
const BMAirProfile *bm_air_profile(const char *name)
{
    char n[160]; unsigned j=0;
    if (!name) return NULL;
    for (unsigned i=0; name[i] && j+1<sizeof n; i++)
        if (isalnum((unsigned char)name[i])) n[j++]=(char)toupper((unsigned char)name[i]);
    n[j]=0;
    // Explicit known flyable families. AC130, MAV, UH60 and unknown aircraft
    // are not silently routed through a controller for a different airframe.
    if (strstr(n,"F16") || strstr(n,"F18") || strstr(n,"FA18")) return &profiles[0];
    if (strstr(n,"A10THUNDERBOLT") || !strcmp(n,"A10")) return &profiles[1];
    if (strstr(n,"SU25")) return &profiles[2];
    if (strstr(n,"SU35") || strstr(n,"SU37")) return &profiles[3];
    if (strstr(n,"F35B") || !strcmp(n,"F35")) return &profiles[4];
    if (strstr(n,"AH1Z")) return &profiles[5];
    if (strstr(n,"MI28")) return &profiles[6];
    if (strstr(n,"AH6LITTLEBIRD")) return &profiles[7];
    if (strstr(n,"Z11W") || strstr(n,"WZ11SPPARIS")) return &profiles[8];
    if (strstr(n,"KA60")) return &profiles[9];
    if (strstr(n,"VENOM") || strstr(n,"UH1Y")) return &profiles[10];
    return NULL;
}
int bm_air_allowed(const BMAirConfig *c, const BMAirProfile *p)
{ return c && p && (p->kind==BM_AIR_JET ? c->jets : c->helicopters); }

int bm_air_transform_valid(const float *m)
{
    if (!m) return 0;
    // Native affine vectors use xyz; their fourth SIMD lanes are never read
    // by flight control. Unused padding cannot veto a parked aircraft.
    for (int row=0;row<4;row++)for(int k=0;k<3;k++)if(!isfinite(m[row*4+k]))return 0;
    for (int i=0;i<3;i++) {
        float n=dot(m+4*i,m+4*i);
        if (n<0.8f || n>1.2f || fabsf(m[12+i])>100000) return 0;
    }
    float r[3]; cross(m,m+4,r);
    return fabsf(dot(m,m+4))<0.15f && fabsf(dot(m,m+8))<0.15f &&
           fabsf(dot(m+4,m+8))<0.15f && dot(r,m+8)>0.8f;
}
void bm_air_start(BMAirController *s, enum BMAirKind kind, int flying)
{
    memset(s,0,sizeof *s); s->kind=kind;
    s->phase=flying ? BM_FLIGHT_CRUISE : BM_FLIGHT_TAKEOFF;
    s->timer=kind==BM_AIR_JET ? 12 : 6;
}
// The reference PidController: anti-windup, clamping and integral direction reset.
// dt scaling preserves its per-update increments at our native 30-Hz cadence.
float bm_air_pid(BMAirPid *s, float e, float kp, float ki, float kd, float dt)
{
    if (!s) return 0;
    if (!isfinite(e) || !isfinite(dt) || dt<=0 || dt>0.25f) { memset(s,0,sizeof *s); return 0; }
    float scale=30*dt, inc=ki*e*scale;
    float integral=s->integral+inc;
    float out=kp*e+kd*(e-s->last)/scale+integral;
    s->last=e;
    if (out>1 || out<-1) integral-=inc;
    if (e*integral<0) integral=0;
    s->integral=clamp(integral,-2,2);
    return clamp(out,-1,1);
}
void bm_air_motion(BMAirMotion *s, const float p[3], float dt)
{
    if (!finite3(p) || !isfinite(dt) || dt<=0 || dt>0.25f) { memset(s,0,sizeof *s); return; }
    if (!s->initialized) { memcpy(s->anchor,p,12); s->initialized=1; return; }
    s->elapsed+=dt;
    if (s->elapsed<0.19f) return;
    float v[3]; for (int k=0;k<3;k++) v[k]=(p[k]-s->anchor[k])/s->elapsed;
    // Teleports / stale transforms cannot become a 1000-m/s flight estimate.
    if (dot(v,v)>400*400) { memset(s->velocity,0,12); s->ready=0; }
    else {
        for (int k=0;k<3;k++) s->velocity[k]=s->ready ? 0.6f*s->velocity[k]+0.4f*v[k] : v[k];
        s->ready=1;
    }
    memcpy(s->anchor,p,12); s->elapsed=0;
}
int bm_air_intercept(const float origin[3],const float target[3],const float v[3],
                     float speed,float gravity,float aim[3],float *time)
{
    if (!origin || !target || !v || !aim || !finite3(origin) || !finite3(target) || !finite3(v) || !isfinite(speed) ||
        speed<=0 || !isfinite(gravity) || gravity<0) return 0;
    float r[3]; for (int k=0;k<3;k++) r[k]=target[k]-origin[k];
    double a=(double)dot(v,v)-(double)speed*speed, b=2.0*dot(r,v), c=dot(r,r), t=-1;
    // Guard the degenerate/negative-root cases missing in the Lua quadratic.
    if (fabs(a)<0.0001) { if (fabs(b)>0.0001) t=-c/b; else if (c<0.0001) t=0; }
    else {
        double discriminant=b*b-4*a*c;
        if (discriminant>=0) {
            double root=sqrt(discriminant), t1=(-b-root)/(2*a), t2=(-b+root)/(2*a);
            if (t1>=0) t=t1;
            if (t2>=0 && (t<0 || t2<t)) t=t2;
        }
    }
    if (t<0 || !isfinite(t) || t>5) return 0;
    for (int k=0;k<3;k++) aim[k]=target[k]+v[k]*(float)t;
    aim[1]+=0.5f*gravity*(float)(t*t);
    if (time) *time=(float)t;
    return finite3(aim);
}
int bm_air_deviation(const BMAirObservation *o,const float target[3],float *yaw,float *pitch)
{
    float to[3], c[3];
    for (int k=0;k<3;k++) to[k]=target[k]-o->position[k];
    float len=sqrtf(dot(to,to));
    if (!isfinite(len) || len<0.001f) { *yaw=*pitch=0; return 0; }
    for (int k=0;k<3;k++) to[k]/=len;
    cross(o->forward,to,c);
    *yaw=atan2f(dot(c,o->up),clamp(dot(o->forward,to),-1,1));
    *pitch=asinf(clamp(dot(c,o->right),-1,1));
    return isfinite(*yaw) && isfinite(*pitch);
}
static void recover(BMAirController *s,int air)
{
    s->phase=BM_FLIGHT_RECOVER; s->timer=air ? 4 : 6;
    memset(&s->yaw,0,sizeof s->yaw); memset(&s->tilt,0,sizeof s->tilt);
    memset(&s->roll,0,sizeof s->roll); s->attackTime=0; s->shotTime=0;
}
int bm_air_step(BMAirController *s,const BMAirProfile *p,const BMAirConfig *c,
                const BMAirObservation *o,float dt,BMAirOutput *out)
{
    if (!out) return 0;
    memset(out,0,sizeof *out);
    if (!s || !p || !c || !o) return 0;
    float matrix[16]={0}; memcpy(matrix,o->right,12); memcpy(matrix+4,o->up,12);
    memcpy(matrix+8,o->forward,12); memcpy(matrix+12,o->position,12); matrix[15]=1;
    if (!p || !bm_air_transform_valid(matrix) || !finite3(o->goal) || !finite3(o->velocity) ||
        !isfinite(dt) || dt<=0 || dt>0.25f ||
        !isfinite(o->obstacleDistance) ||
        (o->groundValid && !isfinite(o->groundY)) ||
        (o->aheadGroundValid && !isfinite(o->aheadGroundY))) return 0;
    int jet=p->kind==BM_AIR_JET;
    float clearance=o->groundValid ? o->position[1]-o->groundY : 1000;
    float speed=sqrtf(dot(o->velocity,o->velocity));
    int landing=!jet && o->landing && p->kind==BM_AIR_TRANSPORT;
    float groundMinimum=jet ? 60 : (landing ? 0.6f : o->pickup ? 3 : 20);
    int hazard=(o->groundValid && clearance<groundMinimum && s->phase!=BM_FLIGHT_TAKEOFF) ||
               (o->obstacleDistance>0 && o->obstacleDistance<fmaxf(20,speed*2));
    float goal[3]; memcpy(goal,o->goal,12);
    if (o->groundValid) goal[1]=fmaxf(goal[1],o->groundY+groundMinimum+(landing?0.5f:o->pickup?1:20));
    if (o->aheadGroundValid) goal[1]=fmaxf(goal[1],o->aheadGroundY+groundMinimum+(landing?0.5f:o->pickup?1:20));
    float ceiling=fmaxf(o->goal[1]+50,o->goal[1]+c->jetCeiling-c->jetHeight);
    if (o->groundValid) ceiling=fmaxf(ceiling,o->groundY+groundMinimum+60);
    if (o->aheadGroundValid) ceiling=fmaxf(ceiling,o->aheadGroundY+groundMinimum+60);
    int aboveCeiling=jet && o->position[1]>ceiling;
    if (jet) goal[1]=fminf(goal[1],ceiling-25);
    if (s->phase==BM_FLIGHT_TAKEOFF || s->phase==BM_FLIGHT_RECOVER) {
        s->timer-=dt;
        if (s->timer<=0 && (!o->groundValid || clearance>groundMinimum)) s->phase=BM_FLIGHT_CRUISE;
        if (jet && (aboveCeiling || (s->phase==BM_FLIGHT_TAKEOFF && clearance>=100 && speed>=35))) s->phase=BM_FLIGHT_CRUISE;
    }
    float muzzle[3];
    for (int k=0;k<3;k++) muzzle[k]=o->position[k]+o->right[k]*p->muzzle[0]+o->up[k]*p->muzzle[1]+o->forward[k]*p->muzzle[2];
    float range=0,pitchToTarget=0;
    int tracking=c->weapons && p->speed>0 && o->targetValid && finite3(o->target) && finite3(o->targetVelocity) &&
        bm_air_intercept(muzzle,o->target,o->targetVelocity,p->speed,p->gravity,out->aim,NULL);
    int attack=tracking && o->targetVisible,approach=0;
    if(tracking){
        float d[3];for(int k=0;k<3;k++)d[k]=o->target[k]-o->position[k];
        range=sqrtf(dot(d,d));pitchToTarget=atan2f(d[1],hypotf(d[0],d[2]));
        // Pursuit is independent of weapon visibility/range. LOS and a safe
        // firing cone still gate every shot. Helicopters back off from a target
        // underneath instead of perpetually circling above an unshootable cone.
        if(!o->targetVisible || range>(jet?2000:700) || range<(jet?(o->targetAir?30:100):40)){attack=0;approach=1;}
        if(!o->targetAir && (o->position[1]-o->target[1]<(jet?80:20) || fabsf(pitchToTarget)>(jet?0.65f:PI/6))){attack=0;approach=1;}
        if(!jet && pitchToTarget>0.5f){attack=0;approach=1;}
        if(jet){
            float heading=atan2f(o->forward[0],o->forward[2]);
            float toward=atan2f(out->aim[0]-o->position[0],out->aim[2]-o->position[2]);
            if(fabsf(wrap(toward-heading))>1.05f){attack=0;approach=1;}
        }
        if(aboveCeiling){attack=approach=0;}
    }
    if(hazard){if(s->phase!=BM_FLIGHT_RECOVER)recover(s,0);attack=approach=0;}
    if(s->phase==BM_FLIGHT_ATTACK && (!attack || s->attackTime>=c->attackSeconds)){
        if(approach && !hazard){s->phase=BM_FLIGHT_APPROACH;s->attackTime=s->shotTime=0;}
        else recover(s,s->lastTargetAir);
    }
    if(approach && (s->phase==BM_FLIGHT_CRUISE || s->phase==BM_FLIGHT_APPROACH))s->phase=BM_FLIGHT_APPROACH;
    if(!approach && !attack && s->phase==BM_FLIGHT_APPROACH)s->phase=BM_FLIGHT_CRUISE;
    if(attack && (s->phase==BM_FLIGHT_CRUISE || s->phase==BM_FLIGHT_APPROACH)){s->phase=BM_FLIGHT_ATTACK;s->attackTime=s->shotTime=0;}
    int attacking=s->phase==BM_FLIGHT_ATTACK && attack;
    if (attacking) { s->attackTime+=dt; s->lastTargetAir=o->targetAir; }
    if (s->phase==BM_FLIGHT_TAKEOFF || s->phase==BM_FLIGHT_RECOVER) {
        // The old position+70-up goal moved upward every frame and could keep
        // the jet climbing indefinitely. Use a finite cruise/recovery height.
        float len=hypotf(o->forward[0],o->forward[2]);
        float fx=len>0.05f ? o->forward[0]/len : 0, fz=len>0.05f ? o->forward[2]/len : 1;
        if (jet) {
            goal[0]=o->position[0]+fx*350; goal[2]=o->position[2]+fz*350;
            float safe=o->groundValid ? o->groundY+120 : goal[1];
            goal[1]=fminf(ceiling-25,fmaxf(goal[1],safe));
        } else if (s->phase==BM_FLIGHT_TAKEOFF) {
            goal[0]=o->position[0]; goal[2]=o->position[2];
        }
    }
    if(s->phase==BM_FLIGHT_APPROACH && approach){
        memcpy(goal,out->aim,12);
        goal[1]=jet?fminf(o->goal[1],ceiling-25):o->goal[1];
        if(!o->targetAir && (fabsf(pitchToTarget)>(jet?0.65f:PI/6) || range<(jet?150:80))){
            float dx=o->position[0]-o->target[0],dz=o->position[2]-o->target[2],horizontal=hypotf(dx,dz);
            float standOff=jet?fmaxf(650,fabsf(o->position[1]-o->target[1])/tanf(0.45f)):
                fmaxf(180,fabsf(o->position[1]-o->target[1])/tanf(0.35f));
            if(horizontal<1){dx=-o->forward[0];dz=-o->forward[2];horizontal=fmaxf(0.1f,hypotf(dx,dz));}
            goal[0]=o->target[0]+dx/horizontal*standOff;goal[2]=o->target[2]+dz/horizontal*standOff;
        }
        if(o->groundValid)goal[1]=fmaxf(goal[1],o->groundY+groundMinimum+20);
        if(o->aheadGroundValid)goal[1]=fmaxf(goal[1],o->aheadGroundY+groundMinimum+20);
    }
    const float *aim=attacking ? out->aim : goal;
    float roll=atan2f(o->right[1],o->up[1]), pitch=asinf(clamp(o->forward[1],-1,1));
    if (jet) {
        bm_air_deviation(o,aim,&out->yawError,&out->pitchError);
        float dx=aim[0]-o->position[0],dz=aim[2]-o->position[2],horizontal=hypotf(dx,dz);
        float heading=atan2f(o->forward[0],o->forward[2]);
        float headingError=horizontal>1 ? wrap(atan2f(dx,dz)-heading) : 0;
        float desiredPitch=atan2f(aim[1]-o->position[1],fmaxf(100,horizontal));
        desiredPitch=clamp(desiredPitch,attacking ? -0.65f : -0.20f,attacking ? 0.55f : 0.25f);
        if (fabsf(headingError)>1.2f && !attacking) desiredPitch=clamp(desiredPitch,-0.12f,0.12f);
        if (s->phase==BM_FLIGHT_TAKEOFF) desiredPitch=fmaxf(0,desiredPitch);
        if (aboveCeiling) desiredPitch=-0.20f;
        if (hazard) desiredPitch=fmaxf(desiredPitch,0.30f);
        float desiredRoll=-clamp(headingError*0.85f,-1.0f,1.0f);
        if (fabsf(roll)>1.2f || hazard || aboveCeiling) desiredRoll=0;
        out->roll=clamp(wrap(desiredRoll-roll)*2,-1,1);
        // World flight-path pitch remains signed even when the waypoint is
        // behind the aircraft; cross-product asin lost that hemisphere.
        // Translate the finite world guidance direction into body axes as
        // The reference does. World pitch alone loses the elevator needed in a bank.
        float guideYaw=heading+clamp(headingError,-1.0f,1.0f);
        float guide[3]={o->position[0]+sinf(guideYaw)*250,
            o->position[1]+tanf(desiredPitch)*250,o->position[2]+cosf(guideYaw)*250};
        float bodyYaw,bodyPitch;bm_air_deviation(o,guide,&bodyYaw,&bodyPitch);
        out->pitch=clamp(bodyPitch*3,-1,1);
        if(aboveCeiling && !hazard)out->pitch=clamp((pitch-desiredPitch)*3,-1,1)*(cosf(roll)<0 ? -1 : 1);
        // The reference JetControl uses +deviation for rudder. Helicopters retain
        // their separate -PID yaw controller; this is not a global sign flip.
        out->yaw=clamp(bodyYaw*0.35f,-0.5f,0.5f);
        float throttle=bm_air_pid(&s->throttle,c->jetSpeed-speed,3,0.05f,0.2f,dt);
        out->throttle=fmaxf(0,throttle); out->brake=fmaxf(0,-throttle);
        if (!o->velocityValid || s->phase==BM_FLIGHT_TAKEOFF || hazard) { out->throttle=1; out->brake=0; }
        // Do not haul the nose up before there is runway speed.
        if (s->phase==BM_FLIGHT_TAKEOFF && speed<35 && out->pitch<0) out->pitch=speed>20 ? -0.15f : 0;
        if (hazard && pitch<0.3f) out->pitch=-1;
    } else {
        float dx=aim[0]-o->position[0], dz=aim[2]-o->position[2], distance=hypotf(dx,dz);
        float heading=atan2f(o->forward[0],o->forward[2]);
        out->yawError=distance>0.1f ? wrap(atan2f(dx,dz)-heading) : 0;
        float desiredPitch;
        if (attacking) desiredPitch=atan2f(aim[1]-o->position[1],distance);
        else {
            float forwardSpeed=dot(o->velocity,o->forward);
            // Keep the -0.35 cruise tilt; level/brake near a hover goal,
            // during a tight yaw turn, or above the practical cruise speed.
            desiredPitch=clamp(-0.35f*clamp(distance/80,0,1)+fmaxf(0,forwardSpeed-15)*0.02f,-0.35f,0.25f);
            desiredPitch*=clamp(1-fabsf(out->yawError)/1.5f,0,1);
            if(landing){
                float local=dx*o->forward[0]+dz*o->forward[2];
                desiredPitch=clamp(-local*0.015f+forwardSpeed*0.05f,-0.25f,0.25f);
                if(distance<2)out->yawError=0;
            }
            if (s->phase==BM_FLIGHT_TAKEOFF || hazard) desiredPitch=0;
        }
        out->pitchError=desiredPitch-pitch;
        out->yaw=-bm_air_pid(&s->yaw,out->yawError,5,0.05f,0.2f,dt);
        out->pitch=-bm_air_pid(&s->tilt,out->pitchError,6,0.1f,0.2f,dt);
        float bank=fabsf(out->yawError)>0.15f ? (out->yawError>0 ? -0.1f : 0.1f) : 0;
        if(landing){
            float side=dx*o->right[0]+dz*o->right[2],sideSpeed=dot(o->velocity,o->right);
            bank=clamp(-side*0.015f+sideSpeed*0.04f,-0.18f,0.18f);
        }
        out->roll=bm_air_pid(&s->roll,bank-roll,6,0.1f,0.2f,dt);
        // Height error is normalized and damped by measured vertical speed.
        // The Lua controller lacks this damping; direct metres saturate here.
        float heightError=(goal[1]-o->position[1])*0.03f-o->velocity[1]*0.12f;
        out->throttle=clamp(0.5f+bm_air_pid(&s->throttle,heightError,3,0.05f,0.2f,dt),0,1);
        out->brake=0;
        if (hazard && o->velocity[1]<5) out->throttle=1;
    }
    float tolerance=jet ? 0.2f : 0.15f;
    int ready=attacking && !hazard && fabsf(out->yawError)<tolerance && fabsf(out->pitchError)<tolerance;
    // Plane cycle: 0.3 s pause / 1.3 s firing, as in VehicleAttacking.
    // Helicopter cycle: 0.3 s pause / 0.3 s firing (deterministic modifier 1).
    if (attacking) s->shotTime=fmodf(s->shotTime+dt,jet ? 1.6f : 0.6f);
    else s->shotTime=0;
    out->fire=ready && s->shotTime>=0.3f;
    out->attacking=attacking; out->recovering=s->phase==BM_FLIGHT_RECOVER;
    out->yaw=clamp(out->yaw*c->yawSign,-1,1);
    out->pitch=clamp(out->pitch*c->pitchSign,-1,1);
    out->roll=clamp(out->roll*c->rollSign,-1,1);
    return 1;
}
