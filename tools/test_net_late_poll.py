#!/usr/bin/env python3
"""A fresh tick polls current hardware; replay/advance reuse the sent sample."""
from pathlib import Path
import subprocess
import tempfile
ROOT = Path(__file__).resolve().parents[1]
s = (ROOT / 'src/pc/net.c').read_text()
a = s.index('static void capture_local_sample(')
b = s.index('/* A fresh frame:', a)
source = r'''
#include <assert.h>
#include <stdbool.h>
typedef struct { int button; } PADStatus;
static PADStatus s_raw_last;
static int polls, refreshes, refreshed_at_poll = -1;
/* The adapter's newest report reaches the pads before the read (keyboard.c).
 * Not static, so a capture that never calls it fails the asserts below
 * rather than the build. */
void pc_pad_before_read(void);
void pc_pad_before_read(void) {
    ++refreshes;
    refreshed_at_poll = polls;
}
static void PADRead(PADStatus* pads) {
    ++polls;
    for (int i=0;i<4;++i) pads[i].button=100+i;
}
''' + s[a:b] + r'''
int main(void) {
    s_raw_last.button=7;
    capture_local_sample(false);
    assert(polls==0 && refreshes==0 && s_raw_last.button==7);
    capture_local_sample(true);
    assert(polls==1 && s_raw_last.button==100);
    assert(refreshes==1 && refreshed_at_poll==0); /* once, before the read */
    capture_local_sample(false);
    assert(polls==1 && refreshes==1 && s_raw_last.button==100);
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'test.c'; p.write_text(source)
    subprocess.run(['cc','-std=c11','-Wall','-Werror',str(p),'-o',d+'/test'],check=True)
    subprocess.run([d+'/test'],check=True)
print('PASS: late fresh input, adapter refreshed once before it, replay/advance sample kept')
