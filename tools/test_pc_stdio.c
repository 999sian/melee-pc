/* SPDX-License-Identifier: GPL-3.0-or-later */
/* src/pc/ios_varargs.c and src/pc/libc against the host libc (glibc).
 *
 * On iOS these are what the game code's sprintf/snprintf/vsnprintf/printf/
 * sscanf and OSReport/OSPanic/pc_log_line calls land in (#161), so their
 * output has to be the libc's. Every format string the decomp passes is
 * checked verbatim, then flags x widths x precisions x conversions, length
 * modifiers at their limits, and a sweep of doubles through %e/%f/%g/%a. */
#include "pc/ios_varargs.h"
#include "pc/libc/pc_stdio.h"

#include <errno.h>
#include <float.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <setjmp.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <unistd.h>
#include <wchar.h>

static int s_failures;
static int s_checks;

static void fail(
    const char* what, const char* fmt, const char* want, int want_n, const char* got, int got_n) {
    if (++s_failures <= 40) {
        fprintf(stderr, "FAIL %s \"%s\": want %d \"%s\", got %d \"%s\"\n", what, fmt, want_n, want,
            got_n, got);
    }
}

/* ---- printf ------------------------------------------------------------ */

/* Same arguments through glibc's snprintf and pc_ios_snprintf, compared on
 * the return value and every byte up to it (%c may write a NUL). */
#define CHECK(fmt, ...)                                                                            \
    do {                                                                                           \
        char want_[4096], got_[4096];                                                              \
        memset(want_, 0x55, sizeof(want_));                                                        \
        memset(got_, 0x55, sizeof(got_));                                                          \
        const int wn_ = snprintf(want_, sizeof(want_), fmt, __VA_ARGS__);                          \
        const int gn_ = pc_ios_snprintf(got_, sizeof(got_), fmt, __VA_ARGS__);                     \
        s_checks++;                                                                                \
        if (wn_ != gn_ || (wn_ >= 0 && memcmp(want_, got_, (size_t)wn_ + 1) != 0)) {               \
            fail("printf", fmt, want_, wn_, got_, gn_);                                            \
        }                                                                                          \
    } while (0)

static void test_decomp_formats(void) {
    /* Verbatim from src/melee and src/sysdolphin. */
    CHECK("%s %4d/%02d/%02d", "Super Smash Bros. Melee", 2001, 11, 21); /* lbcardgame.c */
    CHECK("%s %4d/%02d/%02d", "\x82\x58\x82\x58", 1999, 1, 2);          /* Shift-JIS title */
    CHECK("USB:shot/screenshot%02d.frb", 7);
    CHECK("%02X ", 0xAB);
    CHECK("\\cffff00%2d", 59);
    CHECK("\\cffff00%3d", 123);
    CHECK("\\ce0e0ff%5d", -42);
    CHECK("%2d.%2d.%04d  %02d:%02d:%02d", 3, 14, 2002, 9, 5, 0);
    CHECK("%04d.%2d.%2d  %02d:%02d:%02d", 2002, 3, 14, 23, 59, 59);
    CHECK("%u", 4000000000u);
    CHECK("%s %02d/%02d %02d:%02d:%02d", "snap", 12, 31, 23, 59, 58);
    CHECK("%dms %s", 120, "OK");
    CHECK("Starting in %d...", 3);
    CHECK("%s", "");
    CHECK("P%d", 2);
    CHECK("  rb %u", 17u);
    CHECK("P%d vs %s  delay %d  ping %dms%s%s%s", 1, "ABCD-1234", 2, 48, "", "  rb 3", "");
    CHECK("Rea_%c %3d/%3d", 'A', 7, 120);
    CHECK("Rea_%c %3d/%3d\n", 'z', -7, 1000);
    CHECK("X  %3.2f\nZ  %3.2f", 12.345, -0.005);
    CHECK("X  %3.2f\nZ  %3.2f", 0.0, 0.0);
    CHECK("X  %3.2f\nZ  %3.2f", 1234567.891, -98.765);
    CHECK("ef: gfx_id %d (0x%X)\n", 1234, 1234);
    CHECK("online: enter CSS at frame %d", 600);
    CHECK("lobby: direct connect %s '%s'", "calling", "WXYZ");
    CHECK("lobby: entering CSS at frame %d, seed %u", 61, 0xDEADBEEFu);
    CHECK("results: cancelled %d x8 %u pkind %d/%d err %d/%d trig %04x/%04x", 1, 2u, 3, 4, 5, 6,
        0x1f, 0xabc);
    CHECK("net timing: XFB free wait %.1f ms at %llu ns", 16.66, 123456789012ULL);
    CHECK("net timing: XFB free wait mean %.3f max %.3f ms at %llu ns", 0.5, 33.3333, 1ULL);
    CHECK("%08X %08x %07X %04X %04x %02x", 0xDEADBEEFu, 0x1234u, 0xFu, 0xABCu, 0u, 0xFFu);
    CHECK("%lu %lx %llu", 18446744073709551615UL, 0xFEEDFACEUL, 0ULL);
    CHECK("%2.3f %.3f %.1f %.0f %03.2f %2.2f", 3.14159, -2.0005, 0.05, 2.5, 1.005, 99.995);
    CHECK("%g %g %g %e %e", 0.0001, 123456789.0, 1e-10, 1.5, -0.0);
    CHECK("%.3s|%.2s|%.54s|%-22s|", "abcdef", "x", "short", "left");
    CHECK("%.*s", 3, "truncate");
    CHECK("%11d %09d %08d %7d %8d %03d", INT_MIN, -12, 42, 0, 99999999, 7);
}

