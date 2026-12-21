/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vsscanf for src/pc/ios_varargs.c: see src/pc/libc/pc_stdio.h.
 *
 * Integers are scanned here, with strtoimax/strtoumax's saturation; floating
 * point goes through strtod/strtof, which take no varargs. Long double is
 * filled from strtod: on the iOS build GCC's long double is IEEE quad and
 * Apple's strtold returns a double, so strtold cannot be called there. */
#include "pc/libc/pc_stdio.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Locale-free, like the formatter: scanf's white space is the C locale's. */
static bool is_space(int c) {
    return c == ' ' || (c >= '\t' && c <= '\r');
}

static int digit_value(int c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'Z') {
        return c - 'A' + 10;
    }
    return 99;
}

static int lower(int c) {
    return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

enum Length { LEN_NONE, LEN_HH, LEN_H, LEN_L, LEN_LL, LEN_J, LEN_Z, LEN_T, LEN_BIG_L };

/* Store v through p at the width the length modifier names. long is written
 * by size so this file needs no bare long (tools/check_style.py). */
static void store_int(void* p, enum Length len, uintmax_t v, bool is_pointer) {
    if (is_pointer) {
        *(void**)p = (void*)(uintptr_t)v;
        return;
    }
    switch (len) {
    case LEN_HH:
        *(unsigned char*)p = (unsigned char)v;
        break;
    case LEN_H:
        *(unsigned short*)p = (unsigned short)v;
        break;
    case LEN_L:
        if (__SIZEOF_LONG__ == 8) {
            *(uint64_t*)p = (uint64_t)v;
        } else {
            *(uint32_t*)p = (uint32_t)v;
        }
        break;
    case LEN_LL:
        *(unsigned long long*)p = (unsigned long long)v;
        break;
    case LEN_J:
        *(uintmax_t*)p = v;
        break;
    case LEN_Z:
        *(size_t*)p = (size_t)v;
        break;
    case LEN_T:
        *(ptrdiff_t*)p = (ptrdiff_t)v;
        break;
    default:
        *(unsigned int*)p = (unsigned int)v;
        break;
    }
}

/* Scan an integer of at most width characters from *in. base 0 is %i's
 * prefix-detected base. Returns false when no digits were read. */
static bool scan_int(
    const unsigned char** in, int width, int base, bool is_signed, uintmax_t* out) {
    const unsigned char* s = *in;
    int left = width;
    bool negative = false;
    if (left > 0 && (*s == '+' || *s == '-')) {
        negative = *s == '-';
        s++;
        left--;
    }
    bool any = false;
    if ((base == 0 || base == 16) && left > 0 && *s == '0') {
        /* A lone "0" (or "0x" with no hex digit after it) is the number 0. */
        s++;
        left--;
        any = true;
        if (left > 0 && lower(*s) == 'x' && left > 1 && digit_value(s[1]) < 16) {
            s++;
            left--;
            base = 16;
        } else if (base == 0) {
            base = 8;
        }
    }
    if (base == 0) {
        base = 10;
    }
    uintmax_t value = 0;
    bool overflow = false;
    while (left > 0 && digit_value(*s) < base) {
        int d = digit_value(*s);
        if (value > (UINTMAX_MAX - (uintmax_t)d) / (uintmax_t)base) {
            overflow = true;
        } else {
            value = value * (uintmax_t)base + (uintmax_t)d;
        }
        s++;
        left--;
        any = true;
    }
    if (!any) {
        return false;
    }
    *in = s;
    if (is_signed) {
        /* strtoimax: clamp to [INTMAX_MIN, INTMAX_MAX]. */
        const uintmax_t limit = negative ? (uintmax_t)INTMAX_MAX + 1 : (uintmax_t)INTMAX_MAX;
        if (overflow || value > limit) {
            value = limit;
        }
    } else if (overflow) {
        /* strtoumax: UINTMAX_MAX, and a minus sign does not apply. */
        value = UINTMAX_MAX;
        negative = false;
    }
    *out = negative ? (uintmax_t)0 - value : value;
    return true;
}

static bool match_word(const unsigned char* s, int left, const char* word) {
    size_t n = strlen(word);
    if ((size_t)left < n) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        if (lower(s[i]) != word[i]) {
            return false;
        }
    }
    return true;
}

