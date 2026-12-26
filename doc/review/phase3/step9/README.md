# 第 9 步：着色器特效

做法见 [设计稿 8.4 节](../../../nexttoonz_phase3_canvas.md)。桌面应用照旧用显卡画，第一张和最后一张图是桌面输出的变化。

**`blur_edges.png`：macOS 上模糊到画面边上的内容（已知问题 15 余下的部分，改了）。** 左改前，右改后；上 radialblurGPU，下 spinblurGPU。画比相机大的时候，改前只拿到画面以内的部分，边上的像素被拉长；改后拿到画面外的，与 Linux 和 CPU 上一样。看左下角的蓝色和右边的白条。

![](blur_edges.png)

**`noises.png`：四种靠噪点的特效。** 上排本机显卡（AMD），下排 CPU；焦散、火球、星空、波纹。噪点取自正弦值的最后几位，每种显卡都不一样，所以同类而不相同；CPU 的与 Linux 基线（Mesa）几乎相同。波纹在本机显卡上有几条接缝，CPU 和 Mesa 上没有。

![](noises.png)

**`sunflare.png`：太阳光晕，设了 6 道光芒（已知问题 176，已改）。** AMD 显卡的 Mac 上，左改前画成 12 道，右改后 6 道，与 Linux 和 CPU 相同（最多差 2 级）。在 AMD 的 Mac 上做的旧场景，重新渲染会变成右边这样。

![](sunflare.png)
