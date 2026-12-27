# 文字工具：所选样式真的用上

![样式](styles.png)

左：之前，右：之后。文字工具里选字体样式，再打出样式的名字。前七行是 Helvetica Neue，后两行是 Hiragino Sans。

原来只看这个样式算不算粗体、斜体，再用“常规、粗、斜、粗斜”四种之一去画，所以 UltraLight、Light、Medium、W0 都成了常规体，Condensed Black、W9 成了普通粗体。现在用的就是选的那个样式。

不受影响的：Regular、Bold、Italic、Bold Italic；Markdown 文字（它本来就用对了样式）；已经画进图里的字。

# 原生壳里的文字工具

![Core Text 的字](core_text.png)

不带 Qt 的构建，字形来自 Core Text，打在参考工程的矢量图上（红圆和斜线是图里原有的）。五段分别是 Helvetica、Helvetica Neue 的 Light（这个字体没有汉字，自动换字体补上；最后的“𠮷”在基本平面以外）、Zapfino、换行、竖排。还没有哪个壳接上它：演示壳没有工具，AppKit 壳还没开始。