static void test_combinations(void) {
    static const char* const flags[] = {"", "-", "+", " ", "#", "0", "-+", "0+", "#0", "- ", "+ 0"};
    static const char* const widths[] = {"", "1", "4", "12"};
    static const char* const precisions[] = {"", ".", ".0", ".1", ".3", ".12"};
    static const int ints[] = {0, 1, -1, 7, -42, 255, 65536, INT_MAX, INT_MIN};
    static const double doubles[] = {0.0, -0.0, 0.5, 1.0, 1.5, 2.5, -3.75, 0.125, 1e-5, 123456.789,
        9.999999, 1e21, 1e-300, DBL_MIN, DBL_MAX, INFINITY, -INFINITY, NAN};
    static const char* const strings[] = {"", "a", "hello",
        "\x82\xa0"
        "sjis"};
    char fmt[64];
    for (size_t f = 0; f < sizeof(flags) / sizeof(*flags); f++) {
        for (size_t w = 0; w < sizeof(widths) / sizeof(*widths); w++) {
            for (size_t p = 0; p < sizeof(precisions) / sizeof(*precisions); p++) {
                for (const char* c = "diouxXc"; *c; c++) {
                    if (*c == 'c' && precisions[p][0]) {
                        continue; /* precision with %c is undefined */
                    }
                    snprintf(
                        fmt, sizeof(fmt), "[%%%s%s%s%c]", flags[f], widths[w], precisions[p], *c);
                    for (size_t i = 0; i < sizeof(ints) / sizeof(*ints); i++) {
                        CHECK(fmt, ints[i]);
                    }
                }
                for (const char* c = "eEfFgGaA"; *c; c++) {
                    snprintf(
                        fmt, sizeof(fmt), "[%%%s%s%s%c]", flags[f], widths[w], precisions[p], *c);
                    for (size_t i = 0; i < sizeof(doubles) / sizeof(*doubles); i++) {
                        CHECK(fmt, doubles[i]);
                    }
                }
                snprintf(fmt, sizeof(fmt), "[%%%s%s%ss]", strchr(flags[f], '-') ? "-" : "",
                    widths[w], precisions[p]);
                for (size_t i = 0; i < sizeof(strings) / sizeof(*strings); i++) {
                    CHECK(fmt, strings[i]);
                }
            }
        }
    }
}

