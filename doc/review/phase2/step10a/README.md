# 第 10a 步对照图：动画调色板（已知问题第 41 条）

`doc/nexttoonz_core_noqt.md` 8.23、8.24 节。三个新场景各 8 帧，同一个形状用一个"每帧一个关键帧颜色"的样式填充。最上面一行色条是每一帧应有的关键帧颜色。帧是 320x180，缩小一半，叠在白底上。

| 行 | 是什么 |
|---|---|
| 1 | `animated_palette_tlv_aa`（Toonz 栅格，抗锯齿柔化 1），修前，1 线程：8 帧都是第 1 帧的红色 |
| 2 | 同一场景，修前，8 线程的一次：8 帧都是第 3 帧的蓝色（5 次里 1 次这样，另 4 次同第 1 行） |
| 3 | 同一场景，修后（golden）：每帧是自己的颜色 |
| 4 | `animated_palette_tlv`（不开柔化），修后（golden）；修前也是这样 |
| 5 | `animated_palette_pli`（矢量），修后（golden）；修前也是这样 |

输出改变的只有第 1、2 行到第 3 行这一处：动画调色板配抗锯齿柔化大于 0 的 Toonz 栅格关卡。

## 图

![animated_palette.png](animated_palette.png)

## 怎样重做

修前的帧是第 9 步末端的代码（`716ebcb57`，到 `5c4af7bb4` 渲染代码没有再改）渲的，在本机 `local/scratch/2026-11-20_issue41/out/`；修后的是 `toonz/sources/tests/golden/expected/animated_palette_*`。拼图的脚本只把这几组帧按行排开，不在版本库里。
