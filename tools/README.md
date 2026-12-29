# tools/：开发者工具

不参与产品构建的脚本和小程序（`doc/nexttoonz_layout.md` 4.5 节）。规矩：进版本库的只有源码和脚本；输出写到本机根 `local/` 下（`local/runs/<工具>/<日期>_<说明>/`），编出来的东西写到本检出的 `build/`，脚本不往自己所在的目录写东西。`local/` 的位置：环境变量 `NEXTTOONZ_LOCAL`，没有就是主检出（`git rev-parse --git-common-dir` 的上一级）里的 `local/`，所以每个工作树用同一个。

| 工具 | 做什么 | 怎样调用 | 前置 |
|---|---|---|---|
| `setup/bootstrap.sh` | 建 `local/`，把 `local/cache` 补齐：venv（numpy、Pillow）、skia-pack（经 `ci-scripts/skia/skia_pack.sh`，校验 SHA-256）、钉住的 vcpkg 和它的二进制缓存，可选静态 OpenCV；可选在本检出里编自带的 libtiff；最后打印配置构建要用的 CMake 参数。已有的项不动，可以反复跑。钉住的版本（skia-pack 的版本和摘要、OpenCV、venv 的包）只写在 `setup/versions.env`，`skia_pack.sh` 和 `toonz/cmake/NextToonzLocal.cmake` 也读它；vcpkg 的基线取 `ci-scripts/skia/vcpkg.json` 的 `builtin-baseline` | `tools/setup/bootstrap.sh [--opencv] [--tiff] [--check]`，`--help` 看全部 | Python 3.11 以上（默认挑 3.14），curl、git、cmake、ninja |
| `setup/skia_pack_dir.sh` | 打印本机共用缓存里某个架构的 skia-pack 目录（macOS、iPad 模拟器、真 iPad），所有工作树用同一份；没有就在报错里给出取它的那条命令。iPad 的脚本经它找 Skia | `tools/setup/skia_pack_dir.sh iosSim-x64` | 不下载任何东西 |
| `mypaint/libmypaint_src.sh` | iPad 的程序编进去的 libmypaint 源码在哪；`--fetch` 从 GitHub 取 0.5 MB 的发布包放进共用缓存。版本和 SHA-256 钉在 `setup/versions.env`，每次都核对；只解出要编的文件，不运行包里的任何东西 | `tools/mypaint/libmypaint_src.sh [--fetch [目录]]` | `bootstrap.sh` 在 macOS 上会顺带取好 |
| `setup/qt5_archive.py` | 把本机 Homebrew 的 qt@5 和它连着的全部库只读打包进 `local/cache/qt5/`，以及恢复到任意前缀（改写库路径）。Homebrew 2027-05-19 停用 qt@5，这是退路 | `tools/setup/qt5_archive.py make`；`… restore <归档目录> <前缀>`，再用 `-DQT_PATH=<前缀>/opt/qt@5/lib -DCMAKE_PREFIX_PATH=<前缀>/opt/qt@5` 配置一个新的构建目录 | macOS；`make` 要本机装着 qt@5 |
| `upstream/merge.sh` | 合并上游：`merge.renameLimit=0`、`-X find-renames=25%`，停在提交之前；按种类数冲突，列出“新文件放哪”（file location）的提示待确认；日志在 `local/runs/upstream-merge/` | `tools/upstream/merge.sh [--dry-run] [<ref>]`（默认先取 `upstream/master`） | 工作区干净（`--dry-run` 不要求） |
| `upstream/pick.sh` | 挑上游的修复：`git cherry-pick -x`，设置同 `merge.sh`，所以改的是搬过家的文件也落到新位置；最后列出上游新加、却落在旧布局路径（被拆开的 `toonz/sources/include` 等）的文件，要照 `layout/owners.py` 搬进 `core/<库>/include/`。2026-12-25 实测见布局文档 5.7 节 | `tools/upstream/pick.sh [--dry-run] <提交>...` | 工作区干净（`--dry-run` 不要求） |
| `layout/owners.py` | 每个源文件现在归哪个目标、布局之前（上游）在哪：按构建的 `compile_commands.json`，头按所在的 `core/<库>/include` 或同目录多数文件；第 10 步和挑上游修复用 | `tools/layout/owners.py [--build 目录]... [--all]`（默认读 `build/dev` 和 `build/noqt`），输出制表符分隔 | 配置过的构建 |
| `sandbox/run_app.py` | **启动应用进程的唯一办法**（手工、lldb、sample 都算）：给它自己的 stuff 副本，系统层面禁止写所有者正在用的 `/Applications/OpenToonz`、改名后的 `/Applications/NextToonz`，以及两个名字在 `~/Library` 和文档、桌面里的文件夹，结束时清掉留下的进程（`doc/nexttoonz_core_noqt.md` 11.1 节） | `tools/sandbox/run_app.py -- <程序> [参数]`；`--lldb <命令>`；`--no-read` 连读也禁止；测试用 `--timeout 0 --guard-only -- ctest …` | macOS |
| `snapshot.py` | 把一份构建好的应用留在 `local/snapshots/<日期>_<提交>_<名字>/`：应用包，加上现编的译文（`dev` 预设不编译文，没有它们界面只有英文），`run_app.py` 会在应用包旁边找到；最后印出启动它的那条命令，在哪个检出里都能照抄 | `tools/snapshot.py <名字> [--build build/dev]` | macOS，qt@5 的 `lrelease` |
| `package_macos.py` | 打一个不靠 Homebrew 就能跑的应用包（`make`），放进 `local/snapshots/…_package_INTERNAL/`，只给自己的机器用；或者检查一个包（`check`）：有没有路径指到包外，哪些文件要的系统比 13 新 | `tools/package_macos.py make`、`tools/package_macos.py check <应用包>` | macOS，编好的 `build/dev`，Homebrew 的 qt@5 |
| `rename/import_settings.py` | 改名以后手工把 OpenToonz 的设置（stuff 里的 `profiles`、`library`、`fxs`、`studiopalette`）复制进 NextToonz 的 stuff：只读旧的，只复制新的里没有的文件，同名的不覆盖、列出来；默认只列不写（2026-12-25 问 8）。`test_import_settings.py` 是它的测试，只用临时造的文件夹 | `tools/rename/import_settings.py [--from 旧 stuff] [--to 新 stuff] [--apply]` | 新应用启动过一次（有了自己的 stuff），运行时关着 |
| `docs/check_links.py` | 检查 `doc/**/*.md` 里每个相对链接和图片路径都存在、并且不是被忽略的文件；跳过代码片段和代码块 | `tools/docs/check_links.py [--all] [文件…]`；改文档后跑 | Python 3 |
| `box/` | 把一个提交送到家里的 Linux 机器，在容器里照 GitHub 的 Linux 作业构建、测试，结果取回 `local/runs/box/`。`quick`（ASan 加全部 ctest）是合并前必跑的，`full` 再加 gcc、clang、Fedora | `tools/box/run.sh <提交> [quick\|full\|…]`；新机器先 `tools/box/bootstrap.sh <ssh 名字>`；见 `box/README.md` | 那台机器开着，能用 ssh 密钥登录 |
| `brix/` | 把本机编好的 NextToonzNative 带到 macOS 12 的测试机上：起不起得来、步骤的结果与本机逐位比、计时（[说明](brix/README.md)） | `tools/brix/run.sh [start] [cases] [times]` | 编好的 `build/noqt`，那台机器开着 |
| `vm/` | 在 lima 虚拟机里复现 Linux 的 Sanitizers CI 作业（那台 Linux 机器没有应答时用）：建虚拟机、装依赖并克隆、配置构建、同步重编、跑测试；`vm/records/` 是各步一次性的验收脚本 | 见 `vm/README.md` | lima（`limactl`） |
| `gltrace/` | 截获一个程序的 OpenGL 画线调用（点画、线宽、开关、begin/end 和每个顶点、颜色掩码）写成日志，用来对比两次构建画法的差别 | 编：`clang -dynamiclib -Wno-deprecated-declarations -framework OpenGL -o build/tools/libgltrace.dylib tools/gltrace/gltrace.c`；用：`DYLD_INSERT_LIBRARIES=build/tools/libgltrace.dylib GLTRACE=<日志> <程序>` | macOS |
| `bench/palette_frames.py` | 动画调色板的多线程渲染基准：把参考工程的动画调色板场景放大（分辨率、帧数），1、2、4、8 线程各渲几遍，记墙钟时间和峰值内存；可用环境变量对照同一构建的两条路径。CI 不跑 | 见 `bench/README.md` | venv（numpy、Pillow），一个 tcomposer |
| `appdrive/` | 照脚本操作沙箱里的应用（格子、列、级别的编辑命令和拖动），记下每一步改了什么，用来对照两版应用的行为 | 见 `appdrive/README.md` | macOS，一个带 Qt 的构建 |
| `sidebyside/` | 同一份脚本同时喂给官方发行版和我们的应用（各在自己的沙箱里，不用系统权限，不抢鼠标），分三层比结果：画布逐像素、存出的文件和渲染的帧、整窗截图并排存档；崩溃也是一种结果；差异分已登记和未登记 | 见 `sidebyside/README.md` | macOS，venv（numpy、Pillow），装好的官方版 |
| `lzo/compare.sh` | `.tlv` 的压缩（`tlzo.cpp`）与 LZO 库双向互读、坏数据对照，带 ASan。链接的库是 GPL，所以只在开发机上编，编在临时目录，不进任何构建和包 | `tools/lzo/compare.sh [秒数]` | Homebrew 的 `lzo` 或 `liblzo2-dev` |
| `macos/system_names.py` | 我们的 C++ 名字有没有和 macOS 系统库导出的撞上（撞上的会被 dyld 当成同一个，已知问题 194）。`full_run.sh` 会跑 | `python3 tools/macos/system_names.py build/dev` | macOS，Xcode 的 `dyld_info` |
| `full_run.sh` | 全量（macOS）：在这台机器上编 `build/noqt`、`build/noqt-tsan`、`build/dev`（低优先级），做链接、名字、源码这几样静态检查；然后窗口检查、三套测试（TSan 遇错即停）、iPad 模拟器都在 `brix` 上跑，重的等到 01:00。那边没有应答就写 `NOT RUN`，不在本机跑。日志在 `local/runs/full/<日期>_<提交>/`。返回 0 全跑了也全过，1 有没过的，3 有没跑的 | `tools/full_run.sh [--no-build] [--no-ipad]` | macOS，三个构建目录，venv，`brix`（[说明](brix/README.md)） |
| `macos/quietly.sh` | 让调用它的脚本和之后启动的一切都用后台优先级（处理器和磁盘），`NT_LOUD=1` 不降 | 由别的脚本 `source` | macOS |
| `setup-hooks.sh` | 装夹具与基线的保护钩子（每个克隆一次） | `tools/setup-hooks.sh` | |

`ab/`（改动前后对照）、`ci/`、`nt/` 由命令行与 CI 的工作入库（`doc/nexttoonz_cli_ci.md`），说明在它们各自的目录里。
