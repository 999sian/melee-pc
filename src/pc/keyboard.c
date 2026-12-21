/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Keyboard -> controller port 1.
 *
 * Gamepads are handled by aurora's SDL_Gamepad mapping; this covers the
 * no-controller case. Mapping:
 *   Arrows / WASD  main stick      IJKL     C stick
 *   X = A          Z = B           C = X    V = Y
 *   Q = L          E = R           Tab = Z  Enter = Start
 *   D-pad: T/G/F/H
 *
 * Real keys only count while the window holds keyboard focus; MELEE_KEY_FIFO
 * keys always count (see the comment on s_focused below). MELEE_INPUT_TRACE=1
 * logs one "pad: " line per change of the published pad, with the focus and
 * fifo state that produced it.
 */
#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_thread.h>
#include <SDL3/SDL_timer.h>
#include <aurora/event.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dolphin/pad.h>

#include "pc/pc.h"
#include "pc/touch.h"

static bool s_key[SDL_SCANCODE_COUNT];
static bool s_key_latched[SDL_SCANCODE_COUNT];
static bool s_active;
static bool s_suppressed[SDL_SCANCODE_COUNT];
extern bool pc_menu_is_open(void);

/* Real keys are gated on window focus; MELEE_KEY_FIFO keys are not.
 *
 * SDL's keyboard state array is process-global and SDL_PumpEvents fills it
 * from whatever key events reach the process - and a key event can reach a
 * window that does not hold focus. XSendEvent does exactly that (aim a
 * KeyPress at a window by title and SDL3's X11 backend takes it: it tests
 * xany.send_event only for ConfigureNotify), and under Wine a
 * WM_KEYDOWN can be delivered to a stale foreground window. Without a focus
 * rule the game is driven by whatever is typed elsewhere on the desktop, and
 * because PAD_CONFIRM is A|START (gm_1A36.c:118) a single stray Return walks
 * a menu or drops out of a match.
 *
 * The fifo is asymmetric on purpose: every netplay harness drives menus in
 * windows that are unfocused, and some that are never focused at all, so
 * s_fifo_key, the latch it sets and the s_active arm it performs are all
 * ungated. Do not fold the two sources into one gate - that breaks every
 * harness under tools/.
 *
 * Sampled on the event-pump thread (SDL_GetKeyboardFocus is documented
 * main-thread-only) and read by the 1 kHz poll thread. */
static atomic_bool s_focused;
static bool s_trace; /* MELEE_INPUT_TRACE=1: one line per published pad change */

static const u16 s_button_map[] = {PAD_BUTTON_A, PAD_BUTTON_B, PAD_BUTTON_X, PAD_BUTTON_Y,
    PAD_BUTTON_START, PAD_TRIGGER_Z, PAD_TRIGGER_L, PAD_TRIGGER_R, PAD_BUTTON_UP, PAD_BUTTON_DOWN,
    PAD_BUTTON_LEFT, PAD_BUTTON_RIGHT};

static s8 axis(SDL_Scancode neg, SDL_Scancode pos) {
    /* A real GameCube stick reads about +-80 at full deflection. */
    const bool neg_on = s_key[neg] || s_key_latched[neg];
    const bool pos_on = s_key[pos] || s_key_latched[pos];
    return (s8)((pos_on ? 80 : 0) - (neg_on ? 80 : 0));
}

static int i8abs(s8 v) {
    return v < 0 ? -(int)v : v;
}

static SDL_Mutex* s_key_mutex;

/* MELEE_KEY_FIFO=path: test driver that does not depend on X focus. Each
 * line is "Name[+Name...] hold_ms" with SDL scancode names ("Return 150",
 * "X+Down 200"); the keys read as held for hold_ms, one line at a time. */
static bool s_fifo_key[SDL_SCANCODE_COUNT];
static bool s_fifo_started;

