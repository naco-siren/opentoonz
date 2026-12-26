"""The tools draw through a TToolPainter (step 7 of
doc/nexttoonz_phase3_canvas.md): no OpenGL call, type or header in their
sources. The tools themselves (core/tnztools) have no Qt at all; what is made
of Qt (tnztoolsqt) draws on the viewer without QPainter, QImage, QFont..., so
that it draws the same on a shell without them. What may still draw with Qt,
and why, is listed below.

usage: check_tools_without_opengl.py <repository root>
"""
import os
import re
import sys

GL = re.compile(r'\b(gl|glu|glut|tgl)[A-Z]\w*\s*\(|\bGL_[A-Z]|\bGL(uint|int|double|float|enum)\b'
                r'|#\s*include\s*[<"][^>"]*((^|/|<|")tgl\w*\.h|tvectorgl\.h|tofflinegl\.h|glrasterpainter\.h'
                r'|gltoolpainter\.h|glcanvasbridge\.h|QGL|QOpenGL|glut|GL/)')
QT = re.compile(r'\bQ(Painter|PainterPath|Image|Pixmap|Bitmap|Font|FontMetrics|FontMetricsF|FontDatabase|Pen|Brush'
                r'|PaintEvent|PaintDevice|PaintEngine|\w*Gradient)\b')
COMMENT = re.compile(r'//[^\n]*|/\*.*?\*/', re.S)

# (the names of what is Qt's; a Q and a capital is also in our own)
ANY_QT = re.compile(r'#\s*include\s*[<"](Qt?[A-Z]\w*[/>"]|toonzqt/)|\bQ(String|Color|CoreApplication|Settings|Point|Rect|Size|List'
                    r'|Vector|Map|Set|Event|Cursor|Menu|Action|Widget)\b|\bQ_(OBJECT|SIGNAL|SLOT|EMIT)|\b(SIGNAL|SLOT)\(')

QT_DRAWING = {
    # the options bar, the cursors and the screen picker: widgets of the Qt
    # application, which a native shell has its own of
    'tooloptions.cpp', 'tooloptions.h', 'tooloptionscontrols.cpp',
    'cursormanager.cpp', 'toolservicesqt.cpp', 'screenpicker.cpp', 'screenpicker.h',
    # what the tools put into a drawing, not on the viewer: the soft brush and
    # a lasso as QPainter draws them, the outlines of the type tool
    'toolrasterqt.cpp', 'typetool.cpp', 'typetooltext.cpp', 'typetooltext.h',
}


def main():
    root = sys.argv[1]
    bad, looked, unused = [], 0, set(QT_DRAWING)
    for folder in ('core/tnztools', 'toonz/sources/tnztoolsqt', 'toonz/sources/include/tools'):
        for path, _, names in os.walk(os.path.join(root, folder)):
            for name in sorted(names):
                if not name.endswith(('.cpp', '.h')):
                    continue
                looked += 1
                with open(os.path.join(path, name), encoding='latin-1') as f:
                    text = COMMENT.sub(lambda m: '\n' * m.group().count('\n'), f.read())
                found = list(GL.finditer(text))
                qt    = list(QT.finditer(text))
                if name not in QT_DRAWING:
                    found += qt
                elif qt:
                    unused.discard(name)
                if folder.startswith('core/'):
                    found += ANY_QT.finditer(text)
                for m in found:
                    line = text.count('\n', 0, m.start()) + 1
                    bad.append(f'{os.path.relpath(os.path.join(path, name), root)}:{line}: {m.group()}')
    bad += [f'{name} has no Qt drawing any more: take it off the list' for name in sorted(unused)]
    print('\n'.join(bad) or f'{looked} files, no OpenGL, no Qt in the core\'s; Qt drawing in {len(QT_DRAWING)} of them, listed')
    if looked < 100:
        sys.exit('too few files: did they move?')
    sys.exit(1 if bad else 0)


main()
