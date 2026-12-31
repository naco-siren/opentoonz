# tools/brix：我们的程序都在这台 Mac 上跑

`brix` 是所有者的 macOS 12 测试机（12.7.6，四核 i7-5775R，Intel Iris Pro 6200，单倍屏：2026-12-28 早上还是 2560×1080 的，中午起是 1920×1080、120 Hz 的电视）。在所有者的 iMac 上按 `macos_min` 编好，带上要的东西拷过去跑；那边不编译，不安装。

所有者在那台 iMac 上工作：弹出的窗口会抢走焦点，测试会占满处理器。所以从 2026-12-28 起 iMac 只编译（低优先级），窗口检查、三套测试、iPad 模拟器都在 `brix` 上跑。那边没有应答，就说没有跑，不改在 iMac 上跑。

| 入口 | 跑什么 | 什么时候 |
|---|---|---|
| `tools/full_run.sh` | 下面三样依次全跑，加上编译、iMac 上的几样静态检查，和 `nuc6` 上的 Linux | 可以放着等夜里 |
| `tools/brix/run.sh` | 要开窗口的 | 随时；`times` 等到 01:00 |
| `tools/brix/tests.py` | 三套 ctest：`noqt`、`tsan`、`qt` | 整套等到 01:00；`--light --only <正则>` 的一小批随时 |
| `tools/ios/run_all.sh` | iPad 模拟器里的全部 | 等到 01:00 |

## 排队和负载（`turn.py`）

那台机器的风扇吵，所有者定的：太平洋时间 01:00–08:00 可以满负荷，其余时间不超过一半。那边的 `~/nexttoonz/bin/nt-load` 说现在允许几个忙线程，另有每分钟一次的监视，超了就建 `~/nexttoonz/load/hot`。三个入口都经过 `turn.py`：

- 同一时刻只跑一批，后来的等。凭 `~/nexttoonz/queue` 里的一个文件排队，进程没了，它的号自动作废。
- 每个用例、每次启动应用之前看 `hot`，在就等，直到消失。没有跳过它的开关。
- 重活等到 01:00；到 08:00 没做完，做完手上的就停，次夜接着做，结果不丢。iPad 那一段不拆开，剩下不到半小时就不开始。
- 并行数乘以每个测试的线程数（`NEXTTOONZ_THREADS=2`）不超过允许的。
- 结尾写明这一批期间有几分钟超限。
- 不看有没有人在用（那是专用机）。给有人用的机器：`NT_IDLE_SECONDS=300`，键盘鼠标这么久没动过才开窗口。

## 测试（`tests.py`）

```bash
tools/brix/tests.py noqt tsan qt     # 整套，等到 01:00
```

```bash
tools/brix/tests.py --light --only 'ShellViewport' noqt   # 一小批，现在就跑
```

- **绝对路径**：测试把检出的路径编进了程序（测试数据、`stuff/`、动态库的查找路径），那边又没有同名的用户目录。所以拷到一个**字符数相同**的目录（`~/nexttoonz/t/` 加名字，用下划线补齐），把每个文件里的旧路径原位换成新的。长度不变，程序里什么也不移动。检出的路径太短会明说。
- **库**：Homebrew 的库按原来的路径去找，在那边找不到，dyld 就按名字到带去的 `deps/` 里找（`DYLD_FALLBACK_LIBRARY_PATH`、`DYLD_FALLBACK_FRAMEWORK_PATH`）；TSan 的运行时一样。freetype 用那边 MacPorts 的，理由同下面的 Qt 应用。
- **不用 ctest 跑**：`run_tests.py` 照 ctest 列出的命令、工作目录、环境变量、时限和“跳过”的规则跑，多了上面说的排队。每条做完就记下，断了能接着来。时限快到时采两次调用栈。慢的先跑，时间记在 `local/cache/brix-test-times.json`。
- 在那边自己跑，iMac 这头断了也不停；`tools/brix/tests.py collect <名字>` 再取结果。
- 结果在 `local/runs/brix/<时间>_<提交>_tests/`；`out/dump/` 是给 iPad 对照的桌面画面。
- **留在 iMac 上的**：`hooks`、`layout`、`sources_are_self_contained` 这几条只看源码，不运行我们的程序，要 git 和整个源码树，由 `full_run.sh` 在编译后跑。
- 用 Python 比图的金图和命令行测试要 numpy 和 Pillow：`tools/brix/python.sh` 按 `tools/setup/versions.env` 里钉的版本和 SHA-256，在那边从 PyPI 下载、核对、解到 `~/nexttoonz/python/`，不安装。`tests.py` 会先调用它；没弄成，这些测试写“NOT RUN”。
- 影片格式的 5 条要 ffmpeg：那边装了 MacPorts 的 `ffmpeg`（9.1，2026-12-28）。
- OpenGL 画的东西各驱动不同，`tools.txt` 和 `glfallbacks/` 里有这台机器（Intel）自己的记录。
- **Intel 的记录和别家差多少**（2026-12-28 量）：iMac 上不再跑测试，没有 AMD 的图可比，所以在 `brix` 上用苹果的软件渲染器把同一批再画一遍，只换驱动。
  - 工具画的 478 张：393 张逐位相同；476 张里没有哪处内容只有一边画了，差别是线条边缘挪了一个像素（那一个像素上可以差到 230 级），或者少数几个像素深浅不同（最多 57 级）。另外两张（`v_selection_level`）是选区虚线的相位不同，Linux 的 llvmpipe 与两边也都不同。
  - CPU 光栅化关掉时的 25 张：19 张最多差 2 级，两张差 3 级，两张（`plastic_basic`）差在网格边缘的一个像素里。剩下两张是 `vector_styles`，最多差 164 和 182 级：Intel 把很细的抗锯齿线（人字纹、小圆圈）画得更实，什么也没有少画。这不是取整，是驱动画细线的办法不同；具体原因没有查。
  - 着色器：只有 `spinblurGPU` 转过角度的那一例超过 1% 的像素（1.2%，最多差 17 级），上限只对 Mac 上的 Intel 放宽到 1.5%，其余驱动和其余着色器仍是 1%。
  - 每次跑完，画出来的图在结果的 `out/dump/qt/gl/` 里。

