/* Issue #174: every game pad read gets the GC adapter's newest report, not
 * the one the last frame boundary published. Compiles the real keyboard.c
 * and gcadapter.c with keyboard.c's flags and links them against the real
 * HSD_PadRenewRawStatus (tools/test_pad_read_timing_game.c); PADRead is a
 * stand-in for aurora's, returning what was published to the virtual pads.
 * No SDL is linked: the few SDL calls keyboard.c makes are defined here, and
 * section GC drops the adapter's HID paths. Run by test_pad_read_timing.py. */
#include <SDL3/SDL.h>
#include <assert.h>

#include "../src/pc/keyboard.c"
#include "../src/pc/gcadapter.c"

void test_game_init(void);
void test_game_read(PADStatus out[4]);

HSD_RumbleData HSD_Rumble_804C22E0[GC_SLOTS];

/* ---- aurora's virtual pads and PADRead ----------------------------------- */
static PADStatus s_virtual[4];
static bool s_virtual_set[4];

void PADSetVirtualStatus(u32 port, const PADStatus* status) {
    s_virtual[port] = *status;
    s_virtual_set[port] = true;
}

void PADClearVirtualStatus(u32 port) {
    s_virtual_set[port] = false;
}

u32 PADRead(PADStatus* status) {
    for (int i = 0; i < 4; i++) {
        memset(&status[i], 0, sizeof(status[i]));
        if (s_virtual_set[i]) {
            status[i] = s_virtual[i];
            status[i].err = PAD_ERR_NONE;
        } else {
            status[i].err = PAD_ERR_NO_CONTROLLER;
        }
    }
    return 0;
}

/* ---- the rest of the platform layer keyboard.c and gcadapter.c call ------ */
static int s_touch_reads;
static bool s_dsu_present;
static PADStatus s_dsu;

void pc_log_line(const char* fmt, ...) {
    (void)fmt;
}

bool pc_menu_is_open(void) {
    return false;
}

int pc_get_key_binding(int slot) {
    return slot == 0 ? SDL_SCANCODE_X : SDL_SCANCODE_UNKNOWN; /* X is A */
}

/* Reading touch consumes its tap latch (touch.c), like the keyboard's. */
bool pc_touch_get_status(PADStatus* out) {
    (void)out;
    s_touch_reads++;
    return false;
}

void pc_dsu_apply(void) {}

bool pc_dsu_status(int port, PADStatus* out) {
    if (port != 0 || !s_dsu_present) {
        return false;
    }
    *out = s_dsu;
    return true;
}

/* ---- SDL: a focused window whose keys are all up ------------------------- */
static bool s_keys_down[SDL_SCANCODE_COUNT];
static char s_window;

SDL_Window* SDL_GetKeyboardFocus(void) {
    return (SDL_Window*)&s_window;
}

const bool* SDL_GetKeyboardState(int* numkeys) {
    if (numkeys != NULL) {
        *numkeys = SDL_SCANCODE_COUNT;
    }
    return s_keys_down;
}

SDL_Mutex* SDL_CreateMutex(void) {
    return NULL; /* lock_keys runs unlocked; this test has one thread */
}

void SDL_LockMutex(SDL_Mutex* mutex) {
    (void)mutex;
}

void SDL_UnlockMutex(SDL_Mutex* mutex) {
    (void)mutex;
}

SDL_Thread* SDL_CreateThreadRuntime(SDL_ThreadFunction fn, const char* name, void* data,
    SDL_FunctionPointer begin, SDL_FunctionPointer end) {
    (void)fn;
    (void)name;
    (void)data;
    (void)begin;
    (void)end;
    return NULL;
}

void SDL_DetachThread(SDL_Thread* thread) {
    (void)thread;
}

void SDL_Delay(Uint32 ms) {
    (void)ms;
}

SDL_Scancode SDL_GetScancodeFromName(const char* name) {
    (void)name;
    return SDL_SCANCODE_UNKNOWN;
}

/* ---- the scenario -------------------------------------------------------- */
static int s_boundaries;

static void frame_boundary(void) {
    pc_keyboard_apply();
    s_boundaries++;
}

/* A report the 1 kHz thread parsed and published (pc_gcadapter_poll), with
 * the main stick deflected x from where the controller was plugged in, on
 * adapter slots 1 and 2. */
static void adapter_report(int x) {
    for (int i = 0; i < 2; i++) {
        const uint8_t slot[9] = {GC_SLOT_WIRED, 0, 0, (uint8_t)(128 + x), 128, 128, 128, 0, 0};
        parse_slot(i, slot, 0);
    }
    publish_snapshot();
}

/* A key pressed and released before the frame boundary pumps the events. */
static void tap(SDL_Scancode key) {
    SDL_Event e;
    memset(&e, 0, sizeof(e));
    e.key.scancode = key;
    e.type = SDL_EVENT_KEY_DOWN;
    pc_keyboard_event(&e);
    e.type = SDL_EVENT_KEY_UP;
    pc_keyboard_event(&e);
}

int main(void) {
    PADStatus first[4], second[4];
    test_game_init();

    /* Plugged in at rest: the first report is the origin. */
    adapter_report(0);
    frame_boundary();
    test_game_read(first);
    assert(first[0].err == PAD_ERR_NONE && first[0].stickX == 0);
    assert(first[1].err == PAD_ERR_NONE && first[1].stickX == 0);
    assert(first[2].err == PAD_ERR_NO_CONTROLLER);

    /* The pad alarm's clock drifts against the frame boundary's, so now and
     * then two ticks read the pads between two boundaries. A pivot is a
     * frame of smash one way, then the other: each tick must read the
     * report newest when it read, not the boundary's twice. Port 1 is
     * merged with the keyboard and a DSU controller, port 2 published
     * directly; both must be fresh. */
    adapter_report(10);
    s_dsu_present = true;
    s_dsu.substickX = 20;
    frame_boundary();
    adapter_report(80); /* lands during the pacing sleep */
    s_dsu.substickX = 30;
    test_game_read(first);
    adapter_report(-80);
    s_dsu.substickX = -30;
    test_game_read(second); /* the second tick, before the next boundary */
    assert(first[0].stickX == 80 && second[0].stickX == -80);
    assert(first[1].stickX == 80 && second[1].stickX == -80);
    assert(first[0].substickX == 30 && second[0].substickX == -30);
    assert(first[1].substickX == 0); /* DSU slot 1 is port 1's alone */
    s_dsu_present = false;

    /* A tap shorter than a frame is seen by exactly one read, on top of the
     * adapter's newest report. The read-time refresh merges onto the input
     * the boundary computed: computing it again would find the boundary had
     * consumed the latch, and the tap would never reach the game. */
    adapter_report(0);
    tap(SDL_SCANCODE_X);
    frame_boundary();
    adapter_report(80);
    test_game_read(first);
    assert((first[0].button & PAD_BUTTON_A) != 0 && first[0].stickX == 80);
    assert((first[1].button & PAD_BUTTON_A) == 0);
    frame_boundary();
    test_game_read(second);
    assert((second[0].button & PAD_BUTTON_A) == 0 && second[0].stickX == 80);

    /* Touch's latch is consumed once per frame boundary, never by a read. */
    assert(s_touch_reads == s_boundaries);
    puts("PASS: each pad read gets the adapter's newest report; a sub-frame tap reaches one read");
    return 0;
}
