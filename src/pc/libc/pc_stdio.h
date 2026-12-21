/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Self-contained printf/scanf cores for src/pc/ios_varargs.c.
 *
 * Plain C with no platform calls in the variadic paths, so they behave the
 * same under whichever compiler builds them. The iOS build compiles them with
 * the game's Linux-ABI GCC, which makes every va_list they read a GCC one. */
#ifndef PC_LIBC_PC_STDIO_H
#define PC_LIBC_PC_STDIO_H

#include <stdarg.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* C11 vsnprintf (src/pc/libc/pc_vsnprintf.c, from musl). Writes at most n-1
 * bytes and a NUL, writes nothing when n is 0 (s may then be NULL), and
 * returns the untruncated length, or -1 for an invalid format. */
int pc_vsnprintf(char* s, size_t n, const char* fmt, va_list ap);

/* C11 vsscanf (src/pc/libc/pc_vsscanf.c). Returns the number of assignments,
 * or -1 if the input ends before the first conversion. Wide-character
 * conversions (%lc, %ls, %l[) are not supported and stop the scan. */
int pc_vsscanf(const char* s, const char* fmt, va_list ap);

#ifdef __cplusplus
}
#endif

#endif
