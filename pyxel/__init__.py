import math
import os
import random
import tomllib
import zipfile

import _pyxel_native as _nat

Image = _nat.Image
Font = _nat.Font

WINDOW_STATE_ENV = "PYXEL_WINDOW_STATE"

# Key constants
KEY_NONE = 0
KEY_BACKSPACE = 8
KEY_TAB = 9
KEY_RETURN = 13
KEY_ESCAPE = 27
KEY_SPACE = 32
KEY_0 = 48
KEY_1 = 49
KEY_2 = 50
KEY_3 = 51
KEY_4 = 52
KEY_5 = 53
KEY_6 = 54
KEY_7 = 55
KEY_8 = 56
KEY_9 = 57
KEY_A = 97
KEY_D = 100
KEY_H = 104
KEY_I = 105
KEY_J = 106
KEY_K = 107
KEY_L = 108
KEY_S = 115
KEY_W = 119
KEY_X = 120
KEY_Z = 122

KEY_RIGHT = 0x4000004F
KEY_LEFT = 0x40000050
KEY_DOWN = 0x40000051
KEY_UP = 0x40000052
KEY_LCTRL = 0x400000E0
KEY_LSHIFT = 0x400000E1
KEY_LALT = 0x400000E2
KEY_RCTRL = 0x400000E4
KEY_RSHIFT = 0x400000E5
KEY_RALT = 0x400000E6
KEY_SHIFT = 0x40000100

MOUSE_BUTTON_LEFT = 0x20000001
MOUSE_BUTTON_MIDDLE = 0x20000002
MOUSE_BUTTON_RIGHT = 0x20000003

GAMEPAD1_AXIS_LEFTX = 0x30000000
GAMEPAD1_AXIS_LEFTY = 0x30000001
GAMEPAD1_AXIS_RIGHTX = 0x30000002
GAMEPAD1_AXIS_RIGHTY = 0x30000003
GAMEPAD1_BUTTON_A = 0x30000010
GAMEPAD1_BUTTON_B = 0x30000011
GAMEPAD1_BUTTON_X = 0x30000012
GAMEPAD1_BUTTON_Y = 0x30000013
GAMEPAD1_BUTTON_BACK = 0x30000014
GAMEPAD1_BUTTON_GUIDE = 0x30000015
GAMEPAD1_BUTTON_START = 0x30000016
GAMEPAD1_BUTTON_LEFTSTICK = 0x30000017
GAMEPAD1_BUTTON_RIGHTSTICK = 0x30000018
GAMEPAD1_BUTTON_LEFTSHOULDER = 0x30000019
GAMEPAD1_BUTTON_RIGHTSHOULDER = 0x3000001A
GAMEPAD1_BUTTON_DPAD_UP = 0x3000001B
GAMEPAD1_BUTTON_DPAD_DOWN = 0x3000001C
GAMEPAD1_BUTTON_DPAD_LEFT = 0x3000001D
GAMEPAD1_BUTTON_DPAD_RIGHT = 0x3000001E

DEFAULT_COLORS = [
    0x000000, 0x2B335F, 0x7E2072, 0x19959C,
    0x8B4852, 0x395C98, 0xA9C1FF, 0xEEEEEE,
    0xD4186C, 0xD38441, 0xE9C35B, 0x70C6A9,
    0x7696DE, 0xA3A3A3, 0xFF9798, 0xEDC7B0,
]

_NOTE_MAP = {"c": 0, "d": 2, "e": 4, "f": 5, "g": 7, "a": 9, "b": 11}
_TONE_MAP = {"t": 0, "s": 1, "p": 2, "n": 3}
_EFF_MAP = {"n": 0, "s": 1, "v": 2, "f": 3, "h": 4, "q": 5}


def _parse_notes(s):
    res = []
    s = s.lower().replace(" ", "")
    i = 0
    n = len(s)
    while i < n:
        c = s[i]
        if c == "r":
            res.append(-1)
            i += 1
        elif c in _NOTE_MAP:
            val = _NOTE_MAP[c]
            i += 1
            if i < n and s[i] == "#":
                val += 1
                i += 1
            elif i < n and s[i] == "-":
                val -= 1
                i += 1
            if i < n and s[i].isdigit():
                octave = int(s[i])
                i += 1
            else:
                octave = 2
            res.append(max(0, min(59, octave * 12 + val)))
        else:
            i += 1
    return res


