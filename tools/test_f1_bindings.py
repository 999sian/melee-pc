#!/usr/bin/env python3
"""Exercise F1 binding capture against controlled native input sources."""
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent.parent

def run_cpp(body):
    with tempfile.TemporaryDirectory(prefix='pad-regression-') as d:
        src = Path(d) / 'test.cpp'
        src.write_text('#include <algorithm>\n#include <cassert>\n#include <cstdint>\n#include <cstdlib>\nusing Sint16=int16_t; using s8=int8_t; using u32=uint32_t;\n' + body)
        subprocess.run(['c++', '-std=c++20', str(src), '-o', d + '/test'], check=True)
        subprocess.run([d + '/test'], check=True)

def extract(source, signature):
    start = source.index(signature)
    end = source.index('{', start) + 1
    depth = 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end]

class F1Bindings(unittest.TestCase):
    def test_f1_buttons_accept_both_stick_directions(self):
        launcher = (ROOT / 'src/pc/launcher.cpp').read_text()
        body = launcher[launcher.index('    void poll_binding() {'):launcher.index('    void cancel_binding() {')]
        to_input = extract(launcher, 'std::optional<PhysicalInput> input(int native, PADSignedNativeAxis axis)')
        run_cpp('''
#include <optional>
#include <variant>
constexpr int PAD_BUTTON_COUNT=12;
struct { int menu_button=4; } prefs;
enum PADAxisSign { AXIS_SIGN_NEGATIVE=-1, AXIS_SIGN_POSITIVE=1 };
struct PADSignedNativeAxis { int nativeAxis; PADAxisSign sign; };
using SDL_GamepadButton=int; using SDL_GamepadAxis=int;
constexpr int SDL_GAMEPAD_BUTTON_COUNT=26, SDL_GAMEPAD_AXIS_COUNT=6, SFX_CONFIRM=1;
constexpr int key_buttons[PAD_BUTTON_COUNT]={256,512,1024,2048,4096,16,64,32,8,4,1,2};
PADSignedNativeAxis pulled{2,AXIS_SIGN_POSITIVE};
int native_button=-1;
int PADGetNativeButtonPressed(int) { return native_button; }
PADSignedNativeAxis PADGetNativeAxisPulled(int) { return pulled; }
void lbAudioAx_80024030(int) {}
namespace aurora::pad { void save_profiles() {} }
namespace padmap {
struct PhysicalInput {
    struct GamepadButton { SDL_GamepadButton button; };
    struct GamepadAxis { enum class Direction { Full, Positive, Negative }; SDL_GamepadAxis axis; Direction direction; };
    std::variant<GamepadButton, GamepadAxis> control;
};
using Direction = PhysicalInput::GamepadAxis::Direction;
''' + to_input + '''
std::optional<PhysicalInput> captured; int captured_button=-1;
bool bind_button(int, int button, const PhysicalInput& in) { captured=in; captured_button=button; return true; }
bool bind_axis(int, int, const PhysicalInput& in) { captured=in; return true; }
}
struct Menu { int binding=0,pad_port=0; bool binding_axis=false,binding_armed=true;
void label(const char*,const char*) {} void refresh_bindings() {} void saved() {}
''' + body + '''};
int main() {
  using padmap::PhysicalInput; using padmap::Direction;
  Menu menu; menu.poll_binding();
  auto axis = std::get<PhysicalInput::GamepadAxis>(padmap::captured->control);
  assert(axis.axis==2 && axis.direction==Direction::Positive && padmap::captured_button==256);
  pulled.sign=AXIS_SIGN_NEGATIVE; menu.binding=0; menu.poll_binding();
  axis = std::get<PhysicalInput::GamepadAxis>(padmap::captured->control);
  assert(axis.axis==2 && axis.direction==Direction::Negative);
  native_button=3; menu.binding=1; menu.poll_binding();  // a button wins over the pulled stick
  assert(std::get<PhysicalInput::GamepadButton>(padmap::captured->control).button==3);
  assert(padmap::captured_button==512);
  menu.binding=12; native_button=9; menu.poll_binding(); assert(prefs.menu_button==9);
  assert(menu.binding==-1);
}
''')

if __name__ == '__main__': unittest.main()