static int fifo_thread(void* path) {
    char line[128];
    for (;;) {
        FILE* f = fopen((const char*)path, "r"); /* blocks until a writer opens */
        if (f == NULL) {
            SDL_Delay(200);
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            SDL_Scancode keys[8];
            int n = 0, hold = 120;
            char* sp = strchr(line, ' ');
            if (sp != NULL) {
                *sp = '\0';
                hold = atoi(sp + 1);
            }
            for (char* tok = strtok(line, "+\n"); tok != NULL && n < 8; tok = strtok(NULL, "+\n")) {
                SDL_Scancode sc = SDL_GetScancodeFromName(tok);
                if (sc != SDL_SCANCODE_UNKNOWN) {
                    keys[n++] = sc;
                }
            }
            if (n == 0) {
                continue;
            }
            SDL_LockMutex(s_key_mutex);
            for (int i = 0; i < n; i++) {
                s_fifo_key[keys[i]] = true;
                s_key_latched[keys[i]] = true;
            }
            s_active = true;
            SDL_UnlockMutex(s_key_mutex);
            SDL_Delay((Uint32)hold);
            SDL_LockMutex(s_key_mutex);
            for (int i = 0; i < n; i++) {
                s_fifo_key[keys[i]] = false;
            }
            SDL_UnlockMutex(s_key_mutex);
            SDL_Delay(100);
        }
        fclose(f);
    }
    return 0;
}

static void lock_keys(void) {
    if (s_key_mutex == NULL) {
        s_key_mutex = SDL_CreateMutex();
    }
    if (s_key_mutex != NULL) {
        SDL_LockMutex(s_key_mutex);
    }
}

static void unlock_keys(void) {
    if (s_key_mutex != NULL) {
        SDL_UnlockMutex(s_key_mutex);
    }
}

void pc_keyboard_event(const SDL_Event* e) {
    if (e->type != SDL_EVENT_KEY_DOWN && e->type != SDL_EVENT_KEY_UP) {
        return;
    }
    if (e->key.scancode >= SDL_SCANCODE_COUNT || e->key.repeat) {
        return;
    }
    /* This runs on the event-pump thread, so SDL_GetKeyboardFocus is legal. A
     * press that arrives without focus is refused outright: it must not arm
     * s_active and it must not set the latch. Releases still run, they only
     * ever clear state. */
    if (e->type == SDL_EVENT_KEY_DOWN && SDL_GetKeyboardFocus() == NULL) {
        static bool logged;
        if (!logged) {
            logged = true;
            pc_log_line("pad: refusing keyboard input, window is not focused"
                        " (MELEE_KEY_FIFO is unaffected)");
        }
        return;
    }
    lock_keys();
    if (e->type == SDL_EVENT_KEY_DOWN) {
        s_key[e->key.scancode] = true;
        s_key_latched[e->key.scancode] = true;
    } else {
        s_key[e->key.scancode] = false;
    }
    s_active = true;
    unlock_keys();
}

static void trace_locked(const PADStatus* st) {
    static PADStatus last;
    static bool have_last;
    size_t i;
    bool fifo_held = false;
    if (have_last && memcmp(&last, st, sizeof last) == 0) {
        return;
    }
    last = *st;
    have_last = true;
    for (i = 0; i < SDL_SCANCODE_COUNT; i++) {
        if (s_fifo_key[i]) {
            fifo_held = true;
            break;
        }
    }
    /* "focus 0 fifo 0" with a non-zero button means the input came from
     * neither source this file owns - which is the one thing a log could not
     * tell us when a Wine build steered its own menus. */
    pc_log_line("pad: btn %04x stick %d,%d sub %d,%d trig %u,%u focus %d fifo %d", st->button,
        st->stickX, st->stickY, st->substickX, st->substickY, (unsigned)st->triggerLeft,
        (unsigned)st->triggerRight, atomic_load_explicit(&s_focused, memory_order_relaxed) ? 1 : 0,
        fifo_held ? 1 : 0);
}

static void merge_pad(PADStatus* st, const PADStatus* in) {
    st->button |= in->button;
    if (i8abs(in->stickX) > i8abs(st->stickX))
        st->stickX = in->stickX;
    if (i8abs(in->stickY) > i8abs(st->stickY))
        st->stickY = in->stickY;
    if (i8abs(in->substickX) > i8abs(st->substickX))
        st->substickX = in->substickX;
    if (i8abs(in->substickY) > i8abs(st->substickY))
        st->substickY = in->substickY;
    if (in->triggerLeft > st->triggerLeft)
        st->triggerLeft = in->triggerLeft;
    if (in->triggerRight > st->triggerRight)
        st->triggerRight = in->triggerRight;
}