## 要开窗口的（`run.sh`）

```bash
tools/appkit/run.sh --build-only    # 先编好 build/noqt
```

```bash
tools/brix/run.sh                   # start、cases
```

```bash
tools/brix/run.sh cases both qt      # 合并之前：再加上 Qt 应用的，约十五分钟
```

| | 做什么 | 怎样算过 |
|---|---|---|
| `start` | 原样启动（不插驱动），三个场景各开 20 秒，拍下整个屏幕 | 到时间还在，由脚本结束 |
| `cases` | `native.py --check` 的各例和 `cases_native/` 的各份步骤 | 与记录相同；与以前某次的结果逐像素、逐字节相同（`compare.py`） |
| `times` | `cases_shell/times.steps`：画笔、拖选项、平移、缩放、换帧、播放；画布固定 1640×756，整个窗口两种屏都放得下（2026-12-29 之前是 1780×956，那时下面没有时间轴） | 只报数 |
| `qt` | Qt 应用的 35 条记录（`drive.py --check`） | 逐字节相同 |
| `both` | 两个应用并排跑 `cases_native/`，单倍屏（`native.py`） | 每一步之后的内容和写出的文件都相同 |

- Qt 应用是 `build/dev` 里现在有的，连 Homebrew 的 Qt 一起带过去（`package_macos.py qt`）。96 个文件里有 23 个标着更新的系统，在 macOS 12 上装不进的只有 freetype（它要 macOS 26 才有的 `libhvf.dylib`）；`there.py` 在带去的副本里换成那边 MacPorts 的一份。在 Mac 上 Qt 用 Core Text 画字，freetype 只是链着。
- 与以前比图片时，窗口边框和面板底色可能差几级（见过最多 8 级，画布里没有差别）：那台 Mac 的壁纸随时辰变，系统界面跟着染色。白天的一批与夜里的一批比就会这样，不是错。
- `try` 给坐在那台 Mac 前面的人：打开原生壳，直到他们退出（最多两小时）。画的是一份拷贝，退出后不留。
- `both` 只有单倍的：那块屏是单倍屏。两个应用在 2 倍屏上的并排对照从此没有地方跑，已接受（2026-12-28）；要看 2 倍的画面，还有不开窗口的逐位测试。
- 合并之前 `qt`、`cases`、`both` 三样都要在那个提交上跑过（`tools/full_run.sh` 会跑）。
- 结果在 `local/runs/brix/<时间>_<提交>/`：`start/`、`cases/`、`times/` 是那边的，`compare.txt` 是比较，`package.txt` 列出带过去的库里哪些是给更新的系统编的。
- **那边的屏幕锁着时**（重启或屏保之后；解锁要密码，只有所有者能做）：`cases`、`both`、`qt` 照跑，比的是内容和文件，不受影响；窗口都是非活动的样子，所以面板的截图与没锁时不同；`start` 不拍屏幕，记为没通过；`times` 不跑。脚本开头会写明 `THE SCREEN IS LOCKED`。
- **那边没有接显示器时**（线拔了、电视断了电）：系统给一块 1280×720 的假屏幕，窗口被裁小，凡是与窗口大小有关的都和记录不同。所以 `start`、`cases`、`times`、`both` 不跑，写明 `NOT RUN, no display is attached`，退出码 3；跑到一半显示器没了，那一样也算没跑。单元测试、TSan、iPad 不受影响。每次开头写一行 `display:` 和它的尺寸。`qt` 照跑：它的记录不受影响（2026-12-30 没有显示器时 37 份全部相同）。`steps` 和 `try` 也照跑；`NT_NO_DISPLAY=1` 什么都照跑。
- **屏幕的颜色描述文件会变**：那台电视每次接上，系统给它做的都可能不同。画布不要求换算颜色，数值不受影响，任何时候都逐位比；系统控件按描述文件换算，两次的描述文件不同时，最多差 6 级，`compare.py` 对画布以外放宽到 8 级，并写明是两份描述文件。先转成 sRGB 再比不行：控件还差 5 级，画布反而不相同了。`start` 拍的整个屏幕只给人看，不比。
- **上屏的时刻不是总有**：接着那台电视时，系统对不少画面不给 `presentedTime`，整段整段地没有。驱动数出有几张没有，超过一成就写明 `NOTHING IS KNOWN`，那一行的每秒张数和延迟不能用。画面其实到了：`times` 最后一段（步骤 `watch 1`）另开一条线程反复问窗口服务器，数它有过几张不同的。
- 应用用 `build/noqt` 里现在有的；`tools/`、`stuff/` 和参考工程用提交了的。
- 本机上什么也不启动：窗口会打断正在用这台 iMac 的人。要比的是 `NT_EARLIER` 指的结果目录，不指就是上一次的。2026-12-28 之前的几次在 `here/` 里留着本机当时的结果，`NT_EARLIER=…/here` 就是与 iMac 比。
- 退出码：0 全过；1 有没过的；3 那台机器没有应答，什么也没跑，或者没有接显示器，窗口类的没跑（设了 `NT_IDLE_SECONDS` 时，也可能是有人在用）。
- 只用那边的 `~/nexttoonz/runs/<时间>_<提交>`，和 appdrive 固定的 `/private/tmp/nt_appdrive_native`，做完都删掉。可用空间不到 25 GB 或者 `~/nexttoonz` 超过 20 GB 就不开始（`NT_FREE_GB`、`NT_LIMIT_GB`）。
- 启动应用只经过 `tools/sandbox/run_app.py`，与本机一样。驱动由沙盒里的 `/usr/bin/env` 设变量插进去（`run_app.py --env`，`NT_DRIVE_NO_LLDB=1`），不经过 lldb，所以没有开“开发者模式”的 Mac 也行；崩溃时因此没有调用栈，要看系统的崩溃报告，或者用 `run_app.py --lldb` 再起一次（brix 2026-12-28 起开了开发者模式）。
- 不向系统发键盘鼠标事件，驱动把事件交给应用自己。只有 `cases_shell/panels.txt` 要应用在最前面，**那半分钟会抢焦点**。
- 窗口的截图两边不一样高：标题栏在 macOS 12 是 28 点，在 26 是 32 点，所以只比画布；最上面一行不比，macOS 12 的分隔线画在它上面。

