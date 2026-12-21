#!/usr/bin/env python3
"""Keep the iOS game code's variadic calls on its own ABI (issue #161).

On iOS, tools/gcc_ios_launcher.py compiles melee_game with
aarch64-linux-gnu-gcc, so those objects use the Linux AAPCS64: variadic
arguments in x0-x7/v0-v7, va_list a 32-byte struct. Everything else is Apple
Clang, whose arm64 ABI puts every variadic argument on the stack and makes
va_list a char*. A GCC call to a Darwin variadic receives garbage.

REDIRECTS maps each Darwin variadic the game code calls to a GCC-compiled
stand-in in src/pc/ios_varargs.c with the same signature; the launcher applies
it to GCC's assembly with redirect_asm_line().

`ios_varargs.py check` runs after the iOS link (CMakeLists.txt). It fails if
a GCC object still imports a function declared variadic, or with a va_list
parameter, that GCC code does not define, or if a Clang object imports a
GCC-defined one: either call would cross the ABI boundary.
"""
import argparse
from pathlib import Path
import re
import sys

from macho_snapshot import images

# Darwin symbol (C name) -> GCC-compiled stand-in in src/pc/ios_varargs.c.
REDIRECTS = {
    'sprintf': 'pc_ios_sprintf',
    'vsprintf': 'pc_ios_vsprintf',
    'snprintf': 'pc_ios_snprintf',
    'vsnprintf': 'pc_ios_vsnprintf',
    # The SDK's _FORTIFY_SOURCE headers rewrite the four above to these.
    '__sprintf_chk': 'pc_ios_sprintf_chk',
    '__vsprintf_chk': 'pc_ios_vsprintf_chk',
    '__snprintf_chk': 'pc_ios_snprintf_chk',
    '__vsnprintf_chk': 'pc_ios_vsnprintf_chk',
    'printf': 'pc_ios_printf',
    'vprintf': 'pc_ios_vprintf',
    'fprintf': 'pc_ios_fprintf',
    'vfprintf': 'pc_ios_vfprintf',
    'sscanf': 'pc_ios_sscanf',
    'vsscanf': 'pc_ios_vsscanf',
    # src/pc (Clang) variadics declared to the game code.
    'OSReport': 'pc_ios_OSReport',
    'OSVReport': 'pc_ios_OSVReport',
    'OSPanic': 'pc_ios_OSPanic',
    'pc_log_line': 'pc_ios_log_line',
}

# GCC runs with -fleading-underscore, so C name f is assembly symbol _f.
_REFERENCE = re.compile(
    r'(?<![\w.$])_(' + '|'.join(map(re.escape, sorted(REDIRECTS, key=len, reverse=True)))
    + r')(?![\w.$])')
_STRING_DIRECTIVE = re.compile(r'\s*\.(?:ascii|asciz|string)\b')


def redirect_asm_line(line):
    """Point one line of GCC's assembly at the GCC-ABI stand-ins."""
    if _STRING_DIRECTIVE.match(line):
        return line
    return _REFERENCE.sub(lambda m: '_' + REDIRECTS[m.group(1)], line)


# ---- post-link check -------------------------------------------------------

# Floor for the header scan: the variadics this bridge exists for, plus the
# rest of libc's printf/scanf family.
SEED_VARIADICS = set(REDIRECTS) | {
    'asprintf', 'vasprintf', 'dprintf', 'vdprintf', 'scanf', 'vscanf', 'fscanf',
    'vfscanf', 'syslog', 'vsyslog', 'err', 'errx', 'warn', 'warnx', 'verr', 'verrx',
    'vwarn', 'vwarnx', 'open', 'openat', 'fcntl', 'ioctl', 'execl', 'execle', 'execlp',
}

