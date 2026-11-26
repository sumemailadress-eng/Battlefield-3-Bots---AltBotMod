// AltBotMod V35.4: recorded drops are walked down only (trace_nav.c TN_DROP_V / TN_GLIDE_*).
#include "trace_nav.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const char *MAP =
"pathIndex;pointIndex;transX;transY;transZ;inputVar;data\n"
/* path 1: the top, a walk along y 100 */
"1;1;0;100;0;3;\n1;2;2;100;0;3;\n1;3;4;100;0;3;\n1;4;6;100;0;3;\n"
/* path 2: off the edge at x 6 - a fall (20 m down per point), then the chute glide (8 m down, 12 m across) */
"2;1;6;100;0;3;\n2;2;7;80;0;3;\n2;3;8;60;0;3;\n2;4;9;40;0;3;\n2;5;21;32;0;3;\n2;6;33;24;0;3;\n2;7;35;23.5;0;3;\n"
/* path 3: the bottom, a walk along y 23.5 */
"3;1;35;23.5;0;3;\n3;2;37;23.5;0;3;\n3;3;39;23.5;0;3;\n3;4;41;23.5;0;3;\n"
/* path 4: a ladder recorded going up, far away: 2 m across, 6 m up - two ways, as before */
"4;1;100;0;0;3;\n4;2;100;3;0.5;3;\n4;3;100;6;1;3;\n4;4;102;6;1;3;\n";
int main(void)
{
    TraceNet t; memset(&t, 0, sizeof t);
    assert(tn_load_text(&t, MAP, strlen(MAP)));
    assert(t.oneWayDrops == 5);   /* 3 falls + 2 glide steps; the ladder and the walks are not drops */
    float top[3] = {0, 100, 0}, bottom[3] = {41, 23.5f, 0}, pts[64 * 3]; unsigned char fl[64]; int tr; float len;
    /* to the bottom from the top: down the drop */
    assert(tn_field(&t, 0, bottom, 1.0f));
    int c[4], n = tn_candidates(&t, 0, top, 2.0f, 2.0f, c, 4);
    assert(n > 0 && tn_route(&t, 0, c[0], 4.0f, pts, fl, 64, &tr, &len) > 0);
    printf("PASS: down the recorded drop and the chute glide - top to bottom %.0f m\n", len);
    /* to the top from the bottom: no way (nobody climbs the cliff) */
    assert(tn_field(&t, 1, top, 1.0f));
    assert(tn_candidates(&t, 1, bottom, 2.0f, 2.0f, c, 4) == 0);
    puts("PASS: no route back up the drop");
    /* the ladder recorded going up is still walked both ways */
    float foot[3] = {100, 0, 0}, ltop[3] = {102, 6, 1};
    assert(tn_field(&t, 2, ltop, 1.0f) && tn_candidates(&t, 2, foot, 2.0f, 2.0f, c, 4) > 0);
    assert(tn_field(&t, 3, foot, 1.0f) && tn_candidates(&t, 3, ltop, 2.0f, 2.0f, c, 4) > 0);
    puts("PASS: a steep piece recorded going up (a ladder) stays two-way");
    tn_free(&t);
    return 0;
}
