#!/usr/bin/env python3
"""Issue #174: each game pad read gets the GC adapter's newest report.

Builds the real HSD_PadRenewRawStatus with controller.c's flags and the real
keyboard.c and gcadapter.c with keyboard.c's, then runs
tools/test_pad_read_timing.c against them.
"""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

from net_test_support import build_dir, standalone_compile_args

root = Path(__file__).resolve().parent.parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--build', type=Path, default=build_dir(root))
options = parser.parse_args()
entries = json.loads((options.build / 'compile_commands.json').read_text())


def entry_for(suffix):
    return next(e for e in entries if e['file'].endswith(suffix))


game = entry_for('/sysdolphin/baselib/controller.c')
platform = entry_for('/pc/keyboard.c')
sections = ['-UNDEBUG', '-ffunction-sections', '-fdata-sections']
with tempfile.TemporaryDirectory(prefix='pad-read-timing-') as directory:
    game_object = str(Path(directory) / 'game.o')
    executable = str(Path(directory) / 'test')
    subprocess.run(standalone_compile_args(game) + sections + [
        '-c', str(root / 'tools/test_pad_read_timing_game.c'), '-o', game_object,
    ], cwd=game['directory'], check=True)
    subprocess.run(standalone_compile_args(platform) + sections + [
        '-Wl,--gc-sections', '-no-pie', str(root / 'tools/test_pad_read_timing.c'),
        game_object, '-o', executable,
    ], cwd=platform['directory'], check=True)
    subprocess.run([executable], check=True)