static void test_lengths_and_misc(void) {
    CHECK("%hhd %hhu %hhx", 300, 511, -1);
    CHECK("%hd %hu %hx", 70000, -1, 65535);
    CHECK("%ld %lu %lx %lo", LONG_MIN, ULONG_MAX, LONG_MAX, 8UL);
    CHECK("%lld %llu %llX", LLONG_MIN, ULLONG_MAX, LLONG_MAX);
    CHECK("%jd %ju %zd %zu %zx %td", INTMAX_MIN, UINTMAX_MAX, (ssize_t)-5, SIZE_MAX, (size_t)255,
        (ptrdiff_t)-1);
    CHECK("%Lf %Le %Lg", 1.25L, -3.5L, 1e10L);
    CHECK("%c%c%c", 'a', 0, 'b');
    CHECK("%5c|%-5c|", 'x', 'y');
    CHECK("%%|%5s%%|%-3d%%", "pc", 9);
    CHECK("%s", (char*)NULL);
    CHECK("%*d|%-*d|%*d", 6, 42, 6, 42, -6, 42);
    CHECK("%.*f|%.*f", 2, 3.14159, -1, 2.5);
    CHECK("%2$s %1$s %3$d", "world", "hello", 3);
    CHECK("%1$d %1$d %2$*3$d", 5, 6, 8);
    CHECK("%lc%lc %ls", (wint_t)L'O', (wint_t)L'K', L"wide");
    CHECK("%C%S", (wint_t)L'x', L"yz");
    errno = ENOENT;
    CHECK("%m:%d", 1);
    CHECK("%.0f %.0f %.0f %.0f %.1f %.2f %.2f", 0.5, 1.5, 2.5, -0.5, 0.25, 0.125, 0.375);
    CHECK("%.20f %.17e %.17g %.40g", 0.1, 0.1, 0.1, 1.0 / 3.0);
    CHECK("%f %f %e", 1e300, -1e-300, 4.9406564584124654e-324);
    CHECK("%.300f", 1e-300);
    CHECK("%#g %#.0f %#.0e %#x %#o %#X", 1.0, 3.0, 4.0, 0u, 0u, 255u);
}

/* Doubles from random bit patterns cover every exponent; each through %e, %f,
 * %g at several precisions and through %a (normal numbers only: glibc prints
 * subnormals as 0x0.xxxp-1022, musl normalizes them, both valid). */
static void test_double_sweep(void) {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    char fmt[32];
    for (int i = 0; i < 4000; i++) {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        uint64_t bits = state;
        double x;
        memcpy(&x, &bits, sizeof(x));
        if (!isfinite(x)) {
            continue;
        }
        if (i & 1) {
            x = ldexp(x, -ilogb(x) + (int)(state >> 59) - 16); /* also |x| near 1 */
        }
        for (int prec = 0; prec <= 18; prec += (prec < 6 ? 1 : 4)) {
            snprintf(fmt, sizeof(fmt), "%%.%de|%%.%dg", prec, prec);
            CHECK(fmt, x, x);
            if (fabs(x) < 1e40) {
                snprintf(fmt, sizeof(fmt), "%%.%df", prec);
                CHECK(fmt, x);
            }
            if (isnormal(x) && prec <= 13) {
                snprintf(fmt, sizeof(fmt), "%%.%da", prec);
                CHECK(fmt, x);
            }
        }
        if (isnormal(x)) {
            CHECK("%a %A", x, -x);
        }
        CHECK("%f %e %g", (float)x, (float)x, (float)x);
    }
}

static void test_pointer(void) {
    /* Apple's %p: 0x and the minimal lowercase digits, 0x0 for NULL. */
    void* const ptrs[] = {NULL, (void*)(uintptr_t)1, (void*)(uintptr_t)0xdeadbeefu, &s_checks};
    for (size_t i = 0; i < sizeof(ptrs) / sizeof(*ptrs); i++) {
        char field[32], want[64], got[64];
        snprintf(field, sizeof(field), "0x%" PRIxPTR, (uintptr_t)ptrs[i]);
        snprintf(want, sizeof(want), "[%s] [%20s]", field, field);
        const int n = pc_ios_snprintf(got, sizeof(got), "[%p] [%20p]", ptrs[i], ptrs[i]);
        s_checks++;
        if (n != (int)strlen(want) || strcmp(want, got) != 0) {
            fail("printf", "[%p] [%20p]", want, (int)strlen(want), got, n);
        }
    }
}

