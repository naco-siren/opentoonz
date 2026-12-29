# tools/bench/：基准程序

量性能的脚本，不进 ctest、CI 不跑。结果写到 `local/runs/bench-<名字>/<日期>_<说明>/`（`tools/README.md` 的规矩）。

## `palette_frames.py`：动画调色板的多线程渲染

第 11.3 步（`doc/nexttoonz_core_noqt.md` 9.4、8.52 节）用它决定动画调色板要不要按帧快照。参考工程的动画调色板场景太小（8 帧、320×180），它在临时副本里把场景放大：相机分辨率改成 `--res`（相机尺寸不变，关卡画得更大），格子重复到 `--frames` 帧，输出范围跟着改。调色板的动画不动。

```
tools/bench/palette_frames.py <tcomposer> [--scene 名字 ...] [--frames 96] [--res 1920x1080] \
    [--threads 1 2 4 8] [--reps 3] [--variant 名字[:变量=值,...]] ... [--label 说明] [--out 目录]
```

- 默认两个场景：`animated_palette_pli`（矢量）、`animated_palette_tlv_aa`（Toonz 栅格，开了抗锯齿柔化）。
- 每个 `--variant` 是给 tcomposer 的一组环境变量，同一个构建的两条代码路径可以对照，例如 `--variant lock --variant snapshot:NT_PALETTE_SNAPSHOT=1`。不给就是一个 `default`。
- 每个场景、变体、线程数跑 `--reps` 次，交错着跑，机器一时慢下来各变体都受影响。每次记墙钟时间、子进程的峰值常驻内存，以及 tcomposer 输出里以 `NT_` 开头的行（构建自己的计数）。
- 第一遍的帧按解码后的像素算哈希：各变体、各线程数必须相同，否则比的不是同样的工作，摘要会写出来，退出码为 1。
- 输出 `results.json`（每次的数据）和 `summary.txt`（中位数、加速比、变体之间省下的时间）。
- 在 Python 的 venv 里跑（要 numpy、Pillow，`tools/setup/bootstrap.sh` 建的 `local/cache/venv`）。

## `viewer_drags.sh`：画面区里拖动、平移、换帧时一帧多久

用画笔画、拖选区（多数用例是 5K 大小的画面区），或者平移、缩放、转动视图和换帧（5K、2560×1440、iPad Air 的 2360×1640），同一帧用桌面的 OpenGL、原生壳的 CPU 画布整个画、只画变了的（`ViewerPicture::Kept`）各画一遍，分段计时；拖到最后查一次后两者逐位相同。结果和解读在 `doc/nexttoonz_phase3_canvas.md` 8.5 节。只在 macOS 上有。

```
ninja -C build/dev nexttoonz_drag_bench
tools/bench/viewer_drags.sh build/dev/toonz/sources/tests/unit/tnztools_gl/nexttoonz_drag_bench \
    <说明> [用例 ...]
```

- 不给用例就跑全部二十九个，约十五分钟。`tiles_` 开头的是方格（`ViewerPicture::Tiles`）：调用的线程付出多少，多久全部画好；不含显卡。`tiles_heavy_5k` 的 2000 笔是有意造的重活，`tiles_scenes_5k` 把参考工程的场景各过一遍。用例名写错会直接失败。每个用例一个进程，经 `tools/sandbox/run_app.py --guard-only`，碰不到真的设置。
- 在 `brix` 上量（iMac 上不跑，2026-12-28 起）：`tools/brix/tests.py drags`，或加 `--only tiles_colour`；一次一条，独占那台机器，等到 01:00。数在结果的 `out/drags.txt`。与 iMac 上量的不能比，另记基准。
- 机器要空着：先看 `uptime`，别同时编译。结果在 `local/runs/bench-viewer_drags/<日期>_<说明>/results.txt`，开头和结尾各记一次负载。
- 每行三个数：中位数、95% 分位、最长，单位毫秒。
- 分给几个线程由 `NEXTTOONZ_THREADS` 定，不设就是处理器数，最多 8；设成 1 是单线程。
- `pictures/` 里是两条路各画的一张图，用来确认比的是同样的画面。

`metal_floor.mm` 是一个什么都不画的窗口，量从事件到屏幕最少要多久；怎么编、怎么跑写在它开头。原生壳的时间要与同一天量的它比。
