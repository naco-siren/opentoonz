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

## 3. 把应用做成能拷走的包（只评估，没有做）

现在的应用按绝对路径找 Homebrew 的库（`/usr/local/opt/…`），拷到别的 Mac 上起不来。

**已有的**：`workflow_macos.yml` 打安装包时已经有整套步骤：放进 `portablestuff`、`macdeployqt`、把剩下的 Homebrew 库逐个拷进 `Frameworks` 并改路径、做 dmg。这几步在 CI 上能出包，但用的是 CI 机器自己的 Homebrew，同样没有管最低版本，也没有在干净的 Mac 上试过。

**还要做的**：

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

**已补**：libmypaint（ISC），与 1.6.1 发布包里的 `COPYING` 逐字节相同。桌面版链接 Homebrew 的，iPad 编进源码，都算。

**还缺的**（编进或链接进现在的产物，没有条目）：

| 库 | 许可证 | 在哪里 |
|---|---|---|
| Skia | BSD 3 条款 | 桌面、iPad；里面还有一个内嵌的小字体（OFL） |
| LZO | **GPL v2 或以后** | 桌面（2.10）、iPad（minilzo 2.03），见下 |
| libpng | libpng 许可证 | 桌面；OpenCV 里也带一份 |
| zlib | zlib 许可证 | OpenCV 里带的 |
| json-c | MIT | 桌面，与 libmypaint 一起 |
| OpenCV 自带的其他几份 | 各自的（在 OpenCV 安装目录的 `share/licenses`） | 桌面 |
| filetga（Emil Mikulic） | 源文件里的声明，要求保留 | 桌面 |
| iwa_flowblurfx 里 Zhanping Liu 的部分 | 源文件里的声明，要求保留 | 桌面 |
| libusb | LGPL 2.1 | 只有佳能相机的构建 |

- 做成自带依赖的包以后还要加：glib、gettext（LGPL）、pcre2、freetype、brotli、md4c、webp、xz、zstd。
- iPad 的演示程序里没有带任何许可证文字，也没有地方看；正式的 iPad 版要有。

**LZO 要所有者定**。上游把它放在两个单独的助手程序里（`lzocompress`、`lzodecompress`）。第 13a 步（2026-12-02）改成直接链接进 `tnzcore`，当时比较的是速度和 iPad，没有考虑许可证。LZO 是 GPL，一个程序链接了它再发给别人，整个程序就要按 GPL 的条件发，与本项目的 BSD、与没有源码的部分、与 App Store 都可能冲突。自己用不受影响。它用在 `.tlv` 和 `.tzl` 里，两种格式去不掉。可选的：

1. 桌面版回到助手程序，iPad 不能起别的程序，另想办法；
2. 换一个许可证宽松的 LZO1X 实现（例如 lzokay，MIT，没有核实过），解得开旧文件，写出的字节会变；
3. 向作者买商业许可。

以上是工程上的提醒，不是法律意见。