static void test_bounds(void) {
    char buf[8];
    s_checks++;
    if (pc_ios_snprintf(NULL, 0, "%d-%s", 12345, "abc") != 9) {
        fail("snprintf(NULL, 0)", "%d-%s", "", 9, "", -2);
    }
    memset(buf, 'x', sizeof(buf));
    s_checks++;
    if (pc_ios_snprintf(buf, 1, "hello") != 5 || buf[0] != '\0' || buf[1] != 'x') {
        fail("snprintf(n=1)", "hello", "", 5, buf, 0);
    }
    memset(buf, 'x', sizeof(buf));
    s_checks++;
    if (pc_ios_snprintf(buf, sizeof(buf), "%s", "0123456789") != 10 || strcmp(buf, "0123456") != 0)
    {
        fail("snprintf truncation", "%s", "0123456", 10, buf, 0);
    }
    s_checks++;
    if (pc_ios_sprintf(buf, "%03d", 7) != 3 || strcmp(buf, "007") != 0) {
        fail("sprintf", "%03d", "007", 3, buf, 0);
    }
    s_checks++;
    if (pc_ios_snprintf(buf, sizeof(buf), "%y") != -1) {
        fail("invalid conversion", "%y", "", -1, buf, 0);
    }
    int count = -1;
    short hcount = -1;
    s_checks++;
    if (pc_ios_snprintf(buf, sizeof(buf), "abc%n%hnxyz", &count, &hcount) != 6 || count != 3 ||
        hcount != 3)
    {
        fail("%n", "abc%n%hnxyz", "3", 6, buf, count);
    }
}

/* ---- _FORTIFY_SOURCE forms ------------------------------------------- */

/* Runs fn in a child; true when it died of SIGABRT (Apple's __chk_fail). */
static int s_chk_case;
static void chk_overflow(void) {
    char small[4];
    switch (s_chk_case) {
    case 0:
        pc_ios_sprintf_chk(small, 0, sizeof(small), "%s", "toolong");
        break;
    case 1:
        pc_ios_snprintf_chk(small, 16, 0, sizeof(small), "%d", 1);
        break;
    default:
        pc_ios_sprintf_chk(small, 0, sizeof(small), "%d", 1234);
        break;
    }
}

