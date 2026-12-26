"""The tools draw through a TToolPainter (step 7 of
doc/nexttoonz_phase3_canvas.md): no OpenGL call, type or header in their
sources, so that they draw the same on a shell without it. The style picker,
which renders off screen, is the one exception.

usage: check_tools_without_opengl.py <repository root>
"""
import os
import re
import sys

EXCEPT = {'stylepicker.cpp'}
GL = re.compile(r'\b(gl|glu|glut|tgl)[A-Z]\w*\s*\(|\bGL_[A-Z]|\bGL(uint|int|double|float|enum)\b'
                r'|#\s*include\s*[<"][^>"]*((^|/|<|")tgl\w*\.h|tvectorgl\.h|tofflinegl\.h|glrasterpainter\.h'
                r'|gltoolpainter\.h|glcanvasbridge\.h|QGL|QOpenGL|glut|GL/)')
COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/', re.S)


def main():
    root = sys.argv[1]
    bad, looked = [], 0
    for folder in ('toonz/sources/tnztools', 'toonz/sources/include/tools'):
        for path, _, names in os.walk(os.path.join(root, folder)):
            for name in sorted(names):
                if not name.endswith(('.cpp', '.h')) or name in EXCEPT:
                    continue
                looked += 1
                with open(os.path.join(path, name), encoding='latin-1') as f:
                    text = COMMENT.sub(lambda m: '\n' * m.group().count('\n'), f.read())
                for m in GL.finditer(text):
                    line = text.count('\n', 0, m.start()) + 1
                    bad.append(f'{os.path.relpath(os.path.join(path, name), root)}:{line}: {m.group()}')
    print('\n'.join(bad) or f'{looked} files, no OpenGL')
    if looked < 100:
        sys.exit('too few files: did they move?')
    sys.exit(1 if bad else 0)


main()
