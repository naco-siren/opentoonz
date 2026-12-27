# macOS 13：部署目标、依赖库、自带依赖的包、许可证

所有者 2026-12-27 定：macOS 最低支持 13（Ventura），iPadOS 仍是 15.0。这份记下构建怎么写的、还差什么。数字是 2026-12-27 在本机（Intel，macOS 26.7，Xcode 的 SDK 26.5）查的。

**现状一句话**：我们自己编的东西都是 13.0 了，但 Homebrew 的十几个库是按本机的系统编的，所以这个应用还不能说在 Ventura 上能跑。没有在 Ventura 上试过。

## 1. 部署目标

- 版本只写在一处：`tools/setup/versions.env` 的 `macos_min=13.0`。读它的有：
  - `toonz/cmake/NextToonzMacOS.cmake`：在第一个 `project()` 之前设 `CMAKE_OSX_DEPLOYMENT_TARGET`，所有预设、应用、各 dylib、命令行工具、测试都一样。命令行给的 `-DCMAKE_OSX_DEPLOYMENT_TARGET=…` 优先；旧的构建目录里这一项是空的，重新配置时补上。环境变量 `MACOSX_DEPLOYMENT_TARGET` 不算数。
  - `BundleInfo.plist.in` 的 `LSMinimumSystemVersion`：系统太旧时由系统说明，而不是启动到一半失败。
  - `tools/setup/bootstrap.sh`（自带的 libtiff、OpenCV）、`workflow_macos.yml`（libtiff）、`tools/sidebyside/build.py`（原来写 11.0）。
- 以前没有写，编译器按本机的系统定，所有产物都是 26.0。
- **用了 13 以后才有的接口就编不过**：`-Werror=unguarded-availability-new`。要用就放在 `@available` 里。加上以后全量编译，我们的源码里一处都没有。
- 途中查明：Homebrew 的 glew 在它的 CMake 文件里写死了命令行工具那份 SDK 的 OpenGL 路径，三个测试文件因此先从那里找系统头文件，与 Xcode 的 SDK 混着用。现在改成按名字链接 OpenGL。
- 已有的检出要做一次：重跑 `tools/setup/bootstrap.sh`，或者重编 `thirdparty/tiff-4.0.3`；不重编只是链接时有警告。

## 2. 链接进来的库各自要的最低版本

`otool -l` 里的 `minos`，从应用出发一层层查到底。

| 最低版本 | 库 | 怎么来的 |
|---|---|---|
| 10.13 | Qt 5.15.19（框架、插件、`libQt5UiTools.a`） | Homebrew 预编译包 |
| 10.15 | LZO 2.10（静态） | Homebrew 预编译包 |
| 11.0 | Skia（静态） | skia-pack |
| 13.0 | 我们的产物，自带的 libtiff 4.0.3（静态） | 自己编 |
| **14.0** | libmypaint 1.6.1、gettext（libintl）、webp、libusb | Homebrew 预编译包 |
| **26.0** | zstd | Homebrew 预编译包 |
| **26.0** | brotli、freetype、glew、glib、jpeg-turbo、json-c、libpng、libtiff 4.7.2、lz4、md4c、pcre2、xz | Homebrew 在本机现编的 |
| **26.0** | OpenCV 4.10（静态，连同它自带的 jpeg、png、zlib） | `bootstrap.sh` 编的 |

- 直接链接的：glew、jpeg-turbo、json-c、libmypaint、libpng、lz4、OpenCV。其余经 Qt、glib、libmypaint 带进来；libtiff 4.7.2、webp、zstd、xz 只有 Qt 的图像插件要。libusb 只有佳能相机的构建用。
- `minos` 高不等于在 13 上一定跑不了：真正挡住的是用到了 13 没有的系统函数。粗查没有看到这样的函数，但只有在 Ventura 上启动才算数。
- OpenCV 用现在的 `bootstrap.sh` 重编就是 13.0，要重新下载它的源码（本机没有留）。
- vcpkg 现在的构建不用。它缓存里的 Skia 是 11.0，附带的 abseil、zlib、expat 是 26.0，将来若用要在自己的三元组里写部署目标（`nexttoonz_phase1_skia.md` 5.5 节）。
- iPad：我们的产物 15.0，skia-pack 的 Skia 真机是 12.0 和 14.0，模拟器是 12.0，都够。

## 3. 把应用做成能拷走的包

**2026-12-27 有了本机的脚本** `tools/package_macos.py`：`make` 照 CI 的步骤，从编好的应用打一个包，放进 `local/snapshots/<日期>_<提交>_package_INTERNAL/`，不下载、不重编；`check` 列出指到包外的路径（有就算失败）和最低版本高于 13 的文件。打出来的第一个包：96 个程序和库，没有一条路径指到包外，压缩后 61 MB。把 Homebrew 的目录整个挡住（`run_app.py --hide /usr/local`），应用能启动，`tcomposer` 渲的一帧与原来的逐像素相同；没打包的那份在同样条件下起不来。