static int aborts(int which) {
    fflush(NULL);
    const pid_t pid = fork();
    if (pid == 0) {
#ifdef __linux__
        /* No core dump for the expected abort: with systemd-coredump each one
         * is captured and stored, which under load took past the timeout. */
        prctl(PR_SET_DUMPABLE, 0);
#endif
        s_chk_case = which;
        chk_overflow();
        _exit(0);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT;
}

static void test_chk(void) {
    char buf[16];
    s_checks += 4;
    if (pc_ios_sprintf_chk(buf, 0, sizeof(buf), "%s %d", "ok", 1) != 4 || strcmp(buf, "ok 1")) {
        fail("__sprintf_chk", "%s %d", "ok 1", 4, buf, 0);
    }
    if (pc_ios_snprintf_chk(buf, sizeof(buf), 0, (size_t)-1, "%x", 255) != 2 || strcmp(buf, "ff")) {
        fail("__snprintf_chk", "%x", "ff", 2, buf, 0);
    }
    if (pc_ios_sprintf_chk(buf, 0, (size_t)-1, "%05d", 42) != 5 || strcmp(buf, "00042")) {
        fail("__sprintf_chk unknown size", "%05d", "00042", 5, buf, 0);
    }
    if (pc_ios_sprintf_chk(buf, 0, 4, "%d", 123) != 3) {
        fail("__sprintf_chk exact fit", "%d", "123", 3, buf, 0);
    }
    for (int which = 0; which < 3; which++) {
        s_checks++;
        if (!aborts(which)) {
            fail("__chk overflow does not abort", "", "SIGABRT", which, "", 0);
        }
    }
}

/* ---- streams and the src/pc front ends ------------------------------- */

static char s_text[8192];
static int s_text_calls;
static jmp_buf s_panic;
static const char* s_panic_file;
static int s_panic_line;

/* Stand-ins for the Clang-side entry points in src/pc/main.c and os.c. */
void pc_log_text(const char* text) {
    snprintf(s_text, sizeof(s_text), "%s", text);
    s_text_calls++;
}
void pc_os_report_text(const char* text) {
    snprintf(s_text, sizeof(s_text), "%s", text);
    s_text_calls++;
}
void pc_os_panic_text(const char* file, int line, const char* text) {
    snprintf(s_text, sizeof(s_text), "%s", text);
    s_panic_file = file;
    s_panic_line = line;
    longjmp(s_panic, 1);
}

static void expect_text(const char* what, const char* want) {
    s_checks++;
    if (strcmp(s_text, want) != 0) {
        fail(what, "", want, (int)strlen(want), s_text, (int)strlen(s_text));
    }
}

static void forward_osvreport(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    pc_ios_OSVReport(fmt, ap);
    va_end(ap);
}

static void test_front_ends(void) {
    pc_ios_OSReport("card %d: %s (%.1f%%)\n", 0, "Ready", 99.5);
    expect_text("OSReport", "card 0: Ready (99.5%)\n");
    forward_osvreport("v%s=%u", "report", 7u);
    expect_text("OSVReport", "vreport=7");

    static char long_want[3001];
    memset(long_want, 'q', 3000);
    pc_ios_OSReport("%s", long_want); /* past the 1024-byte stack buffer */
    expect_text("OSReport long", long_want);

    pc_ios_log_line("sss: picks P1=%d P2=%d -> %d", 3, 4, 3);
    expect_text("pc_log_line", "sss: picks P1=3 P2=4 -> 3");
    pc_ios_log_line("%s", long_want);
    s_checks++;
    if (strlen(s_text) != 511) {
        fail("pc_log_line truncation", "%s", "511 bytes", 511, "", (int)strlen(s_text));
    }

    if (setjmp(s_panic) == 0) {
        pc_ios_OSPanic("ground.c", 1234, "Failed assertion %s (%d)", "gobj", 5);
    }
    expect_text("OSPanic", "Failed assertion gobj (5)");
    s_checks++;
    if (s_panic_file == NULL || strcmp(s_panic_file, "ground.c") != 0 || s_panic_line != 1234) {
        fail("OSPanic location", "", "ground.c:1234", 1234, "", s_panic_line);
    }

    FILE* tmp = tmpfile();
    const int n = pc_ios_fprintf(tmp, "%s|%5d|%s", "head", 42, long_want);
    char back[4096] = {0};
    rewind(tmp);
    const size_t got = fread(back, 1, sizeof(back) - 1, tmp);
    fclose(tmp);
    s_checks++;
    if (n != 3011 || got != 3011 || strncmp(back, "head|   42|qqq", 14) != 0) {
        fail("fprintf", "%s|%5d|%s", "3011 bytes", 3011, back, n);
    }
}

/* ---- sscanf ------------------------------------------------------------ */

#define SCAN(T, input, fmt)                                                                        \
    do {                                                                                           \
        T a1, b1, c1, a2, b2, c2;                                                                  \
        memset(&a1, 0x5a, sizeof(T));                                                              \
        memset(&b1, 0x5a, sizeof(T));                                                              \
        memset(&c1, 0x5a, sizeof(T));                                                              \
        memcpy(&a2, &a1, sizeof(T));                                                               \
        memcpy(&b2, &b1, sizeof(T));                                                               \
        memcpy(&c2, &c1, sizeof(T));                                                               \
        const int r1 = sscanf(input, fmt, &a1, &b1, &c1);                                          \
        const int r2 = pc_ios_sscanf(input, fmt, &a2, &b2, &c2);                                   \
        s_checks++;                                                                                \
        if (r1 != r2 || memcmp(&a1, &a2, sizeof(T)) || memcmp(&b1, &b2, sizeof(T)) ||              \
            memcmp(&c1, &c2, sizeof(T)))                                                           \
        {                                                                                          \
            fail("sscanf", fmt, input, r1, input, r2);                                             \
        }                                                                                          \
    } while (0)

static void test_sscanf(void) {
    /* eflib.c: MELEE_EF_SKIP=a-b */
    SCAN(int, "100-200", "%d-%d");
    SCAN(int, "  -5-7", "%d-%d");
    SCAN(int, "12", "%d-%d");
    SCAN(int, "x-1", "%d-%d");
    SCAN(int, "", "%d-%d");
    SCAN(int, "   ", "%d");
    SCAN(int, "+42 -0 007", "%d %d %d");
    SCAN(int, "2147483647 2147483648 -2147483649", "%d %d %d");
    SCAN(int, "0x1A 012 -0x10", "%i %i %i");
    SCAN(int, "08 0 0x", "%i %i %i");
    SCAN(unsigned, "ff FF 0x7f", "%x %X %x");
    SCAN(unsigned, "-1 777 4294967296", "%u %o %u");
    SCAN(int, "12345", "%3d%2d");
    SCAN(int, "1 2 3", "%*d %d %d");
    SCAN(int, "5%9", "%d%%%d");
    SCAN(int, "5 % 9", "%d %% %d");
    SCAN(int, "abc 7", "abc %d");
    SCAN(int, "abd 7", "abc %d");
    SCAN(signed char, "127 128 -129", "%hhd %hhd %hhd");
    SCAN(short, "32767 32768 -1", "%hd %hd %hd");
    SCAN(long long, "9223372036854775807 9223372036854775808 -9223372036854775809",
        "%lld %lld %lld");
    SCAN(unsigned long long, "18446744073709551615 18446744073709551616 -1", "%llu %llu %llu");
    SCAN(intmax_t, "-77 88 99", "%jd %jd %jd");
    SCAN(size_t, "1 2 3", "%zu %zu %zu");
    SCAN(float, "1.5 -2e3 .25", "%f %e %g");
    SCAN(float, "inf -nan 0x1.8p1", "%f %f %a");
    SCAN(double, "3.141592653589793 1e-300 -0.0", "%lf %le %lg");
    /* Not "1e": glibc fails the conversion, while FreeBSD and Apple, like
     * pc_vsscanf, give the exponent back and read 1. */
    SCAN(double, "1e+5 2.5x 7", "%lf %lf %lf");
    SCAN(double, "12345.678", "%5lf%lf");

    char s1[32], s2[32], s3[32];
    char t1[32], t2[32], t3[32];
    int n1 = -1, n2 = -1;
#define SCAN_STR(input, fmt)                                                                       \
    do {                                                                                           \
        memset(s1, 0x5a, sizeof(s1));                                                              \
        memset(s2, 0x5a, sizeof(s2));                                                              \
        memset(s3, 0x5a, sizeof(s3));                                                              \
        memcpy(t1, s1, sizeof(s1));                                                                \
        memcpy(t2, s2, sizeof(s2));                                                                \
        memcpy(t3, s3, sizeof(s3));                                                                \
        n1 = n2 = -1;                                                                              \
        const int r1 = sscanf(input, fmt, s1, s2, &n1, s3);                                        \
        const int r2 = pc_ios_sscanf(input, fmt, t1, t2, &n2, t3);                                 \
        s_checks++;                                                                                \
        if (r1 != r2 || memcmp(s1, t1, sizeof(s1)) || memcmp(s2, t2, sizeof(s2)) ||                \
            memcmp(s3, t3, sizeof(s3)) || n1 != n2)                                                \
        {                                                                                          \
            fail("sscanf", fmt, input, r1, input, r2);                                             \
        }                                                                                          \
    } while (0)
    SCAN_STR("hello world", "%s %s%n");
    SCAN_STR("  lead trail  ", "%s%s%n");
    SCAN_STR("abcdefgh", "%3s%2s%n%s");
    SCAN_STR("key=value,rest", "%[^=]=%[^,]%n,%s");
    SCAN_STR("aaa-bbb", "%[a-z]-%[]a-z]%n");
    SCAN_STR("xyz", "%c%2c%n%s");
    SCAN_STR(" x", "%c%c%n");
    SCAN_STR("123abc", "%[0-9]%[^0-9]%n");
    SCAN_STR("", "%s%s%n");
    SCAN_STR("one", "%s%s%n");
#undef SCAN_STR

    void* p1 = NULL;
    void* p2 = NULL;
    s_checks++;
    if (sscanf("0x7ffe1234", "%p", &p1) != pc_ios_sscanf("0x7ffe1234", "%p", &p2) || p1 != p2) {
        fail("sscanf", "%p", "0x7ffe1234", 1, "", 0);
    }
}

int main(void) {
    test_decomp_formats();
    test_combinations();
    test_lengths_and_misc();
    test_double_sweep();
    test_pointer();
    test_bounds();
    test_chk();
    test_front_ends();
    test_sscanf();
    if (s_failures) {
        fprintf(stderr, "pc_stdio: %d of %d checks failed\n", s_failures, s_checks);
        return 1;
    }
    printf("pc_stdio: %d checks passed\n", s_checks);
    return 0;
}
