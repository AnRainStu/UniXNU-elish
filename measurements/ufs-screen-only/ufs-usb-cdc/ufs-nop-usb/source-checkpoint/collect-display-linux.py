#!/usr/bin/env python3
"""Use the existing USB screenshot collector with Linux CDC discovery."""
import runpy
import sys
import time
from pathlib import Path

capture_dir, port_name, *args = sys.argv[1:]
board = Path(capture_dir)
locate = runpy.run_path(str(board / "capture.py"))
devices, attribute = locate["DEVICES"], locate["attribute"]
port = devices / port_name
if port.parent != devices:
    raise SystemExit("Provide the elish USB port name, without a path")
script = board / ".cache/usb-source/scripts/collect-xnu-usb.py"
main = runpy.run_path(str(script))["main"]


def find(serial, wait, observations=None, should_stop=None):
    deadline = time.monotonic() + wait
    while time.monotonic() < deadline:
        if should_stop and should_stop():
            raise main.__globals__["CaptureStopped"]()
        identity = tuple(attribute(port, name) for name in ("idVendor", "idProduct", "serial"))
        if identity == ("1209", "316d", serial):
            endpoints = [node for interface in devices.glob(port.name + ":*")
                         for node in interface.glob("tty/ttyACM*")]
            if len(endpoints) == 1:
                return str(Path("/dev") / endpoints[0].name)
            if len(endpoints) > 1:
                raise RuntimeError("More than one CDC endpoint on the elish USB port")
        time.sleep(0.05)
    raise RuntimeError("elish CDC did not attach")


main.__globals__["find"] = find
sys.argv = [str(script), *args]
main()