def _parse_tones(s):
    return [_TONE_MAP[c] for c in s.lower() if c in _TONE_MAP]


def _parse_vols(s):
    return [int(c) for c in s if "0" <= c <= "7"]


def _parse_effs(s):
    return [_EFF_MAP[c] for c in s.lower() if c in _EFF_MAP]


class ColorList(list):
    def __setitem__(self, idx, val):
        if isinstance(idx, int):
            while len(self) <= idx:
                super().append(0)
            super().__setitem__(idx, int(val))
            _nat.set_palette_entry(idx, int(val))
        else:
            super().__setitem__(idx, val)
            _nat.set_palette(self)

    def from_list(self, lst):
        self.clear()
        self.extend(int(x) for x in lst)
        _nat.set_palette(self)


class Channel:
    def __init__(self, idx=-1, gain=0.125):
        self._idx = idx
        self._gain = float(gain)

    @property
    def gain(self):
        return self._gain

    @gain.setter
    def gain(self, val):
        self._gain = float(val)
        if self._idx >= 0:
            _nat.set_channel_gain(self._idx, self._gain)


class ChannelList(list):
    def from_list(self, lst):
        self.clear()
        for i, ch in enumerate(lst):
            ch._idx = i
            _nat.set_channel_gain(i, ch.gain)
            self.append(ch)

    def __setitem__(self, idx, ch):
        ch._idx = idx
        _nat.set_channel_gain(idx, ch.gain)
        super().__setitem__(idx, ch)


_next_dynamic_sound = 64


class Sound:
    def __init__(self, idx=None):
        global _next_dynamic_sound
        if idx is None:
            self._idx = _next_dynamic_sound
            _next_dynamic_sound = 64 + ((_next_dynamic_sound - 64 + 1) % 64)
        else:
            self._idx = idx
        self.notes = []
        self.tones = []
        self.volumes = []
        self.effects = []
        self.speed = 30

    def set(self, notes, tones, volumes, effects, speed):
        self.notes = _parse_notes(notes) if isinstance(notes, str) else list(notes)
        self.tones = _parse_tones(tones) if isinstance(tones, str) else list(tones)
        self.volumes = _parse_vols(volumes) if isinstance(volumes, str) else list(volumes)
        self.effects = _parse_effs(effects) if isinstance(effects, str) else list(effects)
        self.speed = int(speed)
        _nat.set_sound_synth(self._idx, self.notes, self.tones, self.volumes, self.effects, self.speed)

    def pcm(self, filename):
        _nat.set_sound_pcm(self._idx, str(filename))


class ResetRequested(BaseException):
    pass


# Module globals
width = 256
height = 240
frame_count = 0
mouse_x = 0
mouse_y = 0
mouse_wheel = 0
screen = None
colors = ColorList(DEFAULT_COLORS)
images = []
sounds = []
channels = ChannelList()


def _sync_state():
    global frame_count, mouse_x, mouse_y, mouse_wheel
    frame_count, mouse_x, mouse_y, mouse_wheel = _nat.get_state()


def init(w, h, title="Pyxel", fps=30, quit_key=KEY_ESCAPE,
         display_scale=3, capture_scale=2, capture_sec=10):
    global width, height, screen, images, sounds, channels, colors
    width = int(w)
    height = int(h)
    screen = _nat.init(width, height, title=title, fps=int(fps),
                       quit_key=int(quit_key), display_scale=int(display_scale))
    colors = ColorList(DEFAULT_COLORS)
    _nat.set_palette(colors)
    images = [Image(256, 256) for _ in range(3)]
    sounds = [Sound(i) for i in range(64)]
    channels = ChannelList([Channel(i, 0.125) for i in range(4)])
    for i in range(4):
        _nat.set_channel_gain(i, 0.125)


