import time
import vgamepad as vg

commands = {
    "A": vg.XUSB_BUTTON.XUSB_GAMEPAD_A,
    "B": vg.XUSB_BUTTON.XUSB_GAMEPAD_B,
    "X": vg.XUSB_BUTTON.XUSB_GAMEPAD_X,
    "Y": vg.XUSB_BUTTON.XUSB_GAMEPAD_Y,
    "START": vg.XUSB_BUTTON.XUSB_GAMEPAD_START,
    "BACK": vg.XUSB_BUTTON.XUSB_GAMEPAD_BACK,
}

pad = vg.VX360Gamepad()
print("pad connected", flush=True)
last = ""
while True:
    try:
        with open(r"C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT\pad_cmd.txt", "r") as handle:
            text = handle.read().strip().upper()
    except OSError:
        text = ""
    if text and text != last:
        if text in commands:
            pad.press_button(commands[text])
            pad.update()
            time.sleep(0.25)
            pad.release_button(commands[text])
            pad.update()
        print("sent", text, flush=True)
    last = text
    time.sleep(0.1)
