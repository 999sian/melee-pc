#!/usr/bin/env python3
"""Check the iOS GCC bridge's variadic redirect and post-link check (#161)."""
import contextlib
import io
import os
from pathlib import Path
import runpy
import struct
import sys
import tempfile
import unittest
from unittest.mock import patch

import ios_varargs
from ios_varargs import c_name, redirect_asm_line, variadic_names, violations

LAUNCHER = Path(__file__).with_name('gcc_ios_launcher.py')


def macho_object(imports=(), exports=()):
    """A minimal arm64 MH_OBJECT whose only load command is LC_SYMTAB."""
    names = [f'_{n}' for n in (*imports, *exports)]
    strings = b'\0' + b''.join(n.encode() + b'\0' for n in names)
    symbols, offset = b'', 1
    for i, name in enumerate(names):
        defined = i >= len(imports)
        # N_SECT | N_EXT in section 1, or N_UNDF | N_EXT.
        symbols += struct.pack('<IBBHQ', offset, 0x0f if defined else 0x01,
                               1 if defined else 0, 0, 16 * i if defined else 0)
        offset += len(name) + 1
    symoff = 32 + 24
    header = struct.pack('<8I', 0xfeedfacf, 0x0100000c, 0, 1, 1, 24, 0, 0)
    symtab = struct.pack('<6I', 2, 24, symoff, len(names), symoff + len(symbols), len(strings))
    return header + symtab + symbols + strings


class Redirect(unittest.TestCase):
    def test_calls_and_addresses_take_the_gcc_stand_in(self):
        cases = {
            '\tbl\t_sprintf\n': '\tbl\t_pc_ios_sprintf\n',
            '\tbl\t___sprintf_chk\n': '\tbl\t_pc_ios_sprintf_chk\n',
            '\tb\t_OSPanic\n': '\tb\t_pc_ios_OSPanic\n',
            '\tadrp\tx0, :got:_OSReport\n': '\tadrp\tx0, :got:_pc_ios_OSReport\n',
            '\tldr\tx0, [x0, :got_lo12:_vsnprintf]\n':
                '\tldr\tx0, [x0, :got_lo12:_pc_ios_vsnprintf]\n',
            '\t.xword\t_pc_log_line\n': '\t.xword\t_pc_ios_log_line\n',
        }
        for before, after in cases.items():
            self.assertEqual(redirect_asm_line(before), after)

    def test_other_symbols_and_strings_are_untouched(self):
        for line in ('\tbl\t_printf_core\n', '\tbl\t_pc_ios_sprintf\n', '\tbl\t_mysprintf\n',
                     '\tbl\t_DevText_Printf\n', '\tbl\tsprintf\n', '\tbl\t_sprintf.part.0\n',
                     '\t.string\t"_OSReport"\n', '\t.ascii\t"bl _sprintf"\n'):
            self.assertEqual(redirect_asm_line(line), line)

    def test_every_stand_in_is_defined_in_ios_varargs_c(self):
        source = (LAUNCHER.parent.parent / 'src/pc/ios_varargs.c').read_text()
        for stand_in in ios_varargs.REDIRECTS.values():
            self.assertRegex(source, rf'\b{stand_in}\(')

    def test_launcher_applies_it_to_gcc_assembly(self):
        gcc_asm = '\t.text\n_lb_8001C658:\n\tbl\t___sprintf_chk\n\tbl\t_memcpy\n'
        emitted = {}

        def run(cmd, **_):
            output = cmd[cmd.index('-o') + 1]
            if '-S' in cmd:
                Path(output).write_text(gcc_asm)
            else:
                emitted['asm'] = Path(cmd[cmd.index('-c') + 1]).read_text()
            return type('Result', (), {'returncode': 0, 'stderr': ''})()

        argv = [str(LAUNCHER), '/fake/clang', '-c', '/project/src/melee/lb/lbcardgame.c',
                '-o', 'lbcardgame.o']
        with patch.dict(os.environ, {'GCC_AARCH64_BIN': sys.executable}), \
                patch.object(sys, 'argv', argv), patch('subprocess.run', side_effect=run):
            runpy.run_path(str(LAUNCHER), run_name='__main__')
        self.assertIn('\tbl\t_pc_ios_sprintf_chk\n', emitted['asm'])
        self.assertIn('\tbl\t_memcpy\n', emitted['asm'])
        self.assertNotIn('___sprintf_chk', emitted['asm'])


