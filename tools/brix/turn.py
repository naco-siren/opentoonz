"""Whether somebody is sitting at this Mac: nothing opens a window while so.

NT_IDLE_SECONDS, which there.py sets, is how long the mouse and the keyboard
have to have been left alone. Asked before each start of a program (drive.py's
run(), there.py): a case that is on its way ends, and none is begun after it.
Without it nothing is started at all, for this may be the Mac that somebody
works at, unless NT_WINDOWS_HERE=1 says that windows may open here.

What the drivers send does not count: they give it to the program, not to the
system.
"""

import os
import re
import subprocess
import sys

OCCUPIED = 3  # the exit status that says so


def idle_seconds() -> float:
    said = subprocess.run(["ioreg", "-c", "IOHIDSystem", "-r", "-d", "1"], capture_output=True, text=True).stdout
    found = re.search(r'"HIDIdleTime" = (\d+)', said)
    return int(found[1]) / 1e9 if found else 0  # not known: as if there were


def locked() -> bool:
    """Whether the screen is locked. Programs run then and their windows can be
    pictured, but none is active and none is seen."""
    said = subprocess.run(["ioreg", "-n", "Root", "-d", "1"], capture_output=True, text=True).stdout
    return '"CGSSessionScreenIsLocked"=Yes' in said


def or_leave() -> None:
    """Ends this program if somebody is."""
    if os.environ.get("NT_WINDOWS_HERE") == "1":
        return
    if not os.environ.get("NT_IDLE_SECONDS"):
        print("This opens windows and takes the focus. tools/brix/run.sh does it on the Mac nobody works at; "
              "NT_WINDOWS_HERE=1 does it here.", file=sys.stderr, flush=True)
        sys.exit(2)
    wanted = float(os.environ["NT_IDLE_SECONDS"])
    idle = idle_seconds()
    if idle < wanted:
        print(f"OCCUPIED: the mouse or a key was used {idle:.0f} s ago, nothing more is started", flush=True)
        sys.exit(OCCUPIED)
