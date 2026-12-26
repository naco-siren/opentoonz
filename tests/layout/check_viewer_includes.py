"""The viewer's drawing in the core (core/toonzlib/viewer) sees no Qt and no
OpenGL (doc/nexttoonz_phase3_canvas.md, question Q3), and neither do the
headers through which a shell talks to the tools (step 6): asks the compiler,
with the commands of the build, for every header each of them includes, however
indirectly.

usage: check_viewer_includes.py <build dir> <repository root>
"""
import json
import os
import re
import shlex
import subprocess
import sys

FORBIDDEN = re.compile(
    r'/Qt[A-Z]\w*(\.framework)?/|/(OpenGL|GLUT)\.framework/'
    r'|/(GL|GLUT|OpenGL)/|/tgl\w*\.h$|/tofflinegl\.h$|/\w*gl\w*bridge\.h$')


# What the tools get of a shell and ask of it, in toonz/sources/include/tools
TOOLS = ['toolevents.h', 'toolmenu.h', 'toolviewport.h', 'tooltimer.h',
         'keyhistory.h', 'inputstate.h', 'track.h', 'inputmanager.h']


def headers(entry, only=None):
    """Of the entry's file; with only, of a file that includes nothing but
    that one, compiled the same way."""
    args = entry.get('arguments') or shlex.split(entry['command'])
    out = []
    skip = False
    for a in args:
        if skip:
            skip = False
        elif a in ('-o', '-MF', '-MT', '-MQ'):
            skip = True
        elif a not in ('-c', '-MD', '-MMD'):
            out.append(a)
    if only:
        source = os.path.realpath(os.path.join(entry['directory'], entry['file']))
        out = [a for a in out if os.path.realpath(os.path.join(entry['directory'], a)) != source]
        out += ['-x', 'c++', '-']
    run = subprocess.run(out + ['-M'], cwd=entry['directory'],
                         input=f'#include "{only}"\n' if only else '',
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if run.returncode:
        sys.exit(f"{entry['file']}: {run.stderr}")
    return run.stdout.replace('\\\n', ' ').split()[1:]


def main():
    build, root = sys.argv[1:]
    folder = os.path.realpath(os.path.join(root, 'core/toonzlib/viewer')) + os.sep
    with open(os.path.join(build, 'compile_commands.json')) as f:
        everything = json.load(f)
    entries = [e for e in everything
               if os.path.realpath(os.path.join(e['directory'], e['file'])).startswith(folder)]
    built = {os.path.basename(e['file']) for e in entries}
    there = {n for n in os.listdir(folder) if n.endswith('.cpp')}
    bad = [f'{n}: not in the build' for n in sorted(there - built)]
    for e in entries:
        found = headers(e)
        print(f"{os.path.basename(e['file'])}: {len(found)} files")
        bad += [f"{os.path.basename(e['file'])} includes {h}" for h in found
                if FORBIDDEN.search(h)]
    # (the build without Qt has no tools)
    tools = [e for e in everything if e['file'].endswith('/tnztools/toolviewport.cpp')]
    for name in TOOLS if tools else []:
        found = headers(tools[0], f'tools/{name}')
        print(f'tools/{name}: {len(found)} files')
        bad += [f'tools/{name} includes {h}' for h in found if FORBIDDEN.search(h)]
    print('\n'.join(bad))
    if not entries:
        sys.exit('nothing to check')
    sys.exit(1 if bad else 0)


main()
