# macOS 最低版本 12：部署目标、依赖库、自带依赖的包、许可证

所有者 2026-12-27 定：macOS 最低支持 12（Monterey），iPadOS 仍是 15.0。当天先定的是 13，后来改成 12；文件原名 `nexttoonz_macos13.md`。这份记下构建怎么写的、还差什么。数字是 2026-12-27 在本机（Intel，macOS 26.7，Xcode 的 SDK 26.5）查的。

**现状一句话**：我们自己编的东西都是 12.0 了，但 Homebrew 的十几个库是按本机的系统编的。**原生壳 2026-12-28 在 macOS 12.7.6 上试过，能跑，结果与本机逐位相同（3.1 节）；Qt 应用还没有试。**

## 1. 部署目标

- 版本只写在一处：`tools/setup/versions.env` 的 `macos_min=12.0`。读它的有：
  - `toonz/cmake/NextToonzMacOS.cmake`：在第一个 `project()` 之前设 `CMAKE_OSX_DEPLOYMENT_TARGET`，所有预设、应用、各 dylib、命令行工具、测试都一样。命令行给的 `-DCMAKE_OSX_DEPLOYMENT_TARGET=…` 优先。改了 `macos_min`，已有的构建目录下次编译时自己跟着改并全部重编（缓存里另记一项，分得清是它填的还是命令行给的）。环境变量 `MACOSX_DEPLOYMENT_TARGET` 不算数。
  - `BundleInfo.plist.in` 的 `LSMinimumSystemVersion`：系统太旧时由系统说明，而不是启动到一半失败。
  - `tools/setup/bootstrap.sh`（自带的 libtiff、OpenCV）、`workflow_macos.yml`（libtiff）、`tools/sidebyside/build.py`（原来写 11.0）。
- 以前没有写，编译器按本机的系统定，所有产物都是 26.0。
- **用了 12 以后才有的接口就编不过**：`-Werror=unguarded-availability-new`。要用就放在 `@available` 里。加上以后全量编译，我们的源码里一处都没有；改成 12 以后三套构建（带 Qt、不带 Qt、TSan）全部重编，仍然没有，标准库里按系统版本限制的也没有碰到。产物也没有弱链接到更新的系统函数。
- **按 12.0 编，程序的绑定表是旧格式，动态库的是新格式**（按 13.0 以上都是新格式）。两种格式找同名的 C++ 类型信息时规矩不同，因此露出一个老问题：我们的 `TException` 与系统库 `libFontParser` 里的同名，跨库抛出的接不住（已知问题 194，已修）。每次全量检查都用 `tools/macos/system_names.py` 查有没有别的撞名；到 Monterey 上还要再查一遍，它的系统库不同。
- 途中查明：Homebrew 的 glew 在它的 CMake 文件里写死了命令行工具那份 SDK 的 OpenGL 路径，三个测试文件因此先从那里找系统头文件，与 Xcode 的 SDK 混着用。现在改成按名字链接 OpenGL。
- 已有的检出要做一次：跑 `tools/setup/bootstrap.sh --tiff`，自带的 libtiff 不是按 `macos_min` 编的就会重编；不重编只是链接时有警告。

## 2. 链接进来的库各自要的最低版本

`otool -l` 里的 `minos`，从应用出发一层层查到底。

| 最低版本 | 库 | 怎么来的 |
|---|---|---|
| 10.13 | Qt 5.15.19（框架、插件、`libQt5UiTools.a`） | Homebrew 预编译包 |
| 10.15 | LZO 2.10（静态；2026-12-27 起不再链接） | Homebrew 预编译包 |
| 11.0 | Skia（静态） | skia-pack |
| 12.0 | 我们的产物，自带的 libtiff 4.0.3（静态） | 自己编 |
| **14.0** | libmypaint 1.6.1、gettext（libintl）、webp、libusb | Homebrew 预编译包 |
| **26.0** | zstd | Homebrew 预编译包 |
| **26.0** | brotli、freetype、glew、glib、jpeg-turbo、json-c、libpng、libtiff 4.7.2、lz4、md4c、pcre2、xz | Homebrew 在本机现编的 |
| **26.0** | OpenCV 4.10（静态，连同它自带的 jpeg、png、zlib） | `bootstrap.sh` 编的 |

