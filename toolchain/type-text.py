import ctypes
import sys
import time

x11 = ctypes.CDLL("libX11.so.6")
xtest = ctypes.CDLL("libXtst.so.6")
x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
x11.XStringToKeysym.restype = ctypes.c_ulong
x11.XStringToKeysym.argtypes = [ctypes.c_char_p]
x11.XKeysymToKeycode.restype = ctypes.c_ubyte
x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
x11.XFlush.argtypes = [ctypes.c_void_p]
xtest.XTestFakeKeyEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]

KEYSYM_NAMES = {" ": "space", ".": "period", ",": "comma", "\n": "Return", "-": "minus", "'": "apostrophe", "?": "question", "!": "exclam", ":": "colon"}


def press(display, keysym_name, shift=False):
    keycode = x11.XKeysymToKeycode(display, x11.XStringToKeysym(keysym_name.encode()))
    shift_code = x11.XKeysymToKeycode(display, x11.XStringToKeysym(b"Shift_L"))
    if shift:
        xtest.XTestFakeKeyEvent(display, shift_code, 1, 0)
    xtest.XTestFakeKeyEvent(display, keycode, 1, 0)
    xtest.XTestFakeKeyEvent(display, keycode, 0, 0)
    if shift:
        xtest.XTestFakeKeyEvent(display, shift_code, 0, 0)
    x11.XFlush(display)
    time.sleep(0.03)


def main():
    display_name, delay, text = sys.argv[1], float(sys.argv[2]), sys.argv[3]
    time.sleep(delay)
    display = x11.XOpenDisplay(display_name.encode())
    for character in text:
        name = KEYSYM_NAMES.get(character, character)
        press(display, name, shift=character.isupper() or character in "?!:")
    print("typed", len(text), "characters", flush=True)


main()
