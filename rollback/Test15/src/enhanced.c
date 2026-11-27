#include "enhanced.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <stdint.h>

static float clampf(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }
static int equal_ci(const char *a, const char *b)
{
    while (*a && *b) {
        if (tolower((unsigned char)*a++) != tolower((unsigned char)*b++)) return 0;
    }
    return !*a && !*b;
}
void bm_defaults(BMConfig *c)
{
    memset(c, 0, sizeof *c);
    c->driving = c->light = c->boats = c->ballisticAim = 1;
    c->returnToBase = 1; c->groundDriversPerTeam = 16; c->returnMeters = 3000;
    c->passengerTakeover = 1;
    c->minTrip = 250; c->findRadius = 80; c->squadRadius = 90; c->stopShort = 55;
    c->humanRadius = 5;
    c->lightMaxSpeed = 34; c->boatMaxSpeed = 22;
    c->tankMaxSpeed = 16; c->ifvMaxSpeed = 20;
    c->stuckSeconds = 3; c->bailHealth = 0.1f;
    c->steerKp = 1.5f; c->steerKd = 0.08f;
    c->infantryRange = 180; c->reconRange = 320; c->reactionSeconds = 0.20f;
    c->infantryAimMargin = 0.20f; c->armorRange = 650; c->armorInfantryRange = 300;
    c->weaponVariety = c->weaponAttachments = 1;
    c->weaponHandling = c->armorTactics = c->armorEscort = c->traffic = c->diagnostics = 1;
    c->driveStages=1;
    c->armorRepairHealth = 0.35f; c->armorTacticMeters = 70; c->trafficSpacing = 14;
    bm_air_defaults(&c->air);
}
int bm_set(BMConfig *c, const char *key, const char *value)
{
    static const struct { const char *name; size_t offset; int boolean; float lo, hi; } keys[] = {
#define BOOL_KEY(name, field) {name, offsetof(BMConfig, field), 1, 0, 1}
#define FLOAT_KEY(name, field, lo, hi) {name, offsetof(BMConfig, field), 0, lo, hi}
#define INT_KEY(name, field, lo, hi) {name, offsetof(BMConfig, field), 2, lo, hi}
#define SIGN_KEY(name, field) {name, offsetof(BMConfig, field), 3, -1, 1}
        BOOL_KEY("Driving", driving), BOOL_KEY("LightVehicles", light), BOOL_KEY("Boats", boats),
        BOOL_KEY("ReturnToBase", returnToBase), INT_KEY("GroundDriversPerTeam", groundDriversPerTeam, 1, 32),
        BOOL_KEY("PassengerTakeover", passengerTakeover),
        FLOAT_KEY("VehicleReturnMeters", returnMeters, 100, 6000),
        BOOL_KEY("ArmoredVehicles", armored), BOOL_KEY("DriverWeapons", driverWeapons),
        BOOL_KEY("SmoothSteering", smoothSteering), BOOL_KEY("BallisticAim", ballisticAim),
        FLOAT_KEY("MinimumTripMeters", minTrip, 25, 2000),
        FLOAT_KEY("FindVehicleMeters", findRadius, 5, 250),
        FLOAT_KEY("SquadVehicleMeters", squadRadius, 5, 250),
        FLOAT_KEY("DismountMeters", stopShort, 20, 150),
        FLOAT_KEY("ReserveHumanMeters", humanRadius, 0, 100),
        FLOAT_KEY("LightSpeedMps", lightMaxSpeed, 3, 45),
        FLOAT_KEY("BoatSpeedMps", boatMaxSpeed, 3, 35),
        FLOAT_KEY("TankSpeedMps", tankMaxSpeed, 2, 20),
        FLOAT_KEY("IfvSpeedMps", ifvMaxSpeed, 2, 25),
        FLOAT_KEY("StuckSeconds", stuckSeconds, 1, 15),
        FLOAT_KEY("BailHealthFraction", bailHealth, 0.05f, 0.5f),
        FLOAT_KEY("SteerKp", steerKp, 0.2f, 4),
        FLOAT_KEY("SteerKd", steerKd, 0, 0.5f),
        FLOAT_KEY("InfantryEngageMeters", infantryRange, 40, 300),
        FLOAT_KEY("ReconEngageMeters", reconRange, 80, 500),
        FLOAT_KEY("InfantryReactionSeconds", reactionSeconds, 0.1f, 2),
        FLOAT_KEY("InfantryAimMarginMeters", infantryAimMargin, 0.08f, 0.5f),
        FLOAT_KEY("ArmorEngageMeters", armorRange, 150, 1000),
        FLOAT_KEY("ArmorInfantryMeters", armorInfantryRange, 80, 450),
        BOOL_KEY("WeaponVariety", weaponVariety), BOOL_KEY("WeaponAttachments", weaponAttachments),
        BOOL_KEY("WeaponHandling", weaponHandling), BOOL_KEY("ArmorTactics", armorTactics),
        BOOL_KEY("DriveInStages",driveStages),
        BOOL_KEY("ArmorInfantrySupport", armorEscort), BOOL_KEY("TrafficManagement", traffic),
        BOOL_KEY("VehicleDiagnostics", diagnostics),
        FLOAT_KEY("ArmorRepairHealthFraction", armorRepairHealth, 0.15f, 0.65f),
        FLOAT_KEY("ArmorTacticMeters", armorTacticMeters, 25, 120),
        FLOAT_KEY("ConvoySpacingMeters", trafficSpacing, 8, 35),
        BOOL_KEY("Jets", air.jets), BOOL_KEY("Helicopters", air.helicopters),
        BOOL_KEY("AircraftWeapons", air.weapons), BOOL_KEY("TransportDrops", air.transportDrops),
        BOOL_KEY("AircraftCountermeasures", air.countermeasures),
        BOOL_KEY("TransportLandings", air.landings), BOOL_KEY("LearnAircraftDeployment", air.deploymentMenu),
        BOOL_KEY("AircraftDebug", air.debug),
        INT_KEY("AirPilotsPerTeam", air.pilotsPerTeam, 1, 6),
        FLOAT_KEY("AircraftFindMeters", air.findRadius, 10, 250),
        FLOAT_KEY("JetCruiseMps", air.jetSpeed, 60, 130),
        FLOAT_KEY("JetHeightMeters", air.jetHeight, 150, 600),
        FLOAT_KEY("JetCeilingMeters", air.jetCeiling, 200, 1200),
        FLOAT_KEY("ChopperHeightMeters", air.chopperHeight, 40, 250),
        FLOAT_KEY("JetOrbitMeters", air.jetOrbit, 150, 600),
        FLOAT_KEY("ChopperOrbitMeters", air.chopperOrbit, 30, 150),
        FLOAT_KEY("AircraftWaitSeconds", air.waitSeconds, 0.5f, 25),
        FLOAT_KEY("AircraftAttackSeconds", air.attackSeconds, 2, 15),
        SIGN_KEY("AirYawSign", air.yawSign), SIGN_KEY("AirPitchSign", air.pitchSign),
        SIGN_KEY("AirRollSign", air.rollSign)
#undef BOOL_KEY
#undef FLOAT_KEY
#undef INT_KEY
#undef SIGN_KEY
    };
    for (size_t k = 0; k < sizeof keys / sizeof keys[0]; k++) {
        if (!equal_ci(key, keys[k].name)) continue;
        char *end;
        errno = 0;
        float v = strtof(value, &end);
        if (end == value || errno || !isfinite(v)) return -1;
        while (isspace((unsigned char)*end)) end++;
        int type = keys[k].boolean;
        if (*end || v < keys[k].lo || v > keys[k].hi ||
            (type == 1 && v != 0 && v != 1) || (type == 2 && v != floorf(v)) ||
            (type == 3 && v != -1 && v != 1)) return -1;
        if (type == 1 || type == 2) *(int *)((char *)c + keys[k].offset) = (int)v;
        else *(float *)((char *)c + keys[k].offset) = v;
        return 1;
    }
    return 0;
}
// Projectile constants are for the default primary weapon, never a guessed
// secondary weapon. Ground speed/clearance limits are conservative test values.
static const BMVehicleProfile unknown = {"unclassified", BM_UNKNOWN, 600, 0, 1.2f, 2.5f};
static const BMVehicleProfile light = {"light transport", BM_LIGHT, 600, 9.81f, 1.2f, 2.5f};
static const BMVehicleProfile boat = {"RHIB", BM_BOAT, 600, 9.81f, 1.2f, 5};
static const BMVehicleProfile tank = {"MBT", BM_TANK, 200, 9.81f, 1.8f, 4.5f};
static const BMVehicleProfile tankDestroyer = {"tank destroyer", BM_TANK, 200, 4.9f, 1.7f, 4};
static const BMVehicleProfile ifv = {"IFV", BM_IFV, 200, 4.9f, 1.7f, 4};
static const BMVehicleProfile air = {"aircraft (separate flight controller)", BM_AIR, 600, 0, 0, 0};
static const BMVehicleProfile aa = {"mobile AA cannon", BM_AA, 900, 0, 1.7f, 4};
static const BMVehicleProfile unsupportedAA = {"missile AA (unbound)", BM_UNKNOWN, 0, 0, 1.7f, 4};
static const BMVehicleProfile amtrac = {"AMTRAC (unarmed driver; gunner cannon)", BM_AMTRAC, 80, 7, 1.8f, 4.5f};

