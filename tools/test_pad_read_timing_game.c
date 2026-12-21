/* The game's half of tools/test_pad_read_timing.c: the real
 * HSD_PadRenewRawStatus, built with controller.c's own flags (it is decomp
 * code, so it cannot share a translation unit with keyboard.c). */
#include "../src/sysdolphin/baselib/controller.c"

#include <string.h>

void HSD_PadRumbleInterpret(void) {}

BOOL PADReset(u32 mask) {
    (void)mask;
    return 1;
}

BOOL OSGetResetSwitchState(void) {
    return 0;
}

static HSD_PadData s_queue[4];

void test_game_init(void) {
    HSD_PadLibData.qnum = 4;
    HSD_PadLibData.queue = s_queue;
}

/* One pad-alarm sample (fn_800195FC -> HSD_PadRenewRawStatus): what PADRead
 * put in the raw queue for this tick, which is then consumed so the queue
 * never fills. */
void test_game_read(PADStatus out[4]) {
    PadLibData* p = &HSD_PadLibData;
    const u8 slot = p->qwrite;
    HSD_PadRenewRawStatus(0);
    memcpy(out, p->queue[slot].stat, sizeof(p->queue[slot].stat));
    p->qread = p->qwrite;
    p->qcount = 0;
}