/* Copy the longest prefix of *in (at most width characters) that has the
 * shape of a C floating constant, inf or nan into buf. strtod then decides
 * how much of it is a number. */
static size_t float_token(const unsigned char* s, int width, char* buf, size_t cap) {
    int left = width < (int)cap - 1 ? width : (int)cap - 1;
    size_t n = 0;
#define TAKE() (buf[n++] = (char)*s++, left--)
    if (left > 0 && (*s == '+' || *s == '-')) {
        TAKE();
    }
    if (match_word(s, left, "infinity")) {
        for (int i = 0; i < 8; i++) {
            TAKE();
        }
    } else if (match_word(s, left, "inf")) {
        for (int i = 0; i < 3; i++) {
            TAKE();
        }
    } else if (match_word(s, left, "nan")) {
        for (int i = 0; i < 3; i++) {
            TAKE();
        }
        if (left > 0 && *s == '(') {
            const unsigned char* close = s + 1;
            int span = 1;
            while (span < left && *close != ')' && *close != '\0') {
                close++;
                span++;
            }
            if (span < left && *close == ')') {
                for (int i = 0; i <= span; i++) {
                    TAKE();
                }
            }
        }
    } else {
        int base = 10;
        if (left > 1 && s[0] == '0' && lower(s[1]) == 'x') {
            TAKE();
            TAKE();
            base = 16;
        }
        while (left > 0 && digit_value(*s) < base) {
            TAKE();
        }
        if (left > 0 && *s == '.') {
            TAKE();
            while (left > 0 && digit_value(*s) < base) {
                TAKE();
            }
        }
        const int exp_char = base == 16 ? 'p' : 'e';
        if (left > 0 && lower(*s) == exp_char) {
            TAKE();
            if (left > 0 && (*s == '+' || *s == '-')) {
                TAKE();
            }
            while (left > 0 && *s >= '0' && *s <= '9') {
                TAKE();
            }
        }
    }
#undef TAKE
    buf[n] = '\0';
    return n;
}

/* Parse a %[ scanset at *f (just past the '['). Sets f past the closing ']'.
 * Returns false for an unterminated set. */
static bool parse_scanset(const unsigned char** f, bool set[256]) {
    const unsigned char* p = *f;
    bool invert = false;
    if (*p == '^') {
        invert = true;
        p++;
    }
    memset(set, 0, 256 * sizeof(bool));
    if (*p == ']') {
        set[']'] = true;
        p++;
    }
    while (*p != ']') {
        if (*p == '\0') {
            return false;
        }
        if (p[1] == '-' && p[2] != ']' && p[2] != '\0' && p[2] >= p[0]) {
            for (int c = p[0]; c <= p[2]; c++) {
                set[c] = true;
            }
            p += 3;
        } else {
            set[*p] = true;
            p++;
        }
    }
    if (invert) {
        for (int c = 0; c < 256; c++) {
            set[c] = !set[c];
        }
    }
    set[0] = false;
    *f = p + 1;
    return true;
}

