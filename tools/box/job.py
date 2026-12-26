#!/usr/bin/env python3
"""Runs on the box: the Linux jobs of .github/workflows, each in a container.

    job.py <run id> <commit> [--images] <config>...   configs: asan gcc clang fedora

--images only makes the container images.

Not started by hand: run.sh sends this file and starts it. For each config it
checks the commit out in the config's own clone, reads the job in the commit's
own workflow file, and

- makes the container image: the distribution `runs-on` or `container` names,
  with the packages of the job's "Install libraries" step (made once per list
  of packages);
- runs the job's `run:` steps as they are written there, in their order. The
  `uses:` steps are GitHub's (checkout, caches, artifacts): folders kept on
  the box take their place. A step whose `if:` this script does not know is
  an error, so a change of the workflow cannot go unnoticed.

What differs from GitHub: how many things run at a time (JOBS, LINKS, TESTS,
by the machine's threads and memory), through a `ninja` and a `cmake` in front
of the real ones; no `sudo`; libtiff is kept while its sources are the same. The
build folder is kept as well, so a later run builds what changed.

Everything is under ~/nexttoonz (NT_BOX_ROOT).
"""

from __future__ import annotations

import fcntl
import hashlib
import json
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import xml.etree.ElementTree as ET
from pathlib import Path

import yaml

