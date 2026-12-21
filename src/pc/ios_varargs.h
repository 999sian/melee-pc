/* SPDX-License-Identifier: GPL-3.0-or-later */
/* GCC-ABI stand-ins for the variadic functions the game code calls, iOS only.
 * See src/pc/ios_varargs.c. Game code never names these: tools/gcc_ios_launcher.py
 * renames its references (sprintf -> pc_ios_sprintf, ...) using the table in
 * tools/ios_varargs.py. Each has the signature of the function it replaces. */
#ifndef PC_IOS_VARARGS_H
#define PC_IOS_VARARGS_H

#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

int pc_ios_sprintf(char* s, const char* fmt, ...);
int pc_ios_vsprintf(char* s, const char* fmt, va_list ap);
int pc_ios_snprintf(char* s, size_t n, const char* fmt, ...);
int pc_ios_vsnprintf(char* s, size_t n, const char* fmt, va_list ap);
/* _FORTIFY_SOURCE forms (the iOS SDK's secure/_stdio.h); flag is unused. */
int pc_ios_sprintf_chk(char* s, int flag, size_t slen, const char* fmt, ...);
int pc_ios_vsprintf_chk(char* s, int flag, size_t slen, const char* fmt, va_list ap);
int pc_ios_snprintf_chk(char* s, size_t n, int flag, size_t slen, const char* fmt, ...);
int pc_ios_vsnprintf_chk(char* s, size_t n, int flag, size_t slen, const char* fmt, va_list ap);

int pc_ios_printf(const char* fmt, ...);
int pc_ios_vprintf(const char* fmt, va_list ap);
int pc_ios_fprintf(FILE* stream, const char* fmt, ...);
int pc_ios_vfprintf(FILE* stream, const char* fmt, va_list ap);

int pc_ios_sscanf(const char* s, const char* fmt, ...);
int pc_ios_vsscanf(const char* s, const char* fmt, va_list ap);

/* src/pc variadics the game calls: OSReport, OSVReport, OSPanic, pc_log_line. */
void pc_ios_OSReport(const char* fmt, ...);
void pc_ios_OSVReport(const char* fmt, va_list ap);
void pc_ios_OSPanic(const char* file, int line, const char* fmt, ...) __attribute__((noreturn));
void pc_ios_log_line(const char* fmt, ...);

#ifdef __cplusplus
}
#endif

#endif
