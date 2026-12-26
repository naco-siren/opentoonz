# viewer 里的小字：旧字体与平台字体（Q2）

![左：桌面；右：iPad 演示壳](desktop_ipad.png)

场景 `raster_png_basic`，都是原像素，没有缩放（两边画面的倍率差一点）。上：相机名；下：规格框的数字。

- 左：桌面版，GLUT 的单线字，画面不变。它只有英文字母、数字和符号，中文、日文的相机名画不出来。
- 右：iPad 演示壳，系统字体（iPadOS 的 San Francisco），由 Core Text 画，中日文都能显示。字高与旧字相同，笔画更粗，字宽略有不同。

以后的 AppKit 版用同一套代码。
