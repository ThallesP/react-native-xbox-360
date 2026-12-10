import sys
import time

from evdev import AbsInfo, UInput, ecodes

BUTTONS = {
    "a": ecodes.BTN_SOUTH,
    "b": ecodes.BTN_EAST,
    "x": ecodes.BTN_NORTH,
    "y": ecodes.BTN_WEST,
    "lb": ecodes.BTN_TL,
    "rb": ecodes.BTN_TR,
    "back": ecodes.BTN_SELECT,
    "start": ecodes.BTN_START,
    "guide": ecodes.BTN_MODE,
    "ls": ecodes.BTN_THUMBL,
    "rs": ecodes.BTN_THUMBR,
}

HAT = {
    "up": (ecodes.ABS_HAT0Y, -1),
    "down": (ecodes.ABS_HAT0Y, 1),
    "left": (ecodes.ABS_HAT0X, -1),
    "right": (ecodes.ABS_HAT0X, 1),
}

AXES = {
    "rs-down": (ecodes.ABS_RY, 32767),
    "rs-up": (ecodes.ABS_RY, -32767),
    "lt": (ecodes.ABS_Z, 255),
    "rt": (ecodes.ABS_RZ, 255),
}


def create_device():
    stick = AbsInfo(value=0, min=-32768, max=32767, fuzz=16, flat=128, resolution=0)
    trigger = AbsInfo(value=0, min=0, max=255, fuzz=0, flat=0, resolution=0)
    hat = AbsInfo(value=0, min=-1, max=1, fuzz=0, flat=0, resolution=0)
    capabilities = {
        ecodes.EV_KEY: list(BUTTONS.values()),
        ecodes.EV_ABS: [
            (ecodes.ABS_X, stick),
            (ecodes.ABS_Y, stick),
            (ecodes.ABS_RX, stick),
            (ecodes.ABS_RY, stick),
            (ecodes.ABS_Z, trigger),
            (ecodes.ABS_RZ, trigger),
            (ecodes.ABS_HAT0X, hat),
            (ecodes.ABS_HAT0Y, hat),
        ],
    }
    return UInput(capabilities, name="Microsoft X-Box 360 pad", vendor=0x045E, product=0x028E, version=0x0114, bustype=ecodes.BUS_USB)


def press(device, name, held_seconds):
    if name in BUTTONS:
        device.write(ecodes.EV_KEY, BUTTONS[name], 1)
        device.syn()
        time.sleep(held_seconds)
        device.write(ecodes.EV_KEY, BUTTONS[name], 0)
        device.syn()
        return
    axis, value = HAT.get(name) or AXES[name]
    device.write(ecodes.EV_ABS, axis, value)
    device.syn()
    time.sleep(held_seconds)
    device.write(ecodes.EV_ABS, axis, 0)
    device.syn()


def main():
    script = sys.argv[1] if len(sys.argv) > 1 else ""
    lifetime = float(sys.argv[2]) if len(sys.argv) > 2 else 30.0
    device = create_device()
    started = time.time()
    print("virtual gamepad ready", flush=True)
    for step in filter(None, script.split(",")):
        at, name, *held = step.split(":")
        time.sleep(max(0.0, started + float(at) - time.time()))
        press(device, name, float(held[0]) if held else 0.12)
        print(f"{time.time() - started:.2f}s {name}", flush=True)
    time.sleep(max(0.0, started + lifetime - time.time()))
    device.close()


main()