_NOISE = re.compile(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'', re.S)
_DIRECTIVE = re.compile(r'^[ \t]*#(?:[^\n]*\\\n)*[^\n]*', re.M)
# name(params), with params allowed one level of nested parentheses.
_FUNCTION = re.compile(r'\b([A-Za-z_]\w*)\s*\(((?:[^()]|\([^()]*\))*)\)')
_NESTED = re.compile(r'\([^()]*\)')
_VA_LIST = re.compile(r'\b(?:va_list|__darwin_va_list|__builtin_va_list|__gnuc_va_list)\b')
SOURCE_SUFFIXES = {'.h', '.hpp', '.c', '.cpp', '.m', '.mm'}


def variadic_names(text):
    """Functions a C/C++ source declares with ... or a va_list parameter.

    Over-matching (a macro, a template) only adds names no C object imports.
    """
    text = _NOISE.sub(lambda m: ' ' if m.group(0)[0] == '/' else '""', text)
    text = _DIRECTIVE.sub('', text)
    names = set()
    for match in _FUNCTION.finditer(text):
        params = _NESTED.sub('', match.group(2)).strip()
        if params.endswith('...') or _VA_LIST.search(params):
            names.add(match.group(1))
    return names


def scan(roots):
    names, seen = set(SEED_VARIADICS), set()
    for root in roots:
        root = Path(root)
        if not root.is_dir():
            continue
        for path in root.rglob('*'):
            if path.suffix not in SOURCE_SUFFIXES or 'c++' in path.parts or not path.is_file():
                continue
            real = path.resolve()
            if real in seen:
                continue
            seen.add(real)
            names |= variadic_names(real.read_text(encoding='utf-8', errors='replace'))
    return names


def c_name(symbol):
    """_open$NOCANCEL -> open."""
    return symbol[1:].split('$', 1)[0] if symbol.startswith('_') else None


def symbols(paths):
    """{object path: (imported C names, exported C names)}."""
    result = {}
    for path in paths:
        imported, exported = set(), set()
        for image in images(Path(path).read_bytes()):
            imported |= {c_name(s) for s in image.imports} - {None}
            exported |= {c_name(s) for s in image.exports} - {None}
        result[path] = (imported, exported)
    return result


def violations(gcc, clang, variadic):
    """Calls that cross the ABI boundary, as (object, function, direction)."""
    gcc_defined = set().union(*(exported for _, exported in gcc.values()))
    found = []
    for path, (imported, _) in gcc.items():
        for name in sorted((imported & variadic) - gcc_defined):
            found.append((path, name, 'GCC game code calls a Clang/Darwin variadic'))
    for path, (imported, _) in clang.items():
        for name in sorted(imported & variadic & gcc_defined):
            found.append((path, name, 'Clang code calls a GCC-compiled variadic'))
    return found


def read_list(path):
    return [line.strip() for line in Path(path).read_text().splitlines() if line.strip()]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    sub = parser.add_subparsers(dest='command', required=True)
    check = sub.add_parser('check', help='verify linked iOS objects (run after linking)')
    check.add_argument('--gcc-objects', required=True,
                       help='file listing the GCC-compiled (melee_game) objects')
    check.add_argument('--clang-objects', required=True,
                       help='file listing the Clang-compiled objects linked with them')
    check.add_argument('--scan', nargs='+', default=[],
                       help='directories whose headers/sources declare the functions')
    args = parser.parse_args(argv)

    gcc = symbols(read_list(args.gcc_objects))
    clang = symbols(read_list(args.clang_objects))
    found = violations(gcc, clang, scan(args.scan))
    if found:
        for path, name, what in found:
            print(f'{path}: {name}: {what}', file=sys.stderr)
        print(f'ios_varargs: {len(found)} variadic call(s) cross the GCC/Clang ABI boundary '
              '(issue #161). Add a GCC-compiled stand-in to src/pc/ios_varargs.c and '
              'tools/ios_varargs.py REDIRECTS.', file=sys.stderr)
        return 1
    print(f'ios_varargs: {len(gcc)} GCC and {len(clang)} Clang objects keep variadic calls '
          'on their own ABI')
    return 0


if __name__ == '__main__':
    sys.exit(main())