int pc_vsscanf(const char* str, const char* fmt, va_list ap) {
    const unsigned char* in = (const unsigned char*)str;
    const unsigned char* f = (const unsigned char*)fmt;
    int assigned = 0;
    bool converted = false;

/* Input ran out: EOF if nothing has been converted yet (C11 7.21.6.2p16). */
#define INPUT_FAILURE() return (converted || assigned) ? assigned : -1

    while (*f != '\0') {
        if (is_space(*f)) {
            while (is_space(*f)) {
                f++;
            }
            while (is_space(*in)) {
                in++;
            }
            continue;
        }
        if (*f != '%' || f[1] == '%') {
            if (*f == '%') {
                f++;
                while (is_space(*in)) {
                    in++;
                }
            }
            if (*in == '\0') {
                INPUT_FAILURE();
            }
            if (*in != *f) {
                return assigned;
            }
            in++;
            f++;
            continue;
        }

        f++;
        const bool suppress = *f == '*';
        if (suppress) {
            f++;
        }
        int width = 0;
        while (*f >= '0' && *f <= '9') {
            if (width < 100000000) {
                width = width * 10 + (*f - '0');
            }
            f++;
        }
        enum Length len = LEN_NONE;
        switch (*f) {
        case 'h':
            len = f[1] == 'h' ? LEN_HH : LEN_H;
            f += len == LEN_HH ? 2 : 1;
            break;
        case 'l':
            len = f[1] == 'l' ? LEN_LL : LEN_L;
            f += len == LEN_LL ? 2 : 1;
            break;
        case 'j':
            len = LEN_J;
            f++;
            break;
        case 'z':
            len = LEN_Z;
            f++;
            break;
        case 't':
            len = LEN_T;
            f++;
            break;
        case 'L':
            len = LEN_BIG_L;
            f++;
            break;
        default:
            break;
        }
        const int conv = *f++;
        if (conv == '\0') {
            return assigned;
        }
        if (len == LEN_L && (conv == 'c' || conv == 's' || conv == '[')) {
            return assigned; /* wide characters: unsupported, see pc_stdio.h */
        }

        if (conv == 'n') {
            if (!suppress) {
                store_int(
                    va_arg(ap, void*), len, (uintmax_t)(in - (const unsigned char*)str), false);
            }
            continue;
        }
        if (conv != 'c' && conv != '[') {
            while (is_space(*in)) {
                in++;
            }
        }
        if (*in == '\0') {
            INPUT_FAILURE();
        }

        switch (conv) {
        case 'd':
        case 'i':
        case 'o':
        case 'u':
        case 'x':
        case 'X':
        case 'p': {
            const int base = conv == 'd' || conv == 'u' ? 10 :
                             conv == 'i'                ? 0 :
                             conv == 'o'                ? 8 :
                                                          16;
            uintmax_t v;
            if (!scan_int(&in, width > 0 ? width : INT32_MAX, base, conv == 'd' || conv == 'i', &v))
            {
                return assigned;
            }
            if (!suppress) {
                store_int(va_arg(ap, void*), len, v, conv == 'p');
                assigned++;
            }
            break;
        }
        case 'a':
        case 'A':
        case 'e':
        case 'E':
        case 'f':
        case 'F':
        case 'g':
        case 'G': {
            char buf[512];
            if (float_token(in, width > 0 ? width : INT32_MAX, buf, sizeof(buf)) == 0) {
                return assigned;
            }
            char* end;
            if (len == LEN_NONE) {
                const float v = strtof(buf, &end);
                if (end == buf) {
                    return assigned;
                }
                if (!suppress) {
                    *va_arg(ap, float*) = v;
                }
            } else {
                const double v = strtod(buf, &end);
                if (end == buf) {
                    return assigned;
                }
                if (!suppress) {
                    if (len == LEN_BIG_L) {
                        *va_arg(ap, long double*) = (long double)v;
                    } else {
                        *va_arg(ap, double*) = v;
                    }
                }
            }
            in += end - buf;
            if (!suppress) {
                assigned++;
            }
            break;
        }
        case 'c': {
            const int count = width > 0 ? width : 1;
            char* dst = suppress ? NULL : va_arg(ap, char*);
            for (int i = 0; i < count; i++) {
                if (*in == '\0') {
                    INPUT_FAILURE();
                }
                if (dst != NULL) {
                    dst[i] = (char)*in;
                }
                in++;
            }
            if (!suppress) {
                assigned++;
            }
            break;
        }
        case 's':
        case '[': {
            bool set[256];
            if (conv == '[') {
                if (!parse_scanset(&f, set)) {
                    return assigned;
                }
            } else {
                for (int c = 0; c < 256; c++) {
                    set[c] = c != 0 && !is_space(c);
                }
            }
            char* dst = suppress ? NULL : va_arg(ap, char*);
            const int limit = width > 0 ? width : INT32_MAX;
            int count = 0;
            while (count < limit && set[*in]) {
                if (dst != NULL) {
                    dst[count] = (char)*in;
                }
                in++;
                count++;
            }
            if (count == 0) {
                return assigned;
            }
            if (dst != NULL) {
                dst[count] = '\0';
                assigned++;
            }
            break;
        }
        default:
            return assigned;
        }
        converted = true;
    }
#undef INPUT_FAILURE
    return assigned;
}