/* Port 1's keyboard and touch input as the last frame boundary computed it.
 * Computing it consumes the keyboard latch and touch's own (touch.c), so the
 * read-time refresh (pc_pad_before_read) merges the polled controllers on top
 * of this copy rather than computing it again. */
static PADStatus s_local_st;
static bool s_local_active;
static bool s_published0;

/* Port 1 carries a real GC-adapter controller and a DSU controller too
 * (gcadapter.c and dsu.c leave this slot to us). Keyboard/touch layer on
 * top: dominant stick, OR buttons, max triggers -- the same merge aurora
 * does for virtual pads. Clear once when every source goes quiet so a
 * released button does not stick. Call with s_key_mutex held. */
static void publish_port0_locked(void) {
    PADStatus st = s_local_st;
    bool any_active = s_local_active;
    PADStatus pad_st;
    if (pc_gcadapter_status(0, &pad_st)) {
        merge_pad(&st, &pad_st);
        any_active = true;
    }
    if (pc_dsu_status(0, &pad_st)) {
        merge_pad(&st, &pad_st);
        any_active = true;
    }

    if (any_active) {
        if (s_trace) {
            trace_locked(&st);
        }
        PADSetVirtualStatus(0, &st);
        s_published0 = true;
    } else if (s_published0) {
        PADClearVirtualStatus(0);
        s_published0 = false;
    }
}

/* Merge the three sources - polled SDL keyboard state (focus-gated), fifo keys
 * and the latch - into port 0's virtual pad. Call with s_key_mutex held. */
static void publish_locked(void) {
    if (!s_fifo_started) {
        const char* fifo = getenv("MELEE_KEY_FIFO");
        s_fifo_started = true;
        s_trace = getenv("MELEE_INPUT_TRACE") != NULL;
        if (fifo != NULL && fifo[0] != '\0') {
            SDL_DetachThread(SDL_CreateThread(fifo_thread, "keyfifo", (void*)fifo));
            s_active = true;
        }
    }
    PADStatus st = {0};
    bool any_active = false;
    if (s_active) {
        size_t i;
        int n = 0;
        /* SDL3 documents SDL_GetKeyboardState as safe to call from any thread
         * (SDL_keyboard.h: "It is safe to call this function from any
         * thread"), so the poll thread reading it while the main thread pumps
         * is not a race by SDL's contract. */
        const bool* keys = SDL_GetKeyboardState(&n);
        if (n > SDL_SCANCODE_COUNT) {
            n = SDL_SCANCODE_COUNT;
        }
        memset(s_key, 0, sizeof s_key);
        if (atomic_load_explicit(&s_focused, memory_order_relaxed)) {
            memcpy(s_key, keys, (size_t)n);
        }
        for (i = 0; i < SDL_SCANCODE_COUNT; i++) {
            s_key[i] |= s_fifo_key[i];
        }
        for (i = 0; i < SDL_SCANCODE_COUNT; i++) {
            if (pc_menu_is_open())
                s_suppressed[i] = s_key[i];
            else if (!s_key[i])
                s_suppressed[i] = false;
            if (s_suppressed[i])
                s_key[i] = false;
        }
        for (i = 0; i < sizeof(s_button_map) / sizeof(s_button_map[0]); i++) {
            SDL_Scancode key = (SDL_Scancode)pc_get_key_binding((int)i);
            if (key != SDL_SCANCODE_UNKNOWN && (s_key[key] || s_key_latched[key])) {
                st.button |= s_button_map[i];
            }
        }
        st.stickX =
            axis((SDL_Scancode)pc_get_key_binding(13), (SDL_Scancode)pc_get_key_binding(12));
        if (st.stickX == 0 && pc_get_key_binding(13) == SDL_SCANCODE_LEFT &&
            pc_get_key_binding(12) == SDL_SCANCODE_RIGHT)
        {
            st.stickX = axis(SDL_SCANCODE_A, SDL_SCANCODE_D);
        }
        st.stickY =
            axis((SDL_Scancode)pc_get_key_binding(15), (SDL_Scancode)pc_get_key_binding(14));
        if (st.stickY == 0 && pc_get_key_binding(15) == SDL_SCANCODE_DOWN &&
            pc_get_key_binding(14) == SDL_SCANCODE_UP)
        {
            st.stickY = axis(SDL_SCANCODE_S, SDL_SCANCODE_W);
        }
        st.substickX =
            axis((SDL_Scancode)pc_get_key_binding(17), (SDL_Scancode)pc_get_key_binding(16));
        st.substickY =
            axis((SDL_Scancode)pc_get_key_binding(19), (SDL_Scancode)pc_get_key_binding(18));
        st.triggerLeft = (st.button & PAD_TRIGGER_L) ? 255 : 0;
        st.triggerRight = (st.button & PAD_TRIGGER_R) ? 255 : 0;
        memset(s_key_latched, 0, sizeof(s_key_latched));
        any_active = true;
    }

    PADStatus touch_st = {0};
    if (pc_touch_get_status(&touch_st)) {
        st.button |= touch_st.button;
        if (touch_st.stickX != 0 || touch_st.stickY != 0) {
            st.stickX = touch_st.stickX;
            st.stickY = touch_st.stickY;
        }
        if (touch_st.substickX != 0 || touch_st.substickY != 0) {
            st.substickX = touch_st.substickX;
            st.substickY = touch_st.substickY;
        }
        if (touch_st.triggerLeft > st.triggerLeft) {
            st.triggerLeft = touch_st.triggerLeft;
        }
        if (touch_st.triggerRight > st.triggerRight) {
            st.triggerRight = touch_st.triggerRight;
        }
        any_active = true;
    }

    s_local_st = st;
    s_local_active = any_active;
    publish_port0_locked();
}

