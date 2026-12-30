/* No-disc regression of the actual post-match bracket placement function.
 * Synthetic bracket coordinates, no retail data. Native x86 signed division
 * by zero used to trap here when an active vertical-only slot was populated. */
#define __assert libc_assert
#include <assert.h>
#undef __assert
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <melee/gm/gmtoulib.h>
#include <melee/gm/types.h>
#include <sysdolphin/baselib/jobj.h>
void HSD_JObjSetMtxDirtySub(HSD_JObj* j) {
    j->flags |= JOBJ_MTX_DIRTY;
}
void __assert(const char* f, u32 l, const char* m) {
    fprintf(stderr, "%s:%d: %s\n", f, l, m);
    abort();
}
int main(void) {
    HSD_JObj jobj = {0};
    BracketEntry* e = &lbl_80473AB8[0];
    e->x0 = e->x1 = 1;
    e->xC = 100;
    e->x10 = 50;
    e->x14 = 90;
    e->x18 = 20;
    gm_GetTournamentData()->x2E = 8;
    for (int dir = 0; dir < 2; ++dir) {
        e->x2 = dir;
        for (int segments = 0; segments < 4; ++segments) {
            e->x3 = segments;
            e->x4 = 0;
            for (int i = 0; i < 4; i++) {
                BracketEntrySlot* s = &e->slots[i];
                s->x30 = 1;
                fn_8018AA74(&jobj, 0, i);
                int x = 100 + (segments ? i * (90 / segments) : 0);
                assert(s->x34 == x && s->x3C == x && s->x44 == x);
                assert(
                    s->x38 == 70 - 20 * dir && s->x48 == 70 - 20 * dir && s->x40 == 50 + 20 * dir);
                assert(jobj.translate.x == x && jobj.translate.y == -(70 - 20 * dir));
            }
        }
    }
    /* Preserve other vertical-box shape path (no horizontal spacing). */
    e->x3 = 0;
    e->x4 = 1;
    e->x2 = 0;
    for (int i = 0; i < 2; i++) {
        fn_8018AA74(&jobj, 0, i);
        assert(jobj.translate.x == 100 && jobj.translate.y == -(70 - 20 * i));
    }
    puts("PASS: actual bracket coordinate placement for vertical-only promoted winner, both "
         "orientations, all regular segments and existing vertical subtype");
    return 0;
}
