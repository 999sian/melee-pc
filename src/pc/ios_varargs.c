/* SPDX-License-Identifier: GPL-3.0-or-later */
/* iOS only: the game code's variadic calls, kept on the GCC side (#161).
 *
 * tools/gcc_ios_launcher.py compiles melee_game (src/melee, src/sysdolphin
 * and the few src/pc files linked into it) with aarch64-linux-gnu-gcc, which
 * follows the Linux AAPCS64: variadic arguments travel in x0-x7 and v0-v7,
 * and va_list is a 32-byte struct. The rest of the iOS app is Apple Clang
 * code, and Apple's arm64 ABI passes every variadic argument on the stack and
 * makes va_list a char*. So a GCC call to a variadic function compiled for
 * Darwin (libc's sprintf, OSReport in src/pc/os.c, ...) hands it garbage:
 * lb_8001C658's sprintf of the memory card comment crashed in strlen as
 * soon as a save was created.
 *
 * The launcher renames each such reference in GCC's assembly to the
 * function here with the same signature (tools/ios_varargs.py has the
 * table). This file is in melee_game, so GCC compiles it too and caller and
 * callee agree on the ABI. Formatting is done by the GCC-compiled cores in
 * src/pc/libc; all that crosses into Clang code is non-variadic: a finished
 * string (pc_log_text, pc_os_report_text, pc_os_panic_text), fwrite, abort.
 * tools/ios_varargs.py check runs after the iOS link and fails the build if
 * any GCC object still references a Darwin variadic.
 *
 * Nothing else compiles this file into the game; tools/test_pc_stdio.c
 * exercises it on the host. */
#include "pc/ios_varargs.h"

#include "pc/libc/pc_stdio.h"
#include "pc/pc.h"

#include <limits.h>
#include <stdlib.h>

/* ---- sprintf family ---------------------------------------------------- */

int pc_ios_vsnprintf(char* s, size_t n, const char* fmt, va_list ap) {
    return pc_vsnprintf(s, n, fmt, ap);
}

int pc_ios_snprintf(char* s, size_t n, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = pc_vsnprintf(s, n, fmt, ap);
    va_end(ap);
    return r;
}

/* Apple's libc implements sprintf as a vsnprintf bounded at INT_MAX. */
int pc_ios_vsprintf(char* s, const char* fmt, va_list ap) {
    return pc_vsnprintf(s, INT_MAX, fmt, ap);
}

int pc_ios_sprintf(char* s, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = pc_vsnprintf(s, INT_MAX, fmt, ap);
    va_end(ap);
    return r;
}

/* The SDK's _FORTIFY_SOURCE headers turn sprintf/snprintf into these, with
 * slen the destination's size where GCC knows it. Like Apple's libc, abort
 * rather than write past it. */
static void chk_fail(void) __attribute__((noreturn));
static void chk_fail(void) {
    pc_log_text("melee: detected buffer overflow in a sprintf-family call");
    abort();
}

int pc_ios_vsnprintf_chk(char* s, size_t n, int flag, size_t slen, const char* fmt, va_list ap) {
    (void)flag;
    if (n > slen) {
        chk_fail();
    }
    return pc_vsnprintf(s, n, fmt, ap);
}

int pc_ios_snprintf_chk(char* s, size_t n, int flag, size_t slen, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = pc_ios_vsnprintf_chk(s, n, flag, slen, fmt, ap);
    va_end(ap);
    return r;
}

int pc_ios_vsprintf_chk(char* s, int flag, size_t slen, const char* fmt, va_list ap) {
    (void)flag;
    if (slen > (size_t)INT_MAX) {
        slen = (size_t)INT_MAX;
    }
    const int r = pc_vsnprintf(s, slen, fmt, ap);
    if (r >= 0 && (size_t)r >= slen) {
        chk_fail();
    }
    return r;
}

int pc_ios_sprintf_chk(char* s, int flag, size_t slen, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = pc_ios_vsprintf_chk(s, flag, slen, fmt, ap);
    va_end(ap);
    return r;
}

/* ---- output to a stream ------------------------------------------------ */

/* Format into stack, or into the heap when stack is too small. Returns the
 * length (-1 for a bad format) and sets *text; the caller frees *text when
 * it is not stack. Out of memory keeps the truncated stack copy. */
static int format_text(char* stack, size_t size, char** text, const char* fmt, va_list ap) {
    va_list copy;
    va_copy(copy, ap);
    const int n = pc_vsnprintf(stack, size, fmt, copy);
    va_end(copy);
    *text = stack;
    if (n < 0 || (size_t)n < size) {
        return n;
    }
    char* heap = (char*)malloc((size_t)n + 1);
    if (heap == NULL) {
        return (int)size - 1;
    }
    pc_vsnprintf(heap, (size_t)n + 1, fmt, ap);
    *text = heap;
    return n;
}

int pc_ios_vfprintf(FILE* stream, const char* fmt, va_list ap) {
    char stack[1024];
    char* text;
    int n = format_text(stack, sizeof(stack), &text, fmt, ap);
    if (n > 0 && fwrite(text, 1, (size_t)n, stream) != (size_t)n) {
        n = -1;
    }
    if (text != stack) {
        free(text);
    }
    return n;
}

int pc_ios_fprintf(FILE* stream, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = pc_ios_vfprintf(stream, fmt, ap);
    va_end(ap);
    return r;
}

int pc_ios_vprintf(const char* fmt, va_list ap) {
    return pc_ios_vfprintf(stdout, fmt, ap);
}

int pc_ios_printf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = pc_ios_vfprintf(stdout, fmt, ap);
    va_end(ap);
    return r;
}

/* ---- sscanf ------------------------------------------------------------ */

int pc_ios_vsscanf(const char* s, const char* fmt, va_list ap) {
    return pc_vsscanf(s, fmt, ap);
}

int pc_ios_sscanf(const char* s, const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    const int r = pc_vsscanf(s, fmt, ap);
    va_end(ap);
    return r;
}

/* ---- src/pc variadics -------------------------------------------------- */

void pc_ios_OSVReport(const char* fmt, va_list ap) {
    char stack[1024];
    char* text;
    if (format_text(stack, sizeof(stack), &text, fmt, ap) < 0) {
        text = (char*)fmt; /* an invalid format still says where it came from */
    }
    pc_os_report_text(text);
    if (text != stack && text != fmt) {
        free(text);
    }
}

void pc_ios_OSReport(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    pc_ios_OSVReport(fmt, ap);
    va_end(ap);
}

void pc_ios_OSPanic(const char* file, int line, const char* fmt, ...) {
    char stack[1024];
    char* text;
    va_list ap;
    va_start(ap, fmt);
    if (format_text(stack, sizeof(stack), &text, fmt, ap) < 0) {
        text = (char*)fmt;
    }
    va_end(ap);
    pc_os_panic_text(file, line, text);
}

/* pc_log_line itself truncates at 511 bytes, so format straight to that. */
void pc_ios_log_line(const char* fmt, ...) {
    char msg[512];
    va_list ap;
    va_start(ap, fmt);
    const int n = pc_vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    pc_log_text(n < 0 ? fmt : msg);
}