class Declarations(unittest.TestCase):
    def test_finds_ellipsis_and_va_list_parameters(self):
        text = '''
            int foo(const char* fmt, ...);
            void bar(int level, va_list ap) { }
            extern int baz(int (*cb)(void), ...) __attribute__((format(printf, 1, 2)));
            int __vfoo(const char*, __darwin_va_list);
            int plain(int x);
            void takes_callback(void (*fn)(const char*, ...));
            /* int commented(...); */
            // int line_commented(...);
            const char* s = "quoted(...)";
            #define MACRO(x, ...) foo(x, __VA_ARGS__)
            #define LONG_MACRO(fmt, ...) \\
                continued(fmt, __VA_ARGS__)
        '''
        self.assertEqual(variadic_names(text), {'foo', 'bar', 'baz', '__vfoo'})

    def test_symbol_names(self):
        self.assertEqual(c_name('_open$NOCANCEL'), 'open')
        self.assertEqual(c_name('___sprintf_chk'), '__sprintf_chk')
        self.assertIsNone(c_name('ltmp0'))


class Check(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.root = Path(self.dir.name)
        (self.root / 'include').mkdir()
        (self.root / 'include/decls.h').write_text(
            'void OSReport(const char* msg, ...);\n'
            'void DevText_Printf(void* text, const char* fmt, ...);\n'
            'void* memcpy(void* d, const void* s, unsigned n);\n')

    def tearDown(self):
        self.dir.cleanup()

    def objects(self, name, objects):
        paths = []
        for i, (imports, exports) in enumerate(objects):
            path = self.root / f'{name}{i}.o'
            path.write_bytes(macho_object(imports, exports))
            paths.append(str(path))
        listing = self.root / f'{name}.txt'
        listing.write_text('\n'.join(paths) + '\n')
        return str(listing)

    def check(self, gcc, clang):
        argv = ['check', '--gcc-objects', self.objects('gcc', gcc),
                '--clang-objects', self.objects('clang', clang),
                '--scan', str(self.root / 'include'), str(self.root / 'missing')]
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            status = ios_varargs.main(argv)
        return status, out.getvalue() + err.getvalue()

    def test_redirected_build_passes(self):
        status, output = self.check(
            gcc=[(['pc_ios_OSReport', 'pc_ios_sprintf_chk', 'memcpy', 'DevText_Printf'],
                  ['lb_8001C658']),
                 (['pc_vsnprintf'], ['pc_ios_OSReport', 'pc_ios_sprintf_chk', 'DevText_Printf'])],
            clang=[(['memcpy', 'pc_ios_OSReport'], ['main'])])
        self.assertEqual(status, 0, output)
        self.assertIn('2 GCC and 1 Clang objects', output)

    def test_gcc_call_to_darwin_variadic_fails(self):
        status, output = self.check(
            gcc=[(['__sprintf_chk', 'OSReport', 'memcpy', 'vsyslog'], ['lb_8001C658'])],
            clang=[([], ['OSReport'])])
        self.assertEqual(status, 1)
        for name in ('__sprintf_chk', 'OSReport', 'vsyslog'):
            self.assertIn(f'gcc0.o: {name}: GCC game code calls a Clang/Darwin variadic', output)
        self.assertNotIn('memcpy', output)
        self.assertIn('3 variadic call(s) cross', output)

    def test_clang_call_to_gcc_variadic_fails(self):
        status, output = self.check(gcc=[([], ['DevText_Printf'])],
                                    clang=[(['DevText_Printf'], ['main'])])
        self.assertEqual(status, 1)
        self.assertIn('clang0.o: DevText_Printf: Clang code calls a GCC-compiled variadic', output)

    def test_violations_names_object_and_direction(self):
        gcc = {'a.o': ({'OSReport', 'memcpy'}, {'f'})}
        self.assertEqual(violations(gcc, {}, {'OSReport'}),
                         [('a.o', 'OSReport', 'GCC game code calls a Clang/Darwin variadic')])


if __name__ == '__main__':
    unittest.main()