- **只在本机和测试机用**，名字里带 INTERNAL：里面有 GPL 的 LZO（第 5 节），没有签名，也没有公证。
- **还有 23 个库的最低版本高于 13**，都是 Homebrew 的：14.0 的 6 个（libintl、libmypaint、webp 的 4 个），26.0 的 17 个（GLEW、brotli 2 个、freetype、glib 2 个、jpeg、turbojpeg、json-c、lz4、lzma、md4c、pcre2 2 个、png、tiff、zstd）。在 Ventura 上起不起得来，要有了那台机器才知道。
- CI 的步骤没有动；要不要改用这个脚本，等 Linux、Windows 那边的包一起定。

下面是动手前的评估。

现在的应用按绝对路径找 Homebrew 的库（`/usr/local/opt/…`），拷到别的 Mac 上起不来。

**已有的**：`workflow_macos.yml` 打安装包时已经有整套步骤：放进 `portablestuff`、`macdeployqt`、把剩下的 Homebrew 库逐个拷进 `Frameworks` 并改路径、做 dmg。这几步在 CI 上能出包，但用的是 CI 机器自己的 Homebrew，同样没有管最低版本，也没有在干净的 Mac 上试过。

**还要做的**（第一行已经做了）：

| 事 | 说明 |
|---|---|
| 搬成本机能跑的脚本 | CI 那一百行搬进 `tools/`，CI 改用它；加一项检查：包里没有一条路径指到包外，没有一个文件的最低版本高于 13 |
| 14.0 和 26.0 的库 | 主要的工作。十六个左右按 13.0 从源码重编，或者在 Ventura 上用那边的 Homebrew 装好再取。要下载源码，要所有者同意。glib 是 QtCore 要的，gettext 是 QtCore 和 libmypaint 要的（翻译画笔参数的名字），Qt 的库不重编就去不掉 glib |
| 签名 | 现在完全没有签名。Intel 上自己用可以不签；改过路径的库在 Apple 芯片上至少要临时签名。发给别人要开发者账号和公证 |
| 首次打开 | 从网上或隔空投送拿到的包，系统会拦一次；U 盘或局域网拷贝一般不会 |
| ffmpeg | 是另外安装的程序，不在包里，没有它就没有 mp4 等格式 |
| 在 Ventura 上验收 | 干净的机器，没有 Homebrew：启动、参考工程、渲染、画笔 |

最省事的第一步是不重编任何东西，先按 CI 的步骤打一个包，拿到 Ventura 上看哪几个库真的起不来，再决定重编哪些。

## 4. 许可证

程序里的许可证文字在 `stuff/doc/LICENSE/`，随 `stuff` 一起发。

**2026-12-27 补齐**，文字都是磁盘上源码包或安装包里的原文：

| 文件 | 内容 | 原文取自 |
|---|---|---|
| `LICENSE_libmypaint.txt` | ISC | 1.6.1 发布包 |
| `LICENSE_skia.txt` | Skia（BSD 3 条款），和它里面的 piex、wuffs（Apache 2.0） | vcpkg 装的 Skia |
| `LICENSE_spidersymbol.txt` | Skia 内嵌的小字体（OFL 1.1） | 版权行取自字体自己；正文是标准的 OFL 1.1，取自本机一份字体的附件 |
| `LICENSE_lzo.txt` | GPL v2，连同 minilzo 要求附上的 `README.LZO` | `thirdparty/lzo` |
| `LICENSE_libpng.txt` | 1.6.59 和 1.6.21 两份 | Homebrew、`thirdparty` |
| `LICENSE_zlib.txt`、`LICENSE_json-c.txt`、`LICENSE_libusb.txt` | zlib、MIT、LGPL 2.1 | OpenCV 的安装目录、Homebrew |
| `LICENSE_opencv_3rdparty.txt` | OpenCV 自带的：SoftFloat、FlatBuffers、MSCR 的表、libjpeg-turbo、libpng、zlib | OpenCV 的安装目录 |
| `LICENSE_filetga.txt`、`LICENSE_flowblur_lic.txt` | Emil Mikulic 的声明、Zhanping Liu 的声明 | 我们的源文件开头 |

没有找不到原文的。

- 做成自带依赖的包时，Homebrew 带进去的库另外附各自的文字，由打包脚本从 Homebrew 的安装目录取。
- iPad 的演示程序有了一页许可证（右下角“Licences”），文字随程序走：[图](review/phase3/ipad_licences/README.md)。桌面的应用里没有这样一页，文字在 `stuff/doc/LICENSE/`。

