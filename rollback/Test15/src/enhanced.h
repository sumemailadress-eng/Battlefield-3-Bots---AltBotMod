// Portable policy layer for the experimental native BotMod enhancement.
// Vehicle classes and primary-shell constants were cross-checked against
// The reference VehicleData. This is not a VU API port.
#pragma once
#include <stddef.h>
#include "air.h"

#define BM_ENHANCED_VERSION "Enhanced Test 15 - Active Duties and Live Vehicle Recovery"
enum BMVehicleKind { BM_UNKNOWN, BM_LIGHT, BM_BOAT, BM_TANK, BM_IFV, BM_AIR, BM_AA, BM_AMTRAC };
typedef struct BMVehicleProfile {
    const char *label;
    enum BMVehicleKind kind;
    float muzzleSpeed, gravity, halfWidth, frontLead;
} BMVehicleProfile;
typedef struct BMConfig {
    int driving, light, boats, armored, driverWeapons, smoothSteering, ballisticAim;
    int returnToBase, groundDriversPerTeam, passengerTakeover;
    float returnMeters;
    float minTrip, findRadius, squadRadius, stopShort, humanRadius;
    float lightMaxSpeed, boatMaxSpeed, tankMaxSpeed, ifvMaxSpeed;
    float stuckSeconds, bailHealth, steerKp, steerKd;
    float infantryRange, reconRange, reactionSeconds, infantryAimMargin;
    float armorRange, armorInfantryRange;
    int weaponVariety, weaponAttachments;
    int weaponHandling, armorTactics, armorEscort, traffic, diagnostics, driveStages;
    float armorRepairHealth, armorTacticMeters, trafficSpacing;
    BMAirConfig air;
} BMConfig;
typedef struct BMSteering { float previousError, filteredDerivative; int ready; } BMSteering;

void bm_defaults(BMConfig *config);
// 1 accepted, 0 unknown key, -1 invalid value. Invalid input does not change config.
int bm_set(BMConfig *config, const char *key, const char *value);
const BMVehicleProfile *bm_vehicle_profile(const char *engineName);
int bm_vehicle_allowed(const BMConfig *config, const BMVehicleProfile *profile);
int bm_armored(const BMVehicleProfile *profile);
int bm_hold_vehicle(const char *engineName, int passengers);
float bm_speed_limit(const BMConfig *config, const BMVehicleProfile *profile);
float bm_steer(BMSteering *state, float error, float dt, const BMConfig *config);
int bm_stuck_due(unsigned now, unsigned checkAt, int reversing, int backingOut, float seconds);
void bm_ballistics(float speed, float gravity, float distance, float *flightTime, float *rise);
// Used to compact per-bot arrays when the native roster deletes a bot.
void bm_forget_slot(void *array, size_t itemSize, int index, int count);
enum BMTargetKind { BM_TARGET_INFANTRY, BM_TARGET_ENGINEER, BM_TARGET_GROUND, BM_TARGET_AIR };
float bm_target_score(int armored, enum BMTargetKind kind, float distance);
float bm_vehicle_target_score(const BMVehicleProfile *profile,enum BMTargetKind kind,float distance);
float bm_gun_range(const BMConfig *config, const BMVehicleProfile *profile, int infantry);
int bm_ground_ballistics(float speed, float gravity, float distance, float height, float *flight, float *lift);
int bm_infantry_burst(int recon, int sidearm, float distance);
int bm_infantry_pause(int recon, float distance);
float bm_infantry_tolerance(const BMConfig *config, int recon, float distance);
float bm_drive_horizon(float speed, int boat);
float bm_drive_obstacle_speed(float distance, float speed, int boat);
#include "tactics.h"
