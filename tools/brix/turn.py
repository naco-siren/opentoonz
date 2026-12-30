#!/usr/bin/env python3
"""When something of ours may run on this Mac: one batch at a time, no more
threads than the load rule allows, and heavy ones at night.

    turn.py hold light|heavy <name> [<minutes>]
                                      says GO when it is our turn and keeps it
                                      until its input ends (tools/ios); heavy:
                                      with so many minutes left before 08:00
    turn.py cool                      waits while the Mac is over its limit

The rule is that of ~/nexttoonz/bin/nt-load, which is not ours to change: the
fan is loud, so the whole machine from 01:00 to 08:00, half of it else. "hot"
is there while a monitor finds the load over that: nothing is begun meanwhile.
A heavy batch (all the tests, the iPad simulator, times) begins in the full
hours only; at 08:00 it ends the case that it is at, and goes on the next night.

NT_IDLE_SECONDS, if set, is how long the mouse and the keyboard have to have
been left alone before a window is opened: for a Mac that somebody uses.
(What the drivers send does not count: they give it to the program.)

Python 3.9, which Xcode 14 has.
"""

from __future__ import annotations

import fcntl
import os
import re
import subprocess
import sys
import time
from pathlib import Path

OURS = Path.home() / "nexttoonz"
OCCUPIED = 3  # the exit status that says that somebody uses this Mac


def _load(word: str) -> subprocess.CompletedProcess:
    script = OURS / "bin/nt-load"
    if not script.exists():
        sys.exit(f"no {script}: how much may run here is not known, nothing is started")
    return subprocess.run([str(script), word], capture_output=True, text=True)


def budget() -> int:
    """How many threads may be busy now."""
    return int(_load("budget").stdout)


def full() -> bool:
    return _load("is-full").returncode == 0


def load_since(began: str) -> str:
    """How often the load was over the limit since then (%Y-%m-%d %H:%M)."""
    try:
        lines = [l for l in (OURS / "load/load.log").read_text().splitlines() if l[:16] >= began]
    except FileNotFoundError:
        lines = []
    over = [l for l in lines if "over=1" in l]
    said = f"load since {began} ({'full' if full() else 'half'} hours now): {len(over)} of {len(lines)} minutes over the limit"
    return "\n  ".join([said, *over[:5]])


def cool() -> None:
    """Waits while the load is over the limit."""
    said = False
    while _load("hot").returncode == 0:
        if not said:
            print(f"{time.strftime('%H:%M:%S')} over the limit of the load: waits", flush=True)
        said = True
        time.sleep(10)
    if said:
        print(f"{time.strftime('%H:%M:%S')} goes on", flush=True)


class Turn:
    """Ours from take() to leave(), or to the end of the process: a ticket is a
    file that its process holds locked, and the oldest one that is has its turn."""

    def __init__(self, heavy: bool, name: str, minutes: int = 0):
        self.minutes = minutes  # that it must have in one piece
        self.heavy, self.name = heavy, re.sub(r"[^\w.-]", "_", name)
        self.ticket = self.file = None

    def _may(self) -> bool:
        if not self.heavy:
            return True
        # (nt-load says whether the hours are full, not until when: 08:00)
        now = time.localtime()
        return full() and (8 - now.tm_hour) * 60 - now.tm_min >= self.minutes

    def take(self) -> None:
        queue = OURS / "queue"
        queue.mkdir(parents=True, exist_ok=True)
        while True:
            if not self._may():
                print(f"{time.strftime('%H:%M:%S')} {self.name}: waits for the full hours (01:00)", flush=True)
                while not self._may():
                    time.sleep(20)
            if not self.file:
                # (locked before the others can see it, or they take it for a dead one's)
                draft = queue / f".{os.getpid()}"
                self.file = open(draft, "w")
                fcntl.flock(self.file, fcntl.LOCK_EX)
                self.ticket = queue / f"{time.time_ns()}_{self.name}"
                draft.rename(self.ticket)
            before = self._before()
            if not before:
                if not self._may():
                    self.leave()
                    continue
                return
            print(f"{time.strftime('%H:%M:%S')} {self.name}: waits for {before}", flush=True)
            while self._before() == before:
                time.sleep(5)

    def _before(self) -> str | None:
        for other in sorted(self.ticket.parent.glob("[0-9]*")):
            if other == self.ticket:
                return None
            try:
                with open(other) as f:
                    fcntl.flock(f, fcntl.LOCK_SH | fcntl.LOCK_NB)
                    other.unlink()  # its process has ended without leaving
            except FileNotFoundError:
                pass
            except BlockingIOError:
                return other.name.split("_", 1)[1]
        return None

    def leave(self) -> None:
        if self.file:
            self.ticket.unlink()
            self.file.close()
            self.ticket = self.file = None

    def __enter__(self) -> "Turn":
        self.take()
        return self

    def __exit__(self, *_) -> None:
        self.leave()

    def over(self) -> bool:
        """Whether a heavy batch has to stop where it is, for now."""
        return self.heavy and not full()


def idle_seconds() -> float:
    said = subprocess.run(["ioreg", "-c", "IOHIDSystem", "-r", "-d", "1"], capture_output=True, text=True).stdout
    found = re.search(r'"HIDIdleTime" = (\d+)', said)
    return int(found[1]) / 1e9 if found else 0  # not known: as if there were


def display() -> str:
    """The first display's size, "1920 x 1080 ..."; empty when none is attached (or its power is off): then macOS makes
    up a screen of 1280 x 720, windows are cut to it, and what depends on their size differs from the records."""
    said = subprocess.run(["system_profiler", "SPDisplaysDataType"], capture_output=True, text=True).stdout
    return next((line.split(":", 1)[1].strip() for line in said.splitlines() if "Resolution:" in line), "")


def locked() -> bool:
    """Whether the screen is locked. Programs run then and their windows can be
    pictured, but none is active and none is seen."""
    said = subprocess.run(["ioreg", "-n", "Root", "-d", "1"], capture_output=True, text=True).stdout
    return '"CGSSessionScreenIsLocked"=Yes' in said


def before_window() -> None:
    """Asked before each start of a program with a window (there.py, and
    tools/appdrive's run()): ends this one where that must not be."""
    if os.environ.get("NT_WINDOWS_HERE") == "1":
        return
    if os.environ.get("NT_TURN") != "1":  # (there.py, which has it)
        print("This opens windows and takes the focus. tools/brix/run.sh does it on the Mac nobody works at; "
              "NT_WINDOWS_HERE=1 does it here.", file=sys.stderr, flush=True)
        sys.exit(2)
    cool()
    wanted, idle = float(os.environ.get("NT_IDLE_SECONDS") or 0), idle_seconds()
    if idle < wanted:
        print(f"OCCUPIED: the mouse or a key was used {idle:.0f} s ago, nothing more is started", flush=True)
        sys.exit(OCCUPIED)


if __name__ == "__main__":
    if sys.argv[1:2] == ["cool"]:
        cool()
    elif sys.argv[1:2] == ["hold"] and sys.argv[2:3] in (["light"], ["heavy"]) and len(sys.argv) in (4, 5):
        with Turn(sys.argv[2] == "heavy", sys.argv[3], int((sys.argv[4:] or [0])[0])):
            print("GO", flush=True)
            sys.stdin.read()
    else:
        sys.exit(__doc__)
