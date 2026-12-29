# tools/brix：要开窗口的检查都在这台 Mac 上做

`brix` 是所有者的 macOS 12 测试机（12.7.6，四核 i7-5775R，Intel Iris Pro 6200，单倍屏：2026-12-28 早上还是 2560×1080 的，中午起是 1920×1080、120 Hz 的电视）。在这台 iMac 上按 `macos_min` 编好，带上要的东西拷过去跑；那边不编译，不安装。

所有者在这台 iMac 上工作，测试弹出的窗口会抢走焦点，所以凡是要开窗口的（appdrive 的 35 条、原生壳的脚本、两个应用并排、真窗口里的时间）都只在 `brix` 上跑（2026-12-28 起）。那边没有应答，就说这一部分没有跑，不改在本机跑。

```bash
tools/appkit/run.sh --build-only    # 先编好 build/noqt
```

```bash
tools/brix/run.sh                   # start、cases、times 依次做，约五分钟
```

```bash
tools/brix/run.sh cases both qt      # 合并之前：再加上 Qt 应用的，约十五分钟
```

| | 做什么 | 怎样算过 |
|---|---|---|
| `start` | 原样启动（不插驱动），三个场景各开 20 秒，拍下整个屏幕 | 到时间还在，由脚本结束 |
| `cases` | `native.py --check` 的 4 例和 `cases_native/` 的 5 份步骤 | 与记录相同；与以前某次的结果逐像素、逐字节相同（`compare.py`） |
| `times` | `cases_shell/times.steps`：画笔、拖选项、平移、缩放、换帧、播放；画布固定 1780×956，两种屏都放得下 | 只报数 |
| `qt` | Qt 应用的 35 条记录（`drive.py --check`） | 逐字节相同 |
| `both` | 两个应用并排跑 `cases_native/`，单倍屏（`native.py`） | 每一步之后的内容和写出的文件都相同 |

- Qt 应用是 `build/dev` 里现在有的，连 Homebrew 的 Qt 一起带过去（`package_macos.py qt`）。96 个文件里有 23 个标着更新的系统，在 macOS 12 上装不进的只有 freetype（它要 macOS 26 才有的 `libhvf.dylib`）；`there.py` 在带去的副本里换成那边 MacPorts 的一份。在 Mac 上 Qt 用 Core Text 画字，freetype 只是链着。
- `both` 只有单倍的：那块屏是单倍屏。两个应用在 2 倍屏上的并排对照从此没有地方跑，已接受（2026-12-28）；要看 2 倍的画面，还有不开窗口的逐位测试。
- `tools/full_run.sh` 结束时按提交找这里的结果，写明 `qt`、`cases`、`both` 跑过还是没跑。合并之前三样都要在那个提交上跑过。
- 结果在 `local/runs/brix/<时间>_<提交>/`：`start/`、`cases/`、`times/` 是那边的，`compare.txt` 是比较，`package.txt` 列出带过去的库里哪些是给更新的系统编的。
- **那边的屏幕锁着时**（重启或屏保之后；解锁要密码，只有所有者能做）：`cases`、`both`、`qt` 照跑，比的是内容和文件，不受影响；窗口都是非活动的样子，所以面板的截图与没锁时不同；`start` 不拍屏幕，记为没通过；`times` 不跑。脚本开头会写明 `THE SCREEN IS LOCKED`。
- **两次的截图差几级颜色，不一定是画面变了**：那台电视每次接上，系统给它做的颜色描述文件都可能不同（2026-12-28 的四次里有三份），画布因此整体差到 6 级。先比截图里附的描述文件。
- **上屏的时刻不是总有**：接着那台电视时，系统对不少画面不给 `presentedTime`，整段整段地没有。驱动数出有几张没有，超过一成就写明 `NOTHING IS KNOWN`，那一行的每秒张数和延迟不能用。画面其实到了：`times` 最后一段（步骤 `watch 1`）另开一条线程反复问窗口服务器，数它有过几张不同的。
- 应用用 `build/noqt` 里现在有的；`tools/`、`stuff/` 和参考工程用提交了的。
- 本机上什么也不启动：窗口会打断正在用这台 iMac 的人。要比的是 `NT_EARLIER` 指的结果目录，不指就是上一次的。2026-12-28 之前的几次在 `here/` 里留着本机当时的结果，`NT_EARLIER=…/here` 就是与 iMac 比。
- 退出码：0 全过；1 有没过的；3 那台机器没有应答，或者五分钟内有人动过鼠标键盘（`NT_ANYWAY=1` 照样开始）。
- 只用那边的 `~/nexttoonz/runs/<时间>_<提交>`，和 appdrive 固定的 `/private/tmp/nt_appdrive_native`，做完都删掉。可用空间不到 25 GB 或者 `~/nexttoonz` 超过 20 GB 就不开始（`NT_FREE_GB`、`NT_LIMIT_GB`）。
- 启动应用只经过 `tools/sandbox/run_app.py`，与本机一样。驱动由沙盒里的 `/usr/bin/env` 设变量插进去（`run_app.py --env`，`NT_DRIVE_NO_LLDB=1`），不经过 lldb，所以没有开“开发者模式”的 Mac 也行；崩溃时因此没有调用栈，要看系统的崩溃报告，或者用 `run_app.py --lldb` 再起一次（brix 2026-12-28 起开了开发者模式）。
- 不向系统发键盘鼠标事件，驱动把事件交给应用自己。只有 `cases_shell/panels.txt` 要应用在最前面，**那半分钟会抢焦点**。
- 窗口的截图两边不一样高：标题栏在 macOS 12 是 28 点，在 26 是 32 点，所以只比画布；最上面一行不比，macOS 12 的分隔线画在它上面。

## iPad 模拟器

iMac 上也不起模拟器（2026-12-28 起）。为模拟器编的东西照旧在 iMac 上编，拷到 `brix`，在我们自己的设备“NextToonz iPad”（iPad 第 9 代，iOS 15.0，就是我们说的最低系统）上跑。模拟器不开窗口，不碰桌面，那边有人在用也能跑。

```bash
tools/ios/run_demo.sh                # 演示壳：装上、启动、把屏幕截回 build/ios-demo/screen.png
```

```bash
tests/unit/tnzcore/run_ios_noqt.sh simulator "$PWD/build/noqt/_deps/googletest-src" /tmp/ios_noqt -
```

- 共用的部分在 `tools/ios/simulator.sh`；`tools/ios/compare_camstand.sh`、`compare_fx.sh` 也走它。`NEXTTOONZ_IOS_HOST` 换一台机器；`local` 是本机，GitHub 的 CI 上默认就是它。
- `run_demo.sh --show` 在那台 Mac 上打开 Simulator 的窗口，给坐在它前面的人试。
- 只用那边的 `~/nexttoonz/ios`，几个工作树共用一份，一次只跑一个；磁盘的规矩与上面一样。
