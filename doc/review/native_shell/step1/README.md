# AppKit 壳第一步（2026-12-27）

同一份步骤在两个应用里各跑一遍，2 倍像素比，画布正中 1200×1200 像素，缩小一半。每张图左边是 Qt 应用，右边是 `NextToonzNative.app`。右边是整个窗口的截图，经过显示器的颜色配置，左边没有，所以颜色的数值不能直接比；画进图层的像素另外逐位比过（`doc/nexttoonz_native_shell_tools.md` 7.9 节）。

| 图 | 内容 |
|---|---|
| `soft_qt_left_native_right.png` | 全彩栅格上软笔尖两笔，画笔的圈 |
| `selection_qt_left_native_right.png` | 选择工具框选一笔以后的框和控制点 |
| `window.png` | 壳的整个窗口：标题、画布、下面一行“列、帧、工具” |

![软笔尖](soft_qt_left_native_right.png)

![选择](selection_qt_left_native_right.png)

![窗口](window.png)
