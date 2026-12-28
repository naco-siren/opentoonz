# tools/brix：在最低版本的 macOS 上试原生壳

`brix` 是所有者的 macOS 12 测试机（12.7.6，四核 i7-5775R，Intel Iris Pro 6200，2560×1080 单倍屏）。在这台 iMac 上按 `macos_min` 编好，带上要的东西拷过去跑；那边不编译，不安装。

```bash
tools/appkit/run.sh --build-only    # 先编好 build/noqt
```

```bash
tools/brix/run.sh                   # start、cases、times 依次做，约五分钟
```

| | 做什么 | 怎样算过 |
|---|---|---|
| `start` | 原样启动（不插驱动），三个场景各开 20 秒，拍下整个屏幕 | 到时间还在，由脚本结束 |
| `cases` | `native.py --check` 的 4 例和 `cases_native/` 的 5 份步骤；同样的在本机也跑一遍 | 与记录相同；与本机逐像素、逐字节相同（`compare.py`） |
| `times` | `cases_shell/times.steps`：画笔、平移、缩放、换帧、播放 | 只报数 |

- 结果在 `local/runs/brix/<时间>_<提交>/`：`start/`、`cases/`、`times/` 是那边的，`here/` 是本机的，`compare.txt` 是比较，`package.txt` 列出带过去的库里哪些是给更新的系统编的。
- 应用用 `build/noqt` 里现在有的；`tools/`、`stuff/` 和参考工程用提交了的。
- 退出码：0 全过；1 有没过的；3 那台机器没有应答，或者五分钟内有人动过鼠标键盘（`NT_ANYWAY=1` 照样开始）。
- 只用那边的 `~/nexttoonz/runs/<时间>_<提交>`，和 appdrive 固定的 `/private/tmp/nt_appdrive_native`，做完都删掉。可用空间不到 25 GB 或者 `~/nexttoonz` 超过 20 GB 就不开始（`NT_FREE_GB`、`NT_LIMIT_GB`）。
- 启动应用只经过 `tools/sandbox/run_app.py`，与本机一样。驱动由沙盒里的 `/usr/bin/env` 设变量插进去（`run_app.py --env`，`NT_DRIVE_NO_LLDB=1`），不经过 lldb，所以没有开“开发者模式”的 Mac 也行；崩溃时因此没有调用栈，要看系统的崩溃报告，或者用 `run_app.py --lldb` 再起一次（brix 2026-12-28 起开了开发者模式）。
- 不向系统发键盘鼠标事件，驱动把事件直接交给应用自己的视图。
- 窗口的截图两边不一样高：标题栏在 macOS 12 是 28 点，在 26 是 32 点，所以只比画布；最上面一行不比，macOS 12 的分隔线画在它上面。