const BMVehicleProfile *bm_vehicle_profile(const char *name)
{
    char n[160]; size_t j = 0;
    if (!name) return &unknown;
    for (size_t i = 0; name[i] && j + 1 < sizeof n; i++)
        if (isalnum((unsigned char)name[i])) n[j++] = (char)toupper((unsigned char)name[i]);
    n[j] = 0;
    if (bm_air_profile(name)) return &air;
    static const char *const aircraft[] = {"AH1", "AH6", "UH1", "UH60", "MI28", "KA60", "Z11", "F16", "F18", "FA18", "F35", "SU25", "SU35", "SU37", "A10", "VENOM", "GUNSHIP", "AC130", "C130", NULL};
    static const char *const lights[] = {"GROWLER", "VDVBUGGY", "BUGGY", "DPV", "HMMWV", "HUMVEE", "VODNIK", "GAZ", "QUAD", "DIRTBIKE", "KLR650", NULL};
    for (int k = 0; aircraft[k]; k++) if (strstr(n, aircraft[k])) return &air;
    if (strstr(n, "ASRAD") || strstr(n, "VODNIKPHOENIX")) return &unsupportedAA;
    if (strstr(n, "TUNGUSKA") || strstr(n, "LAVAD")) return &aa;
    if (strstr(n,"AAV7A1") || strstr(n,"AMTRAC"))return &amtrac;
    if (strstr(n, "RHIB")) return &boat;
    if (strstr(n, "SPRUT") || strstr(n, "M1128") || strstr(n, "STRYKER")) return &tankDestroyer;
    if (strstr(n, "M1ABRAMS") || strstr(n, "M1A2") || strstr(n, "T90")) return &tank;
    if (strstr(n, "LAV25") || strstr(n, "BTR90") || strstr(n, "BMP2")) return &ifv;
    for (int k = 0; lights[k]; k++) if (strstr(n, lights[k])) return &light;
    return &unknown;
}
int bm_armored(const BMVehicleProfile *p) { return p && (p->kind == BM_TANK || p->kind == BM_IFV || p->kind==BM_AA || p->kind==BM_AMTRAC); }
int bm_hold_vehicle(const char *name,int passengers)
{
    const BMVehicleProfile *p=bm_vehicle_profile(name);
    if(bm_armored(p))return 1;
    if(p->kind!=BM_LIGHT || passengers<1 || !name)return 0;
    char n[256];size_t j=0;
    for(size_t i=0;name[i] && j+1<sizeof n;i++)if(isalnum((unsigned char)name[i]))n[j++]=(char)toupper((unsigned char)name[i]);
    n[j]=0;
    return !strstr(n,"QUAD") && !strstr(n,"ATV") && !strstr(n,"DIRTBIKE") && !strstr(n,"KLR650") && !strstr(n,"MOTORCYCLE");
}
int bm_vehicle_allowed(const BMConfig *c, const BMVehicleProfile *p)
{
    if (!c->driving || !p) return 0;
    return (p->kind == BM_LIGHT && c->light) || (p->kind == BM_BOAT && c->boats) || (bm_armored(p) && c->armored);
}
float bm_speed_limit(const BMConfig *c, const BMVehicleProfile *p)
{
    if (!p) return c->lightMaxSpeed;
    switch (p->kind) {
        case BM_BOAT: return c->boatMaxSpeed;
        case BM_TANK: return c->tankMaxSpeed;
        case BM_IFV: case BM_AA: case BM_AMTRAC: return c->ifvMaxSpeed;
        default: return c->lightMaxSpeed;
    }
}
float bm_steer(BMSteering *s, float error, float dt, const BMConfig *c)
{
    if (!isfinite(error) || !isfinite(dt) || dt <= 0) { memset(s, 0, sizeof *s); return 0; }
    if (!c->smoothSteering) return clampf(-error * c->steerKp, -1, 1);
    float delta = error - s->previousError;
    // Crossing -pi/pi must not create a derivative impulse.
    while (delta > 3.14159265f) delta -= 6.2831853f;
    while (delta < -3.14159265f) delta += 6.2831853f;
    float derivative = s->ready ? clampf(delta / dt, -5, 5) : 0;
    s->filteredDerivative = 0.8f * s->filteredDerivative + 0.2f * derivative;
    s->previousError = error; s->ready = 1;
    return clampf(-c->steerKp * error - c->steerKd * s->filteredDerivative, -1, 1);
}
int bm_stuck_due(unsigned now, unsigned checkAt, int reversing, int backingOut, float seconds)
{
    return !reversing && !backingOut && now - checkAt >= (unsigned)(seconds * 30.0f);
}
void bm_ballistics(float speed, float gravity, float distance, float *time, float *rise)
{
    if (!isfinite(speed) || speed <= 0) speed = 600;
    if (!isfinite(distance) || distance < 0) distance = 0;
    if (!isfinite(gravity) || gravity < 0) gravity = 0;
    *time = clampf(distance / speed, 0, 2.5f);
    *rise = 0.5f * gravity * *time * *time;
}
void bm_forget_slot(void *array, size_t size, int index, int count)
{
    if (!array || !size || count <= 0 || index < 0 || index >= count) return;
    char *p = array;
    if (index + 1 < count) memmove(p + size * (size_t)index, p + size * (size_t)(index + 1), size * (size_t)(count - index - 1));
    memset(p + size * (size_t)(count - 1), 0, size);
}
float bm_target_score(int armored, enum BMTargetKind kind, float distance)
{
    if (!isfinite(distance) || distance<0) return INFINITY;
    if (!armored) return (kind==BM_TARGET_ENGINEER ? 0 : kind==BM_TARGET_GROUND || kind==BM_TARGET_AIR ? 1000 : 2000)+distance;
    if (kind==BM_TARGET_AIR) return 5000+distance;
    if (kind==BM_TARGET_ENGINEER && distance<=120) return 100+distance;
    if (kind==BM_TARGET_GROUND && distance<=120) return 200+distance;
    if (kind==BM_TARGET_INFANTRY && distance<=100) return 350+distance;
    return (kind==BM_TARGET_GROUND ? 1500 : kind==BM_TARGET_ENGINEER ? 1000 : 2000)+distance;
}