**LZO 要所有者定**，见下一节。定之前不出新的安装包。

## 5. LZO（GPL v2 或以后）

以下是工程上的提醒，不是法律意见。一般的理解是：程序链接了 GPL 的库再发给别人，整个程序就要按 GPL 的条件发，静态、动态链接都算。这与本项目的 BSD 和 App Store 都可能冲突。自己用、不发给别人，不受影响。

### 5.1 现状

- **从哪里起**：第 13a 步，提交 `75730043d`（2026-12-02）。当时比较的是速度和 iPad，没有考虑许可证。
- **上游怎么隔开**：LZO 只在两个单独的小程序里，`lzocompress <输入字节数>` 和 `lzodecompress <输出字节数> <输入字节数>`，放在应用的程序旁边。应用用 `QProcess` 启动，数据从标准输入进、标准输出回，一帧一次。本机的官方 1.8.0 就是这样，应用自己的库里没有 LZO。
- **用在哪里**：只有 Toonz 栅格的级别文件 `.tlv` 和旧扩展名 `.tzl`，每一帧和每个缩略图各压一次；读、写都要，各版本的文件（TLV10 到 TLV15）都是。代码只有 `core/image/tzl/tiio_tzl.cpp` 用 `TRasterCodecLZO`（`core/tnzcore/trasterimage/tcodec.cpp`）。内存里的图像缓存用的是 LZ4（BSD），与此无关。
- **哪些产物含它**：

| 产物 | 含法 | 版本 |
|---|---|---|
| macOS：`libtnzcore.dylib` | 静态链接 Homebrew 的 `liblzo2.a` | 2.10 |
| Linux：`libtnzcore.so` | 链接系统的 `liblzo2` | 发行版的，2.10 |
| Windows：`tnzcore.dll` | 静态链接仓库里预编译的 `lzo2_64.lib` | 2.03 |
| iPad：演示程序和测试程序 | 仓库里的 `minilzo.c` 直接编进去（minilzo 同样是 GPL） | 2.03 |

  桌面的应用和所有命令行工具（tcomposer、tcleanup、tconverter、tfarmcontroller、tfarmserver）都加载 `tnzcore`，所以都算。别的核心库自己不含 LZO 的代码。
- **已经放出去的**：没有正式发布过。但 GitHub 是公开仓库，CI 打的安装包登录后就能下载。带这个改动的有 5 个 Windows 安装包（2026-12-03 三个、12-04 两个，保留到 2027 年 3 月初），另有一个 12-19 的测试程序包 `gl-probe`（没有打开看，很可能也含）。删不删由所有者定。12-03 之前的包用的是助手程序。
- **顺带**：iPad 用的 minilzo 2.03 早于 LZO 2.07，后者修了解压时的整数溢出（CVE-2014-4607）。64 位上很难触发，换掉 LZO 就一起解决。

### 5.1.1 换实现的门槛（2026-12-27）

- **读**：`tests/unit/toonzlib/test_lzo_samples.cpp`（`LzoSamples`）把 `tests/` 和 `tools/` 下全部 `.tlv`、`.tzl`（现在 7 个文件，40 帧）每一帧的画和缩略图解出来，与 `data/lzo_samples/frames.txt` 里记下的校验值比；多了新样本没有记录也算失败。同一个测试把它们重新写一遍再读回来比。加上原有的 `LzoNoQt`、`LzoBytes`（钉住的字节、两个版本互读、坏数据）。
- **官方版能读我们写的**：并排对照里没有这一项（两边各读各写的），所以新写了 `tools/sidebyside/official_reads_tlv.py`：我们的版本把 7 个文件重新写出来，官方 1.8.0 的 `tcomposer` 各渲一遍，换上我们写的文件前后每个像素都要相同，拿掉文件则必须不同。现在的版本：7 个文件全部通过。
- **没有样本的**：TLV10 到 TLV13 的旧文件、TLV15、Windows 写的整个文件。仓库里全部样本都是 TLV14；2.03 写的只有 `tnzcore/data/lzo/` 里的一帧。

### 5.2 改法

代码里已经有切换的地方（`setLzoService()`，压缩和解压两个函数），换实现不用动读写文件的代码。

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

### 5.3 候选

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

### 5.4 建议

选 **b2**：格式小，不用下载，没有来历问题，桌面和 iPad 用同一份，速度自己说了算。写的人只看格式说明，不看仓库里的 LZO 源码。b1 的 lzokay 作备选，解压部分可以直接用。改完把 `thirdparty/lzo` 整个删掉，各处的构建不再找 LZO。

a 只在要尽快出桌面安装包时才值得：字节不变，但 iPad 仍要另做一遍 b。
