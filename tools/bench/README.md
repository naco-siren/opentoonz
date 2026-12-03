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