- 直接链接的：glew、jpeg-turbo、json-c、libmypaint、libpng、lz4、OpenCV。其余经 Qt、glib、libmypaint 带进来；libtiff 4.7.2、webp、zstd、xz 只有 Qt 的图像插件要。libusb 只有佳能相机的构建用。
- `minos` 高不等于在 12 上一定跑不了：真正挡住的是用到了 12 没有的系统函数。按 13 粗查过，没有看到这样的函数；按 12 没有查。只有在 Monterey 上启动才算数。
- OpenCV 用现在的 `bootstrap.sh` 重编就是 12.0，要重新下载它的源码（本机没有留）。
- vcpkg 现在的构建不用。它缓存里的 Skia 是 11.0，附带的 abseil、zlib、expat 是 26.0，将来若用要在自己的三元组里写部署目标（`nexttoonz_phase1_skia.md` 5.5 节）。
- iPad：我们的产物 15.0，skia-pack 的 Skia 真机是 12.0 和 14.0，模拟器是 12.0，都够。

## 3. 把应用做成能拷走的包

**2026-12-27 有了本机的脚本** `tools/package_macos.py`：`make` 照 CI 的步骤，从编好的应用打一个包，放进 `local/snapshots/<日期>_<提交>_package_INTERNAL/`，不下载、不重编；`check` 列出指到包外的路径（有就算失败）和最低版本高于 `macos_min` 的文件。打出来的第一个包：96 个程序和库，没有一条路径指到包外，压缩后 61 MB。把 Homebrew 的目录整个挡住（`run_app.py --hide /usr/local`），应用能启动，`tcomposer` 渲的一帧与原来的逐像素相同；没打包的那份在同样条件下起不来。

- **只在本机和测试机用**，名字里带 INTERNAL：没有签名，也没有公证。
- **还有 23 个库的最低版本高于 12**，都是 Homebrew 的：14.0 的 6 个（libintl、libmypaint、webp 的 4 个），26.0 的 17 个（GLEW、brotli 2 个、freetype、glib 2 个、jpeg、turbojpeg、json-c、lz4、lzma、md4c、pcre2 2 个、png、tiff、zstd）。在 macOS 12 上只有 freetype 装不进（已知问题 198）。
- CI 的步骤没有动；要不要改用这个脚本，等 Linux、Windows 那边的包一起定。

### 3.1 原生壳在 macOS 12.7.6 上（2026-12-28）

`tools/brix/run.sh`（[说明](../tools/brix/README.md)）：本机编好的 `NextToonzNative.app` 加上它要的 6 个 Homebrew 库，拷过去就跑，什么都没有打补丁。

- **起得来**，三个场景都试了，画面正常。6 个库的最低版本写着 14.0（libintl、libmypaint）和 26.0（libjpeg、libjson-c、liblz4、libpng），macOS 12 照样加载。
- **结果相同**：4 例检查和 5 份步骤，25 份日志、791 个写出的文件、3 张画布（1280×776）与本机逐位相同。两台机器显卡不同，系统差四代，画布仍然相同，因为方格是处理器画的，显卡只搬运。
- **不同的只有系统的外框**：标题栏矮 4 点；警告框默认的 OK 在 macOS 12 要到弹出时才加上（驱动改成照样记作 `[OK]`）。
- **那 6 个库要的系统函数 12 上都有**：它们都是加载时一次绑定全部函数，也没有弱引用，缺一个就起不来。
- **MyPaint 画笔**（2026-12-28 补）：用打包的那份 libmypaint（标着 14.0）跑测试程序，271 个 `.myb` 笔刷和一笔全彩画笔工具，像素都与本机的记录逐位相同。
- **没有覆盖到的**：图像格式各读写一遍、声音、渲染。

时间，画面 2560×976（单倍屏，像素数是 5K 那块的 18%），`stage_showcase`，跑两遍，每格是各次中位数的范围：

| | 每秒画面 | 事件到显示，毫秒 | 主线程每张，毫秒 |
|---|---|---|---|
| 画笔 | 60 | 31.9–32.6 | 4.2–4.3 |
| 平移 | 57–58 | 32.0–32.5 | 0.8–0.9 |
| 缩放 | 57–59 | 32.0–32.5 | 0.8 |
| 换帧（一到齐就换下一帧） | 新画面 54–56 | 32.4 | 0.4 |
| 播放 24、30 帧每秒 | 24、30，一帧不丢 | 33–36 | 0.4 |

这是四核、集成显卡的机器在它自己的屏上的数，不能当成同一台机器带 5K 屏时的数。

### 3.2 动手前的评估

现在的应用按绝对路径找 Homebrew 的库（`/usr/local/opt/…`），拷到别的 Mac 上起不来。