ROOT = Path(os.environ.get("NT_BOX_ROOT", Path.home() / "nexttoonz"))
THREADS, MEMORY = os.cpu_count(), os.sysconf("SC_PHYS_PAGES") * os.sysconf("SC_PAGE_SIZE") / 2**30
JOBS = int(os.environ.get("NT_JOBS") or THREADS)                       # compilers at a time
LINKS = int(os.environ.get("NT_LINKS") or max(1, int(MEMORY / 4)))   # linkers at a time
TESTS = int(os.environ.get("NT_TESTS") or max(1, THREADS * 3 // 4))    # tests at a time
# Free disk without which nothing starts: a machine whose disk is full is of no
# use to anyone else on it either. An image is written three times (its layer,
# podman's copy on the way, the copy with the container's user ids).
FLOOR_GB = int(os.environ.get("NT_FREE_GB") or 25)
LIMIT_GB = int(os.environ.get("NT_LIMIT_GB") or 60)  # all of ours together, images and folders
STOP_GB = FLOOR_GB / 2.5                             # a run is stopped below this
KEPT_RUNS = 10                                       # logs on the box; run.sh has fetched them

LINUX, SANITIZERS = "workflow_linux.yml", "workflow_sanitizers.yml"
CONFIGS = {  # workflow, job, the matrix entry, build folder
    "asan": (SANITIZERS, "asan-ubsan", {}, "build/asan"),
    "gcc": (LINUX, "Ubuntu", {"compiler": "gcc"}, "build/ci-linux"),
    "clang": (LINUX, "Ubuntu", {"compiler": "clang"}, "build/ci-linux"),
    "fedora": (LINUX, "Fedora", {}, "build/ci-fedora"),
}
# Done by the image, or only for packages (NEXTTOONZ_PACKAGE).
SKIPPED = {"Install libraries", "Install prerequisites", "Packaging skipped", "Create Artifact"}
KNOWN_IFS = {None, "always()", "steps.skia-cache.outputs.cache-hit != 'true'"}
# What GitHub's Ubuntu images have and the jobs take for granted. The fonts are
# in the pictures: golden_fx_sweep_font_a names none and gets a DejaVu and a
# Liberation (both named here: apt takes one of them as good for the other).
RUNNER_PACKAGES = ("sudo git ca-certificates curl wget zip unzip tar xz-utils file python3 python3-venv clang"
                   " fonts-noto-color-emoji fonts-dejavu-core fonts-liberation")
WORK = "/home/runner/work/opentoonz/opentoonz"
TEMP = "/home/runner/work/_temp"


def sh(*cmd, **kw) -> str:
    return subprocess.run([str(c) for c in cmd], check=True, text=True, stdout=subprocess.PIPE, **kw).stdout.strip()


class Watch(threading.Thread):
    """The least memory there was to spare, and the most swap in use, in MB.
    Ends the container, and the step with it, when the disk fills up."""

    def __init__(self, container: str):
        super().__init__(daemon=True)
        self.container = container
        self.spare, self.swap, self.done = 1 << 30, 0, threading.Event()
        self.start()

    def run(self):
        while not self.done.wait(1):
            m = dict(re.findall(r"^(\w+): +(\d+) kB", Path("/proc/meminfo").read_text(), re.M))
            self.spare = min(self.spare, int(m["MemAvailable"]) // 1024)
            self.swap = max(self.swap, (int(m["SwapTotal"]) - int(m["SwapFree"])) // 1024)
            if free_gb() < STOP_GB:
                print(f"stopped: only {free_gb():.0f} GB of disk are free", flush=True)
                subprocess.run(["podman", "rm", "-f", "-t", "0", self.container], stdout=subprocess.DEVNULL)
                return


def free_gb() -> float:
    return shutil.disk_usage(ROOT).free / 1e9


def used_gb() -> tuple[float, float]:
    """What is ours on the disk: the folders, podman's store (its files are other users' to us)."""
    store = sh("podman", "info", "-f", "{{.Store.GraphRoot}}")
    size = subprocess.run(["podman", "unshare", "du", "-sm", store], text=True, stdout=subprocess.PIPE,
                          stderr=subprocess.DEVNULL).stdout  # files may go while it counts
    return tree_mb(ROOT) / 1000, int((size.split() or ["0"])[0]) / 1000


def tidy() -> None:
    """Remove the oldest logs. Images and Skias go when a newer one takes their place."""
    for old in sorted(d for d in (ROOT / "runs").iterdir() if d.is_dir())[:-KEPT_RUNS]:
        shutil.rmtree(old)


def digest(*parts: str) -> str:
    return hashlib.sha256("\0".join(parts).encode()).hexdigest()[:12]


def checkout(config: str, commit: str) -> Path:
    src = ROOT / config / "src"
    if not (src / ".git").exists():
        src.parent.mkdir(parents=True, exist_ok=True)
        sh("git", "clone", "-q", "--no-checkout", ROOT / "repo.git", src)
    sh("git", "-C", src, "fetch", "-q", "origin", "+refs/heads/*:refs/remotes/origin/*")
    sh("git", "-C", src, "checkout", "-q", "-f", "--detach", commit)
    sh("git", "-C", src, "clean", "-fdq")  # what is ignored stays: the build
    return src


def packages(job: dict) -> str:
    """The packages the job installs, from its own commands."""
    names: list[str] = []
    for step in job["steps"]:
        if step.get("name") in ("Install libraries", "Install prerequisites"):
            for line in step["run"].replace("\\\n", " ").splitlines():
                m = re.search(r"(?:apt-get|dnf) install -y (.*)", line)
                if m:
                    names += m[1].split()
    assert names, "no packages found in the job"
    return " ".join(names)


def image(job: dict, log: Path) -> tuple[str, str]:
    """The job's image, made when there is none for its list of packages."""
    wanted = packages(job)
    if "container" in job:
        base = "registry.fedoraproject.org/" + job["container"]["image"]
        system, install = "fedora", ("dnf install -y --exclude='proj-data-*' sudo findutils "
                                               f"which {wanted} && dnf clean all")  # maps' data, 0.8 GB
    else:
        version = re.fullmatch(r"ubuntu-(\d+\.\d+)", job["runs-on"])[1]
        base, system = f"docker.io/library/ubuntu:{version}", "ubuntu" + version[:2]
        install = (f"apt-get update && apt-get install -y {RUNNER_PACKAGES} {wanted}"
                   " && rm -rf /var/lib/apt/lists/*")
    recipe = f"""FROM {base}
ENV DEBIAN_FRONTEND=noninteractive
RUN {install}
RUN (userdel -r ubuntu 2>/dev/null || true) && useradd -m -u {os.getuid()} runner && \\
    mkdir -p /opt/nexttoonz {WORK} {TEMP} && chown -R runner /opt/nexttoonz /home/runner && \\
    install -d -o runner -m 700 /run/user/{os.getuid()}
USER runner
"""
    tag = f"localhost/nexttoonz-{system}:{digest(recipe)}"
    if subprocess.run(["podman", "image", "exists", tag]).returncode:
        with log.open("w") as f, tempfile.TemporaryDirectory() as nothing:
            subprocess.run(["podman", "build", "--layers=false", "-t", tag, "-f", "-", nothing], input=recipe,
                           text=True, check=True, stdout=f, stderr=subprocess.STDOUT)
        # the ones for earlier lists of packages
        for old in sh("podman", "images", "--format", "{{.Repository}}:{{.Tag}}").split():
            if old.startswith(f"localhost/nexttoonz-{system}:") and old != tag:
                subprocess.run(["podman", "rmi", old], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return tag, system


def expand(text: str, values: dict[str, str]) -> str:
    def one(m):
        if m[1] not in values:
            raise SystemExit(f"job.py does not know ${{{{ {m[1]} }}}}")
        return values[m[1]]
    return re.sub(r"\$\{\{\s*(.*?)\s*\}\}", one, text)


def tree_mb(path: Path) -> int:
    return int(sh("du", "-sm", path).split()[0]) if path.exists() else 0


def run_config(config: str, commit: str, out: Path, images_only: bool) -> dict:
    workflow, job_name, matrix, build = CONFIGS[config]
    out.mkdir(parents=True)
    src = checkout(config, commit)
    job = yaml.safe_load((src / ".github/workflows" / workflow).read_text())["jobs"][job_name]
    for entry in job.get("strategy", {}).get("matrix", {}).get("include", []):
        if entry.get("compiler") == matrix.get("compiler"):
            matrix = entry
    start = time.time()
    print(f"{time.strftime('%H:%M:%S')} {config}: Image", flush=True)
    try:
        tag, system = image(job, out / "image.log")
    except subprocess.CalledProcessError:
        lines = (out / "image.log").read_text(errors="replace").strip().splitlines()
        print(f"{config}: no image: {lines[-1] if lines else ''}", flush=True)
        return {"config": config, "failed_step": "(image)", "seconds": {"(image)": round(time.time() - start)},
                "image_mb": 0}
    seconds, memory = {"(image)": round(time.time() - start)}, {}
    image_mb = int(sh("podman", "image", "inspect", "-f", "{{.Size}}", tag)) // 10**6
    if images_only:
        return {"config": config, "image": tag, "image_mb": image_mb, "failed_step": None, "seconds": seconds}

    values = {"github.workspace": WORK, "github.sha": commit, "runner.temp": TEMP, "runner.os": "Linux",
              **{f"matrix.{k}": v for k, v in matrix.items()}}
    temp, ccache, shims = ROOT / config / "temp", ROOT / config / "ccache", ROOT / config / "shims"
    skia = ROOT / "skia" / (system + "-" + digest(
        *((src / "ci-scripts/skia" / n).read_text() for n in ("vcpkg.json", "vcpkg_skia.sh"))))
    for old in (ROOT / "skia").glob(system + "-*"):
        if old != skia:
            shutil.rmtree(old)
    shutil.rmtree(temp / "results", ignore_errors=True)
    for d in (temp / "skia-vcpkg", ccache, shims, skia):
        d.mkdir(parents=True, exist_ok=True)
    for name, text in {
        "ninja": f'exec /usr/bin/ninja -j {JOBS} "$@"',
        "cmake": 'case " $* " in *" --preset "*) exec /usr/bin/cmake "$@" '
                 '-DCMAKE_PROJECT_INCLUDE=/nt/shims/pools.cmake;; esac; exec /usr/bin/cmake "$@"',
        "sudo": 'exec "$@"',
    }.items():
        (shims / name).write_text(f"#!/bin/sh\n{text}\n")
        (shims / name).chmod(0o755)
    (shims / "pools.cmake").write_text(f"set_property(GLOBAL PROPERTY JOB_POOLS link={LINKS})\n"
                                       "set(CMAKE_JOB_POOL_LINK link)\n")

    env = {"PATH": "/nt/shims:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin", "HOME": "/home/runner", "LANG": "C.UTF-8",
           "XDG_RUNTIME_DIR": f"/run/user/{os.getuid()}",
           "CI": "true", "GITHUB_ACTIONS": "true", "GITHUB_WORKSPACE": WORK, "RUNNER_TEMP": TEMP, "ImageOS": system,
           "GITHUB_OUTPUT": f"{TEMP}/github_output", "CTEST_PARALLEL_LEVEL": str(TESTS), "NEXTTOONZ_PACKAGE": "false",
           **{k: expand(str(v), values) for k, v in job.get("env", {}).items()}}
    name = f"nexttoonz-{config}"
    subprocess.run(["podman", "rm", "-f", "-t", "0", name], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    # seccomp: clang's address sanitizer switches address randomisation off for itself
    sh("podman", "run", "-d", "--init", "--name", name, "--userns=keep-id", "--security-opt", "seccomp=unconfined",
       "--security-opt", "label=disable", "--pids-limit", "-1", "--shm-size", "1g", "-w", WORK,
       "-v", f"{src}:{WORK}", "-v", f"{temp}:{TEMP}", "-v", f"{skia}:{TEMP}/skia-vcpkg",
       "-v", f"{ccache}:/home/runner/.ccache", "-v", f"{shims}:/nt/shims:ro",
       *(a for k, v in env.items() for a in ("-e", f"{k}={v}")), tag, "sleep", "infinity")

    tiff = src / "thirdparty/tiff-4.0.3"
    tiff_tree, tiff_mark = sh("git", "-C", src, "rev-parse", "HEAD:thirdparty/tiff-4.0.3") + tag, ROOT / config / "tiff"
    failed = None
    try:
        for step in job["steps"]:
            title = step.get("name", step.get("uses", "?"))
            if "run" not in step or title in SKIPPED:
                continue
            when = step.get("if")
            if when not in KNOWN_IFS:
                raise SystemExit(f"job.py does not know the condition of the step {title!r}: {when}")
            if failed and when != "always()":
                continue
            if when and "skia-cache" in when and any(skia.iterdir()):
                continue
            if title == "Build libtiff" and (tiff / "libtiff/.libs/libtiff.a").exists() \
                    and tiff_mark.exists() and tiff_mark.read_text() == tiff_tree:
                continue
            folder = WORK + "/" + step.get("working-directory", "")
            step_env = [a for k, v in step.get("env", {}).items() for a in ("-e", f"{k}={expand(str(v), values)}")]
            log = out / (re.sub(r"\W+", "_", title).strip("_") + ".log")
            print(f"{time.strftime('%H:%M:%S')} {config}: {title}", flush=True)
            start, watch = time.time(), Watch(name)
            with log.open("w") as f:
                rc = subprocess.run(["podman", "exec", *step_env, "-w", folder, name, "bash", "-e", "-c",
                                     expand(step["run"], values)], stdout=f, stderr=subprocess.STDOUT,
                                    stdin=subprocess.DEVNULL).returncode
            watch.done.set()
            seconds[title] = round(time.time() - start)
            if seconds[title] >= 60:
                memory[title] = {"most_used_mb": round(MEMORY * 1024) - watch.spare, "most_swap_mb": watch.swap}
            if rc:
                failed = failed or title
                print(f"{time.strftime('%H:%M:%S')} {config}: {title} failed ({rc})", flush=True)
                if "skia" in title.lower():
                    shutil.rmtree(skia, ignore_errors=True)
            elif title == "Build libtiff":
                tiff_mark.write_text(tiff_tree)
    finally:
        subprocess.run(["podman", "rm", "-f", "-t", "0", name], stdout=subprocess.DEVNULL)

    if (temp / "results").is_dir():
        shutil.copytree(temp / "results", out / "results", dirs_exist_ok=True)
    last = src / build / "Testing/Temporary/LastTest.log"
    if "Test" in seconds and last.exists():
        shutil.copy(last, out)
    disk = {"image": image_mb, "build": tree_mb(src / build), "checkout": tree_mb(src) - tree_mb(src / build),
            "ccache": tree_mb(ccache), "skia": tree_mb(skia), "vcpkg": tree_mb(temp / "vcpkg")}
    return summary(config, commit, tag, failed, seconds, memory, disk, out)


def summary(config: str, commit: str, tag: str, failed: str | None, seconds: dict, memory: dict,
            disk: dict, out: Path) -> dict:
    res = {"config": config, "commit": commit, "image": tag, "failed_step": failed, "seconds": seconds, "memory": memory, "disk_mb": disk,
           "parallel": {"compile": JOBS, "link": LINKS, "test": TESTS}}
    junit = out / "results/junit/ctest.xml"
    if junit.exists():
        cases = ET.parse(junit).getroot().findall("testcase")
        by = {"passed": 0, "failed": [], "skipped": [], "disabled": []}
        for c in cases:
            state = c.get("status")
            if state == "run":
                by["passed"] += 1
            else:
                key = {"fail": "failed", "notrun": "skipped", "disabled": "disabled"}.get(state, "failed")
                by[key].append(c.get("name"))
        res["tests"] = by
    frames = differing = 0
    scenes = {}
    for f in sorted((out / "results/golden").glob("*.json")):
        doc = json.loads(f.read_text())
        if doc.get("comparison") == "rendered":
            continue
        for frame in doc["frames"]:
            frames += 1
            if not frame.get("identical"):
                differing += 1
                scenes.setdefault(doc["scene"], []).append(frame["frame"])
    if frames:
        res["golden"] = {"frames": frames, "identical": frames - differing, "differing": scenes}
    (out / "summary.json").write_text(json.dumps(res, indent=1, ensure_ascii=False) + "\n")
    return res


def text(res: dict) -> str:
    lines = [f"{res['config']}: " + (f"FAILED in {res['failed_step']!r}" if res["failed_step"] else "passed")
             + f", {sum(res['seconds'].values()) / 60:.1f} min (" +
             ", ".join(f"{k} {v} s" for k, v in res["seconds"].items() if v >= 5) + ")"]
    if "disk_mb" not in res:
        return lines[0] + f", image {res['image_mb']} MB"
    lines.append("  memory in use, at most: " + ", ".join(
        f"{k} {v['most_used_mb']} MB and {v['most_swap_mb']} MB of swap" for k, v in res["memory"].items()))
    lines.append("  disk: " + ", ".join(f"{k} {v} MB" for k, v in res["disk_mb"].items()))
    if "tests" in res:
        t = res["tests"]
        lines.append(f"  tests: {t['passed']} passed, {len(t['failed'])} failed, {len(t['skipped'])} skipped, "
                     f"{len(t['disabled'])} disabled")
        lines += [f"    failed: {n}" for n in t["failed"]]
    if "golden" in res:
        g = res["golden"]
        lines.append(f"  golden frames with the baseline's very pixels: {g['identical']} of {g['frames']}"
                     + "".join(f"\n    differs: {s} {f}" for s, f in g["differing"].items()))
    return "\n".join(lines)


def main() -> int:
    run_id, commit, configs = sys.argv[1], sys.argv[2], sys.argv[3:]
    images_only = "--images" in configs
    configs = [c for c in configs if c != "--images"]
    machine = (f"{THREADS} threads, {MEMORY:.1f} GB of memory; at a time {JOBS} compilers, {LINKS} linker(s), "
               f"{TESTS} tests")
    out = ROOT / "runs" / run_id
    out.mkdir(parents=True, exist_ok=True)
    rc = 1
    try:
        with (ROOT / "lock").open("w") as lock:
            print("waiting for the run before this one" if subprocess.run(
                ["flock", "-n", ROOT / "lock", "true"]).returncode else f"{run_id}: {' '.join(configs)}", flush=True)
            fcntl.flock(lock, fcntl.LOCK_EX)
            print(machine, flush=True)
            tidy()
            results = []
            for c in configs:
                why = ""
                if free_gb() < FLOOR_GB:
                    why = f"{free_gb():.0f} GB of disk are free, {FLOOR_GB} have to be (NT_FREE_GB)"
                elif sum(used_gb()) > LIMIT_GB:
                    why = f"{sum(used_gb()):.0f} GB are in use by these runs, at most {LIMIT_GB} may be (NT_LIMIT_GB)"
                if why:
                    print(f"{c}: not started: {why}", flush=True)
                    results.append({"config": c, "failed_step": "(disk space)", "seconds": {}, "image_mb": 0})
                    continue
                results.append(run_config(c, commit, out / c, images_only))
            folders, images = used_gb()
        room = f"disk: {folders:.1f} GB in {ROOT.name}, {images:.1f} GB of images; {free_gb():.0f} GB free"
        (out / "summary.txt").write_text(f"{commit}\n{machine}\n" + "\n".join(map(text, results)) + f"\n{room}\n")
        rc = 1 if any(r["failed_step"] for r in results) else 0
    finally:
        (out / "rc").write_text(f"{rc}\n")
    return rc


if __name__ == "__main__":
    sys.exit(main())