float bm_gun_range(const BMConfig *c, const BMVehicleProfile *p, int infantry)
{
    return bm_armored(p) ? (infantry ? c->armorInfantryRange : c->armorRange) : (infantry ? 220.0f : 375.0f);
}

// Low-angle ballistic solution, including an uphill/downhill target. The old
// 2.5-second drop approximation is insufficient once a tank fires past 500 m.
int bm_ground_ballistics(float speed, float gravity, float distance, float height, float *flight, float *lift)
{
    if (!flight || !lift || !isfinite(speed) || speed <= 0 || !isfinite(gravity) || gravity < 0 ||
        !isfinite(distance) || distance < 0 || !isfinite(height)) return 0;
    *flight = *lift = 0;
    if (distance < 0.01f) return 0;
    if (gravity < 0.001f) { *flight = hypotf(distance,height)/speed; return *flight <= 6; }
    double s2 = (double)speed*speed;
    double disc = s2*s2 - gravity*((double)gravity*distance*distance + 2.0*height*s2);
    if (disc < 0 || !isfinite(disc)) return 0;
    double tangent = ((double)gravity*distance*distance + 2.0*height*s2) /
                     ((double)distance*(s2 + sqrt(disc)));
    double time = distance*sqrt(1.0+tangent*tangent)/speed;
    double rise = distance*tangent-height;
    if (!isfinite(time) || !isfinite(rise) || time > 6 || rise < -0.001) return 0;
    *flight = (float)time; *lift = (float)fmax(0,rise); return 1;
}