/* Frame boundary, on the thread that pumps SDL events (pc_frame_boundary,
 * src/pc/vi.c). This is the ONLY place port 1's keyboard and touch input is
 * computed (pc_pad_before_read below only merges the polled controllers on
 * top of it again), and it runs exactly once per frame, right after the
 * pump: SDL's keyboard array only changes when the main thread pumps events,
 * so nothing between two frame boundaries can be observed here that the
 * boundary cannot observe. A 1 kHz
 * poll used to call this too (src/pc/input_poll.c, deleted): it re-published
 * identical bytes 16 times a frame into state PADRead merges unlocked, and it
 * cleared the sub-frame latch 1 ms after a press, so what the simulation saw
 * depended on thread interleaving. The latch is consumed here instead: PADRead
 * happens once per pad-alarm period (1/60 s cap, lb_0195.c:84-86), so a press
 * shorter than a frame survives to exactly one read and no further. */
void pc_keyboard_apply(void) {
    pc_gcadapter_apply();
    pc_dsu_apply();
    const bool focused = SDL_GetKeyboardFocus() != NULL;
    lock_keys();
    if (atomic_exchange_explicit(&s_focused, focused, memory_order_relaxed) && !focused) {
        /* Focus just left. Drop the real-key latch so alt-tabbing mid-hold
         * cannot leave a button pressed, but keep what the fifo holds. */
        for (size_t i = 0; i < SDL_SCANCODE_COUNT; i++) {
            if (!s_fifo_key[i]) {
                s_key_latched[i] = false;
            }
        }
    }
    publish_locked();
    unlock_keys();
}

/* Right before each PADRead whose result the game simulates: the pad alarm's
 * (HSD_PadRenewRawStatus, src/sysdolphin/baselib/controller.c) and netplay's
 * local sample (capture_local_sample, src/pc/net.c). Game thread only, like
 * the frame boundary.
 *
 * Melee samples the pads on its own 1/60 s alarm, delivered whenever the game
 * thread re-enables interrupts, and runs one tick per sample. That clock
 * drifts against the frame boundary's, so with the GC adapter and DSU
 * published only at the boundary, two reads between two boundaries saw the
 * same report and a boundary with no read lost one: a one-frame input such
 * as a pivot came out as a dashback, or not at all (issue #174). Publishing
 * the newest report the 1 kHz thread has here gives every read its own
 * sample. Keyboard and touch are not read again: they change only at the
 * pump, and computing them consumes their latches, so a press shorter than a
 * frame would be lost. Port 1 merges onto the copy the boundary kept. */
void pc_pad_before_read(void) {
    pc_gcadapter_apply();
    lock_keys();
    publish_port0_locked();
    unlock_keys();
}