**已有的**：`workflow_macos.yml` 打安装包时已经有整套步骤：放进 `portablestuff`、`macdeployqt`、把剩下的 Homebrew 库逐个拷进 `Frameworks` 并改路径、做 dmg。这几步在 CI 上能出包，但用的是 CI 机器自己的 Homebrew，同样没有管最低版本，也没有在干净的 Mac 上试过。

**还要做的**（第一行已经做了）：

| 事 | 说明 |
|---|---|
| 搬成本机能跑的脚本 | CI 那一百行搬进 `tools/`，CI 改用它；加一项检查：包里没有一条路径指到包外，没有一个文件的最低版本高于 `macos_min` |
| 14.0 和 26.0 的库 | 主要的工作。十六个左右按 12.0 从源码重编，或者在 Monterey 上用那边的 Homebrew 装好再取。要下载源码，要所有者同意。glib 是 QtCore 要的，gettext 是 QtCore 和 libmypaint 要的（翻译画笔参数的名字），Qt 的库不重编就去不掉 glib |
| 签名 | 现在完全没有签名。Intel 上自己用可以不签；改过路径的库在 Apple 芯片上至少要临时签名。发给别人要开发者账号和公证 |
| 首次打开 | 从网上或隔空投送拿到的包，系统会拦一次；U 盘或局域网拷贝一般不会 |
| ffmpeg | 是另外安装的程序，不在包里，没有它就没有 mp4 等格式 |
| 在 Monterey 上验收 | 干净的机器，没有 Homebrew：启动、参考工程、渲染、画笔 |

最省事的第一步是不重编任何东西，先按 CI 的步骤打一个包，拿到 Monterey 上看哪几个库真的起不来，再决定重编哪些。

## 4. 许可证

程序里的许可证文字在 `stuff/doc/LICENSE/`，随 `stuff` 一起发。

**2026-12-27 补齐**，文字都是磁盘上源码包或安装包里的原文：

| 文件 | 内容 | 原文取自 |
|---|---|---|
| `LICENSE_libmypaint.txt` | ISC | 1.6.1 发布包 |
| `LICENSE_skia.txt` | Skia（BSD 3 条款），和它里面的 piex、wuffs（Apache 2.0） | vcpkg 装的 Skia |
| `LICENSE_spidersymbol.txt` | Skia 内嵌的小字体（OFL 1.1） | 版权行取自字体自己；正文是标准的 OFL 1.1，取自本机一份字体的附件 |
| `LICENSE_libpng.txt` | 1.6.59 和 1.6.21 两份 | Homebrew、`thirdparty` |
| `LICENSE_zlib.txt`、`LICENSE_json-c.txt`、`LICENSE_libusb.txt` | zlib、MIT、LGPL 2.1 | OpenCV 的安装目录、Homebrew |
| `LICENSE_opencv_3rdparty.txt` | OpenCV 自带的：SoftFloat、FlatBuffers、MSCR 的表、libjpeg-turbo、libpng、zlib | OpenCV 的安装目录 |
| `LICENSE_filetga.txt`、`LICENSE_flowblur_lic.txt` | Emil Mikulic 的声明、Zhanping Liu 的声明 | 我们的源文件开头 |

没有找不到原文的。

- 做成自带依赖的包时，Homebrew 带进去的库另外附各自的文字，由打包脚本从 Homebrew 的安装目录取。
- iPad 的演示程序有了一页许可证（右下角“Licences”），文字随程序走：[图](review/phase3/ipad_licences/README.md)。桌面的应用里没有这样一页，文字在 `stuff/doc/LICENSE/`。

LZO 不在表里：产物里已经没有它，见下一节。

## 5. LZO：换成自己写的（2026-12-27）

`.tlv` 和 `.tzl` 每一帧的压缩原来用 LZO 库，它是 GPL v2，与本项目的 BSD 许可、App Store 的条件都可能冲突（工程上的提醒，不是法律意见）。现在读写都是自己的代码，任何产物里不再有 LZO。

### 5.1 写了什么