### 排障：显示器没了

`run.sh` 开头写 `display: NONE`，或者 `system_profiler SPDisplaysDataType` 里没有 `Resolution` 时，先看是谁断的（只读）：

```bash
ssh brix '/usr/bin/log show --style compact --last 1d --predicate "process == \"kernel\" AND sender == \"AppleIntelBDWGraphicsFramebuffer\" AND (eventMessage CONTAINS \"unplugged\" OR eventMessage CONTAINS \"Hot plug\")"'
```

- 有 `Display unplugged from port1`，后面没有 `Hot plug on port1`：信号是在接口上断的，也就是电视、线或转接头那一头，不是 macOS 关的屏。去看电视的电源和输入源；从这边 ssh 过去没有办法把它叫回来。
- 没有这样的记录，而 `pmset -g log` 里有 `Display is turned off`：是 macOS 关的屏。
- zsh 里 `log` 是内建命令，要写全 `/usr/bin/log`。
- 没有显示器时，原生壳的 `play_late` 会漏帧，与记录不同。接着显示器时没有出现过，不用查。

2026-12-29 晚上那次是第一种。显卡驱动记的是：23:11:47 断开，2 秒后接回；23:22:00 又断开，5 秒后接回，这一次电视报的模式变成了 1280×720（别的几次没有这样的记录）；23:22:30 再断开，一直到 12-30 18:35:02 才接回。主机上的电源键是 18:35:17 按下的，比信号回来晚 15 秒，所以让它回来的不是那个键。断开时机器几乎空着（负载不到 1.3），也没有睡眠或关屏的记录。12-28 开机到那时，同样的短暂断开还有 6 次，都在 1 到 3 秒内自己接回。

日志到此为止：它分不出电视自己待机、线接触不良和电视那边换了输入源。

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