def load(filename, incl_images=True, incl_tilemaps=True, incl_sounds=True, incl_musics=True):
    # Check for accompanying .pyxpal file
    pal_path = os.path.splitext(filename)[0] + ".pyxpal"
    if os.path.exists(pal_path):
        with open(pal_path, "r", encoding="utf-8") as pf:
            pal_vals = [int(line.strip(), 16) for line in pf if line.strip()]
        if pal_vals:
            colors.from_list(pal_vals)

    with zipfile.ZipFile(filename, "r") as z:
        if "pyxel_resource.toml" in z.namelist():
            data = tomllib.loads(z.read("pyxel_resource.toml").decode("utf-8"))
            if incl_images and "images" in data:
                for idx, img_entry in enumerate(data["images"]):
                    if idx >= len(images):
                        break
                    iw = int(img_entry.get("width", 256))
                    ih = int(img_entry.get("height", 256))
                    rows = img_entry.get("data", [])
                    bank = Image(iw, ih)
                    ptr = bank.data_ptr()
                    for y, row in enumerate(rows):
                        if y >= ih:
                            break
                        if isinstance(row, list):
                            row_b = bytes(row[:iw])
                        elif isinstance(row, str):
                            row_b = bytes(int(c, 16) for c in row[:iw])
                        else:
                            continue
                        ptr[y * iw : y * iw + len(row_b)] = row_b
                    images[idx] = bank
            if incl_sounds and "sounds" in data:
                for idx, snd_entry in enumerate(data["sounds"]):
                    if idx >= len(sounds):
                        break
                    notes = snd_entry.get("notes", [])
                    tones = snd_entry.get("tones", [])
                    vols = snd_entry.get("volumes", [])
                    effs = snd_entry.get("effects", [])
                    speed = int(snd_entry.get("speed", 30))
                    sounds[idx].set(notes, tones, vols, effs, speed)


def blt(x, y, img, u, v, w, h, colkey=None, rotate=None, scale=None):
    src = images[img] if isinstance(img, int) else img
    _nat.blt(x, y, src, u, v, w, h, colkey, rotate, scale)


def play(ch, snd, sec=None, tick=None, loop=False, resume=False):
    if isinstance(snd, Sound):
        snd_idx = snd._idx
    elif isinstance(snd, (list, tuple)) and snd:
        first = snd[0]
        snd_idx = first._idx if isinstance(first, Sound) else int(first)
    else:
        snd_idx = int(snd)
    start_sec = float(sec) if sec is not None else (float(tick) / 120.0 if tick is not None else 0.0)
    _nat.play(int(ch), snd_idx, start_sec, bool(loop), bool(resume))


def stop(ch=None):
    _nat.stop(ch)


def play_pos(ch):
    return _nat.play_pos(int(ch))


def cls(col): _nat.cls(int(col))
def pset(x, y, col): _nat.pset(x, y, int(col))
def pget(x, y): return _nat.pget(x, y)
def rect(x, y, w, h, col): _nat.rect(x, y, w, h, int(col))
def rectb(x, y, w, h, col): _nat.rectb(x, y, w, h, int(col))
def line(x1, y1, x2, y2, col): _nat.line(x1, y1, x2, y2, int(col))
def text(x, y, s, col, font=None): _nat.text(x, y, str(s), int(col), font)
def pal(col1=None, col2=None): _nat.pal(col1, col2)
def dither(alpha): _nat.dither(float(alpha))
def camera(x=None, y=None): _nat.camera(x, y)
def clip(x=None, y=None, w=None, h=None): _nat.clip(x, y, w, h)
def btn(key): return _nat.btn(int(key))
def btnp(key, hold=None, repeat=None): return _nat.btnp(int(key), hold, repeat)
def btnv(key): return _nat.btnv(int(key))
def fullscreen(is_fullscreen=True): pass
def mouse(visible=True): pass
def screen_mode(mode=0): _nat.screen_mode(int(mode))
def quit(): _nat.quit()
def reset(): _nat.reset()


def sin(deg): return math.sin(math.radians(deg))
def cos(deg): return math.cos(math.radians(deg))
def rndi(a, b): return random.randint(int(a), int(b))
def rndf(a, b): return random.uniform(float(a), float(b))


def run(update, draw):
    should_reset = _nat.run(update, draw, _sync_state)
    if should_reset:
        raise ResetRequested()