int bm_infantry_burst(int recon, int sidearm, float d)
{
    return recon || sidearm ? 3 : d > 110 ? 6 : d > 55 ? 10 : 18;
}
int bm_infantry_pause(int recon, float d) { return recon ? 14 : d > 110 ? 6 : 4; }
float bm_infantry_tolerance(const BMConfig *c, int recon, float d)
{
    float margin = recon ? fminf(c->infantryAimMargin,0.12f) : c->infantryAimMargin;
    return clampf(atanf(margin/fmaxf(1,d)),0.0025f,recon ? 0.025f : 0.045f);
}
float bm_drive_horizon(float speed, int boat)
{
    speed = isfinite(speed) ? clampf(speed,0,50) : 0;
    return clampf(speed*speed/(boat ? 6.0f : 8.0f) + speed*0.15f + 5,12,90);
}
float bm_drive_obstacle_speed(float distance, float speed, int boat)
{
    if (!isfinite(distance) || !isfinite(speed)) return 0;
    float room = fmaxf(0,distance-2-fmaxf(0,speed)*0.15f);
    return sqrtf((boat ? 6.0f : 8.0f)*room);
}
#include "tactics_policy.inc"

float bm_vehicle_target_score(const BMVehicleProfile *p,enum BMTargetKind kind,float distance)
{
    if(p && p->kind==BM_AA){
        if(!isfinite(distance) || distance<0)return INFINITY;
        // Close engineers take precedence; otherwise the AA cannon favors air.
        if(kind==BM_TARGET_ENGINEER && distance<40)return distance-500;
        if(kind==BM_TARGET_AIR)return distance;
        return (kind==BM_TARGET_GROUND?1300:900)+distance;
    }
    return bm_target_score(bm_armored(p),kind,distance);
}
