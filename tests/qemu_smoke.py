#!/usr/bin/env python3
"""
qemu_smoke.py - the QEMU smoke test.

The game is booted in QEMU with OVMF, the screen is captured through QMP
and the input is sent through the same channel. The test walks through the
screens: the disclaimer, the menu, the office and the camera tablet, and
saves a screenshot of each.

Usage: python3 tests/qemu_smoke.py [--out DIR] [--timeout SEC]
"""

import argparse
import json
import os
import shutil
import socket
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

OVMF_CODE = "/usr/share/OVMF/OVMF_CODE_4M.fd"
OVMF_VARS = "/usr/share/OVMF/OVMF_VARS_4M.fd"

QMP_PORT = 4455


class Qmp:
    """A small QMP client."""

    def __init__(self, port):
        self.socket = socket.create_connection(("127.0.0.1", port), timeout=15)
        self.file = self.socket.makefile("rwb")
        self.command({"execute": "qmp_capabilities"})

    def command(self, payload):
        self.file.write((json.dumps(payload) + "\r\n").encode())
        self.file.flush()
        deadline = time.time() + 15
        while time.time() < deadline:
            line = self.file.readline()
            if not line:
                break
            try:
                answer = json.loads(line.decode())
            except ValueError:
                continue
            if "return" in answer or "error" in answer:
                return answer
        return {}

    def screendump(self, path):
        return self.command({
            "execute": "screendump",
            "arguments": {"filename": path},
        })

    def mouse_move(self, x, y):
        self.command({
            "execute": "input-send-event",
            "arguments": {
                "events": [{
                    "type": "abs",
                    "data": {"axis": "x", "value": x},
                }, {
                    "type": "abs",
                    "data": {"axis": "y", "value": y},
                }],
            },
        })

    def mouse_click(self, x, y):
        self.mouse_move(x, y)
        time.sleep(0.2)
        self.command({
            "execute": "input-send-event",
            "arguments": {
                "events": [{
                    "type": "btn",
                    "data": {"down": True, "button": "left"},
                }],
            },
        })
        time.sleep(0.1)
        self.command({
            "execute": "input-send-event",
            "arguments": {
                "events": [{
                    "type": "btn",
                    "data": {"down": False, "button": "left"},
                }],
            },
        })

    def key(self, key_name):
        self.command({
            "execute": "send-key",
            "arguments": {"keys": [{"type": "qcode", "data": key_name}]},
        })

    def close(self):
        try:
            self.file.close()
            self.socket.close()
        except OSError:
            pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--out", default="/tmp/fnaf_smoke")
    parser.add_argument("--timeout", type=int, default=180)
    parser.add_argument("--headless", action="store_true", default=True)
    args = parser.parse_args()

    os.makedirs(args.out, exist_ok=True)

    build = os.path.join(ROOT, "build")
    image = os.path.join(build, "BOOTX64.EFI")
    esp = os.path.join(ROOT, "esp")

    if not os.path.isfile(image):
        print("BOOTX64.EFI is missing; run 'make uefi' first", file=sys.stderr)
        return 1

    pak = os.path.join(os.path.dirname(ROOT), "fnaf1.pak")
    if os.path.isfile(pak):
        shutil.copy(pak, os.path.join(esp, "EFI", "BOOT", "fnaf1.pak"))
    else:
        print("the pak is missing; the game will report it", file=sys.stderr)

    shutil.copy(image, os.path.join(esp, "EFI", "BOOT", "BOOTX64.EFI"))

    variables = os.path.join(build, "OVMF_VARS.fd")
    shutil.copy(OVMF_VARS, variables)
    os.chmod(variables, 0o644)

    command = [
        "qemu-system-x86_64",
        "-machine", "q35",
        "-m", "2G",
        "-display", "none",
        "-drive", "if=pflash,format=raw,readonly=on,file=%s" % OVMF_CODE,
        "-drive", "if=pflash,format=raw,file=%s" % variables,
        "-drive", "format=raw,file=fat:rw:%s" % esp,
        "-serial", "null",
        "-no-reboot",
        "-nic", "none",
        # The USB tablet gives the firmware a real absolute pointer; the
        # PS/2 mouse of the default machine only reports relative motion.
        "-usb",
        "-device", "usb-tablet",
        "-qmp", "tcp:127.0.0.1:%d,server,nowait" % QMP_PORT,
    ]

    process = subprocess.Popen(command, stdout=subprocess.DEVNULL,
                               stderr=subprocess.DEVNULL)
    qmp = None
    try:
        deadline = time.time() + 30
        while time.time() < deadline:
            try:
                qmp = Qmp(QMP_PORT)
                break
            except OSError:
                time.sleep(0.5)
        if qmp is None:
            print("QEMU did not come up", file=sys.stderr)
            return 1

        # The disclaimer is skipped with a key press, the menu starts the
        # night with another one.
        steps = [
            ("disclaimer", 8.0, None),
            ("menu", 2.0, "ret"),
            ("night_start", 2.0, "ret"),
            ("office", 8.0, None),
        ]

        for name, wait, key in steps:
            time.sleep(wait)
            if key is not None:
                qmp.key(key)
                time.sleep(1.5)
            path = os.path.join(args.out, "%s.ppm" % name)
            qmp.screendump(path)
            print("%-12s -> %s" % (name, path))

        # Open the camera tablet by moving the cursor to the strip. The
        # strip is at the bottom of the 1280x720 game screen, which sits in
        # the lower part of the 1280x800 display.
        qmp.mouse_move(640, 780)
        time.sleep(1.5)
        qmp.mouse_move(640, 770)
        time.sleep(2.5)
        path = os.path.join(args.out, "cameras.ppm")
        qmp.screendump(path)
        print("%-12s -> %s" % ("cameras", path))

        return 0
    finally:
        if qmp is not None:
            qmp.close()
        process.terminate()
        try:
            process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()


if __name__ == "__main__":
    sys.exit(main())
