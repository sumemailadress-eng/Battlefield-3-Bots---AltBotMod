// Native C translation/adaptation of the reference flight logic.
// See AIRCRAFT-PORT.md for provenance, changed safeguards and runtime limits.
#pragma once

enum BMAirKind { BM_AIR_NONE, BM_AIR_JET, BM_AIR_ATTACK, BM_AIR_SCOUT, BM_AIR_TRANSPORT };
enum BMAirPhase { BM_FLIGHT_TAKEOFF, BM_FLIGHT_CRUISE, BM_FLIGHT_ATTACK, BM_FLIGHT_RECOVER, BM_FLIGHT_APPROACH };
typedef struct BMAirProfile {
    const char *name;
    enum BMAirKind kind;
    float speed, gravity, muzzle[3];
    int firstPassenger; // zero-based seat; preceding seats have vehicle guns
} BMAirProfile;
typedef struct BMAirConfig {
    int jets, helicopters, weapons, countermeasures, transportDrops, pilotsPerTeam, debug;
    int landings, deploymentMenu;
    float findRadius, jetSpeed, jetHeight, jetCeiling, chopperHeight;
    float jetOrbit, chopperOrbit, waitSeconds, attackSeconds;
    float yawSign, pitchSign, rollSign;
} BMAirConfig;
typedef struct BMAirPid { float integral, last; } BMAirPid;
typedef struct BMAirController {
    enum BMAirKind kind;
    enum BMAirPhase phase;
    float timer, attackTime, shotTime;
    int lastTargetAir;
    BMAirPid yaw, throttle, tilt, roll;
} BMAirController;
typedef struct BMAirMotion {
    float anchor[3], velocity[3], elapsed;
    int initialized, ready;
} BMAirMotion;
typedef struct BMAirObservation {
    float position[3], right[3], up[3], forward[3], velocity[3];
    float goal[3], target[3], targetVelocity[3];
    float groundY, aheadGroundY, obstacleDistance, orbitDirection;
    int velocityValid, groundValid, aheadGroundValid;
    int targetValid, targetAir, targetVisible;
    int pickup; // low-speed transport landing approach uses reduced terrain clearance
    int landing; // validated transport pad; descent clearance and braking differ from cruise
} BMAirObservation;
typedef struct BMAirOutput {
    float throttle, brake, yaw, pitch, roll;
    float yawError, pitchError, aim[3];
    int fire, attacking, recovering;
} BMAirOutput;

void bm_air_defaults(BMAirConfig *config);
const BMAirProfile *bm_air_profile(const char *engineName);
int bm_air_allowed(const BMAirConfig *config, const BMAirProfile *profile);
int bm_air_transform_valid(const float *matrix);
void bm_air_start(BMAirController *state, enum BMAirKind kind, int alreadyFlying);
float bm_air_pid(BMAirPid *state, float error, float kp, float ki, float kd, float dt);
void bm_air_motion(BMAirMotion *state, const float position[3], float dt);
int bm_air_intercept(const float origin[3], const float target[3], const float velocity[3],
                     float speed, float gravity, float aim[3], float *flightTime);
int bm_air_deviation(const BMAirObservation *obs, const float target[3], float *yaw, float *pitch);
// Returns zero and neutral output for invalid observations. All levels bounded.
int bm_air_step(BMAirController *state, const BMAirProfile *profile, const BMAirConfig *config,
                const BMAirObservation *obs, float dt, BMAirOutput *output);