- **代码**：`core/tnzcore/include/tlzo.h`、`core/tnzcore/trasterimage/tlzo.cpp`，两百来行，各平台同一份，包括 iPad。
- **依据**：只有 Linux 内核文档的[LZO 流格式说明](https://docs.kernel.org/staging/lzo.html)（版本 0），它讲每个字节的意思，不讲怎么压缩。压缩的办法是通用的：记住每四个字节上次出现的地方，找到相同的就引用。写的时候没有看 `thirdparty/lzo`、minilzo 或系统 LZO 的源码。选型的时候看过 5.4 节那几个项目的网页和源文件，没有取用。
- **解压**查每一处边界：输入不够、引用到开头之前、输出太长或太短、末尾有多余的字节，都返回失败，不读写缓冲区以外。
- **删掉的**：`thirdparty/lzo`、CMake 里的查找和 `WITH_SYSTEM_LZO`、CI 和说明文档里装 LZO 的步骤、`LICENSE_lzo.txt`；还有 `TLzoService`、`setLzoService()`、`lzoLibraryVersion()`，它们只是为换实现留的口子。
- **顺带**：minilzo 2.03 有解压溢出的旧漏洞（CVE-2014-4607），一起没了。

### 5.2 怎么证明

| 查什么 | 在哪 | 结果 |
|---|---|---|
| 旧文件读出来不变 | `LzoSamples`：仓库里全部 `.tlv` 每一帧的画和缩略图，与换之前用 LZO 库记下的校验值比 | 40 帧全部相同 |
| 两个旧版本写的都能读 | `LzoNoQt`：2.03 和 2.10 各压的一帧 | 逐像素相同 |
| 官方版读得了新文件 | `tools/sidebyside/official_reads_tlv.py`：官方 1.8.0 的 `tcomposer` | 7 个文件 40 帧，画面逐像素相同；把文件拿走则画面不同，说明确实读了 |
| 与 LZO 库双向互读 | `tools/lzo/compare.sh`：我们压的它解，它压的（快速和最高两档）我们解；再把数据弄坏，看两边是不是同样接受或拒绝、输出相同 | 400 秒：39,426 份内容共 636 MB，双向一致；1,182,780 份坏数据（其中 119,294 份仍然合法），两边的回答和输出都相同 |
| 每种指令、每个长度的分界、往返、坏数据 | `Tlzo`（`tests/unit/tnzcore/test_tlzo.cpp`），缓冲区不多一个字节，在 ASan、TSan、iPad 上都跑 | 通过 |
| 产物里没有 LZO | `ci-scripts/check_core_links.sh`：构建里每个程序和库，不许链接它，也不许有它的函数和版权文字 | 两种构建都通过（带 Qt 的 310 个程序和库、不带 Qt 的 93 个），iPad 的也查；拿以前的产物试过，查得出来 |

`tools/lzo/compare.sh` 的程序链接 Homebrew 的 LZO 库，编出来的程序因此受 GPL 约束。它不在 CMake 里，不进任何包，编在临时目录，跑完就删；仓库里的源码只调用库的函数，不含库的代码。

### 5.3 快慢和大小

整个 `.tlv`（4 帧，1920×1080，`fill_4k` 是 3840×2160；数据是程序画的），换之前和换之后的构建交替跑，各取最快的一次：

| 画面 | 文件字节 | 相当于原来 | 写 ms，前 → 后 | 读 ms，前 → 后 |
|---|---|---|---|---|
| 线稿 | 2,067,416 → 1,826,552 | 88.3% | 29.5 → 21.7 | 41.8 → 18.7 |
| 上色 | 3,128,776 → 2,591,880 | 82.8% | 36.1 → 32.5 | 44.2 → 21.8 |
| 上色，4K | 11,748,356 → 8,956,484 | 76.2% | 117.6 → 105.6 | 128.4 → 53.1 |
| 满屏软边 | 13,359,688 → 12,082,884 | 90.4% | 81.2 → 82.5 | 71.7 → 48.0 |
| 几乎空白 | 148,140 → 130,968 | 88.4% | 25.3 → 13.6 | 47.8 → 14.9 |

只比压缩本身（一帧，对 Homebrew 的 LZO 2.10 `lzo1x_1`）：我们压得慢 8% 到 26%（空白和噪点更快），解得快 3% 到 32%。整个文件反而快得多，是因为数据不再在几个字符串之间倒手。

写出的字节变了，像素不变（已知问题 186）。从此各平台写出的字节相同，以前 Windows、iPad 与 macOS、Linux 不同（已知问题 73）。

### 5.4 当时比较过的办法

| | a. 恢复助手程序 | b1. 用现成的宽松许可实现 | b2. 自己照格式写 | d. 买商业许可 |
|---|---|---|---|---|
| 桌面 | 可以 | 可以 | 可以 | 可以 |
| iPad 读写 `.tlv` | **不行**，iPad 不能起别的程序 | 可以 | 可以 | 可以 |
| 旧文件 | 都能读 | 应当都能读，要测 | 同左 | 都能读 |
| 写出的文件 | 字节不变 | 字节变，像素不变 | 字节变，像素不变 | 字节不变 |
| 速度 | 回到以前：4 帧的关卡写一次约 160 毫秒，现在 13 到 34 | 压缩可能明显慢，没有量 | 自己定，目标是不慢于现在 | 不变 |
| 还剩的义务 | 助手程序照 GPL 附许可证和源码 | 附许可证文字 | 没有 | 照合同 |
| 工作量 | 中。13a 改了 26 个文件，大部分要反过来做；核心现在没有 Qt，启动程序要按系统重写（mac 和 Linux 一份，Windows 一份） | 小到中。一个源文件，改构建，重钉字节 | 中。估计解压 150 行上下、压缩 200 行上下，测试比代码多 | 代码不动，价钱要问 |

- 主会话列的 c（iPad 关掉、桌面恢复隔离）做出来和 a 一样，因为 a 在 iPad 上就等于关掉。iPad 关掉的意思是：Toonz 栅格的级别打不开也存不了，桌面上画的工程拿到 iPad 会缺这些级别。参考工程里就有 5 个。
- b1、b2 改了写出的字节，属于输出变化，要登记。Windows 写的字节本来就与 macOS、Linux 不同（已知问题 73），文件之间一直能互相读。
- 每种都要：`tests/unit/tnzcore/data/lzo/` 里 2.03 和 2.10 的两份、参考工程和官方版写的 `.tlv` 解出来逐像素相同；截断和乱改的数据要拒绝而不是崩溃；新写的文件交给原来的 LZO 解得开（官方 1.8.0 才能读），这一项只在开发机上用 Homebrew 的库测，不进产物。

**现成的实现**：

只看了网页和源文件，没有下载，没有试。

| 实现 | 许可证 | 语言 | 压缩 | 解压 | 说明 |
|---|---|---|---|---|---|
| [lzokay](https://github.com/AxioDL/lzokay) | MIT | C++14 | 有 | 有，查边界 | 源文件说依据的是 Linux 文档里的格式说明。压缩仿 `lzo1x_999` 的参数，压得小但慢。那份格式说明不讲压缩，所以压缩部分的来历用之前要再问清楚 |
| [Apache ORC 的 LzoDecompressor](https://github.com/apache/orc/blob/main/c%2B%2B/src/LzoDecompressor.cc) | Apache 2.0 | C++ | 没有 | 有，查边界 | 依赖 ORC 自己的几个头，要改 |
| [aircompressor](https://github.com/airlift/aircompressor) | Apache 2.0 | Java | 有 | 有 | 要改写成 C++；说明里讲它的 LZO 以 LZ4 的做法为基础 |
| [Rust 的 lzo](https://docs.rs/crate/lzo/0.1.0) | MIT | Rust | 没有 | 有 | 要带进 Rust 工具链 |
| [FFmpeg 的 lzo.c](https://github.com/FFmpeg/FFmpeg/blob/master/libavutil/lzo.c) | LGPL 2.1 | C | 没有 | 有 | 不是宽松许可，静态链接有条件，不建议 |
| [原版 LZO](http://www.oberhumer.com/opensource/lzo/)、minilzo | GPL v2+ | C | 有 | 有 | 现在用的；作者另卖商业许可 |

格式说明：[Linux 内核文档的 LZO 一篇](https://docs.kernel.org/staging/lzo.html)把每种指令、长度和距离的算法、结尾标记都讲了，够写解压；它自己说不是正式规范，可能有错。压缩只要写出合法的指令，不必和原版选得一样。

所有者委托主会话定了 b2（2026-12-27）。没有样本的：TLV10 到 TLV13 的旧文件、TLV15、Windows 写的整个文件；它们里面的压缩数据是同一种。

### 5.5 已经放出去的

没有正式发布过。但 GitHub 是公开仓库，CI 打的安装包登录后就能下载。带 LZO 库的有 5 个 Windows 安装包（2026-12-03 三个、12-04 两个，保留到 2027 年 3 月初），另有一个 12-19 的测试程序包 `gl-probe`（没有打开看，很可能也含）。删不删由所有者定。12-03 之前的包用的是上游那样单独的助手程序。`local/snapshots/` 里 2026-12-27 的内部包和更早的快照也含它，只在本机。
