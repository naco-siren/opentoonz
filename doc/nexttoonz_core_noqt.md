# NextToonz 核心去 Qt 设计草案

版本 0.7，2026-11-18。本文是 `doc/nexttoonz_plan.md` Phase 2（核心去 Qt 与抽出）的设计草案：先实测核心库现在怎样依赖 Qt，再定目标状态、每项 Qt 设施的替代、一张每步都能单独合并的迁移表、每步怎样验证、引擎 API（D3）的第一版和出现时机，最后是需要所有者决定的问题。做法沿用 Phase 1（`doc/nexttoonz_canvas_ir.md`）：先有设计，再一步一步做，每一步都证明默认路径没有变，做完一步就把"实际做成什么样"补回本文。

迁移第 1 步（递归互斥锁与无 Qt 构建的骨架）、第 2 步（无 Qt 构建的 CI job）、第 3 步（字符串转换）、第 4 步（TFilePath 与 TFrameId）、第 5 步（流、图像缓存与图像读写框架的头）第 6a 步（文件状态、文件操作与目录列表）、第 6b 步（`SystemVar.ini` 经键值存储）、第 6c 步（应用与进程信息，`tenv` 进无 Qt 构建）、第 7 步（样式的界面文字由界面翻译）、第 8a 步（矢量图和样式里不带 GL 的 Qt）、第 8b 步（核心对 GL 的每处使用改经三种接缝）、第 8c 步（桌面 GL 搬进 tnzglview）、第 8d-0 步（矢量图依赖里剩下的 Qt）和第 8d 步（矢量图、样式、colorfx 进无 Qt 构建和 iPad 模拟器）已经实现（第 7 节，做成的样子在 8.1 到 8.15 节）。之后的各步也都做完，合在 `nexttoonz/phase0`；**现在的状态看 8.125 节**。所有者 2026-11-18 审过第 10 节的 Q1 到 Q8，都按本稿的倾向定了，其中 Q4、Q5 标为要跟进（第 10 节开头）。

调查基线：分支 `nexttoonz/phase0`，提交 `84f17b336`（Phase 1 合并之后）。所有路径相对于 `toonz/sources/`。标着"实测"的数字来自编译器和链接器，不是读代码：预处理器的包含树（`-E -H`，用构建目录里 `compile_commands.json` 的原样参数）、已构建的 dylib 的未定义符号（`nm -m`）和链接的框架（`otool -L`）。按类分的行数来自正则统计，有噪声，只当量级看。测量脚本不在版本库里，做法记在 2.1 节。

---

## 目录

1. 结论摘要
2. 实测：核心库怎样依赖 Qt
3. iPadOS 需要哪些库不带 Qt
4. 目标状态
5. 每项 Qt 设施的替代
6. 给界面留的 Qt 便利接口
7. 迁移顺序
8. 每一步怎样验证"默认路径没有变"
9. 引擎 API 的第一版
10. 需要所有者决定的问题
11. 风险与未验证事项
12. 附录：泄漏 Qt 的公共头

---

## 1. 结论摘要

- **Qt 进核心库主要是从头文件进来的，不是从各库自己的代码。** 八个核心库一共 662 个编译单元（不含 tnzcanvas、tnzskia），改动前 555 个经包含链碰到 Qt 的头，其中只有 131 个自己写了 `#include <Q...>`。把 Qt 带进来的公共头一共 122 个，排第一的是 `tthreadmessage.h`（为了 `TThread::Mutex` 包含 `<QMutex>`，470 个编译单元经它碰到 Qt），其后是 `tfilepath.h`（419）、`tconvert.h`（301）、`timagecache.h`（225）、`tundo.h`（208）。所以迁移顺序由头文件决定：先清 tnzcore 最底层的几个头，上面的库才有可能不带 Qt 编译。
- **计划附录 8.3 的难度分级要改。** 它把 tnzext（"仅互斥锁与 QString"）和 colorfx（"仅 translate"）列为"小"。按各库自己的代码看确实小（tnzext 链接时只用到 28 个 Qt 符号，colorfx 只有 6 个），但它们的每个编译单元都经 `tstroke.h`、`tfilepath.h`、`tstream.h`、`tcolorstyles.h` 碰到 Qt，在 tnzcore 的这些头清干净之前，哪一个都不可能在不带 Qt 的构建里编译。真正的叶子只在 tnzcore 内部：几何、颜色、随机数、智能指针这些目录。
- **第 1 步做的是排第一的那个头。** `TThread::Mutex` 由 `QMutex(QMutex::Recursive)` 换成 `std::recursive_mutex`，`TThread::MutexLocker` 保留 `QMutexLocker` 的行为（接受空指针、作用域内 `unlock()`/`relock()`），全树另外六处 `QMutex::Recursive` 一并换掉（D8 要求 Phase 2 消掉的 Qt6 阻塞项）。改了 68 个源文件（其中界面 27 个），绝大多数只是把 `QMutexLocker` 换成 `TThread::MutexLocker`，或者补上原来经 `tthreadmessage.h` 间接得到的 `#include <QMutex>`。碰到 Qt 的编译单元从 555 降到 510。新的 CMake 选项 `WITH_QT=OFF` 配出一个完全不找 Qt 的构建：画布库加 tnzcore 里已经不用 Qt 的 10 个源文件和它们的单测，`libtnzcore.dylib` 只链接 libc++ 和 libSystem；同样这些文件和单测在 iPad 模拟器里也跑通了。默认构建的编译命令除新增的两个测试文件外逐字相同，golden 帧和多线程渲染逐字节相同，Linux 虚拟机里清洁剂 CI 的全部测试照常通过（第 8 节）。
- **iPadOS 要的是全部八个库，但不是每个库的全部文件**（第 3 节）。扫描仪、`tipc`/`t32bitsrv`/QuickTime、外部 ffmpeg 进程、GLSL 特效、QtScript 绑定不进 iPad 构建，要删或移出核心；字体、声音输出、视频编解码改成注入的平台服务。
- **还有一个 Phase 1 留下的前提**：tnzcore、toonzlib、colorfx、tnzext 仍然链接桌面 OpenGL（交互 viewer 一侧的代码，按画布文档 Q3、Q4 留到 Phase 3）。不带 Qt 的核心在 macOS 上可以继续链 GL，但在 iPad 上不行。所有者定了在 Phase 2 里一并把这部分移出核心库（第 10 节 Q1），所以 Phase 2 结束时核心的单测要在 iPad 模拟器里跑；迁移表为此多了第 8 步。
- 引擎 API 的第一版建议在线程那一步之后出现，先只覆盖 tcomposer 的流程（开场景、渲帧、写文件），由 tcomposer 改用它，用 golden 逐位证明（第 9 节）。

---

## 2. 实测：核心库怎样依赖 Qt

### 2.1 测量方法

- **链接**：CMake 里每个目标 `target_link_libraries` 写的 Qt 模块；已构建的 dylib 实际链接的框架（`otool -L`）；dylib 里从 Qt 框架解析的未定义符号（`nm -m`，按 `(from QtXxx)` 分模块，`c++filt` 后按类归并）。符号数量是"这个库的二进制真正需要 Qt 的哪些东西"，包括头文件里内联进来的部分。
- **包含**：对每个核心库的每个编译单元，用它在 `compile_commands.json` 里的原样参数跑一遍 `-E -H`，从包含树里找出所有 Qt 头，以及每个 Qt 头的直接上级。上级是项目里的头，就记为"泄漏者"；上级是编译单元本身，就记为"直接包含"。一个编译单元的所有泄漏者都清干净、自己也不直接包含，它就能不带 Qt 编译。第 7 节的"这一步让哪些源文件进入无 Qt 构建"就是这样模拟出来的。
- **按类统计**：各库源码目录（不含 `include/`，不含 moc 生成的文件）里匹配各类 Qt 标识符的行数和文件数。和计划附录 8.3 的口径相同，有噪声（比如注释、同名的非 Qt 标识符）。

脚本放在 `toonz/build-phase1/ab/phase2/`（不进版本库），改动前后的渲染对照也在那里（第 8 节）。

### 2.2 链接的 Qt 模块与真正用到的符号（改动前，`84f17b336`）

| 库 | CMake 链接 | dylib 实际链接的 Qt 框架 | 从 Qt 解析的符号 | 用得最多的类 |
|---|---|---|---|---|
| tnzcore | Core、OpenGL、Network、Multimedia | Core、Gui、Multimedia、Network、OpenGL、Widgets | 415（Core 270，Gui 65，Network 34，Multimedia 27，OpenGL 19） | QString、QObject、QFileInfo、QDir、QGLFormat、QThread、QSharedMemory、QDateTime、QAudioOutput、QLocalServer |
| tnzbase | Core、Gui | Core、Gui | 91（Core 72，Gui 19） | QObject、QString、QRegion、QMutex、QReadWriteLock、QOffscreenSurface、QFont、`qCompress` |
| tnzext | Core、Gui、Network | Core、Gui、Network | 28（全是 Core） | QString（作 QHash 的键）、QMutex、QReadWriteLock |
| toonzlib | Core、Gui、Widgets、Script、Multimedia | Core、Gui、Multimedia、Network、Script、Widgets | 523（Core 307，Gui 104，Script 65，Multimedia 35，Widgets 12） | QString、QScriptValue、QObject、QVariant、QScriptEngine、QPainter、QAudioFormat、QImage、QColor、QSettings、QProcess |
| stdfx | Core、Gui、OpenGL | Core、Gui、OpenGL、Widgets | 286（Gui 131，Core 100，Widgets 55） | QWidget、QPainter、QOpenGLWidget、QObject、QOpenGLShaderProgram、QImage、QThread、QFont |
| image | Core、Gui、Network（另在 Windows 加 Widgets） | Core、Gui、Network、Widgets | 160（Core 132，Gui 26，Network 2） | QString、QImage、QTextStream、QDataStream、QSharedMemory、QProcess |
| sound | Core | Core | 6 | QProcess、QFileInfo、QString |
| colorfx | Core、Gui | Core、Gui | 6 | `QCoreApplication::translate`、QMutex |
| tnzcanvas、tnzskia | 无 | 无 | 0 | |

几点：

- **CMake 写的和实际用的不一致。** tnzext 声明了 Gui 和 Network，二进制只用 Core；colorfx 声明了 Gui，只用 Core 的 6 个符号。dylib 链接的框架比 CMake 写的多（Widgets 出现在 tnzcore 和 image 里），是 Qt 的 CMake 包把依赖传递下来的。
- **stdfx 的 55 个 Widgets 符号和 17 个 `QOpenGLWidget` 符号**都来自 ShaderFx 的 `ShadingContext`（一个隐藏的 GL 控件）。
- **sound 和 colorfx 自己几乎不用 Qt**，但二进制仍然链接 Qt，因为它们的编译单元经头文件内联了 QString 的析构等函数。
- OpenGL：tnzcore 56 个、tnzext 33 个、toonzlib 41 个、colorfx 16 个、stdfx 37 个未定义符号来自 OpenGL 框架（Phase 1 之后剩下的都是 viewer 一侧和 ShaderFx）；tnzbase、image、sound 不用 GL。

### 2.3 按用途分类（行数/文件数，第 1 步之后）

| 用途 | tnzcore | tnzbase | tnzext | toonzlib | stdfx | image | sound | colorfx |
|---|---|---|---|---|---|---|---|---|
| 字符串（QString、QChar、QByteArray、QRegularExpression、QTextCodec、QTextStream…） | 414/30 | 96/11 | 35/3 | 674/62 | 94/11 | 281/26 | 1/1 | 148/7 |
| 容器（QList、QMap、QHash、QVector、QStack、QVariant…） | 11/5 | 20/5 | 0 | 171/24 | 159/25 | 7/3 | 0 | 0 |
| 文件（QDir、QFile、QFileInfo、QTemporaryFile、QStandardPaths、QDataStream…） | 125/10 | 2/1 | 0 | 78/14 | 11/2 | 33/6 | 1/1 | 0 |
| 设置（QSettings） | 5/2 | 6/2 | 0 | 16/2 | 0 | 0 | 0 | 0 |
| 时间（QDateTime、QTime、QElapsedTimer、QTimer） | 35/7 | 6/2 | 0 | 19/7 | 11/3 | 3/1 | 0 | 0 |
| 线程与锁（第 1 步之前） | 115/20 | 63/6 | 45/4 | 69/15 | 66/21 | 7/5 | 0 | 0 |
| 线程与锁（第 1 步之后） | 82/15 | 40/4 | 9/1 | 57/12 | 66/21 | 6/4 | 0 | 0 |
| QObject 与信号 | 29/9 | 7/1 | 0 | 365/26 | 3/1 | 22/1 | 0 | 0 |
| 应用对象（QCoreApplication、qApp、qGuiApp） | 48/8 | 7/1 | 0 | 20/8 | 6/3 | 13/13 | 0 | 155/7 |
| QImage 与绘制（QImage、QPainter、QFont、QRect、QPoint、QRegion…） | 41/2 | 37/4 | 0 | 562/18 | 362/17 | 23/3 | 0 | 1/1 |
| 进程与 IPC（QProcess、QLocalSocket、QSharedMemory、QTcpServer…） | 68/8 | 0 | 0 | 11/1 | 0 | 38/7 | 2/1 | 0 |
| QtScript | 0 | 0 | 0 | 215/12 | 0 | 0 | 0 | 0 |
| OpenGL 的 Qt 类（QOpenGL*、QOffscreenSurface、QGL*） | 16/2 | 5/1 | 0 | 41/4 | 85/4 | 0 | 0 | 0 |
| 多媒体（QAudio*） | 14/1 | 0 | 0 | 24/2 | 0 | 0 | 0 | 0 |
| 控件（QWidget、QMessageBox、QProgressDialog、QAction、QCursor…） | 2/1 | 0 | 0 | 16/6 | 0 | 1/1 | 0 | 0 |
| 翻译（`QCoreApplication::translate`、`tr(`、`QT_TR_NOOP`…） | 26/4 | 1/1 | 0 | 223/27 | 2/1 | 132/13 | 0 | 153/7 |

和附录 8.3 的数字大体一致（例如 QtScript 214/12 对 215/12）。新增的两行说明了两件事：colorfx 的 Qt 几乎全是翻译（每个样式的 `getDescription()` 用 `QCoreApplication::translate`），image 的 Qt 有一半是翻译和字符串。

### 2.4 编译单元：碰到 Qt 的、直接包含 Qt 的、天然不带 Qt 的

| 库 | 编译单元 | 经包含链碰到 Qt（第 1 步前 → 后） | 自己直接包含 Qt（第 1 步前 → 后） | 第 1 步之后不碰 Qt 的 |
|---|---|---|---|---|
| tnzcore | 131 | 112 → 87 | 29 → 30 | 44：tcolor、tgeometry、trop 的大部分、tcore 的随机数与计时、tstroke 及笔触几何、tsmartpointer… |
| tnzbase | 59 | 44 → 43 | 7 → 8 | 16：tparam 的基础、表达式解析、twain 的 C 文件 |
| tnzext | 29 | 25 → 13 | 3 → 2 | 16：变形器、势函数、meshbuilder、plasticdeformer |
| toonzlib | 200 | 183 → 178 | 50 | 22：IK、sandor_fxs 的 C++ 部分 |
| stdfx | 196 | 154 → 153 | 27 | 43：`igs_*` 算法全部、两个噪声 |
| image | 35 | 26 → 26 | 13 | 9：tzp、quantel、兼容层的 C 文件 |
| sound | 6 | 5 → 5 | 1 | 1 |
| colorfx | 6 | 6 → 5 | 1 | 1 |

直接包含的数目在 tnzcore 和 tnzbase 各多了一个，是第 1 步给 `tofflinegl.cpp` 和 `tpredictivecachemanager.cpp` 补的 `#include <QMutex>`（它们本来就经头文件碰到 Qt，8.1 节）。"不碰 Qt"只说明能编译，不说明能链接：比如 trop 的文件不碰 Qt 了，但它们要 `traster.cpp`，而 `traster.cpp` 还经 `timagecache.h` 碰到 QString。第 1 步进入无 Qt 构建的是其中链接闭合的 10 个文件（8.1 节）。

### 2.5 泄漏 Qt 的公共头

完整的前 40 个见附录。排前面的，以及它们为什么包含 Qt：

| 头 | 用到的 Qt 类型 | 经它碰到 Qt 的编译单元（第 1 步前 → 后） |
|---|---|---|
| `tthreadmessage.h` | QMutex（`TThread::Mutex` 继承它，`MutexLocker` 是 `QMutexLocker`） | 470 → 0（第 1 步） |
| `tfilepath.h` | QString（构造、`withName`、`withType` 等的重载，`TFrameId::m_letter`），QChar | 419 → 419 |
| `tconvert.h` | QString（`to_wstring(QString)` 之类的重载） | 301 → 301 |
| `timagecache.h` | QString（`add`/`get`/`remove` 的三个重载） | 225 → 225 |
| `tundo.h` | QObject（`TUndoManager` 的信号）、QString（`getHistoryString`） | 208 → 208 |
| `tnotanimatableparam.h` | QFont（`TFontParam`） | 195 → 195 |
| `trasterfx.h` | QOffscreenSurface（`TRenderSettings::m_offScreenSurface`） | 193 → 193 |
| `tstream.h` | QString（`operator<<`/`>>` 的重载） | 181 → 181 |
| `tcolorstyles.h` | QString、QStringList（`getDescription`、参数名） | 154 → 154 |
| `tpalette.h`、`tstroke.h`、`tgldisplaylistsmanager.h` | QMutex | 140、76、13 → 0（第 1 步；仍经别的头碰到） |
| `toonz/txshlevel.h` | QObject（`TXshLevel` 是 QObject） | 85 → 85 |
| `tsystem.h` | QString、QDateTime、QFileInfo、QStringList | 84 → 84 |
| `timage_io.h`、`tiio.h`、`tsound_io.h` | QStringList（格式列表） | 67、26、7 |
| `toonz/preferences.h` | QObject、QSettings、QString、QColor… | 40 |
| `tfxattributes.h` | QStack、QList | 39 |
| `ext/plasticskeleton.h`、`ext/plasticskeletondeformation.h` | QString（骨骼名） | 28、28 |
| `toonz/scriptbinding.h` | QtScript | 23 |
| `tmsgcore.h`、`tipc.h`、`orientation.h`、`tcacheresource.h` | QTcpServer、QLocalSocket、QPainterPath、QRegion… | 13、7、13、11 |

这些头还被界面一侧（toonz、toonzqt、tnztools，约 650 个编译单元）包含；计划里"约 730 个包含者"指的是全树。头文件里每去掉一个 Qt 类型，界面那边用到这个重载的地方都要跟着改，第 1 步因此改到了 tnztools（19 个文件）、toonzqt（5 个）和 toonz（3 个）。第 6 节是减少这种波及的办法。

### 2.6 各项设施的现状

- **线程**：`TThread::Runnable` 是 QObject，带 `started`/`finished`/`canceled`/`exception`/`progressChanged` 信号，`Executor` 的工作线程是 `QThread` 的子类，分配靠排队的信号槽（`tthread.cpp`）。`TThread::Message` 把任务送到主线程靠 QObject 的排队连接（`threadmessage.cpp`），主线程由 `QThread::currentThread()` 在静态初始化时记下。`TRenderer` 在等待时 `QCoreApplication::processEvents` 自旋（`trenderer.cpp` 1454、1491、1510 行），用 `QThreadStorage` 存线程局部数据，并在 GUI 线程上为 plastic 和流动笔刷特效建 `QOffscreenSurface`（1425 行）。Runnable 的信号在核心外被连接 7 处（toonz 3、toonzqt 4）。
- **Handle**：toonzlib 的 9 个 Handle 加 `PaletteController` 一共 56 个信号，toonzlib 内部 emit 44 行、connect 36 处；界面连接这些信号 337 处（toonz 209、toonzqt 86、tnztools 31、stopmotion 11，只按信号名粗数）。
- **QObject 模型类**：include 下 38 个带 `Q_OBJECT` 的核心头（不含 toonzqt、tools），除 9 个 Handle 外有 `TXshLevel`、`TXshSimpleLevel`、`TXshSoundColumn`、`Preferences`、`MovieRenderer`、`MultimediaRenderer`、`VectorizerCore`、`StyleManager`、`FullColorPalette`、`PaletteController`、`TUndoManager`、`TFunctorInvoker`、`TCacheResourcePool`、`TMsgCore`、`TNZCamera`、`Runnable`、tipc 的服务器，以及 12 个脚本绑定类。
- **Preferences**：QSettings 的 INI 文件。`Preferences::instance()` 在 toonzlib 里 95 处，image 3 处（QuickTime 后端开关、图层名编码、预计算），sound 只包含了头没有调用，tcomposer、tconverter、tcleanupper 各一两处；其余 600 多处在界面。
- **QImage 与文字**：`tfont_qt.cpp`（字体关卡的字形，QRawFont、QPainterPath）、toonzlib 的 `stage.cpp`/`stagevisitor.cpp`/`boardsettings.cpp`/`trasterimageutils.cpp`（用 QPainter 往栅格上写字：片头板、帧号、场景信息）、`stylemanager.cpp`/`imagebuilders.cpp`/`toonzscene.cpp`/`plasticdeformerfx.cpp`（图标与离屏的读回）、stdfx 的文字与时间码特效（QFont、QPainter），image 的 sprite 写出器和 ffmpeg 读入器。
- **外部进程**：LZO 压缩经 `QProcess` 调 `lzocompress`/`lzodecompress`（`common/trasterimage/tcodec.cpp`）；视频格式经 `QProcess` 调 ffmpeg（`image/ffmpeg/`、`sound/ffmpeg/`、`toonzlib/thirdparty.cpp`）；`tcontenthistory.cpp` 和 `tsystem.cpp` 各有一处 QProcess。
- **tipc、t32bitsrv、QuickTime**：`tipc` 只被 mov/3gp 的代理读写器（`image/mov/tiio_mov_proxy.cpp`、`image/3gp/tiio_3gp_proxy.cpp`）、`movsettings.cpp` 和 `toonz/main.cpp` 的两处使用。`t32bitsrv` 只在 32 位 Windows 或 32 位 Apple 上构建；64 位 macOS 编译的 `tiio_movM.cpp`、`tiio_3gpM.cpp` 整个包在 `#ifndef __LP64__` 里，是空文件；mov 实际走 ffmpeg。三者在当前所有目标平台上都是死代码。
- **tmsgcore**：`TMsgCore`（QTcpServer）是应用和 tcomposer、tcleanupper 之间的消息通道，核心里 14 处使用，属于应用一侧的设施。
- **翻译**：colorfx 153 行、toonzlib 223 行、image 132 行、tnzcore 26 行用 Qt 的翻译函数产生给用户看的文字（样式名、参数名、格式属性名、默认调色板名）。
- **QtScript**：toonzlib 的 12 个 `scriptbinding*.cpp` 和 `scriptengine.cpp`，215 行。

### 2.7 对附录 8.3 难度分级的修正

- tnzext、colorfx、sound 不是叶子。它们自己的 Qt 用量小，但要等 tnzcore 的 `tstroke.h`、`tfilepath.h`、`tstream.h`、`tcolorstyles.h`、`tsound_io.h` 等头清干净才能不带 Qt 编译；colorfx 还要等翻译的办法（第 5 节）。
- tnzcore 的算法目录确实是叶子：tgeometry、tcolor 在第 1 步之前就不碰 Qt；trop、tstroke 及笔触几何在第 1 步之后不碰 Qt，但链接要等 `traster.cpp`（`timagecache.h`）和 `tmathutil.cpp`（`tconvert.h`）。
- stdfx 不难：196 个编译单元里 153 个只是经 tnzbase 的头碰到 Qt（`trasterfx.h`、`tundo.h`、`tnotanimatableparam.h`、`tfxattributes.h`）。这几个头清掉以后，按模拟 162 个可以不带 Qt 编译，剩下的是 GL、文字和粒子特效。
- tnzbase 的难点不在数量，在 `TRenderer`：它的等待方式依赖 Qt 的事件循环。

---

## 3. iPadOS 需要哪些库不带 Qt

**结论：八个核心库都要，每个库里有一部分文件不进 iPad 构建。** 这一节是本稿的判断，下面写依据；其中 OpenGL 那一部分由所有者定为移出核心库（Q1）。

依据是 Phase 4 的 MVP 范围"画、播、xsheet 基本编辑、导入导出"，以及 D10 的"核心库不链接 Qt"：

| 库 | iPad 为什么要 | 不进 iPad 构建的部分 |
|---|---|---|
| tnzcore | 一切的基础：栅格、矢量、调色板、流、路径、图像缓存、图像读写的框架 | `tipc`、`t32bitsrv_wrap`、`tmsgcore`（删或移到应用一侧）；`tfont_qt`（换成字体服务，iPad 实现走 CoreText）；`tsound_qt`（换成声音输出服务，iPad 实现走 AVAudio）；`tofflinegl`、`qtofflinegl` 与其余桌面 GL（按 Q1 移出） |
| tnzbase | 参数、特效图、渲染调度（`TRenderer`）、缓存、表达式 | 扫描仪（`tscanner/`、`twain/`） |
| tnzext | plastic 骨骼与变形：场景里有 plastic 列就要它；toonzlib 也链接它 | 网格贴图的 GL 部分（按 Q1 移出） |
| toonzlib | 场景模型、xsheet、关卡读写、渲染管线、命令 | QtScript 绑定（移出成单独的库）；viewer 一侧的 GL 绘制器（按 Q1 移出） |
| colorfx | 矢量样式：调色板里有任何非纯色样式，画出来就要它 | 无（GL 入口层按 Q1 移出） |
| stdfx | 播放带特效的场景要渲染特效；绝大多数是纯 CPU 代码，去 Qt 的成本低（2.7 节） | ShaderFx 与其余 GLSL 特效（Phase 3 再迁）；文字类特效先接字体服务 |
| image | 关卡与图像格式：pli、tlv、tzl、png、tif、psd… | 外部 ffmpeg 的读写器（换成编解码服务，iPad 实现走 VideoToolbox）、mov/3gp 代理、avi |
| sound | 声音列要读 wav、aiff | 经 ffmpeg 读 mp3 的那条路（同上） |

tnzcanvas、tnzskia 本来就不带 Qt，已经在 iPad 模拟器里跑过单测（Phase 1）；第 1 步之后 tnzcore 里不带 Qt 的那 10 个源文件也跑过（8.1 节）。

为什么不只做一部分库：iPad 壳要打开桌面版存的场景并把它画出来，场景文件里任何一种对象（plastic 骨骼、colorfx 样式、特效节点）的类都必须能被构造出来，否则加载就失败（`TPersist` 按名字找类，找不到抛异常）。所以"先不带 stdfx"这类取舍只能做到"类在、渲染时不生效"，库本身仍然要编进去；而 stdfx 去 Qt 的成本本来就低，没有理由拆。

不进 iPad 构建的文件不意味着要先删：它们可以留在桌面构建里，由无 Qt 构建的源文件清单把它们排除（第 4 节）。真正要删的只有 D10 已经定了的 `t32bitsrv` 与 QuickTime，以及只为它们存在的 `tipc`。

---

## 4. 目标状态

**过渡期（现在起到 Phase 2 结束前）**：CMake 选项 `WITH_QT`，默认 `ON`。

- `WITH_QT=ON` 是今天的构建，什么都不变。
- `WITH_QT=OFF` 配出一个不找 Qt 的构建：Qt 的包不查、`QT_*_LIB` 不定义、翻译关掉；只加入核心库，与默认构建是同一份源文件（第 20g 步起；在那之前每个库一个 `<库>_NOQT_SOURCES` 清单）；单测只编不需要更多东西的那些。界面、命令行工具、golden、fixture 生成器都不进这个构建。
- 防线是构建本身：不找 Qt 就没有 Qt 的头文件目录，清单里的源文件只要经任何一个头碰到 Qt 就编译失败；库链接不到 Qt，任何隐含的 Qt 依赖都在链接时失败（macOS 的动态库默认不允许未定义符号）。默认构建另有一个检查脚本（`ci-scripts/check_core_links.sh`，第 20g 步）。
- 默认构建不受这个选项影响：配置时只多出新加的源文件，第 1 步实测编译命令逐字相同。

**Phase 2 结束时**（计划的完成判据，加上 iPad）：

1. 核心库的默认 CMake 目标不链接 Qt：每个 `<库>_NOQT_SOURCES` 等于它的全部源文件，清单和 `WITH_QT=OFF` 下的特殊处理就删掉；`WITH_QT=OFF` 从此只意味着"不构建界面"。
2. 无 Qt 构建有自己的 CI job，它必须存在且必须绿（2026-12-12，所有者定，Q20-G：不加分支保护），编译、链接并通过全部单测与 round-trip 测试。按所有者的平台重点，放在 macOS x86_64 上（Q8）。
3. 核心与渲染路径没有 `QProcess` 或等价的子进程调用（D10 第 2 条）。
4. 桌面 Qt UI 经引擎 API 调用核心的入口（范围见 Q7），golden 全部通过。
5. 同一个无 Qt 构建也不链接桌面 GL，能用 iOS 工具链为 iPad 模拟器编译，核心单测在模拟器里通过（Q1）。

平台：macOS、Linux、iPadOS。Windows 是目标平台之外（2026-12-12，所有者定，见第 10 节），这几条不要求它。

第 4 条按 Q7 的决定只要求入口：tcomposer、tconverter、tcleanupper 和应用的打开、保存、渲染经引擎 API；编辑命令只搬 iPad MVP 需要的那部分，其余随 Phase 3 的 viewer 上画布一起做。

---

## 5. 每项 Qt 设施的替代

| Qt 设施 | 替代 | 说明 |
|---|---|---|
| `QMutex(Recursive)`、`QMutexLocker`（`TThread::Mutex`） | `std::recursive_mutex` 加自己的 `MutexLocker` | 第 1 步，已完成 |
| 其余 `QMutex`、`QReadWriteLock`、`QWaitCondition`、`QSemaphore`、`QThreadStorage`、`QAtomicInt` | `std::mutex`、`std::shared_mutex`、`std::condition_variable_any`、计数信号量、`thread_local`、`std::atomic` | `QThreadStorage` 在线程退出时析构的语义要和 `thread_local` 对齐（11 节） |
| `TThread::Executor`/`Runnable`（QThread、QObject 信号） | `std::thread` 线程池；`Runnable` 不再是 QObject，状态变化经回调通知；回调在哪个线程执行由注入的主线程派发器决定 | 见下面"线程" |
| `TThread::Message`（排队连接到主线程） | 注入的主线程派发器 `post(std::function<void()>)` | 桌面由 toonzqt 安装一个投递到 Qt 事件循环的实现；tcomposer 和单测用一个在等待处主动执行的队列 |
| `TRenderer` 的 `processEvents` 自旋、`qGuiApp` | 等待改为条件变量；GUI 线程上的工作经派发器 | 见下面"线程" |
| `TRenderSettings` 里的 `QOffscreenSurface` | 不透明的 GPU 上下文句柄（`std::shared_ptr<void>` 或一个小接口），由界面一侧创建 | 只剩 ShaderFx 用 |
| `QString` 与 std 字符串的转换（`tstring.cpp`、`tconvert.h`） | 自己写的 UTF-8、UTF-16、UTF-32 转换 | 对无效序列、代理对、BOM 的处理必须和 QString 逐字相同，用差分测试证明（第 8 节） |
| `TFilePath`、`TFrameId` 里的 QString、QChar、QRegularExpression | `std::wstring` 与手写的解析 | 路径规则（帧号、字母、序列、点号）有大量细节，现有 `test_tfilepath.cpp` 加一个路径语料的差分测试 |
| `tsystem`、`tenv`、`tfilepath_io` 的 QDir、QFile、QFileInfo、QDateTime、QStandardPaths | 直接调系统：POSIX（`lstat`、`stat`、`access`、`readdir`、`mkdir`、`renameatx_np`/`renameat2`……）加 Apple 的 CoreFoundation（名字的规范化、隐藏标志、替身）和 `clonefile`；Windows 暂时仍是 Qt。标准目录按平台取（Apple 上用 Foundation）。文件时间暂时仍是 Qt 一侧的 `QDateTime` 成员，第一个不带 Qt 的调用者出现时再加 `std::chrono` 的版本 | 原稿写的是 `std::filesystem`、`std::chrono`；第 6a 步发现 `std::filesystem` 表达不了 Qt 的规则（没有 `access(2)`、没有 `readdir` 的类型、`copy_file` 不克隆、`rename` 会覆盖、取不到 Apple 的标志），而这一阶段的验收标准是逐字节相同，所以改用系统调用（决定见第 10 节，做法见 8.6 节）；这些调用在 iPadOS 上都有。`TSystem` 的接口返回 QString、QDateTime，界面大量使用，接口改造见第 6 节；iPad 的安全作用域文件访问要求文件系统能被注入，留接口 |
| `QSettings`（`Preferences`、`tenv`、`tcacheresourcepool`） | 注入的键值存储接口；桌面实现仍用 QSettings、放在 toonzqt，文件格式不变 | 见 Q4 |
| Handle 的 Qt 信号 | 观察者回调（一个小的、只在核心内部用的信号类型）；toonzqt 里每个 Handle 配一个 QObject 适配器，把回调转成原来的 Qt 信号 | 界面那 337 处 `connect` 原样不动，只是连到适配器上 |
| QObject 模型类（`TXshLevel`、`TXshSoundColumn`、`TUndoManager`、`MovieRenderer`…） | 普通类加观察者回调；需要 Qt 信号的地方同上配适配器 | `TUndoManager` 的 `historyChanged` 之类被界面大量连接 |
| `QMessageBox`、`QApplication::setOverrideCursor`（toonzlib） | 注入的"询问用户"和"忙碌提示"回调 | 2 处 |
| `orientation.cpp` 的 UI 几何（QRect、QPainterPath、QPixmap） | 移到 toonzqt | 它只服务于 xsheet 控件 |
| `TFontParam` 的 QFont | 一个字体描述结构（字族、样式、大小……），界面转换 | 存档格式按 `QFont::toString()` 的字符串保持不变 |
| `TCacheResource` 的 QRegion、QRect | 一个只做矩形并集与求交的小区域类 | 缓存命中会影响渲染是否重算，结果要逐位相同，golden 加多线程对照 |
| `QStack`、`QList`、`QMap`、`QHash`、`QCache` | std 容器 | 机械替换；`QHash` 的遍历顺序与 `std::unordered_map` 不同，凡是按遍历顺序写文件或画图的地方要检查 |
| QImage、QPainter 写字，`tfont_qt` | 注入的文字与字体服务；桌面实现继续用 Qt，放在界面一侧；iPad 实现走 CoreText | 桌面像素不变（见 Q5） |
| `QProcess` 调 lzocompress | 直接链接 LZO（`thirdparty/lzo` 已经在树里，`lzodriver` 也是它编的） | 输出字节必须相同，tlv/tzl 的 round-trip 和 golden 证明 |
| `QProcess` 调 ffmpeg | 注入的编解码服务接口；桌面实现保留外部进程（Q6），iPad 实现走 VideoToolbox | |
| QtScript | 绑定移出 toonzlib，成为单独的可选库 | 见 Q3 之外的 Q7；脚本引擎的长期选择计划定在 Phase 2 末 |
| `tipc`、`t32bitsrv`、mov/3gp 代理、QuickTime | 删除 | D10 已定 |
| `TMsgCore` | 移到应用一侧（toonzqt 或 toonz） | 核心里只留一个"发消息"的回调 |
| 翻译（`QCoreApplication::translate`、`tr`） | 核心只产生未翻译的源文本加上下文，界面翻译 | 见 Q2；lupdate 照样能从源码里提取，现有 .ts 文件不变 |
| `QAudioOutput`（`tsound_qt`） | 注入的声音输出服务；桌面实现保留 Qt Multimedia、放在界面一侧 | |
| OpenGL | 不是 Qt 设施，但决定 iPad 能不能编。按 Q1，viewer 一侧的 GL 入口移到界面一侧的新库 `tnzglview`；离线渲染的 GL 退路（`NEXTTOONZ_VECTOR_RASTERIZER=gl`）改成由 `tnzglview` 注册的栅格化后端，核心只认 `tvectorrasterizer.h` 的接口 | 第 8 步起 |

**线程**这一项展开说，因为它决定引擎 API 的形状：

- 线程池：`Executor` 的语义（按优先级排队、按依赖等待、取消、每个执行器的并发上限）原样保留，工作线程换成 `std::thread`。`Runnable::runningPriority()` 返回的 `QThread::Priority` 换成自己的枚举；macOS 上线程优先级经 pthread 的 QoS 设定，Linux 上 Qt 本来就基本不设，行为差异记在风险里。
- 派发器：核心声明一个接口 `TMainThreadDispatcher`，只有 `post(task)` 和 `isMainThread()` 两个方法，进程启动时注入一次。桌面应用注入一个投递到 Qt 事件循环的实现（行为和现在的排队连接相同）；tcomposer、tconverter、单测、将来的 iPad 壳各注入自己的。没有注入时，退回到"在调用线程上立刻执行"，这是今天 `TThread::Message::send` 在主线程上调用时的行为。
- `Runnable` 的信号：`started`/`finished`/`canceled`/`exception`/`progressChanged` 换成回调，回调经派发器在主线程执行（和今天的排队连接一样）。核心外的 7 处 `connect` 改成在 toonzqt 的适配器上连。
- `TRenderer` 的等待：今天在 GUI 线程上 `processEvents` 自旋，等渲染结束时界面不冻结。改成条件变量以后，GUI 线程上调用阻塞等待就会冻结界面。所以桌面要保留"等的时候处理事件"的能力：派发器接口多一个可选的 `waitUntil(predicate)`，Qt 的实现在里面跑事件循环，其他实现直接在条件变量上等。这是唯一一处语义上要小心的地方。

---

## 6. 给界面留的 Qt 便利接口

去掉核心头里的 Qt 类型，最直接的办法是把重载删掉、让界面显式转换，但那会让一个头的改动波及几百个界面文件（第 1 步一个互斥锁就改了 27 个界面文件）。本稿建议（Q2）：

- 核心头里的 Qt 便利重载改成**内联适配**，放在同一个头的末尾，只在定义了 `NEXTTOONZ_QT_INTEROP` 时编译。这个宏由一个 INTERFACE 目标 `nexttoonz_qt_interop` 的使用要求带出来，只有界面一侧的目标链接它。例如 `tfilepath.h` 末尾：`inline TFilePath toTFilePath(const QString &s)`，以及保持现有调用写法不变的非成员重载。
- 适配只能是内联的、只能做转换，不能有状态，也不能改变类的布局：同一个类在带宏和不带宏的编译单元里必须完全相同（否则违反 ODR）。成员函数形式的重载（比如 `TFilePath(const QString &)` 构造函数）要改成非成员的转换函数，界面那边机械替换；能改成非成员运算符的尽量改，以减少界面的改动。
- 核心库自己的源文件不链接这个目标，因此在核心库里用 QString 重载会编译失败，这正是想要的。
- 到 Phase 3 合并 Qt6 时，适配集中在少数几个头里，改起来也集中。

**第 4 步时的补充（2026-11-18）。** 上面的宏只适合自由函数。成员函数（`TFilePath::getQString()`、`TFilePath(const QString &)`、`TFrameId::getLetter()`……）不能按宏有无出现或消失：同一个类在不同编译单元里的定义就不一样了，这违反 ODR。原来的打算是把它们改成非成员函数、界面机械替换，但仅 `getQString()` 就有约 310 处调用。第 4 步改用另一种做法：成员照样在核心头里**声明**，用前置声明的 `class QString; class QChar;`（`tfiletype.h` 早就这样做了），**定义**放进一个只在 Qt 构建里编译的源文件（tnzcore 的 `tfilepath_qt.cpp`）。类的定义在所有编译单元里都一样；不带 Qt 的代码看不到完整的 QString，调用这些成员就编译失败；界面和还没迁移的库原样调用，一处都不用改。宏 `NEXTTOONZ_QT_INTEROP` 仍用于自由函数（第 3 步的 `fromStr`）。这是对 Q2 (a) 的落实方式的改动，没有改变 Q2 的目的（界面的改动最小、适配集中）；它带来一个到第 20 步才要处理的问题，见第 11 节。2026-11-18 主会话受所有者委托认可了这个做法，以后同类接口都照此做（第 10 节开头）。

**唯一的、有期限的例外：`tundo.h`（第 10h 步，2026-11-25；第 16b 步已移除，8.73 节）。** 上面的规则要求一个核心类在两种构建里布局相同。`TUndo` 的虚函数 `getHistoryString()` 返回 `QString`、默认用 `QObject::tr()`，应用里几百个撤销类重写它；`TUndoManager` 是带信号的 `QObject`。tnzbase 的参数为了撤销包含这个头，为了让 tnzbase 进无 Qt 构建，这两样只在 Qt 构建里声明：条件是我们自己的宏 `NEXTTOONZ_WITH_QT`（CMake 在 `WITH_QT` 下给所有目标定义），不是 Qt 的 `QT_CORE_LIB`（那只有链接 QtCore 的目标才有，哪个目标漏了就会悄悄换成另一种布局）；看到 `QT_CORE_LIB` 却没有 `NEXTTOONZ_WITH_QT` 的编译单元会被 `#error` 拦下。无 Qt 构建里 `TUndoManager` 和 `TUndoScopedBlock` 根本不声明，那边任何代码都没法把撤销交给 Qt 一侧，误用编译不过。第 16 步把历史文字改成 `TTranslatableText`、管理器的信号改成观察者回调时去掉这些条件。**不要照此模式再加别的。** 决定见第 10 节（2026-11-25）。

---

## 7. 迁移顺序

每一步都在默认构建里 golden 和单测不变的前提下单独合并；"进入无 Qt 构建"一栏是这一步之后可以加进 `<库>_NOQT_SOURCES` 的源文件（按 2.1 节的方法模拟，做的时候以实际链接为准）。验收的做法见第 8 节，下面只写每步特有的部分。

| 步 | 内容 | 进入无 Qt 构建 | 验收 |
|---|---|---|---|
| 0（本稿） | 实测清单与设计 | | |
| 1（已完成） | `TThread::Mutex`/`MutexLocker` 换成 std；另外六处 `QMutex::Recursive`；`tpalette.h`、`tstroke.h`、`tgldisplaylistsmanager.h` 去掉 `<QMutex>`；`WITH_QT` 选项与无 Qt 构建的骨架 | tnzcore 10 个：tgeometry、tcolor（5）、trandom、tstopwatch、tdebugmessage、tsmartpointer | 8.1 节 |
| 2（已完成，未推送） | 无 Qt 构建进 CI（Q8）：macOS x86_64 上一个不装 Qt 的 job，构建、检查没有任何东西碰到 Qt、跑单测，再在 iPad 模拟器里跑核心单测 | | 8.2 节；推送后 CI 的新 job 绿，要所有者同意推送 |
| 3（已完成） | 字符串转换：`tstring.cpp` 不用 QString，`tconvert.h` 的 QString 重载改成第 6 节的适配 | tnzcore 8 个：`tstring`、`tmathutil`、`texception`、`tcurves`、`tcurveutil`、`tstrokeoutline`、`cornerdetector`、`tsound`（`tstroke` 要等第 8 步，见 8.3 节） | 8.3 节 |
| 4（已完成） | `TFilePath`、`TFrameId` 不用 QString、QChar、QRegularExpression；带 Qt 类型的成员留给 Qt 一侧（8.4 节） | `tfilepath.cpp`、`tfiletype.cpp` | 8.4 节 |
| 5（已完成） | `tstream.h`、`timagecache.h`、`timage_io.h`、`tiio.h`、`tsound_io.h` 的 QString、QStringList（8.5 节） | `tsound_io.cpp`、`tdata.cpp`；栅格和 trop 要等第 6 步（`TBigMemoryManager`）和第 9 步（`TImageCache` 的 `QThreadStorage`） | 8.5 节 |
| 6（拆成 6a、6b、6c，见第 10 节；都已完成，8.6 到 8.8 节） | `tsystem`、`tenv`、`tfilepath_io`：文件系统与时间换成 std；`TSystem` 接口里的 QString、QDateTime 改适配；`tenv` 的 QSettings 接到第 15 步的键值存储前先用一个过渡实现 | `tsystem*`、`tenv`、`tbigmemorymanager`、`tlogger`… | `TSystem` 的单测（新写：列目录、时间戳、复制、删除到临时目录）；`stuff` 目录的初始化在新旧构建里产生相同的文件树 |
| 7（已完成，8.9 节） | 样式描述与翻译：`tcolorstyles.h` 的 `getDescription`、参数名、枚举项改成核心产生 `TTranslatableText`、界面翻译（Q2）；`TPalette` 第一页名字经窄的数据翻译服务；`tvectorimage.h` 的 `QSet` | `ttranslatabletext.cpp`；矢量图和样式的 16 个源文件从此编译时碰不到 Qt 的头，但链接要等第 8 步 | 每个注册样式的描述、参数名、枚举项在 11 种语言下经 Qt 翻译后与改动前逐字相同（导出对照）；lupdate 前后产出的 .ts 相同 |
| 8（已完成，8.10 到 8.15 节） | 开头先清矢量图和样式里不带 GL 的 Qt（第 7 步之后剩下的）：`tpalette.cpp` 的帧号区间解析与 `QString::number(…, 'g', 17)`、`toDouble`，`tsimplecolorstyles.cpp` 的 `QDir::match`、`sourceFilters`、`QMutexLocker`，`tl2lautocloser.cpp`、`tsegmentadjuster.cpp` 的 `qDebug`；然后 tnzcore 与 colorfx 的桌面 GL 移出核心（Q1）：`tgl.cpp`、`tstencilcontrol`、`tgldisplaylistsmanager`、`tofflinegl`/`qtofflinegl`、`tglcanvasbridge`、`tglregions` 的 GL 画法、`drawutil` 的 `drawStrokeCenterline`、样式的 GL 入口层，放进界面一侧的新库 `tnzglview`（toonzlib、tnzext、tnzstdfx、toonzqt、tnztools、toonz 和要画 GL 的几个程序链接它，也由它链接 `tnzglcanvas`；8c 的做成的样子有列表）；离线的 GL 退路改成 `tnzglview` 注册的栅格化后端 | tnzcore 的矢量与样式部分；colorfx 全部；tnzcore 不再链接 GL；核心单测加进 iPad 模拟器（`run_ios_noqt.sh`）；矢量图和样式（第 7 步留下的 16 个源文件和 `tpalette`、`tsimplecolorstyles`） | 默认 Skia 路径逐字节相同；GL 退路单线程逐字节相同（tcomposer 链接 `tnzglview`）；viewer 的绘制只能人工验收；`.tpl` 里的数字与 Qt 逐字节相同（大量随机 double 和边界值的差分测试），帧号区间解析与旧代码差分对照，`QDir::match` 的通配规则照 Qt 5.15 对照 |
| 9（已完成，8.17 到 8.22 节） | 线程：`TThread::Executor`/`Runnable` 换成线程池，`TThread::Message` 换成派发器，`QThreadStorage`、`QReadWriteLock`、`QWaitCondition` 换成 std（8d-0 已做一部分：`timagecache.cpp` 的 `QThreadStorage` 和互斥锁）；toonzqt 加 Runnable 的 Qt 适配和 Qt 派发器 | `tthread.cpp`、`threadmessage.cpp`、`timagecache.cpp`… | golden 用 `-nthreads 1` 和 `-nthreads 8` 各渲一遍，与改动前逐字节相同；线程池的单测在 ThreadSanitizer 下跑；应用里人工验收（预览、渲染进度、取消） |
| 10（已完成，8.23 到 8.33 节；stdfx 没进无 Qt 构建，挪到第 19b 步，见 8.33 节） | tnzbase：`TRenderer` 去掉自旋与 `qGuiApp`，`TRenderSettings` 的离屏表面改成不透明句柄；`TFontParam`；`tfxattributes`；`TCacheResource` 的 QRegion（第 10f 步已做，8.30 节）；`tcacheresourcepool` 的 QSettings、QDir（只在死代码里，第 10f 步删了包含）；stdfx 的线程原语（第 9 步的决定 Q9-B）：`particlesmanager`、`iwa_particlesmanager` 的 `QThreadStorage`，`iwa_bokehfx`、`iwa_bokehreffx`、`iwa_bokeh_advancedfx`、`iwa_bokeh_util`、`iwa_glarefx` 的 `QReadWriteLock`，`iwa_flowblurfx`、`iwa_tangentflowfx` 的 `QtConcurrent`；第 9b 步在 ThreadSanitizer 下找到的老竞争：第 41 条（动画调色板的当前帧，第 10a 步已修，8.24 节；`TRenderer` 的等待与启动第 10b 步已改，8.25 节）、第 39 条（`TStageObject` 的位置缓存）、第 42 条（第 10e 步复核：bokeh 已修，`ParticlesManager` 是误报，8.29 节） | tnzbase 全部（扫描仪除外）；stdfx 的大部分（按模拟 162 个） | 同第 9 步的多线程 golden；预测缓存与被动缓存的单测（新写）；`.tnz` 里字体参数的读写不变 |
| 11（已完成，8.34 到 8.39 节） | 引擎 API 第一版（第 9 节），tcomposer 改用它。设计条目：渲染的帧号显式传下去，不经共用调色板的"当前帧"状态（把帧号传给 `TRop::convert` 和栅格样式特效；已知问题第 48 条的长期修法，见第 10 节 2026-11-20 的决定） | | tcomposer 的全部 golden 与改动前逐字节相同 |
| 11.1（已完成，8.40 到 8.42 节） | tconverter 经引擎 API（Q11-G，2026-11-25 的决定）：成为外壳，旧参数和退出码不变 | | 转换结果与改之前逐字节相同；旧用法的命令行测试 |
| 11.2（已完成，8.43 到 8.46 节） | tcleanupper 经引擎 API（Q11-G）：同上；顺带已知问题第 34 条（macOS 上的 `abort()`）和空指针 | | 清理结果与应用里的逐字节相同；macOS 上能跑完 `raster_png_basic` 的清理 |
| 11.3（已完成，8.52 节：量过，不做） | 动画调色板的按帧快照（第 48 条 (c) 的第二层，Q11-E）：渲染用按帧克隆的只读调色板，替掉锁住、切换共用调色板。**先量**内存和并行度，再定做不做 | | golden 与 1、8 线程逐字节相同；TSan 下 `animated_palette_*` 场景没有调色板的报告；量出的内存和时间 |
| 12（已完成，8.47 到 8.51 节；拆分见 9.5 节） | tnzext：`plasticskeleton` 的骨骼名、`ttexturesstorage` 的 QCache 与 QString 键、`meshtexturizer` 的 QReadWriteLock；它们的 GL 部分移到 `tnzglview`（Q1）；Plastic 求解时 SuperLU 里的竞争（已知问题第 43 条） | tnzext 全部 | `plastic_basic` 的 golden；plastic 场景的读写 round-trip |
| 13（已完成，9.6 节盘点，8.53 到 8.60 节做成的样子） | 外部进程：LZO 直接链接（8d-0 已做一部分：LZO 经注入的服务，桌面默认仍是外部进程，这一步接上链接库的实现；image 库的 pli 读写器在 8d 本体里已进无 Qt 构建）；ffmpeg 换成编解码服务接口（桌面实现仍是外部进程）；删除 `t32bitsrv`、mov/3gp 代理、QuickTime、`tipc`；`TMsgCore` 移到应用一侧；`tsound_qt` 换成声音输出服务 | sound 全部；image 的格式框架 | tlv、tzl 写出的字节与改动前相同（新写的 round-trip 测试）；含 tlv 的 golden；D10 第 2 条在核心里满足 |
| 14（已完成，9.8 节盘点，8.61 到 8.65 节做成的样子） | image 的其余：sprite 的 QImage（搬进 ffmpegio）、psd 的 QTextCodec、`Preferences`、写出属性的翻译、tzl 等的字符串、svg 写出器；并进来的 tnzcore 的 jpg、bmp、psdlib（Q14-E） | image 除 tzm（等 `TMetaImage`）、avi（只在 Windows）以外的全部；tnzcore 的 jpg、bmp、psdlib；iPad 模拟器编 libjpeg-turbo、libpng、libtiff | 各格式的读写测试（`test_image_formats.cpp`，在 Qt、无 Qt、iPad 模拟器里同一套校验值）；写出属性的翻译上下文不变 |
| 14.1（已完成，8.66 节） | iPad 演示壳（2026-12-03 所有者的范围决定，第 10 节）：iOS 应用目标链接无 Qt 的核心，读参考工程里 tlv、pli、png 关卡的一帧，用 Skia 画出来；`tools/ios/run_demo.sh` 一条命令构建、装进模拟器并启动 | | 所有者在 iPad 模拟器上亲手看到画面；设计先报主会话 |
| 15（已完成，9.9 节盘点，8.67 到 8.71 节做成的样子） | `Preferences` 换成注入的键值存储（Q4），桌面实现放进 toonzqt、文件格式不变 | `preferences.cpp` 移出或变薄 | 用改动前的构建写一份 preferences.ini，新构建读进再写出，逐字节相同 |
| 16（已完成，9.10 节盘点，8.72 到 8.76 节做成的样子） | Handle 的信号换成观察者回调，toonzqt 配 Qt 适配器；`tundo.h` 的 `TUndoManager` 去 QObject（第 10 步盘点后挪过来，Q10-B）；**移除 `tundo.h` 里 `NEXTTOONZ_WITH_QT` 的条件**（第 10h 步的临时例外，第 6 节）：`TUndo` 的历史文字不再是 `QString` | 9 个 Handle、`PaletteController` | toonzlib 的单测加 Handle 通知的测试；应用里人工验收（切换场景、帧、列、调色板） |
| 17（已完成，9.11 节盘点，8.77 到 8.84 节做成的样子） | 其余 QObject 模型类去 QObject；`QMessageBox`、光标、进度改成核心的回调；`orientation.cpp` 移到 toonzqt，核心留尺寸表（Q17-E）；声音列的设备查询进声音输出服务（Q17-D）；toonzlib 的线程原语（Q9-B）：`stagevisitor.cpp` 的 `QThreadStorage`、`imagemanager` 的 `QReadWriteLock`；界面文字（Q17-C）、文件级的零散 Qt。viewer 一侧的 GL 拆出去另做第 17.1 步（`scriptengine` 的 `QWaitCondition` 随第 19 步的脚本库） | toonzlib 的大部分 | 同第 16 步 |
| 17.1（已完成，9.12 节盘点，8.85 到 8.90 节做成的样子） | toonzlib 的 OpenGL 全部移到其上的新库 `toonzglview`（Q17-B、Q17.1-A）：只在交互画布上画的（`OpenGlPainter`、`ImagePainter` 的画法、`GLRasterPainter`、笔迹预览、Plastic 贴图），`RasterPainter` 的 OpenGL 改经后端接口（Q17.1-B），整帧和 placedRect 的渲染、Plastic 变形 fx 与矢量栅格化的退路改由 `toonzglview` 注册；toonzlib 不再链接 `tnzglview`、OpenGL、GLU、GLEW，CI 检查这一条（Q17-B） | toonzlib 的 GL 部分 | 同第 16 步，外加强制 OpenGL 的 A/B |
| 18（已完成，9.13 节盘点，8.91 到 8.96 节做成的样子） | 文字：toonzlib 里写字的 QPainter（片头板、帧号）改成 tnzcore 的文字服务 `TTextService`，带 Qt 的构建内建 Qt 的实现（Q18-A 到 Q18-D）；片头板数据用标准类型（Q18-E）；toonzlib 最后的 `QString`；toonzlib 链接进无 Qt 构建和 iPad（MyPaint 暂按 Q18-F (b)，用生成的设置表）；TEnv 的 iOS 分支（Q18-I）；演示壳读场景、相机台渲染（Q18-G、Q18-H）。stdfx 的文字特效随第 19b 步，`TFont` 仍只在带 Qt 的构建里（Q18-B） | toonzlib 除脚本和 `*_qt.cpp` 以外全部 | 片头板和帧号对照步前的 Qt 代码逐字节相同（18a）；A/B；演示壳的相机台与桌面逐字节相同 |
| 19（已完成，9.14 节盘点，8.97 到 8.104 节做成的样子；原来的 19、19b 两行并成一步，Q19-G） | QtScript 绑定移到新库 `toonzscript`（Q3、Q19-A）；stdfx 去 Qt：值类型照 Qt 的语义复制，GPU 特效移到桌面库 `tnzstdfxgl`（Q19-B），粒子的 OpenGL 退路改成注册的（Q19-C），文字特效和辉光的光圈经文字服务画（Q19-E）；stdfx 进无 Qt 构建；引擎 API 进无 Qt 构建和 iPad（Q19-F）；iPad 的主线程派发器（GCD）；演示壳的 "Fx"。没有的特效读成占位特效，场景照读、存回不变。OpenCV 的两个特效暂不上 iPad（Q19-D 暂定 (b)）。ShaderFx 和其余 GLSL 特效不进无 Qt 构建，留 Phase 3 | stdfx 除 OpenCV 的两个以外全部；引擎库 | 特效的钉子带不带 Qt 逐字节相同；文字特效、辉光与步前的 Qt 代码同进程逐字节相同；iPad 与桌面同场景同帧逐字节相同；两种 A/B |
| 20（已完成，9.15 节盘点，8.105 到 8.112 节做成的样子） | 收口：核心库的默认目标不链接 Qt；`<库>_NOQT_SOURCES` 删掉；无 Qt 的 CI job 存在且必须绿（Q20-G），核心库不链接桌面 GL，全部核心单测在 iPad 模拟器里通过（Q1）；Qt 的派发器和 `TThread::QtRunnable`（第 9 步放在 tnzcore 的 `*_qt.cpp` 里，Q9-A）搬出 tnzcore，放进界面一侧的适配库；Windows 的声音输出（`tsound_nt.cpp`，WinMM，不用 Qt）仍在 tnzcore，作为内置的后端（第 13e 步的决定），分叉时再搬 | 全部 | Phase 2 的完成判据（第 4 节） |
| 20.1（已完成，9.16 节盘点，8.113 到 8.116 节做成的样子） | 应用的打开、保存、渲染经引擎 API（第 4 节判据第 4 条）：引擎的 `Scene` 要先能接管一个已在内存里、正被编辑的场景 | | 盘点时定 |
| 21（已完成，9.17 节盘点，8.117 到 8.124 节做成的样子；MVP 的范围 Q21-A 是暂定，所有者可改） | 界面里的编辑命令搬进库、配 characterization 测试；插件宿主的渲染适配器搬到核心。按 Q7 只做 iPad MVP 需要的命令（cell、column、level 的基本编辑），其余放到 Phase 3 | | 命令的单测；应用里人工验收 |

几点说明：

- 第 3 到第 7 步都是改头文件，每一步都会波及界面；按第 6 节的适配做，波及应当是"加一个 include 或换一个函数名"那种机械改动。
- 第 9、10 步是整个 Phase 2 风险最大的两步：自动测试覆盖的是 tcomposer，应用的交互（预览、取消、进度）只能人工验收。
- 第 11 步可以提前到第 9 步之后的任何时候：引擎 API 的头不带 Qt，实现开始时可以照样链接 Qt。放在这里是因为它需要派发器（第 9 步）。
- 第 21 步按 Q7 缩小了范围，其余命令在 Phase 3。
- 第 8 步是 Q1 的决定带来的，原来的表里没有；它之后的编号都比 0.1 版大一。

---

## 8. 每一步怎样验证"默认路径没有变"

每一步都做下面几项，做法沿用 Phase 1 的 8.1 节：

- **默认构建的编译命令**：改动前后各存一份 `compile_commands.json` 和 `build.ninja`，比较。CMake 改动必须只带来预期的差别。这一项能做到逐字相同。
- **单测**：改动前后都全部通过（`golden_plastic_basic` 之外；第 1 步实测它现在也通过了，Phase 1 改用 Skia 之后本机显卡不再影响它）。
- **golden 场景**：ctest 的 25 个场景，改动后的帧与改动前逐字节相同（不只是容差内）。
- **全部 28 个场景的单线程与 8 线程渲染**：用改动前构建的 tcomposer 副本和改动后的 tcomposer 各渲一遍，`-nthreads 1` 和 `-nthreads 8`，逐字节比较（`toonz/build-phase1/ab/phase2/ab_tcomposer.py`）。比 ctest 多了只在 Linux 上比较的场景（字体、`rand()`、`vector_styles`）和多线程。跳过会在 macOS 上崩溃的 GLSL 场景。
- **OpenGL 退路**：`NEXTTOONZ_VECTOR_RASTERIZER=gl` 下同样渲一遍。单线程能逐字节比较；多线程不能，因为这条路本来就不确定（8.1 节）。
- **无 Qt 构建**：`WITH_QT=OFF` 配置、编译、跑单测；它的编译命令里不能出现任何 Qt 路径或 `QT_` 宏。
- **ThreadSanitizer**：碰线程的步骤，无 Qt 构建另配一个 Debug 加 `-fsanitize=thread` 的版本跑核心单测（Debug 下 `TSmartObject` 的实例计数也打开）。
- **Linux 虚拟机**：`nt-asan` 里同步分支、构建全部目标、按清洁剂 CI 的环境跑全部测试，再配一个无 Qt 构建（`toonz/build-phase1/vm/phase2_step1.sh`）。macOS 上编不到的 `#ifdef LINUX` 代码只有这里能查到（第 1 步就查出一处）。
- **差分测试**：替换字符串转换、路径解析、设置文件这类有精确语义的东西时，测试同时链接旧的 Qt 实现和新实现，在语料上逐字比较。旧实现只留在测试里，Qt 构建才编；它同时是以后的回归测试。

能做到逐位相同的地方：编译命令、golden 帧、多线程渲染（默认 Skia 路径）、单线程的 GL 退路、字符串与路径的差分、设置文件和 tlv 写出的字节。做不到的：GL 退路的多线程渲染（本来就不确定）、线程的调度顺序、应用的交互行为（只能人工）。

### 8.1 第 1 步实际做成的样子（2026-11-17）

**代码。** `include/tthreadmessage.h` 里 `TThread::Mutex` 包一个 `std::recursive_mutex`，有 `lock`、`tryLock`、`unlock`，另有 `try_lock` 让 `std::lock_guard`、`std::unique_lock` 也能用；不可复制。`TThread::MutexLocker` 照 `QMutexLocker` 的行为写：空指针什么也不做，`unlock()` 之后再 `unlock()` 无效果，`relock()` 只在未锁时加锁，析构时只释放自己持有的那一次。原来那段只在没人定义的 `TNZCORE_LIGHT` 下编译的 Windows 句柄实现是死代码，删了。界面和库里凡是用 `QMutexLocker` 锁这些互斥锁的地方由编译器找出来（换掉基类后它们编译失败），连同下面几处一共 52 个文件改用 `TThread::MutexLocker`，另有 `movierenderer.cpp` 里一个指向 `QMutexLocker` 的指针类型。另外：

- `tpalette.h` 的互斥锁原来就是 `QMutex(QMutex::Recursive)`，换成 `TThread::Mutex`，`mutex()` 的返回类型随之改变，`tcolumnfx.cpp` 里直接 `lock()`/`unlock()` 的用法不受影响。
- `tgldisplaylistsmanager.h` 的是非递归的 `QMutex`，换成 `std::mutex`，唯一的使用方（`ttexturesstorage.cpp`）用 `std::lock_guard`。
- `tstroke.h` 包含了 `<QMutex>` 但没用，删掉了包含。
- 另外六处 `QMutex::Recursive`（tnzext 的贴图存储和 plastic 变形器存储、tnzbase 的被动缓存管理器和缓存资源池、tnzcore 的 Qt 声音输出）都换成 `TThread::Mutex`。全树不再有 `QMutex::Recursive`。
- `toonzlib/tbinarizer.cpp` 原来经 `<QMutex>` 间接用到 `qSwap`，换成 `std::swap`。
- Windows 专用的 `tiio_avi.cpp`、`tiio_movW.cpp`、`tiio_3gpW.cpp` 和 Linux 专用的 `tofflinegl.cpp` 的 GLX 部分也改了；前三个没有编译过（11 节），最后一个是 Linux 虚拟机的构建查出来的。
- 13 个文件（`trenderer.cpp`、`timagecache.cpp`、`shaderfx.cpp`、`scriptbinding_renderer.cpp`、toonzqt 和 toonz 的几个）用 `QMutex` 却没有自己包含它，原来是经 `tthreadmessage.h` 得到的。macOS 上 Qt 框架的其他头会把它带进来，所以本机编译通过；Linux 的 Qt 头不会，虚拟机里编译失败。给这 13 个文件补上了 `#include <QMutex>`（另外两个只在 32 位 Apple 上编译的 QuickTime 文件没有补，它们在第 13 步删除）。

**构建。** 顶层 `CMakeLists.txt` 加了 `WITH_QT`（默认 `ON`）。`OFF` 时：Homebrew 的 Qt 不查、`find_package(Qt5 ...)` 和版本检查跳过、`QT_*_LIB` 不定义、翻译关掉；子目录只加 tnzcanvas、tnzskia（`WITH_SKIA` 时）和 tnzcore，然后是 tests，之后 `return()`，不往下加别的库和程序。`tnzcore/CMakeLists.txt` 里加了 `TNZCORE_NOQT_SOURCES` 清单，配置时检查清单里的每一项都在 `SOURCES` 里；`OFF` 时 tnzcore 只由这些文件组成，不跑 moc、不链接任何东西。`tests/CMakeLists.txt` 里加了 `NEXTTOONZ_CORE_NOQT_TEST_SOURCES`（`test_tgeometry.cpp` 和两个新测试），`OFF` 时核心测试程序只由它们组成，测试名仍是 `core.*`；toonzlib、GL 画布、Skia spike、golden、fixture 生成器在 `OFF` 时不加。第三方库照常查找（OpenCV、TIFF、Boost 等仍然是必需的，`superlu41` 也照常编译），因为后面迁移的库要用；这一步没有为此另开一条配置路径。

**新测试。** `tests/core/test_tthreadmutex.cpp`（10 个）：同一线程重入、别的线程 `tryLock` 失败、8 个线程各加锁 2 万次不重叠且计数正确、`std::lock_guard`/`std::unique_lock` 可用、`MutexLocker` 的作用域、嵌套、空指针、`unlock`/`relock` 的幂等和析构。`tests/core/test_tsmartpointer.cpp`（3 个，Debug 下 4 个）：引用计数与删除、移动不改计数、8 个线程同时复制同一个指针后计数复原；Debug 下还测 8 个线程同时创建同一类的第一个对象时实例计数器只建出一个（这个计数器就是 `tsmartpointer.cpp` 里用互斥锁保护的东西）。两个文件在默认构建里也编进 `nexttoonz_core_tests`。`tests/core/run_ios_noqt.sh` 用 `tests/ios_gtest.sh` 把无 Qt 构建里的 tnzcore 源文件和核心单测编给 iPadOS，文件清单直接从两个 CMake 清单里读。

**结果（x86_64 macOS）。**

- 默认构建：重新配置后编译命令与改动前逐字相同，只多了两个新测试文件；`build.ninja` 的差别也只有这两个文件的构建规则。
- 全部测试：434 个全部通过（改动前 421 个加新的 13 个），包括 `golden_plastic_basic`。
- golden：ctest 的 25 个场景 266 帧与改动前逐字节相同。
- 28 个场景（跳过 GLSL 的）单线程和 8 线程各 277 帧，一共 554 帧，与改动前构建的 tcomposer 渲的逐字节相同。
- OpenGL 退路：单线程 277 帧逐字节相同。8 线程不能比较：用改动前的构建连渲两遍，两遍之间就有 18 帧不同，而且 `vector_cmapped_fx` 会间歇地段错误；改动后的构建表现相同。这是原有的问题，记为已知问题第 26 条，不是这一步引入的；默认的 Skia 路径在 8 线程下是确定的。
- 无 Qt 构建（`toonz/build-noqt`，带 Skia）：编译命令里没有任何 Qt 路径或 `QT_` 宏；`libtnzcore.dylib` 只链接 libc++ 和 libSystem；114 个测试（核心 26、画布 31、Skia 画布 57）全部通过。
- ThreadSanitizer：无 Qt 构建的 Debug 加 TSan 版本，核心单测 27 个全部通过，没有报告。
- iPad 模拟器（iOS 15.5 运行时，x86_64 模拟器）：`run_ios_noqt.sh simulator` 编出的 26 个核心单测全部通过；`device` 模式为 arm64 编译并链接成功（真机没有跑，要签名的应用包）。需要 `-DMACOSX`：`tnztypes.h` 按平台宏选整数类型，没有为 iOS 准备分支，Apple 的那一支合用。

**结果（Linux 虚拟机，Ubuntu 24.04，clang，ASan + UBSan + LSan）。** 同步分支、构建全部目标（不只是清洁剂 CI 编的那几个，以便查出界面里只在 Linux 上编译的代码），按清洁剂 CI 的环境跑全部测试（`toonz/build-phase1/vm/phase2_step1.sh`）。前两次同步各查出一类问题（上面的 `tofflinegl.cpp` 和 13 个缺 `#include <QMutex>` 的文件），改掉后：全部目标编译通过；408 个测试里 407 个通过，失败的是 `golden_fx_sweep_font_a`，它在这个虚拟机里一直失败（基线要 GitHub runner 的字体，记在 Phase 0 的说明里），与本步无关；GL 画布的 32 个测试在 xvfb 下全部通过；无 Qt 构建（clang，带 Skia）编译命令里没有 Qt，`libtnzcore.so` 只依赖 libstdc++、libm、libgcc_s、libc，114 个测试全部通过。Linux 上没有做 golden 帧的逐字节前后对照：golden 测试本身按容差通过，这一步不碰像素计算。

**没有做的。** 没有推送，所以 CI 没有跑（Ubuntu gcc、Fedora、macOS arm64 这几个 job 本机没有对应环境）；Windows 专用的三个文件没有编译过；arm64 只在 iPad 的 device 模式下编译链接过，没有运行；应用没有打开过（互斥锁的改动不改行为，交互路径只靠编译和测试覆盖）。互斥锁的性能没有单独测：`std::recursive_mutex` 在 macOS 上是 pthread 的递归锁，和 Qt 5 的递归 QMutex 的实现方式不同，golden 的总时间没有可见变化，但没有做基准。

### 8.2 第 2 步实际做成的样子（2026-11-18）

`.github/workflows/workflow_macos.yml` 加了一个 job `macOS-noqt`，跑在 `macos-15-intel` 上。它装 macOS job 装的那些库，唯独不装 Qt；编 tiff、取 Skia 预编译包（和 macOS job 共用缓存的键），浅克隆 GoogleTest v1.17.0 的源码供 iPad 用，然后调 `ci-scripts/noqt/noqt_test.sh`。这个脚本本机也能原样跑，做四件事：

1. 用 `WITH_QT=OFF` 配置并构建。
2. 检查没有任何东西碰到 Qt，三道：`compile_commands.json` 里没有 Qt 的目录或 `QT_*_LIB` 宏；`ninja -t deps` 记下的每个目标文件依赖的头里没有 Qt 的头，这一道连"Qt 恰好装在默认包含目录里、编译命令里看不出来"的情况也能查出；构建出的 `libtnz*` 没有一个链接 Qt。三道检查拿默认构建试过，都会报错。
3. `ctest`。
4. 给了 GoogleTest 源码时，`run_ios_noqt.sh simulator` 在 iPad 模拟器里跑核心单测。

本机（x86_64 macOS，带 Skia）：脚本退出码 0，7 个库没有一个碰到 Qt，114 个测试通过，iPad 模拟器里 26 个通过。CI 上没有跑过：要推送，推送要所有者同意。runner 上会不会已经装了 Qt、iPad 模拟器是否可用，都只能推送后才知道；前一件 job 会在日志里打印出来，后一件失败时 job 失败。

这个 job 现在还不是阻塞的：仓库没有分支保护（计划的待定事项"CI 阻塞合并的落实方式"），第 20 步收口时再定。

### 8.3 第 3 步实际做成的样子（2026-11-18）

**代码。** `common/tcore/tstring.cpp` 的 `to_wstring(std::string)` 和 `to_string(std::wstring)` 不再经过 QString，改成自己的 UTF-8、UTF-16、UTF-32 转换。原来的代码表面上在"判断是不是 UTF-8"，实际上那段判断永远不成立（Qt 5 的 `fromStdString` 本来就按 UTF-8 解码），所以真正的语义是 Qt 5 的解码与编码规则本身。先写了一个链接 Qt 的探针程序，把 Qt 在边界情况上的行为一条条量出来，再照着实现，最后用差分测试证明逐字相同。量出来的规则（都写进了 `tstring.cpp` 开头的注释）：

- UTF-8 到宽字符：字符串开头的一个 BOM 丢掉（只丢第一个）；解不出的序列，首字节换成一个 U+FFFD，再从下一个字节接着解，所以每个孤立的续字节各得一个；被字符串结尾截断的序列，每个字节各一个 U+FFFD；超长形式、代理区、超过 U+10FFFF 都算解不出；非字符（U+FFFE 等）照常解出；NUL 保留。
- 宽字符到 UTF-8：Qt 按 UTF-32 读宽字符串，并且做字节序检测：第一个是 U+FEFF 就丢掉，第一个是 0xFFFE0000 就丢掉并把后面所有的值字节反转；0x10000 以上的值不检查范围地拆成代理对，所以超过 U+10FFFF 的值会变成坏的代理，甚至变成 NUL；转 UTF-8 时不成对的代理变成 `?`；结果在第一个 NUL 处截断——ASCII 那条分支本来不截断，但它判断"是不是 ASCII"时用的是按 `qstrnlen` 量长度的比较，含 NUL 的字符串必然走到截断的那条分支。

`to_string(const TFilePath&)` 的定义从 `tstring.cpp` 搬到 `tfilepath.cpp`（声明不变），`tstring.cpp` 于是不再包含 `tfilepath.h`。死代码 `TNZCORE_LIGHT` 分支删掉。

`tconvert.h` 的两个 `fromStr(…, QString)` 重载放进 `#ifdef NEXTTOONZ_QT_INTEROP`，这是第 6 节适配机制的第一次使用：顶层 `CMakeLists.txt` 在 `WITH_QT` 时定义 INTERFACE 目标 `nexttoonz_qt_interop`（带这个宏、链接 `Qt5::Core`），用到这两个重载的只有应用（`toonz/batches.cpp`）和两个渲染农场程序，它们链接这个目标。`tconvert.h` 不再包含 `<QString>` 以后，有两个头原来是经它拿到 QString 的：`tproperty.h` 和 `toonzfarm/include/tfarmproxy.h`，各自补了 `#include <QString>`（`tproperty.h` 本身就用 QString，是个泄漏者，后面的步骤再处理）。

**进入无 Qt 构建的。** 按包含树，这一步之后又有 7 个编译单元不再碰到 Qt（tnzcore 4 个，tnzbase 的 `tunit.cpp`，toonzlib 2 个），核心库里碰到 Qt 的从 510 降到 503。链接闭合的是 tnzcore 的 8 个：`tstring`、`tmathutil`、`texception`、`tcurves`、`tcurveutil`、`tstrokeoutline`、`cornerdetector`、`tsound`，`TNZCORE_NOQT_SOURCES` 从 10 个变成 18 个。`tstroke.cpp` 编译时已经不碰 Qt，但链接要 `TOutlineUtil::computeBBox`，它和 `makeOutline` 在 `tellipticbrush.cpp` 里，而 `makeOutline` 在调用方不给像素大小时会去问 OpenGL（`tglGetPixelSize2`，画布文档第 10 节记过的隐藏读取）；所以笔触等第 8 步。tnzbase 的 `tunit.cpp` 也不碰 Qt 了，等 tnzbase 有了自己的清单再进。

**新测试。** `tests/core/test_tstring_qt.cpp`（只在 Qt 构建里编）把改动前的两个函数原样留在测试里，与新实现逐字比较：两字节以内的全部 65,792 个字节串；从 33 个"有意义"的字节（ASCII、NUL、续字节与首字节的每个边界、BOM 的字节、非法首字节）里取的全部 3 到 5 字节组合，约 120 万个；U+0000 到 U+10FFFF 每个码点的合法编码，部分再加 BOM 或夹在 ASCII 之间；30 万个随机字节串；宽字符方向，U+0000 到 U+10FFFF 的每个值以及一批越界值，各在单独、前面有字符、后面有字符、重复两次四种位置；30 万个随机宽字符串（混入代理、BOM、反字节序的 BOM 和任意 32 位值）。6 个测试一共约 4 秒，全部逐字相同。`tests/core/test_tstring.cpp`（8 个）把探针量出的那些规则写成固定的期望值，不需要 Qt，进了无 Qt 构建和 iPad 模拟器。

**结果（x86_64 macOS）。**

- 默认构建的编译命令：只多了 `test_tstring.cpp`；变了的 353 个编译单元全是应用（351 个）和两个农场程序，变化只有一处，多了 `-DNEXTTOONZ_QT_INTEROP`。核心库的编译命令一个都没变。
- 全部测试：448 个通过（第 1 步之后的 434 个加 14 个新的）。
- golden：25 个场景 266 帧与 Phase 2 之前逐字节相同。
- 28 个场景单线程和 8 线程的 554 帧：550 帧相同，`fx_sweep_font_a` 的 2 帧（两种线程数各 2 帧）不同。原因不在这一步：用 Phase 2 之前构建的 tcomposer 副本当天重渲这个场景，结果与这一步的构建逐字节相同，而与前一天它自己渲的不同。这个场景的文字特效没有指定字族，用的是系统默认字体，本机的字体状态隔夜变了（计划里它本来就只在 Linux 上比较）。以后对照字体场景，"改动前"要当天重渲。
- OpenGL 退路单线程 277 帧：同上，只有 `fx_sweep_font_a` 的 2 帧不同，原因相同。
- 无 Qt 构建（`ci-scripts/noqt/noqt_test.sh`）：三道检查通过，122 个测试通过，iPad 模拟器里 34 个通过。

**结果（Linux 虚拟机）。** 又是 macOS 编得过、Linux 编不过：`tsound.cpp` 和 `toonzlib/sandor_fxs/toonz4_6staff.cpp` 用的 `memset`、`strlen`、`strcpy` 原来经 `<QString>` 间接得到，各补了 `#include <cstring>`。会出这种问题的正好是这一步之后不再包含任何 Qt 头的那几个编译单元，所以以后每步都可以先把这批文件挑出来查。改掉以后：全部目标编译通过；422 个测试里 421 个通过，失败的仍是虚拟机里一直失败的 `golden_fx_sweep_font_a`；差分测试的 6 个和固定值测试的 8 个在 Linux 的 Qt 5.15.13 加 libstdc++ 上也全部通过；GL 画布 32 个通过；无 Qt 构建 122 个通过。

### 8.4 第 4 步实际做成的样子（2026-11-18）

**代码。** `TFrameId` 的字母从 QString 换成 `std::wstring`。`tfilepath.cpp` 不再用 QString、QChar、QRegularExpression，`tfiletype.cpp` 不再用 QString。带 Qt 类型的成员按第 6 节的补充留在头里、定义在新文件 `common/tsystem/tfilepath_qt.cpp`：`TFilePath(const QString &)`、`getQString()`、`getSepChar()`（`QChar`）、`fidRegExpStr()`、`TFrameId(int, QString, ...)`、`getLetter()`（`QString`），以及 `TFileType::getInfoFromExtension(const QString &)`。核心要用的地方有了不带 Qt 的对应：`TFrameId(int, const std::wstring &, ...)`、`getLetterW()`、`getSepCharW()`。`TFilePathInfo`（`analyzePath()` 的结果）的成员改成 `std::wstring` 和 `wchar_t`；它只在 `tfilepath.cpp` 和 Windows 专用的 `toonzpreview` 里用（后者只取 `fId`，不受影响）。

要逐字保留的 Qt 行为，先用探针程序量过：

- **项目设置下的文件名解析**（`analyzePath()`，`m_useStandard` 为假时才用）原来是三个 QRegularExpression。改成手写的匹配，按 PCRE 的回溯顺序依次试各种切分（贪婪，先成功的为准），捕获的内容与原来相同；三个模式写在 `tfilepath.cpp` 的注释里。细节：`\d` 只认 ASCII 数字；`$` 也匹配结尾换行符之前的位置；帧号溢出 `int` 时 `QString::toInt()` 给 0；文件名先经过 `QString::fromStdWString` 的那些处理（开头的 BOM 丢掉、不成对的代理变成 U+FFFD），而不是合法 UTF-16 的文件名 QRegularExpression 一个都不匹配，落到"没有句点"的那一支。
- **小写**：原来的 `QString::toLower()` 按 Unicode 规则转小写（`std::toLower` 只认 ASCII），例如开尔文符号 K（U+212A）变成 ASCII 的 `k`，于是会被当成已注册的扩展名。新增的 `toLowerAsQString()` 用一张从 Qt 5.15.19 生成的 1,393 项映射表（`common/tcore/tlowercasetable.inc`，生成程序 `tests/core/legacy/gen_lowercase_table.cpp`），加上 U+0130 变成两个字符的特例；Qt 的小写不看上下文（没有词尾 σ 的规则），表就够了。
- **帧字母的顺序**：`QString::localeAwareCompare`。Homebrew 的 Qt 不带 ICU，在 macOS 上是"空串按码元比较，否则先规范成 NFC 再 `CFStringCompare(kCFCompareLocalized)`"；新代码在 Apple 平台上做同样的调用（tnzcore 因此在无 Qt 构建里链接 CoreFoundation，iPadOS 上也有）。Apple 以外的 Qt 构建仍然问 Qt；无 Qt 构建用 `wcscoll` 临时顶着，见 Q9。
- `qWarning` 换成 `fprintf(stderr, ...)`（第 11 节）。

**进入无 Qt 构建的。** `tfilepath.cpp` 和 `tfiletype.cpp`，`TNZCORE_NOQT_SOURCES` 从 18 个变成 20 个；原有的 `test_tfilepath.cpp` 不需要别的，也进了无 Qt 的测试清单。`tfilepath.h` 不再包含 `<QString>` 之后，本机只有 3 个文件原来是经它拿到 QString 的（`tfilepath_io.cpp`、`tdoubleparamfile.cpp`、`tcli.h`），补了包含。

**新测试。** `tests/core/test_tfilepath_qt.cpp`（只在 Qt 构建里编）把改动前的 `tfilepath.h`、`tfilepath.cpp` 原样放在 `tests/core/legacy/`（类名加 `Legacy` 前缀，去掉导出宏），新旧两个类吃同样的路径，比较它们对每条路径说的每一件事：名字、各种类型、帧（号、字母、补零、分隔符、四种展开）、`getDots`、分隔符、是不是关卡名、是不是 ffmpeg 类型，以及 `withType`、`withName`（含宽字符和 BOM）、`withFrame`（七种帧和格式）、`withNoFrame`、`getParentDir` 的结果，异常也算一种结果。语料是 9,000 个由有意义的片段拼成的文件名（关卡名、分隔符、帧号与字母、大小写不同和带开尔文符号、U+0130、结尾换行的扩展名）和随机串（混入孤立代理、表情符号、BOM、禁用字符），放在几个不同的目录下，在路径设置的 28 种组合下比较（标准与项目设置、非字母后缀、字母个数 0/1/3、无分隔符格式、下划线格式）。另外比较了从字符串解析帧号、30 个字母两两的先后与相等（大小写、重音、组合与分解形式、ß、开尔文符号、表情符号）、`fidRegExpStr()`。旧代码每次调用都重新编译正则，项目设置下每条路径要约 300 微秒，所以默认只取语料的一部分（约 30 秒）；`NEXTTOONZ_FULL_DIFFERENTIAL=1` 跑全部。`test_tfilepath.cpp` 加了两个不需要 Qt 的测试：项目设置下 13 个文件名的解析结果（期望值取自旧代码），以及字母的顺序。

**结果（x86_64 macOS）。**

- 差分测试：默认规模 6 个全部通过（约 30 秒）。全规模（`NEXTTOONZ_FULL_DIFFERENTIAL=1`）6 个也全部通过，约 16 分钟：9,000 个生成的文件名在两个目录下、5 组主要设置下完整比较，在 28 组设置下比较名字、帧和类型；4,000 个随机名在三个目录下完整比较，8,000 个在 28 组设置下比较。
- 速度：新代码在标准设置下每条路径约 6.1 微秒（旧 7.2），项目设置下约 6.7 微秒（旧 286，因为不再每次编译正则）。
- 默认构建的编译命令：库的编译单元一个都没变，多了 `tfilepath_qt.cpp` 和两个测试文件，测试程序的编译单元多了一个包含目录。
- 全部测试：456 个通过。
- golden 266 帧、28 个场景单线程和 8 线程的 554 帧、OpenGL 退路单线程 277 帧，都与 Phase 2 之前的构建当天渲的逐字节相同（参考工程用默认的标准设置，所以渲染没有走到 `analyzePath()`；那一支靠差分测试）。
- 无 Qt 构建：三道检查通过，133 个测试通过，iPad 模拟器里 45 个通过。

**结果（Linux 虚拟机）。** 这一步 Linux 上没有查出缺包含的文件，全部目标编译通过。清洁剂构建里差分测试先失败了：旧的和新的 `parseFrame` 在十位以上的帧号上都会让 `int` 溢出，UBSan 遇到就停（这是原有的问题，记为已知问题第 27 条，第 4 步原样保留）。把十位以上的帧号只留给项目设置下的比较（那条路照 `QString::toInt()` 溢出时给 0，没有未定义行为）以后：430 个测试里 429 个通过，失败的仍是虚拟机里一直失败的 `golden_fx_sweep_font_a`；差分测试在 Linux 的 Qt 5.15.13 上也全部通过（那里帧字母的顺序仍由 Qt 的 ICU 决定）；GL 画布 32 个、无 Qt 构建 135 个通过。

### 8.5 第 5 步实际做成的样子（2026-11-18）

**代码。** 五个头都改成第 6 节补充里的做法：不再包含 `<QString>`、`<QStringList>`，前置声明 `class QString; class QStringList;`，带 Qt 类型的成员照样声明，定义放进只在 Qt 构建里编译的新文件 `tstream_qt.cpp`、`timage_io_qt.cpp`（含 `tiio.h` 那一个）、`tsound_io_qt.cpp`；`timagecache.h` 的三个 QString 重载本来就定义在 `timagecache.cpp` 里，那个文件还有别的 Qt（`QThreadStorage`），留在原处。核心要用的地方有了 std 的对应：

- `TImageReader`、`TImageWriter`、`TSoundTrackReader`、`TSoundTrackWriter` 的 `define` 多了 `const std::string &` 和 `const char *` 两个重载（后者是为了让 `define("png", ...)` 这种字面量调用不在 QString 和 std::string 之间产生二义），`getSupportedFormats` 多了填 `std::vector<std::string>` 的版本；`Tiio::Writer::getSupportedFormats` 同样。注册表的键从 QString 换成 std::string：键都是 ASCII 的扩展名，`std::map` 的顺序与 QString 的顺序相同。QString 版本转成 std 版本再调用。
- 声音读写器原来用 `QString::fromStdString(toLower(getType()))` 查表，现在直接用 `toLower(getType())`。
- `TImageReader` 里"Old 4.1 Palette"那处异常消息的比较原来经过 QString，改成比较 `roundTripAsQString` 之后的宽字符串。
- `TOStream::operator<<(QString)` 原来和 `operator<<(std::string)` 一行一行相同，只多一次 `toStdString()`，现在就是这样转发。`TIStream::operator>>(QString &)` 原来和 `operator>>(std::string &)` 读同样的字节，区别只在每个字节怎样加进 QString。我先以为那是 Latin-1，前后对照证明不是：`QString::append(char)` 走的是 `QChar` 的整数构造函数，0x80 以上的字节变成 0xFF00 加该字节（`\xC3` 读回成 U+FFC3）。新代码照这个做，记为已知问题第 28 条：非 ASCII 的 QString 存进流读不回来。

`tstream.h`、`timagecache.h` 原来用 `#ifndef TNZCORE_LIGHT` 包着 Qt 的部分，这个宏没有人定义，一并去掉。去掉包含之后本机有 3 个文件原来是经这几个头拿到 Qt 类的：`psd.cpp`（QString、QStringList）、`tdoublekeyframe.cpp`、`tvectorimage.h`（`QSet`），补了包含；`tvectorimage.h` 本来就在接口里用 `QSet`，是第 7 步要处理的泄漏者。

**进入无 Qt 构建的。** 按包含树，核心库里碰到 Qt 的编译单元从第 3 步之后的 503 降到 481（toonzlib 从 178 降到 164，tnzbase 从 43 降到 39，tnzcore 降到 78）；tnzcore 里 `traster.cpp`、`trasterimage.cpp`、trop 的大部分、`tsound_io.cpp`、`tmeshimage.cpp` 都不再碰 Qt。但链接闭合的只有 `tsound_io.cpp` 和 `tdata.cpp`，`TNZCORE_NOQT_SOURCES` 从 20 个变成 22 个：`traster.cpp` 要 `TBigMemoryManager`（`tbigmemorymanager.cpp`，经 `tsystem.h` 碰到 Qt，第 6 步），trop 要 `TImageCache`（`timagecache.cpp` 用 `QThreadStorage`，第 9 步），`TIStream` 的实现 `tstream.cpp` 也经 `tsystem.h` 碰到 Qt（第 6 步）。所以栅格要到第 6 步之后、栅格运算要到第 9 步之后才能进无 Qt 构建；迁移表的顺序不用改，但这两步之后无 Qt 构建会一下子大很多。

**新测试。** `test_tsound_io.cpp`（3 个，不需要 Qt）：注册、按序列出、未知类型抛异常。`test_tstream.cpp` 加了一个，固化 QString 写成 UTF-8、读回按带符号字节的行为。

**前后对照。** 这一步的头没有改任何类的布局，符号也都还在，所以同一个对照程序（`toonz/build-phase1/ab/phase2/qtadapters/`，不进版本库）可以原样分别链接改动前（Phase 2 之前的应用包里的 dylib）和改动后的 tnzcore：用 QString 写 2,016 个字符串（含引号、反斜杠、NUL、换行、Latin-1、CJK、表情符号和随机串）再读回，并列出四个注册表、查两个未注册的类型。写出的文件逐字节相同，读回的每个 QString 逐码元相同，注册表的列表和查找结果相同。正是这个对照查出了上面那个 0xFF00 的问题，第一版实现在这里有 1,394 行不同。

**结果（x86_64 macOS）。**

- 默认构建的编译命令：已有的编译单元一个都没变，多了三个 `_qt.cpp` 和 `test_tsound_io.cpp`。
- 全部测试：459 个通过。
- golden 266 帧、28 个场景单线程和 8 线程的 554 帧、OpenGL 退路单线程 277 帧，都与 Phase 2 之前的构建同一天渲的逐字节相同。
- 无 Qt 构建：三道检查通过，137 个测试通过，iPad 模拟器里 49 个通过。

**结果（Linux 虚拟机）。** 又是那一类问题：这一步之后不再包含任何 Qt 头的编译单元，在 Linux 上失去了 Qt 头间接带来的 `<cstring>`。按 8.3 节的经验先把这批文件挑出来查了一遍（`traster.cpp`、`trop.cpp`、`EraseContour.cpp`），其余的由虚拟机的构建逐轮查出（`tfx.h`、`STPic.h`、toonzqt 的 `plugin_tile_interface.cpp`：它们是头文件，或者经头文件拿到的，单看编译单元列表查不到），一共 6 个文件补了 `#include <cstring>`。之后：全部目标编译通过；433 个测试里 432 个通过，失败的仍是 `golden_fx_sweep_font_a`；GL 画布 32 个、无 Qt 构建 137 个通过。

### 8.6 第 6a 步实际做成的样子（2026-11-18）

**代码。** `TFileStatus` 不再包着 `QFileInfo`：构造时问一次系统，存下存在与否、是不是文件夹、是不是链接、大小和权限。权限是核心自己的 `TFileStatus::Permission` 标志（数值与 `QFileDevice::Permission` 相同），`getPermissions()` 返回 `int`；用到它的只有头里内联的 `isWritable`、`isReadable`，一起改了，头外没有调用点。给出 Qt 类型的五个成员（三个 `QDateTime` 时间、属主和属组的 `QString`）照第 6 节补充的做法在头里声明、定义在新文件 `tsystem_qt.cpp`，调用时现场构造 `QFileInfo` 去问，与原来一样（原来的 `QFileInfo` 也是第一次问时才取时间）。`readDirectory_DirItems` 多了填 `std::vector<std::wstring>` 的版本，`QStringList` 版本转调它；`getUniqueFile` 的默认参数 `QString field = ""` 拆成两个重载。`tsystem.h` 不再包含 `<QDateTime>`、`<QFileInfo>`，`#ifndef TNZCORE_LIGHT` 一并去掉（没有人定义这个宏）。`tsystem.h` 里原来声明了一个 `operator<<(std::ostream &, const QDateTime &)`，前后都没有定义，原样留着。

**用的是 POSIX 调用，不是 `std::filesystem`。** 第 10 节的决定写的是"换成 `std::filesystem`、`std::chrono`"。做的时候发现 `std::filesystem` 表达不了 Qt 的几条规则，要逐字节相同只能直接调系统：它没有 `access(2)`（Qt 的"当前用户可读写执行"三个位来自它），没有 `readdir` 的 `d_type`（下面第二条），`copy_file` 不会用 `clonefile(2)`，`rename` 会覆盖已有文件，也取不到 Apple 的隐藏标志和替身。所以非 Windows 的实现用的是 `lstat`/`stat`/`access`/`opendir`/`readdir`/`mkdir`/`rmdir`/`unlink`/`rename` 加上 Apple 的 CoreFoundation。文件时间也还是经 `QFileInfo` 给 `QDateTime`：核心里还没有不带 Qt 的调用者，等第一个出现（大概是第 8 步或 toonzlib 的某一步）时再加 `std::chrono` 的版本。这两处与决定的字面不同，已报告主会话。

逐条照 Qt 5.15 做的规则（`tests/core/test_tsystem_qt.cpp` 一条条对照过）：

- **路径的字节。** Qt 交给系统的是 `QFile::encodeName`，读回来经 `QFile::decodeName`。在 Apple 平台上前者先分解成 NFD 再转 UTF-8，后者解 UTF-8 后合成 NFC（用本机的 Qt 5.15.19 验证过：`café` 写成 `cafe` 加 U+0301）。所以新建文件、文件夹的名字在磁盘上是 NFD，列目录读回的名字是 NFC，新代码照做，用 CoreFoundation 做规范化（纯 ASCII 的名字直接跳过）。路径里有 NUL 时 Qt 拒绝，新代码同样。Linux 上是 UTF-8 本身。
- **列目录。** 照 `QDirIterator` 的 `matchesFilters`：先看 `.`、`..`，再看隐藏，再排除"系统文件"（既不是文件也不是文件夹也不是链接的，和断了的链接），再看文件夹、文件、可读。条目的类型先取 `readdir` 给的 `d_type`（Qt 的 `fillFromDirEnt`），不问 `stat`；但在 Apple 平台上判断隐藏要问 `stat`（隐藏标志在 `st_flags` 里），问不到时（文件夹可读不可进）Qt 把 `d_type` 给的类型也忘了，这个条目就不算文件，被排除。只有过滤器带 `QDir::Hidden` 时才看得到这样的条目，差分测试正是在这里第一次不同。Apple 以外，名字不是合法 UTF-8 的条目 Qt 直接跳过（`QFileSystemIterator` 用本地编码解不出来的不要），新代码同样（Linux 虚拟机里的差分测试查出来的）。隐藏：名字以点开头，或在 Apple 平台上 `kCFURLIsHiddenKey` 为真（`chflags hidden`）。链接：符号链接，或在 Apple 平台上 Finder 替身（`kCFURLIsAliasFileKey`）。
- **排序。** `QDir::Name | QDir::IgnoreCase`（`entryInfoList()` 的默认）是两个名字各自 `QString::toLower` 之后按 UTF-16 码元比较，`QDir::Name | QDir::LocaleAware`（`readDirectory_DirItems`）是 `QString::localeAwareCompare`，也就是帧字母的顺序（第 4 步的 `TFrameId::compareLetters`，Linux 的 Qt 构建里仍然问 Qt）。Qt 用 `std::sort` 排 `readdir` 顺序的条目，新代码同样，所以比较相等的条目先后也一样。只有 `readDirectoryTree` 的结果依赖这个顺序（文件夹按它入列）；其余的列表最后都进了 `CaselessFilepathLess` 的 set。
- **`QFile::copy`。** 目标存在就失败；在 Apple 平台上先试 `clonefile(2)`，成功就结束：副本保留源文件的修改时间，源是文件夹时整个文件夹被克隆（`TSystem::copyFile` 拿文件夹当源也"成功"，差分测试里有这一条）；不成功才打开源文件（文件夹打不开）、在目标的文件夹里建 `qt_temp.XXXXXX`、4096 字节一块地复制、核对长度、不覆盖地改名过去，最后把源文件的权限（含"当前用户"的三个位，它们落到属主位上）设给副本。
- **`QFile::rename`。** 源不存在、源与目标同名时失败；"存在"用的是 `QFile` 的成员 `exists()`，它把断了的符号链接也算存在（静态的 `QFile::exists` 不算），所以断了的链接可以改名（Linux 虚拟机里查出来的：本机的那条断链接在前面的操作里已经被覆盖了，差分测试因此另加了一条只被改名的）；目标存在时，只有它与源是同一个文件（设备号和 inode 相同）、两个名字按 Qt 的大小写折叠相同时才改名，这一条要 Qt 的简单大小写折叠表，从 Qt 生成了一份（`common/tcore/tcasefoldtable.inc`，1,414 项，`tests/core/legacy/gen_casefold_table.cpp`），新函数 `equalsIgnoringCaseAsQString`；在 Linux 上这种改名照 Qt 经一个临时名分两步。其余情况先不覆盖地改名（Apple 的 `renameatx_np(RENAME_EXCL)`、Linux 的 `renameat2(RENAME_NOREPLACE)`，不支持时 `link` 再 `unlink`，再不行才 `rename`），跨设备时对普通文件逐块复制再删源。
- **其余。** `mkDir` 照 `QDir::mkpath` 逐级建、权限 0777，再把新建的每一级 `chmod` 成 0777，路径里有 `+` 抛异常；`rmDir` 照旧删的是 `getName()`（没有扩展名的名字）那个文件夹，父路径为空时是当前文件夹下的；`rmDirTree` 子项的路径照 `QFileInfo::absoluteFilePath` 先变成绝对路径并 `cleanPath`；`getDisks` 返回 `/`；`doesExistFileOrLevel` 的 psd 分支原来按 QString 的下标切，现在在宽字符串里按同样的字符切。
- **Windows** 不变：原来的 Qt 实现整段搬进 `tsystem_qt.cpp` 的 `#ifdef _WIN32`，`TFileStatus` 在那里仍由 `QFileInfo` 填，只是同样去掉了提前退出。本机编译不到。

另外：`TSystemException::getMessage` 从 `tsystempd.cpp` 挪进 `tsystem.cpp`（它不用 Qt，异常类的虚表要它）；`moveFileOrLevelToRecycleBin` 和 `_throw` 挪进 `tsystempd.cpp`，和它们调用的、还在用 Qt 的 `moveFileToRecycleBin` 放在一起；`hasMainLoop` 的 `qFatal`/`qWarning` 换成 `fprintf(stderr, ...)`（Debug 下 `abort()`），与第 4 步同类。去掉包含后，本机有 8 个文件原来经 `tsystem.h` 拿到 Qt 的类，补了包含：`tlogger.cpp`（QTime）、`tsystempd.cpp`（QDateTime、QDebug、QFileInfo）、`permissionsmanager.cpp`、`preferences.cpp`、`camerasettingswidget.cpp`、`infoviewer.cpp`、`audiorecordingpopup.h`、`.cpp`。

**进入无 Qt 构建的。** `tsystem.cpp`，`TNZCORE_NOQT_SOURCES` 从 22 个变成 23 个。它在无 Qt 构建里只有文件系统那一半：`getBinDir`、`getUserName` 这些还在 `tsystem_qt.cpp`（6c），`moveFileToRecycleBin` 在 `tsystempd.cpp`。`tbigmemorymanager.cpp`、`tstream.cpp` 还要等 6b、6c（`tsystempd.cpp`、`tenv`）。

**新测试。**

- `test_tsystem.cpp`（4 个，两个构建都有，也在 iPad 模拟器里跑）：存在的文件、文件夹、不存在的路径的 `TFileStatus`，以及建、列、复制、改名、删除、`doesExistFileOrLevel`。整个测试程序不建 `QCoreApplication`，所以它同时就是决定要的那个测试：没有应用对象时 `TFileStatus` 报告真实状态，无 Qt 构建以后也守着这一条。
- `test_tsystem_qt.cpp`（4 个，只在 Qt 构建的非 Windows 平台上）：旧代码原样留在 `tests/core/legacy/legacy_tsystem.*`（改名 `LegacyTSystem`、`LegacyTFileStatus`），测试先建一个 `QCoreApplication`（旧的 `TFileStatus` 没有它就什么都看不见）。一棵树里放了各种条目：普通文件、各种权限、读不了的文件和文件夹、可读不可进的文件夹、点开头的和带隐藏标志的文件与文件夹、指向文件和文件夹的符号链接、断了的链接、Finder 替身、fifo、NFC 和 NFD 的名字、`Ω`（U+2126，NFC 会变成 U+03A9）、`ſ`、`ß`、`İ`、合字、表情符号，以及两个各放一两百个名字的文件夹（排序用）。对树里的每个条目和若干别的写法（相对路径、`./`、`//`、末尾斜杠、`..`）问 `TFileStatus` 的全部成员和全部列目录函数的八种参数组合，新旧的输出（1.5 万行）必须逐行相同；再在两份一样的树上各跑 66 个操作（建、删、整树删、复制文件夹、各种复制和改名、替换、隐藏、关卡的复制改名删除隐藏），每个操作的结果或异常消息，和操作完以后整棵树（名字的字节、类型、权限、隐藏标志、内容、链接目标、修改时间是否保留）必须相同。第四个测试先断言没有 `QCoreApplication`，然后证明旧的 `TFileStatus` 说文件和文件夹都不存在、新的说存在。
- `test_tstring_qt.cpp` 加了一个：`equalsIgnoringCaseAsQString` 与 `QString::compare(..., Qt::CaseInsensitive)` 对照，每个码位与它的折叠、小写、大写和下一个码位配对，单独和夹在名字里各比一次（400 多万对）。

**`QCoreApplication` 之前的调用（决定要求列的）。** 用 lldb 在 macOS 的 6 个程序上断住 `TFileStatus` 的构造、`EnvGlobals` 的构造、`VariableSet` 的读写，一直跑到 `QApplication`/`QCoreApplication` 的构造：

- `OpenToonz`、`tcomposer`、`tcleanup`、`tfarmserver`、`tfarmcontroller`：一次都没有。`EnvGlobals` 是在 `TEnv::setRootVarName` 里第一次用到时才建的，这几个程序都在建好应用对象之后才调它；静态初始化里的 `TEnv::IntVar` 之类只登记变量，不建 `EnvGlobals`、不读写文件。tcomposer 在应用对象之前调的 `TEnv::getSystemPathMap()` 只返回一张静态表，不碰文件系统。所以对这些程序，两次 `setWorkingDirectory` 都在应用对象之后，6a 前后结果相同。两次之间确实有代码读第一次的结果：`EnvGlobals` 的构造函数在第一次之后接着 `init()` → `updateEnvFile()`，用 `m_isPortable` 和工作目录推出 env 文件的路径；第二次（`setApplicationFileName`）不重算，要到 `VariableSet::load` 才重算（非 Windows；Windows 不重算）。这是改动前就有的顺序，6a 没有动它。
- `tconverter`：在 macOS 和 Windows 上它**根本不建应用对象**（`main` 里只有 Linux 和其他 Unix 的分支建）。所以 6a 之前，在这两个平台上 tconverter 整个运行期间 `TFileStatus` 都说"不存在"：用 Phase 2 之前的应用包实测，`tconverter vec_circle.pli vec.tif` 和 `tconverter card_back..png card.tif` 都报"level doesn't exist"退出，什么都转不了（上游 `4600efb66` 之后一直如此）。6a 之后两个都转出来了（8 帧和 1 帧）。便携模式的判断在 tconverter 里因此也从"永远不是"变成了按 `portablestuff` 的真实情况。这不是"更早地正确"，是"从不能用到能用"，发布说明要写。转起来以后又碰到一个原来走不到的旧 bug：给矢量关卡加 `-w` 会段错误（已知问题第 29 条）。

**目录列表顺序的审计。** `readDirectory_DirItems` 的调用方（`filebrowser.cpp`、`filebrowsermodel.cpp`、`scenebrowser.cpp`、`startuppopup.cpp`、`projectpopup.cpp`）都只是把文件夹名显示在界面上：下拉框另存一份平行的路径表，行按名字找回，没有任何结果被写进文件或参与场景加载。序列帧的枚举、关卡扫描、调色板和库目录的浏览走的是 `readDirectory`，结果都先进了 `CaselessFilepathLess` 的 set 或以 `TFrameId` 为键的 map，与列表顺序无关。所以照决定不加显式排序。在 Apple 平台上顺序与 Qt 逐一相同（差分测试里的两个大文件夹）；Linux 的 Qt 构建里 `LocaleAware` 仍然问 Qt，也相同，无 Qt 构建里用 `wcscoll`（Q9 接受的差异）。

**人工验收清单**（自动测试覆盖不到应用自己的启动路径；留给用户群试用，2026-12-14 起不再是所有者的待办，第 10 节）：

1. 便携模式：macOS 上 `portablestuff` 放在 `OpenToonz.app` 旁边、放在 `OpenToonz.app` 里面，各启动一次，确认用的是它（偏好设置里的路径、新存的场景落在哪）；Linux 的 AppImage 旁边放 `portablestuff`。
2. 首次运行：Linux 上没有 `~/.config/OpenToonz` 时启动，确认从 `share/opentoonz/stuff` 复制出了 stuff、写了 `SystemVar.ini`；macOS 上照常用安装的 stuff。
3. stuff 目录缺失：`SystemVar.ini` 指向一个不存在的文件夹时启动，确认还是原来的报错对话框（macOS）或重新复制（Linux）。
4. 文件浏览器：带隐藏文件、Finder 替身、符号链接、中文和带重音的名字（NFD 的，如从 Finder 新建的）的文件夹，列表与 6a 之前的应用包一样；复制、改名（含只改大小写）、删除、新建文件夹、移到废纸篓都照常。
5. 存场景到一个还不存在的文件夹（会 `mkDir`）。
6. tconverter（macOS）：转一个 pli 和一个 png 序列，确认能转；这是 6a 改变的行为。

下面几条是 8c 并进来的（viewer 和工具经 OpenGL 画的东西，自动测试只覆盖到 tcomposer 和离线渲染）。比的是 8b 的应用包。每个程序从终端启动，标准错误上不应出现 `NextToonz: … TGLView::install() …` 那一行：

7. viewer：打开一个场景，它的矢量关卡用到各类样式：纯色、带点划线的中心线、栅格和矢量图案笔刷、矢量笔刷、colorfx 的描边（含 Sketch、FlowLine、凹凸 `TNormal2`）和区域（含点阴影、两种条纹、棋盘、渐变）。在相机视图、摄影台视图、3D 视图里看，打开和关闭"透明度检查""填色检查"各一次。
8. 图标：样式编辑器和调色板里这些样式的图标、关卡条和 xsheet 的缩略图、存场景时生成的场景图标。
9. 工具里画中心线（`drawStrokeCenterline`）的地方：几何工具旋转时的预览、弯曲工具，以及填充工具、矢量橡皮擦、栅格胶带工具选中的第一条笔画。
10. tnzext 的 GL：Plastic 骨骼和网格的显示与变形。
11. tcleanup 清理一个场景并存下，场景图标照常；tconverter 转一个 pli（与 6a 那条一起做）。
12. 声音（第 13e 步，声音输出成了应用装上的服务）：应用里播放带声音列的场景、在 xsheet 上拖动听音、flipbook 带声音播放；macOS、Linux 上是 Qt Multimedia，Windows 上是 WinMM。

下面几条是第 15 步（`Preferences` 换成注入的键值存储、不再是 QObject）加的。自动测试钉住了 preferences.ini 的读写和回调，应用自己的界面只能人工看：

13. 偏好设置对话框：每一页翻一遍，控件显示的值与改动前的应用包相同；改几项（一个复选框、一个下拉框、一个数字框、一个颜色、图标尺寸、界面字体），关掉重开应用，值还在；`preferences.ini` 里只有改了的几行变了。
14. 自动保存（第 15d 步，信号改由 `PreferencesSignals` 发）：在偏好设置和启动对话框里分别开、关自动保存，改间隔（比如 1 分钟），确认到时间会存，关掉后不再存。
15. 填充工具和栅格橡皮擦的"只在保存框内"（同上）：在工具选项里切换，偏好设置里的复选框跟着变；反过来在偏好设置里切换，工具选项跟着变。
16. 关卡格式（第 15c 步）：在偏好设置的"关卡设置（按文件格式）"里加一个格式（名字带中文、模式比如 `.*_v[0-9]+\.tif`），读一个匹配的关卡，确认用了它的选项；删掉它；颜色校正的 LUT 路径设一次、清空一次。

下面几条是第 16 步（9 个 Handle、`PaletteController`、撤销都拆成核心类和 Qt 类，信号改由 Qt 类转发）加的。界面里约 530 处连接没有改，但每一个信号都改从核心的回调转发，下面几条覆盖面广，比的是改动前的应用包：

17. 切换：在 xsheet 上点不同的帧、列、关卡（单元格），时间轴上拖动，确认 viewer、关卡条、函数编辑器、特效设置、样式编辑器、调色板都跟着变；从关卡编辑切回场景编辑（帧类型），再切回去。
18. 场景：新建、打开、存场景，标题栏的"*"（脏标记）照旧出现和消失；打开另一个场景时（旧场景 3 秒后才删）连续快速切换几次，不崩。
19. 调色板：在样式编辑器里改颜色（拖动和松开各看一次）、新建样式、改名、锁定调色板，关卡调色板和样式编辑器两边同步；切到清理调色板（cleanup）再切回；吸管拾取颜色（"被动拾取"）。
20. 撤销、重做和历史面板：做几步不同的操作（画线、改颜色、加列、改关卡设置），历史面板里的文字和改动前逐条相同（中文、日文界面各看一次），撤销、重做、点历史面板跳转；开着历史面板做操作，它即时更新；有改动时场景标题出现"*"（`somethingChanged`）。
21. 播放和拖动：播放、停止、在 xsheet 上拖动听音（有声音列的场景）、flipbook 播放；特效节点双击打开特效设置；舞台对象（相机、钉）的切换和拖动；洋葱皮的开关。

下面几条是第 17 步（toonzlib 的模型类去 QObject，对话框、光标、进度改成核心的回调，方向和声音列）加的（8.77 到 8.84 节）。比的是第 17 步开始前的应用包。

22. 矢量化（17c）：矢量化一段栅格关卡（中心线和轮廓各一次），进度条照常走；中途点取消，马上停下。
23. 加载关卡的警告（17c、17h）：打开一个缺帧的 pli 关卡、一个每像素多于 4 个样本的图像，看到与步前相同的消息框：标题 "File load warning"、"Image format not supported"，文字逐字相同。
24. 等待光标和进度框（17c）：调色板"载入当前调色板（按容差匹配）"时出现等待光标；打开一个 10 个关卡以上的场景时出现进度框。
25. 渲染取消（17c）：渲染一个场景到影片，中途在进度框里取消；预览（多媒体渲染）中途取消。两种都停下、程序不卡。
26. 方向（17f）：xsheet 竖排、横排（时间轴）各切一次，列的宽度、折叠的列、相机列与改动前相同；改"xsheet 布局"偏好后重启，尺寸照偏好变。
27. 声音列（17f）：有声音列的场景，两个方向都显示波形；在声音列里拖动试听有声；Windows 上播放到头以后自动停。
28. 读写锁（17d）：打开一个大场景，快速拖动时间轴、同时开着预览，没有卡死。
29. 界面文字（17e）：中文、日文界面下，撤销历史里调色板、舞台对象、特效、关键帧那几类的文字与改动前逐条相同；新建场景的单元格标记名字照旧翻译。
30. psd（17e）：导入一个图层名是日文的 psd，关卡名与改动前相同。
31. 拖帧试听（17h）：有声音列的场景，在 xsheet 或时间轴上拖动当前帧、用方向键逐帧移动，每帧听到那一帧的声音，不排队、不拖尾；停下时声音停。

下面几条是第 17.1 步（toonzlib 的 OpenGL 移到 `toonzglview`）加的（8.85 到 8.90 节）。比的是第 17.1 步开始前的应用包（`local/snapshots/2026-12-04_bd3b6e7a8_step17.1-before`）。离线渲染的 OpenGL 退路由强制 OpenGL 的 A/B 和 17.1a 钉住的哈希覆盖，交互画布只能人工看。

32. 画笔类工具的笔迹预览（17.1c，Q17.1-A 的要求）：矢量画笔、填充工具（自由形、套索两种，填充预览和笔迹两层）、矢量橡皮擦（自由形）、栅格胶带（自由形）、控制点编辑工具的套索、RGB 取色工具的自由形、栅格橡皮擦（自由形、套索）、全彩橡皮擦的套索、选择工具的自由形选择：拖动时的笔迹预览与改动前相同。
33. flipbook 和图像查看器（17.1c，`ImagePainter`）：打开一个序列，切换黑、白、棋盘背景，比较模式（左右拖动比较线），单通道显示，loadbox。
34. viewer 的 3D 视图（17.1d，`OpenGlPainter`）：打开 3D 相机视图，转动视角，阴影线和各层位置与改动前相同。
35. viewer 的相机台（17.1d，`RasterPainter` 的后端）：有 TAB 遮罩列的场景、通道按钮（只看红等）、"显示边框"、引导线（guided drawing）、墨水检查里的自动闭合缺口：显示与改动前相同。
36. Plastic（17.1d）：Plastic 网格下的关卡在 viewer 里变形显示；网格的线框、叠放顺序、刚性显示；改动网格下那张图（画一笔）以后，变形显示的贴图跟着刷新（Q17.1-E 的要求）；meshify 弹窗的预览。
37. 场景图标和打印（17.1d）：存一个含 Plastic 和遮罩的场景，看场景图标；xsheet 打印一帧。
38. 纹理样式和 MyPaint 笔刷（17.1e）：用纹理样式画矢量笔画和填区域、用 MyPaint 样式画矢量笔画，viewer 里的显示与改动前相同。
39. 强制 OpenGL 时的工具（17.1e）：以 `NEXTTOONZ_VECTOR_RASTERIZER=gl` 启动应用，在 Toonz 栅格关卡上用填充、几何、文字工具和栅格橡皮擦，在全彩关卡上用几何工具：结果与改动前相同。脚本控制台里跑一次 Rasterizer（矢量转全彩）。
40. 片头板（18c）：输出设置里勾"Add Clapperboard"，打开"Edit Clapperboard..."：加各种项（文字、项目名、场景名、三种时长、当前日期、日期时间、用户名、场景和影片的两种路径、图片），改字体、粗斜体、颜色、最大字号、区域（拖框和边）、图片的保持比例；预览与改动前相同；存场景再打开，设置都在；"导出片头板图片"得到的文件与改动前相同。
41. 渲染带片头板（18c）：同一场景分别渲染成影片（mov 或 mp4）和图片序列（png）：影片开头的片头板帧、图片序列旁边单独的片头板文件（文件名的后缀规则：以 "." 或 "_" 开头时不加分隔符），与改动前相同；日期按系统区域设置显示。
42. 帧号（18c）：偏好设置里打开场景编号（Scene Numbering），渲染一段：每帧左下角的"场景名: 帧号"与改动前相同。
43. 扫描设置（18d）：扫描弹窗打开，扫描仪名字、纸张格式、模式和 dpi 等照常；存场景再打开，扫描参数都在（参数的代码搬了文件）。
44. iPad 演示壳的 Scene（18f）：`tools/ios/run_demo.sh`，点"Scene"，三个场景都显示，滑杆换帧、Play 播放；左下角是场景名、帧号、尺寸、毫秒；双指缩放后松手按新大小重画。
45. 脚本控制台（19b、已知问题 97）：打开脚本控制台面板，敲 `print(1+2)`、读一个场景（`s = new Scene('...')`）、`s.getLevels()`，输出和错误的颜色与以前相同；跑一个 `.toonzscript` 文件（控制台的 `run(...)`，和从命令行用应用打开）。**以前卡死、现在应该能用的**：`r = new Renderer(); i = r.renderFrame(s, 0); i.save('...png')`，`r.renderScene(s)` 返回一个关卡。
46. GPU 特效（19e）：特效浏览器里 ShaderFx 一族（SunFlare、HSLBlendGPU 等）和 Flow Paint Brush 都在，能加到场景里、调参数、预览、渲染；打开含它们的旧场景，画面与改动前相同。
47. 文字特效和辉光（19f）：Text、Time Code 特效的预览和渲染与改动前相同（字体选择、对齐、边框、底色、缩放预览）；Glare 特效的光圈选方形、六边形、八边形、齿轮，粗细和填充都试一下，预览与改动前相同；存场景再打开，字体不变。
48. 内存紧张时（已知问题 99，macOS）：把偏好里的内存上限调低或同时开很多大图，翻动画面，不应出现别的帧的画面。
49. iPad 演示壳的 Fx（19h）：`tools/ios/run_demo.sh`，点 "Fx"：Blur、Particles、One fx a frame（每帧一种特效，左下角有名字）、GPU fx；滑杆换帧、Play 播放。第 3、11 帧和 GPU fx 左下角有一行 ⚠️ 说明少了哪个特效，这是预期的。

**结果（x86_64 macOS）。**

- 默认构建的编译命令：已有的编译单元一个都没变（与 Phase 2 之前比，只有第 4 步已知的 `-DNEXTTOONZ_QT_INTEROP` 和测试的 include 目录），多了 `tsystem_qt.cpp`、`legacy_tsystem.cpp` 和两个测试。
- 全部测试：469 个通过（第一次在 ctest 里并行跑时，读树的差分测试也问了根目录的 `..`，也就是公用的临时文件夹，别的测试同时在里面建删东西，结果不同；改成不问 `..` 之后通过）。
- golden 266 帧、28 个场景单线程和 8 线程的 554 帧、OpenGL 退路单线程 277 帧，都与 Phase 2 之前的构建同一天渲的逐字节相同。
- 无 Qt 构建：三道检查通过，142 个测试通过，iPad 模拟器里 54 个通过。

**结果（Linux 虚拟机）。** 照 8.3 节的经验，又有 4 个文件在 Linux 上失去了 Qt 头间接带来的 `<cstring>`（`tbigmemorymanager.cpp`、`tstream.cpp`、sound 的 `tsio_wav.cpp`、`tsio_aiff.cpp`），补了包含。差分测试在 Linux 上查出两条本机查不出的规则（上面的不可解码名字和断了的链接改名），改了之后通过；还查出测试自己的一处 `getcwd` 泄漏，也改了。最后：全部目标编译通过；442 个测试里 441 个通过，失败的仍是 `golden_fx_sweep_font_a`；GL 画布 32 个、无 Qt 构建 142 个通过。

**tcomposer 初始化 stuff 目录的前后对照（Linux 虚拟机）。** 初始化只在 Linux 上做（`TEnv::initUserStuffDir`，Windows 和 macOS 上是空的），所以在虚拟机里比。改动前用第 5 步构建的程序（同步分支前先存了一份 `bin`、`lib`），改动后用 6a 的，各自摆成安装后的样子（`<前缀>/bin/tcomposer`、`<前缀>/share/opentoonz/stuff`），在一个空的家目录里各跑四种情况：首次运行（没有 `~/.config/OpenToonz`）、第二次运行、删掉 stuff 目录留下 ini 再运行、从放着 `portablestuff` 的文件夹启动（便携模式）。每次记下整个家目录（名字、类型、权限、大小、内容的散列）、`SystemVar.ini` 的字节和渲出的帧（脚本 `toonz/build-phase1/vm/stuff_seed_6a.sh`，不进版本库）。结果：四种情况下家目录的文件树、`SystemVar.ini`、帧都逐字节相同；不同的只有 `toonzfarm/tcomposer.log` 和标准输出，它们记着输出路径（`seed_before` 比 `seed_after` 多一个字符，每帧一行）和耗时。

### 8.7 第 6b 步实际做成的样子（2026-11-18）

**接口。** 新的 `include/tkeyvaluestore.h`：抽象类 `TKeyValueStore`，现在只有字符串的读写——`contains`、`stringValue(key, 默认值)`（与 `QSettings::value(key, 默认值).toString()` 同义）、`setStringValue`、`sync`（析构时也写出）。键是 UTF-8，写法与 QSettings 一一对应：`key` 是 `[General]` 节里的键；`group/key` 是 `[group]` 节的键，group 可以嵌套成 `a/b/key`；`beginWriteArray` 写的数组是 `name/size`（长度）和从 1 起的 `name/1/key`、`name/2/key`。按类型读写（bool、int、double、颜色、尺寸、map）留给第 15 步加在这几个方法旁边，头文件的注释写明了，没有存根。

**注入。** 唯一的切换点是 `TKeyValueStore::setFactory(工厂)`：它设定 `open(路径)` 用的工厂，返回被替换的那个，传 `nullptr` 恢复内置的。内置的在 Qt 构建里是 QSettings 的实现（`tkeyvaluestore_qt.cpp`，只在 Qt 构建里编译），在无 Qt 构建里是什么都不存、什么都不写的空实现；用哪个由 `tkeyvaluestore.cpp` 编译时有没有 Qt Core（`QT_CORE_LIB`）决定，不靠静态初始化的顺序。各程序的 `main` 都没有改：`EnvGlobals` 在 `TEnv::setRootVarName` 里第一次用到时就要读 `SystemVar.ini`，比任何注入都早。

**桌面实现。** 每次 `open` 新建一个 `QSettings(路径, IniFormat)`，与原来每次读都新建一个相同；读是 `value(键, 默认值).toString()`，写是 `setValue(键, QString)`，`sync` 就是 `QSettings::sync`。默认值是空串时，键不存在的结果与原来的 `value(键).toString()` 一样是空串。

**`tenv` 的改动只有两处**：`EnvGlobals::getSystemVarPath` 读、`writeRootVar` 写（Linux 首次运行时记下 stuff 目录）。路径原来直接是 `getSystemVarFile()` 的 QString，现在先变成 `TFilePath` 再交给存储，存储里再变回 QString；下面的测试比较的正是这两种走法。`tenv.cpp` 不再包含 `<QSettings>`，其余的 Qt 照决定留给 6c。

**一个保留下来的老行为。** 手写进 `SystemVar.ini` 的、没有加引号又带逗号的值，QSettings 读成字符串列表，`toString()` 给空串，所以那样的路径读出来是空的（QSettings 自己写带逗号的值时会加引号，读得回来）。新旧都是这样，测试里有。

**进入无 Qt 构建的。** `tkeyvaluestore.cpp`，`TNZCORE_NOQT_SOURCES` 从 23 个变成 24 个。

**新测试。**

- `test_tkeyvaluestore.cpp`（两个构建都有，也在 iPad 模拟器里跑）：注入的工厂就是 `open` 用的；`setFactory` 返回被替换的；`nullptr` 恢复内置的；无 Qt 构建里内置的是空实现。
- `test_tkeyvaluestore_qt.cpp`（Qt 构建）：读——4 份手写的 ini（逗号、带逗号的引号串、反斜杠、`\x` 转义、`%25`、非 ASCII、前后空格、`@String`、分节、嵌套 group、数组、BOM、CRLF、空文件）和 8 份 QSettings 自己写的，每份问 27 个键，旧代码（`value(key).toString()` 再进 `TFilePath`）和存储取到的值逐字相同；写——5 种起始文件（含不存在）乘 8 个值乘 4 个键，用旧代码和用存储各写一份，160 对文件逐字节相同；`tenv`——注入一个内存实现后，`TEnv::getSystemVarStringValue`、`getSystemVarPathValue` 从它读，打开的是 `SystemVar.ini`；在 Linux 上 `TEnv::initUserStuffDir` 把 stuff 目录的根写进它，磁盘上不出现 `SystemVar.ini`。

**结果（x86_64 macOS）。**

- 默认构建的编译命令：已有的编译单元一个都没变，多了两个存储文件和两个测试。
- 全部测试：473 个通过。
- golden、28 个场景单线程和 8 线程的帧、OpenGL 退路单线程的帧：golden 266 帧、554 帧、277 帧都与 Phase 2 之前的构建同一天渲的逐字节相同。
- 无 Qt 构建：三道检查通过，144 个测试通过，iPad 模拟器里 56 个通过。

**结果（Linux 虚拟机）。** 全部目标编译通过（这一步没有新的 `<cstring>` 问题）；447 个测试里 446 个通过，失败的仍是 `golden_fx_sweep_font_a`，新测试里注入内存实现的那个在 Linux 上把写的那条路也走到了；GL 画布 32 个、无 Qt 构建 144 个通过。

**`SystemVar.ini` 的前后对照（Linux 虚拟机）。** 用 6a 的脚本（`toonz/build-phase1/vm/stuff_seed_6a.sh`），改动前仍是第 5 步的程序：首次运行、第二次运行、删掉 stuff 之后再运行这三种情况写出的 `SystemVar.ini` 与改动前逐字节相同；家目录的文件树、便携模式下的 `portablestuff`、渲出的帧也相同，不同的仍只有记着输出路径和耗时的日志与标准输出。

### 8.8 第 6c 步实际做成的样子（2026-11-18）

**内部头 `common/tsystem/tsystem_qtsemantics.h`。** 6a 在 `tsystem.cpp` 里照 Qt 写的辅助函数原来在匿名命名空间里，现在放进命名空间 `TSystemQtSemantics`，其中 `tenv.cpp` 要用的经这个头暴露。头在 `common/tsystem/` 里，不在 `include/`，注释写明照 Qt 5.15 的语义、不是公共接口。新加的有：

- `cleanPath`：照 `qt_normalizePathSegments` 逐行移植。一个 `..` 退不上去时 Qt 会留着（`/..` 还是 `/..`），6a 那个简化版把它丢了，这次的对照查了出来；`rmDirTree` 用的 `absoluteFilePath` 也换成了它。
- `absoluteFilePath`：照 `QFileSystemEngine::absoluteName`。已经干净的绝对路径原样返回；否则把当前文件夹和路径按字节拼起来，解码（Apple 上因此变成 NFC），清理，保留末尾的斜杠。`absolutePath` 是它的上一级。
- `canonicalFilePath`：照 `canonicalName`。根原样返回；Apple 上先确认存在；`realpath` 成功就解码再清理；不存在给空串；别的失败给路径本身。
- `currentPath`（`getcwd` 解码）、`homePath`（`$HOME`，空时是根，再清理）、`tempPath`。`tempPath` 先取 `$TMPDIR`，没有时在 Apple 上取 `confstr(_CS_DARWIN_USER_TEMP_DIR)`，也就是 `NSTemporaryDirectory` 给的那个，再没有就用 `/tmp/`；最后像 Qt 那样清理并取规范路径，所以 macOS 上 `TMPDIR=/tmp/` 给的是 `/private/tmp`。
- `applicationFilePath`、`applicationDirPath`：Apple 上是主 bundle 的可执行文件（`CFBundleCopyExecutableURL`），存在时取规范路径；Linux 上是 `/proc/<pid>/exe` 的规范路径，与 Qt 相同。Qt 在这些都失败时还会按 `argv[0]` 和 `PATH` 去找，核心拿不到 `argv`，没有这一步。照决定，没有 `QCoreApplication` 时也给真实路径。
- `toLatin1`、`environmentVariable`（`QString::fromLocal8Bit(qgetenv(...))`）、`mkpath`、`rename`（`QDir().rename` 就是两个 `QFile::rename`）、`removeRecursively`（照 Qt：先列出包括隐藏和系统条目在内的全部，指向文件夹的链接当文件删，删不掉而没有写权限时先加写权限再删一次，全部成功才删文件夹本身）、`copyDirTree`（就是 `tenv` 原来的 `copyDirOrFail`）。列目录多了 `QDir::System` 过滤器，条目多了 `isSymLink`。

在 Windows 上，`tenv.cpp` 要的那几个由 `tsystem_qt.cpp` 用 Qt 本身实现。没有应用对象时，可执行文件的路径改用 `GetModuleFileNameW`，这一段本机编译不到。

**`TSystem`。** 新的 `getHostNameW`（Linux 上是 `uname` 的 nodename，其他是 `gethostname`，与 `QSysInfo::machineHostName` 相同）、`getUserNameW`（按环境变量的顺序找第一个非空的 `USER=`，否则是 `none`）、`getUniqueFileW`（临时文件夹、一个反斜杠、field、32 个小写十六进制的 v4 UUID，随机数来自 `std::random_device`）。`getTempDir`、`getBinDir`、`sleep`（`std::this_thread::sleep_for`）、`getProcessorCount`（Apple 上 `sysctl(HW_NCPU)`，Linux 上 `sched_getaffinity`，与 `QThread::idealThreadCount` 相同）改成平台调用。返回 QString 的 `getHostName`、`getUserName`、`getUniqueFile(QString)` 留在 `tsystem_qt.cpp` 当包装，调用点一个都没改；`getSystemValue`（Windows 注册表）和 `isDLLBlackListed` 原样留在那里，`tenv` 的 Windows 分支改调新的 `getSystemValueUtf8`。Windows 上这些仍是原来的 Qt 代码。

`showDocument` 成了注入的服务：唯一的切换点是 `TSystem::setShowDocumentService`，用法与 6b 的存储一样。Qt 构建内置的是原来的代码（`QDesktopServices`，Windows 上是 `ShellExecute`），无 Qt 构建内置的不打开任何东西、返回 false。

**`tenv.cpp`** 不再包含 Qt 的头，只有 Haiku 分支还在 `#ifdef HAIKU` 里用 `QStandardPaths`，所以无 Qt 构建不支持 Haiku。`SystemVar.ini` 的位置改成宽字符串拼接。工作目录照旧先转 Latin-1：那是一个缺陷，记为已知问题第 31 条，原样保留。便携检查和首次运行都改用上面的辅助函数，`tfilepath_io.cpp` 打开文件用的 UTF-8 也去掉了 QString。

**行为的变化（照决定）。** 只在没有应用对象的时候：可执行文件旁边的那一处便携检查以前因为路径是空的所以从来不看，现在会看。实测只影响 macOS 和 Windows 上的 tconverter，发布说明的 tconverter 条目要写上。macOS 上 tconverter 转 pli 和 png 序列的结果与 6a 之后逐字节相同。核心里另外还有两处直接问 `QCoreApplication::applicationDirPath`：`tcodec.cpp`（找 LZO 的辅助程序）和 toonzlib 的 `thirdparty.cpp`（找 ffmpeg）。它们属于第 13 步，tconverter 运行时仍会打两行 Qt 的警告。

**进入无 Qt 构建的。** `tenv.cpp`、`tfilepath_io.cpp`，`TNZCORE_NOQT_SOURCES` 从 24 个变成 26 个，不需要别的改动就链接通了。

**新测试。**

- `test_tsystem_qt.cpp` 加了 6 个（Qt 构建）：
  - 进程信息与 Qt 逐字相同：可执行文件的路径和文件夹、`getBinDir`、主机名、用户名（`USER` 为普通值、空、非 ASCII、带 `=`、未设）、临时文件夹（8 种 `TMPDIR`：带末尾斜杠、带 `//` 和 `..`、带 `.`、相对路径、根、NFD、空、未设）、家目录（6 种 `HOME`）、环境变量、当前文件夹（含 NFD 和中文名的文件夹、经链接进入）及其 Latin-1、处理器数；`getUniqueFile` 只比格式。
  - `cleanPath` 与 `QDir::cleanPath` 对照：由 `a`、`/`、`.` 组成的长度 7 以内的全部字符串（3,279 个），外加几个特例。
  - 树里每条路径的 `absoluteFilePath`、`absolutePath`、`canonicalFilePath` 与 `QFileInfo` 对照。
  - 启动形态：新的小程序 `nexttoonz_appinfo_probe` 在应用对象建立前后各报一次核心和 Qt 的可执行文件路径。测试用 8 种方式启动它：绝对路径、相对路径、经 `PATH`、经符号链接（绝对、相对）、拷进一个名字带非 ASCII 的 `.app` 包里（绝对、相对），以及经指向包内的符号链接。每一种里核心的结果在应用对象前后都与 Qt 逐字相同。
  - `removeRecursively` 与 `QDir::removeRecursively`：在两份一样的树上比（嵌套文件夹、隐藏条目、只读文件、只读文件夹、指向树外文件夹和文件的链接、NFD 名字；另一组加断链接、读不了的文件夹和 fifo），比返回值和留下的整棵树，链接指向的树外文件夹必须还在。
  - 首次运行的复制与 `tenv` 原来的 `copyDirOrFail`（照抄进测试）：新复制、复制进已有的文件夹、复制到还不存在的多级文件夹，再接 `rename` 和 `mkpath`，比返回值和整棵树。树里放了一个按名字排在最后的断链接，所以第一次复制在最后一项失败。这里不放 fifo：`QFile::copy` 遇到它会一直等，新旧都一样。
- `test_tsystem.cpp` 加了 2 个（两个构建都有，也在 iPad 模拟器里跑）：不带 Qt 时这些函数照样给出合理的值；`showDocument` 走注入的服务，`nullptr` 恢复内置的那个，无 Qt 构建里内置的那个返回 false。
- `test_tkeyvaluestore.cpp` 加了 1 个（两个构建都有）：`TEnv` 经注入的存储读系统变量。它在无 Qt 构建和 iPad 模拟器里跑，证明 `tenv` 不带 Qt 能用。

**结果（x86_64 macOS）。**

- 默认构建的编译命令：库和程序的编译单元一个都没变；核心测试的编译单元多了一个宏（探测程序的路径）；多了探测程序本身。
- 全部测试：482 个通过。
- golden、单线程和 8 线程的帧、OpenGL 退路单线程的帧：554 帧和 277 帧都与 Phase 2 之前的构建同一天渲的逐字节相同，golden 也通过。
- 无 Qt 构建：三道检查通过，147 个测试通过，iPad 模拟器里 59 个通过。

**结果（Linux 虚拟机）。** 全部目标编译通过，没有新的 `<cstring>` 问题；456 个测试里 455 个通过，失败的仍是 `golden_fx_sweep_font_a`。差分测试在 Linux 上也全部通过，包括 5 种启动形态（`/proc/self/exe`）和 `removeRecursively`、复制的对照。GL 画布 32 个、无 Qt 构建 147 个通过。

**首次运行的四种情形（Linux 虚拟机）。** 用 6a 的脚本，改动前仍是第 5 步的程序。首次运行、第二次运行、删掉 stuff 之后、便携模式四种情形下，`SystemVar.ini`、家目录的文件树、`portablestuff`、渲出的帧都与改动前逐字节相同；不同的仍只有记着输出路径和耗时的日志与标准输出。

### 8.9 第 7 步实际做成的样子（2026-11-18）

**`include/ttranslatabletext.h`。**
- `TTranslatableText` 只有决定里的三项：上下文、UTF-8 的源文本、是否翻译。
- 要翻译的文字一律写成 `TTranslatableText("类名", QT_TRANSLATE_NOOP("类名", "文本"))`，没有另定宏；不翻译的写成 `TTranslatableText::untranslated(...)`。
- 头里在没有 Qt 时定义 `QT_TRANSLATE_NOOP(scope, x)`，定义与 Qt 的逐字相同，两者都出现也不会冲突。
- 窄的翻译服务：`translateForData` 和唯一的切换点 `setDataTranslator`，做法与 6b、6c 相同。头注释写明它只给"核心把译文存进数据"的地方用。Qt 构建内置的是 `QCoreApplication::translate`（`ttranslatabletext_qt.cpp`），无 Qt 构建内置的是原样返回。
- 不翻译的文字不经过翻译服务。

**样式。**
- `TColorStyle` 多了三个虚函数 `getDescriptionText`、`getParamNameText`、`getParamRangeText`。原来的 `getDescription`、`getParamNames`、`getParamRange(int, QStringList &)` 改成非虚的 Qt 包装，在新文件 `tcolorstyles_qt.cpp` 里：要翻译的走 `QCoreApplication::translate(上下文, 源文本)`，与原来各样式自己调的那个一字不差；不翻译的走 `QString::fromUtf8`，与原来从 `const char *` 构造 QString 相同。调用点一处都没改。
- tnzcore、colorfx、toonzlib 里重写这几个函数的样式全部改成重写新的虚函数：`getDescriptionText` 56 处、`getParamNameText` 50 处（含头里的内联定义），带翻译的串共 180 个。这一批是用脚本转的再逐个看过：脚本把 `items << a << b` 拆成几个 `push_back` 时，有一处原来是不带花括号的 `if`，拆开以后只有第一个还受 `if` 管（`TTextureStyle`，编译时就报了错），补了花括号，其余三处都不在条件句里。
- 原来就有的怪处原样保留：清理样式（`TColorCleanupStyle`）里有两句 `QObject::tr(...)` 的结果从来没被用过，现在是两句 `(void)QT_TRANSLATE_NOOP(...)`，lupdate 照样提取；MyPaint 的参数名来自 libmypaint，不翻译。
- `tcolorstyles.cpp` 里另外两处 Qt 也去掉了：存档时 `QString::number(m_flags)` 换成 `std::to_string`；读档时那个标志只有一位数字，原来的 `toUInt()` 换成直接减 `'0'`。
- 一个限制：派生类如果重写了别的 `getParamRange` 重载，经派生类的类型调用 QStringList 版本会被名字隐藏、编译不过。界面一直是经 `TColorStyle` 调用的，全树编译通过；新测试里经基类调用。

**调色板。** `TPalette` 构造时第一页的名字原来是 `QObject::tr("colors")`，现在是 `translateForData(TTranslatableText("QObject", QT_TRANSLATE_NOOP("QObject", "colors")))`。Qt 构建里结果不变。无 Qt 构建和 iPad 在壳注入翻译服务之前，这一页叫英文的 "colors"；注入它是 iPad 壳要做的事之一。

**顺带。** `tvectorimage.h` 的 `QSet<int>` 换成 `std::set<int>`：`addStrokeBelow` 只用它判断有没有，与顺序无关；tnztools 的 `toonzvectorbrushtool.cpp` 里 4 处跟着改。`tsimplecolorstyles.h` 不再包含 `<QCoreApplication>`，`tcolorstyles.h` 不再包含 `<QString>`。原来经它们拿到 Qt 类的 `timagecache.cpp` 和 `tpalette.cpp` 补了包含。改动行按仓库的 `.clang-format` 用 `git clang-format` 排过版。

**进入无 Qt 构建的，和没进去的。** 进去的只有 `ttranslatabletext.cpp`（26 个变成 27 个）。
- 这一步之后，矢量图和样式的 16 个源文件编译时已经碰不到 Qt 的头：`tvectorimage`、`tregion`、`tcomputeregions`、`tstroke`、`tsweepboundary`、`drawutil`、`outlineApproximation`、`tcolorstyles`、`tellipticbrush`、`tinbetween`、`tpaletteutil`、`tregionprop`、`tstrokedeformations`、`tstrokeprop`、`tstrokeutil`、`tvectorbrush`。
- 但它们链接不闭合，还要 `TPalette`、`tsimplecolorstyles.cpp` 里的样式、`TOfflineGL`、桌面 GL 的函数、`TRaster`、`TImage` 和 tnzcanvas。
- 这几处里，`tpalette.cpp`（帧号区间的解析、`QString::number(…, 'g', 17)` 和 `toDouble`）、`tsimplecolorstyles.cpp`（`QDir::match` 的通配符、`sourceFilters` 的 QString、两处 `QMutexLocker`）、`tl2lautocloser.cpp` 和 `tsegmentadjuster.cpp`（`qDebug`）还有不带 GL 的 Qt；`tsimplecolorstyles.cpp` 还带着桌面 GL。
- 所以迁移表第 7 步那一栏写的"矢量图、样式进入无 Qt 构建"要到第 8 步把 GL 移走时才做得到。上面那些不带 GL 的 Qt，建议放在第 8 步开头一起做，见报告。

**新测试。**
- `test_ttranslatabletext.cpp`（两个构建都有，也在 iPad 模拟器里跑）：三项字段；翻译服务走注入的那个；不翻译的文字不经过服务；`nullptr` 恢复内置的；无 Qt 构建里内置的那个原样返回。
- `test_ttranslatabletext_qt.cpp`（Qt 构建）：几个样式给出的上下文和源文本，经包装以后的结果；新调色板的页名经注入的服务得出，恢复以后又是 "colors"。

**前后对照**（工具在 `toonz/build-phase1/ab/phase2/translations/`，不进版本库，`README.md` 写了怎么重跑）。
- 导出程序：用仓库里没有改过的 .ts 经 lrelease 编出每种语言的 tnzcore、colorfx、toonzlib 三个 .qm，装上以后导出全部注册样式（tnzcore、colorfx、toonzlib 的）的描述、各参数名、枚举项和扩展名列表，外加新调色板的页名；先不装任何译文导出一遍，再按 11 种语言各导出一遍。
- 改动前：用 `84f17b336` 的头编译，链接 Phase 2 之前应用包里的库；改动后：用新的头和新构建的库。两份各 3,048 行，逐字节相同。
- lupdate：对改动前和改动后的源码，照 `translations/update.sh` 的做法，对 colorfx、common、toonzlib 各跑一遍，写进仓库里那些 .ts 的副本（用 `-locations none`，因为仓库里的 .ts 不带位置）。11 种语言的 33 个文件逐字节相同。
- 注意仓库里的 .ts 本来就不是今天的源码跑 lupdate 会得出的样子，所以比的是"改动前跑一遍"和"改动后跑一遍"，不是和仓库里的文件比。

**结果（x86_64 macOS）。**

- 默认构建的编译命令：已有的编译单元一个都没变，多了三个新源文件和两个测试。
- 全部测试：486 个通过。
- 渲染对照：golden 通过；单线程和 8 线程的 554 帧、OpenGL 退路单线程的 277 帧，都与 Phase 2 之前的构建同一天渲的逐字节相同。
- 无 Qt 构建：三道检查通过，149 个测试通过，iPad 模拟器里 61 个通过。

**结果（Linux 虚拟机）。** 又有 3 个文件在 Linux 上失去了间接带来的 `<cstring>`（trop 的 `tresample.cpp`、`tropcm.cpp`，toonzlib 的 `sandor_fxs/blend.cpp`），补了包含；虚拟机的构建是逐轮查出来的，每次只有一个库报错。之后：全部目标编译通过；460 个测试里 459 个通过，失败的仍是 `golden_fx_sweep_font_a`；GL 画布 32 个、无 Qt 构建 149 个通过。macOS 上补完这几处包含以后又跑了一遍全部测试，486 个通过。

### 8.10 第 8a 步实际做成的样子（2026-11-18）

**新函数**（`tconvert.h`、`tstring.cpp`，与第 3、4 步的那几个同类，在无 Qt 构建里也有）：

- `toStringAsQString(v)`：等于 `QString::number(v, 'g', 17)`。实测（Qt 5.15.19）与 printf 的 `%.17g` 有三处不同，都照 Qt 做了：
  - 正负零都写成 `"0"`（printf 写 `"-0"`）；
  - 任何 NaN 都写成 `"nan"`；
  - 第 18 位有效数字上正好是 5 的精确平局，Qt（double-conversion）远离零进位，printf 进到偶数。例如 `-121544296184850.125` 在 Qt 里是 `"-121544296184850.13"`，printf 给 `...850.12`。只在第 18 位是 5 时才走慢路：取完整的十进制展开，自己舍入。
- `toDoubleAsQString(s, ok)`：等于 `QString::fromStdString(s).toDouble(ok)`。实测的规则：
  - 两端的空白照 `QChar::isSpace` 去掉，U+FEFF 不算空白（开头那个是 BOM，读的时候本来就丢了）；
  - U+2212 MINUS SIGN 在任何能放 `-` 的地方都当 `-`，指数里也一样；
  - 不分大小写的 `nan` 和可带符号的 `inf` 可以，`+nan`、`infinity`、十六进制、千分位都不行；
  - 上溢给无穷大但 ok 为假，下溢（`1e-400`）给 0 也不 ok。
- `toIntAsQString(s, ok)`：等于 `QString::fromStdString(s).toInt(ok)`，空白和 U+2212 的规则同上，超出 int 时给 0。
- `matchesWildcardsAsQDir(filters, name)`：等于 `QDir::match`。照 Qt 5.15 的 `QRegularExpression::wildcardToRegularExpression` 加不分大小写：
  - `*` 和 `?` 不跨 `/`；
  - `[...]` 里 `!` 和 `^` 都表示取反，紧跟着的 `]` 是字面字符；
  - 没有闭合的 `[`、类里出现 `/`、倒过来的区间，都使正则表达式无效，因而什么都不匹配；
  - 反斜杠和正则表达式的元字符都是字面字符；
  - 大小写按 Unicode 的简单大小写折叠比，用第 6a 步的那张表，所以 `ſ.png` 匹配 `*.png`。

**用到的地方。**
- `tpalette.cpp`：参考帧列表的写法从 `QList` 换成 `std::vector`，读法换成上面的 split 和 `toIntAsQString`；拖尾大小倍数的写读换成 `toStringAsQString`、`toDoubleAsQString`；快捷键的 `Qt::Key_0`、`Key_1`、`Key_9` 换成同值的常量（调用方传进来的就是这些值）。
- `tsimplecolorstyles.cpp`：`sourceFilters` 多了 std 版本 `sourceFilterPatterns`，QString 版本搬到 `tcolorstyles_qt.cpp` 当包装（Q2）；`findSource` 用 `matchesWildcardsAsQDir`。
- 只在 Windows 上编译的显示列表那段里有两处 `QMutexLocker` 锁着 `TThread::Mutex`，是第 1 步漏掉的，在 Windows 上会编译不过，改成 `TThread::MutexLocker`。
- 两处 `<QDebug>` 的包含去掉了：用到它的两句 `qDebug()` 本来就在注释里。

这一步之后，矢量图和样式的源文件里只剩桌面 GL，没有 Qt 了。

**新测试。**
- `test_tstring_qt.cpp`（Qt 构建）加了 4 个对照：
  - 写：一百万个随机比特模式和一百万个随机的"好看"数，外加约两千个边界值（±0、次正规数、最大最小、inf、各种 NaN、10 的每个整数次幂附近）；
  - 读：语料、开头和结尾放上 U+3100 以下每个码位的 `2.5`、写出再读回的三十万个随机数、三十万个由数字字符随机拼成的串；
  - 整数：语料和二十万个随机串；
  - 通配符：TrailStyles 的 16 个模式对各种名字、扩展名的每个字母换成每个 BMP 码位、33 个带 `?`、`[]` 和各种角落的模式对 29 个名字。
  - 实测的样本（负零、NaN、平局、U+2212、BOM、下溢）都单独写成了断言。
- `test_tstring.cpp`（两个构建都有，也在 iPad 模拟器里跑）：同一批实测样本。

**调色板的前后对照**（工具在 `toonz/build-phase1/ab/phase2/tpl/`，不进版本库，`README.md` 写了怎么重跑）。
- 用改动前（`84f17b336` 的头加 Phase 2 之前的库）和改动后各编一个程序。
- 写：各自写出 161 个调色板，每个有 50 个拖尾样式，大小倍数取自 8,000 多个值（样式会把它夹到范围里），参考帧列表随机，两边逐字节相同。
- 读：各自读进再写出 206 个 `.tpl`（改动前写的那 161 个、参考工程的 4 个、30 个把大小倍数换成怪串的、11 个把帧列表换成怪串的），两边逐字节相同。
- 另有 3 个帧列表（`"3-2"`、`""`、`"-"`）会得到"已指定但为空"的参考帧，存档时两边都读空列表的第 0 个元素，是未定义行为：改动前写出垃圾数，改动后会崩溃。没有放进对照，记为已知问题第 32 条。

**结果（x86_64 macOS）。**

- 全部测试：491 个通过。
- 渲染对照：golden 通过；单线程和 8 线程的 554 帧、OpenGL 退路单线程的 277 帧都与 Phase 2 之前的构建同一天渲的逐字节相同。
- 无 Qt 构建：三道检查通过，150 个测试通过，iPad 模拟器里 62 个通过。

**结果（Linux 虚拟机）。** 全部目标编译通过，没有新的 `<cstring>` 问题；464 个测试里 463 个通过，失败的仍是 `golden_fx_sweep_font_a`；GL 画布 32 个通过。最后一次提交后又在虚拟机里跑了核心测试：清洁剂构建 211 个全部通过，其中包括上面那些与 Qt 的对照，所以在 glibc 的 printf 和 strtod 上也相同；无 Qt 构建 150 个通过。

### 8.11 第 8b 步实际做成的样子（2026-11-18）

核心里矢量图、样式和属性类对 GL 的每一处使用，现在都经 `tglentries.h` 的三种接缝走。GL 的实现暂时还在 tnzcore（`tglentries_gl.cpp`）和 colorfx（`colorfx_gl.cpp`）里，Qt 构建默认装上，所以默认路径和 GL 退路都没有变。8c 把这两个文件连同其余的 GL 搬进 tnzglview。

**三种接缝**（`namespace TGLEntries`，每种只有一个切换点，设置时交回被替换的那个，传 `nullptr` 回到内置的）：

1. **viewer 画布**，`setViewerCanvas(const ViewerCanvas *)`。钩子就是 8b 的决定里定下的那一组，一个不多：
   - `paint(painter, what, saveAllAttributes)`：在当前 GL 上下文上建一张画布，连同那里线条平滑开着没有，一起交给 `painter`；`saveAllAttributes` 为真时，前后是 `glPushAttrib(GL_ALL_ATTRIB_BITS)` 和 `glPopAttrib()`。这一个钩子包了决定里的"建画布、线条平滑的状态、在外面保存全部属性的开关"三项。
   - `pushTransform(aff)`：`glPushMatrix()` 加 `tglMultMatrix(aff)`。
   - `popTransform()`：`glPopMatrix()`。
   - `pixelSize2()`：`tglGetPixelSize2()`。

   头注释写明钩子到此为止，再加要先问。调用方用模板 `onViewerCanvas(lambda, saveAll)`。
2. **按类注册的 GL 画法**，`setDrawer(entry, drawer)`。以成员函数的全名为键，例如 `"TCenterLineStrokeStyle::drawStroke"`。画法是普通函数，参数是样式本身和那个成员的参数，四种签名（描边、带轮廓的描边、区域、图案描边）。
3. **离线上下文**，`setOfflineFactory(factory)`。`factory(size, stock)` 交出一个 `OfflineContext` 对象，它有 `clear`、`makeCurrent`、`draw(image, rd, doInitMatrix)`、`getRaster`（一份拷贝）。`stock` 为真时是 `TOfflineGL::getStock` 的共享上下文，对象不拥有它。内置的工厂把 `TOfflineGL` 包一层。

**没有装接缝时**（Q8-C）。画布钩子和画法什么都不画，`pixelSize2()` 给 1，`openOffline` 给空。四处离线调用因此有各自的退路：
- 图标给一张白图；
- 图案关卡的帧给一张清空的栅格；
- `TVectorImage::render` 给空。

在 Qt 构建里，接缝不会缺：内置的总在。只有删掉一个画法，或问一个没有的画法时，才往标准错误打一行（全程一次），Debug 构建里还会 assert。这一行提到 `TGLView::install()`，那是 8c 的入口。无 Qt 构建里什么都不打。iPad 上图标和图案笔刷与桌面不同的那条待办（Q8-C），等 8d 矢量图和样式进了无 Qt 构建、真能在 iPad 上跑到时再写。

**改了哪些地方。**

- **画布钩子**：
  - 样式里原来 `TLegacyGlCanvas gl; drawXxxOnCanvas(gl.canvas(), …, glIsEnabled(GL_LINE_SMOOTH))` 的入口层，一共 26 处：colorfx 描边 21 处、区域 2 处，tnzcore 的纯色样式 2 处，再加 `drawThroughGl` 一处，它就是带保存全部属性开关的 `onViewerCanvas`。经 `drawThroughGl` 画的 11 个区域样式里，有 8 个就这样完了；另外 3 个带自己的 GL 状态，是画法。
  - 6 个属性类的压入、弹出变换和像素大小：`TSimpleStrokeProp`、`OutlineStrokeProp`、`OutlineRegionProp`、`VectorBrushProp`、`TMatrioskaStrokeProp` 和 `TOptimizedStrokePropT<T>`，函数体留在核心。
  - 调查漏掉的一处：轮廓生成（`tellipticbrushP.h` 的 `OutlinizationData`）在调用方没给像素大小时，自己问 `tglGetPixelSize2()`。它在第一版注入测试里露了出来：没有 GL 上下文时，套娃样式在 `glMatrixMode` 里崩溃。现在改问 `TGLEntries::pixelSize2()`，用的是已有的钩子，没有加新钩子。
- **画法**，正好决定里的 9 个，函数体原样搬进 GL 文件，经友元结构访问私有成员，类里写了注释，说明那是 GL 一侧的实现细节：
  - tnzcore 的 3 个（`TGLEntriesAccess`）：中心线、栅格图案、矢量图案；
  - colorfx 的 6 个（`TColorFxGLAccess`，由 `initColorFx()` 注册）：Sketch、FlowLine、`TNormal2`、点阴影、两种条纹。
- **离线上下文**：四处都保留原来的调用顺序：
  - `TColorStyle::makeIcon`：共享上下文，清成白色，画；
  - 矢量图案的 `makeIcon`：同上；
  - `TVectorImage::render`：新上下文，清成透明，设为当前，画；
  - 栅格图案的 `loadLevel`：整个关卡一个新上下文，第一帧要用时才建，帧与帧之间不清空，每帧画在上一帧上面。
- **colorfx 的数据里不再有 GL 的值**：`DrawmodePointsMatrix` 的 `GLenum` 换成 `unsigned int`，`GL_LINES`、`GL_POINTS` 换成同值的 `DrawLines`、`DrawPoints`，类布局不变。`strokestyles.h`、`flowlinestrokestyle.h` 不再包含 `tgl.h`。
- `tglentries.cpp` 本身没有 GL，也没有 Qt，进了无 Qt 构建（`TNZCORE_NOQT_SOURCES` 现在 28 个）。

**还留着 GL、交给 8c 的**：
- Q8-D 的那几个调试画法；
- `#ifdef _DEBUG` 里的 `OutlineViewerStyle` 和 `drawAutocloses`，照 Q8-D 原样不动；
- `tsimplecolorstyles.cpp` 里只在 Windows 上编译的显示列表管理器。它的 `getDisplayListId` 没有调用者，只有 `clearLists` 被调用，清的是一张永远空着的表。8c 处理时再问是搬还是删。

**新测试。**
- `test_tglentries.cpp`（两种构建都有，也在 iPad 模拟器里跑）：三种接缝的设置、交回和转交。Qt 构建里，内置的都在，缺画法时只说一次；无 Qt 构建里什么都没装，问了也什么都不说。
- `test_gl_seams.cpp`（toonzlib 测试，没有 GL 上下文，假的钩子记下收到了什么）：
  - 属性类在压入和弹出变换之间画，中间问一次像素大小；
  - 象棋格子之类的区域在外面保存全部属性，渐变和纯色不保存；
  - colorfx 的 22 个描边样式和 13 个区域样式都画到交给它们的画布上。这一组本身也是检查：哪里还直接调 GL，没有上下文就会崩溃；
  - 9 个画法各有内置的，换成假的以后，入口带着样式本身走到假的那里，画布上什么也没有；
  - 四处离线调用的顺序。图案关卡用参考工程 8 帧的 `vec_circle.pli`：一次建上下文，8 次"画、取回"，一次也没清空。

**GL 的前后对照**（工具在 `toonz/build-phase1/ab/phase2/glseams/`，不进版本库，`README.md` 写了怎么重跑）。一个程序关掉 CPU 栅格化器，分别用 8a 和 8b 应用包里的库各跑一次，写出 19 张栅格，两边逐字节相同，而且每张都有画出来的像素：
- 栅格图案和矢量图案的描边，经 `tglDraw` 画。栅格图案的纹理就是在那个不清空的上下文里一帧叠一帧做出来的。
- 两种图案的图标；
- 9 个 colorfx 样式的图标，6 个画法和保存全部属性的区域都在里面；
- 其中 4 个描边样式的描边；
- 带点划线的中心线；
- `TVectorImage::render`。

**结果（x86_64 macOS）。**

- 全部测试：505 个通过（新增 14 个）。
- 渲染对照：golden 通过；与 8a 的应用包（改动前当天复制的）对照，单线程和 8 线程的 554 帧、OpenGL 退路单线程的 277 帧逐字节相同；上面那个 GL 程序的 19 张栅格逐字节相同。
- 无 Qt 构建：三道检查通过，154 个测试通过，iPad 模拟器里 66 个通过。

**结果（Linux 虚拟机）。** 全部目标编译通过（两个 colorfx 头去掉 `tgl.h` 也没有引出新的缺头问题）；清洁剂构建 478 个测试里 477 个通过，失败的仍是 `golden_fx_sweep_font_a`，新的接缝测试在 ASan、UBSan、LSan 下都通过；GL 画布 32 个通过；无 Qt 构建 154 个通过。

### 8.12 第 8c 步实际做成的样子（2026-11-18）

桌面 GL 搬进了新库 tnzglview。tnzcore 和 colorfx 不再链接 OpenGL，也不再链接 tnzglcanvas。源文件和头都留在原处，名字没变，调用点一处没改，变的只是哪个库编译它们、谁链接谁。

**tnzglview 里有什么**（`toonz/sources/tnzglview/CMakeLists.txt`）：
- GL 工具层：`tgl.cpp`、`tstencilcontrol.cpp`、`tgldisplaylistsmanager.cpp`、`tofflinegl.cpp`、`qtofflinegl.cpp`、`tglcanvasbridge.cpp`；
- 旧的 GL 矢量渲染：`tglregions.cpp` 里 `tglDraw` 那一半。另一半是画到画布上的遍历（`tvectorcanvas.h` 声明的 `tcanvasDraw`、`tcanvasCanDraw`），它不碰 GL，分出来成了 `tvectorcanvas.cpp`，留在 tnzcore。
- 接缝的 GL 实现和 9 个画法：`tglentries_gl.cpp`，以及 colorfx 的 `colorfx_gl.cpp`（文件还在 colorfx 目录里，由 tnzglview 编译）；
- Q8-D 要搬的 `drawStrokeCenterline`，连同它用的 `drawQuadraticCenterline`、`drawutil.h` 里没有调用者的 GL 纹理辅助函数 `prepareTexture`：从 `drawutil.cpp` 搬进新文件 `drawutil_gl.cpp`；
- 新的 `include/tglview.h`：`TGLView::install()` 把画布钩子、离线上下文的工厂和 9 个画法放进 `tglentries.h` 的接缝。

8b 的内置默认没有了：tnzcore 自己什么都不装，Qt 构建也一样。

**链接**：
- tnzglview 私有地链接 tnzcore、colorfx、tnzcanvas、tnzglcanvas、Qt 的 Core、Gui、OpenGL 和 GL 库。全部私有，所以链接它的库的链接行上只多它一个。
- 链接它的有：toonzlib、tnzext、tnzstdfx、toonzqt、tnztools、OpenToonz、tcomposer、tconverter、tcleanup、toonzpreview（只在 Windows 上编），还有 toonzlib 测试、GL 画布测试和夹具生成器。
- 迁移表原来只写了"toonzqt、tnztools、toonz 链接它"。可是 toonzlib、tnzext、tnzstdfx 自己就直接用 `TOfflineGL`、`tglDraw`、模板缓冲这些，调用点不改，就只能也链接它。

**每个程序装不装**（Q8-B，按"能不能走到 GL 路径"判断）：

| 程序 | 装 | 依据 |
|---|---|---|
| OpenToonz | 装 | viewer、图标、工具都经 GL 画 |
| tcomposer | 装 | GL 退路（`NEXTTOONZ_VECTOR_RASTERIZER=gl`）和 CPU 栅格化器画不了的样式 |
| tconverter | 装 | 转矢量关卡时直接用 `TOfflineGL` 和 `tglDraw` |
| tcleanup | 装 | 清理完存场景（`ToonzScene::save`），存的时候做场景图标（`makeSceneIcon`）；图标里有 CPU 画不了的东西时，退回 `TOfflineGL` 画整帧 |
| toonzpreview（Windows 的缩略图 DLL） | 装，放在它只做一次的初始化里 | 经 `IconGenerator` 用 `TOfflineGL` 画缩略图；本机编不到 |
| tfarmserver、tfarmcontroller | 不装 | 只链接 tfarm，只起 tcomposer 进程，不画 |
| lzocompress、lzodecompress | 不装 | 不链接 toonz 的库 |
| t32bitsrv | 不装 | 只在 32 位 macOS 上编，不画 |
| toonzlib 测试、夹具生成器 | 装 | 照 tcomposer 的样子初始化 |
| 核心测试、GL 画布测试 | 不装 | 核心测试测的就是"不装时什么都没有"；GL 画布测试只用 `TOfflineGL` 和模板缓冲，不经接缝 |

`tfarmclient` 的 `thumbnail.cpp` 也用 `TOfflineGL`，但这个目录不在构建里。

**没装时**（Q8-C）：照 8b，Qt 构建里第一次碰到缺的接缝时往标准错误打一行。前后对照程序不调 `install()` 时，19 张栅格全都什么也没画，标准错误上正好一行：`NextToonz: an offline OpenGL render needs the OpenGL view (TGLView::install()), which this program has not installed; nothing is drawn`。

**删掉的**（Q8-D，以及 8c 开工时的决定；提交信息里逐个列名），都没有调用者：
- `tsweepboundary.cpp` 的 `drawPointSquare`、`drawPointCross`；
- `tl2lautocloser` 的 `TL2LAutocloser::draw`，以及它的 `Imp::drawLinks`、`Imp::drawStroke`、`Imp::drawStrokes`；
- `tsegmentadjuster` 的 `TSegmentAdjuster::draw`；
- `outlineApproximation.cpp` 的 `drawQuadratic` 和 `drawOutline`；
- `tsimplecolorstyles.cpp` 里只在 Windows 上编的显示列表管理器，连同 `TVectorImagePatternStrokeStyle::clearGlDisplayLists`（只调它），还有只给它用的 `checkGlError`、`CHECK_GL_ERROR` 和没人用的 `QUAD_PRIMITIVE`。

**和 Q8-D 原文不同的一处**（主会话已认可，并更正了 Q8-D，见第 10 节"8c 做完后的决定"）。 Q8-D 说 `drawQuadratic` "有调用者，搬进 tnzglview"。查下来，它在匿名命名空间里，唯一的调用者 `drawOutline` 是一个没有调用者的 static 函数；Release 构建里它连目标代码都没有生成。照"没有调用者的调试画法删掉"的同一标准，把它和 `drawOutline` 一起删了。要改成搬，只是把这两个函数挪进 `drawutil_gl.cpp`。

`#ifdef _DEBUG` 里的 `OutlineViewerStyle`（colorfx）和 `TVectorImage::drawAutocloses` 照 Q8-D 原样没动：Release 里不编译，Debug 构建的 colorfx 和 tnzcore 编它们时还要 GL。8d 处理无 Qt 构建时再看。

**编译与链接命令的差异**（与 8b 的构建逐条比较，`ninja -t commands` 和 `compile_commands.json`）：
- 搬家的 10 个源文件换了目标（tnzcore 或 colorfx → tnzglview），多了 `tvectorcanvas.cpp`、`drawutil_gl.cpp`；
- tnzcore 的 135 个编译单元少了 `-DQT_OPENGL_LIB`、`-DQT_WIDGETS_LIB`、`-DTGL_EXPORTS`。核心测试从 tnzcore 那里继承的那两个 Qt 定义也没了；树里没有代码看这两个宏。colorfx 少了一个框架搜索路径。
- 链接：
  - tnzcore 少了 OpenGL、GLUT、QtOpenGL、QtWidgets 和 tnzglcanvas；
  - colorfx 少了 OpenGL；
  - 上面那些用户各多一个 `libtnzglview.dylib`；
  - 链接 tnzcore 的测试程序跟着少了那几个传递来的 GL 库。

  其余 30 个链接步骤里，没有别的差异。
- `otool -L`：`libtnzcore.dylib` 和 `libcolorfx.dylib` 不再引用 OpenGL、GLUT、QtOpenGL 和 tnzglcanvas。`nm -u` 列出的 `gl`、`glu`、`CGL` 开头的符号两者都是 0 个。

**新测试和改了的测试。**
- `test_tglentries.cpp`：内置默认的那条换成"tnzcore 自己什么都不装"，两种构建都有。
- `test_gl_seams.cpp`（toonzlib 测试，main 里调了 `install()`）：多一条，`install()` 把三种接缝都装上了，9 个画法也都在；假的钩子用完后放回装好的那个。

**前后对照**（与 8b 的应用包比，开工前复制的）：
- 渲染：golden 通过；单线程和 8 线程的 554 帧、OpenGL 退路单线程的 277 帧都逐字节相同。
- tconverter：4 个用普通样式的参考 pli，转成 17 帧 tif，逐字节相同，标准错误上没有那一行。（参考工程里带 colorfx 样式的 `vec_styles.pli` 两边都转不了：tconverter 从来不注册 colorfx 的样式，"Unknown color style id"，与本步无关。）
- tcomposer 走 GL 退路渲 `vector_styles`，标准错误上也没有那一行。
- GL 前后对照程序（`ab/phase2/glseams/`，8c 那一版加了 `-DGLAB_INSTALL`，会调 `install()`）：19 张栅格与 8b 逐字节相同；8b 的输出又与 8a 的相同。

**人工验收清单**并进了 6a 的那份（8.6 节第 7 到 11 条）。

**结果（x86_64 macOS）。**

- 全部测试：506 个通过。
- 无 Qt 构建：三道检查通过，155 个测试通过，iPad 模拟器里 67 个通过。

**结果（Linux 虚拟机）。** 全部目标编译通过，没有新的缺头或链接顺序问题。清洁剂构建 479 个测试里 478 个通过，失败的仍是 `golden_fx_sweep_font_a`；GL 画布 32 个通过；无 Qt 构建 155 个通过。`readelf -d`：`libtnzcore.so` 和 `libcolorfx.so` 的 NEEDED 里没有 libGL、libGLU、Qt5OpenGL 和 tnzglcanvas，`nm -D` 列出的未定义 GL 符号是 0 个；它们都在 `libtnzglview.so` 上。

### 8.13 第 8d-0 步实际做成的样子（2026-11-18）

矢量图、样式和 colorfx 要进无 Qt 构建，按符号算出的依赖闭包里还带 Qt 的东西，这一步都清掉了：6 个源文件和 3 个头，范围照 8d-0 的两条决定。8d 本体（把它们编进无 Qt 构建和 iPad）在这之后做。

**各处怎么做的。**

- **`tstringid.cpp`**：`QMutex` 换成 `std::mutex`，照第 1 步。
- **`tsystempd.cpp`**：
  - Linux 回收站那段（`QStorageInfo`、`QFile`、`QTextStream`、`QUrl`）原样搬进 `tsystem_qt.cpp`。照第 6c 步按 `QT_CORE_LIB` 选内置实现的做法：Qt 构建调它；无 Qt 构建在 Linux 上没有回收站，经 `outputDebug` 说一句就返回。
  - `outputDebug` 的 `qDebug("%s")` 换成往标准错误写一行，与第 4 步的 `qWarning` 一样（第 11 节那条风险同样适用）。
- **`timagecache.cpp`**：
  - "缓存开着没有"原来是 `Imp` 的一个 `QThreadStorage<bool *>`，现在是文件里的一个 `thread_local std::unique_ptr<bool>`。`TImageCache` 是单例，"每个对象每个线程一个值"就等于"每个线程一个值"。
  - 两者都在线程结束时释放这个值，时机不同：`QThreadStorage` 在 `QThread` 收尾时，`thread_local` 在线程的局部存储析构时。值只是一个 `bool`，谁也看不出差别。没有设过的线程照旧当作开着。
  - 互斥锁本来就是 `TThread::Mutex`（文件里剩下的 `QMutexLocker` 在 `#ifdef LEVO` 里）。
  - 三个 `QString` 重载照 Q2 搬进 `timagecache_qt.cpp`，经 std 版本做原来的事。
- **`tcodec.cpp`**：
  - LZO 改成注入的服务（`tcodec.h` 的 `TLzoService`、`setLzoService`），照 `showDocument`。唯一的切换点；传 `nullptr` 回到内置的。
  - Qt 构建内置的那个就是原来的代码，搬进 `tcodec_qt.cpp`：经 `QProcess` 调可执行文件旁边的 `lzocompress`、`lzodecompress`，Windows 上 ToonzPreview 的路径也照旧。
  - 无 Qt 构建没有内置的。编解码器抛 `TException("LZO compression/decompression is not available in this build")`，不会静默给空数据。第 13 步直接接上链接库的实现。
  - 一个 Linux 才看得出的问题：这个文件失去了 Qt 头间接带来的 `<cstring>`，补上了（第 6a 步起的老问题）。
- **`tlevel_io`**：
  - 格式表照第 5 步 `timage_io` 的先例以 `std::string` 为键。`define`、`getSupportedFormats` 有 std、`QString`、`const char *` 三种，`QString` 的在 `tlevel_io_qt.cpp`。
  - 扩展名都是 ASCII，`std::string` 键的顺序与 `QString` 键相同；用测试钉住：列出的格式按 `QString` 排序后不变。
  - `getCreator()` 照 Q7-A 改成非虚的 Qt 包装，包着新的虚函数 `getCreatorW()`；image 库的 tzl、pli、tzm 三个读取器改成重写它。
  - 写入器的 `m_creator` 换成 `std::wstring m_creatorW`，`setCreator(QString)` 和受保护的 `creator()` 是 Qt 一侧的访问函数。tzl、pli、tzm 三个写入器改成调它们；tzl 读出旧文件创建者的两处，经一个局部的 `QString` 照旧读。
  - `renumberFids()` 原来用 `QDir`、`QFile`，现在照 6c 的做法按构建选：
    - Qt 构建用原来的代码，搬进 `tlevel_io_qt.cpp`；
    - 无 Qt 构建用 std 写的一份，由 6a 照 Qt 写的读目录、改名、删除和 8a 的 `matchesWildcardsAsQDir` 拼成；
    - Qt 构建里有差分测试比较两者。
  - 没有用到的 `tmsgcore.h` 包含去掉了。
- **`tcontenthistory`**：
  - 成员换成 std：记录是"本地时间那一分钟的开始"的毫秒时刻，冻结的历史是 `std::wstring`。`serialize`、`deserialize` 是 Qt 包装，加了 `serializeW`、`deserializeW`。
  - 历史文本照原来的规则拼：长度按 UTF-16 单元数，补空格、截断都一样。截断落在代理对中间时，`QString::truncate` 留下前一半，这里也留下前一半（一个孤立的代理）；`QString::fromStdWString` 原样还回去，Qt 写出 `?`。
  - 用户名和机器名照旧从环境变量 `USERNAME`、`COMPUTERNAME` 读，后出现的为准。
  - 日期：Qt 构建照旧由 `QDateTime::toString("dd MMM yy   hh:mm")` 写，月份名是系统语言环境的。无 Qt 构建用 C 库的本地时间和英文月份名，所以只在英文（或 C）语言环境下与 Qt 相同；这是无 Qt 构建的已知差别，写进第 11 节。
- **`tproperty`**：
  - 名字都换成 `std::wstring`，两种构建的类布局相同。`getQStringName`、`setQStringName`、`addValueWithUIName`、`addValue(…, QString)`、`setItemUIName` 照 Q2 对前向声明的 `QString` 声明，定义在 `tproperty_qt.cpp`，约 480 个调用点不动。
  - 有默认实参的那几个拆成了重载（默认实参要完整的类型）。
  - `TEnumProperty::Item` 加了 Qt 一侧的 `getUIName()`、`getIconName()`。直接读字段的 18 行界面代码改成调它们：`tnztools/tooloptionscontrols.cpp` 6 行，`toonz/toolpropertiespanel.cpp` 11 行，`toonz/formatsettingspopups.cpp` 1 行。
  - 空名字还回一个空的 `QString()`（null）：默认构造的 `Item` 原来就是那样，对照导出里分得出来。
- **`tthread.h`**：只有 `tsimplecolorstyles.cpp` 包含它，那里已经用不着了。包含在 8d 本体里去掉。
- **image 库两个文件**：`tzl/tiio_tzl.h`、`tzp/tiio_plt.cpp` 原来经 `tproperty.h` 拿到 `QString`，现在自己包含。

**查过的语义差别。**

- **按名字的查找**：没有以 `QString` 名字作键、依赖 `QString` 比较语义的查找。树里只有 `tooloptions.cpp` 两处 `getQStringName() != ""`，经包装还是 `QString` 的比较。
- **名字的来回转换**：`QString` 进、`std::wstring` 存、`QString` 出，对合法的 UTF-16 逐字不变；界面文字都来自 `tr()`。
- **2037 年以后的日期**：Qt 5 借一个日历相同的早年份来算夏令时，C 库按时区自己的规则算，两边可能差一小时。内容历史只记"现在"，碰不到。

**新测试。** 都在 Qt 构建里，共 14 个：
- `test_tcontenthistory_qt.cpp`，对 `legacy/legacy_tcontenthistory.cpp`（原来的代码，只改了名字）：
  - 日期：UTC、东八区、纽约、悉尼和本机时区，各约两万个时刻（含两地夏令时切换前后），Qt 构建的写法与 `QDateTime` 相同；英文语言环境下无 Qt 的写法也相同。
  - "现在"：比 `QDateTime` 的算法晚不到一秒，落在同一分钟里。
  - 历史文本：五个时区各 200 轮随机编辑（带字母的帧、区间、冻结、读回的旧历史），用户名和机器名故意在代理对中间截断，新旧逐字相同。旧类自己读钟，一毫秒可能正好在新旧两次编辑之间结束；这一轮就用同样的编辑重做，真有差别会每次都不同。
- `test_tlevel_io_qt.cpp`：60 个随机文件夹（两种帧号写法、别的关卡、大小写不同的、隐藏的、留下的临时文件、像帧的文件夹、链接和断链），随机的改号表（互换、改到已有的帧、删除），Qt 版和 std 版留下的文件夹逐项相同。
- `test_tproperty.cpp`、`test_tproperty_qt.cpp`：名字和枚举项的存取与来回转换；`assignUINames`；没设过的是 null。
- `test_timagecache.cpp`：开关按线程。
- toonzlib 的 `test_d0_io.cpp`：
  - 格式的列出顺序；
  - LZO 服务的转交、失败时抛出、恢复内置；
  - 内置的经辅助程序压缩、解压一张栅格。

**前后对照**（与 8c 的应用包比，工具在 `toonz/build-phase1/ab/phase2/d0/`，不进版本库，`README.md` 写了怎么重跑）：
- **属性的界面文字**：一个程序装上每种语言七个模块的 .qm，导出全部工具和全部写出格式的每个属性：名字、界面名、取值、枚举项的界面名和图标名，以及是不是 null。12 组（无翻译加 11 种语言）共 9,790 行，逐字相同。
- **LZO 的 tlv**：参考工程的两个 tlv 都是 TLV14，帧是 LZO 压缩的。三个时区下，读出全部 pli 和 tlv（创建者、历史、帧的像素），再把 tlv 带着创建者和内容历史写一遍（LZO，加上 `.hst`），20 个输出逐字节相同。用户名和机器名用的是很长的非 ASCII 名字，截断落在 15 个和 12 个 UTF-16 单元上。
- **场景**：参考工程的 27 个场景读进再存出，输出设置是 `TPropertyGroup`，另有 8 个写出格式的属性文件。场景的存档在同一个构建里也不确定：层级列表的顺序、fx 的编号、哪一次引用写出完整的 fx，都随指针变。8c 自己跑两次就有 52 处这类差别。所以比较的范围是 fx 图和层级列表以外的部分，那里三个时区下全部相同；属性文件全部相同。
- **渲染**：golden 通过。单线程和 8 线程的 554 帧、OpenGL 退路单线程的 277 帧，逐字节相同。
- **Linux 虚拟机**：同步分支之前先存下 8c 的清洁剂构建，两边各用 8 线程渲 28 个场景。ASan 和 UBSan 设成遇到第一个报告就停，两边都没有报告，277 帧逐字节相同。ThreadSanitizer 现成的只有无 Qt 核心测试那个构建，图像缓存还不在里面，等 8d 本体以后顺带跑。

**结果（x86_64 macOS）。**

- 全部测试：520 个通过（新增 14 个）。
- 无 Qt 构建：三道检查通过，155 个测试通过，iPad 模拟器里 67 个通过。

**结果（Linux 虚拟机）。**
- 第一次编译，`tcodec.cpp` 缺 `<cstring>`，补上了。
- LeakSanitizer 报了 Qt 自己的一处一次性分配：`QString::localeAwareCompare` 留着的排序器。新的改号测试是第一个在 Linux 上比较帧字母的，把它带了出来，已加进 `tests/lsan.supp`。
- 最后：全部目标编译通过；清洁剂构建 493 个测试里 492 个通过，失败的仍是 `golden_fx_sweep_font_a`；GL 画布 32 个通过；无 Qt 构建 155 个通过。

### 8.14 第 8d 步实际做成的样子（2026-11-19）

矢量图、样式和 colorfx 进了无 Qt 构建，也在 iPad 模拟器里跑。四条决定照办：pli 读取器、CI 的 iPad 那一步、toonzlib 的样式、三处数据竞争。

**无 Qt 构建里现在有什么。**
- **tnzcore**：77 个源文件，Qt 构建是 132 个。8d-0 清掉 Qt 的那批，加上矢量图、样式、区域计算、调色板，加上栅格、图像和它们的读写框架、图像缓存和编解码器、栅格运算。链接 tnzcanvas、tnzskia（栅格化矢量图，与 Qt 构建相同）、zlib、lz4，macOS 上还链接 CoreFoundation 和 CoreServices（回收站）。
- **colorfx**：全部样式，只链接 tnzcore 和 tnzcanvas；它从来不用 tnzbase 的符号。
- **image**：照决定先只有 pli 读写器（`IMAGE_NOQT_SOURCES`）。注册函数 `initPliIo()`，`initImageIo()` 在原来注册 pli 的位置调它，Qt 构建里的注册顺序不变。
- **不在里面的**：tnzglcanvas、tnzglview 和别的图像格式；toonzlib 以上。

**pli 代码去掉 Qt**，用的都是现成的先例：
- 帧字母的字节用 `std::string`，经 `::to_wstring`、`::to_string` 转换。第 3 步的 UTF-8 编解码与 `QString::fromUtf8`、`toUtf8` 相同：跳过 BOM，孤立代理写成 `?`。
- 拖尾参数用 8a 的 `toIntAsQString`、`toDoubleAsQString`、`toStringAsQString`。
- 历史和创建者用 8d-0 的 `serializeW`、`getCreatorW`。
- `ParsedPli::getCreator`、`setCreator` 照 Q2 做成 `pli_io_qt.cpp` 里的包装。

**为了在 iPad 上编译而改的。** 这些对桌面行为没有影响：
- 四个矢量源文件和 `tsimplecolorstyles.cpp` 去掉了已经用不着的 `tgl.h`、`tvectorgl.h`、`tthread.h`；`tiio.cpp` 去掉了用不着的 `tiio_jpg.h`（它带 `<QCoreApplication>` 和 libjpeg）。
- `drawutil.h` 不再包含 `tgl.h`：`TextureInfoForGL` 的 GL 类型写成它们本来的类型（`int`、`unsigned int`、`const void *`），`drawutil_gl.cpp` 用 `static_assert` 钉住两者相同，类布局不变。原来经它拿到 `tgl.h` 的四个工具文件（tnztools 的弯曲、磁铁、栅格选择、矢量选择）自己包含。
- `tsystempd.cpp`：iOS 上没有 Carbon，也没有回收站。
- colorfx 里那几个用不着的 Qt 包含去掉了（8d-0 的决定）。
- Linux 上 `pli_io.cpp`、`tiio_pli.cpp` 失去了 Qt 间接带来的 `<cstring>`，补上了（单独一个提交）。

**新测试** `tests/core/test_vector_noqt.cpp`：
- 同一个文件编进无 Qt 构建的核心测试（也在 iPad 模拟器里跑）和 Qt 构建的 toonzlib 测试（那里 main 初始化 image 和 colorfx，与程序一样），各自对同一张校验和表比较。两边都通过，就是逐字节相同。
- 校验和表按平台分开：macOS 和 iPad 模拟器用 skia-pack，Linux 用 vcpkg 的 Skia，两边是不同的 Skia 构建，画面不同。118 项里画面的 68 项不同，矢量数据和写出的文件那 50 项两平台相同。没有表的平台跳过这组测试。
- 内容：
  - 交叉的闭合笔画算出区域，用纯色和 colorfx 的区域样式填充；纯色、点划线中心线和 colorfx 的描边样式；Skia 画出来，两种缩放。
  - 读参考工程全部 pli：调色板、帧列表、每帧的笔画和区域，每一帧按包围盒画出来。Qt 构建读 15 个，无 Qt 构建读 14 个。
  - 带创建者把 pli 写回，写出的字节，再读回创建者。
  - 两种图案笔刷，源文件是 pli，栅格图案的帧也由 Skia 栅格化。画在笔画上，也画图标。
  - 8 个线程同时读、画全部 pli，结果与单线程逐项相同。
  - 只在无 Qt 构建里：读 `vec_styles.pli` 抛出 "Unknown color style id"，既不崩溃，也不交回半成品。toonzlib 的样式进来以后，这条要改成"能读出"。
  - 表里的每一项都检查到了。
- 同一个测试换上 8d-0 的库（`ab/phase2/d8/`）：118 项全部与 8d 相同，所以 Qt 构建本身没有变。

**ThreadSanitizer。**
- 无 Qt 核心测试的 TSan 构建（Debug），配上了 Skia。跑法写进了 `tests/README.md` 的 Sanitizers 一节。
- 8 线程那个测试报出 17 处、三个地方的数据竞争，都是老代码，修法和摘要在单独的提交里（照决定，这是第 9 步提前的一小块）：
  - 笔画 id 的全局计数器：真问题，已知问题第 33 条，已修复，发布说明草稿里提了；
  - `TBigMemoryManager::instance()` 和它的分配统计；
  - `getInstanceCounter` 的双重检查。
- 修完以后，79 个测试在 TSan 下没有报告，多线程的那两个重复跑五遍也没有。
- Debug 构建里矢量测试的校验和也与表相同。

**LeakSanitizer 的抑制规则**：8d-0 新加的那一条（`QString::localeAwareCompare_helper`）像别的条目一样带注释：不是我们的代码，是 Qt 留着排序器的一次性分配。

**CI**（只改了文件，见 8.15 的未验证事项）：
- `skia_pack.sh` 多认 `iosSim-x64`。它的摘要取自 2026-11-08 与 x64 包一起下载的那个文件；x64 包的摘要与 GitHub 记录的相同，这个包没有与 GitHub 的记录核对过。
- macOS-noqt 作业缓存并下载 iOS 模拟器的包。
- `noqt_test.sh` 多一个 iOS Skia 目录的参数，Qt 检查也查 colorfx 和 image。
- `run_ios_noqt.sh` 读三张清单，加上 tnzcanvas、tnzskia、colorfx、从源码编的 LZ4，宏照桌面的苹果构建（`MACOSX`、`i386`、`__MACOS__`）。原来没有 `i386`，像素通道的顺序就不对；那时的测试不画画，所以没有暴露。boost 的头最后才搜索。

**结果（x86_64 macOS）。**
- Qt 构建：526 个测试通过，golden 在内。
- 与 8d-0 的应用包对照：单线程和 8 线程的 554 帧、OpenGL 退路单线程的 277 帧逐字节相同。这是改竞争之后的最终状态。
- 无 Qt 构建：三道检查通过（13 个库文件都不链接 Qt），166 个测试通过。
- iPad 模拟器：78 个测试通过。
- ThreadSanitizer：79 个通过，没有报告。

**结果（Linux 虚拟机）。**
- 全部目标编译通过（补了上面那两个 `<cstring>`）。
- 清洁剂构建 499 个测试里 498 个通过，失败的仍是 `golden_fx_sweep_font_a`；新的矢量测试和 8 线程测试在 ASan、UBSan、LSan 下都通过。
- GL 画布 32 个通过；无 Qt 构建 166 个通过，用的是 Linux 的表。
- 8 线程渲 28 个场景：与 8d-0 的清洁剂构建对照，ASan、UBSan 设成遇到报告就停，没有报告，277 帧逐字节相同。

### 8.15 第 8 步整体（2026-11-19）

第 8 步拆成 8a、8b、8c、8d-0、8d，见 8.10 到 8.14 节。合起来：
- 核心对 Qt 的依赖只剩下 `*_qt.cpp` 里的包装。
- 桌面 GL 在 tnzglview 里，tnzcore 和 colorfx 不链接 GL。
- 矢量图、样式、colorfx 和 pli 读写器不带 Qt，也不带 GL，在 macOS、Linux 和 iPad 模拟器上由 Skia 画出来，与桌面的 Qt 构建逐字节相同。
- 每一子步都验证过默认路径不变：golden、1 和 8 线程渲染、GL 退路单线程、存进文件的字节和界面文字的对照、Linux 虚拟机全量构建加清洁剂。

**人工验收清单**在 8.6 节，一份：6a 的第 1 到 6 条，加 8c 并进去的第 7 到 11 条（viewer、图标、工具的中心线、tnzext 的 GL、tcleanup 和 tconverter）。留给用户群试用。第 8 步其余的子步没有新的人工项：8d 的变化都在测试和对照里。

**iPad 待办**（核心在 iPad 上跑到时要处理的，第 8 步记下的）：
- 没有装 `TGLView` 的程序，GL 入口什么都不画（Q8-C）。iPad 上图标和图案笔刷都由 Skia 画，与桌面的 GL 路径不同；8d 的测试证明它与桌面的 Skia 路径相同。
- toonzlib 的样式（纹理、MyPaint、两种图像样式）随 toonzlib 的迁移进来。在那之前，读不了用这些样式的关卡：读的时候抛出 "Unknown color style id"，有测试钉住。
- 内容历史里的日期只有英文月份名（8d-0）。桌面按系统语言环境写；iPad 壳要不要按语言环境写，那时再定。
- 新建调色板的页名是英文的 "colors"，要由壳注入数据翻译服务（第 7 步）。
- 没有回收站，没有 LZO（tlv 的帧读不了，LZO 服务要由第 13 步接上链接库的实现）。
- 没有读写影片的格式（gif、mp4、webm、apng、mov）：第 13d 步起它们由桌面的宿主经 ffmpeg 注册（决定 Q13-B 的 (c)），iPad 要注册自己的 VideoToolbox 格式。
- LZO 是 `thirdparty` 的 minilzo 2.03，压出的 tlv 字节与 macOS、Linux（2.10）不同，文件互通（已知问题第 73 条）。可选：放进 2.10 的 minilzo 让各平台一致，要所有者同意下载（2026-12-02 的决定）。
- 只测过模拟器（x86_64）；真机（arm64）只编译链接过。
- 新建网格（Plastic 的网格化，`buildMesh`）在 iPad 上不可用：它用 GLU 的细分器，第 12c 步起在 `tnzglview` 里（决定 Q12-C 的 (b)）。需要时按 (a) 把 SGI 细分器的源码放进 thirdparty（GLU 和 Mesa 用的是同一份，预期网格逐位相同，`MeshBuilder.BuildsTheSameMesh` 钉住了结果）。打开、渲染已有网格的场景不受影响。

**未验证事项。**
- **CI 没有跑过第 8 步。** workflow 只改了文件，分支没有推送。推送后第一件事是看 macOS-noqt 作业：
  - GitHub 的 macos-15-intel runner 上找不找得到 iPad 模拟器的运行时（本机只装了 iOS 15.5 的）；
  - iOS 模拟器的 Skia 包能不能下载，摘要对不对。
- **Windows 是盲改的。** Windows 的 workflow 只在推送到 master 或 PR 时自动跑，所以加了手动触发（`workflow_dispatch`），推送后手动跑一次。第 8 步改了只在 Windows 上编的 toonzpreview（`TGLView::install()`）和 tnzglview 的 Windows 链接，导出宏在 tnzglview 里也没有按 Windows 的需要细分（8c）。没有 Windows 的表，矢量测试在那里跳过。
- **桌面应用只能人工验收**：viewer 的绘制经接缝走，8.6 节的清单还没有人做过。

---

### 8.16 第 1 到 8 步合入之后的第一轮 CI（2026-11-19）

第 1 到 8 步整理成 32 个提交，与工具方案的分支一起合进 `nexttoonz/phase0`（合并提交 `c2dc224d6`）并推送。Linux 的三个作业、Sanitizers、macOS x86_64、macOS-noqt（iPad 模拟器里 78 个测试）都通过。没通过的三处：

**Fixture Guard（run 44652941799）。** 它对这次推送里的 `69e16bef7`（8d 的代码提交）报错：这个提交改了 `test_vector_noqt_hashes_linux.inc` 和 `test_vector_noqt_hashes_macos.inc`，提交信息里没有 `Fixtures-Update:`。这个提交早于夹具保护的规则（规则和它在同一次合并里进来），所以只此一次，不改写历史。手动触发的整树检查（run 44653075161）通过。以后改这些表的提交都带 `Fixtures-Update:` 尾注，本地由 `tools/setup-hooks.sh` 装的钩子先查。

**Windows（run 44652960368，手动触发，Phase 1 之后第一次跑）。** 停在三处，都是本机编不到的：
- `tnzglcanvas.dll` 缺 12 个 GLU 符号：MSVC 构建只设了 `GL_LIB`（`opengl32.lib`），没有 `GLU_LIB`，Phase 1 的这个库在 Windows 上没链 GLU。照 tnzglview 的做法按名字链 `glu32.lib`。
- `tstring.cpp`：8a 不带 Qt 的 `toDouble` 用了 `newlocale`、`LC_ALL_MASK`、`strtod_l`，Windows 的 C 库叫 `_create_locale(LC_ALL, "C")` 和 `_strtod_l`。接受哪些文本由前面的检查决定，不变。
- `uncpath.cpp`（只在 Windows 上编）：`QString` 原来经 `tfilepath.h` 拿到完整定义，第 4 步以后那里只有声明，改成自己包含 `<QString>`。

这三处修好之后，Windows 才会往下编到 tnzcore 以后的库，那里可能还有同类问题，要再跑一次才知道。

第二次手动触发（run 44660826672，在 `459d0bac8` 上）证实了这一点：tnzcore 编过了，停在两处链接错误：
- `tnzglview.dll` 缺 7 个符号。这就是 8c 记下的风险：导出宏没有按 Windows 的需要分开。tnzglview 为了导出搬进来的 GL 函数，定义了 `TVRENDER_EXPORTS` 和 `TVECTORIMAGE_EXPORTS`。可是 `tstroke.h`、`tpalette.h`、`tsimplecolorstyles.h` 里 tnzcore 自己的类也用这两个宏，MSVC 于是把它们当成 tnzglview 自己的：函数还能经导入库找到，静态数据（`TStroke::m_classCode`、`TPalette::m_declaration`、两个图案笔刷的 `m_rootDir`）找不到。修法：
  - tnzglview 只定义 `TNZGLVIEW_EXPORTS` 和 `TGL_EXPORTS`（`tgl.h` 那几个头声明的东西只有 tnzglview 定义）；
  - 整个搬进来的 `tofflinegl.h`、`tvectorgl.h`、`tglcanvasbridge.h` 改用 `TNZGLVIEW_EXPORTS`；
  - `drawutil.h` 里搬进来的 `prepareTexture` 和 `drawStrokeCenterline` 用一个新宏 `DVAPI_GLVIEW`，其余仍归 tnzcore。
  - 依据是 macOS 上 `libtnzglview.dylib` 导出的全部符号：每个都对到它的头，tnzcore 和 colorfx 里没有一个是这些头声明的。
- 同一个库里还缺两个 colorfx 的成员（`TSketchStrokeStyle`、`FlowLineStrokeStyle` 的 `drawStrokeOnCanvas`）：colorfx 不导出它的样式类，`colorfx_gl.cpp` 却按具体类直接调用。改成经 tnzcore 的基类 `TSimpleStrokeStyle` 的虚函数调用，不需要导出。
- `nexttoonz_appinfo_probe.exe`（6c 的测试程序）缺 `TSystemQtSemantics::applicationFilePath` 和 `applicationDirPath`：这个内部头的函数 tnzcore 从来没有导出。现在按 `TSYSTEM_EXPORTS` 导出（新宏 `DVAPI_QTSEMANTICS`），头仍然只在核心和测试里用。

在 macOS 和 Linux 上这些宏都是空的，所以这一轮只能证明那两个平台上没有变化；Windows 链不链得过，要等下一次运行。

第四次（run 44663830536 的第二次尝试，在 `d4c77eae8` 上；第一次尝试是 Chocolatey 的 504，与代码无关）编到了测试和 tnzext：
- tnzext.dll 缺 GLU 的 8 个符号（`meshbuilder.cpp` 的细分器）。Windows 上原来是 tnzcore 把 `opengl32.lib` 和 `glu32.lib` 带给所有库的，8c 把 OpenGL 从 tnzcore 拿走以后就没有了。逐个库查了直接调用 GL 和 GLU 的地方：`opengl32` 各库自己都链了；直接用 GLU 的只有 tnzext 和应用（`sceneviewer.cpp`），tnzglview 和 tnzglcanvas 前两轮已经补上。这一轮给 tnzext 和应用都按名字链 `glu32.lib`，应用这一处还没报错，是同一个原因提前补的。
- Qt 5.15.2 的 `qlist.h:915` 用 `stdext::make_checked_array_iterator`。运行器的 Visual Studio 18（MSVC 14.52）的标准库没有它了，Qt 后来的 5.15 版本才加上 `_MSC_VER < 1938` 的条件。触发它的只有两个测试：`test_tlevel_io_qt.cpp` 和 `test_ttranslatabletext_qt.cpp`，它们用 `==` 比较两个 `QStringList`，树里别的代码没有实例化这个比较。上游用同样的 VS 18，是绿的，原因也在这里。在 CMake 里定义宏没有用，Qt 5.15.2 在 MSVC 下无条件地定义它；也不改 thirdparty 里的 Qt 头。所以两个测试改成比较拼接后的文本。
- 测试里的 POSIX：
  - `test_tfilepath_qt.cpp` 屏蔽标准错误时用的 `dup`、`dup2`、`open`、`close`，Windows 上从 `<io.h>` 来，空设备是 `NUL`；
  - `test_tcontenthistory_qt.cpp` 的 `setenv`、`unsetenv` 在 Windows 上用 `_putenv_s`；
  - `test_tsmartpointer.cpp` 的 lambda 改为默认捕获（MSVC 不隐式捕获 `rounds`）。
- `legacy_tsystem.cpp`（旧 tsystem 的副本）的 Windows 分支本来就对不上 UNICODE 构建。它只给 `test_tsystem_qt.cpp` 用，而后者整个在 `#ifndef _WIN32` 里。所以在 Windows 上不编它：**这些与旧 tsystem 比较的差分测试只在 macOS 和 Linux 上编译。**

照所有者的时间盒，这是 Windows 的最后一轮。下一次运行如果仍然是红的，剩下的问题记在这里和计划的待定事项里，不再追：Windows 不是产品目标，它的 CI 不阻塞。

第五次（run 44670363369，在 `78ed1ce07` 上）：**所有的库和程序都编过并链过了**，剩下的全在测试里，三类：
- `nexttoonz_core_tests.exe` 链接缺 `renumberFidsWithQt` 和 `renumberFidsWithoutQt`：`test_tlevel_io_qt.cpp` 比较它们的测试体没有按 `_WIN32` 排除，它们自己在 Windows 上却不编；
- toonzlib 测试的 `test_d0_io.cpp` 里还有一处 `QStringList` 的 `==`，又碰到 `qlist.h` 的 `stdext`；
- `test_style_canvas.cpp:175`：局部变量叫 `small`，Windows 的 `rpcndr.h` 有 `#define small char`，那一行就成了 `std::vector<std::string> char = …`；后面 `count` 的报错都是它引起的。

**决定（2026-11-20，所有者委托主会话拍板）：Windows 的 CI 不编测试。** 照时间盒不再逐个追。Windows 的 CI 回到它在计划里的角色，只回答"产品能不能在 Windows 上构建"：`workflow_windows.yml` 配置时传 `-DWITH_TESTS=OFF`（`WITH_TESTS` 是我们自己的选项，关掉以后不加 `tests` 目录；树里别的地方不依赖它）。不再改测试源码。上面三类剩余项记在计划的待定事项"Windows 上的测试可移植性"里；改完这三类，后面可能还有没编到的测试。Windows 不是产品目标，它的 CI 不阻塞。

**macOS arm64（run 44652941765）。** toonzlib 测试里 `VectorWithoutQt` 的四个测试失败：矢量测试的 macOS 校验和表是 x86_64 上生成的。日志里有每一项的实际值，项名都对得上：
- 不同的有 70 项：68 个画面项（Linux 与 x86_64 本来就不同的那些，一个不少），加上 `regions/computed`、`regions/filled` 两个数据项；
- 其余 48 个数据项与 x86_64 相同，包括每个 pli 的读取、写出的文件和调色板。

那两项哈希的是测试自己生成的三个圈（`cx + r*cos(a)`）求出的区域、再填色以后的笔画控制点和区域，取的是 double 的原始位。arm64 的 clang 默认把乘加合成一条 FMA，结果的末位会不同。本机在测试的生成函数里用 `std::fma` 模拟，哈希变了，但没有变成 arm64 的值，可见库内部的浮点运算也有同样的差别。本机没有 arm64，证明不了区域的结构相同，所以照下面的决定拆开：
- 结构项 `regions/computed/structure`、`regions/filled/structure`：只含整数，即笔画数、每条笔画的样式和点数、区域数，以及每个区域（含子区域）的样式和围成它的边（哪条笔画、哪个方向、什么样式）。放在所有平台共用的新表 `test_vector_noqt_hashes_common.inc` 里，三个平台必须相同。本机用 `std::fma` 扰动坐标时它们不变，`exact` 两项则变了。
- 原来的两项改名为 `regions/computed/exact`、`regions/filled/exact`，按平台，值不变。Linux 和 macOS x86_64 的这两项本来就相同，差别只在处理器。
- 新表 `test_vector_noqt_hashes_macos_arm64.inc`：那 70 项取 CI 日志里的实际值，其余与 x86_64 相同；结构项按定义用 x86_64 本机的值。下一轮 CI 里，如果 arm64 的结构项不同，测试会失败并打出实际值，那就是真 bug。
- 测试多了一个开关 `NEXTTOONZ_HASHES_FILE=<文件>`：每个测试把它的校验和按表的格式追加进这个文件。macOS 的 workflow 在测试失败时把它作为产物上传，以后新平台的表可以直接从 CI 拿。说明在 `tests/README.md` 里。
- iPad 模拟器在 Apple 芯片的 Mac 上（arm64）会用到 arm64 的表，但那里用的是 iOS 的 Skia 包，没有验证过。CI 的 iPad 作业在 Intel 运行器上，用 x86_64 的表。

### 8.17 第 9a 步实际做成的样子（2026-11-20）

tnzcore 里三处线程相关的小地方换成标准库，线程行为不变。

- **`TThread::isMainThread()`**（`threadmessage.cpp`）：以前比较 `QThread::currentThread()` 和静态初始化时记下的那一个，现在比较 `std::this_thread::get_id()` 和静态初始化时记下的 id。主线程照旧是运行静态初始化的那个线程。原来那个导出的全局变量 `MainThread` 树里没有别人用，去掉了。
- **`TSystem::sleep`**（Windows）：macOS 和 Linux 从第 6a 步起已经用 `std::this_thread::sleep_for`（`tsystem.cpp`）。Windows 上它还在 `tsystem_qt.cpp` 里，经一个永远是空指针的 `dynamic_cast` 调用 `QThread::msleep`（已知问题第 35 条），现在也改用 `sleep_for`。盘点时以为三个平台都是这样，实际只有 Windows。`getProcessorCount` 在 macOS 和 Linux 上也早就不用 Qt 了；Windows 上照旧是 `QThread::idealThreadCount()`，这一步不动它。
- **`TMetaImage` 的读写锁**（`tmetaimage.h`，公共头）：`QReadWriteLock` 换成 `std::shared_mutex`。`Reader` 和 `Writer` 原来是 `QReadLocker` 和 `QWriteLocker` 的子类，现在各自持有一个 `std::shared_lock` 和 `std::unique_lock`，构造时上锁、析构时解锁。锁是第一个成员，所以照旧先上锁、再复制对象列表。树里没有人调它们继承来的 `unlock()`、`relock()`，接口上的差别不影响调用者。两者都不可重入，与 `QReadWriteLock` 的默认模式相同。
  - 有一个差别：有写者在等时，新来的读者等不等。Qt 和 macOS 的 libc++ 都让新读者等，写者不会饿死；Linux 上 libstdc++ 的 `shared_mutex` 用 pthread 的读写锁，默认读者优先。这只在争用下影响谁先拿到锁，不影响结果。用它的是助手工具和 tzm 读写器，争用很少。

**新测试**（`tests/core/test_tthreadmain.cpp`，Qt 构建的核心测试）：主线程判断（主线程是、`std::thread` 里不是）；`TMetaImage` 两个读者可以同时持有；读者持有时写者等待；写者持有时读者等待。

**结果（x86_64 macOS）。** 全部测试 531 个通过（新加 4 个）；28 个场景各用 `-nthreads 1` 和 `8` 渲染，554 帧与改动前（`37fdccdcc` 的应用包）逐字节相同；无 Qt 构建三道检查通过，167 个测试，iPad 模拟器里 78 个。

**结果（Linux 虚拟机）。** 全部目标编译通过；504 个测试里 503 个通过，失败的仍是只在虚拟机里失败的 `golden_fx_sweep_font_a`；GL 画布 32 个、无 Qt 构建 167 个通过。

### 8.18 第 9b 步实际做成的样子（2026-11-20）

**派发器。** `tthreadmessage.h`（本来就不带 Qt）里加了接口 `TMainThreadDispatcher`，有三个方法：
- `post(task)`：以后在主线程上执行，同一个线程投递的按顺序执行；
- `isMainThread()`；
- `waitUntil(done)`：在主线程上等到 `done()` 成立，等的时候照样执行投递来的工作，Qt 的实现里还处理所有事件。

`TThread::setMainThreadDispatcher` 安装，`TThread::mainThreadDispatcher()` 取。没有安装时用内置的那个：工作在投递的线程上立刻执行；它的 `waitUntil` 在每次执行完投递的工作后醒来，另外每 5 毫秒再看一次。

**`TThread::Message` 经派发器投递。** 行为不变：
- 在主线程上 `send()` 和 `sendBlocking()` 立刻执行 `onDeliver()`；
- 别的线程上 `send()` 投递一个副本，在主线程上执行完删掉；
- `sendBlocking()` 投递以后等到执行完才返回（`onDeliver()` 抛异常时也放发送方走，异常照旧在主线程上抛出）。

`threadmessage.cpp` 不再带 Qt，进了无 Qt 构建（tnzcore 不用 Qt 的源文件 78 个），它的测试也在 iPad 模拟器里跑。

**Qt 的派发器**（Q9-A，`threadmessage_qt.cpp`，只在 Qt 构建里编，第 20 步搬出 tnzcore）：
- 还是 `tthreadp.h` 里的 `TThreadMessageDispatcher` 那个 QObject，现在实现上面的接口。`TThread::init()` 照旧在主线程上建它，并装为派发器。
- `post` 是 `QMetaObject::invokeMethod(this, task, Qt::QueuedConnection)`，在主线程的事件队列里放一个 `QMetaCallEvent`，与原来的排队信号是同一种事件，排在已有事件之后。
- `sendBlocking` 等投递完，等价于原来的 `Qt::BlockingQueuedConnection`。
- `waitUntil` 照 `TRenderer` 今天的写法：`processEvents(AllEvents | WaitForMoreEvents)`，直到条件成立。条件变真时必须有事件把它叫醒，投递一个空任务就行。`TRenderer` 改用它在第 10 步。

**与原来不同的一处。** 不调 `TThread::init()` 的程序（tconverter、tcleanup、单测）原来根本没有派发器：在别的线程上 `send()` 会碰到空指针。现在落到内置的那个，在发送的线程上立刻执行。这一条写进了发布说明（`doc/nexttoonz_phase2_release_note.md` 的"行为的变化"）。

**新测试。**
- `test_tthreaddispatcher.cpp`，两种构建和 iPad 都跑，6 个：
  - 没有派发器时在投递的线程上立刻执行；
  - 主线程上立刻送达，不经派发器；
  - 8 个线程各发 200 条，在主线程上按各自的顺序送达，每个副本都删掉了；
  - `sendBlocking` 在主线程送达之前不返回；
  - 内置派发器的 `waitUntil` 被投递的工作叫醒。
- `test_tthreaddispatcher_qt.cpp`，Qt 构建，4 个：
  - 用真的 Qt 派发器，自己建 `QCoreApplication`，用完删掉，`TSystemNoQCoreApplication` 仍然看不到它；
  - 事件循环跑之前没有送达，跑之后按各发送方的顺序送达；
  - 投递的工作排在已有事件之后；
  - `sendBlocking` 加上 `waitUntil`；
  - `TThread::init()` 装上的是 Qt 派发器。

**ThreadSanitizer（Q9-D）。** 本地的 Qt 加 TSan 构建在检出根下的 `build/tsan-qt/`（RelWithDebInfo，`-fsanitize=thread`；`tests/README.md` 的 Sanitizers 一节写了怎么建、怎么跑）。
- Qt 构建的核心测试 240 个、toonzlib 测试 147 个在 TSan 下全过，没有报告。
- tcomposer 用 `-nthreads 8` 渲 28 个场景，报告全在我们自己的老代码里。没有一个落在派发器或 `TThread::Message` 上，也没有一个在 Qt 内部，所以不需要 Qt 的 suppressions 文件。
- 37 对冲突的位置，照所有者的原则处理：
  - **修了**（只加锁或改 `std::atomic`，单线程行为逐字节不变，单独一个提交）：
    - `MovieRenderer::Imp::saveFrame` 在放开互斥锁以后读 `m_toBeAppliedGamma[frame]`，别的线程同时在锁里往这张表里插（已知问题第 36 条）；
    - stdfx 的 `ino::log_enable_sw` 的两个静态开关（第 37 条）。
  - **只影响剖析的**：`TStopWatch::global` 的计时器，几个渲染线程同时 start、stop。标志和时间字段都在竞争，不是一行 atomic 能修的，记为第 38 条，不加抑制。
  - **要改结构或语义不确定的**，记为已知问题，列进第 10 步，第 9 步不动：
    - `TStageObject` 的位置缓存：`getPlacement`、`computeLocalPlacement`、`invalidate`，以及其中 `TAffine` 的复制，次数最多，第 39 条；
    - fx 缓存：`ResourceBuilder::build`、`TPredictiveCacheManager`、`TCacheResource`，第 40 条；
    - 动画调色板的当前帧：`TPalette::getFrame`/`setFrame` 和 `TLevelColumnFx::applyTzpFxs`，第 41 条；
    - stdfx 的 bokeh 线程和 `ParticlesManager::data`，第 42 条；
    - Plastic 的 SuperLU 求解（`dpanel_bmod`、`dcolumn_dfs`），第 43 条。
  - **线程池自己的**：`ExecutorImp::refreshAssignments` 对 `Worker::takeTask`，第 44 条。由 9c 处理，它重写的正是这段，characterization 测试先钉住。
- `toonz_raster_basic` 在 TSan 下 40 分钟没渲完，超时，不是报错。
- 修了两处以后重渲：这两对冲突不再出现，也没有新的冲突对出现（37 对变成 34 对，少的第三对是线程池那一对，它是偶发的，只在第一轮里出现过一次）；554 帧在 1 和 8 个线程下与改动前逐字节相同，541 个测试、无 Qt 173 个、iPad 84 个都通过。

**结果（x86_64 macOS）。** 全部测试 541 个通过（新加 10 个）；28 个场景 × `-nthreads` 1 和 8，554 帧与改动前（`37fdccdcc`）逐字节相同；无 Qt 构建三道检查通过，173 个测试，iPad 模拟器里 84 个。

**结果（Linux 虚拟机，含上面两处竞争的修复）。** 全部目标编译通过；514 个测试里 513 个通过，失败的仍是 `golden_fx_sweep_font_a`；GL 画布 32 个、无 Qt 构建 173 个通过。

### 8.19 第 9c 步之前：线程池的 characterization 测试（2026-11-20）

照决定，9c 动手之前先把线程池今天的行为钉住，在旧实现（Qt 的 `QThread`、`QWaitCondition`、`QMutex`）上跑通，单独提交。测试是一个独立的程序 `tests/thread/`（`nexttoonz_thread_tests`，标签 `thread`）：它的 `main` 自己建 `QCoreApplication` 并调 `TThread::init()`；`Executor::shutdown()` 对整个进程有效，那条测试排在最后，ctest 下每条测试各在自己的进程里跑。

12 条测试，钉住的是：
- 同一个执行器的任务按调度优先级执行，同优先级的按加入顺序；默认一次只跑一个（`maxActiveTasks` 为 1）；
- `setMaxActiveTasks(2)` 时同时最多两个；非正数表示不限；
- `setMaxActiveLoad(100)` 时，负载 60 的任务同时只跑一个，负载 50 的同时跑两个；
- `removeTask`：排队的任务立刻在调用线程上收到 canceled，从队列里拿掉、不会执行；正在跑的只收到 canceled，照样跑完；别的执行器的任务不受影响；
- `cancelAll`：先给正在跑的发 canceled，再按队列的存放顺序给排队的发（同优先级的后加入的在前），都在调用线程上；别的执行器的任务不受影响；
- 专用的常驻线程：任务做完以后线程睡着等，下一个任务还是它来做；别的执行器的任务不会交给它；
- started、finished 在工作线程上、紧挨着 `run()` 前后发出；任务自己的槽（排队连接）在主线程上收到；
- `run()` 抛异常时发 exception，不发 finished，exception 在 finished 应该出现的位置发出；执行器接着做下一个任务；
- `runningPriority()`：工作线程的调度策略和优先级，与 `QThread::setPriority()` 在线程里设出来的完全相同。macOS 上 7 个级别分别是 SCHED_OTHER 的 15、20、25、31、36、41、47（Q9-C：9c 照这张映射做，测试用 Qt 自己设的值作参照，所以 9c 之后照样有效）；
- `shutdown()`：先给正在跑的发 canceled，再给排队的发 canceled（同优先级的后加入的在前）、不再执行它们，最后给正在跑的发 terminated，都在调用线程上；正在跑的不被打断，跑完照样发 finished。

**测试先查出一个崩溃**（已知问题第 45 条，已修复，单独一个提交）：专用常驻线程在它的执行器析构以后退出时，没有从线程池的工作线程表里删掉自己。之后任何执行器的 `cancelAll()`、`removeTask()`，以及 `shutdown()`，都会读到已经释放的内存。应用里样本查看器和图标生成器用专用线程，关掉一个样本查看器面板以后，取消图标、渲染时，以及退出时，都可能崩溃。修法是线程退出前在它本来就持有的互斥锁里把自己从表里删掉。专门的测试在修之前 8 次崩 5 次，修之后 0 次。

**结果。** 修了第 45 条之后，整个程序连跑 40 次全过，ctest 下 12 条都过，TSan 构建下也都过。

**TSan 看不见 `QMutex`。** 旧线程池在 TSan 下报了 64 次，几乎全在 `tthread.cpp`，访问的都是在过渡互斥锁里的数据。过渡互斥锁是 `QMutex`，Qt 没有插桩，TSan 看不见它的加锁，所以这些多半是误报。这是 9c 的基线：9c 换成 `std::mutex` 以后，TSan 就能判断线程池了。

由此回头看 8.18 节记的老竞争：
- 第 40 条（fx 缓存）、第 42 条里 `ParticlesManager::data` 的那一处、第 44 条（线程池）的数据都在 `QMutex` 里，多半是误报，已在已知问题里注明；
- bokeh 的线程靠 `QThread` 和 `QWaitCondition` 交接数据，也一样；
- 其余几条或者在 `TThread::Mutex`（标准库的锁，TSan 看得见）里，或者根本没有锁，是真的：第 36 到 39 条、第 41 条、第 43 条。

### 8.20 第 9c 步实际做成的样子（2026-11-20）

线程池（`tthread.cpp`）的内部换成标准库。`Runnable` 仍是 QObject，信号、槽和 `runningPriority()` 返回 `QThread::Priority` 都不变，自己的枚举放到 9d。8.19 节的 characterization 测试一字未改，全部通过。

**换了什么。**
- **工作线程**：`QThread` 换成脱离的 `std::thread`。它从 `run()` 返回以后，在过渡互斥锁里把自己从工作线程表里删掉，再在锁外删掉自己（这时可能放掉任务和 `ExecutorId` 的最后一个引用，而 `ExecutorId` 的析构要加锁）。以前是 `QThread` 的 finished 信号排队到主线程，由 `onTerminated()` 删。第 45 条的修法因此推广到了所有退出路径。
- **过渡互斥锁**：`QMutex` 换成 `std::mutex`。工作线程睡眠用的 `QWaitCondition` 换成 `std::condition_variable`，等待改成带条件的循环（有任务或被放走才醒），虚假唤醒不会让线程提前退出。以前的 `QWaitCondition` 没有这层保护。
- **任务队列**：`QMultiMap` 换成 `std::multimap`。插入时放在同优先级已有任务的前面，与 `QMultiMap::insert()` 相同，所以正向、反向遍历的顺序都没变；cancelAll 的顺序测试钉住了这一点。`QMultiMap::remove(key, value)` 照原义实现。
- **`ExecutorImpSlots` 去掉了**：它是为了让线程在主线程上创建（`QThread` 的规矩），把"重新分配任务"做成一个信号，主线程上直接执行，别的线程上排队到主线程。`std::thread` 在哪个线程上都能创建，现在 `addTask()`、`takeTask()` 在当时所在的线程上、在锁里直接重新分配。新的工作线程因此起得早一些（不用等主线程处理事件），任务的顺序和结果不变。`Executor::init()` 不再需要 `QCoreApplication`，但任务的信号要投递到主线程，仍然需要。
- **线程优先级**（Q9-C）：`setCurrentThreadPriority()` 照 Qt 5.15 的 `QThread::setPriority()` 做，映射表写在代码注释里。
  - macOS 和 Linux：保留线程原来的调度策略，按 `(优先级 - 最低) × (max - min) / TimeCritical + min` 缩放到该策略的范围。有 `SCHED_IDLE` 的系统（Linux）上，最低档是 `LowestPriority`，`IdlePriority` 直接设成 `SCHED_IDLE`，失败时退到最低优先级。
  - macOS 上 `SCHED_OTHER` 的 7 档是 15、20、25、31、36、41、47。
  - Windows：`SetThreadPriority`，7 档对应 `THREAD_PRIORITY_IDLE` 到 `_TIME_CRITICAL`（只编过，没有在 Windows 上跑）。

**ThreadSanitizer。** 线程池的锁换成标准库以后，TSan 能判断它了。
- 线程池的测试：改之前 64 次报告，改之后 2 次。这 2 次是 Qt 排队信号的参数交接：发信号的线程复制参数，收的线程读，中间由 Qt 的事件队列和它的 `QMutex` 排序，TSan 看不见。按 Q9-D 记进新的 `tests/tsan_qt.supp`（与 `lsan.supp` 并列，带注释，只放 Qt 内部的同步）；加上它以后是 0 次。
- Qt 构建的核心测试 240 个、toonzlib 测试 147 个：0 次。
- tcomposer `-nthreads 8` 渲 28 个场景：`tthread.cpp` 里 0 次。其余的报告对数与 9c 之前相同，都是已经记下的老问题（第 38、39、41、43 条；不同轮次采样到的行号对有出入）。
- 第 44 条（线程池的 `refreshAssignments` 对 `takeTask`）因此判为"TSan 复核后不成立"：那是旧的 `QMutex` 造成的误报。
- 第 40 条和第 42 条里的锁不在第 9 步的范围内（tnzbase、stdfx，第 10 步），用一次不提交的实验复核：只在 TSan 构建里，把 fx 缓存（`TFxCacheManager::Imp`、`TPredictiveCacheManager::Imp`、`TCacheResource`）和 `ParticlesManager` 的 `QMutex` 换成 `std::mutex`、`QMutexLocker` 换成 `std::unique_lock`，28 个场景 8 线程重渲。
  - 这些位置的报告一对都没有了：第 40 条和第 42 条里 `ParticlesManager` 的那一处也判为"TSan 复核后不成立"。
  - 改动随即从提交里还原。
  - 第 42 条的 bokeh 靠 `QThread` 和 `QWaitCondition` 交接，换起来要改结构，仍记为"多半是误报，未复核"，等第 10 步。
  - 真的老竞争剩下第 38、39、41、43 条。

**结果（x86_64 macOS）。** 全部测试 553 个通过；characterization 测试整个程序连跑 40 次全过；28 个场景 × `-nthreads` 1 和 8，554 帧与改动前（`37fdccdcc`）逐字节相同；无 Qt 构建三道检查通过，173 个测试，iPad 模拟器里 84 个（`tthread.cpp` 进无 Qt 构建在 9d）。

**结果（Linux 虚拟机，ASan、UBSan、LSan）。** 第一次在虚拟机里跑时，41 个测试失败：线程池的测试，以及每个 golden 场景（tcomposer）。都是 `refreshAssignments` 里的同一个段错误。原来的循环从队尾往前走，把 `--it` 写在 for 的递增部分，所以最后一次在条件检查之前执行。队列被刚才的 erase 删空时，这是对空 map 的 `end()` 做 `--`；走到头时，是对 `begin()` 做 `--`。`QMultiMap` 容得下这两种情况，`std::multimap` 是未定义行为：macOS 的 libc++ 碰巧没事，Linux 的 libstdc++ 崩了。`takeTask` 里也有同样的写法。改成在每一轮开头往前走一步，并以 `it != begin()` 为条件，访问的顺序不变。改了以后：全部目标编译通过；526 个测试里 525 个通过，失败的仍是 `golden_fx_sweep_font_a`，线程池的 12 条测试都过；GL 画布 32 个、无 Qt 构建 173 个通过。macOS 上重跑 553 个测试、554 帧和 TSan 下的线程池测试，结果同上。

### 8.21 第 9c 步之后：`shutdown()` 等工作线程退出（2026-11-20）

照第 10 节的决定：
- **计数**：线程池在过渡互斥锁里数活着的工作线程。线程启动时加一；退出时先从工作线程表里删掉自己、再删掉自己，最后才减一。所以计数为 0 时，已经没有工作线程会再碰任何东西。
- **`shutdown()`**：发完 canceled 和 terminated、处理完一遍事件以后，经派发器的 `waitUntil` 等计数归零。一个辅助线程每 50 毫秒投递一个空任务，把等待叫醒；它在 `shutdown()` 返回之前就 join 掉了。5 秒以后照旧返回，并在标准错误上记一行剩余线程数。
- **睡着的专用线程**：以前它们一直睡到自己的执行器析构。现在 `shutdown()` 把它们从执行器的睡眠表里拿出来、叫醒放走。为此工作线程记下自己在哪个执行器的睡眠表里，执行器以后析构时也就不会再碰到已经删掉的线程。
- `Executor::liveWorkerCount()` 给测试和日志用。执行器析构不等，语义不变。
- **谁调 `shutdown()`**：树里只有应用的 `MainWindow::closeEvent`。tcomposer、tconverter、tcleanup 和农场的程序都不调，它们的退出路径不变；554 帧的对照照样逐字节相同。

**测试。** shutdown 那条测试改成：
- 先让一个专用执行器的线程睡着，再让一个任务卡在门闩上；
- `shutdown()` 开始等的时候，由一个计时器（事件）放开门闩；
- `shutdown()` 返回时，那个任务已经跑完并发了 finished，活着的线程数为 0（睡着的专用线程也退出了），等了约 0.1 秒，远不到 5 秒。

超时那条路径没有自动测试：`shutdown()` 一个进程只能调一次，而这个程序整个跑时所有测试在同一个进程里。

**结果。** 线程池的测试整个程序连跑 30 次全过，TSan 下也全过，0 次报告；全部测试 553 个通过；28 个场景 × `-nthreads` 1 和 8，554 帧与改动前逐字节相同；无 Qt 构建 173 个、iPad 模拟器里 84 个。Linux 虚拟机（ASan、UBSan、LSan）：526 个里 525 个通过（照旧只有 `golden_fx_sweep_font_a`），线程池的测试都过；GL 画布 32 个、无 Qt 构建 173 个通过。

### 8.22 第 9d 步实际做成的样子（2026-11-20）

`TThread::Runnable` 不再是 QObject，`tthread.h` 不再包含 Qt，线程池（`tthread.cpp`）进了无 Qt 构建和 iPad。

**核心的 `Runnable`。**
- 原来的五个信号换成五个私有虚函数 `notifyStarted()`、`notifyFinished()`、`notifyException()`、`notifyCanceled()`、`notifyTerminated()`，默认什么都不做。线程池在原来发信号的同一位置、同一线程、同一把锁里调用它们：started 和 finished 在工作线程上紧挨着 `run()` 前后，`run()` 抛异常时用 exception 代替 finished；canceled 和 terminated 在取消或关闭的那个线程上。
- `runningPriority()` 返回自己的枚举 `TThread::Priority`。各值与 `QThread::Priority` 相同，`tthread_qt.cpp` 里用 `static_assert` 钉住。
- 原来的 `on*()` 槽只在 Qt 一侧有意义，搬到了 `QtRunnable`。
- `TThread::init()`：核心部分只建线程池。Qt 构建里（`QT_CORE_LIB`，同 Q2 的做法）它还调 `tthread_qt.cpp` 的 `initThreadQt()`：装 Qt 派发器，并登记 `RunnableP`，让它能作排队信号的参数。
- `shutdown()` 里原来的那次 `QCoreApplication::processEvents()`（让排队的槽在 shutdown 里执行）换成：往派发器投递一个记号，等待至少持续到记号执行。Qt 派发器上记号排在已有事件之后，效果相同；没有派发器时立刻执行。

**`TThread::QtRunnable`**（`include/tthread_qt.h`、`common/tcore/tthread_qt.cpp`，Q9-A：放在 tnzcore 的 Qt 一侧，第 20 步搬出去）：
- 一个 QObject 加 `Runnable`，信号和槽与原来的 `Runnable` 完全相同。它实现那五个钩子，在钩子里发对应的信号，信号参数照旧是持有任务本身的 `RunnableP`。
- 连到住在主线程的对象上的信号，照旧排队过去。
- `TThread::toPriority()` 把 `QThread::Priority` 换成新的枚举。

**换了基类的子类。** 用到信号、槽或 `Q_OBJECT` 的 8 个换成 `QtRunnable`，此外只多一行 include：
- tnzbase 的 `RenderTask`、toonzlib 的样式管理器任务；
- toonzqt 的 `IconRenderer`、`SwatchViewer::ContentRender`；
- 应用里的 `FrameCountTask`、`VectorizationSwatchTask`、`MyLocalControllerController`，以及 `tnzcamera.h` 的 `ImageProcessing`。

其余 8 个（农场的 6 个、批处理的 `TaskRunner`、两个声音录制任务）什么信号都不用，留在核心的 `Runnable` 上，一行没改。`FrameCountTask::runningPriority()` 改用 `TThread::LowPriority`。

**测试拆成两部分。**
- 线程池本身：`tests/core/test_executor.cpp`，11 条，不带 Qt。两种构建的核心测试和 iPad 模拟器里都跑。任务经钩子记录事件，测试只调 `Executor::init()`，没有派发器（主线程的工作立刻执行）。shutdown 那条排在这个文件的最后；核心测试里别的测试都不用线程池。
- Qt 一侧：`tests/thread/test_qtrunnable.cpp`，6 条，只在 Qt 构建里。程序自己建 `QCoreApplication` 并调 `TThread::init()`。测的是：
  - 信号在工作线程上发、经排队到主线程上的槽；
  - 抛异常时发 exception、不发 finished；
  - 按名字连到重写的 `on*()` 槽，照旧能用；
  - canceled 排队给另一个对象，如 IconRenderer 之于 IconGenerator；
  - 工作线程的调度参数与 `QThread::setPriority()` 设的相同；
  - 经 Qt 派发器的 shutdown：排队的槽在它里面执行，它也等工作线程退出。

**CI 的目标列表。** 新的测试程序 `nexttoonz_thread_tests` 由 ctest 发现，所以凡是只编一个显式目标列表的地方都要加上它，否则 ctest 会把它当成一个失败的 `nexttoonz_thread_tests_NOT_BUILT`。这样的地方有两处：Sanitizers 作业（`workflow_sanitizers.yml`，在本步的末尾补上了）和 `tools/vm/env.sh` 的 `NT_TARGETS`（那个文件随横向分支进了 `nexttoonz/phase0`，这个分支上还没有，合并时补）。新加测试目标时，这两处要同步。

**人工验收（到里程碑时并进 8.6 节的清单）**，都在应用里：
- 预览：Ctrl+R 和 flipbook，进度条走到头；预览中途取消；
- 渲染：渲染输出的进度和取消；批处理里加任务、跑、停；
- 图标：调色板和关卡条的图标都能生成；滚动时取消的图标后来照样补上；
- 文件浏览器：一个装满关卡的文件夹，帧数一个个出来，中途离开该文件夹不卡；
- 矢量化：矢量化对话框的样例预览；
- 样本查看器（已知问题第 45 条）：开、关样本查看器面板几次以后，再取消图标、取消渲染，不崩；
- 退出（8.21 节）：后台在渲染或生成图标时退出，最多等 5 秒，不崩；没有后台任务时立刻退出。

**结果（x86_64 macOS）。** 全部测试 558 个通过；核心测试和 Qt 一侧的线程测试各连跑 20 次全过；28 个场景 × `-nthreads` 1 和 8，554 帧与改动前（`37fdccdcc`）逐字节相同；无 Qt 构建三道检查通过（tnzcore 不用 Qt 的源文件 79 个），184 个测试，iPad 模拟器里 95 个（线程池的 11 条在内）；TSan 下 Qt 构建的核心测试 251 个、Qt 一侧的线程测试 6 个、无 Qt 构建的核心测试都是 0 次报告。

**结果（Linux 虚拟机，ASan、UBSan、LSan）。** 第一次编不过：`tthread.cpp` 用的 `memset`，原来经 Qt 的头带进 `<cstring>`，去掉 Qt 以后要自己包含，与第 4 步以来的同类问题一样。补上以后全部目标编译通过；531 个测试里 530 个通过（照旧只有 `golden_fx_sweep_font_a`），两部分线程测试都过；GL 画布 32 个、无 Qt 构建 184 个通过。

### 8.23 第 10a 步之前：复现第 41 条（2026-11-20）

照决定，10a 在所有者答复 Q10-A 之前只做复现，不改输出。

**场景。** 三个场景，每个 8 帧：
- 两个 Toonz 栅格关卡：在一个框里，用一个"每帧都有一个关键帧颜色"的样式填满（红、绿、蓝……共 8 种）；关卡设置里一个开抗锯齿柔化（1），一个不开；
- 一个矢量关卡：一个圆，用同样的样式填充。

它们由参考工程生成器加三个场景函数生成，只生成到本机的 `local/scratch/2026-11-20_issue41/project/`，没有进参考工程。生成器的改动存成补丁 `gen_animated_palette.patch`，生成器本身已还原。

**结果**（`37fdccdcc` 之后的现行代码；tcomposer 以 `-nthreads 1` 和 `8` 各渲 5 次，比每帧中心的颜色与该帧关键帧的颜色）：

| 场景 | 1 线程 | 8 线程 |
|---|---|---|
| Toonz 栅格，抗锯齿柔化 1 | 5 次都是每帧都显示第 1 帧的颜色（8 帧错 7 帧） | 4 次同左；1 次 8 帧全显示第 3 帧的颜色 |
| Toonz 栅格，不开柔化 | 全对 | 全对 |
| 矢量 | 全对 | 全对 |

两处的作用都看到了：
- 第 (2) 处：柔化那一步不切帧，单线程就确定地错；
- 第 (1) 处：在锁外读"原来的帧"，让调色板停在别的帧上，所以多线程时错成哪一帧随运行变化。

不开柔化的路径和矢量关卡在锁里切帧，这几次都对。

做的过程中还发现生成器的一个用法陷阱：给 Toonz 栅格关卡改了关卡属性以后再调一次 `sl->save()`，会把 tlv 写成空的，因为帧已经不在内存里。关卡属性存在场景文件里，不需要再存关卡。补丁里已按此写。

修法要不要做、输出变化接不接受，等所有者定（Q10-A）；定了以后，这三个场景连同修好以后的 golden 一起进参考工程（`Fixtures-Update:`）。

### 8.24 第 10a 步：修第 41 条（2026-11-20）

所有者同意修法改变输出（Q10-A，见第 10 节的决定）。分支 `wip/phase2-step10`，从合并了第 9 步的 `nexttoonz/phase0`（`5c4af7bb4`）切出。

**修法**（`toonzlib/tcolumnfx.cpp`）。切帧集中到一个作用域对象 `PaletteFrameScope`：
- 调色板有动画时先上锁，在锁里记下原来的帧、切到要渲的帧；出作用域时切回原来的帧、放锁。第 (1) 处因此修了：原来的帧不会再读到别的线程临时切过去的帧。
- 用它的地方有四处：矢量关卡的绘制、`applyTzpFxs`、最后把颜色表栅格转成彩色栅格的那一步，以及抗锯齿柔化之前的那次转换。最后这处以前根本不切帧，就是第 (2) 处。
- fx 在锁里抛异常时，以前锁一直不放；现在出作用域就放。
- 上不上锁按每次用到的调色板当场判断（`isAnimated()`），不再看 fx 对象上的成员 `m_isCachable`。那个成员几个线程同时写，改成了原子量，只供 `isCachable()` 读（树里没有调用它的地方）。

**参考工程。** 8.23 节的三个场景进了参考工程：`animated_palette_tlv_aa`、`animated_palette_tlv`、`animated_palette_pli`，各 8 帧。生成器补丁原样转正；只加了这三个场景自己的文件，别的场景照规矩没动。

**golden 的出处**（`doc/nexttoonz_cli_ci.md` 5.4 节）：
- 三个场景的基线是本机（x86_64 macOS，Skia 的 skia-pack `m144`）用修后代码 `c417016d4` 渲的，每个场景目录里有 `BASELINE.json`，写了来源、提交、构建选项、确定性级别（`exact`）、理由和批准。
- 对照图在 `doc/review/phase2/step10a/`：修前单线程（8 帧都是红色）、修前 8 线程的一次（8 帧都是蓝色）、修后三个场景。
- 交叉验证：推送后看 Linux（gcc、clang）和 macOS arm64 作业的 golden 在容差内通过。按平台的哈希清单（`hashes.<平台>.json`）要等 5.4 节的工具（G3），这次没写。

**矢量测试的校验和表。** `test_vector_noqt.cpp` 读参考工程里每个 pli，新关卡要在每张表里有它的项：
- macOS x86_64：全部 10 项，本机打印。
- Linux：全部 10 项，虚拟机里的 Qt 构建打印。
- macOS arm64：这个关卡在 Linux 与 x86_64 上全部 10 项都相同（以前的关卡画面多半不同），所以 arm64 也先填 x86_64 的值，由推送后的 arm64 作业确认；不同的话那个测试会失败并打出实际值，再照第 8d 步的做法从产物里取。
- 读到的关卡数从 15 改成 16（无 Qt 构建从 14 改成 15）。

**结果（x86_64 macOS）：**
- 31 个场景 × `-nthreads` 1 和 8，与第 9 步末端（`716ebcb57` 的快照，同一天渲）比：原有的 554 帧逐字节相同。新场景的 48 帧里，不同的只有 `animated_palette_tlv_aa` 的第 2 到 8 帧（两种线程数各 7 帧），正是以前错的那些帧。
- 新场景：修后每个场景 1 线程和 8 线程各 5 次，8 线程再 20 次，每帧中心的颜色都等于该帧的关键帧颜色，每个场景的 30 次运行逐字节相同。
- 全部测试 567 个通过（新场景的 3 个 golden 在内）；无 Qt 构建三道检查通过，184 个测试，iPad 模拟器里 95 个。
- ThreadSanitizer：Qt 构建的核心测试 251 个、线程测试 6 个、toonzlib 测试 153 个都是 0 次报告；tcomposer 以 8 线程把三个新场景各渲 3 次，报告只有老的 `TStopWatch`（第 38 条）和特效缓存的 `ResourceBuilder`（第 40 条，已复核为误报），调色板和 `tcolumnfx.cpp` 里一次也没有。

**Linux 虚拟机里查出的泄漏（已知问题第 46 条）。** 第一次在虚拟机里跑，凡是读 `animated_palette_pli` 的测试（矢量测试 3 个、场景读取与往返各 1 个、它的 golden）都因 LeakSanitizer 失败：pli 关卡的调色板有样式关键帧时，读的时候每个关键帧读出一个样式、把值拷进调色板的样式，读出来的那个从不释放（`image/pli/tiio_pli.cpp` 的 `readPalette`）。参考工程以前没有带动画调色板的矢量关卡，所以一直没被发现。修法是拷完就释放（与 `TPalette::setStyle` 接管新样式的做法一致），不改变任何输出，单独一个提交。

**结果（Linux 虚拟机，ASan、UBSan、LSan）：** 全部目标编译通过；540 个测试里 539 个通过（照旧只有 `golden_fx_sweep_font_a`），新场景的 3 个 golden 在内；GL 画布 32 个、无 Qt 构建 184 个通过。

### 8.25 第 10b 步：TRenderer 经派发器启动和等待（2026-11-20）

**改了什么**（`common/tfx/trenderer.cpp`）：
- **启动。** `TRenderer::startRendering` 原来经 `TRendererStartInvoker`（`trendererP.h` 里的一个 QObject）的排队信号，到主线程上再真正开始；现在是派发器的 `post`。Qt 的派发器在主线程上投递也排队，所以开始照旧推迟到事件循环里，原来要推迟的理由（开始渲染会处理事件，不能在调用方自己的事件处理里做）照样成立。`trendererP.h` 删了；`TRenderer::initialize()` 原来要在一个活得长的线程上先建那个 QObject，现在没有要做的事，留着空函数给调用方。
- **`stopRendering(true)` 的等待**改用派发器的 `waitUntil`，Qt 的实现就是原来那个 `processEvents(AllEvents | WaitForMoreEvents)` 循环。
- **`startRendering` 里的三处 `processEvents()`**（每个聚类的帧一次，预计算的两轮里每个任务一次）改成：往派发器投递一个记号，等到它执行。Qt 下这就是把已经排着的事件处理完，与原来相同；派发器立刻执行投递的工作时（没有 Qt 的程序）什么也不等。不在主线程上时什么也不做，与原来在没有事件的线程上调 `processEvents()` 一样。
- **离屏表面**（`plasticDeformerFx`、`iwa_FlowPaintBrushFx`）的条件从"当前线程是 `qGuiApp` 的线程"改成 `TThread::isMainThread()`，同一个线程；`qGuiApp` 为空的程序以前在这里会崩，现在不会。表面本身留到第 10c 步。

用 `TRenderer` 的只有应用和 tcomposer，两者都调 `TThread::init()`、装的是 Qt 的派发器，所以实际行为不变。

**查出的老问题（已知问题第 47 条，已修）。** 新写的 `stopRendering(true)` 测试在原来的代码上也会挂住：最后一个任务的 `onFinished()`（主线程上的排队调用）设了标志，但 `processEvents(WaitForMoreEvents)` 执行完它以后接着睡，直到下一个事件才回来检查标志。应用里通常很快有别的事件（计时器、鼠标），所以只是取消慢一点；什么事件都没有时永远不返回。原来代码里那段"QEventLoop 有时不再处理槽、程序卡住"的注释，多半就是它。修法：`quitWaitingLoops()` 设完标志后往派发器投递一个空任务，把等待叫醒。`tthreadmessage.h` 里 `waitUntil` 的说明也改清楚了：让条件成立的一方之后要投递一个任务；Qt 下单单一个让条件成立的事件不够。单独一个提交，不改输出。

**新测试**（`tests/thread/test_trenderer.cpp`，Qt 一侧的线程测试，3 个）：
- 在主线程上开始渲染，调用返回时还没有开始（投递了，没有执行），之后每帧都渲出来、颜色对；
- 开了预计算（走那两轮的记号等待）每帧都渲出来；
- `stopRendering(true)` 返回时没有任务还在跑，结束的通知已经发给了端口。

整个程序在一个进程里跑时（ThreadSanitizer 下就是这样），gtest 按链接顺序跑各组；`test_qtrunnable.cpp` 的最后一条会把线程池关掉，所以新文件排在它前面。ctest 每条一个进程，不受影响。

**Windows 的一处编译错误（主会话报告，`5c4af7bb4` 的 CI）。** `common/tsound/tsound_nt.cpp`（只在 Windows 上编）用 `QString::fromWCharArray`，`QString` 原来经 `tthread.h` 的 `<QThread>` 带进来，第 9d 步以后只剩前向声明。照 `uncpath.cpp` 那次的做法自己包含 `<QString>`。顺带查了其余只在 Windows 上编的源文件（CMake 里 WIN32 块列的 avi、编解码限制、扫描仪、TWAIN、32 位 QuickTime）和共用源文件里的 `_WIN32` 段，看有没有用了 Qt 的名字而没有包含相应头文件的，只有这一处。本机编不到，等推送后的 Windows 作业。

**结果（x86_64 macOS）：**
- 31 个场景 × `-nthreads` 1 和 8，与第 10a 步的渲染（同一天）比：602 帧逐字节相同。
- 全部测试 570 个通过；`TRenderer` 的 3 个测试连跑 20 次全过；无 Qt 构建三道检查通过，184 个测试，iPad 模拟器里 95 个。
- ThreadSanitizer：核心测试 251 个 0 次报告。线程测试 9 个都过；新的 3 个有报告：`TStopWatch`（第 38 条），以及 `stopRendering` 写、`hasToDie` 读同一个取消标志，两边都在 `m_renderInstancesMutex` 里，那是个 `QMutex`，TSan 看不见，属于 8.19 节说的那一类，第 10d 步换成标准库的锁以后复核。
- tcomposer 的 TSan 版以 8 线程渲 4 个场景：报告是老的 `TStopWatch`（第 38 条）、`TStageObject` 的位置缓存和其中的 `TAffine`（第 39 条）、特效缓存（第 40 条），另外一组新的：没有动画的调色板也切帧，但不上锁（第 10a 步之前就是这样），几个线程同时写读调色板的当前帧。一般没有后果，例外见已知问题第 48 条：Toonz 栅格关卡用了"纹理是一个图像序列"的纹理样式时，纹理按调色板当前帧取，多线程时可能取到别的线程的帧。修法有取舍（见第 48 条），先记下，等主会话定。

**结果（Linux 虚拟机，ASan、UBSan、LSan）：** 543 个测试里 542 个通过（照旧只有 `golden_fx_sweep_font_a`），新的 3 个 `TRenderer` 测试在内；GL 画布 32 个、无 Qt 构建 184 个通过。

### 8.26 第 10d 步：tnzbase 的渲染与缓存锁换成标准库（2026-11-20）

**改了什么：**
- `TRenderer`（`common/tfx/trenderer.cpp`）：
  - 端口表的 `QReadWriteLock` 换成 `std::shared_mutex`（读锁只用来复制端口表，复制完就放，通知在锁外发，不会在持有读锁时再加锁）；
  - 渲染实例表的 `QMutex` 换成 `std::mutex`，等待前要放锁的那处用 `std::unique_lock`；
  - 两个 `QThreadStorage`（"这个线程在为哪个渲染器、哪次渲染干活"，存的是拥有的指针，设新值时删旧的）换成两个 `thread_local` 的普通值，没有时是空指针和 -1，与空的存储相同。
- `TCacheResource`、`TFxCacheManager`、`TPredictiveCacheManager` 的 `QMutex` 换成 `std::mutex`；`TCacheResource::getMutex()` 改为返回 `std::mutex*`（用它的只有 `tfxcachemanager.cpp`）。

这些 `QMutex` 都不是递归的，`std::mutex` 也不是，语义相同。`tcacheresourcepool.cpp` 里剩下的一个 `QMutex` 在只有定义了 `USE_SQLITE_HDPOOL` 才编的代码里，这个宏从来没有定义（它的硬盘池类是个空壳）；缓存池本身是第 10f 步。

**复核第 40 条，以及第 10b 步的取消标志。** TSan 现在看得见这些锁了：
- tcomposer 的 TSan 版以 8 线程渲整个参考工程，第 9 步时 fx 缓存的那几组报告（`ResourceBuilder::build`、`getResourceComputing`、`release2`、`TCacheResourceP` 的析构）一次也没有了，第 40 条确认为误报。剩下的都是已知的：`TStageObject` 的位置缓存（第 39 条）、`TStopWatch`（第 38 条）、bokeh 和 `ParticlesManager`（第 42 条，第 10e 步复核）、SuperLU（第 43 条）、没有动画的调色板的当前帧（第 48 条，10d' 修）。
- 第 10b 步新测试里"`stopRendering` 写、`hasToDie` 读取消标志"那组报告也没有了，确认为误报；线程测试里只剩 `TStopWatch`。

**结果（x86_64 macOS）：** 31 个场景 × `-nthreads` 1 和 8，与第 10b 步的渲染比，602 帧逐字节相同；全部测试 570 个通过，线程测试整个程序连跑 20 次全过；无 Qt 构建三道检查通过，184 个测试，iPad 模拟器里 95 个；TSan 下核心测试 251 个、toonzlib 测试 153 个 0 次报告。

**结果（Linux 虚拟机，ASan、UBSan、LSan）：** 543 个测试里 542 个通过（照旧只有 `golden_fx_sweep_font_a`）；GL 画布 32 个、无 Qt 构建 184 个通过。

### 8.27 第 10d' 步：调色板的当前帧（第 48、49 条，2026-11-20）

照第 10 节的决定（第 48 条取 (b)；第 49 条依据 Q10-A）。

**证明：渲染里谁读调色板的当前帧。** 按代码逐条查：
- `TPalette` 的当前帧 `m_currentFrame` 只经 `getFrame()` 读、`setFrame()` 写（`common/tvrender/tpalette.cpp`）。
- 全树调 `getFrame()` 读调色板帧的地方：渲染路径上只有 `computePaletteFx`（`common/trop/tropcm.cpp`），它把帧号交给调色板里的栅格样式特效（`TRasterStyleFx::Params::m_frame`）；其余的是切帧时的保存与恢复（`tcolumnfx.cpp`、viewer 的 `stagevisitor.cpp`）和界面工具（取色、样式编辑器、调色板小工具）。
- `computePaletteFx` 只经 `renderRas32` 进来，后者只在 `TRop::convert` 带 `applyFx` 时调用；渲染路径上带 `applyFx` 的只有 `TLevelColumnFx::doCompute` 的两处 Toonz 栅格转换（抗锯齿柔化之前那次、最后那次）。按帧取图的样式只有纹理样式（`TTextureStyle::doCompute` 的 `loadTextureRasterWithFrame(params.m_frame)`，纹理是图像序列时）。
- 矢量绘制（Skia 栅格化、GL 退路、`tvectorcanvas`、`tglregions`、各样式的绘制）不调 `getFrame()`，也不经 `TRop::convert` 的 `applyFx`。
- 调色板没有动画时，`setFrame()` 除了记下帧号什么也不改（样式动画表是空的），颜色与帧无关。

所以：没有动画的调色板，帧号只对那两处栅格转换有意义；矢量路径不用切帧。

**修法**（`toonzlib/tcolumnfx.cpp`，10a 的 `PaletteFrameScope` 加一个用途参数）：
- `StyleFxs`（那两处带 `applyFx` 的栅格转换）：不管有没有动画都上锁切帧。时间短，锁的代价小。第 48 条。
- `Colours`（矢量绘制、`applyTzpFxs`、新加的那一处）：只有动画调色板才上锁切帧，没有动画的不碰。矢量帧照旧可以并行画。
- 第 49 条：矢量关卡上有颜色表特效时（`applyTzpFxsOnVector`），先把矢量转成 Toonz 栅格图，套特效，最后转成彩色；最后那次转换根本没有切帧。特效保留关卡自己的调色板时（作用于线或区域的调色板滤镜），动画调色板就用了它当时所在的帧的颜色。作用于墨线与颜料的滤镜用的是一份切好帧的副本，Sandor 特效（如书法）的结果已经是彩色的，都不受影响。现在那次转换也用 `PaletteFrameScope`（`Colours`）。

**边界检查。** 主会话定的边界：除复现场景外，任何 golden 帧在 1 线程下变了就停。31 个原有场景 × `-nthreads` 1 和 8，602 帧与第 10d 步逐字节相同（`vector_cmapped_fx` 在内，它的调色板没有动画）。

**复现场景**（进了参考工程，带 golden，`Fixtures-Update:`）：
- `texture_sequence_tlv`（第 48 条）：Toonz 栅格关卡，调色板没有动画，一个纹理样式，纹理是 `extras/texture_seq..png`（8 帧，每帧一种纯色）。修前（`afc950ce4` 的构建）：1 线程 5 次全对；8 线程 5 次每次都有 1 到 3 帧用了别的帧的纹理，5 次结果各不相同。修后：1 线程 5 次、8 线程 25 次全对，逐字节相同。它的帧与 `animated_palette_tlv` 的逐字节相同（形状和颜色都一样），正好互相印证。
- `animated_palette_pli_cmapped`（第 49 条）：`animated_palette_pli` 同样的矢量关卡，上面一个"作用于线"的调色板滤镜去掉轮廓。修前：1 线程和 8 线程都是 8 帧全显示第 1 帧的颜色。修后：全对，1 和 8 线程逐字节相同。先试的书法特效复现不了（它的结果已是彩色，在锁里转换），所以换成了调色板滤镜。
- 生成器给纹理样式场景设了 `TImageStyle::setCurrentScene`：纹理的 `+extras` 路径要按当前场景解码，tcomposer 和应用里本来就设，生成器以前没有用到项目里的纹理，不设会崩。
- 新 pli 画的和 `animated_palette_pli` 一样，矢量测试的校验和也一样，三张表都加了同样的值（arm64 照旧等 CI 确认）；矢量测试读到的 pli 从 16 个变成 17 个（无 Qt 15 变 16）。
- golden 照第 10a 步：本机渲，`BASELINE.json` 写出处（修法提交 `43af68cac`）；对照图在 `doc/review/phase2/step10dp/`。

**清洁剂查出的两处（已知问题第 50、51 条）。** 第一次在虚拟机里跑：
- `texture_sequence_tlv` 的 golden 被 UBSan 停下：`tropcm.cpp` 把颜色表栅格按颜色拆开交给栅格样式特效时，在输出栅格建出来之前就对空的输出指针做指针运算（第 50 条）。改成有了输出行才往前走（同文件另一个函数本来就这样），不改输出，单独一个提交。
- 场景读写测试读这个场景时崩溃：纹理的 `+extras` 路径要按 `TImageStyle` 的当前场景解码，测试没有设（tcomposer 和应用都设）。测试的 `loadScene` 现在在读之前设、读完清掉。库里没有当前场景就崩（第 51 条）先记下，修法留到第 11 步引擎 API 管场景上下文时。

**结果（x86_64 macOS）：**
- 35 个场景 × `-nthreads` 1 和 8：原有的 602 帧与第 10d 步逐字节相同（边界成立）；两个新场景的 32 帧与它们的 golden 相同，加上第 50 条的修法以后 634 帧与之前逐字节相同。
- 全部测试 576 个通过；无 Qt 构建三道检查通过，184 个测试，iPad 模拟器里 95 个。
- ThreadSanitizer：tcomposer 以 8 线程渲整个参考工程，"调色板的当前帧"那组报告（第 48 条）没有了，剩下的只有已知的第 38、39、42（第 10e 步）、43 条；线程测试只剩 `TStopWatch`。

**结果（Linux 虚拟机，ASan、UBSan、LSan）：** 修了第 50 条、测试设了当前场景以后，549 个测试里 548 个通过（照旧只有 `golden_fx_sweep_font_a`），两个新场景的 golden 和读写测试在内；新 pli 的 Linux 校验和与 macOS 相同（已在表里）；GL 画布 32 个、无 Qt 构建 184 个通过。
### 8.28 第 10c 步：`TRenderSettings` 的离屏表面改成不透明句柄（2026-11-20）

**原来。** `TRenderSettings::m_offScreenSurface` 是 `std::shared_ptr<QOffscreenSurface>`，所以 `trasterfx.h` 带着 `<QOffscreenSurface>`。它由 `TRendererImp::startRendering`（以及样本查看器）在主线程上建，给在渲染线程上用 OpenGL 画的两个特效（`plasticDeformerFx`、`iwa_FlowPaintBrushFx`）把自己的上下文设为当前。

**现在：**
- tnzcore 的 `TOffscreenSurface`（`include/toffscreensurface.h`、`common/tcore/toffscreensurface.cpp`，不带 Qt，进了无 Qt 构建）：一个空的基类，加一个程序安装的工厂（`setFactory`、`create`；没装时 `create()` 给空）。`TRenderSettings` 改持有 `std::shared_ptr<TOffscreenSurface>`，`trasterfx.h` 不再包含 Qt 的这个头。
- Qt 一侧放在 **tnzglview**（`common/tvrender/toffscreensurface_qt.cpp`）。按主会话给的标准：tnzglview 已经链接 Qt 的 OpenGL（`Qt5::Gui`、`Qt5::OpenGL`），现有的离屏 GL 代码（`qtofflinegl.cpp`、`tofflinegl.cpp`）就在这里；用到这个表面的两个特效所在的 toonzlib、stdfx，以及 tcomposer、tcleanup、tconverter 都已经链接它。toonzqt 不行：toonzlib 和 stdfx 不能链接 toonzqt。
- 安装：`TGLView::install()` 顺带装上工厂，它做出一个默认格式、已 `create()` 的 `QOffscreenSurface`，与原来 `startRendering` 里的做法相同。应用、tcomposer、tcleanup、tconverter、toonzpreview 本来就在 `main()` 里调它，所以不用改任何程序。没有并进 `TGLEntries` 的那张接缝表，因为第 8b 步定过那张表是封闭的。
- 两个特效用 `TGLView::qtSurface()`（`tglview.h`）把句柄换回 `QOffscreenSurface*`，再 `makeCurrent`；不是这个工厂做的（或者为空）时得到空，特效原来就处理"设不成当前"的情况。
- `TRenderer` 和样本查看器改用 `TOffscreenSurface::create()`；`TRenderer` 建表面的条件不变（`plasticDeformerFx`、`iwa_FlowPaintBrushFx` 在别名里，且在主线程上）。

**不在本步的。** 别的 `QOffscreenSurface`（样式管理器、`imagebuilders.cpp`、`toonzscene.cpp`、shader 特效、`qtofflinegl.cpp`）各属 toonzlib、stdfx、tnzglview，跟各自的库走（第 12、17 步和 stdfx 那一步）。

**Windows。** `trasterfx.h` 不再经 `<QOffscreenSurface>` 带进 `QObject`、`QString` 等；只在 Windows 上编的代码里用 Qt 的地方，第 10b 步那次清点时都是自己包含了头文件（或经 `tconvert.h`），这次改动不影响它们。推送后的 Windows 作业确认。

**新测试：**
- 核心测试 `test_toffscreensurface.cpp`（两种构建和 iPad）：没装工厂时什么也不做；装了以后每次做一个新的；卸掉后又什么也不做。
- GL 画布测试 `canvas_gl/test_offscreen_surface.cpp`（要有窗口系统，Linux 在 xvfb 下）：`install()` 装上 Qt 的工厂，做出的表面有效、格式是默认格式；别的种类和空句柄给空；在另一个线程上建的 OpenGL 上下文能在它上面设为当前（特效就是这样用的）。

**结果（x86_64 macOS）：**
- 35 个场景 × `-nthreads` 1 和 8：634 帧里 633 帧与第 10d' 步逐字节相同（`plastic_basic` 在内，它经这个表面渲）。不同的一帧是 `fx_sweep_rand_a` 8 线程的第 1 帧：这个场景的特效用 C 库的 `rand()`，几个线程交错取随机数，结果依线程的先后而定。同一个构建在 A/B 那次和单独连渲 8 次给出两个不同的值，前几步的构建给的又是第三个值，所以与本步无关；1 线程的帧相同。这个场景的 golden 只在 Linux 上比（`pinned`）。 **已知差异的候选**：同机 A/B 里，`fx_sweep_rand_a` 以 8 线程渲染的帧随运行变化（`rand()` 是整个进程共用的序列，几个线程交错取）；这是 `tests/known_differences.yaml` 的一个候选条目（同机、多线程、只限 `fx_sweep_rand_*`），由维护登记表的 CLI 会话决定收不收。
- 全部测试 581 个通过；无 Qt 构建三道检查通过，186 个测试，iPad 模拟器里 97 个（新加的 2 个在内）。
- ThreadSanitizer：核心测试 253 个、toonzlib 测试 157 个 0 次报告；线程测试只有 `TStopWatch`；tcomposer 8 线程渲整个参考工程，报告只有已知的几组（第 38、39、42、43 条）。那次渲染里 `toonz_raster_basic` 超时：单独再渲 20 次，2 次挂住，取样看到所有线程都等在 TSan 运行时自己的锁上（`__tsan::SlotLock`、内部分配器，后台线程在 `ScopedErrorReportLock::Lock()` 里转），不在我们的锁上；不带 TSan 的构建连渲 40 次一次也没有挂。这是 macOS 上 TSan 运行时自己的死锁，`tests/README.md` 的 TSan 一节记下了怎样认出它。

**结果（Linux 虚拟机，ASan、UBSan、LSan）：** `trasterfx.h` 去掉 `<QOffscreenSurface>` 以后全部目标照样编译通过；551 个测试里 550 个通过（照旧只有 `golden_fx_sweep_font_a`）；GL 画布 35 个（新的 3 个在 xvfb 下，在另一个线程上设当前也过）、无 Qt 构建 186 个通过。
### 8.29 第 10e 步：stdfx 的线程原语换成标准库，复核第 42 条（2026-11-20）

**盘点的更正。** 第 9 步的盘点说 flowblur、tangentflow 用 `QtConcurrent`；实际是它们的工作类继承 `QThread`，个数取 Qt 全局线程池的 `activeThreadCount()`。

**改了什么**（只在 stdfx）：
- **粒子**（`ParticlesManager`、`Iwa_ParticlesManager`）：每个特效每个渲染线程一份的帧数据原来放在 `QThreadStorage` 里，帧数据还持有特效数据的引用，所以活到线程结束。现在特效数据持有一张"线程 id → 帧数据"的表，由管理器原有的锁（`std::mutex`）保护（`std::map` 的节点不动，每个线程只用自己那一项）；帧数据不再反向引用，渲染结束时随特效数据一起释放。`Iwa_ParticlesManager::isCached()` 原来不加锁读特效表，而别的渲染线程可能正在 `data()` 里往里插，现在也加锁。粒子引擎里一个没人用的 `QMutex` 删了。
- **bokeh**：三种 bokeh 特效的通道工作线程（`BokehUtils::MyThread`、`BokehRefThread`）原来是 `QThread`，用 `volatile bool` 把"做完了"交给轮询的调用方。现在它们继承一个基于 `std::thread` 的小类 `ChannelThread`：完成和终止两个标志是 `std::atomic`，完成标志在结果写好以后才置，所以调用方看到它时结果一定可见；启动过的线程在析构前 join。轮询的逻辑（等待、超时、取消）一行没改，`QThread::msleep` 换成 `std::this_thread::sleep_for`。输出锁换成 `std::shared_mutex`（工作线程读、调用方写，与原来相同），结果锁换成 `std::mutex`。各 bokeh 文件自己的锁原来只加读锁或者根本没用，照原样换成 `std::shared_mutex` 或删掉；没人用的 `fx_mutex` 都删了。glare 只是包含了 Qt 的头。
- **flow blur、tangent flow**：工作类不再继承 `QThread`，跑在 `std::thread` 上。个数原来是 `QThreadPool::globalInstance()->activeThreadCount()` 的一半，那是 Qt 全局池里正在忙的线程数，渲染从不用这个池，所以一直是 1；现在照旧是 1（已知问题第 52 条）。**决定（2026-11-20，所有者委托主会话拍板）：保留 1。** 原意多半是 `maxThreadCount()/2`，但渲染外层已经并行，改了只会超订；若将来做性能线（`doc/nexttoonz_cli_ci.md` 的 G2）再评估。各工作线程管不相交的行，个数不影响结果。

**留在 Qt 上的**：GLSL shader 特效（`shaderfx.cpp` 的 `QMutex`、`shadingcontext.cpp` 里把 `QOpenGLContext` 移到当前线程），跟着它们的 OpenGL 走。

**复核第 42 条。** tcomposer 的 TSan 版以 8 线程渲整个参考工程：bokeh 那几组（`BokehRefThread::run` 对 `doBokehRef`）和 `ParticlesManager::data` 那组都没有了，剩下的只有第 38、39、43 条。bokeh 那处是真的（`volatile` 不建立先后关系），已修；粒子那处确认为误报。

**结果（x86_64 macOS）：**
- 35 个场景 × `-nthreads` 1 和 8：634 帧里 633 帧与第 10c 步逐字节相同，bokeh、flow blur、glare、tangent flow（`fx_sweep_iwa_a`、`_b`）和 `particles_basic` 在内；不同的那帧又是 `fx_sweep_rand_a` 8 线程的第 1 帧（`rand()`，见 8.28 节）。
- 全部测试 581 个通过；无 Qt 构建三道检查通过，186 个测试，iPad 模拟器里 97 个。
- TSan：核心测试 253 个、toonzlib 测试 157 个 0 次报告，线程测试只有 `TStopWatch`。全工程渲染里 `animated_palette_tlv` 超时，单独再渲 15 次挂住 3 次，取样都是 8.28 节说的 TSan 运行时自己的死锁（`ScopedErrorReportLock`、`__tsan::SlotLock`）。

**结果（Linux 虚拟机，ASan、UBSan、LSan）：** 551 个测试里 550 个通过（照旧只有 `golden_fx_sweep_font_a`），这几个特效的 golden 都过；GL 画布 35 个、无 Qt 构建 186 个通过。

### 8.30 第 10f 步：fx 缓存不再用 QRegion、qCompress 和 QObject（2026-11-20）

**区域类（Q10-C 的决定）。** tnzcore 加了 `TRectUnion`（`include/trectunion.h`、`common/tgeometry/trectunion.cpp`，不带 Qt，进了无 Qt 构建）：整数矩形的并集，内部存成互不重叠的矩形，只有缓存用到的操作（加、减一个矩形，相交判断，求交，"整个矩形都在里面"，外接矩形，是否为空）。矩形的角照核心的惯例是闭区间。`TCacheResource` 的可用区域、`download()` 的返回值、`clear()` 的参数都改成它；`QRect`、`QPoint` 随之去掉。两个缓存管理器里没人用的 `QRegion` 小函数删了。

**差分测试**（`tests/core/test_trectunion_qt.cpp`，Qt 构建）：从固定种子出发，30 轮、每轮 25 次随机的加或减（加多减少，与缓存的用法相同）；每次操作以后逐点比较成员关系，并比较外接矩形、是否为空，以及 20 个随机查询的相交判断、"整个矩形都在里面"、求交（逐点）和与另一个并集的相交判断。一处有意的不同：查询的矩形为空（一边为 0）时，`TRectUnion` 回答"不相交"；`QRegion::intersects()` 只把 0×0 的空 `QRect` 当空，一边为 0 时答案随位置变化。缓存从不拿空矩形去问（瓦片矩形来自栅格尺寸，格子是固定大小的方块，重叠部分都先判过非空），所以只在非空矩形上比较，空矩形单独断言为不相交。两种构建和 iPad 里还有一组小例子（`test_trectunion.cpp`）。

**压缩（盘点漏掉的一处）。** `tcacheresource.cpp` 用 `qCompress()`/`qUncompress()` 把格子存到磁盘。只有硬盘后备的缓存池才会走到（它从来不启用），但这段代码是编译进去的。tnzcore 加了 `TZCompress`（`include/tzcompress.h`、`common/tcore/tzcompress.cpp`，不带 Qt）：直接用 zlib 写 `qCompress` 的格式（4 字节大端的原始长度，再接 zlib 流）。差分测试（`test_tzcompress_qt.cpp`）：各种大小、各个压缩级别，与 `qCompress()` 的输出逐字节相同，两边互相能读；两种构建和 iPad 里另有往返和坏数据的测试。

**缓存池。** 迁移表写的是"缓存池的 `QSettings`、`QDir` 换成键值存储和 `TSystem`"。实际查下来，`tcacheresourcepool.cpp` 里的 `QSettings`、`QDir`、`QDate`、`QFileInfo`、`QMap`、`QMutex` 只在 `USE_SQLITE_HDPOOL` 包着的硬盘后备代码里用，这个宏从来没定义，那个类是个空壳；所以没有活的代码要换，只删了这些包含（并在文件里写明那段代码要用时得加回来）。`TCacheResourcePool` 原来是 `QObject`、带 `Q_OBJECT`，但没有信号也没有槽，改成普通类，也从 tnzbase 的 moc 列表里去掉了。它的 `QString` 参数留到第 10g 步。

**结果（x86_64 macOS）：**
- 35 个场景 × `-nthreads` 1 和 8：634 帧与第 10e 步逐字节相同（这次 `fx_sweep_rand_a` 的那一帧也碰巧相同）。
- 全部测试 593 个通过；无 Qt 构建三道检查通过，195 个测试，iPad 模拟器里 106 个（两个新类的测试在内）。
- ThreadSanitizer：核心测试 265 个、toonzlib 测试 157 个 0 次报告，线程测试只有 `TStopWatch`；全工程渲染只有已知的第 38、39、43 条。那次渲染里 `toonz_raster_basic`、`animated_palette_tlv` 超时；各单独再渲 10 次，挂住的 3 次取样都是 TSan 运行时自己的死锁（8.28 节）。

**结果（Linux 虚拟机，ASan、UBSan、LSan）：** 563 个测试里 562 个通过（照旧只有 `golden_fx_sweep_font_a`），两个差分测试在内；GL 画布 35 个、无 Qt 构建 195 个通过。
### 8.31 第 10g 步：`TFontParam` 和 tnzbase 里机械的 Qt 容器、字符串（2026-11-25）

做法照 2026-11-18 对 Q2 的决定：核心用标准库；接口里还带 Qt 类型、调用方还没迁移的成员，在核心头里照样声明（Qt 类型前置声明），定义放进只在 Qt 构建里编译的 `*_qt.cpp`，调用方一处不改。

- **`TFontParam`**：值本来就是 `std::wstring`（字体描述），只有构造函数的默认参数用了 `QFont().toString()`。现在默认值来自一个提供者：`tnotanimatableparam_qt.cpp` 在 tnzbase 加载时装上 `QFont().toString()`，与原来相同；没有提供者时默认为空。存、读的都是这个字符串，`.tnz` 里字体参数的字节不变（新测试：`fx_sweep_font_a` 读进来再存，`<font>` 元素逐字节相同）。
- **`TFxAttributes`**：分组的两个栈和运动点改成 `std::vector`，加只读访问；`getGroupIdStack()`、`getGroupNameStack()` 和 `QList` 版的运动点留在 `tfxattributes_qt.cpp`。`TFx` 的读写改走 vector。插入、删除、选中位置的语义逐条照原样（原来越界的 `QVector::remove` 是未定义行为，现在不做）。
- **`TToneCurveParam`**：`getPoints()`、`setPoints()`、`addPoints()`、`setDefaultPoints()` 用 `std::vector`；`QList` 版留在 `ttonecurveparam_qt.cpp`。
- **`TColorUtils::buildColorChipPalette()`**：内部改用 `TPoint`、`TRect`、`std::vector`、`std::map`，加 `std::vector` 版；`QList` 版留在 `tcolorutils_qt.cpp`。`QRect(x, y, w, h)`（右边是 `x + w - 1`）、`width()`、`center()`（两角的整数中点）都按 `TRect` 逐一写明。
- **字符串**：记号的数用第 8a 步的 `toIntAsQString()`、`toDoubleAsQString()`（与 `QString::toInt()`、`toDouble()` 相同）；度的符号写成它的 UTF-8 字节；单位名用 `toUtf8AsQString()` 和 `to_wstring()`；曲线文件的注释行判断看字节；用户名用 `getUserNameW()`；没用的 `QString` 包含删了；`trasterfx.cpp` 里只有诊断代码用的 `QString` 格式化函数挪进 `#ifdef DIAGNOSTICS`。
- **缓存池和缓存资源的 `QString` 接口**：调用方只在 `USE_SQLITE_HDPOOL` 的代码里（几个成员根本没定义），改成标准字符串，不留 Qt 版。
- **`tcli.h`**：参数从本地 8 位编码转换的两个函数（`QString::fromLocal8Bit`）搬进 `tcli_qt.cpp`。

**差分测试**（Qt 构建，`tests/core/legacy/` 里存了改之前的代码）：
- 色卡：24 张随机色卡（格线宽 1 到 3、有透明和有噪点的格子），三种排列、两种数量上限，与原来的结果逐项相同，一共找到上百个色卡；
- 分组栈：200 轮、每轮 30 次随机操作（只在调用方遵守的前提下：编号和名字一起增删），每次之后两个栈和各个查询的答案都与原来相同；
- 字体默认值、色调曲线两种接口一致、`.tnz` 字体字节（上面）。

**Linux 上的一处编译错误**：去掉 Qt 头以后，`tcli.cpp`、`tcacheresource.cpp`、`tdoubleparamfile.cpp` 少了经 Qt 带进来的 `<cstring>`（`memcpy`、`memset`），同第 4 步以来的老问题；补上了。

**结果（x86_64 macOS）：** 35 个场景 × `-nthreads` 1 和 8，634 帧与第 10f 步逐字节相同；全部测试 600 个通过；无 Qt 构建 195 个、iPad 106 个；TSan 下核心测试 271 个、toonzlib 测试 158 个 0 次报告，全工程渲染只有已知的第 38、43 条。**结果（Linux 虚拟机）：** 补了 `<cstring>` 以后 570 个测试里 569 个通过（照旧只有 `golden_fx_sweep_font_a`）；GL 画布 35 个、无 Qt 构建 195 个通过。

### 8.32 第 10h 步：渲染任务不再是 `QtRunnable`，tnzbase 进无 Qt 构建（2026-11-25）

决定见第 10 节（2026-11-25 的两条）。

**渲染任务。** `RenderTask` 原来是 `TThread::QtRunnable`：它的 finished、exception 信号经排队连接到主线程上的 `onFinished()`（任务对象建在主线程上），信号参数 `RunnableP` 让任务活到槽执行。现在是普通的 `TThread::Runnable`：`notifyFinished()`、`notifyException()` 在原来发信号的同一时刻（渲染线程上，`run()` 返回或抛出之后）往主线程派发器投递 `onFinished()`，投递的调用持有一个 `RunnableP`。Qt 派发器把它排进主线程的事件队列，与原来的排队连接是同一种事件、同样的先后；没有派发器时在渲染线程上立刻执行。被取消的任务照旧没有 `onFinished()`（原来 canceled 信号没有接任何槽）。

**先钉住、再改**（`tests/thread/test_trenderer.cpp`，提交 `1211b8899`，对 `QtRunnable` 版写、跑通以后才改代码）：
- 栅格的开始、完成在渲染线程上通知，渲染结束只通知一次、在主线程上、在所有栅格之后；
- 任务运行中投给主线程的工作，先于渲染结束送达（同一个队列）；
- 一帧的特效抛异常：那一帧在渲染线程上报失败，渲染照样结束；
- 逃出任务的异常（端口自己的失败通知里抛出）走线程池的异常路径，渲染照样结束一次；
- 中止渲染：剩下的帧在渲染线程上报失败，渲染在主线程上结束，**但不是"已取消"**：`notifyRenderFinished(bool isCanceled)` 调端口的 `onRenderFinished()` 时没把这个参数传下去（已知问题第 53 条，老问题，没修，测试照现状钉住）。

改了以后这 8 个 `TRenderer` 测试照样通过，线程测试整个程序连跑 20 次全过。

**tnzbase 进无 Qt 构建。**
- `TNZBASE_NOQT_SOURCES`：tnzbase 除扫描仪（`tscanner/`、TWAIN）和 `*_qt.cpp` 以外的 43 个源文件；`WITH_QT=OFF` 时 tnzbase 由它们组成、只链接 tnzcore；顶层的无 Qt 构建加了它，iPad 模拟器的构建也读这张清单。
- `tundo.h` 的临时例外（第 6 节）：`TUndo` 的 `QString` 历史文字和 `TUndoManager` 只在定义了 `NEXTTOONZ_WITH_QT` 时声明，这个宏由顶层 CMake 在 `WITH_QT` 下给所有目标定义；看到 `QT_CORE_LIB` 却没有它的编译单元会被 `#error` 拦下。无 Qt 构建里 `TUndoManager`、`TUndoScopedBlock` 根本不声明，那边没有任何代码能把撤销交给 Qt 一侧，误用编译不过。全量重编 Qt 构建时没有一个编译单元碰到那个 `#error`。
- 另外三处：`texternfx.cpp` 改用 `getUniqueFileW()`，在 iPadOS 上（没有 `system()`，也不能运行别的程序）不运行外部程序，结果与程序失败时相同；tnzcore 的无 Qt 清单加了 `tinvert.cpp`（反色特效要用，本来就不带 Qt）；`tversion.h` 在头里定义的成员改成 `inline`（tnzcore 和 tnzbase 都包含它，iPad 的构建把两者链进一个程序，重复定义）。
- 测试：`test_tunit`、`test_tparam`、`test_texpression`（临时文件不再用 `QTemporaryDir`）和新的 `test_trenderer`（无 Qt、默认派发器下渲染、失败帧、`stopRendering(true)`）进了无 Qt 的核心测试和 iPad。`test_executor.cpp` 的最后一个测试会把整个进程的线程池关掉，所以两种构建的清单里都把它排在最后。

**ThreadSanitizer 查出的一处（无 Qt，提交 `3bb515d1e`）。** 新的无 Qt `TRenderer` 测试在 TSan 下报了竞争：`stopRendering(true)` 在主线程上等一个局部的标志，最后一个任务结束时由 `quitWaitingLoops()` 置上。没有派发器时，任务的结束在它自己的渲染线程上执行，写标志的一边拿着 `m_renderInstancesMutex`，读的一边（默认派发器的 `waitUntil`）拿的是派发器自己的锁，两边不是同一把。有 Qt 时两边都在主线程上，所以以前没有这个问题。标志改成 `std::atomic<bool>`。另外，Qt 派发器的排队调用（`QFunctorSlotObject`，发帖线程建、主线程的事件循环调，`postEvent` 在 `QMutex` 下交接）加进了 `tsan_qt.supp`，与 Qt 自己的其他同步同一类。

**结果（x86_64 macOS，`3bb515d1e`）：**
- 35 个场景 × `-nthreads` 1 和 8：634 帧与第 10g 步逐字节相同。
- 全部测试 608 个通过；线程测试整个程序连跑 20 次全过（改 atomic 之前），改后 TSan 下核心、线程测试各连跑 3 次全过。
- 无 Qt 构建：15 个库都不碰 Qt，259 个测试通过；iPad 模拟器里 170 个。
- ThreadSanitizer：Qt 构建的核心测试 274 个、线程测试 14 个、toonzlib 测试 158 个，报告只有已知的第 38 条（`TStopWatch`）；tcomposer 的 TSan 版以 8 线程渲全部场景，报告只有第 38 条和第 43 条（plastic 的 SuperLU），tnzbase 里一次也没有。

**结果（Linux 虚拟机，ASan、UBSan、LSan，`3bb515d1e`）：** 全部目标编译通过；578 个测试里 577 个通过（照旧只有 `golden_fx_sweep_font_a`）；GL 画布 35 个、无 Qt 构建（tnzbase 在内）259 个通过。

### 8.33 第 10 步整体（2026-11-25）

第 10 步拆成 10a、10b、10d、10d'、10c、10e、10f、10g、10h，见 8.23 到 8.32 节，都在本地分支 `wip/phase2-step10` 上，没有推送、没有合并。合起来：
- tnzbase 除扫描仪以外的 43 个源文件不带 Qt，进了无 Qt 构建和 iPad 模拟器；带 Qt 类型的接口留在 tnzbase 的 `*_qt.cpp` 里，调用方一处没改。
- `TRenderer` 不再自旋等事件、不再用 `qGuiApp`；渲染任务是普通的 `Runnable`，开始、等待和结束都经主线程派发器，没有派发器的程序（iPad、无 Qt 的测试）照样能渲染。
- tnzbase 和 stdfx 里的锁、线程局部存储、工作线程都是标准库的；TSan 下的报告只剩已知的第 38 条（`TStopWatch`）和第 39、43 条（`TStageObject`、SuperLU，不在 tnzbase）。
- 渲染结果只在所有者同意的地方变了：动画调色板（第 41、49 条），以及多线程下纹理序列取错帧（第 48 条，单线程本来就对）。其余 634 帧每一子步都逐字节相同。
- 顺带修了 6 处老问题：第 46 条（pli 调色板关键帧泄漏）、第 47 条（取消以后的等待不醒）、第 48、49 条、第 50 条（`tropcm.cpp` 的空指针运算）、Windows 上 `tsound_nt.cpp` 的包含。记下、没修的：第 51 条（库里没有当前场景时纹理样式崩溃，留给第 11 步）、第 52 条（flowblur、tangentflow 只用 1 个工作线程，决定不改）、第 53 条（渲染结束不告诉端口"已取消"）。

**没做到的。** 第 7 节的表把"stdfx 的大部分（按模拟 162 个）"也算进第 10 步。tnzbase 的头（`trasterfx.h`、`tnotanimatableparam.h`、`tfxattributes.h`、`tundo.h` 在无 Qt 构建里）清干净了，这是 stdfx 的前提；但 stdfx 本身没有进无 Qt 构建：它链接桌面 GL 和 `tnzglview`（GPU 特效、ShaderFx）、OpenCV，204 个源文件里 27 个直接用 Qt，11 个包含 toonzlib 或 tnzext 的头。要给它一张无 Qt 清单、把 GL 和 OpenCV 的部分分出去，是单独的一步：第 19b 步（见第 10 节 2026-11-25 的决定）。

**例外。** `tundo.h` 的 `NEXTTOONZ_WITH_QT` 条件（第 6 节）是"核心类在两种构建里布局相同"这条规则唯一的例外，第 16 步必须移除。

**人工验收清单**：11 条，在快照 `local/snapshots/2026-11-25_3bb515d1e_step10-end/ACCEPTANCE.md` 里，对照的是第 9 步末端的快照。要点：
1. 预览和渲染的取消立刻返回，不用动鼠标（第 47 条）；
2. plastic 和流动画笔的预览（离屏表面，10c）；
3. 特效缓存的开关和参数变化（10d、10f）；
4. 粒子、bokeh、glare、flow blur、tangent flow 的预览和 8 线程渲染（10e）；
5. 新建 Text 特效的默认字体，存了再开（10g）；
6. 色调曲线的编辑、撤销、重做，存了再开（10g）；
7. 特效 schematic 的分组、嵌套、组编辑、解散，存了再开（10g）；
8. 色卡取色，三种排列（10g，快照里带了一张色卡图）；
9. 角度关键帧和表达式，存了再开（10g）；
10. 三个新场景的动画调色板和纹理序列（10a、10d'）；
11. 渲染、预览时退出。

**推送后要看的 CI。**
- **Windows**（盲改，推送后手动触发一次）：`tsound_nt.cpp` 的 `<QString>`；`tcli_qt.cpp` 等新 `*_qt.cpp` 的导出；头里前置声明的 Qt 模板（`QList`、`QStack`、`QPair`，MSVC 对类模板的前置声明比 clang 挑剔）；`NEXTTOONZ_WITH_QT` 的定义和 `tundo.h` 的 `#error` 防线（所有目标都要有这个宏）。
- **macOS arm64**：矢量测试里第 10a、10d' 步新 pli 关卡的校验和是从 x86_64 抄的，那个作业确认；不同就从它的产物里取。
- **golden 的交叉验证**：5 个新场景（`animated_palette_tlv_aa`、`animated_palette_tlv`、`animated_palette_pli`、`animated_palette_pli_cmapped`、`texture_sequence_tlv`）的基线是 x86_64 macOS 渲的，看 Linux（gcc、clang）和 arm64 在容差内通过。
- **Sanitizers**（Linux，ASan、UBSan、LSan）：线程测试和核心测试里新的 `TRenderer` 测试；虚拟机里已经通过，CI 再确认一次。
- **Fixture Guard**：动了 golden、fixture、校验和表的提交都带 `Fixtures-Update:`，推送前 `git log` 再看一遍。
- **无 Qt 作业（macOS x86_64）**：这次多了 tnzbase 和它的测试；看"没有任何东西碰到 Qt"的检查和 iPad 模拟器里的测试数（本机 170 个）。
- **Windows 上的 `cli_tcomposer`**（第 11a 步加的，8.34 节）：测试比较的输出行里路径用 `/`，Windows 上 tcomposer 多半打印 `\`（没验证过）；Windows 作业要是跑 ctest 的这一条，很可能失败，到时候按平台换分隔符或在 Windows 上跳过。

### 8.34 第 11a 步：tcomposer 的命令行和 `MovieRenderer` 的结束（2026-11-25）

只加测试，不改被测的代码，都是对着现在的代码写的 characterization；第 11c 步把 tcomposer 改成引擎 API 的外壳时要全部保持（第 54 条那一条除外，见下）。分支 `wip/phase2-step11`，从第 10 步的末端切出。

**命令行**（`tests/cli/test_tcomposer_cli.py`，ctest 里的 `cli_tcomposer`，Python 的 unittest，与 golden 一样在 stuff 和参考工程的临时副本上跑、每次调用都有超时）。钉住的是退出码、tcomposer 打印的行、写出的文件，像素归 golden 管：
- 单线程渲染：`Loading`、`project:`、`scene loaded`、`Generating` 四行，然后每帧一行 `… computed`，按帧的顺序，最后是 `Compositing completed in` 和几行耗时；多线程时每帧的行顺序不定，只比集合；
- 范围、步长、超出场景末尾的范围、缩小（图像尺寸减半）；
- `-nthreads` 的 `single`、`half`、`all` 和数字，`-maxtilesize` 的 `none`、`large`、`medium`、`small` 和数字；坏的值（`0`、`abc`、`-3`、`xyz`）打印 `Qualifier '…': bad input`，退出码 1，不写文件；
- 不给 `-o` 时按输出设置写到工程的 `outputs/`；`-o` 的扩展名决定格式；
- 多媒体模式（`-multimedia 1`）：每列一个关卡，文件名是 `<名字>_<列名>(<列号>).<帧>.png`，打印 `…, column N, frame M computed`；
- 用法错误退出码 1（标准错误上 `Usage error: …`）；场景不存在、场景不属于任何工程都是 254（`main` 返回 -2）；存不进去的帧打印 `… failed: Toonz Exception`，渲染照样结束，退出码 255（`main` 返回 -1）。

**渲染失败的帧（已知问题第 54 条）**（`tests/thread/test_movierenderer.cpp`）。9.1 节照代码推断的老 bug 证实了：一帧在计算时失败，`MovieRenderer` 的渲染照样结束，但不调监听者的 `onSequenceCompleted()`，而 tcomposer 只在那里退出事件循环。参考工程里没有能让一帧计算失败的场景：损坏的、缺失的图像帧都只是画成空的，渲染照常成功（float 输出时不支持 float 的特效由 `TRasterFx` 自己转成 64 位，也不失败），所以测试放在 `MovieRenderer` 这一层，用一个按帧抛异常的测试特效，在 tcomposer 用的 Qt 派发器下跑：所有帧成功时 `onSequenceCompleted()` 来一次；有一帧失败时，失败报给了监听者、渲染结束了，`onSequenceCompleted()` 没有来。第 11c 步修的时候改第二个测试。

**顺带看到的两件事。**
- 任何加载了 stdfx 的程序，每次渲染开始时 ShaderFx 的 `SCMDelegate` 都建一个 `QOffscreenSurface`，不管场景里有没有着色器特效；没有 `QGuiApplication` 时它崩溃。所以 Q11-D 的垫片在 Qt 构建里必须是 GUI 一级的应用对象（tcomposer 本来就是 `QApplication`）。这也是测试放在线程测试程序（不链接 stdfx）、不放在 toonzlib 测试程序（`QCoreApplication`、链接 stdfx）里的原因。
- 线程测试程序因此多链接 toonzlib 和 image；`MovieRenderer` 读 `Preferences`，`Preferences` 要一个 stuff 目录（没有时 Linux 的清洁剂构建里一条断言就停下），所以测试给每个进程一份 stuff 的临时副本，进程结束时删掉。
- 写不进去的帧：`TImageWriter::save` 打不开文件时，先做出来的写出器没有释放就抛出（已知问题第 55 条）。LeakSanitizer 因此把 tcomposer 的退出码从 255 变成 1，是 Linux 虚拟机里的命令行测试看出来的。一行修好（单独的提交 `37acf800f`），不改输出。
- 读不出来的输入帧（损坏或缺失）：发布构建里那一层只是不画，渲染照样成功；带断言的构建（Linux 的清洁剂构建）里 `TLevelColumnFx::getImageInfo` 的 `assert(false)` 让 tcomposer 中止。测试两种都钉住，CMake 按有没有 `NDEBUG` 告诉它是哪一种。
- `xvfb-run` 把程序的标准错误并进标准输出，所以测试在两者里都找 tcomposer 的错误消息。

**结果（x86_64 macOS）：** 全部测试 611 个通过（新的 `cli_tcomposer` 15 条、`MovieRendererEnd` 2 条在内）；线程测试整个程序连跑 10 次全过，ctest 并行跑 3 次全过；TSan 下线程测试连跑 3 次，报告只有已知的第 38 条；35 个场景 × `-nthreads` 1 和 8，634 帧与第 10 步末端逐字节相同（第 55 条的修法不改输出）。**结果（Linux 虚拟机，ASan、UBSan、LSan）：** 581 个测试里 580 个通过（照旧只有 `golden_fx_sweep_font_a`），命令行测试和 `MovieRendererEnd` 在内；GL 画布 35 个、无 Qt 构建 259 个通过。

**推送后要看的。** Windows 作业要不要跑 `cli_tcomposer`：测试比较的输出行里路径用 `/`，Windows 上 tcomposer 多半打印 `\`（没验证过），跑的话很可能失败，到时候按平台换分隔符或在 Windows 上跳过。

### 8.35 第 11b 步：引擎 API 的头和 `nexttoonzengine`（2026-11-26）

**头**（`include/engine/`，D3 的约束：没有模板，连标准库的也不用；全部 `noexcept`，错误用 `nt::Status` 返回；不带 Qt 类型，也不带 `TFilePath`、`TRasterPT` 之类的核心类型；字符串是 UTF-8 的 `const char *`。这样第一个非 C++ 的调用方要 C ABI 时，可以机械地派生）：
- `ntstatus.h`：`nt::Code`（值就是命令行的退出码：`invalidArgument` 2、`badInput` 3、`environment` 4、`internal` 5）和 `nt::Status`（码加一段消息，可复制）。
- `ntengine.h`：`nt::EngineConfig`（程序路径、系统路径的覆盖（如 tcomposer 的 `-TOONZROOT`）、日志回调、Q11-F 的两个钩子 `loadPlugins`、`installGraphics`）和 `nt::Engine`（`create()`、`openScene()`、`stuffDir()`）。一个进程只建一个：核心的各种注册表不能建两次。
- `ntscene.h`：`nt::Scene`，第一版只读：名字、所属工程、帧数、摄像机（`nt::CameraInfo`）、输出设置（`nt::OutputInfo`：范围、步长、缩小、位深、帧率、多媒体、线程数和分块的档位，还有不给 `-o` 时 tcomposer 会写到哪里）。以后的视图（调色板、关卡、xsheet）加在 `Scene` 上，不改这些。
- `ntpixelbuffer.h`：`nt::PixelBuffer`，Q11-A 定的格式（8 位或 16 位 RGBA、预乘、R、G、B、A 的字节顺序、行距、线性标记），11d 起由渲染填。
- `RenderJob` 的头留到 11c，与它的实现一起来，不先放一个没有实现的声明。

**实现**（新库 `nexttoonzengine`，`toonz/sources/engine/`）。`Engine::create()` 做 tcomposer 的 `main()` 在渲染之前做的事，顺序照旧，去掉属于外壳的部分（命令行、渲染农场、`-tmsg`、`tcomposer.log`、内存不足时的 `exit(2)`）：Qt 构建里没有应用对象就建一个 `QApplication`（Q11-D 的垫片；是 `QCoreApplication` 就报 `environment`），`setlocale(LC_NUMERIC, "C")`，`TThread::init()`，`TEnv` 的设置和系统路径，stuff 目录的检查（`environment`），`Preferences`、摄像机单位、工程根、库目录、缓存目录，`loadPlugins` 钩子，格式与特效的注册（`Tiio::defineStd()` 照样调两次），`installGraphics` 钩子，着色器接口。`openScene()` 做 tcomposer 读场景的那一段：本地路径、找工程（找不到是 `badInput`，消息与 tcomposer 相同）、文件名属性、文件在不在、读（`TException` 是 `badInput`；别的异常照 tcomposer 只记警告、照样用）；tcomposer 打印的 `Loading …`、`project: …`、`scene loaded` 经日志回调发出，11c 的外壳照样打印。库不链接 toonzqt 和 tnzglview。

**纹理样式的当前场景（第 51 条）**：`openScene()` 读的时候设成这个场景，与 tcomposer 一样；删掉一个场景时，只有它是当前场景才清掉。交给渲染任务管是 11e 的事。

**测试。**
- `tests/engine/`（新的测试程序 `nexttoonz_engine_tests`，10 条）：引擎由 `main()` 建一次（ctest 列出测试时不建），每个进程用 stuff 和参考工程的临时副本，结束时删掉。测的是：`Status`；一个进程只能建一个引擎；用的是给定的 stuff 目录；`raster_png_basic` 读出的东西（帧数、摄像机、输出设置、tcomposer 不给 `-o` 时的输出路径、日志消息的顺序）；**参考工程的每个场景都能打开，输出范围里的帧数与它的 golden 帧数相同**（35 个场景）；场景不存在、不属于工程、文件不是场景、没给路径时的码；同时开几个场景。
- `tests/core/test_engine_headers.cpp`：只包含头、只用头里内联的东西（码的数值、各结构的默认值），在两种构建的核心测试和 iPad 模拟器里都编译、都跑：这就是"头在无 Qt 构建里编译一次"的验证。

**CI 的目标列表**（8.22 节说的那两处）：`nexttoonz_engine_tests` 是新的测试程序，Sanitizers 作业（`workflow_sanitizers.yml`）和 `tools/vm/env.sh` 的 `NT_TARGETS` 要加上它，否则 ctest 把它当成失败的 `_NOT_BUILT`。这两处没改，等主会话同意。

**Linux 上的一处**：引擎测试在 Qt 的 offscreen 平台下读场景，第一次 `QFont()`（字体参数的默认值）让 fontconfig 解析它的配置并一直留着，LeakSanitizer 当成泄漏。不是我们的代码，照 `lsan.supp` 里 xcb、ICU 那两条的写法加了 `leak:libfontconfig.so`。

**结果（x86_64 macOS）：** 全部测试 622 个通过（引擎测试 10 个、头的测试 1 个在内）；无 Qt 构建三道检查通过（15 个库都不碰 Qt），260 个测试，iPad 模拟器里 171 个（头的测试在内）。tcomposer 和渲染的代码没动，golden 照样全过，没有另做 A/B。**结果（Linux 虚拟机，ASan、UBSan、LSan）：** `def602534` 的全量里，除照旧的 `golden_fx_sweep_font_a` 以外只有引擎测试因 fontconfig 失败；加了抑制（`391e7c8f0`）以后引擎测试 10 个全过；GL 画布 35 个、无 Qt 构建 260 个通过。

### 8.36 第 11c 步：`nt::RenderJob` 写文件，tcomposer 成为外壳（2026-11-26）

**`nt::RenderJob`**（`include/engine/ntrenderjob.h`，实现在 `engine/ntrenderjob.cpp`）：`Scene::newRenderJob(outputPath)` 做出来（路径照 tcomposer 用场景的 `decodeFilePath()` 解码；给空就用输出设置的），设置项有范围、步长、缩小、线程数（数字或 `threadsSingle`/`threadsHalf`/`threadsAll`）、分块大小（兆字节或 `tilesNone`/`tilesLarge`/`tilesMedium`/`tilesSmall`）、多媒体模式，不设的取输出设置，算法照搬 tcomposer 的 `main()`（线程数照样裁到 1 到处理器数）。`run()` 是 tcomposer 的 `generateMovie()` 原样搬过来：时间伸缩、立体、场序、多媒体、`buildSceneFx`、`MovieRenderer`/`MultimediaRenderer`，Windows 上 AVI 编解码器的检查。等的方式从 `QCoreApplication::exec()` 换成主线程派发器的 `waitUntil()`（Qt 派发器照常处理事件），结束以渲染真的结束为准。

**逐帧报告**（`nt::FrameReport`：帧号、多媒体时的列、写成还是失败、写的是哪个文件（立体时 `<左> and <右>`）、失败的原因）。回调在哪个线程上到照 Q11-B：默认经派发器送到主线程，`run()` 返回之前全部送到；`CallbackThread::render` 让它在渲染线程上直接到（tcomposer 用这个，与它原来的监听者在同一个线程、同一个时刻打印）。

**第 54 条修了**（单独的提交 `ca04a816e`）：`MovieRenderer::Listener` 加了 `onSequenceFailed()`，有帧计算失败的渲染结束时代替 `onSequenceCompleted()` 调；默认什么都不做，应用的渲染命令不受影响。`MultimediaRenderer` 在它上面结束那一列的事件循环（多媒体渲染原来也会卡住）。渲染任务两个都等。tcomposer 遇到这样的帧现在以退出码 255 结束（与存不进去的帧相同），进了发布说明。

**tcomposer 成为外壳**：留下的是它的命令行（TCli 和系统路径的选项）、渲染农场（`-farm`、`-id`、`-tmsg`）、`tcomposer.log`、内存不足时的处理、它打印的行、它的退出码；场景、渲染都经引擎。它自己建 `QApplication`（引擎复用，Q11-D），经两个钩子装插件和 `TGLView`（Q11-F）。引擎的日志消息照 tcomposer 原来的样子打印：`Loading` 前空一行，信息和警告在标准输出，错误在标准错误。应用包里多了 `libnexttoonzengine`（应用本身不链接它）。

**行为的变化**（都进了发布说明）：
- 计算失败的帧：从一直等到退出码 255（第 54 条）；
- `-range` 起点在终点之后、`-step` 小于 1：原来什么都不渲、一直等（`-step 0` 是死循环，改之前实测过），现在打印原因、退出码 1；`-shrink 0` 原来就是那一帧存不进去、退出码 255，不变；
- 场景读不进来时异常的消息从标准输出改到标准错误（与"Couldn't find the project"一致），退出码照旧 254。

**测试。**
- 11a 的 15 条命令行测试一条没改，全过；新加一条：空范围和步长小于 1 退出码 1、不写文件。
- `tests/thread/test_movierenderer.cpp` 的第二条改成修好以后的样子：有帧失败时 `onSequenceFailed()` 来一次、`onSequenceCompleted()` 不来。
- `tests/engine/test_renderjob.cpp`（5 条）：渲输出范围、主线程报告在 `run()` 返回前全部到且都在主线程上；范围、步长和渲染线程上的报告；默认值取自输出设置；输出路径的解码（`+outputs` 这类目录别名；文件名里的 `$scenename` 不展开，与 tcomposer 相同）；空范围和步长小于 1 什么都不渲。
- 头的测试加了 `ntrenderjob.h`。

**Linux 上查出的一处（`a80960aa1`）**：ShaderFx 的 `ShadingContextManager` 要找应用对象下名为 `mainScope` 的子对象，原来的 tcomposer 建了它，外壳改写时丢了；带断言的构建（Linux 清洁剂构建）里每次渲染都崩。tcomposer 照旧建它，引擎在应用对象没有它时也建一个。

**结果（x86_64 macOS，`a80960aa1`）：** 全部测试 627 个通过（11a 的命令行测试和全部 golden 在内）；35 个场景 × `-nthreads` 1 和 8，634 帧与第 11a 步逐字节相同；无 Qt 构建 15 个库不碰 Qt、260 个测试，iPad 171 个。TSan：引擎测试 15 个通过，只有已知的第 38 条；tcomposer 的 TSan 版 8 线程渲全部场景，报告是第 38、43 条，外加 `toperators.cpp` 里 `premultiplyTable`/`depremultiplyTable` 懒建表的竞争（这次第一次在分组里看到，代码没动过，还没查是不是老问题，记为待查）；`toonz_raster_basic` 在 TSan 下超时（第 10 步就见过的 TSan 运行时自己卡住，普通构建不会），没有残留进程。**结果（Linux 虚拟机）：** 597 个测试里 596 个通过（照旧只有 `golden_fx_sweep_font_a`）；GL 画布 35 个、无 Qt 构建 260 个通过。

### 8.37 第 11d 步：像素缓冲、start/wait/cancel（2026-11-27）

决定见第 10 节（2026-11-27 的那条）。之前先修了第 56 条（`premultiplyTable` 的懒建表，`85c72b74a`，634 帧逐字节相同）。

**`MovieRenderer` 一侧**（`850dc489c`）：
- `Listener::onFrameRasters(frame, left, right)`：每帧在 `saveFrame` 里后处理完（伽马、64 位转 32 位、水印、场景编号）以后交出写出器拿到的栅格，在同一帧的 `onFrameCompleted()` 之前、同一个线程上。
- `setWriteFiles(false)`：不建写出器、不写盘，也不出电影格式的声轨和场记板帧；后处理照输出路径的格式做。写出器的三个回答在没有写出器时推出来：支不支持 64 位（不支持的帧写出器是 apng、webm、gif、mov、mp4、3gp 这几个，`is64bitOutputSupported()` 返回 false 的那些），写不写线性色彩空间（`Tiio::makeWriter()` 问出来，与写文件时同一个问法），EXR 的写出伽马（输出设置里那个格式的属性，写文件时也是这一组属性）。
- 写文件的路径一处没变（A/B 逐字节相同）。

**引擎一侧**（`6a6ae9d01`）：
- `setOutput(files | buffers | filesAndBuffers)`。报告里带推导出的格式名、`nt::PixelBuffer`（RGBA8 或 RGBA16，预乘，R、G、B、A 字节顺序，16 位通道小端，行从上到下，线性标记）和它的 `buffer_pixels`；立体输出两个缓冲。float 帧（RGBA32f）和多媒体渲染没有缓冲，报告里注明原因。主线程模式下缓冲连同报告复制一份送到主线程。
- `nt::pixelHash()`：契约第 3 节的 `buffer_pixels`；SHA-256 是 tnzcore 新加的 `TSha256`（`74257bd83`，FIPS 180-4 的例子值，两种构建和 iPad 都测）。
- `start()` 立即返回（多媒体渲染这一版在 `start()` 里渲完）；`wait(超时)` 在主线程上处理事件直到渲染结束或超时，有超时时另起一个线程隔 10 毫秒投一个空任务把它叫醒（没有事件时 Qt 派发器的等待会一直睡）；不在主线程上：Debug 构建里 `assert`，否则返回 false 和 `environment`。`run()` 就是这两步。
- `cancel()`：任何线程上都可以调，报告里也行；它调 `TRenderer::stopRendering(false)`（只告知，不等），之后的监听回调也回 false。取消以后计算失败的帧（其实是没算的）不报告，算进 `framesSkipped()`；结束时还没报告过的帧也算进去。取消不算错误：`status()` 是 ok。
- 多媒体渲染的帧总数在渲染时是估计（列数乘帧数，tcomposer 原来就这样），结束时改成实际渲了的数；它的 `status()` 只看有没有失败。
- 删掉一个还在渲染的任务：先取消，再等它结束。

**测试**（`tests/engine/test_renderbuffers.cpp`，8 条）：
- 哈希与 Python 的 hashlib 对同样字节算的值相同（8 位、16 位加线性、行后有填充）；
- 同一次渲染里，每帧的缓冲与写出的 PNG 读回来的像素比：不透明的像素逐字节相同，半透明的在 PNG 存非预乘带来的舍入以内（差不超过 1），整帧不透明时两个哈希相同；
- 只出缓冲时不写任何文件，缓冲与写文件那次的相同（推出来的写出器回答与真的写出器一致）；
- 64 位输出（tif）给 RGBA16；
- 多媒体渲染没有缓冲、注明原因；
- `wait(0)` 立即返回，再 `wait(-1)` 等到结束；
- 在第一帧的报告里（渲染线程上）取消：ok、`canceled()`、至少一帧写成、有没算的帧、三个计数加起来等于总数；
- 在别的线程上 `wait()`：false 和 `environment`（只在没有断言的构建里跑，有断言时那是故意停下程序）。

**结果（x86_64 macOS，`6a6ae9d01`）：** 全部测试 637 个通过（引擎测试 23 个、TSha256 2 个在内）；35 个场景 × `-nthreads` 1 和 8，634 帧与第 11d 步之前（第 56 条修好以后）逐字节相同；无 Qt 构建 15 个库不碰 Qt、262 个测试，iPad 173 个；TSan 下引擎测试连跑两次、线程测试一次，报告只有已知的第 38 条（取消、渲染线程上建缓冲、主线程送达都没有报告）。**结果（Linux 虚拟机）：** 606 个测试里 604 个通过：照旧的 `golden_fx_sweep_font_a`，和一次 `VectorWithoutQt.PliFilesAreDrawnTheSameInEightThreads`（`vec_styles.pli` 第 1 帧在 8 个线程里有一个画得不一样）；这一条单独再跑 40 次（一半在别的进程同时占满处理器时）全过，记为已知问题第 57 条，与这一步无关（这一步没碰矢量绘制）。GL 画布 35 个、无 Qt 构建 262 个通过。

**之后：第 57 条在时间盒里查了（决定（2026-11-27，所有者委托主会话拍板）：约两小时机器时间，查到就修、查不到就留下 dump 机制）。** 测试失败时现在会 dump 错的帧、对的帧和不同处的笔画与样式（`ddcb4198b`）。那一帧的 8 种样式里，纹理样式画矢量笔画时用了函数里的静态变量存纹理坐标，几个线程共用（`6eb3decd0`，改成局部变量，输出不变）；这是最可能的原因，但没能复现，所以只能说修后本机 TSan 50 次、虚拟机 60 次（各一半满负载）都没再见到。其余依赖全局状态的样式列在已知问题第 57 条里。修后 A/B：除 `fx_sweep_font_a` 以外 630 帧与第 11d 步逐字节相同；`fx_sweep_font_a` 的 4 帧与今天早些时候的渲染不同，用不带这个修法的构建再渲一次也是同样的结果（317 帧逐字节相同），是 macOS 系统字体状态的变化（3.4 节说的"字体隔夜就会变"），与修法无关。全部测试 637 个通过，无 Qt 262 个、iPad 173 个。

### 8.38 第 11e 步：栅格样式特效的帧号显式传递，第 51 条（2026-11-27）

**第 48 条 (c) 的第一层**（`df8b23011`，Q11-E）。`TRop::convert` 的两个带调色板的重载加了最后一个参数 `frame`（默认 -1：照旧用调色板的当前帧，别的调用方不变），一路传到 `do_convert`、`renderRas32`、`computePaletteFx`，后者不再读 `plt->getFrame()`。`TLevelColumnFx` 里那两处颜色表转换（抗锯齿柔化之前、和普通的转成彩色）把帧号传下去，`PaletteFrameScope` 从 `StyleFxs` 改成 `Colours`：只有动画调色板为颜色上锁切帧，没有动画的调色板不再上锁。特效拿到的帧号与原来切过去的帧相同，输出不变。`StyleFxs` 这个用法删了。

**第 51 条**（`2a0b3c893`）：
- 库里：自定义纹理（路径带目录，项目的 `+extras/...`）在没有当前场景时当作读不到，与文件不存在相同（128×128 的空纹理），不再解引用空指针。
- 引擎里：渲染任务开始时把它渲的场景设为纹理样式的当前场景。以前当前场景是最后打开的那个：开了 A 再开 B 以后渲 A，A 的纹理会按 B 的工程解码。
- 引擎测试的对照顺带查出第 58 条：纹理是图像序列而文件一个都不在时死循环（文件夹不在时抛出），同一个提交里修了。
- Linux 虚拟机里同一条测试又查出第 59 条：`computeCentroid`（纹理样式的 AUTOMATIC 放置）的状态是全局变量，几个渲染线程同时用时读出界（AddressSanitizer 报堆越界）；改成每线程一份（`30a2fa588`），输出不变，修后在虚拟机里连跑 10 次全过。

**测试。**
- `tests/toonzlib/test_texture_style.cpp`（2 条）：没有当前场景时的自定义纹理；文件不在的纹理序列。
- 引擎 `RenderBuffers.TheRenderedSceneDecodesItsTextures`：渲 `texture_sequence_tlv`，再打开另一份工程（删了纹理文件）里的场景以后同一个任务再渲一次，8 帧的缓冲哈希相同；那份工程里的 `texture_sequence_tlv` 渲出来不同（证明纹理确实影响画面）。把渲染任务设当前场景那一行去掉，这条测试失败。
- 引擎测试程序因此也带上了 lzo 的两个辅助程序（tlv 关卡要它们）：以前引擎测试里的 tlv 场景读不出帧，画出来是空的，测试没有发现，因为没有哪条测试看 tlv 的内容。

**结果（x86_64 macOS，`30a2fa588`）：** 全部测试 640 个通过；35 个场景 × `-nthreads` 1 和 8，634 帧与第 57 条修好以后逐字节相同（`texture_sequence_tlv` 和三个动画调色板场景在内：去掉锁以后多线程仍然每帧都对）；无 Qt 构建 262 个、iPad 173 个。TSan 下 tcomposer 8 线程把 `texture_sequence_tlv`、`animated_palette_tlv_aa`、`animated_palette_pli_cmapped`、`vector_styles` 各渲 3 次，报告只有已知的第 38 条，调色板、纹理样式里一次也没有。**结果（Linux 虚拟机）：** `2a0b3c893` 的全量 609 个里 607 个通过：照旧的 `golden_fx_sweep_font_a`，和新测试查出的第 59 条；修了第 59 条（`30a2fa588`）以后，那条测试和两条纹理样式测试连跑 10 次全过；GL 画布 35 个、无 Qt 构建 262 个通过。

### 8.39 第 11 步整体（2026-11-27）

第 11 步拆成 11a 到 11e（8.34 到 8.38 节），在本地分支 `wip/phase2-step11` 上（从第 10 步末端切出，第 10 步已经合进 `nexttoonz/phase0`），没有推送、没有合并。合起来：
- **引擎 API 的第一版**（`include/engine/`，库 `nexttoonzengine`）：`nt::Engine`（进程的核心设置，经钩子装插件和桌面 GL）、`nt::Scene`（打开场景、只读的帧数、摄像机、输出设置）、`nt::RenderJob`（渲成文件或像素缓冲，逐帧报告，start/wait/cancel）、`nt::PixelBuffer` 和 `nt::pixelHash()`（契约里的 `buffer_pixels`）。头没有模板、没有异常、不带 Qt 和核心类型，在无 Qt 构建和 iPad 模拟器里编译。
- **tcomposer 是引擎 API 的外壳**：命令行、渲染农场、日志、打印的行、退出码都照旧（`tests/cli` 的命令行测试一条没改），场景和渲染经引擎。
- **决定**：Q11-A 到 Q11-G（2026-11-25）、像素哈希的契约 (b)（2026-11-26）、第 11d 步的五处取舍（2026-11-27）、第 57 条的时间盒（2026-11-27）；迁移表加了 11.1（tconverter）、11.2（tcleanupper）、11.3（动画调色板按帧快照）、19b（stdfx 进无 Qt 构建）。
- **行为的变化**（都进了发布说明）：计算失败的帧不再让 tcomposer 卡住，退出码 255（第 54 条）；`-range` 起点在终点之后、`-step` 小于 1 从卡住改成打印原因、退出码 1；读场景失败时异常的消息改到标准错误；引擎层取消不算错误；没有当前场景、或纹理序列的文件不在时，纹理样式当作读不到（第 51、58 条）。
- **修了的老问题**：第 51、54、55、56、58、59 条，第 57 条的最可能原因（没能复现，只能说修后没再见到），第 48 条 (c) 的第一层。
- **渲染输出**：每一子步都与前一步逐字节相同（35 个场景 × 1、8 线程，634 帧）。

**人工验收清单**：在快照 `local/snapshots/2026-11-27_30a2fa588_step11-end/ACCEPTANCE.md` 里，对照的是第 10 步末端的快照。这一步界面不受影响，重点是 tcomposer 的命令行用法、取消、失败与坏参数、带自定义纹理的场景。

**推送后要看的 CI。**
- **Windows**（盲改，手动触发一次）：
  - 新的 DLL `nexttoonzengine`：`NT_ENGINE_API` 的导出（`ntexport.h`，`NT_ENGINE_BUILD`）、tcomposer 链接它、Windows 安装包和便携版要带上它（打包脚本没改，要看）；
  - tnzcore 的 `TSha256`（`DVAPI`）；
  - `thread_local`（`trastercentroid.cpp`）在 MSVC 上；
  - `engine_test_main.cpp` 的 `_getpid`；
  - `cli_tcomposer` 的路径分隔符（8.33 节那条）。
- **Linux（gcc、clang）**：引擎测试、命令行测试（xvfb 下）；gcc 对 `ntrenderjob.cpp` 里带初始化的结构体和 lambda 的告警。
- **Sanitizers**：`nexttoonz_engine_tests` 已在目标列表里；新加的 fontconfig 的 LSan 抑制；第 57 条那条测试若再失败，取 CI 产物里 `NEXTTOONZ_HASHES_FILE` 旁边的 `issue57_*.pam`、`.txt`。
- **macOS arm64**：引擎测试（缓冲哈希只和同一次渲染比，不依赖平台）；`TSha256` 的测试向量。
- **无 Qt 作业**：多了 `test_engine_headers.cpp`、`test_tsha256.cpp`，iPad 模拟器里应为 173 个。
- **Fixture Guard**：第 11 步没有改 fixture、golden 和校验和表。

**末端的结果（`30a2fa588` 的代码，`8dce8824d`）。** x86_64 macOS：全部测试 640 个通过；634 帧与第 10 步末端逐字节相同（`fx_sweep_font_a` 的帧随系统字体状态变，与代码无关，见 8.37 节）；无 Qt 构建 262 个、iPad 173 个；TSan 下引擎测试、线程测试和调色板、纹理场景的 8 线程渲染只有第 38 条。Linux 虚拟机（ASan、UBSan、LSan）全量：609 个里 608 个通过（照旧只有 `golden_fx_sweep_font_a`），GL 画布 35 个、无 Qt 构建 262 个通过。

**打包（推送前补的，2026-11-27）**：tcomposer 要 `libnexttoonzengine`，三个平台的包都要带上它。
- macOS（`workflow_macos.yml` 的 "Introduce Libraries and Stuff"）：`macdeployqt` 处理 `Contents/MacOS` 里的程序和它们用到的库，库是 CMake 拷进 `Contents/MacOS` 的（`toonz/CMakeLists.txt`，第 11c 步加了引擎库），之后的 "Modify Library Paths" 按通配处理 `Frameworks/*.dylib`：**无需改**。推送后手动触发一次带打包的 macOS 运行，看 `.app` 里有它。
- Linux（`cmake --install` 和 AppImage）：库按名单装到 `lib/opentoonz`（`toonz/CMakeLists.txt` 的 `install(FILES …)`）：**加上了**；同一份名单在 Windows 交叉编译的分支里也有一份，一起加了。冒烟测试原来只看 `tconverter` 的 `ldd`，加了 `tcomposer`。
- Windows（`workflow_windows.yml` 的 "Create Package"）：MSVC 构建把所有 DLL 放在同一个目录（顶层 CMake 的 `CMAKE_RUNTIME_OUTPUT_DIRECTORY`），打包时按通配 `RelWithDebInfo\*.*` 拷：**无需改**。没有别的安装包脚本（`toonz/install/` 里的是 Toonz 7.1、Qt 4 时代的旧脚本，没人调用）。

**试合并 `nexttoonz/phase0`（`b260b6284`，第 10 步的合并加 KD-7）**：`git merge-tree` 没有冲突，文档也没有。

### 8.40 第 11.1a 步：tconverter 的命令行测试和 A/B 工具（2026-11-27）

只加测试和工具，不改被测的代码（决定见第 10 节 2026-11-27 的那条）。

**命令行测试**（`tests/cli/test_tconverter_cli.py`，ctest 里的 `cli_tconverter`，16 条）：四条转换路径（全彩到全彩、全彩到 tlv、tlv 和 pli 到全彩），`-w`、`-range`、`-s`、只给扩展名，用法错误、源不存在、`pli` 和 `3gp` 目标、坏的和缺的场景。照现状钉住了几处不对的行为，测试里都写明了：
- 第 60 条：macOS、Windows 上 tlv 的转换每帧失败、退出码 0，写 tlv 结束时偶尔崩溃；Linux 上这些转换是好的，但带断言的构建里写 tlv 结束时引用计数的断言停下。
- 第 61 条：`-w` 对矢量关卡崩溃；`-w 100` 给出 101×57。
- tconverter 不注册 toonzlib 的样式，带纹理、MyPaint 等样式的关卡读不了（"Unknown color style id"，退出码 255）。轻用途的引擎（Q11.1-A）要不要注册它们，11.1b 时要定。
- tconverter 没有 `-TOONZROOT`，stuff 目录来自 `SystemVar.ini`：Linux 上在 `~/.config/OpenToonz`，测试给它一个自己的 `HOME`；macOS 上是应用包里的那份（装好的 stuff，如果有），tconverter 写出的东西都不取决于它。CMake 告诉测试构建有没有断言、有没有清洁剂。

**A/B 工具**（`toonz/build-phase1/ab/phase2/ab_tconverter.py`，与 `ab_tcomposer.py` 一样不在仓库里）：用一个 tconverter 跑固定的一组转换（全彩、矢量、tlv 各到 tif、png、tga、bmp、jpg，全彩到 tlv，`-w`、`-range`、`-s`，参考工程的每个 pli 到 png，一共 33 组），比两次运行的每个文件的字节、退出码和打印的行；字节不同而像素相同的图像单独计数（第 11.1 步的标准是字节相同）。同一个构建跑两次：198 个文件逐字节相同，这些格式都不写时间戳。

**结果**：macOS 上命令行测试连跑 6 次全过；Linux 虚拟机的清洁剂构建里 `cli_tconverter` 和 `cli_tcomposer` 连跑 3 次全过。

### 8.41 第 11.1b 步：引擎的轻用途、只读场景文件、`nt::ConvertJob`（2026-11-30）

按第 10 节 2026-11-27 的两条决定（Q11.1-A 到 D，Q11.1-A 的细化）。tconverter 还没改（11.1c），它的输出不变。

**接口**（`include/engine/`，只加不改；`openScene()` 多一个有默认值的参数）：
- `EngineConfig::use`：`EngineUse::render`（默认，与以前相同）或 `EngineUse::levels`。
- `Engine::openScene(path, status, SceneOpen how = inProject)`：`SceneOpen::fileOnly` 只读场景文件本身（`ToonzScene::loadTnzFile()`，tconverter 的 `-s`），不找工程，不设任何全局的东西。这样打开的 `Scene` 只给设置：`projectName()` 和 `output().path` 是空串，`newRenderJob()` 返回 `invalidArgument`。读到一半出错照 tconverter 的做法：日志里一条警告，场景照样返回；文件不在是 `badInput`。轻用途的引擎只能这样打开（`inProject` 返回 `invalidArgument`）。
- `Engine::newConvertJob(source, target, status)` 和新头 `ntconvertjob.h` 的 `nt::ConvertJob`：与 `RenderJob` 同一种风格。创建时读源关卡的帧列表，失败时返回 `badInput`；目标是 pli、3gp 返回 `invalidArgument`，消息是 tconverter 的原话。之后可以设 `setRange`、`setWidth`、`setScene`（取输出设置里该格式的属性和重采样质量），`setFrameCallback`（每帧一次，在调用线程上，报告帧号、帧名、成没成）。`run()` 同步、只跑一次、不用线程池、不要求主线程。

**轻用途做的事**（`Engine::createForLevels`）就是 tconverter 的 `main()`，顺序不变：
- TEnv 的四步，加上可选的系统路径；`Tiio::defineStd()`、`hasMainLoop(false)`、`initImageIo()`，再调 `installGraphics` 钩子（`loadPlugins` 不调）。
- 不建应用对象，不调 `TThread::init()`，不注册特效，不读工程。
- 比 tconverter 多两样：`initColorFx()`（只是样式注册表；第 11.1a 步测出 tconverter 读不了的 id 103 是 colorfx 的笔画样式，不是 toonzlib 的，toonzlib 的样式随库加载自己注册），以及样式读文件用的库目录（与 tcomposer 相同的五个 `setRootDir`）。
- 渲染用途的 `create()` 只是把系统路径和库目录两段抽成函数，行为不变。

**`nt::ConvertJob` 与 tconverter 的出入**：四条转换路径逐行照搬，连同几处怪处：
- 范围起点在最后一帧之后时，取从第一帧起到终点的帧；
- tlv 帧尺寸不一致时停下，消息照旧，状态是 `badInput`；
- 读不出的矢量帧不进第二轮，而第二轮仍按位置配帧号。

只有两处不同：
- 全彩转 tlv 的新调色板用 `TPaletteP` 管。tconverter 用 `std::unique_ptr` 管，同时它又在图像和写出器的引用计数里，于是被提前删掉。这是第 60 条的后一半，见已知问题。
- 对矢量关卡给 `-w` 时不问图像尺寸（第 61 条，原来是空指针）。

tconverter 在 tlv 帧数不一致时 `exit(1)` 不析构写出器；这里写出器照常析构。

**查实的旧问题**（已知问题）：
- **第 62 条**：tconverter 把矢量转栅格，每帧都是 1×1 的空图，帧读出来不带调色板，`TVectorImage::getBBox()` 因此为空。第 11.1a 步 A/B 里矢量的各组都是 1×1，逐字节相同没有验到内容。主会话定在 11.1c 修（第 10 节 2026-11-30 的决定）；本步照现状钉住。
- **第 63 条**：没有应用对象时 ffmpeg 的目录也找不到，stderr 有两行 Qt 的警告。
- **第 11.1a 步的漏项**：`cli_tconverter` 加进了 ctest，但清洁剂 CI 作业只构建一份目标清单，里面没有 tconverter。已补进 `workflow_sanitizers.yml` 和 `tools/vm/env.sh`（`30a9edc36`，单独一个提交）。

**测试**：
- `tests/engine/test_scenefile.cpp`（4 条）和 `test_convertjob.cpp`（9 条）两个测试程序都编：渲染用途的引擎转换起来与轻用途相同。
- 新的测试程序 `nexttoonz_engine_levels_tests` 用同一个 `engine_test_main.cpp`，定义 `NEXTTOONZ_ENGINE_LEVELS` 后建轻用途的引擎，另加 `test_levels_engine.cpp`（不建应用对象、不按工程打开场景）。它进了 CI 的两处目标清单。
- `tests/core/test_engine_headers.cpp` 多包含新头。
- tlv 的转换要等 11.1c 的 lzo 修法（测试程序没有应用对象），本步的测试不碰 tlv。

**结果**：macOS 上全量 ctest 669 条全过；tcomposer 的 A/B（35 个场景 × 1、8 线程，634 帧）与第 11 步末端逐字节相同（渲染用途的 `create()` 只是重排了代码）；无 Qt 构建 262 条、iPad 模拟器 173 条全过（新头不带 Qt）。Linux 虚拟机的清洁剂构建（`54add5960`）：除了一向失败的 `golden_fx_sweep_font_a`，两个测试程序里各有两条失败，都由 11.1c 修好：`FullRasterToFullRaster` 读回 tif 的尺寸时 LeakSanitizer 报 `TLevelReader::getImageInfo()` 的泄漏（第 65 条，测试改用 `TImageReader`）；`WidthForVectorsDoesNotCrash` 里空的包围框按宽度缩放出 NaN，UBSan 报浮点转整数（第 62 条修好以后框不再为空）。无 Qt 构建 262 条全过。macOS 上这一步的 tcomposer A/B 用的可能是包里旧的引擎库（见 8.42 节"开发构建的一处坑"），以 8.42 节的 A/B 为准。

### 8.42 第 11.1c 步：tconverter 成为外壳，第 60、61、62 条（2026-11-30）

按第 10 节 2026-11-27 的两条决定和 2026-11-30 的那条（第 62 条在本步修）。

**tconverter**（`tconverter/tconverter.cpp`，604 行变成 257 行）只剩外壳：
- 照旧解析命令行（TCli），照旧检查和提问：源不在、扩展名、只给扩展名时写在源旁边、`-s` 的场景、pli 和 3gp 目标、目标已在时问 Y/N。
- 打印的行和退出码照旧。在 Linux 上照旧先建 `QGuiApplication`。
- 其余交给引擎：轻用途的 `Engine`（`installGraphics` 钩子装 `TGLView::install()`）、`openScene(..., fileOnly)`、`newConvertJob()`。帧失败的那行由帧回调打印：tlv 源用帧号（"Frame 1"），别的用帧名（"Frame 0001"），与以前相同。
- 只链接 `nexttoonzengine`、tnzbase、tnzcore、tnzglview 和 Qt。

**修法**：
- **第 60 条前一半**：没有应用对象时，`tcodec_qt.cpp` 用 `TSystemQtSemantics::applicationDirPath()` 找程序旁边的 lzo 辅助程序。这是第 6c 步起 TEnv 用的同一个函数，就是决定里的"经 TEnv 给出程序目录"；有应用对象时照旧用 Qt 的。
- **第 60 条后一半**：调色板的所有权，11.1b 已在引擎里修。虚拟机的 LeakSanitizer 随后又查出另一半：`TLevelWriterTzl` 收下调色板时加一次引用，却只在写 tpl 的那个分支里释放。tpl 已在、调色板没改时（tconverter 先自己写了 tpl，正是这种情况）就泄漏；以前被双重所有权的提前删除盖住，表现为那条引用计数的断言。改成不论写不写都释放（`image/tzl/tiio_tzl.cpp`，一行，`f126886f2`），转换输出逐字节不变（macOS 的 A/B 前后 296 个文件相同）。
- **第 61 条**：11.1b 已修。
- **第 62 条**：`nt::ConvertJob` 读出矢量帧后设成关卡的调色板。

**与以前不同的、没有列为修复的**（发布说明"行为的变化"一条）：
- **colorfx 的样式能读了**。要从库里读文件的样式还要 tconverter 找得到 stuff；macOS 上它按相对当前目录的路径找 `SystemVar.ini`，第 64 条。
- **`-s` 的场景里有标准特效时，场景能完整读入**。以前 tconverter 不链接 stdfx 库，读到特效抛出异常，打印"There were problems loading the scene…"；现在引擎链接 stdfx，特效的声明随库加载就注册了，不再打印。输出设置在特效之前读，结果不变。
- **矢量第一轮读帧失败的消息**用帧名（以前用帧号）。
- **读关卡时的标准库异常**也打印成 "Untrapped exception"。
- **tlv 帧尺寸不一致时**，写出器照常析构（以前 `exit(1)` 不析构）。

**测试**：
- `tests/cli/test_tconverter_cli.py` 改成修后的行为，15 条：
  - tlv 两条路径在所有平台上都转好；
  - 矢量帧不是 1×1、非空；
  - `-w` 对矢量按宽度缩放；
  - `vec_styles.pli` 能读；
  - **`test_vectors_draw_what_the_renderer_draws`**：`vec_circle.pli` 第 1 帧加 `-w 297`，与 tcomposer 渲的同一帧（`vector_basic` 的 golden，摄像机 320×180、每英寸 20 像素，矢量的单位是每英寸 53.33）比，两边裁到画出的范围，尺寸差不超过 1 像素，每通道平均差小于 4（满 255），差 32 以上的像素少于 6%。macOS 上量到 0.5、0.3、0.5、1.4 和 2.3%，差都在边缘的抗锯齿上。
  - macOS 的 stuff 照 Linux 给 `HOME` 的办法，由工作目录里的一份 `OpenToonz.app/Contents/Resources/SystemVar.ini` 给（第 64 条）。
- `tests/engine/test_convertjob.cpp` 改成修后的尺寸，加了全彩转 tlv 再转回、tlv 转全彩两条。轻用途的测试程序没有应用对象，正好验第 60 条的前一半。

**A/B**（`ab_tconverter.py`，工具也照上面给 macOS 一份 stuff，在工作目录里运行）：
- **macOS 改前**（11.1a 时的 `conv_a`）**对改后**：全彩的各组（png 到五种格式、`png_width`、`png_scene_tif`）逐字节相同。不同的都在预期的组里：
  - tlv 转出的 6 组（以前每帧失败、没有文件）；
  - 全彩转 tlv 的 2 组（tlv 文件不同，tpl 相同，打印的行少了每帧的失败）；
  - 矢量的 18 组（以前 1×1）；
  - `pli_width`（以前崩溃）；
  - `vec_styles` 的 6 组（以前退出码 255）；
  - `pli_scene_png` 少了"There were problems loading the scene"那两行（见上）。
- **macOS 改后对 Linux**（虚拟机的清洁剂构建 `f126886f2`，A/B 工具关掉泄漏检测：offscreen 平台下 Qt 自己有几百字节的泄漏，测试用 xvfb 不受影响）：
  - tlv 和全彩的各组 148 个文件逐字节相同。第 60 条的验收（macOS 修后与 Linux 原本就好的输出逐字节相同）达到：tlv 转出的 6 组与 Linux 改前的输出（`linux_before`）也逐字节相同。全彩转 tlv：tpl 各处都相同；tlv 文件改后两个平台相同，而 Linux 改前的那份不同，因为改前 tconverter 在写出器收尾（写帧数和索引）之前就被引用计数的断言停下了，那份 tlv 本来就不完整。
  - **矢量的各组没有达到逐字节相同**（这是 2026-11-30 的决定里写的验收）。两个平台都走 CPU 光栅化（强制 GL 在两边都写不出文件），alpha 逐像素相同，只是半透明边缘像素的颜色差 1 左右（预乘后），png 存的是去预乘的值，于是放大成十几（例：macOS (27,27,63,28)，Linux (18,18,54,28)）。`-w 297` 时也是这样，而 tcomposer 渲同一关卡（`vector_basic`）在两个平台上逐字节相同。按 golden 的跨平台容差（预乘后通道差超过 2 的像素不超过 0.5%），148 帧里 132 帧达到；没达到的是 `vec_styles` 的帧（golden 里含它的 `vector_styles` 场景也只在 Linux 上比，就是因为这个）、jpg（有损编码把差异放大）、`vec_dot` 的一帧（0.55%）。主会话按 golden 的跨平台标准接受（第 10 节 2026-11-30）；随后半小时查了颜色类型的线索：不是它（tcomposer 用同一个颜色类型却两平台逐字节相同），两条路径真正的不同是 `TVectorRenderData` 的参数，改成 tcomposer 的会改变 macOS 的输出，所以没改，详见已知问题第 62 条。

**开发构建的一处坑**：macOS 上应用包里的 tconverter、tcomposer、`libnexttoonzengine` 是 `OpenToonz` 目标链接后的 POST_BUILD 复制进去的。只改了引擎或 tconverter 时，`OpenToonz` 不重新链接，包里的就是旧的，而命令行测试和 golden 用的正是包里的。本步的验证先删掉包里的 `OpenToonz` 强制重新链接。第 11 步的各子步都改了 toonzlib，应用每次都重新链接，不受影响；11.1b 的 macOS A/B 可能受了影响，以本步的为准。

**结果**：
- **macOS**（`5fc5c45b9`）：全量 ctest 673 条全过；tcomposer 的 A/B 634 帧与第 11 步末端逐字节相同（应用重新链接过，包里的引擎和 tconverter 是新的，也补上了 11.1b 的 A/B）；无 Qt 262 条、iPad 模拟器 173 条全过。写出器的修复（`f126886f2`）之后，引擎、命令行、toonzlib 和 tlv 的 golden 共 220 条再跑一遍全过，tconverter 的 A/B 前后 296 个文件逐字节相同。
- **Linux 虚拟机的清洁剂构建**（`f126886f2`）：642 条里 641 条过，只剩一向失败的 `golden_fx_sweep_font_a`；`cli_tconverter` 和两个引擎测试程序全过；canvas_gl 35 条、无 Qt 262 条全过。`5fc5c45b9` 那次还有三条失败，就是上面写出器的泄漏。
- **TSan** 没跑：`ConvertJob` 只在调用线程上跑，不用线程池；渲染路径没改。

### 8.43 第 11.2a 步：tcleanup 的命令行测试和 A/B 工具（2026-11-30）

只加测试和工具，不改被测的代码（决定见第 10 节 2026-11-30 的那条）。

**命令行测试**（`tests/cli/test_tcleanup_cli.py`，ctest 里的 `cli_tcleanup`，13 条）：
- 每条在参考工程的新副本上运行，共用一份 stuff 的副本。stuff 的给法与 tconverter 的测试相同：Linux 上给一个 `HOME`，macOS 上在当前目录放一份 `OpenToonz.app/Contents/Resources/SystemVar.ini`。
- 覆盖的用法：
  - 清理 `raster_png_basic`：打印的每一行；写出 tlv、tpl 和 nopaint 的两份；场景被覆盖，带 `.bak` 和场景图标；`tcleanup.log` 有记录。
  - 第二次运行跳过已清理的帧；`-overwriteAll` 重新清理，结果逐字节相同；`-onlyvisible`。
  - 没有要清理的关卡时只存场景。
  - `.cln` 设置文件清理旁边的 tif，不存场景。
  - 用法错误退出 1；场景不在或读不了退出 253。
- 照现状钉住的错处：
  - 第 66 条：默认清理调色板的路径多一个空格。
  - 第 67 条：`-overwriteNoPaint` 对清理过的关卡什么都不做。
  - 场景或设置文件不在工程里时（设置文件只有放在 `scenes` 里才找得到工程），解引用空的工程，崩溃。
  - macOS 上找不到 stuff 时中止（第 34 条）。
- CI：tcleanup 加进了清洁剂作业的目标清单和 `tools/vm/env.sh`。

**A/B 工具**（`toonz/build-phase1/ab/phase2/ab_tcleanup.py`，不在仓库里）：
- 用一个 tcleanup 清理参考工程的每个场景（35 个），再加 6 组用法：第二次运行、`-overwriteAll`、`-overwriteNoPaint`、`-onlyvisible`、`scenes` 和 `scans` 里的设置文件。每组都在工程的新副本上。
- 留下每次运行改动或新增的所有文件，以及退出码和打印的行，比两次运行的字节；png 字节不同而像素相同的单独计数。
- 场景文件有两处的先后按指针排（第 68 条，同一构建跑两次也会变）：关卡集文件夹里关卡的先后，特效图里一组节点的先后。比之前先把这两处排序，单独计数（决定 Q11.2-A 允许）。
- 同一构建跑两次：134 个文件里 129 个逐字节相同，5 个只差指针序。

**试跑查到的**：
- 35 个场景里 20 个读不了（"can't read"，退出码 253）：场景里有特效，而 tcleanup 不链接特效库，读场景时遇到不认识的特效就抛出异常。11.2c 让 tcleanup 链接引擎以后，特效库随之加载，这些场景能读了，会在 A/B 里列为预期的变化（与 tconverter 的 `-s` 那一条同理）。
- 第 34 条原来写的路径不对：TEnv 找的是相对当前目录的 `OpenToonz.app/Contents/Resources/SystemVar.ini`，与第 64 条同一个原因。已改正那一条。

**途中修的两处（都是一行，输出不变）**：
- **第 69 条**：`ToonzScene` 的构造函数不初始化 `m_standAlone`。虚拟机的 UBSan 在 `.cln` 用例上报出（从没读过文件的场景调 `codeFilePath()`）。改成初始化为 false（`cbdc6d827`）；macOS 上 tcleanup 的 A/B 修前修后相同。
- `.cln` 用例在清洁剂构建里因第 65 条的泄漏退出 1，测试照此钉住（`2efd2d69b`）。

**看门狗**（第 10 节 2026-11-30 的决定，`72a392051`）：虚拟机的全量 ctest 里，线程池的一条测试挂了一次（第 70 条，没能复现）。`ExecutorTest` 现在每条测试带一个 60 秒的看门狗：
- 超时就打印线程池的状态、任务的事件和每个线程的栈，以 1 退出；
- 为此 `TThread::Executor` 加了 `stateForDiagnostics()`；
- 在两个平台上都用一条禁用的测试（`DISABLED_TheWatchdogBarks`）手动试过：macOS 用 `sample`，Linux 在进程内用 `backtrace()`，三个线程的栈都打出来了。

**结果**：
- **macOS**：`cli_tcleanup` 13 条全过，命令行三套全过，`ExecutorTest` 11 条全过；无 Qt 262 条、iPad 模拟器 173 条全过（模拟器里也编了看门狗，不取栈）。
- **Linux 虚拟机的清洁剂构建**（`2efd2d69b`）：643 条里只有一向失败的 `golden_fx_sweep_font_a`；canvas_gl 35 条、无 Qt 262 条全过。
- **Linux 上的 A/B**：改前的 tcleanup（`dca0cc554`）在 `.cln` 用例上被 UBSan 停下（第 69 条），所以 11.2c 用 `2efd2d69b` 的那次（`linux_a3`）作 Linux 上的"改前"，它与 `dca0cc554` 那次其余各组逐字节相同。macOS 的"改前"是 `mac_a`。

### 8.44 第 11.2b 步：引擎的 scenes 用途、`noResources`、`Scene::save`、`nt::CleanupJob`（2026-11-30）

按第 10 节 2026-11-30 的决定（Q11.2-A 到 C）。tcleanup 还没改（11.2c），它的输出不变。

**接口**（`include/engine/`，只加不改）：
- **`EngineUse::scenes`**：tcleanup 今天的设置，顺序照旧。
  - 做：TEnv 的四步、有应用对象时设组织和程序名、`hasMainLoop(false)`、系统路径、stuff 目录（没有就返回 `environment`，消息是 tcleanup 的 `fatalError` 那句）、工程根、库目录、缓存目录、`initImageIo()` 后 `Tiio::defineStd()`、`installGraphics` 钩子。
  - 不做：建应用对象、派发器、特效、声音、colorfx 的样式（tcleanup 都没有）。
  - `ntengine.h` 的头注释里用一张表列出三种用途各自做和不做的设置（决定的要求）。
  - 渲染只有 render 用途能做（scenes 用途 `newRenderJob()` 返回 `invalidArgument`）；转换三种都能做，清理 render 和 scenes 能做。
- **`SceneOpen::noResources`**：在工程里，用 `ToonzScene::loadNoResources()`，不读关卡，照 tcleanup：
  - 不先查文件在不在，读不了就是 `badInput`，消息 "can't read <路径>"；
  - 不做 PNG 预乘的修正，不设摄像机单位。
  - 日志里照常有 "project: <名字>" 那行，外壳从那里打印 tcleanup 的 "project:" 行。
- **`Scene::save(path)`**：`ToonzScene::save()`，留 `.bak`，做场景图标；只读文件打开的场景不能存。
- **`nt::CleanupJob`**（`ntcleanupjob.h`）：
  - 两种来源：`Scene::newCleanupJob()`（场景里要清理的关卡），`Engine::newCleanupJob(cln)`（设置文件旁边的 tif，运行时载进该工程的一个新场景）。
  - 选项：`setOnlyVisible`、`setOverwriteAll`、`setOverwriteNoPaint`。
  - 报告逐条按 tcleanup 打印的顺序发出（关卡开始、每帧、跳过、缺帧、提示、错误、关卡写完），关卡写完时带写出的文件清单（关卡、调色板、nopaint 的两份；决定的要求）。
  - `run()` 同步，不用线程池。`-overwriteNoPaint` 放弃时（第 67 条）返回 ok 并且 `stopped()` 为真，外壳照旧退出 0、不存场景。

**照搬的范围**：tcleanup 的 `searchLevelsToCleanup`、读写 `.cln` 的全局设置（改成任务自己的成员）、`cleanupLevel`、`addCleanupDefaultPalette`、目标路径和 nopaint 的处理、设置文件模式载入 tif，逐行照搬。第 66 条（路径末尾的空格）和第 67 条保留，11.2c 修第 66 条。设置文件模式也设工程的文件名属性和当前场景，与 tcleanup 相同。

**测试**：
- `tests/engine/test_cleanupjob.cpp`（6 条），在 render 和 scenes 两个测试程序里各跑一遍，每条在参考工程的新副本上：
  - 清理 `raster_png_basic`：报告的顺序、写出的文件、`Scene::save` 后的场景和 `.bak`、图标；
  - 第二次跳过，`setOverwriteAll` 重做的结果逐字节相同；
  - 第 67 条；没有要清理的关卡；
  - 设置文件模式；
  - 错误：设置文件不在工程里是 "Couldn't find the project"；设置文件旁边没有 tif 时照 tcleanup 载进一个不存在的序列、报缺帧、ok（用旧的 tcleanup 核对过）；只读文件打开的场景；`noResources` 打开不存在的场景。
- 新的测试程序 `nexttoonz_engine_scenes_tests`（同一个 main，定义 `NEXTTOONZ_ENGINE_SCENES`）：`test_scenes_engine.cpp`（不建应用对象、能按工程打开但不渲染、带特效的场景能读），加上 scenes 用途下的只读场景文件、转换、清理。scenes 用途没有 colorfx 的样式，`vec_styles.pli` 转换时读不了（"Unknown color style id; id = 103"），测试照此写明。
- levels 程序加一条：不清理。新的测试程序进了 CI 的两处目标清单。

**结果**：macOS 上全量 ctest 705 条全过（另有一条禁用的看门狗自检）；tcomposer 的 A/B 634 帧与第 11 步末端逐字节相同（`openScene` 和 `create()` 改过，渲染路径不变）；无 Qt 262 条、iPad 模拟器 173 条全过。Linux 虚拟机（`9cc35842c`）：除了一向失败的字体场景，三条失败，都是已知的泄漏：
- 设置文件模式的清理两个程序各一条，读 tif 时碰上第 65 条，在 `tests/lsan.supp` 里加了抑制；
- scenes 程序的 `ReadsEveryStyle` 碰上新的第 71 条（pli 读到不认识的样式时漏），清洁剂构建里跳过那一部分（`eff8c2ec8`）。
- 无 Qt 262 条全过。

### 8.45 第 11.2c 步：tcleanup 成为外壳，第 34、64、66 条（2026-11-30）

按第 10 节 2026-11-30 的决定（Q11.2-D、E）。

**tcleanup**（`tcleanupper/tcleanupper.cpp`，864 行变成 300 行左右）：
- 外壳里留着：`QApplication`、`-tmsg`、`tcleanup.log`、命令行、农场；
- 其余经引擎：scenes 用途的引擎（`installGraphics` 钩子装 `TGLView::install()`）、`openScene(..., noResources)` 或 `newCleanupJob(cln)`、`CleanupJob::run()`、`Scene::save()`。
- 清理的每条报告由外壳按以前的样子打印到标准输出、写进 `tcleanup.log`、经 `DVGui::info` 发给应用。"project:" 那行取自引擎打开场景时日志里的 "project: <名字>"。
- 链接 `nexttoonzengine`、toonzlib（`TUserLogAppend`）、tfarm、tnzbase、tnzcore、tnzglview 和 Qt。

**修法**：
- **第 34、64 条**：macOS 上 TEnv 找 `SystemVar.ini` 时，相对当前目录的路径不在，就读程序所在包的 `Contents/MacOS/../Resources/SystemVar.ini`（`common/tapptools/tenv.cpp`）。只在以前找不到的地方改变行为：应用在 TEnv 之前就把当前目录设成包所在的目录，相对路径总在。
- **`fatalError`**：打印原因后 `exit(1)`，不再 `abort()`。
- **空指针**：场景或设置文件不在工程里时，打印 "Couldn't find the project"，返回 -2（254）。原来那行代码在打印前先解引用了空的工程。
- **第 66 条**：`nt::CleanupJob` 里默认清理调色板的路径去掉了末尾的空格。

**测试**：`cli_tcleanup` 改成修后的行为，14 条：
- 没有 "is not found!" 那行；
- 不在工程里的场景和设置文件退出 254；
- `SystemVar.ini` 指向不存在的 stuff 时，打印 `Directory "…" not found or not readable` 退出 1（两个平台同一个办法）；
- macOS 上从没有 `SystemVar.ini` 的目录运行不再中止（读到包里的那份）。

引擎的清理测试改成默认清理调色板找得到。

**A/B**（`ab_tcleanup.py`，macOS 改前 `mac_a`，Linux 改前 `linux_a3`）：
- **改前就能清理的 20 组**（15 个场景、第二次运行、各选项、`scenes` 里的设置文件）：写出的关卡、调色板、nopaint 的两份、存下的场景、场景图标，macOS 上全部逐字节相同（场景文件有 4 个只差第 68 条的指针序）。打印的行只少了 "CleanupDefaultPalette file: … is not found!" 那一行（第 66 条）。
- **第 66 条在参考工程上没有改变任何文件**：默认清理调色板的样式编号在清理调色板里都已经有了，什么都没加。决定里预期的"调色板多出默认样式"，只在默认调色板有清理调色板没有的样式时才出现。人工验收里用应用的清理房间对照。
- **以前读不了、现在能清理的 17 个场景**：带特效的场景。引擎链接特效库，特效随库加载就注册了。用了着色器特效的 3 个（`fx_sweep_gpu_a`、`fx_sweep_gpuin_a`、`shader_fx`）仍然 "can't read"：着色器特效只有 render 用途才注册。
- **`scans` 里的设置文件**：以前崩溃（-11），现在 "Couldn't find the project"（254）。
- **Linux**（虚拟机的清洁剂构建，`linux_a3` 对 `840299ce3`）：与 macOS 完全一样。以前写出的 109 个文件逐字节相同；不同的只有同样那 8 个 `case.txt`（少了 "is not found!" 一行，`scans` 的设置文件从崩溃变成 254）；同样那 17 个场景现在能清理。

**结果**：
- **macOS**（`840299ce3`，应用重新链接过）：全量 ctest 705 条全过；tcomposer 的 A/B 634 帧与第 11 步末端逐字节相同；无 Qt 262 条、iPad 模拟器 173 条全过。
- **Linux 虚拟机的清洁剂构建**：674 条里只有一向失败的 `golden_fx_sweep_font_a`；canvas_gl 35 条、无 Qt 262 条全过。
- **人工验收**：`local/snapshots/2026-11-30_840299ce3_step11.2-end/{OpenToonz.app, ACCEPTANCE.md}`。tcleanup 从家目录运行、读装好的 stuff，已在本机试过；与应用清理房间的对照留给所有者。

### 8.46 scenes 用途注册 colorfx 的样式（2026-11-30）

按第 10 节 2026-11-30 的决定。`createForScenes` 在图形钩子之后调 `initColorFx()`，`ntengine.h` 里那张表的"colorfx's styles"一行三种用途都是 yes。

- **测试**：`ConvertJob.ReadsEveryStyle` 去掉了 scenes 程序里"读不了"的分支，三个测试程序里同一条都要求 `vec_styles.pli` 转换成功；scenes 程序里这一条就是决定要的那条。
- **第 71 条**：scenes 程序不再走那条出错的路径，那里的跳过也就去掉了；泄漏本身还在（只在读到不认识的样式时），没有测试再碰到它。
- **对 tcleanup 输出的影响**：A/B（11.2c 的 `mac_after` 对这次）写出的文件全部相同，没有一个场景图标变了。场景文件里有 16 个只差第 68 条的顺序。
- **第 68 条比原来想的宽**：带特效的场景（11.2c 起能清理了）同一构建连存四次得到四个不同的文件。特效的完整定义写在它第一次出现的地方，持久化编号（`id='N'`）按写的先后分配，所以节点的先后一变，定义的位置和编号都跟着变。A/B 工具的比较为此再加一层：去掉编号以后，行的多重集合相同，也算"只差顺序"。
- **结果**（`2274b2fb4`）：macOS 全量 ctest 705 条全过，tcomposer 的 A/B 634 帧逐字节相同，无 Qt 262 条、iPad 模拟器 173 条全过；Linux 虚拟机的清洁剂构建里只有一向失败的字体场景（scenes 程序的 `ReadsEveryStyle` 在清洁剂下也过了），tcleanup 的 A/B 与 11.2c 相同（只差第 68 条的顺序）。

### 8.47 第 12a 步：tnzext 的测试（2026-11-30）

只加测试，不改被测的代码（第 12 步的拆分见 9.5 节；改代码的子步等第 11.1 和 11.2 的里程碑）。

**`tests/toonzlib/test_plastic.cpp`**（8 条）：
- **骨骼给顶点的名字**："Root"、"Vertex __1"……；编号由 `rightJustified(3, '_')` 补的是下划线，不是零。
- **重名**：别的顶点已有的名字拒绝，同名返回真；新顶点的默认名被占时补 "_"。
- **形变跟着名字**：`hookNumber`、`vertexName`，改名后形变改名、钩子号不变，没有的名字是 -1。
- **形变存档的先后**：按名字排，即 `QString` 的 UTF-16 码元序。"Root" < "arm" < "Ärm" < U+1D4B3 < U+FF5E：BMP 以外的字符排在 U+FF5E 前面，按码位排则相反。12b 换类型时要保住它。
- **非 ASCII 的名字读回是坏的**：第 28 条，`TIStream >> QString` 把 0x80 以上的每个字节符号扩展。"Ärm" 读回成 U+FFC3 U+FF84 "rm"，照现状钉住；12b 怎么处理已问主会话（Q12-A 的补充）。
- **读回后骨骼与形变仍按名字配对**：名字在三处读（骨骼的顶点、形变的顶点形变、预发布格式），都经 `TIStream >> QString`，读坏也坏得一样，所以配对不断。12b 要让三处都走同一种解码（第 10 节 2026-11-30 的决定）。
- **读坏再存回的文件**：今天每读一次，名字就长一截（"Ärm" 读一次是 4 个字符，存回再读是 8 个），因为乱码字符存成 UTF-8 时每个占三个字节，读的时候每个字节又成一个字符。12b 以后，这样的文件读出的就是它存着的那串乱码，不再变长。
- **纯 ASCII 名字的形变**：存、读、再存，逐字节相同。
- **网格化的结果**：一个带方孔的椭圆栅格，`buildMesh` 出 74 个顶点、190 条边、116 个面，顶点坐标（千分之一像素）和面的哈希钉住。12d 换或不换细分器都以它为准。

**`tests/thread/test_plastic_threads.cpp`**（1 条）：8 个线程各用自己的 `PlasticDeformer` 对同一网格求解 20 次，在进程里任何求解之前开始，结果与之后单线程的逐位相同。
- 在 macOS 的 TSan 构建里，它复现了第 43 条（4 份报告，都在 SuperLU 第一次调用时懒初始化常量的地方），原因见已知问题；修法 12e 再定。
- CI 的清洁剂作业不跑 TSan，这一条在那里只是正确性测试。

**Q12-E 的前提**：桌面 macOS 上 SuperLU 4.1 从 `thirdparty/superlu` 的源码构建（`superlu41`，静态库），BLAS 来自 Accelerate（`libtnzext.dylib` 链接 `Accelerate.framework`）。iPad 模拟器上也用 Accelerate，所以 12f 加一条对照：同一个求解在 macOS 和 iPad 模拟器上逐位相同（12f 查明不成立，模拟器有自己的 Accelerate 和 libm，见 8.51 节；改按容差比）。Linux 上用的是 OpenBLAS（或系统的 cblas），与 macOS 不必相同。

**结果**：macOS 上 toonzlib 和线程测试全过（新的 9 条在内）；Linux 虚拟机的清洁剂构建（`0e7823c4c`，前 7 条）里只有一向失败的字体场景，网格化的哈希与 macOS 相同（Mesa 的 GLU 与 Apple 的细分出同样的网格），8 线程的 Plastic 求解在 ASan、UBSan 下也过；后加的 2 条见下一次提交的说明。

### 8.48 第 12b 步：Plastic 骨骼名换成 `std::wstring`，第 28 条对它顺带修好（2026-11-30）

按第 10 节 2026-11-30 的决定（Q12-A，第 28 条的那条）。

**改了什么**：
- `PlasticSkeletonVertex` 的名字、`setVertexName`，`PlasticSkeletonDeformation` 里按名字的索引、`SkDKey` 的关键帧表、`vd_iterator` 给出的名字指针、`vertexDeformation(名字)`、`vdSkeletonVertices`、`hookNumber`、`vertexName`、`rebindVertex`，都从 `QString` 换成 `std::wstring`。tnzext 的这两个头不再包含 `<QString>`。
- **比较器 `PlasticNameLess`**（`include/ext/plasticskeleton.h`）：按 UTF-16 码元比较，与 `QString` 的 `operator<` 相同。按名字的索引和关键帧表用它，所以形变存档里顶点形变的先后不变。macOS、Linux 的 `wchar_t` 是 UTF-32，按码点排的话，BMP 以外的字符会排到 U+E000 到 U+FFFF 后面；12a 的测试含这种名字，钉住了今天的顺序。
- **默认名**："Root"、"Vertex " 加编号；编号补到至少三个字符、前面补下划线，与 `QString::number(n).rightJustified(3, '_')` 相同，不截断。
- **读**：骨骼顶点、顶点形变、预发布格式三处都经 `TIStream >> std::wstring`，按 UTF-8 解码，同一种解码，配对不会一边对一边错。写本来就是 UTF-8（`operator<<(std::wstring)` 与 `operator<<(QString)` 都转给 `operator<<(std::string)`），存档的字节不变。
- **调用方**：
  - toonzlib 的 `tstageobject.cpp` 用新类型；`txsheetexpr.cpp` 把表达式里 UTF-8 的顶点名用 `::to_wstring` 解码，原来是 `QString::fromStdString`，结果相同。
  - 界面一侧在边界上转换：`toonzqt/functiontreeviewer.cpp` 的通道组保存名字的地址（它是树项的身份），显示时 `QString::fromStdWString`；`tnztools/plastictool.cpp` 本来就从 `std::wstring` 的属性取名字，现在整条路径都是 `std::wstring`，只在画字时转换。

**测试**（`tests/toonzlib/test_plastic.cpp`，12a 的 8 条改成修后的行为）：
- 非 ASCII 和 BMP 以外的名字读回与存的一样，再存逐字节相同；
- 读回后骨骼与形变按名字配对；
- 旧版本读坏再存回的文件（存着 U+FFC3 U+FF84 "rm" 的 UTF-8），读出的就是那串乱码，再存、再读都不变；
- 顺序、默认名、重名、网格化照旧。

**结果**：macOS 上全量 ctest 714 条全过；tcomposer 的 A/B 634 帧逐字节相同；tcleanup 的 A/B 与上一步（`2274b2fb4`）相比，重新存过的场景（`plastic_basic` 在内）全部相同，只差第 68 条的顺序；无 Qt 262 条、iPad 模拟器 173 条全过。Linux 虚拟机的清洁剂构建（`9e5f685a8`）：683 条里只有一向失败的 `golden_fx_sweep_font_a`，Plastic 的 9 条在 ASan、UBSan 下全过；canvas_gl 35 条、无 Qt 262 条全过。

### 8.49 第 12c 步：tnzext 的 OpenGL 移进 `tnzglview`（2026-11-30）

按第 10 节 2026-11-30 的决定（Q12-B；网格化照 Q12-C 留在桌面）。照第 8c 步的做法：源文件和头的位置不动，换的是构建它们的库；头里的导出宏跟着换。

**移进 `tnzglview` 的**：
- `meshutils_gl.cpp`：网格的 GL 画法（`tglDrawEdges`、`tglDrawFaces`、`tglDrawSO`、`tglDrawRigidity`、`tglDraw`），由原来的 `meshutils.cpp` 用 `git mv` 改名而来。不画的 `transform()` 留在 tnzext 的新 `meshutils.cpp` 里，头里分别用 `DVAPI` 和 `DVAPI_GLVIEW`（照 `drawutil.h`）。
- `meshtexturizer.cpp`、`ttexturesstorage.cpp`：GL 纹理的管理者，整个文件移；界面一侧照样用 `QReadWriteLock`、`QCache`（决定）。
- `OverallDesigner.cpp`：笔画形变工具在 viewer 里画的东西，整个文件移。
- `meshbuilder.cpp`：网格化。它不画，但用 GLU 的细分器；要让 tnzext 不再引用任何 GL（决定 Q12-B 的验收），又按 Q12-C 留在桌面，放进 `tnzglview` 正合适。iPad 上不可用，写进了 iPad 的待办。
- 这四个头的导出宏改成 `TNZGLVIEW_EXPORTS`。`tnzglview` 私有地链接 tnzext；tnzext 不再链接 `tnzglview`。

**改了形状的两处**（行为不变）：
- **`Selector`（笔画形变的选择柄）**：原来自己用 GL 画，画的时候顺便算出 `getSelection()` 判断鼠标要用的 `height_`、`pixel_size_`。现在 `Selector::draw(designer)` 只算这两个量，然后交给 `designer->draw(this)`；GL 的画法连同颜色常量搬进 `OverallDesigner::draw(Selector *)`，先画选择柄，选中时再画它覆盖的那段笔画（原来就只在选中时画）。`Selector` 加了几个只读的取值函数。唯一的使用者是 pinch 工具，传的总是 `OverallDesigner`。
- **`Designer::getPixelSize2()`**：改成虚函数，基类返回 1（tnzext 不再读 GL 矩阵），`OverallDesigner` 照旧用 `tglGetPixelSize2()`。实例化的设计器只有 `OverallDesigner`。

**留在 tnzext 里的死代码**：`ExtUtil.cpp` 里两处 `tglGetPixelSize2()` 在 `#if 0` 里；`plasticdeformer.cpp` 的 GL 调试画线在从不定义的 `GL_DEBUG` 里。不包含 `tgl.h` 也编得过。

**证明 tnzext 不再引用 GL 和 Qt**（照第 8c 步）：
- `otool -L libtnzext.dylib` 只有 Accelerate、tnzcore、tnzbase 和 C/C++ 运行库：没有 OpenGL.framework、Qt、`tnzglview`。
- `nm -u` 里没有 `_gl*`、`_glu*`、`_glut*`、`tgl*` 和 Qt 的符号。
- tnzext 的 CMake 不再链接 Qt、GL、GLUT（Windows 上也不再链接 `glu32.lib`，它随网格化到了 `tnzglview`，那里本来就链接）。

**人工验收**（应用里，GL 的画法改不了自动测试）：pinch 工具的选择柄（竖线、圆、方块，选中时的高亮）和选中时那段笔画的高亮；Plastic 工具的网格、骨骼、纹理显示；网格化命令。

**结果**：
- **macOS**：全量 ctest 里除了 canvas GL 测试程序都过了；tcomposer 的 A/B 634 帧逐字节相同（`plastic_basic` 在内，Plastic 的渲染默认走 CPU 画布，不受影响）；无 Qt 262 条、iPad 模拟器 173 条全过。
- **canvas GL 测试程序**：第一次没能运行，因为它把 `tnzglview` 放到自己旁边，却没有放 tnzext，而 `tnzglview` 现在要加载 tnzext。它的 `nexttoonz_stage_runtime` 加上 tnzext 后 35 条全过。别的测试程序本来就放了 tnzext。
- **Linux 虚拟机**（清洁剂构建，`7e6c05403` 之后的 `4ef504a38`）：683 条里只有一向失败的 `golden_fx_sweep_font_a`；canvas_gl 35 条（xvfb 下）、无 Qt 262 条全过。Linux 的链接顺序（`--as-needed`）下 `tnzglview` 链接 tnzext 也没问题。

### 8.50 第 12d、12e 步：网格化不动，SuperLU 的预热（第 43 条）（2026-11-30）

**12d**：按 Q12-C 取 (b)，网格化留在桌面，没有代码要改。12c 已经把 `meshbuilder.cpp` 放进了 `tnzglview`，iPad 的待办里写了"新建网格不可用，需要时引入 SGI 细分器"。

**12e**（第 10 节 2026-11-30 第 43 条的决定，取 (a)）：
- `tnzext/tlin/tlin_superlu_wrap.cpp`：`tlin::factorize()` 和走 `dgssv()` 的 `tlin::solve()` 先调 `warmUp()`。它用 `std::call_once` 串行做一次分解，矩阵是 32×32 的三对角矩阵（对角占优、压缩列），之后才做真正的分解（`factorizeImpl`）。
- **矩阵要够大**：第一次用的是 4×4，TSan 照样每次报 4 份。看报告，"先前的写"是某个线程的正常分解，不是预热：4×4 整个落在 SuperLU 的松弛超节点里（`sp_ienv(2)` 列），`dgstrf()` 不经 `dpanel_bmod()`、`dcolumn_dfs()`。换成 32×32 以后，10 次 0 份报告。这也就证明了预热确实走到了那两处懒初始化，而不只是"不再看到"。
- **耗时**：Release 构建里量了 5 次，83 到 94 微秒，每个进程一次（量的代码已删）。
- **注释**：`warmUp()` 的注释写明依赖的是 SuperLU 4.1 的 `dpanel_bmod()`（`first`、`maxsuper`、`rowblk`、`colblk`）和 `dcolumn_dfs()`（`first`、`maxsuper`），升级 SuperLU 时要复查，`tests/thread/test_plastic_threads.cpp` 在 TSan 下能看出来。Linux 用系统的 SuperLU，版本不同，预热同样无害。
- 原来"一把锁串起全部分解"的方案作废（决定）。

**结果**：macOS 上全量 ctest 714 条全过；tcomposer 的 A/B 634 帧（`plastic_basic` 的 1、8 线程在内）逐字节相同；无 Qt 262 条、iPad 模拟器 173 条全过；TSan 下并行求解的测试 10 次 0 份报告。Linux 虚拟机（清洁剂构建，`d17c11d32`）：683 条里只有一向失败的 `golden_fx_sweep_font_a`，`test_plastic_threads` 在内；canvas_gl 35 条（xvfb 下）、无 Qt 262 条全过（虚拟机是 ASan/UBSan 构建，不是 TSan）。

### 8.51 第 12f 步：tnzext 进无 Qt 构建和 iPad 模拟器（2026-11-30）

12b 去掉了 Qt，12c 去掉了 OpenGL，tnzext 剩下的源文件不用再改，整个进无 Qt 构建。
- **无 Qt 构建**：`toonz/sources/CMakeLists.txt` 的无 Qt 分支加 `add_subdirectory(tnzext)`；SuperLU 照桌面的规矩（macOS 从 `thirdparty/superlu` 构建 `superlu41`，Linux 用系统的）。核心测试程序在两种构建里都链接并放置 tnzext。
- **iPad 模拟器**：`tests/core/run_ios_noqt.sh` 读 tnzext 的 `SOURCES`，并把 SuperLU 4.1 编译成 C（文件取 `superlu41/CMakeLists.txt` 的 `SLU41_ALLAUX`、`SLU41_DLUSRC` 两个列表，`-std=gnu90 -DPRNTlevel=0 -DNDEBUG`，与桌面相同），BLAS 链接 Accelerate（决定 Q12-E）。
- **`TNZEXT_EXPORTS`**：iPad 上所有源文件编进一个程序，脚本给各库都定义 `*_EXPORTS`，这次加上 tnzext 的。少了它就链接不上：`plasticskeleton.h` 只在 `TNZEXT_EXPORTS` 下定义 `INCLUDE_HPP`，从而带进 `tcg::Mesh` 等模板的定义；12c 之前 `meshbuilder.cpp` 自己定义 `INCLUDE_HPP`，掩盖了这一点，它进了 `tnzglview` 以后，`tcg::Mesh<PlasticSkeletonVertex, …>` 的成员就没人实例化了。
- **新单测** `tests/core/test_plastic_noqt.cpp`（4 条，两种构建和 iPad 都跑）：顶点的默认名字和改名后变形跟着走；名字按 UTF-16 码元排序（BMP 之外的字符排在 U+FF5E 之前）；带非 ASCII 名字的变形存盘、读回、再存逐字节相同；在代码里建的 16×6 网格上，6 个顶点的骨骼求一次变形。求解的结果按容差钉：6 个坐标在 1e-9 以内，全部 238 个坐标的三个和（x 的和、y 的和、按位置加权的和，加权的和能看出两个顶点对调）在各自的约 1e-12 以内。网格化用 GLU，留在桌面（Q12-C），所以网格在代码里建。
- **macOS 与 iPad 模拟器不逐位相同**（Q12-E 的对照，结论与决定的前提相反）：最初的单测在 Apple 平台上钉全部坐标的位的散列，模拟器上没过；238 个坐标里 113 个不同，最大差 3.3e-13。同一台机器（i7-10700K，模拟器是 x86_64）上分别给 macOS 和模拟器编一个小探针，同样的输入：
  - `cos`、`sin`：20 万个输入里约 4.7% 差 1 ulp；`exp`、`atan2`、`sqrt` 全同。
  - Accelerate 的 `cblas_dgemv`：1850 个结果里 602 个不同（相消之后最多差 224 ulp）；`dtrsv_`：3700 个里 383 个不同。
  - 原因：模拟器的运行时带自己的一份 Accelerate 和 libm，不是 macOS 的那份；累加顺序和超越函数的实现都不一样。tnzext 用到的正是 `cblas_dgemv`、`dtrsv_`（SuperLU）和 `cos`、`atan2`、`exp`。
  - 按 Q12-E 的决定里"若不是，记下差异，按容差比"处理：改成上面的容差。位的散列只钉 macOS 也不行：Apple Silicon 的 Mac（CI 的 macOS arm64）的 Accelerate 和 libm 又是另一套，Intel 上钉的位在那里也会不同。
  - 要真正逐位相同，得在两边都不用平台的 BLAS 和 libm（自己编参考 BLAS、自己实现三角函数），这会改桌面现在的输出，没有做。

**结果**：macOS 上全量 ctest 718 条全过（多了 4 条新单测）；tcomposer 的 A/B 634 帧逐字节相同；无 Qt 17 个库、没有 Qt，266 条全过；iPad 模拟器 177 条全过（Plastic 4 条在内）。Linux 虚拟机（清洁剂构建，`6f75cc071`）：687 条里只有一向失败的 `golden_fx_sweep_font_a`；canvas_gl 35 条（xvfb 下）全过；无 Qt 构建带上 tnzext（系统的 SuperLU）编译通过，266 条全过，Plastic 求解在同样的容差以内。

### 8.52 第 11.3 步：动画调色板的按帧快照，量过，不做（2026-12-01）

按第 10 节 2026-11-30 预先定下的 Q11.3-A 到 C：原型只放本地分支，基准进 `tools/bench/`，判据是 8 线程下快 20% 以上、并且每个快照的内存在调色板本身的量级。**结论：不做，结案**（第 48 条的第二层）。8 线程下快照只快 1% 左右，在噪声以内；原因是锁根本没有争用。

**原型**（分支 `wip/phase2-step11.3-measure` 的最后一个提交，标着 PROTOTYPE，不合并）：
- `PaletteFrameScope` 多一种做法：环境变量 `NT_PALETTE_SNAPSHOT=1` 时，取 `TPalette::clone()` 再 `setFrame(frame)` 的只读快照，不锁、不切共用的调色板。同一个构建两种都能跑，省掉两次构建之间的噪声。
- 换成快照的是三处：矢量关卡的栅格化（`TVectorRenderData::m_palette` 换成快照，矢量画布只从这里取样式）、抗锯齿柔化时 Toonz 栅格转全彩、Toonz 栅格经仿射变换前的转全彩。
- 带颜色表特效的两处（`applyTzpFxs`、`applyTzpFxsOnVector` 的组）仍然上锁：调色板是经图像取的，换快照要连图像一起复制，原型不值得。
- 克隆时短暂锁住共用的调色板：剩下的上锁处可能正在切它的帧。
- `NT_PALETTE_SNAPSHOT_STATS=1` 时退出前打印计数：克隆的次数、耗时、分配的字节（macOS 的 `malloc_zone_statistics`，只有 1 线程时准），上锁的次数、等锁和持锁的时间。

**基准** `tools/bench/palette_frames.py`（说明在 `tools/bench/README.md`）：参考工程的两个动画调色板场景，`animated_palette_pli`（矢量）和 `animated_palette_tlv_aa`（Toonz 栅格，抗锯齿柔化），在临时副本里放大到 1920×1080、96 帧（格子循环），1、2、4、8 线程，锁和快照各跑 3 遍，交错着跑，取中位数。i7-10700K（8 核 16 线程），macOS 26.7.1，Release 构建。两种做法、各线程数的帧逐像素相同。

| 场景 | 线程 | 锁（秒） | 快照（秒） | 快照省下的时间 | 锁的加速比 |
|---|---|---|---|---|---|
| `animated_palette_pli` | 1 | 8.78 | 8.69 | +1.1% | 1.00 |
| | 2 | 4.84 | 4.87 | −0.6% | 1.81 |
| | 4 | 2.80 | 2.76 | +1.5% | 3.14 |
| | 8 | 2.02 | 1.99 | +1.5% | 4.35 |
| `animated_palette_tlv_aa` | 1 | 12.22 | 12.09 | +1.1% | 1.00 |
| | 2 | 7.47 | 7.69 | −2.9% | 1.64 |
| | 4 | 5.01 | 5.13 | −2.4% | 2.44 |
| | 8 | 4.67 | 4.62 | +1.0% | 2.62 |

各组 3 遍的最大最小之差大多在 2% 到 10% 之间（`tlv_aa` 快照 8 线程有一遍 6.46 秒，离群，中位数不受它影响），所以 ±3% 以内都看作相同。峰值内存（8 线程）：`pli` 锁 470 MB、快照 509 MB，`tlv_aa` 锁 547 MB、快照 524 MB，也在噪声以内。

**计数**（各跑一遍，96 帧）：
- **锁**：`pli` 每帧上锁一次，持锁平均 2.0 毫秒（1 线程）、2.7 毫秒（8 线程），总共 0.19、0.26 秒，占 1 线程总时间的 2% 到 3%；8 线程时**等锁的总时间是 0 毫秒**。`tlv_aa` 每帧两次，持锁平均 50 微秒，同样不用等。
- **快照**：每次克隆加 `setFrame` 平均 20 到 31 微秒，最多 79 微秒；每个快照约 2.0 到 2.3 KB（就是调色板本身的大小，判据的内存一条满足）。和锁里的切帧、切回差不多一样贵。
- **为什么没有差别**：锁里的矢量绘制每帧只有 2 到 3 毫秒，每帧其余的工作（约 90 毫秒）在锁外，各线程本来就错开。8 个线程要排队，锁里的工作得超过其余工作的七分之一，也就是矢量绘制比现在重 5 倍左右；那时快照才有用。8 线程的加速比只有 4.35 和 2.62，限制在锁以外的地方。

**判据**：8 线程下 `pli` 快 1.5%、`tlv_aa` 快 1.0%，远不到 20%；按决定不做。结果写进已知问题第 48 条（第二层结案）。若将来矢量绘制明显变重（例如更复杂的样式、更高分辨率的笔画），用同一个基准再量：`--variant lock --variant snapshot:NT_PALETTE_SNAPSHOT=1` 要配上原型那个提交。

**正确性**：`NT_PALETTE_SNAPSHOT=1` 下 tcomposer 的 A/B（参考工程全部场景，1、8 线程）634 帧与 12f 的渲染逐字节相同；基准里两种做法、各线程数的帧也逐像素相同。

**TSan**（`build/tsan-qt`，带原型）：tcomposer `-nthreads 8` 渲 `animated_palette_pli`、`animated_palette_tlv_aa`（原尺寸），锁和快照各 3 遍。渲完的 10 遍每遍只有已知的一份 `TStopWatch` 报告，没有一份涉及调色板。`tlv_aa` 锁、快照各有一遍挂住，600 秒后被杀（这次没有取样；8.29、8.30 节记过 `animated_palette_tlv` 在 TSan 下挂住，那时取样是 TSan 运行时自己的死锁）。线程测试在 `NT_PALETTE_SNAPSHOT=1` 下 17 条全过，报告也只有 `TStopWatch`。


### 8.53 第 13a 步：LZO 在进程内，两个助手程序删掉（2026-12-02）

按第 10 节 2026-12-01 的 Q13-A 和 2026-12-02 的 LZO 版本那条。
- **代码**：`tcodec.cpp` 内置的 LZO 服务改成在进程内直接调 `lzo1x_1_compress` 和 `lzo1x_decompress_safe`，与原来的 `lzocompress`、`lzodecompress` 调的相同，两种构建都有；注入服务的切换点（`setLzoService`）照旧，测试用它。`tcodec_qt.cpp`（`QProcess`）删掉。`lzoLibraryVersion()` 报链接的 LZO 版本。
- **链接**：tnzcore 两种构建都链接 LZO。头和库是同一个版本：

  | 平台 | LZO | 来源 |
  |---|---|---|
  | macOS | 2.10 | 系统（Homebrew），头和库；`WITH_SYSTEM_LZO` 在 Apple 上默认改成开（以前头是 `thirdparty` 的 2.03，库是 Homebrew 的 2.10） |
  | Linux | 2.10 | 系统，照旧 |
  | Windows（MSVC） | 2.03 | `thirdparty/lzo/2.03/LZO_lib` 预编译的静态库，与助手程序用的相同 |
  | iPad 模拟器 | 2.03 | `thirdparty/lzo/2.03/minilzo`（`tests/core/run_ios_noqt.sh` 编，`NEXTTOONZ_MINILZO`） |

- **删掉**：`thirdparty/lzo/driver`（两个助手程序），以及构建、复制、放到测试旁边、安装、打包和列出它们的每一处：顶层和应用的 CMake、toonzlib、fixtures、engine 的测试，golden 的注释，`tests/README.md`，macOS 的 `macdeployqt` 和 Linux 的 AppImage 的参数，清洁剂 workflow 的目标列表，`tools/vm/env.sh` 的 `NT_TARGETS`。
- **测试**：
  - `tests/toonzlib/test_lzo_bytes.cpp`（13a 之前钉的助手输出）：进程内写出的 tlv、tzl 与它逐字节相同，写 4 帧的关卡从约 160 毫秒降到 13 到 34 毫秒（两次测量）；那个文件是 2.10 的，2.03 的构建（MSVC）跳过这一条，读回那条照跑。
  - 新的 `tests/core/test_lzo_noqt.cpp`（两种构建和 iPad）：编解码器压一帧，按 LZO 版本钉字节（2.10：4802 字节；2.03：3166 字节）；`tests/core/data/lzo/` 存两版的输出（2.10 在 macOS 上、2.03 在 iPad 模拟器上由测试写出），每个构建都要把两份解成同样的像素；截短的数据要拒绝。
- **查明的**：lzo1x_1 在 2.03 和 2.10 之间改过，压出的字节不同，两版互相能解（已知问题第 73 条，2026-12-02 的决定）。Windows 上的 tlv 字节本来就与 macOS、Linux 不同，13a 没有改变任何平台的输出。

### 8.54 第 13b 步：QuickTime、`t32bitsrv`、`tipc` 删掉（2026-12-02）

按 9.6 节和 Q13-C。64 位构建里这一路本来走不通（9.6 节），删掉不改行为。
- **删掉**（约一万二千行）：`t32bitsrv/`；`common/tipc/` 和 `tipc.h`、`tipcmsg.h`、`tipcsrv.h`、`tipcsrvP.h`、`t32bitsrv_wrap.h`；`image/mov/`、`image/3gp/`（QuickTime 的读写器和到 `t32bitsrv` 的代理）；`movsettings`；`Tiio::useQuicktime`、`isQuicktimeInstalled` 和 `tiio.cpp` 里 QuickTime 的注册；CMake 里 QuickTime SDK 的头文件路径和库；应用 `main.cpp` 里 `tipc` 的共享内存设置；格式设置弹窗里 QuickTime 那一支；偏好设置里"Use QuickTime to decode/code .mov and .3gp"那一项界面。
- mov、3gp 照旧经 ffmpeg 注册（`ThirdParty::checkFFmpeg()`）。
- **偏好文件**：`quickTimeBackend` 和 `tipc` 用的 4 个共享内存键（`shmmax` 等）照旧定义、读入、原样保留，不再有人读它们的值（决定 Q13-C）；没用了的取值函数删掉。
- **发布说明**：64 位 Windows 上另装 32 位 `t32bitsrv` 和 QuickTime 7 的用户改走 ffmpeg。
- 没改的：上游的 Windows 构建文档（`doc/how_to_build_win*.md`）还写着 QuickTime SDK 和打包 `t32bitsrv.exe`，那是与上游共用的文件，留给主会话定。

### 8.55 第 13c 步：核心的消息出口，`TMsgCore` 搬进 tfarm（2026-12-02）

按 Q13-D 和 2026-12-02 的 `TMsgCore` 那条。
- **核心**（tnzcore，不带 Qt）：新的 `tmessage.h`。消息是级别（Info、Warning、Error）加 `TTranslatableText` 加参数；参数也是 `TTranslatableText`，所以"翻译的一段 + 名字"这种拼接成了模板 `"%1%2"` 加两段，每段保留原来的翻译键（lupdate 照旧提取，`.ts` 不用改）。出口照 `TLzoService` 的做法：`setMessageSink` 是唯一的切换点，默认写一行 "Warning: …" 到标准错误（未翻译、参数代入）。
- **调用点**（`DVGui::*` 改成 `reportWarning` 等）：image 的 ffmpeg 19 处（`QObject::tr` 的上下文照旧是 "QObject"）、toonzlib 的 `sceneresources`、`studiopalettecmd`、`tcleanupper`、`tlog`、stdfx 的着色器特效两个文件；`thirdparty.cpp` 去掉没用的 include。
- **桌面**：`TMsgCore` 和 `DVGui::warning/info/error/MsgBox` 从 tnzcore 搬进 tfarm（源文件和头的位置不动，照 8c；导出宏改成 `TFARM_EXPORTS`）。`TMsgCore::installAsMessageSink()` 把它装成核心的出口：先翻译（`QCoreApplication::translate`），再对每个参数依次 `.arg()`，与原来的 `tr(...).arg(...)` 相同。应用（`main.cpp`）、tcomposer、tcleanup 各调一次；toonzqt、tnztools 加链接 tfarm；命令行程序不链接 toonzqt。
- **tnzcore 不再有 `TMsgCore`**。它仍链接 Qt Network（更正，13e 时发现：`tsystem_qt.cpp` 用 `QHostInfo` 取主机名；13c 时去掉 Qt5::Network 还能编过，是 Qt Multimedia 顺带给了它的头文件路径，13e 把 Multimedia 拿走以后就编不过了，13e 把 Network 加了回来）。
- **行为的变化**：不装出口的程序（tconverter、引擎的其他宿主、测试）以前经 `TMsgCore` 发出的消息没有接收者，被丢掉；现在写到标准错误。装了出口的应用、tcomposer、tcleanup 不变。
- **测试**：`tests/core/test_tmessage.cpp`（两种构建和 iPad，5 条：参数代入、缺参数、翻译的段、切换点、默认写标准错误）；`tests/toonzlib/test_tmsgcore.cpp`（装上 `TMsgCore` 以后核心的三种消息以对应的级别、代入后的文字到达 `TMsgCore`，toonzlib 的测试程序因此链接 tfarm）。

**结果（13a 到 13c）**：
- macOS：全量 ctest 730 条全过（13b 时 723 条）；tcomposer 的 A/B 634 帧里 633 帧与 12f 的渲染逐字节相同，唯一不同的是已知差异 KD-7（`fx_sweep_rand_a` 第 1 帧 8 线程，`rand()`）；无 Qt 17 个库、没有 Qt，274 条全过；iPad 模拟器 185 条全过（LZO 的 3 条、消息的 5 条在内）。
- Linux 虚拟机（清洁剂构建，`4b1752984`）：全部目标编译通过（tfarm、LZO 在 Linux 的链接顺序下也没问题）；699 条里只有一向失败的 `golden_fx_sweep_font_a`，LZO 的字节（系统的 2.10）与 macOS 相同；canvas_gl 35 条（xvfb 下）、无 Qt 274 条全过。
- 没验证的：Windows（MSVC 的 2.03、tfarm 的导出宏、删掉 QuickTime 后 `tiio.cpp` 的 Windows 部分）只有 CI 能编，推送以后看 Windows 作业。

### 8.56 直接调 GLU 的库各自链接 GLU（Windows 的链接错误，2026-12-02）

`afec8c0b5`（第 12 步的里程碑）的 Windows CI：`toonzlib.dll` 缺 `gluOrtho2D`。这是 12c 的副作用：MSVC 上 tnzext 以前链接 `glu32.lib` 并把它传给 toonzlib，12c 把 tnzext 的 OpenGL 拿走以后就没了（与 8c 那次 Windows 上缺 GLU 的教训相同，那次补的是 tnzext 和应用）。

清点了直接调 `glu*` 的源文件（排除测试）和它们所在的库，每个库自己链接 GLU，不再靠别的库传递：

| 库 | 调 GLU 的文件 | 链接 |
|---|---|---|
| tnzglview | `tgl.cpp`、`tofflinegl.cpp`、`meshbuilder.cpp`（`tcg/triangulate.h` 的细分器） | 本来就有（`GLU_LIB`，MSVC 上 `glu32.lib`） |
| tnzglcanvas | `tglcanvas.cpp` | 本来就有 |
| 应用 | `sceneviewer.cpp` | 本来就有 |
| toonzlib | `imagebuilders.cpp`、`stylemanager.cpp`、`plasticdeformerfx.cpp`、`toonzscene.cpp` | **新加** |
| tnzstdfx | `shadingcontext.cpp`、`iwa_flowpaintbrushfx.cpp` | **新加** |
| toonzqt | `planeviewer.cpp` | **新加** |

新加的三处都是：MSVC 上 `glu32.lib`，找到 `GLU_LIB` 的平台（Linux、MinGW）上 `${GLU_LIB}`；macOS 上 GLU 在 OpenGL 框架里（`GL_LIB`），不变。`common/tvectorrenderer.cpp` 也调 GLU，但没有哪个目标编它。

提交 `d0988c69b` 单独一个，只改三个 CMake 文件，能干净地 cherry-pick 到 `afec8c0b5`（`git merge-tree` 验过）。macOS 上重新配置后不用重编；Linux 虚拟机（清洁剂构建，`d0988c69b`）：全部目标编译链接通过，699 条里只有一向失败的 `golden_fx_sweep_font_a`，canvas_gl 35 条、无 Qt 274 条全过。Windows 只有 CI 能验。

### 8.57 钉住的测试数据进夹具保护（2026-12-02）

按第 10 节 2026-12-02 的决定。`.githooks/fixture-guard.sh` 的保护范围加一条通用规则：`toonz/sources/tests/<套件>/data/` 下的所有文件，改动（包括新加、删除）要提交说明里的 `Fixtures-Update:`。
- **为什么通用而不是只列一个目录**：现有的两个 `data/`（`toonzlib/data/lzo_before/`：13a 之前助手程序写的 tlv；`core/data/lzo/`：两个 LZO 版本各自的压缩输出）放的都是测试钉住的字节，以后再钉别的数据也会放在套件的 `data/` 下。通用规则不用每次改钩子；`tests/README.md` 写明 `data/` 只放钉住的数据，临时输出去构建目录或 `local/runs/`。
- 钩子测试（`tests/hooks/test_fixture_guard.sh`，ctest `hooks.fixture_guard`）加三条：改钉住的数据要说明、新加的也要、旁边的测试源文件不受保护。63 条全过。
- **合并时要注意**：本分支上的 `f3e7b549d`（13a 的按版本钉字节）新加了 `tests/core/data/lzo/` 的两个文件，当时还没有这条规则，提交说明里没有 `Fixtures-Update:`。CI 的 range 检查用新规则看推送的全部提交，会拦下它；合并进 `nexttoonz/phase0` 的那个合并提交写上 `Fixtures-Update: <理由>` 就涵盖它（钩子本来的规则）。

### 8.58 第 13d 步：ffmpeg 离开核心，`ffmpegio`（2026-12-02）

按 Q13-B 的 (c) 和 Q13d-A 到 D（第 10 节 2026-12-02）。格式注册表就是注入点：核心不再有起 ffmpeg 的代码，桌面的宿主注册经 ffmpeg 的格式。
- **新库 `ffmpegio`**（`toonz/sources/ffmpegio/`，桌面专用，链接 Qt、toonzlib、image、sound）：编 `image/ffmpeg/` 的 7 个源文件、`sound/ffmpeg/tsio_ffmpeg.cpp` 和 `toonzlib/thirdparty.cpp`，源文件和头都留在原处（照 8c、12c）。`thirdparty.h` 的导出宏改成 `FFMPEGIO_EXPORTS`。新的 `ffmpegio.cpp` 里是 `initFfmpegIo()`：找到 ffmpeg 时注册的格式和条件与原来 `initImageIo()`、`initSoundIo()` 里的逐字相同。
- **`initFfmpegIo(formats)`**：参数说注册哪些（影片 `FfmpegMovies`、音频 `FfmpegAudio`、全部 `FfmpegAll`，默认全部），让每个宿主只注册它原来就有的：
  - 应用：全部，在 `initImageIo()`、`initSoundIo()` 之后（启动时照旧先 `ThirdParty::initialize()` 找 ffmpeg）。
  - tcomposer：全部（render 用途原来两种都注册），建引擎之后。
  - tconverter（levels 用途）、tcleanup（scenes 用途）：只有影片。这两个用途从来不初始化声音格式；全都注册的话，tcleanup 读到带 mp3 声音列的场景会多起一次 ffmpeg。tcleanup 要影片格式，是因为场景里的关卡可以是影片。
  - 农场的程序（tfarmcontroller、tfarmserver）不读写图像，只起 tcomposer、tcleanup，不调。
  - 引擎 API 不加东西；`ntengine.h` 里 `EngineUse` 的表加了注：经 ffmpeg 的格式由宿主注册。
- **核心这边**：image 的 `initImageIo()`、sound 的 `initSoundIo()` 不再注册这些格式；image、sound 不再引用 `ThirdParty`；sound 不再链接 toonzlib。image 仍链接 toonzlib（另有 `Preferences`，第 14 步）。
- **翻译**：这些格式的界面文字一直在 `image.ts` 里；image 的 `add_translation` 照旧列这些文件，lupdate 不会把它们标成作废。
- **删掉** `sound/mp3/`（`tsio_mp3.cpp/.h`）：`git grep` 没有任何引用，`sound/CMakeLists.txt` 不列，没有目标编它；mp3 一直由 `sound/ffmpeg` 读（决定 Q13d-C）。
- **打包**：macOS 的应用包经应用的库列表复制 `libffmpegio.dylib`（已确认在包里），Windows 的打包按通配复制整个输出目录，Linux（和 MinGW）的 `install` 名单加了它；三个命令行程序和应用都链接它。
- **已知问题第 74 条**不修（决定 Q13d-D）：13d 前后读回的帧一样少最后一帧，测试照钉。

**验证**：
- 影片：`nexttoonz_movie_tests` 改为像宿主那样调 `initFfmpegIo()`，5 条全过；写出的文件与 13d 之前在本机写的（`local/runs/movie/2026-12-02_before-13d/`，ffmpeg 9.0.2）比：gif、mp4、apng、mov 逐字节相同，webm 的帧（`ffmpeg -f framemd5`）相同。
- 宿主：tcomposer 从临时的 stuff（偏好里设了 ffmpeg 路径）把 `animated_palette_pli` 渲成 gif，320×180、8 帧（ffprobe）；不设路径时照旧退出码 255、不写文件，与 13d 之前一样（找不到 ffmpeg 时本来就没有 gif）。
- 链接：image 不再有未定义的 `ThirdParty`、`Ffmpeg` 符号，sound 不链接 toonzlib，toonzlib 不再定义 `ThirdParty`，tcomposer、tconverter、tcleanup 链接 `libffmpegio`。
- 全量：macOS 上 ctest 735 条全过；tcomposer 的 A/B 634 帧里 633 帧与 12f 相同，唯一不同的是已知差异 KD-7（`fx_sweep_rand_a` 第 1 帧 8 线程）；无 Qt 17 个库、274 条全过（`ffmpegio` 不在无 Qt 构建里）；iPad 模拟器 185 条全过。Linux 虚拟机（`f5f9c0ae5`）：全部目标编译链接通过，704 条里只有一向失败的 `golden_fx_sweep_font_a`（movie 的 5 条因为没有 ffmpeg 跳过）；canvas_gl 35 条、无 Qt 274 条全过。
- 没验证的：Windows（MSVC 上 `ffmpegio` 的导出、打包）只有 CI 能编。

### 8.59 第 13e 步：声音输出成为注入的服务，sound 库进无 Qt 构建（2026-12-02）

按第 10 节 2026-12-02 的 Q13e-A 到 D。
- **核心**（tnzcore，两种构建）：`tsound.h` 的 `TSoundOutputDeviceImp` 成了抽象接口（打开、关闭、播放、停止、循环、监听者、偏好格式；音量和 Windows 的队列有默认实现），加 `TSoundOutputBackend`（有没有设备、新建一个播放器）和唯一的切换点 `setSoundOutputBackend`。新的 `common/tsound/tsound_output.cpp` 是 `TSoundOutputDevice` 的成员：都转给装上的实现，公开 API 和调用点不变。没有装的程序：`installed()` 为假，`open()` 失败，什么都不放（命令行程序本来就不放声音）。tnzcore 不再链接 Qt Multimedia。
- **macOS、Linux**：Qt Multimedia 的实现（`common/tsound/tsound_qt.cpp`，文件不动）由 toonzqt 编；原来 `TSoundOutputDevice` 的成员原样成了 `QtSoundOutputDevice` 的成员。应用启动时调 `installQtSoundOutput()`（`toonzqt/qtsoundoutput.h`）。
- **Windows**：`tsound_nt.cpp`（WinMM）按决定留在 tnzcore，是 `setSoundOutputBackend(nullptr)` 恢复的内置后端；同样只把原来 `TSoundOutputDevice` 的成员原样搬成 `WinmmSoundOutputDevice` 的成员、内部的类改名 `WinmmOutput`。应用在 Windows 上不装 Qt 的（以前 Windows 上就不用 Qt Multimedia）。这部分是盲改。
- **删掉录音**：`TSoundInputDevice` 和两个实现里的录音部分（`tsound_nt.cpp` 从 2198 行减到 885 行，录音和只为录音的混音器函数都在后半）。删前确认：`git grep` 在 `common/tsound` 之外没有任何 `TSoundInputDevice`；应用的录音弹窗（`toonz/audiorecordingpopup.cpp`）用的是 Qt 的 `QAudioInput`、`QAudioRecorder`。
- **sound 库进无 Qt 构建和 iPad**：wav、aiff、raw（经 ffmpeg 的在 `ffmpegio`，13d）。无 Qt 构建链接 tnzcore、tnzbase；iPad 模拟器的脚本编它的 `SOURCES`。
- **测试**：`tests/core/test_sound_noqt.cpp`（两种构建和 iPad）：wav、aiff 各两种格式（16 位立体声，8 位单声道；8 位在 wav 里无符号、在 aiff 里有符号）写了再读，采样逐字节相同，读回的再写一遍文件逐字节相同；没装输出时什么都不放（Windows 除外，那里内置 WinMM）；装上的输出收到每个调用，切换点设了能恢复。
- **新测试在清洁剂构建里报出的三处未定义行为**（已知问题第 75 条，都是一行、输出不变的修法，各自单独提交）：`tcommon.h` 的 `swapShort`、`swapTINT32` 左移负数（改在无符号的位上，全部输入或一千万个随机输入的结果与原来逐位相同）；AIFF 头里采样率的读写在不对齐的地址上按 `TUINT32` 访问（改成 `memcpy`）。这些以前从没被测试碰到过：没有任何测试写过 16 位的 AIFF。
- **人工验收清单**加了 8.6 节的第 12 条（播放声音列、拖动听音、flipbook 带声音）。
- **另外的 Qt Multimedia**：toonzlib 自己也用 Qt Multimedia（`audioscrubplayer.h`、`txshsoundcolumn.cpp` 的 `QAudioDeviceInfo`），不经 `TSoundOutputDevice`，不在本步，随 toonzlib 的迁移。
- **更正 13c**：tnzcore 仍要 Qt Network（`QHostInfo`），见 8.55 节；13e 去掉 Multimedia 后它不再顺带，Network 显式链接回来。

**结果**（`d4edafe55`）：
- macOS：全量 ctest 739 条全过；tcomposer 的 A/B 634 帧里 633 帧与 12f 相同，唯一不同的是已知差异 KD-7；无 Qt 19 个库（sound 在内，`noqt_test.sh` 也查它不链接 Qt）、278 条全过；iPad 模拟器 189 条全过（声音 4 条在内）。
- Linux 虚拟机：全部目标编译链接通过（Linux 上 toonzqt 编 `tsound_qt.cpp`）；708 条里只有一向失败的 `golden_fx_sweep_font_a`，声音 4 条在 ASan、UBSan 下通过；canvas_gl 35 条、无 Qt 278 条全过。
- 没验证的：Windows（`tsound_nt.cpp` 的盲改、WinMM 经新接口注册）只有 CI 能编；应用里实际放声音要人工验收（8.6 节第 12 条）。

### 8.60 第 13f 步：外部程序 fx 不再自己起进程；"核心不起进程"成了检查（2026-12-02）

按第 10 节 2026-12-02 的 Q13f-A、Q13f-B 和 2026-12-03 的 Q13f-C。**现在的状态（Q13f-C）：外部程序 fx 默认不启动任何外部程序**，应用和 tcomposer 都不装执行器；桌面执行器和接口留在 `ffmpegio` 里，留给以后真正修好这个 fx 的那一步。
- **查出的唯一一处**：无 Qt 构建的库里只有 tnzbase 引用 `system()`，是外部程序 fx（`TExternalProgramFx::doCompute`，`texternfx.cpp`）；Windows 上同一处用 `CreateProcess`，第 10h 步只在 iPad 上把它编掉。另一处 `system()` 在 `#ifdef CICCIO` 的死代码里，从不编译，13f 删了。不认识的 fx 类型名都会回退到这个 fx（`tfx.cpp`），所以任何场景都可能碰到它。
- **注入**：`texternfx.h` 加 `TExternalProgramRunner`（可执行文件、替换好变量的参数）和唯一的切换点 `setExternalProgramRunner`，默认没有：程序不运行，输出文件不写，与以前的 iPad 相同。
- **桌面实现**在 `ffmpegio`（`ffmpegio/externalprogram.cpp`，`installExternalProgramRunner()`）：macOS、Linux 经 shell 只执行可执行文件、不传参数（Q13f-B：13f 前那里传的是没初始化的缓冲区，参数从没到过程序；切换点是 `kPassArgumentsOnUnix`，所有者决定）；可执行文件为空（不认识的 fx 名、安装目录里没有描述）时什么都不跑；Windows 是原来的 `ExpandEnvironmentStrings` 加 `CreateProcess`，原样搬过来（**盲改**，只改了一处：进程没起来时不再去等一个无效的句柄），里程碑时由 Windows 的 CI 验证。13f 起初由应用和 tcomposer 在调 `initFfmpegIo` 的同一处装它；Q13f-C 起谁都不装（那两处留了注释），没有偏好设置或环境变量能打开它，默认关是唯一的状态；它的测试自己装。
- **查出的两个老问题**（已知问题第 76 条，不修）：macOS、Linux 上参数从没传给过程序（命令行是可执行文件加一个没初始化的缓冲区，13f 起定义成不传，见上）；而且这个 fx 从没把程序的输出写回过 tile（`TImageReader::load(path, TRasterP &)` 换掉的是本地的指针），所以任何平台上渲染结果都与程序跑没跑无关。13f 前后像素逐位相同。
- **检查**（`ci-scripts/noqt/noqt_test.sh`）：无 Qt 构建的每个库（tnzcore 等、colorfx、image、sound），以及 iPad 模拟器的测试程序，未定义符号里不许有 `posix_spawn`、`posix_spawnp`、`fork`、`vfork`、`exec*`、`system`、`popen`。macOS 的 `nm` 带前导下划线，Linux 的带版本（`system@GLIBC_2.2.5`），都处理了。实测没有任何第三方静态库带进来这些符号（SuperLU、LZO、LZ4、Skia 都没有），白名单是空的。用一个调 `fork`、`system` 的小库在 macOS、Linux 上验证过检查能报出来。CI 的 macOS-noqt 作业跑这个脚本；Linux 的无 Qt 构建只在虚拟机里，同样的命令在那里手动跑过。
- **测试**：`tests/core/test_externfx_noqt.cpp`（两种构建和 iPad）：不认识的 fx 名回退到它；没有执行器时程序不运行、tile 不变；装上一个记录用的执行器时它拿到可执行文件和替换好的参数（输出端口的临时文件带引号，`$$` 成 `$`）。`tests/toonzlib/test_externfx_runner.cpp`（macOS、Linux）：桌面执行器真的执行程序（一个把参数个数写进文件的 shell 脚本），写出的是 0，没装时不执行；tile 两种情况都不变（第 76 条，照现状钉）。传参数的样子（`/bin/cp` 复制到固定位置、`$out` 的输出读回 tile）写成 `DISABLED_TheDesktopPassesTheArguments`；把开关改成 `true` 实测过，复制那一项过，读回那一项因第 76 条 (2) 不过。
- **安全方面**（第 76 条）：可执行文件和参数模板来自场景文件（`loadData` 原样读 `path`、`args`），macOS、Linux 上路径经 shell 解释，装了执行器时，打开并渲染来路不明的场景可以执行任意命令（13f 前就如此，不传参数也不改变这一点）。Q13f-C 起没有程序装执行器，这一点因此不再可达，直到有人装它。

**结果**（`c8b011e34`）：
- macOS：全量 ctest 743 条全过；tcomposer 的 A/B 634 帧里 633 帧与 12f 相同，唯一不同的是已知差异 KD-7；无 Qt 19 个库、281 条全过，新检查"没有库会起进程"通过；iPad 模拟器 192 条全过，它的测试程序也通过检查。
- Linux 虚拟机：全部目标编译链接通过；712 条里只有一向失败的 `golden_fx_sweep_font_a`（`/bin/cp` 的桌面测试在内）；canvas_gl 35 条、无 Qt 281 条全过；同样的检查扫了无 Qt 构建的 8 个库，没有一个引用起进程的函数（13f 之前 `libtnzbase.so` 有 `system`）。
- 没验证的：Windows 的执行器（`CreateProcess` 的盲改）只有 CI 能编，里程碑时手动触发。
- 第 13 步整体到此做完：核心库（无 Qt 构建的全部）和 iPad 程序里没有起进程的代码，D10 第 2 条由 `noqt_test.sh` 在 CI 上检查。

**按 Q13f-B 改后的结果**（`f4b98a68a`：Unix 不传参数、删 `CICCIO`、桌面测试改写）：
- macOS：全量 ctest 743 条全过（`DISABLED_TheDesktopPassesTheArguments` 列为未运行）；tcomposer 的 A/B 634 帧里 633 帧与 13f 相同，唯一不同的仍是 KD-7；无 Qt 19 个库、281 条全过，iPad 模拟器 192 条全过，"不起进程"的检查都过。
- Linux 虚拟机（ASan、UBSan、LSan）：全部目标编译链接通过；712 条里只有一向失败的 `golden_fx_sweep_font_a`，新的桌面测试在内；canvas_gl 35 条、无 Qt 281 条全过；无 Qt 构建的 8 个库没有起进程的函数。
- 开关临时改成 `true` 在 macOS 上实测过：脚本收到 4 个参数，`DISABLED_` 测试的复制一项过，读回 tile 一项不过（第 76 条 (2)），随后改回 `false`。

**按 Q13f-C 改后**（应用和 tcomposer 不装执行器）：
- `tcomposer.cpp`、`toonz/main.cpp` 去掉 `installExternalProgramRunner()` 的调用，留注释；`ffmpegio.h`、`texternfx.h` 的说明随之改。`ffmpegio/externalprogram.cpp` 不动。
- 新测试，`cli_tcomposer` 里的 `test_the_external_program_fx_starts_no_program`：在测试自己的临时目录里把 `fx_blur_over_colorcard` 的模糊换成一个外部程序 fx，`<path>` 指向一个会留下标记文件的脚本，输入接同一列；另存一个去掉这个 fx、列直接接到 xsheet 的场景。tcomposer 渲染两个场景都成功，标记文件不存在，两帧像素相同（这个 fx 把输入原样留在 tile 里）。参考工程不动。临时在 tcomposer 里装回执行器实测过：标记文件出现、像素仍相同，说明这条测试能抓住"装了执行器"；随后去掉。Windows 上跳过（标记脚本是 shell 脚本）。
- 顺手修的泄漏：这条测试在 Linux 虚拟机的清洁剂构建里先失败了，LeakSanitizer 报 tcomposer 退出时整个列的 fx 泄漏。原因是 `TExternalProgramFx::addPort` 用 `new` 建的输入端口从没删过，端口持有接在上面的 fx 的引用。析构函数里删端口（标准 fx 的端口是成员，随 fx 一起析构，同一个顺序），输出不变，记在第 76 条。
- 结果（`21f045102` 去掉安装、`624493aff` 删端口之后）：macOS 全量 ctest 743 条全过（新的 `cli_tcomposer` 在内，`DISABLED_` 一条未运行）；tcomposer 的 A/B 634 帧里 633 帧与当天去掉安装、修泄漏之前的渲染相同，唯一不同的仍是 KD-7（与前一天 13f 的渲染比，`fx_sweep_font_a` 的 4 帧也不同，是隔夜字体状态的变化，与当天的比相同）；无 Qt 19 个库、281 条全过，iPad 模拟器 192 条全过，"不起进程"的检查都过。Linux 虚拟机：712 条只有一向失败的 `golden_fx_sweep_font_a`，`cli_tcomposer` 在清洁剂下通过；canvas_gl 35 条、无 Qt 281 条全过；8 个库没有起进程的函数。

### 8.61 第 14a 步：image 的格式先有测试（2026-12-03）

按 9.8 节的拆分和第 10 节 Q14 的决定，只加测试，没有改库代码。

- **新的测试文件** `tests/core/test_image_formats.cpp`（`ImageFormats.*`，11 条）。照 `test_vector_noqt.cpp` 的做法，放在 `core/` 下、从核心测试的通配里拿掉，现在编进 toonzlib 的测试程序（它的 `main()` 照程序那样注册格式）；14e 再编进无 Qt 的核心测试、在 iPad 模拟器里跑。没有新的测试程序，所以 workflow 和 `NT_TARGETS` 不用改。数据路径由 CMake 传绝对路径（toonzlib 的测试程序加了 `NEXTTOONZ_CORE_DATA_DIR`）。
  - **读**：`core/data/image_formats/` 下 26 个文件，由 Pillow 和手写的 psd 生成（`tests/core/gen_image_format_fixtures.py`，记下怎样生成，不在构建里跑；它要 Pillow，只在重新生成夹具时需要，CI 和平常跑测试都不依赖 Python 或 Pillow）：png（RGBA、RGB、灰度、灰度加 alpha、调色板、16 位灰度）、tga（含 RLE）、sgi（两种扩展名）、tif（LZW、无压缩、PackBits、Deflate、灰度、1 位）、bmp、jpg、psd、svg。每个文件钉住读取器报告的信息和读出的像素。
  - **psd**：64×48，四个图层，图层名是 Shift-JIS 的旧式名字（"bg"、日文"キャラ"、"line"、字节里含 0x5C 的"表ソ"）。钉住合并图、`#frames`（每层一帧）、按名字取四个图层（日文名经 Q14-C 的 SJIS 编码去找），以及不存在的图层名报 "Layer ID not exists"。
  - **写了再读**：同一个图案（37×23，奇数尺寸，带透明）经每个写出器、按写出属性的各种取值写出再读回：png（有无 alpha）、tga（24、32 位，有无压缩）、sgi（8、24、32、48、64 位，RLE，大小端）、tif（1、8、24、32、48、64 位，各种压缩、字节序、方向）、exr（半精度和单精度，不压缩、RLE、ZIP，扫描线和分块）、bmp（24 位、8 位灰度）。钉住读回的像素；不依赖第三方库版本的格式（tga、sgi、bmp、不压缩或 RLE 的 exr）还钉住文件的字节。依赖 libpng、libtiff、zlib、libjpeg、Qt 的文件字节不在这里比，留给每步的 A/B（同一台机器前后比）。
  - **jpg**：有损，读 Pillow 写的、写了再读，都按容差和图案比。
  - **svg**：读一个手写的文件（矩形、圆、贝塞尔曲线、多边形），钉住笔画和颜色；把参考工程的 `vec_circle.pli` 前两帧按中心线、高质量轮廓、低质量轮廓写成 svg，钉住文件的字节（14c 换掉 `QTextStream` 后要逐字节相同），再读回来。svg 写出器从图像取调色板，测试照关卡导出的做法给每帧设上。
  - **sprite**：三帧位置不同、带透明的图，按 Grid（带四边留白）、Vertical（缩到 50%）、Horizontal（不裁空白）、Individual（缩到 75%）写出，钉住解码后的 png 像素和说明文字 .txt 的字节。
  - **tzm、mesh**：写一帧再读回，钉住文件字节；tzm 的 creator 用非 ASCII，看它经 UTF-8 存取。
  - **没覆盖的**：Toonz 4 的 tzp、tzu、tzi、plt 只能读，写出器是 `assert(0)`，仓库里也没有这些文件。
- **翻译的钉子**（Q14-A 的附加要求）：`tests/toonzlib/test_writer_properties_translation.cpp`，只在 Qt 构建。装一个记录所问内容的 `QTranslator`，调 `Tiio::updateFileWritersPropertiesTranslation()`，钉住这 10 个写出属性类问的 (上下文, 源文字) 共 74 对（与源码里 `tr()` 的静态扫描逐条相同；avi 的 2 对只在 Windows），并且翻译器给的文字确实成了属性和选项在界面上的名字。14b 改完后这条照样要过。
- **钉住的值**：一张表（`test_image_formats_hashes.inc`，87 条，macOS 和 Linux 相同），不分平台：只放不依赖第三方库版本的东西。macOS 上连跑三遍相同，Linux 虚拟机（Ubuntu 的 libpng、libtiff、libjpeg-turbo）上全部相同。
- **找到的问题**（都按现状处理，没有修，见已知问题）：
  - 第 77 条：tga 选"16 bits"写出时 `TImageWriter::save` 空指针崩溃（上游同样）。测试不写 16 位 tga。
  - 第 78 条：sgi 的文件头里写进了进程里的指针，每次写出的第 112 到 511 字节不同。测试比较 sgi 字节时清掉这一段。
  - 第 79 条：tif 读取器不按 TIFF 的缺省值处理缺少的 `BitsPerSample`、`SamplesPerPixel`，Pillow 写的 1 位黑白 tif 读出来没有图像，开着断言时停在 `assert(false)`。测试在发布构建里按现状钉住，开着断言时跳过这个文件。
  - 第 80 条（Linux 清洁剂构建）：写 1 位黑白 tif 时 `TifWriter::fillBits` 越过一行读（最多 7 字节），读到的值进了每行最后一个字节的填充位。测试不写 1 位 tif。
  - 第 83 条：`cli_tcomposer` 的多媒体测试偶发失败一次（见下面的验证）。
  - 第 82 条（同上）：tinyexr 的 PIZ 编码有未定义的移位，UBSan 会停；两个平台写出的字节也不同。测试不写 PIZ 的 exr。
  - 第 81 条（同上）：jpg 写出器、psd 读取器、svg 读写器、tga 和 sgi 和 exr 读取器的几处泄漏，登记在 `lsan.supp`，第 14b、14c 步改到这些文件时修掉。测试自己原来也有一处泄漏（把属性的克隆交给会自己克隆的 `TLevelWriterP`），已改。
- **验证**：macOS 全量 ctest 755 条，只有 `cli_tcomposer` 在 `-j 6` 下失败一次（多媒体模式的标准输出里少了"column 0"那一行），单独再跑 4 遍都过，和本步无关，记作偶发；Linux 虚拟机（ASan、UBSan、LSan）的 ctest 724 条里只有一向失败的 `golden_fx_sweep_font_a`，新测试 12 条全过，canvas_gl 35 条、无 Qt 281 条全过。本步没有改库代码，A/B、无 Qt 和 iPad 模拟器不受影响（新测试到 14e 才进无 Qt 构建）。
- **更正**：9.8 节盘点时说 `test_level_formats.cpp` 不存在，其实在 toonzlib 的测试里（pli、tlv、png），已改。

### 8.62 第 14b 步：写出属性的翻译不经 `tr()`（2026-12-03）

按 Q14-A (a)。

- **改了什么**：image 和 tnzcore 的 9 个写出属性类（png、tga、sgi、tif、exr、svg、sprite、bmp、jpg）去掉 `Q_DECLARE_TR_FUNCTIONS` 和 `<QCoreApplication>`。`updateTranslation()` 里每句 `tr("…")` 换成文件里一个小函数 `translated(QT_TRANSLATE_NOOP("<类名>", "…"))`，它调第 7 步的 `translateForData`（Qt 构建里就是 `QCoreApplication::translate(上下文, 源文字)`，与 `tr()` 展开的调用相同），再用 `setUINameW`、`setItemUINameW` 设名字（`setQStringName`、`setItemUIName` 本来就是把 `QString` 转成 `std::wstring` 再调它们）。共 74 句，与 14a 钉住的 (上下文, 源文字) 逐条相同。`ttranslatabletext.h` 里 `translateForData` 的注释放宽到"以及写出属性的界面名"。avi（只在 Windows 编）照旧用 `tr()`，不进无 Qt 构建。
- **lupdate**：照第 7 步的做法，对改动前后的源码各跑一遍 `lupdate -locations none`（common/ 写进 tnzcore.ts、image/ 写进 image.ts 的副本，11 种语言）。image.ts 全部相同。tnzcore.ts 有差别，而且是变好了：lupdate 只扫 `common/`，看不到 `include/tiio_jpg.h`、`include/tiio_bmp.h` 里的 `Q_DECLARE_TR_FUNCTIONS`，所以改动前它把 jpg、bmp 的 5 条译文（上下文 `JpgWriterProperties`、`BmpWriterProperties`，运行时真正用的）标成 vanished，另造了运行时从来不用的 `Tiio::JpgWriterProperties`、`Tiio::BmpWriterProperties`；改动后这 5 条照原样保留、带着原来的译文，凭空造的上下文没有了。除此之外逐条相同（按 (上下文, 源文字, 译文, 类型) 比）。仓库里的 .ts 没有改。
- **顺手修的**（第 81 条，输出不变）：jpg、sgi、exr 的写出器释放 `Tiio::Writer::setProperties()` 为它们克隆的属性（png、tga、tif、bmp 本来就释放）。jpg 原来只在属性是自己 new 的时候释放；sgi 有一个自己的 `setProperties`，把基类的同名函数藏住、却从来没被调用（基类的不是虚函数，`TImageWriter::save` 调的是基类的），留着会和析构里的释放成双重释放，删掉。`lsan.supp` 里对应的那条抑制删掉（它原来写成 `Tiio::Writer::setProperties`，顺带把 sgi、exr 的同一种泄漏也藏住了）。
- **Linux 上缺的头**：去掉 `<QCoreApplication>` 以后，`tiio_bmp.cpp`、`tiio_jpg.cpp`、`tiio_png.cpp`、`tiio_tga.cpp`、`tiio_tif.cpp` 在 Linux 上找不到 `memset`、`memcpy`（原来经 Qt 的头间接带进来，macOS 上 Homebrew 的 Qt 框架头不缺），各自加了 `<cstring>`。和第 3 步、第 6a 步遇到的是同一类问题。
- **验证**：macOS 全量 ctest 755 条全过；A/B（对 13f-D 当天的渲染）634 帧里 632 帧相同，不同的 2 帧是 `fx_sweep_rand_a` 8 线程（KD-7）；无 Qt 281 条、iPad 模拟器 192 条全过，"不起进程"的检查照旧；Linux 虚拟机（ASan、UBSan、LSan）724 条里只有一向失败的 `golden_fx_sweep_font_a`，图像格式的 12 条（开着泄漏检测、删了那条抑制）全过，canvas_gl 35 条、无 Qt 281 条全过；`WriterPropertiesTranslation` 在两个平台都过（运行时问的 74 对不变）。
- **所有者能不能上手试**：无（界面上的文字与改动前相同）。

### 8.63 第 14c 步：image 的其余（sprite 除外）不用 Qt；第 80 条（2026-12-03）

**第 80 条（单独的提交，在 14c 之前）**：1 位 tif 的写出器不再读行外的像素，填充位固定为 1。修前修后宽 37、宽 40 的文件字节相同（G4 压缩只编码一行的像素），14a 跳过的 1 位 tif 写出也加回来了，ASan 下过。

**14c 的改动**（每一处都按"与 Qt 逐字节相同"做，旁边写了 Qt 原来怎样做）：
- **tzl**：creator 原来是 `QString`：写时 `toLatin1()`（按 UTF-16 的码元，一个码元一个字节，不是 Latin-1 的写 `?`，所以 BMP 以外的字符写两个 `?`），读时按 UTF-8 解码。帧字母原来经 `QByteArray`、`QString::fromUtf8(QByteArray)`（到第一个 NUL 为止，第 14 版的文件没有字母时存一个 NUL）。内容历史经 `serialize()`/`deserialize(QString)`。现在都用 `std::string`、`std::wstring` 和第 3 步的 UTF-8 转换。新测试 `TheTlvCreatorIsStoredAsBefore` 钉住一个非 ASCII 的 creator 存下的 40 个字节和读回的样子。
- **tzm**：creator 两个方向都是 UTF-8。**exr**：`QMap` 换成 `std::map`，`value()`、`key()` 照 `QMap` 的语义（找不到给空名字、0）。**plt**：`isDefaultName` 判"Ink_"、"Paint_"加数字，原来用 `QChar::isDigit`（任何 Unicode 十进制数字，按 UTF-16 码元），现在用 BMP 里 37 段十进制数字的表；一次性的对照程序在全部 65536 个码元上与 Qt 5.15.19 的 `QChar::isDigit` 相同（没有提交，没有 tzp、plt 的夹具，见 8.61 节）。
- **psdlib**（tnzcore）：路径里 `#` 后面的图层部分照原来的 `QString` 操作拿掉（`#`、`.` 在 UTF-8 里都是单字节，直接在字节上做），按 `#` 切开（保留空段），`QString::number` 换成 `std::to_string`。
- **svg 写出器**：`QFile` 加 `QTextStream` 换成先写进字符串、再以文本模式 `fopen` 写出（Windows 上 `\n` 照旧写成 `\r\n`，与 `QIODevice::Text` 相同）。整数照旧按十进制写（颜色通道 `unsigned char` 在 `QTextStream` 里提升成 `int`），双精度数经新的 `toFixedAsQTextStream(v, 1)`（`tconvert.h`）：`printf` 的 `%.1f`，但恰好的平分点远离零进位（double-conversion 的做法，`printf` 是取偶），`-0.0` 写 "0.0"（`-0.04` 仍是 "-0.0"）。`test_tstring_qt.cpp` 的 `FixedAsQTextStreamWroteIt` 与 `QTextStream` 对照：精度 0、1、2、3、6，各种边界值（含 1e60、1e61、1e300、最小的次正规数）和随机数，全部相同。14a 钉住的 svg 文件字节没变。`<QApplication>`、`<QDesktopWidget>` 本来就没用，删掉。读取器打开文件的路径原来经 `getQString().toStdString()`，现在 `::to_string(getWideString())`，同为 UTF-8。
- **psd 的图层名（Q14-C）**：
  - 编码写死 "SJIS"，与 `Preferences` 那个从不读写的值相同；那个偏好项的去留记进了计划的 Q4 跟进，这一步不删。image 库从此不链接 toonzlib 和 tnzbase（`libimage.dylib` 原来只从 toonzlib 引用 `Preferences::instance()`），在 Apple 上链接 iconv。
  - Qt 构建照旧用 `QTextCodec`（新文件 `psd/tiio_psd_qt.cpp`，照 Q9-A 的做法，第 20 步随其余 `*_qt.cpp` 搬出）；无 Qt 构建用 `psdLayerNameWithIconv`。
  - **差分测试的结果**（`tests/toonzlib/test_psd_layer_names.cpp`，BMP 的 63487 个字符，代理码元除外）：只用 iconv 的 CP932 时，与 Qt 的 SJIS 有 2341 个字符不同：
    - Qt 有、CP932 没有（CP932 给 `?`）的 8 个：U+00A2 ¢、U+00A3 £、U+00A5 ¥（Qt 给 0x5C）、U+00AC ¬、U+2016 ‖、U+203E ‾（Qt 给 0x7E）、U+2212 −、U+301C 〜（波浪线）。
    - 两边都有、字节不同的 3 个：U+FF02 ＂（Qt 8168，CP932 FA57）、U+FF07 ＇（Qt 818D，CP932 FA56）、U+FF0D －（Qt 815D，CP932 817C）。
    - CP932 有、Qt 没有的 2329 个：用户自定义区（U+E000–U+F8FF）1880 个，NEC 第 13 区的特殊字符（①、Ⅰ、㈱、㎜ 之类）和 NEC 选定、IBM 的扩展汉字共 445 个，另有 4 个是微软把 JIS 的字符映射到别的码位造成的：U+2225 ∥、U+FFE0 ￠、U+FFE1 ￡、U+FFE2 ￢。
    - U+FEFF（字节序标记）：Qt 给 `?`，CP932 什么都不给。
    - 在 Windows 上做出的 psd，旧式图层名本来就是 CP932；但同一个场景要在桌面和 iPad 上都找得到同一个图层，两边必须给出相同的字节（桌面读入 psd 时按 Qt 的 SJIS 解码图层名，存进场景的文件名里，找图层时再编码回去）。所以这一步没有停在"列出差别"，而是让无 Qt 的编码器在 CP932 之上复现 Qt 的映射：上面 8+3 个取 Qt 的字节，4 个和 U+FEFF 给 `?`，结果落在 CP932 扩展区（首字节 0x87、0xED、0xEE、0xF0–0xFC）的给 `?`。还有一处：旧代码对整个文件名做 UTF-8 解码，开头的字节序标记只会在整个名字的开头被丢掉，图层名开头的那个照样编码成 `?`，现在也一样。
    - 结果：macOS 上 63487 个字符全部相同，测试按"零差别"钉住。Linux 上不一样：Ubuntu 的 Qt 带 ICU，它的 "SJIS" 不是 Qt 自己的表，与 macOS 的 Qt 本来就差 2411 个字符（控制字符 0x1A、0x1C、0x7F 互换，几个符号给 `?`，零宽和方向控制字符什么都不给，已知问题第 85 条），所以测试在 Linux 上只报告、不要求为零。无 Qt 构建跟的是 Qt 自己的表，也就是 macOS（和 iPad）的桌面程序的结果。Windows（无 Qt 时用系统自己的 932 代码页，`WC_NO_BEST_FIT_CHARS`）现在不编译这一条测试，到第 20 步再看。
- **第 81 条**全部修掉，`lsan.supp` 里的抑制都删了：psd 读取器（解析器、图层表、构造时抛异常的读取器）、svg 读取器的二次曲线和写出器的轮廓与切分出的曲线、tga 和 sgi 读取器的属性（像 tif 的读取器那样在析构里释放）、exr 读取器的表头。`TPSDReader` 的析构原来什么都不做（意大利文的注释说"从来没被调用过"），现在释放图层表，构造时把表头清零。
- **第 84 条（上游的 ODR 违例，在 Linux 清洁剂构建里冒出来）**：tnzcore 的图像缓存在全局作用域定义了自己的 `ImageBuilder`，与 toonzlib 的 `ImageBuilder` 同名，两边都导出这个名字的类型信息。以前 image 库链接 toonzlib，各程序的链接行上 toonzlib 排在 tnzcore 前面，用的总是 toonzlib 的；这一步 image 不再链接 toonzlib 以后，tnzcore 的那个胜出，UBSan 的 vptr 检查在引擎的 23 条测试里报"`ImageLoader` 不是 `TSmartObject`"。用 `LD_PRELOAD` 换着把各个库排到最前面试，只有 toonzlib 在前面时不报，再看各库导出的 `_ZTI12ImageBuilder`：tnzcore 里那个只有 16 字节（没有基类）。缓存自己的类改名 `CacheImageBuilder`（单独的提交）。
- **还剩的 Qt**：image 库里只剩 sprite（14d）、avi（只在 Windows）和两个 `*_qt.cpp`（`pli_io_qt.cpp`、`psd/tiio_psd_qt.cpp`）；tnzcore 的 jpg、bmp、`tiio_std` 和 psdlib 已经不引用 Qt 的符号。
- **教训**：用 Python 以 latin1 改源文件时，写入新内容里有 latin1 以外的字符会在写到一半时抛异常，留下一个截断的文件（这一步里 `tiio_exr.cpp` 被截成空文件，链接时才发现，已从 HEAD 恢复重做）。
- **验证**：macOS 全量 ctest 759 条全过；A/B（对 13f-D 当天的渲染）634 帧里 633 帧相同，不同的 1 帧是 `fx_sweep_rand_a` 8 线程（KD-7）；无 Qt 281 条、iPad 模拟器 192 条全过，"不起进程"的检查照旧（这一轮在第 84 条改名之前跑；改名之后虚拟机的无 Qt 构建重新编过、281 条全过）；Linux 虚拟机（ASan、UBSan、LSan，第 81 条的抑制全删了）728 条里只有一向失败的 `golden_fx_sweep_font_a`，图像格式 14 条、canvas_gl 35 条、无 Qt 281 条全过。
- **所有者能不能上手试**：无（输出不变）。

### 8.64 第 14d 步：sprite sheet 搬进 ffmpegio（2026-12-03）

按 Q14-B (a)，照 13d 的做法：源文件留在 `image/sprite/`，由 `ffmpegio` 编；`initImageIo()` 不再注册 "spritesheet"，`ffmpegio.h` 加 `initSpriteSheetIo()`，应用、tcomposer、tconverter、tcleanup 在 `initFfmpegIo()` 之后各调一次（以前 `initImageIo()` 不管 `lightVersion` 都注册它，所以这四个宿主都有），toonzlib 的测试程序的 `main()` 也调。它的界面文字照旧留在 image.ts（image 的 `add_translation` 照旧列这两个文件）。`tiio_sprite.cpp` 去掉了用不着的 `<QProcess>`、`<QDir>`、`toonz/preferences.h`、`toonz/toonzfolders.h`。格式表按名字排序，注册的先后不影响格式列表。`test_image_formats.cpp` 的 sprite 测试只在 Qt 构建里编。

- **ffmpegio 的名字**：它装的已经是"桌面专用的图像和声音格式"（经 ffmpeg 的格式、外部程序的执行器、sprite sheet），名字名不副实。按主会话的要求这一步不改名，名字待第 20 步前后定。
- **iPad 没有 sprite sheet 导出**：已知问题第 86 条。
- **image 库里还剩的 Qt**：只有 avi（只在 Windows）和两个 `*_qt.cpp`（`pli/pli_io_qt.cpp`、`psd/tiio_psd_qt.cpp`），14e 进无 Qt 构建。

### 8.65 第 14e 步：图像格式进无 Qt 构建和 iPad 模拟器；第 14 步整体（2026-12-03）

- **进无 Qt 构建的**：image 库除 tzm 和 avi 以外的全部格式（`IMAGE_NOQT_SOURCES`，`*_qt.cpp` 是 Qt 构建的）；tnzcore 加 jpg、bmp 和 `Tiio::defineStd()`（`tiio_bmp`、`tiio_jpg`、`tiio_jpg_util`、`tiio_jpg_exif`、`tiio_std`、`tfile_io.c`、`filebmp.c`）、psd 的解析（`psdlib`）、`trop/bbox.cpp`（tlv 的图标要 `TRop::computeBBox`）。无 Qt 的 image 链接 libtiff、libpng、zlib，Apple 上加 iconv；tnzcore 链接 libjpeg。
- **tzm 不进**（这一步自己拍的板）：`tmetaimage.h` 的 `TMetaObjectHandler` 有一个返回 `QString` 的虚函数 `getLocalName()`，工具（参考线等）重写它。用条件编译拿掉会让两个构建的虚表不同，违反"Qt 构建和无 Qt 构建的核心对象要能互换"（第 7 步的要求），所以 `TMetaImage` 和 tzm 等工具一侧去 Qt 时一起做；`initImageIo()` 只在 Qt 构建里注册 tzm（`QT_CORE_LIB`，照 `ttranslatabletext.cpp` 的做法），测试里 tzm 那条也只在 Qt 构建编。
- **小改动**（输出不变）：`tiio_jpg_util.cpp` 调 `TSystem::getUniqueFileW()`（原来的 `getUniqueFile()` 是 `tsystem_qt.cpp` 里的包装，就是它）；`tiio.cpp` 只在 Windows 上包含 avi 的头；`tnz4.h`、`filesgi.cpp` 的 `<sys/malloc.h>` 只在有的时候包含（iOS 的 SDK 没有）。
- **测试**：`test_image_formats.cpp` 编进无 Qt 的核心测试（sprite、tzm 两条除外），自己注册格式。它现在显式把"不带 alpha 的格式垫的底色"设成白色：Qt 构建里宿主的 `Preferences` 设的就是它（栅格背景色，默认白），无 Qt 的核心不设就是黑。sgi 的字节比较多跳过第 108 到 111 字节：写出器的文件描述符（第 78 条，14a 时漏算了，进程开着的文件一多就不同，在无 Qt 的测试程序里才显出来），表里 7 个 sgi 的值按新的跳法从 Qt 构建重新取。
- **iPad 模拟器**（`run_ios_noqt.sh`，Q14-D (a)，没有下载任何东西）：
  - libjpeg-turbo 2.0.6：仓库里这份是删减过的，它的 CMake 在 iOS 上配置不起来（缺 `cmakescripts/BuildPackages.cmake`），所以脚本照它会写出的样子写 `jconfig.h`、`jconfigint.h`，直接编它的源文件，不带 SIMD（`jsimd_none.c`）。
  - libpng 1.6.21：用它自带的 `pnglibconf.h.prebuilt`，不编 ARM NEON 的部分；先包含 `math.h`（不然它在 Apple 的 SDK 上要老 Mac OS 的 `<fp.h>`）。
  - libtiff 4.0.3（仓库里改过的那份）：用桌面构建的 configure 在那里生成的 `tif_config.h`、`tiffconf.h`（不在 git 里，CI 的这个 job 先编 tiff；没有就报错退出）。
  - image 和 tnzcore 的 C 文件改用 C 编（`ios_gtest.sh` 把给它的都当 C++）；image 自带的 `tfile_io.c` 与 tnzcore 的那份在 Apple 上相同，iPad 上只编一份（一个程序里两份会重复定义）。测试数据的路径由脚本传绝对路径。
  - **版本**：桌面 macOS 用 Homebrew 的 libjpeg-turbo 3.2.1、libpng 1.6.59，iPad 用仓库里的 2.0.6、1.6.21，libtiff 两边都是仓库的 4.0.3，Linux 用 Ubuntu 的。不需要像 LZO 那样按版本钉字节：测试只钉不依赖这些库版本的东西（读出的像素、无损格式读回的像素、不经这些库写出的文件字节），jpg 按容差比，依赖库版本的文件字节只在每步的 A/B（同一台机器前后比）里比。结果三个平台、两种构建的校验值全部相同。
- **验证**：macOS 全量 ctest 759 条全过；A/B 634 帧里 633 帧相同（KD-7）；无 Qt 292 条（多了 11 条图像格式）、iPad 模拟器 203 条全过，"不起进程"的检查照旧；Linux 虚拟机（ASan、UBSan、LSan）728 条里只有 `golden_fx_sweep_font_a`，图像格式 14 条、canvas_gl 35 条全过，虚拟机里的无 Qt 构建 292 条全过。
- **ODR 扫描**（主会话的要求，第 84 条之后）：在 Linux 虚拟机里把 Qt 构建（`build-asan`）和无 Qt 构建（`build-noqt`）每个共享库导出的已定义 `_ZTI`、`_ZTV` 列出来，找"同一个名字在不止一个库里有定义"的：Qt 构建 185 个、无 Qt 构建 39 个，全部是弱定义、大小相同（没有键函数的头文件里的类，比如 `TSmartObject`，每个用到的库各有一份，动态链接时合成一个）；"有一处是强定义"或"各处大小不同"的一个都没有（第 84 条的 `ImageBuilder` 修之前正是 tnzcore 弱 16 字节、toonzlib 强 64 字节）。再按源码查这些名字：没有两处定义同一个全局类的（两个 `BordersReader`、各处的 `Listener` 都在匿名命名空间或别的类里面）。脚本在 scratch 里，没有提交；可以加进无 Qt 的检查，见报告。
- **第 14 步整体**：image 库除 sprite sheet（搬进 ffmpegio，14d）、tzm（等 `TMetaImage`）和 avi（只在 Windows）以外全部进了无 Qt 构建和 iPad 模拟器；image 不再链接 toonzlib、tnzbase。顺带修了第 80、81、84 条，记下第 77、78、79、82、83、85、86 条。迁移表照 Q14-E 改了：第 14 步含 tnzcore 的 jpg、bmp 和 psdlib。
- **所有者能不能上手试**：还没有（输出不变）；看得见的在 14.1 的演示壳。

### 8.66 第 14.1 步：iPad 演示壳（2026-12-03）

所有者的范围决定（第 10 节），设计经主会话同意：唯一的目的是让所有者在 iPad 模拟器上亲手看到核心读出、画出真实素材。按"能干净扔掉"做：只有 UIKit，独立的目录，核心一行没改；删掉 `toonz/sources/ios_demo/`、`tools/ios/run_demo.sh` 和 workflow 里那一步就扔干净了。

- **怎么试**（这台 Intel iMac 的 x86_64 模拟器上跑通了）：在任何一个检出里运行 `tools/ios/run_demo.sh`，不用参数（Skia 包在本机共用缓存里，2026-12-26 起；缺什么，报错里有能直接运行的命令）。它编核心（第一次约 3 分钟，之后只编改过的）和演示程序，启动 iPad 模拟器、装上并打开，最后打印"怎么试"：点上方三个分段切换 tlv、pli、png 序列三个关卡；拖滑杆换帧或点 Play 播放；在矢量关卡上按住 Option 键用鼠标拖动来"双指"缩放，松手后按新倍率重新画（我们自己的画布 IR 加 Skia），栅格关卡放大就是普通插值；左下角是关卡名、格式、帧号、画面尺寸和读出加画出这一帧的毫秒数。出错时用中文说清楚缺什么、怎么办（没装 Xcode 或命令行工具、没有 iOS 模拟器 SDK 或运行环境、找不到 skia-pack、libtiff 没配置、没有 iPad 机型）。
- **实测**（iPad Air 第 5 代模拟器）：tz_rect.tlv 320×180，0.2–0.3 ms；vec_circle.pli 铺满时 1592×830，5 ms，放大后重画 4096×2135（上限 4096 像素，再放大就是插值），37 ms；bg_gradient 的 png 320×180，1 ms；播放按 12 帧每秒。
- **共用的构建脚本**：`tests/core/ios_core.sh` 从 `run_ios_noqt.sh` 抽出来，把核心（无 Qt 构建的源文件清单）和仓库里的第三方代码编成目标文件（并行；源文件或任何头文件比目标文件新才重编），`run_ios_noqt.sh` 用它们链接测试程序，演示壳用它们链接应用。iPad 模拟器里 203 条照旧全过；从零开始约 3 分钟，没改动时约 76 秒（几乎全是测试程序本身）。macOS 自带的 bash 是 3.2，脚本没用 namerefs 之类的新写法。
- **CI**：macOS 无 Qt 的 job 在 iPad 测试之后加一步只构建、不运行（`run_demo.sh --build-only`），用 iPad 测试刚编好的核心目标文件，所以只编应用本身；本机这一步 6 秒，CI 上的时间由这一步打印，推送后看（主会话的要求：超过约 5 分钟就改成只在 master、手动触发或带标签时构建）。
- **适配层是 C ABI 的雏形**（`ios_demo/demo_core.h`；参考，不承诺沿用）。按 D3"iPad 壳只经 C ABI 调用核心"的样子写：不透明句柄，普通类型，不抛异常，失败返回空或 0。引擎 API 依赖 toonzlib，要第 19、20 步之后才在无 Qt 构建里，所以现在直接调核心库。函数：
  - `void nt_demo_init(void)`：注册图像格式（像宿主那样），先调一次。
  - `NtDemoLevel *nt_demo_level_open(const char *path)`：打开一个关卡（tlv、pli、"名字..png" 的 png 序列；UTF-8 路径），读不了返回 NULL。
  - `void nt_demo_level_close(NtDemoLevel *level)`
  - `int nt_demo_level_frame_count(const NtDemoLevel *level)`
  - `int nt_demo_level_is_vector(const NtDemoLevel *level)`：1 是矢量（按任意倍率由画布 IR 和 Skia 画），0 是栅格。
  - `void nt_demo_level_size(const NtDemoLevel *level, double *width, double *height)`：倍率 1 时的像素尺寸（栅格是帧的尺寸，矢量是所有帧的包围盒加边距）。
  - `int nt_demo_level_render(NtDemoLevel *level, int index, double scale, NtDemoImage *image)`：把一帧画成 `NtDemoImage { int width, height, bytes_per_row; unsigned char *pixels; double milliseconds; }`（32 位预乘，内存里 B G R A，首行在上，即 Core Graphics 的小端 alpha 在前），返回 0 表示失败。
  - `void nt_demo_image_free(NtDemoImage *image)`
- **做的时候发现的**：从关卡读出的矢量帧不带调色板（调色板在关卡上），`TVectorImage::getBBox()` 找不到样式就跳过笔画，包围盒是空的；适配层给每帧挂上关卡的调色板。另外，在 macOS 上用无 Qt 构建的库试适配层时，探针程序要带 `-DNDEBUG`：不带时 `tsmartpointer.h` 的 `INSTANCE_COUNT_ENABLED` 给 `TSmartObject` 多一个成员，和库的布局不一样（库都是发布构建）。
- **"同名的类在两个库里"的检查**（主会话的要求，第 84 条之后）：`ci-scripts/noqt/check_typeinfo.sh <构建目录>`，列出各共享库导出的 `_ZTI`、`_ZTV`，有强定义又在别的库里有定义、或者（只在 Linux）各库里大小不同，就失败。`noqt_test.sh` 对无 Qt 构建跑它（macOS 的 CI 和 Linux 虚拟机），`tools/vm/typeinfo.sh` 对虚拟机里的 asan 构建和无 Qt 构建跑它。macOS 的 `nm -m` 分得出强定义和弱定义，但给不出大小，所以那里只查第一条（第 84 条正是这一条能抓到的：toonzlib 的强定义加 tnzcore 的弱定义）。用两个只有同名类的小库试过，能报出来。现在：macOS 的 Qt 构建 3109 个、无 Qt 构建 824 个，虚拟机的 asan 构建 4808 个、无 Qt 构建 1475 个，都没有问题。
- **所有者能不能上手试**：能，见上面"怎么试"。

### 8.67 第 15a 步：钉住 preferences.ini 的读写（2026-12-03）

只加测试和一处输出不变的修复，`Preferences` 本身没有改（第 15 步的拆分见 9.9 节，决定见第 10 节）。

- **怎么钉的**（`tests/toonzlib/test_preferences_ini.cpp`）：`Preferences` 是进程内的单例，退出时才写文件，所以每个用例都把测试程序自己当探针再起一次（`--preferences-probe`，`toonzlib_test_main.cpp` 的 `main` 分派）。探针在用例自己的一个小 stuff 目录上（两个样式表、两种语言、一个房间、模板目录；系统路径经 `TEnv::setArgPathValue("TOONZROOT", …)` 全部指向它，碰不到真的设置）打开 `Preferences`，把读到的每一项写成文本，然后什么都不做、把每一项设回原值、或者改每一项，退出。测试把文本和留下的 preferences.ini 与 `tests/toonzlib/data/preferences/` 下的文件逐字节比较。文件按平台各一份（`*.macos.*`、`*.linux.*`）：两边只差三处缺省值（界面字体、菜单图标、只在 macOS 上的 4 个 shm 项），QSettings 的转义两边逐字节相同。`NEXTTOONZ_PREFERENCES_WRITE=1` 改为写出本平台的文件。
- **6 个用例**：没有文件（缺省值，什么都不写；全部设回原值后的整份文件）；新用户从模板复制（复制的字节、读到的值）；改每一项（含空格、分号、逗号、百分号、反斜杠、中文和日文路径、引号、换行、制表符、`@` 开头、emoji 的字符串，0 和 255 的颜色，越界的尺寸，键里带 `/`、`\` 和日文的 LUT 路径表，名字带逗号和日文的关卡格式，删掉一个内置格式）后的文件，读回再写出逐字节相同；旧版文件（5 个改名的旧键，`_R/_G/_B/_M` 和 `.r/.g/.b` 的颜色，`iconSizeX/Y`，V1.5 以前的 PNG 格式，空格式，`\x` 转义和直接写的 UTF-8，不认识的房间、样式表、语言，别的键和 group 原样保留）；QSettings 以别的类型写进的值（int 项里的 "007"、" 42 "、"0x10"、"1.5"、3.7，bool 项里的 "TRUE"、"yes"、""、2，字符串项里的 int、字符串列表、`QSize`，多于四段或带负数、非数字的颜色，值是 int、double、bool、空值、列表的 map，只有名字的关卡格式）；map 项和尺寸项的值不是 map、尺寸。
- **钉住的几处老行为**（不是这一步的改动，第 15 步要照样保持）：名字里有不加引号的逗号的关卡格式，读回时名字是空的（QSettings 把它当成列表）；数组比内置格式多时，缺的字段取的是同一位置的内置格式的值（`getValue` 在调整过大小的内置向量上读），所以旧文件里那个 PNG 条目带着 Retas 格式的 antialias 70、whiteTransp，不再算"缺省的 PNG 条目"、不被删掉；直接写进文件的 UTF-8 按 Latin-1 读；没加引号的分号后面被当成注释丢掉；"1.5" 读成 int 是 0。
- **改每一项时为什么有几项不改成怪值**：房间、样式表、语言不认识时启动会改回第一个或缺省的；`pixelsOnly` 的回调把当前单位抄进旧单位。这几项改成它接受的值，读回再写出才是纯粹的读写对照。
- **模式匹配**（Q15-C，`tests/toonzlib/test_level_format_patterns.cpp`）：程序自己带的 4 个模式（两个内置格式、空格式的 `.*`、旧版 PNG 的 `..*\.png`）和 4 个常见写法的用户模式，在 31 个路径上用 `QRegularExpression`（`LevelFormat::matches`）和 `std::regex`（ECMAScript、不分大小写、从第一个字符起搜、匹配必须覆盖整个路径）结果全部相同；`a|ab` 对 "ab" 两边都不匹配（找到的第一个匹配是 "a"）。非法模式（`(`、`[a-`、`*.tif`）两边都不匹配，`std::regex` 抛异常，参照实现接住了；15c 换成真正的实现时这几条照旧要过。
- **顺手修的**：第 87 条，读 LUT 路径表时遍历了已经析构的临时 `QVariant`（macOS 上 4 个条目时崩溃），单独一个提交（`b28b9f425`），读到的值不变。**新记的**：第 88 条，颜色项不足四段时启动崩溃，没修，测试的输入里不放这种值，等主会话定。
- **Q15-E ① 查了**：`fillOnlySaveboxChanged` 的三个接收者（填充工具、橡皮擦工具、设置面板的复选框）都先比较"现在是不是已经是这个值"，是就直接返回；两个工具也只在值真的不同时才调 `setValue`。所以旧代码多发的那一次没有任何可见的后果，按决定接受。② 留到 15c 逐个查（91 处调用，见 9.9 节）。
- **验证**：macOS 全量 ctest 769 个通过（多了这 10 个）；Linux 虚拟机的清洁剂构建（ASan、UBSan、LSan，探针子进程也在清洁剂下）这 10 个通过，全量里只有 `golden_fx_sweep_font_a`（已知）不过；无 Qt 构建 292 个通过。

### 8.68 第 15b 步：键值存储的类型化读写（2026-12-03）

`Preferences` 还没有改（15c 才改用这些）。这一步之前单独修了第 88 条（`9bdbff72f`，决定见第 10 节：颜色项不足四段按"读不出"处理，保留缺省值；读文件时不写，文件里的坏值留着，直到这一项被设置时写进它当时的值，与不能转换的值走同一条路；不解析 "#rrggbb"；测试补了 "255 255 255"、"#0a141e"、空值、`QColor`，以及多于四段、非数字、越界这几种现状）。

- **接口**（`tkeyvaluestore.h`）：每个方法做的就是它名字里那个 QSettings 调用做的事，桌面的文件因此逐字节不变。`canConvert(key, 类型)`（读到的值上的 `QVariant::canConvert`；从文件读来的文字能读成 bool、int、double、字符串，尺寸和 map 只有写成那样的才行；键没有值时为假）；`boolValue`、`intValue`、`doubleValue`、`sizeValue(key, 缺省值)`（`QSettings::value(key, 缺省值).toX()`，不是数字的文字给 0）；`stringMapValue(key)`（`toMap()`，每个值 `toString()`）；`setIntValue`、`setDoubleValue`、`setSizeValue`、`setStringMapValue`（交给 QSettings 的是 int、double、`QSize`、值都是 `QString` 的 `QVariantMap`）；`remove`（连同子键）；`containsGroup`（父 group 里的 `childGroups()` 含不含它）。bool 和颜色由使用者写成文字（"1"/"0"、"r g b a"），所以没有对应的写方法（6b 的原则：按实际需要加）。类型枚举 `TKeyValueStore::ValueType`。
- **实现**：QSettings 的存储（`tkeyvaluestore_qt.cpp`）逐个转给 QSettings；`QSettings` 成员改成 `mutable`，因为 `childGroups` 只能在 `beginGroup`、`endGroup` 之间问父 group。读 map 时先把值存进局部变量再遍历（第 87 条的教训）。无 Qt 内置的空存储什么都不存，给回缺省值。
- **测试**：`test_tkeyvaluestore_qt.cpp`（Qt 构建）加两条：类型化的写，经存储和直接经 QSettings（照 `Preferences` 原来的写法：int、double、`QSize`、`QMap<QString, QVariant>`，关卡格式的 `beginWriteArray`，`remove`）各写一份，6 种起始文件乘 26 种写法，156 对文件逐字节相同；类型化的读，32 个各种各样的键（QSettings 写的 int、double、bool、尺寸、map、`QColor`、列表，手写的 "TRUE"、"yes"、" 42 "、"0x10"、"1.5"、"1e3"、"-0"、"nan"、"inf"、`@Size(abc)`、`@@`、嵌套 group……）乘 6 种类型，`canConvert`、各种读法和两组缺省值都与 `QVariant` 的转换逐值相同，`containsGroup` 与 `childGroups` 相同，文件只读不写。`test_tkeyvaluestore.cpp`（两种构建和 iPad 模拟器）：无 Qt 的空存储对类型化的方法也给缺省值；测试用的内存存储（新的 `tests/core/memory_key_value_store.h`，只用标准库，按类型存值，15e 用它测 `Preferences`）能存能读类型化的值、`remove` 和 `containsGroup` 对。
- **验证**：macOS 全量 ctest 773 个通过；A/B（第 15 步开始前的快照 `local/snapshots/2026-12-03_9bdbff72f_step15-before` 对改后，28 个场景乘 1、8 线程）634 帧里只有 `fx_sweep_rand_a` 8 线程的 2 帧不同（KD-7）；无 Qt 构建三道检查过、293 个通过，iPad 模拟器 204 个通过；所有者的真实偏好文件（主工作区 `stuff/profiles/layouts/settings.<用户>/preferences.ini`，124 字节，只读拷贝到临时目录）用改前、改后的探针各打开一次：什么都不做时两边读到的完全相同、文件不变；把每一项设回原值后两边写出的 4388 字节逐字节相同；原文件的校验和前后不变。Linux 虚拟机的清洁剂构建：742 个里只有 `golden_fx_sweep_font_a`（已知）不过，canvas_gl 35 个、无 Qt 293 个通过。

### 8.69 第 15c 步：`Preferences` 的数据部分去 Qt（2026-12-03）

`Preferences` 仍是带 4 个信号的 QObject（15d 去掉），头里还包含 `<QObject>`；其余的 Qt 都离开了数据部分。

- **项的值**：每一项有自己的类型（`PreferencesItemType`：Bool、Int、Double、String、Color、Size、StringMap，对应原来的 `QMetaType`），值是一个 `std::variant`（bool、int、double、`std::wstring`、`TPixel32`、`TDimension`、字符串到字符串的 map），范围同样。项表 `m_items` 改成私有的 `std::map`，外面用 `hasItem`、`getItemType`、`getItemIdString`。181 处 `define` 是脚本机械转的（`QColor(Qt::white)` 换成 `TPixel32::White` 等，`Q_OS_MACOS` 换成项目自己的 `MACOSX`，字符串字面量显式写成 `std::wstring`：否则 `std::variant` 会把 `const char*` 当成 bool）。
- **读写经第 15b 步的存储**：读时 bool、int、double、字符串、尺寸、map 先问 `canConvert` 再取值，与原来的 `contains && canConvert` 一样；颜色读文字自己解析（第 88 条的规则，越界的分量照 Qt 5.14 起的 `QColor(r, g, b, a)` 给 0 0 0 0，旧写法 `_R`、`.r` 的分量照 `QColor::setRed` 夹到 0–255）。写时照原来给 QSettings 的 `QVariant` 类型：颜色和 bool 写文字，int、double、尺寸、map 用存储的类型化方法，关卡格式照 `beginWriteArray` 写成 `levelFormats/size` 和 `levelFormats/1/name`……
- **"原样写回"**（这一步最要紧的一处）：原来从文件读到的 int、double 项保存的是读到的那个 `QVariant`（文字），设回原值时 QSettings 写出的也是那段文字："007"、"abc"、" 72.25"、"1e3" 原样写回。新代码让 int、double 项记住读到的文字（或经 Qt 接口以文字给的值），写回、给设置面板看的都是它；第 15a 步钉住的旧版文件、别的类型的值这几份因此逐字节不变。
- **Qt 一侧**（`preferences_qt.cpp`，照第 4 步的做法：头里声明、前置声明 `QString`、`QStringList`、`QVariant`、`QColor`、`QSize` 和模板 `QMap`，定义只在 Qt 构建里编译）：21 个返回 `QString` 的取值函数、语言和样式表的列表、房间表、当前语言、LUT 路径、样式表（`getCurrentStyleSheet` 整个搬过去）；`setValue(id, QVariant / QString / QColor / QSize)` 照原来的规则"按给的样子写"（文字写文字、int 写 int，项按自己的类型用 `QVariant` 的转换读）；`getItem` 给设置面板一个 `PreferencesItem`（`QMetaType` 和 `QVariant`，搬进新头 `toonz/preferencesitem.h`，只有设置面板和测试包含它）。核心用的 `setValue` 重载：bool、int、double、`std::wstring`、UTF-8 的 `const char*`（显式加的：否则 `"pixel"` 这样的字面量会按标准转换成 bool）、`TPixel32`、`TDimension`。
- **Qt 的空字符串**：存储的 map 值改成 `std::optional<std::wstring>`（`TKeyValueStore::StringMap`），`std::nullopt` 就是 Qt 的 null `QString`：QSettings 把 map 里的 null 串和空串写成不同的字节（`\xff\xff\xff\xff` 对 `\0\0\0\0`）。15a 的"别的类型的值"那份就差在这里（map 里非文字的值读成 null 串）；设置面板把 LUT 路径框清空时给的也是 null 串，是真实会遇到的情况。15b 的测试补了一组带 null 值的 map，经存储写和直接经 QSettings 写逐字节相同。map 的键不会是 null（显示器名是 "Any Monitor" 或系统给的名字），没有处理。
- **关卡格式**：名字和模式都是 `std::wstring`。匹配在 Qt 构建里照旧是 `QRegularExpression`（`preferences_qt.cpp`），无 Qt 构建是 `Preferences::matchesWithStdRegex`（`std::regex` ECMAScript、不分大小写、从第一个字符起搜、匹配要覆盖整个路径，非法模式接住异常、按不匹配处理）；它是公开的静态函数，第 15a 步的模式测试从参照实现换成了它，结果照旧全部相同。排序照 `QString` 的比较（UTF-16 码元）比名字。内置格式名经 `translateForData`（上下文 "Preferences"，写成 `QT_TRANSLATE_NOOP`）：lupdate 对 toonzlib 抽出的 .ts 改前改后逐字节相同（214 条，"Preferences" 里仍是那 3 条）。
- **核心调用方**：`toonzscene.cpp` 的单位、默认栅格格式，`toonzfolders.cpp` 的房间改用 `getStringValueW`。剩下用 `QString` 版本的都在本来就离不开 Qt 的函数里，留给它们各自的步：`orientation.cpp`（第 17 步搬去 toonzqt）、`toonzfolders.cpp` 的工程根目录（`QString::split`、`QStandardPaths`）、`thirdparty.cpp`（ffmpeg、rhubarb 的路径，`QProcess`）。`TUndoManager` 的撤销内存回调按 `NEXTTOONZ_WITH_QT` 条件编译（`.cpp` 里的一处调用，不改任何类的布局；第 16 步去掉）。
- **Q15-E ② 的清单**（91 处 `setValue` 调用，逐个看了值的类型和项的类型）：toonzlib 4 处（`thirdparty.cpp`：两个路径项给 `QString`，两个超时项给 int）、tnztools 6 处（bool 项给 bool 4 处，int 项给 int 1 处，字符串项给 `QString` 1 处）、stopmotion 4 处（bool 项给 bool）、toonz 69 处（bool 项给 bool 35 处，int 项给 int 或非限定枚举 24 处，字符串项给 `QString` 或字面量 8 处，double 项给 double 2 处；`cellselection.cpp` 的 16 处都带 `saveToFile = false`）、设置面板的通用处理 8 处（复选框给 bool、整数框给 int、组合框给 `QVariant`（int 项的数据是 int，字符串项是 `QString`）、小数框给 double、文件框给 `QString`、尺寸框给 `QSize`、分组框给 bool、颜色框给 `QColor`）。**类型不符的调用一处都没有。**而且经 Qt 接口的调用按"给的样子写"，即使将来有类型不符的，写出的字节也与原来相同；核心的重载遇到不符的组合会断言（只有 Qt 曾经接受、程序里没人用的组合）。
- **验证**：第 15a 步的 12 条（preferences.ini 的 7 个用例、模式的 4 条、`LevelFormats` 1 条）照旧通过，期望文件一个字节没改；macOS 全量 ctest 773 个通过；真实偏好文件的对照（做法同 8.68 节）：什么都不做、全部设回原值两种情况下改前改后读到的和写出的都逐字节相同，原文件不变；A/B（对第 15 步开始前的快照，28 个场景乘 1、8 线程）634 帧里只有 `fx_sweep_rand_a` 8 线程的 1 帧不同（KD-7）；无 Qt 构建三道检查过、293 个通过，iPad 模拟器 204 个通过；Linux 虚拟机：全部目标编译通过（界面文件没有因为 `preferences.h` 不再间接包含 Qt 头而编不过），清洁剂构建 742 个里只有 `golden_fx_sweep_font_a`（已知）不过，canvas_gl 35 个、无 Qt 293 个通过。

### 8.70 第 15d 步：`Preferences` 不再是 QObject（2026-12-03）

- **回调**：4 个信号改成 `Preferences::addListener`（回调收到一个事件和一个值）、`removeListener`。事件是 `StopAutoSave`、`StartAutoSave`、`AutoSavePeriodChanged`、`FillOnlySaveboxChanged`（值是新的开关）。回调在设值的那个线程里立刻调用，按加入的顺序（与原来直接连接的信号相同）；通知时先复制一份监听者表，回调里加、删监听者不出问题。
- **Qt 适配器**：toonzqt 新加 `PreferencesSignals`（`toonzqt/preferencessignals.h`），第一次用到时向 `Preferences` 登记，收到事件就发同名的 Qt 信号；它从不析构（程序结束时 `Preferences` 还可能被设值）。8 处连接（应用的自动保存计时器 2 处、设置对话框 4 处、填充工具和栅格橡皮擦各 1 处）只把发送者换成它。连接类型不变：原来的信号和现在的适配器都在设值的线程里发出，`Qt::AutoConnection` 按接收者所在的线程决定直接调用还是排队，与发送者对象在哪个线程无关。
- **Q15-E ① 的落实**：`FillOnlySaveboxChanged` 只在值真的变了时发（8.67 节查过：多发的那一次没有可见后果）。自动保存的三个事件照旧每次设值都发（原来就是这样，回调不比较）。
- `preferences.h` 不再包含任何 Qt 头。只有一个文件因此编不过：toonzlib 的 `convert2tlv.cpp` 原来经 `<QObject>` 间接用到 `QList`、`QString`，补了包含（Linux 虚拟机上也只有这一处）。
- **测试**：`test_preferences_listeners.cpp`（toonzlib 的测试，用测试环境的 `Preferences`，每条测完把值改回去）：填充保存框只在值变时通知、带 `saveToFile = false` 也通知；自动保存的开关、间隔按原来信号的顺序通知；去掉的监听者收不到；别的项不通知。适配器本身没有单测（没有链接 toonzqt 的测试程序），由人工验收第 14、15 条覆盖。

### 8.71 第 15e 步：无 Qt 的编译检查和内存里的存储；第 15 步整体（2026-12-03）

- **编译检查**：无 Qt 构建的配置现在也进 toonzlib，但只建一个什么都不链接的对象库 `toonzlib_noqt_compile_check`，里面只有 `preferences.cpp`（列表叫 `TOONZLIB_NOQT_COMPILE_CHECK`，故意不叫 `*_NOQT_SOURCES`，免得 iPad 的构建脚本把它编进去）。`noqt_test.sh` 原有的三道检查因此覆盖它：编译命令里没有 Qt 的目录和宏、目标文件的 876 个依赖里没有 Qt 的头。它的无 Qt 分支（`std::regex` 的匹配）也就编译到了。链接要等 toonzlib 自己的步（`ToonzFolder`、`TCamera` 等的实现还带 Qt）。
- **内存里的存储**：第 15a 步的探针多了一种动作，在打开 `Preferences` 之前注入一个工厂：preferences.ini 由测试用的内存存储（15b 的 `memory_key_value_store.h`，按类型存值）给，别的文件照旧走内置的存储。测试 `AStoreInMemoryIsReadAndWritten` 钉住两样：读到的（改名的旧键、double 项里的 int、bool 项里的 int、三段的颜色、读不出的值、关卡格式、带 null 串的 map）和改每一项之后存储里的内容（int、double、尺寸照类型存，bool、颜色是文字，map 里的 null 串留着），磁盘上不出现文件。这就是 iPad 这种不用 QSettings 的宿主给 `Preferences` 的样子。
- **第 15 步整体**：`Preferences` 的数据部分不再用 Qt：项的值、文件的读写（经注入的 `TKeyValueStore`）、关卡格式和匹配、回调；界面要的 Qt 类型在 `preferences_qt.cpp` 和 toonzqt 的 `PreferencesSignals`。桌面的 preferences.ini 逐字节不变：第 15a 步钉住的 8 种文件（缺省、模板、改每一项、读回再写、旧版、别的类型、不是 map 的 map、颜色）在改动前后的代码上读到的和写出的都相同，所有者的真实偏好文件前后对照也相同。顺带修了第 87、88 条（启动时的两处崩溃）。迁移表的"进入无 Qt 构建"一栏：`preferences.cpp` 编译时碰不到 Qt（链接见上）。Q4 的跟进（要不要收缩到 (c)、Q15-A (b) 的量；iPad 的设置存在哪、什么格式；`getLayerNameEncoding` 的去留）按决定在第 15 步之后报所有者，见计划的待定事项。
- **第 15 步最后的验证**（15d、15e 之后）：macOS 全量 ctest 778 个通过；A/B（对第 15 步开始前的快照，28 个场景乘 1、8 线程）634 帧里只有 `fx_sweep_rand_a` 8 线程的 1 帧不同（KD-7）；无 Qt 构建三道检查过（19 个库、824 个类型信息，加上 toonzlib 的编译检查）、293 个通过，iPad 模拟器 204 个通过；Linux 虚拟机：15d 之后 746 个、15e 之后 747 个里都只有 `golden_fx_sweep_font_a`（已知）不过，canvas_gl 35 个、无 Qt 293 个通过；在 15e 的代码上把 Linux 的全部期望文件重新生成一遍，除了新加的两份，一个字节都没变。所有者的真实偏好文件在 15b、15c、15e 之后各对照一次，三次都逐字节相同、原文件不变。

### 8.72 第 16a 步：钉住 Handle、`PaletteController` 和撤销管理器的通知（2026-12-03）

- **记录器**（`tests/toonzlib/test_handle_signals.cpp`）：9 个 Handle、`PaletteController` 和 `TUndoManager` 的每个信号都用成员函数指针连到一个记录器；信号到达时记录器去读 Handle 的状态（xsheet、帧和帧类型、播放和拖动、调色板和样式、脏标记、历史的条数和当前位置……），写一行"信号、参数、此刻读到的状态"。日志钉在 `tests/toonzlib/data/handles/` 下（Fixtures-Update），所以钉住的不只是顺序和参数，还有每个信号落在状态变化的哪一边（主会话的要求）。脚本覆盖每个 `set*`、`notify*`、调色板之间的 broadcast、拖动的开始和结束、历史的 add、分块、undo、redo、pop、reset。
- **钉住的一处要紧的顺序**：`PaletteController` 在构造时最先连它的 Handle，所以关卡调色板切换时，它的反应（让"当前"调色板跟过去、发 `checkPaletteLock`）在任何界面接收者之前跑完；日志里"当前"调色板的信号排在关卡调色板自己的信号前面。16d 按这个顺序做。
- **旧场景晚 3 秒删掉**：单独一条测试，在事件循环里等到旧场景被删（引用计数降下来），且不早于 2.5 秒。测试进程只有 `QCoreApplication`，测试环境里 stdfx 投递了一个要 GUI 的任务（着色器特效的上下文），跑事件循环前先丢掉它，否则崩在 `QOffscreenSurface`。
- **历史文字**：tnzcore 的分块（一条、多条的 "  etc.."、空分块）和缺省文字，toonzlib 的调色板（加页、改页名、新建样式、改样式名）、舞台对象（改名、新钉）、调色板 Handle 的 autopaint 开关，带 `%1` 参数和中日文。toonzqt、tnztools 和应用里约 150 处重写没有运行时的测试：它们的撤销类大多藏在各自源文件的匿名命名空间里，应用本身（toonz）又不是能链接的库；16b 的改法是逐个返回语句机械加 `.toStdWString()`，由编译器检查，人工验收第 20 条看历史面板。
- **发现的老问题**：第 89 条，新建样式的撤销泄漏一份样式克隆（16c 之后单独修了，`682c5135b`）。

### 8.73 第 16b 步：撤销不再用 Qt（2026-12-03）

- **历史文字**（Q16-B (a)）：`TUndo::getHistoryString()` 返回 `std::wstring`（界面语言的文字）。208 处重写（toonz、toonzqt、tnztools、toonzlib）用一个脚本改：返回类型，以及函数自己那一层的每个 `return X;` 改成 `return (X).toStdWString();`（嵌套 lambda 里的不动，已经是 `getHistoryString()` 调用的不动），共 212 处返回。toonzlib 那 58 处照旧用 `tr()`（Q7 跟进）。缺省的 "Unidentified Action" 在 Qt 构建里照旧经 `QObject::tr` 翻译（`tundo_qt.cpp`，上下文 "QObject"），无 Qt 构建是英文；`TUndoBlock` 的 "%1  etc.." 是同样的文字。历史面板转回 `QString`。
- **管理器**（Q16-C (a)）：`TUndoManager` 不再是 QObject，两个信号成了监听者的事件；toonzqt 的 `TUndoManagerSignals` 照旧发 `historyChanged`、`somethingChanged`，三处连接（历史面板的连、断，`main.cpp`）换了发送者。
- **一条规则管所有监听者表**：新的 `tlistenerlist.h`（tnzcore，模板 `TListenerList`）：立刻调用、按加入的顺序；回调里加的从下一次起才调用，删的（包括别的）不再调用；正在调用的那个活到它返回。撤销管理器、Handle、`PaletteController` 都用它，`Preferences` 在 16e 也换成它。
- **例外去掉了**：`tundo.h` 里 `NEXTTOONZ_WITH_QT` 的条件全部删除（第 6 节的例外）；`TUndoManager`、`TUndoScopedBlock` 在两种构建里都有，`tundo.cpp` 进了无 Qt 构建（`TNZCORE_NOQT_SOURCES`）和 iPad 模拟器；第 15c 步 `Preferences` 那处条件编译去掉。`NEXTTOONZ_WITH_QT` 这个宏还留着（引擎的源文件用它），CMake 的注释改了。
- **测试**：`tests/core/test_tundo.cpp`（两种构建和 iPad 模拟器）：管理器的事件与 16a 钉住的信号逐条相同，tnzcore 的历史文字，`TUndoScopedBlock`，监听者表的五条规则。16a 的撤销部分改用监听者，期望文件不变。
- 原来经 `tundo.h` 间接拿到 `QObject`、`QString` 的文件补了包含：stdfx 7 个、toonzlib 的 `fxdag.cpp`。lupdate：toonzlib、toonzqt、tnztools、toonz 的抽取改前改后逐字节相同；tnzcore 的抽取多了 "Unidentified Action"（文字从 `include/` 搬进了 `common/`），仓库里的 tnzcore.ts 本来就有这一条和各语言的译文，运行时的翻译不变。

### 8.74 第 16c 步：9 个 Handle 拆成核心类和 Qt 类（2026-12-03）

- **做法**（Q16-A (b)）：每个 Handle 一个核心类（`TXsheetHandleCore` 等，toonzlib，不带 Qt：状态、改状态的方法、改完以后通知监听者），一个原名的 Qt 类（toonzqt；头文件仍在 `include/toonz/`，界面的包含和约 530 处连接都不用改）：继承 QObject 和核心类，构造时第一个登记的监听者把事件发成原来的信号，原来的槽、只有界面用的东西（`triggerNext/PrevKeyframe(QWidget *)`、特效 Handle 的"上一个动作"文字、帧号名的 `QString` 转换）留在 Qt 类上。
- **各 Handle 的特别之处**：场景 Handle 经虚函数 `disposeScene` 处理换下来的旧场景（核心：立刻删；Qt 类：照旧 3 秒后在事件循环里删）；帧 Handle 拖动时要一个时钟，核心经 `startClock`/`stopClock`/`tick` 交给 Qt 类（`QObject::startTimer`），经过的时间改用 `std::chrono::steady_clock`；调色板 Handle 的 broadcast 在核心里照 Qt 信号连信号的语义：按连接的顺序、重复连接重复通知、通知时还连着的才通知、任一端析构时连接跟着断；场景 Handle 的事件带路径、名字（UTF-8）或数值。`TFrameHandle` 里从没编译过的 `startPlaying`/`stopPlaying`（`#ifdef LEVO`）没有带过去。
- **核心一侧用核心类**：toonzlib 的命令、撤销和 `tapplication.h`（15 个文件，机械替换）。`TApplication` 返回核心类；toonzqt 新加的 `TApplicationQt` 用协变返回类型把同名取值函数改成返回 Qt 类，工具的 `TTool::Application` 就是它，`TApp` 实现它——整个应用没有一处向下转换。
- `PaletteController` 自己 new Qt 的调色板 Handle，所以这一步先原样搬进 toonzqt，16d 再拆。toonzlib 的测试程序为 16a 的测试链接 toonzqt。
- 原来经旧头文件间接拿到的东西补了包含：`TXshCell`（工具、应用里 17 个文件）、`TXshColumnP`、`QTimer`、`QElapsedTimer`、`orientation.h`、`TFx` 的前置声明。Linux 上没有多出要补的。
- **验证**：16a 的全部测试照旧通过（每个信号的时刻和读到的状态都不变）。

### 8.75 第 16d 步：`PaletteController` 的核心（2026-12-03）

- `PaletteControllerCore`（toonzlib，不带 Qt）：哪个调色板在被样式编辑器编辑（当前关卡的、清理的，以及跟着最后切换的那个、与它互相 broadcast 的"当前"调色板）；三个调色板 Handle 经构造时给的工厂造出来（缺省造核心的）。它对自己 Handle 的反应经 `TListenerList::addFront` 登记在所有监听者之前（Qt 类第一个登记的转发者也排在它后面），与原来它的 Qt 连接最先建立、最先执行相同——16a 钉住的顺序。
- `PaletteController`（toonzqt）：给核心一个造 Qt 调色板 Handle 的工厂，取值函数经 `qtHandle<>()`（`toonzqt/qthandle.h`，整个应用里核心 Handle 变回 Qt 类的唯一地方；调试构建里 `dynamic_cast` 断言）返回 Qt 类，照旧发 5 个信号、留两个槽；`notifyColorPassivePicked` 收 `QColor` 原样发出。
- **"应用里的每个 Handle 都是 Qt 类"由谁保证**：创建点只有这些：`TApp`（9 个 Handle 和 `PaletteController`）、`tpanels.cpp`（4 个调色板 Handle）、`matchline.cpp`、`mergecmapped.cpp`（各 1 个调色板 Handle），以及 `PaletteController` 交给核心的工厂；核心（toonzlib、engine、tcomposer）不创建任何 Handle。新测试确认 `PaletteController` 的三个 Handle 都是 Qt 类。

### 8.76 第 16e 步：无 Qt 的检查和销毁时的行为；第 16 步整体（2026-12-03）

- **编译检查**：第 15e 步的对象库多了列、特效、场景、xsheet 四个 Handle 的核心和 `PaletteControllerCore`。帧、关卡、舞台对象、洋葱皮的核心源文件包含 toonzlib 里第 17 步才去 Qt 的模型类（`TXshSimpleLevel`、`TXshSoundColumn`、`TStageObject`、`OnionSkinMask`），调色板 Handle 的源文件里有一处还用 `tr()` 的历史文字（Q16-B），这五个等它们的步；它们的头文件本身不带 Qt。
- **监听者销毁 Handle**（主会话的要求）：`TListenerList::notify()` 返回 Handle 是否还在，在通知以后还要做事的方法一旦发现自己被销毁就立刻返回、不再碰自己：帧 Handle（帧类型与帧之间、开始拖动、拖动的第一帧）、场景 Handle（脏标记不再设；换下的旧场景这时立刻删）、特效 Handle、调色板 Handle 的 broadcast（先通知自己）、`PaletteControllerCore` 切换调色板时。Qt 的直接连接在被销毁时也停止调用后面的槽，但发送者 emit 之后的代码会继续在已销毁的对象上跑，所以这比原来更明确。
- **测试**（`tests/toonzlib/test_handle_listeners.cpp`，只用核心类）：核心在状态改完之后通知；回调里加、删监听者；监听者销毁 xsheet、场景（两种时机）、特效、帧（三种时机）、调色板 Handle 和 `PaletteControllerCore`；调色板之间双向 broadcast；控制器的反应排在所有监听者之前。Linux 清洁剂构建里跑，确认销毁之后没有任何读写。
- **第 16 步整体**：9 个 Handle、`PaletteController`、撤销管理器的数据和通知不再用 Qt（核心类），界面经原名的 Qt 类照旧收到同样的信号、在同样的时刻；`tundo.h` 的例外去掉了；历史文字是 `std::wstring`。界面代码没有一处连接要改。
- **第 16 步最后的验证**（16e 之后）：macOS 全量 ctest 809 个通过；A/B（第 15 步开始前的快照，28 个场景乘 1、8 线程）634 帧全部相同；无 Qt 构建三道检查过（826 个类型信息）、301 个通过，iPad 模拟器 212 个通过；Linux 虚拟机清洁剂构建 778 个里只有 `golden_fx_sweep_font_a`（已知）不过，canvas_gl 35 个、无 Qt 301 个通过，在 Linux 上重新生成 16a 和第 15 步的全部期望文件，一个字节都没变（16b、16c 之后各在虚拟机里跑过一次，同样只有 font_a）；所有者的真实偏好文件（16e 动了 `Preferences` 的监听者表）改前改后对照，两种情况都逐字节相同、原文件不变。

### 8.77 第 17a 步：钉住第 17 步要动的地方（2026-12-04）

只加测试，在改前的代码上写出期望文件（`tests/toonzlib/data/` 下的 `texts/`、`orientation/`、`studiopalette/`、`fullcolorpalette/`、`mypaint/`、`patterns/`、`vectorizer/`）。测试环境多了 `expectPinnedText()`：与期望文件逐字节比较，`NEXTTOONZ_PINNED_WRITE=1` 时改为写出（只用来重新钉住，提交带 Fixtures-Update 尾注）。

- **界面文字和存进数据的译文**（`test_toonzlib_texts.cpp`，为 Q17-C）：各命令撤销的历史文字（调色板、舞台对象、关键帧、特效）、场景的默认单元格标记和列颜色滤镜的名字、xsheet 方向的标题、两个导出器的出错消息。跑两遍：英文；装一个"标记"翻译器，每条译文变成 `[上下文|原文]`，参数在翻译之后替换。于是期望文件同时钉住上下文、原文和 `%1` 的结果。实测全部是 "QObject" 上下文。
- **`ImageManager` 的两把锁**（`test_image_manager_locks.cpp`，为 17d）：建图时再要别的图（读锁重入），而且是在另一个线程等着写的时候；不同的图同时建；多个线程要同一张图只建一次；建图时再要自己的信息（建图锁重入）。会挂住的情形改为超时失败。
- **方向**（`test_orientation_core.cpp`，为 Q17-E）：两个方向的全部尺寸、`TXsheet` 每个方向的 `ColumnFan`（折叠、存读）、`TXshSoundLevel` 每像素的波形。
- **矢量化的进度和取消**（`test_vectorizer_progress.cpp`，为 17c）：中心线矢量化的进度序列，在进度里取消立刻生效。
- **文件的字节**：调色板表 `palette_paths.ini`（键和路径带空格、标点、日文；增、改、删、查）；全彩调色板存出的文件和文件夹里没有残留的临时文件；改过的 MyPaint 笔刷存出的 `.myb`（第 3 版改两个基值、不改、第 2 版转换后再改；源路径写成 `<source>`）。
- **固定的正则**（`test_toonzlib_patterns.cpp`）：单元格帧号（四种帧号后缀设置）、关卡创建者字符串里的 `CM(十六进制)` 掩码、钩子文件的三个模式，各一张表。toonzlib 里这些函数是文件内部的，17e 之前测试里放一份抄来的代码，17e 把新函数公开后测试改调它们，表不变。
- **声音列的格式**（`test_sound_column_format.cpp`，为 Q17-D）：混音的格式等于默认输出设备给的格式（测试里照列现在的做法另算一遍），没有设备时两边都抛 `NoDevice`。不钉住数值：随机器变（已知问题第 93 条）。

**Linux 虚拟机**：钉住的文件在 Linux 上没有一个不同。清洁剂构建里新测试找出两件事：`TImageCache` 第一次用时由两个线程同时创建（构造函数断言只运行一次；程序本来就先创建，测试照做）；轮廓矢量化在全彩图上读到栅格之前一个像素（已知问题第 91 条，上游就有，改了会改变输出，没修；进度测试不跑轮廓矢量化，它本来也不报进度）。

**json-c 能不能用来存 MyPaint 笔刷（Q17-G 的附加要求）**：仓库里只有 Windows 用的 json-c 许可证和脚本，macOS、Linux 上 libmypaint 用的是系统的 json-c。它的输出格式与 `QJsonDocument` 不同：缩进（Qt 4 个空格）、空对象（Qt 写成 `{` 换行缩进 `}`）、浮点数（Qt 写最短的往返表示，`0.7`；json-c 默认 `%.17g`，`0.69999999999999996`），键的顺序（Qt 按字母序）。写出的字节对不上，所以按 (a)。

### 8.78 第 17b 步：头文件里的 Qt 容器和字符串（2026-12-04）

9.11 节表里卡住无 Qt 编译的头，连同改它们要碰到的源文件。界面里调用少，改调用点；调用多的（舞台对象的组栈）照第 10g 步 `TFxAttributes` 的做法，留 Qt 的取值函数，定义在只进 Qt 构建的 `*_qt.cpp`。

- `txshcolumn.h`：单元格标记 `std::map`，存出的字节不变（同一个编号的帧号按顺序用空格连起来）；读入时帧号照 `QString::toInt` 的规则（`toIntAsQString`，第 8a 步）。
- `ttileset.h`：瓦片的缓存 id 改 `std::string`（数字照旧十进制）。
- `tstageobject.h`：组 id、组名的栈改 `std::vector`，核心经 `groupIds()`、`groupNames()` 读；`getGroupIdStack()`、`getGroupNameStack()` 返回 `QStack`，留给界面，在 `tstageobject_qt.cpp`。`QVector::remove`、`insert` 越界在 Qt 里是断言，这里越界的删除什么都不做。
- `sceneproperties.h`：单元格标记、列颜色滤镜的名字改 `std::wstring`，列表 `std::vector`；写出照 `QString::toStdString`（`toUtf8AsQString`），读入照 `QString::fromStdString`（`to_wstring`）；帧号格式的分隔符照 `QString::toLatin1` 取第一个字符（0x80 以上为 0）。文件里多出来的条目照旧不读（Qt 的 `replace` 越界是断言）。
- `txshnoteset.h`、`navigationtags.h`：便签的 HTML 文字、标签的名字改 `std::wstring`（读入经 `roundTripAsQString`，与经过 `QString` 一样），标签颜色改 `TPixel32`（不透明）：文件里超出 0 到 255 的分量照 `QColor(r, g, b)` 无效时的结果，黑色。界面在内存里不再留着所选颜色的 alpha（文件里本来就没有）。
- `sceneresources.h`：资源名改 `std::vector<std::wstring>`，去重照 `QStringList::removeDuplicates`（留第一个）。
- `tstageobjectcmd.h`、`fxcommand.h`：参数改 `std::vector`、`std::pair`、`TPointD`（`QPointF::isNull` 照两个分量都为 0），源文件里自己的容器一起改；组栈经 `groupIds()`。
- `expressionreferencemonitor.h`：`std::set`、`std::map`、`std::wstring`；只有应用的表达式引用管理器用它，跟着改。`QSet` 遍历的顺序原来就不确定（哈希加种子），现在是有序的，只影响警告里参数的先后。
- `Naa2TlvConverter.h`：标准容器；`QMultiMap` 只用来插入和查有没有，换 `std::multimap`；两处计时的 `qDebug` 删掉（只往标准错误打耗时）。
- `rasterstrokegenerator.h`、`onionskinmask.h`、`tstageobjectspline.h`：标准容器。
- `stage2.h`：摄像机测试、清理预览、扫描裁剪框三个检查跟随一个 `StageCheckToggle`（读状态、像用户那样触发、静默设定）；主窗口照旧传 `QAction *`，那个重载在 `stage2_qt.cpp` 里把动作包成这三个函数。
- `cleanupparameters.h`、`cleanupcolorstyles.h`、`imagestyles.h`：没用的 Qt 包含。两个源文件原来经 `<QString>` 间接得到 `<cstring>`，Linux 上才暴露（17b 的虚拟机），补上。
- 界面传 `QList` 的地方经 `toonzqt/qtstd.h` 的 `toStd()` 转换。

无 Qt 的编译检查从 6 个源文件扩到 63 个（试验时 158 个里 91 个编不过，比 9.11 节的 107 个少；主要卡在 `txshlevel.h` 的 `QObject`）。验证：macOS 全量 ctest 829 个通过；A/B 634 帧里 633 帧相同（另一帧是 KD-7）；无 Qt 302 个通过；虚拟机第一次没编过（`strcmp`、`memset` 的包含，和只在带断言的构建里编译的 4 处 `count()`，见下一个提交）。

### 8.79 第 17c 步：模型类去 QObject；对话框、光标、进度（2026-12-04）

- **不再是 QObject**：`TXshLevel`、`TXshSimpleLevel`、`FullColorPalette`、`MovieRenderer`、`MultimediaRenderer`、`VectorizerCore`。关卡指针在界面的信号和槽里当参数：Qt 原来自动认得指向 QObject 子类的指针，现在 `txshlevelhandle.h` 里登记（`Q_DECLARE_OPAQUE_POINTER`、`Q_DECLARE_METATYPE`），四个有这种槽的界面头包含它。
- **两个渲染器的取消**：9.11 节说 `onCanceled` 没人连，查错了：`rendercommand.cpp` 用成员函数指针连的（只搜了 `SLOT(`）。现在是普通的公开方法，连接改成 lambda，函数结束时（渲染器是局部变量）由一个作用域对象断开，与原来渲染器析构时 Qt 自动断开相同。
- **等待**：`MovieRenderer` 写影片收尾前停 500 毫秒（原来是 `QEventLoop` 加 `QTimer`）：一个睡眠线程到时设标记并投递一个空任务，主线程在派发器的 `waitUntil` 里等，期间照旧处理投递的工作（Qt 构建里是全部事件）。`MultimediaRenderer` 等每一列渲完（原来是嵌套的 `QEventLoop`）：结束和失败的回调设标记并投递一个空任务叫醒等待。
- **矢量化**（主会话的要求）：进度改成 `addPartialDoneListener()`，在矢量化的线程上调用；取消改成 `cancel()`，原子标记，任何线程随时调用即时生效（原来的 `bool` 由界面线程写、工作线程读，是数据竞争）。界面的 `Vectorizer` 在监听者里照旧发它自己的 `partialDone` 信号，弹窗经原来的排队连接在界面线程收到。**没有改经派发器**：派发器在 Qt 构建里也是排进事件队列，但这样进度要排两次（派发器一次，弹窗的排队连接一次），而同一个工作线程发的 `frameDone` 只排一次，进度可能落到帧完成之后；保留一次排队，先后与原来相同。取消的连接是 lambda、直接连接，`doVectorize` 结束时断开。
- **加载关卡的警告**：两处 `QMessageBox::warning` 改 `reportWarning`（原文不翻译，与原来相同），应用里由消息的接收方显示；消息框原来的标题（"File load warning"、"Image format not supported"）没有了。命令行程序里原来会要求有 `QApplication`，现在打到标准错误。
- **光标和进度**（Q17-F (a)）：`tmessage.h` 加 `TBusyScope`（存在期间程序显示"忙"）和进度事件（开始、值、结束），各有一个程序设定的接收方，缺省什么都不显示。应用在启动时装上 toonzqt 的 `installCoreFeedbackSinks()`：等待光标和原样设置的 `QProgressDialog`。调色板"载入当前调色板（按容差匹配）"的光标挪不到界面：这个函数也由撤销的重做调用。
- **`StyleManager` 搬到 toonzqt**（按惯例定，报主会话）：样式选择器的几个管理器（收藏、自定义样式、纹理、MyPaint 笔刷）只有 toonzqt 的样式编辑器和应用用，小图是 `QImage`、经 OpenGL 画；与其去 QObject，不如整个搬到界面一侧，头的路径不变（照第 16c 步）。toonzlib 因此少一处 GL 退路和一处 `tr()`。
- 无 Qt 的编译检查从 63 个扩到 83 个（157 个里 69 个还编不过）。
- **人工验收**（加进 8.6 节）：矢量化的进度条和取消；打开缺帧的关卡看到警告；调色板按容差载入时的等待光标；打开 10 个关卡以上的场景时的进度框；渲染和多媒体渲染中途取消。

### 8.80 第 17d 步：读写锁和线程局部的缓冲（2026-12-04）

- **`TThread::ReadWriteLock`**（`tthreadmessage.h`，实现在 `threadmessage.cpp`；另有 `ReadLocker`、`WriteLocker`）：一个互斥量、两个条件变量，记读者数、写者的递归层数、等着的写者数，每个线程持有几层读锁。`ImageManager` 原来的 `QReadWriteLock(Recursive)` 换成它。
- **依赖的 Qt 5 规则**（主会话的要求，逐条写下）：(1) 已持有读锁的线程可以再加读锁，即使有写者在等（`ImageManager` 取图时嵌套取图）；(2) 持有写锁的线程可以再加写锁（建图时的递归）；(3) 有写者在等时，新来的、还没持有读锁的读者等写者先走（写者优先）；(4) 写者要等到没有读者、没有别的写者；(5) 同一线程先读后写会死锁，与 Qt 相同，没有代码这样用。**一处不同**：持有写锁的线程再加读锁，这里算作多一层写锁，Qt 5 会卡死；现有代码不依赖它。
- **测试**：`test_treadwritelock.cpp`（进无 Qt 的列表）7 个，含递归读、读内的现有用法、多线程争用；`test_treadwritelock_qt.cpp` 把 5 个场景在 `QReadWriteLock(Recursive)` 上也跑一遍，结果相同。TSan 构建（`build-noqt-tsan`）连跑 5 遍无报告。
- `stagevisitor.cpp` 的每线程缓冲从 `QThreadStorage` 改成 `thread_local std::unique_ptr<std::vector<char>>`；`stage.cpp` 去掉一个不用的包含。两处"是不是 GUI 线程"的判断（`qGuiApp`）留给 17.1：在 tcomposer 里"有没有 GUI 线程"不等于"是不是主线程"。
- 虚拟机的 LeakSanitizer 报出中心线矢量化每次泄漏 24 字节，单独一个提交修掉（已知问题 92）。
- 无 Qt 的编译检查 83 → 84。

### 8.81 第 17e 步：文件级的零散 Qt 和界面文字（2026-12-04）

- **界面文字**（Q17-C (a)）：`ttranslatabletext.h` 加 `translateForInterface` 和注入点 `setInterfaceTranslator`（应用装上 `QCoreApplication::translate`；缺省原文），`uiText(上下文, 原文)`，`withArgs(文字, 参数)`。`tconvert.h` 加 `argAsQString`（`QString::arg` 的规则：替换编号最小的 `%n`，`%L` 照样认）、`toStringAsQString(v, 精度)`（`QString::number`）。`tr()` 改写的上下文都是 "QObject"，与原来相同，所以 lupdate 抽出的条目不变。17a 的文字测试（含 `%1` 替换后的结果和上下文名）在改前改后都通过；`test_argasqstring_qt.cpp` 把模板和参数的组合逐个与 `QString::arg` 对比。
- **Shift-JIS**：PSD 图层名改用 `fromShiftJisAsQString`（tnzcore）。逐个字节对穷举 Qt 的解码结果，生成 1410 字节的位图表，外加 5 个与 CP932 不同的码位和单字节的规则，全部 65536 种双字节组合与 Qt 相同。苹果平台上 tnzcore 链接 iconv。
- **标准位置**：`TSystem::standardLocations`、`writableLocation` 和注入点；带 Qt 的构建缺省用 `QStandardPaths`，不带 Qt 的缺省只有文档和桌面（主目录下），其余为空（Q4 的跟进）。
- 其余（各自的固定测试照旧通过）：`TKeyValueStore::allKeys`；工作室调色板表经 `TKeyValueStore`；`FullColorPalette` 存盘经 `TSystem::replaceFile`；`tlog` 的时间戳用 `strftime`；`fxdag`、`tdistort`、`cleanupcolorstyles`、`tproject`（找最早的项目文件、`.svn`）、`txsheetexpr`、`convert2tlv`、`scenefx`、声音文字关卡和列改用标准容器；`txshsimplelevel` 的钩子文件查找成公开的静态函数；`TFilePath::frameIdFromCellString`。
- MyPaint 笔刷存为（Q17-G (a)）：先看了仓库里 libmypaint 带的 json-c，写不出 `QJsonDocument` 的字节（缩进 4 个空格、空对象的写法、最短的小数），所以放进 `mypaintbrushstyle_qt.cpp`，没有下载别的库。
- scenefx 里传给文字特效的音符文字仍是 `QString`（stdfx 的 `textawarebasefx.h`），第 18 步。
- **之后的单独提交（Linux 虚拟机查出）**：psd 图层名的解码起初两个构建都用 `fromShiftJisAsQString`（Qt 自己的表），可 Linux 上 Qt 的 "SJIS" 是 ICU 的（已知问题 85），带 Qt 的 Linux 构建因此变了（例如 0x00 原来是 U+0000）。改成 `fromShiftJis`：带 Qt 的构建照旧用 `QTextCodec`（`tstring_qt.cpp`），不带 Qt 的用 Qt 自己的表，与决定 Q14-C 的编码方向相同；与 Qt 自己的表的比较在 Linux 上只报告，另加一条测试在各平台比 `fromShiftJis` 与 `QTextCodec`。Linux 上两者（Qt 自己的表和 ICU）在全部一、二字节序列里有 8607 个解码不同。

### 8.82 第 17f 步：xsheet 的方向和声音列（2026-12-04）

- **方向**（Q17-E (a)）：`toonz/orientationcore.h` 是核心看到的方向，只有尺寸（`PredefinedDimension`、`OrientationCore::dimension`）；`OrientationsCore` 给出两个方向。布局（矩形、线、路径）的 `orientation.cpp` 搬到 toonzqt，`Orientation` 从 `OrientationCore` 派生。应用启动时调 `Orientations::provideToCore()`，核心第一次问方向时才取界面的（那时才按偏好设置里的布局建，与原来同时）；别的程序（tcomposer、测试、无 Qt 构建）用内置表，即缺省布局的数值。列的折叠尺寸和声音波形每像素的值只有界面用，渲染不读，所以输出不变。`test_orientation_core.cpp` 的 `BuiltInIsTheInterfaces` 逐项比对内置表和 toonzqt 的两个方向（主会话的要求）；17a 钉住的三份文件不变。核心里的使用者：`TXsheet` 的列折叠、`TStageObjectTree`、`TXshSoundLevel`（同时去掉 `QList` 的包含）。
- **声音列**（Q17-D (a)）：`TXshSoundColumn` 不再是 QObject，级别表改 `std::vector`。Windows 上播放后 500 毫秒的检查原来是单次 `QTimer`，现在经派发器的新方法 `postAfter`（Qt 实现是派发器上的 `QTimer::singleShot`，缺省同 `post`，即立刻执行）；每次播放让上一次的检查作废（与 `QTimer::start()` 重新计时相同），列析构以后到时的检查不执行。
- **设备格式**：`TSoundOutputDevice::nearestDeviceFormat` 和注入点 `setDeviceFormatService`（没设时原样返回，不抛异常）。原来那段 `QAudioDeviceInfo` 代码一字不改搬进 `toonzlib/txshsoundcolumn_qt.cpp`，带 Qt 的构建在没设服务时照旧问它。**与盘点的说法不同**：没有放进 toonzqt 的 Qt 声音输出后端，因为 tcomposer 不装那个后端，放进去它渲染出的声音格式就变了。17a 的格式测试照旧通过，另加"设了服务就用服务的"一条。行为记成已知问题 93，"渲染按场景格式出"列进给所有者的跟进清单。
- lupdate：方向的标题 "Xsheet"、"Timeline" 从 toonzlib.ts 移到 toonzqt.ts（与 17c 的 "Custom Texture" 相同：运行时照样翻译，但 `update.sh` 会让 toonzlib.ts 里的旧译文成为废条目）。
- **人工验收**：xsheet 竖排、横排各切一次，声音列在两个方向都显示波形，拖动试听有声；Windows 上播放到头后停止。

### 8.83 第 17g 步：编译检查扩大；第 17 步整体（2026-12-04）

- **编译检查**：toonzlib 157 个源文件里，不带 Qt 能编、也不含 GL 的 121 个全部进了无 Qt 的编译检查（第 17 步开始时 6 个；17b 之后 63，17c 83，17d 84，17e 114，17f 115）。另有 11 个不带 Qt 能编但含 GL，等第 17.1 步。还有 25 个编不过：图像和 GL 一侧的 `QImage`、`QPainter`、`QOpenGLFramebufferObject`（`stage`、`stagevisitor`、`toonzscene`、`imagebuilders`、`trasterimageutils`、`plasticdeformerfx`，17.1）；片头板的 `boardsettings.h`（`boardsettings`、`movierenderer`、`outputproperties`、`sceneproperties`，第 18 步）；文字特效的 `textawarebasefx.h`（`scenefx`，18）；脚本（`scriptbinding` 等 11 个、`scriptengine`，第 19 步）；还有两处没排进任何一步：`txshsimplelevel.cpp` 包含的 `tmetaimage.h`（tnzcore，`QString`），`txsheet.cpp` 包含的 `audioscrubplayer.h`（在 xsheet 上拖动试听，直接用 Qt Multimedia 的 `QAudioOutput`；9.11 节的盘点漏了它）。
- 盘点漏掉的两处零散 Qt 顺手去掉，输出不变：`tcolumnfx.cpp` 两个从没人调用的 `traduce()`（用 `QString` 拼调试文字）和它的包含，`imagestyles.cpp` 没用的 `<qstringlist.h>`。两个文件都因 GL 留在检查之外。
- **lupdate**（`-locations none`，改前改后逐库比较）：toonz、tnztools、common 抽出的条目相同；toonzlib 和 toonzqt 之间移动了三条：17c 的 "Custom Texture"（`StyleManager` 搬家）和 17f 的 "Xsheet"、"Timeline"（方向搬家）。上下文不变，运行时照样翻译；但跑 `update.sh` 时，toonzlib.ts 里这三条的旧译文会变成废条目，要手工搬进 toonzqt.ts。
- **第 17 步最后的验证**（17g 之后）：macOS 全量 ctest 851 个通过（含 `cli_tcomposer`）；A/B（第 14e 步的渲染，28 个场景乘 1、8 线程）634 帧里 633 帧相同，不同的 1 帧是已知的 KD-7（`fx_sweep_rand_a` 8 线程的第 1 帧）；无 Qt 构建 311 个通过；iPad 模拟器 222 个通过，演示壳编得出；所有者的真实偏好文件（只读拷贝）在改动前后各读写一遍，两种情形的转储和写出的文件逐字节相同，原文件没动。Linux 虚拟机（清洁剂构建，e2483e2cb）：只有两项不过，`golden_fx_sweep_font_a`（基准要 GitHub 跑机上的字体，虚拟机里一向不过）和 `PsdLayerNames.DecodedAsQtsShiftJis`（Linux 上只该报告差别，前 20 条差别却仍记为失败；2e4b450b3 改掉以后在虚拟机里单跑这一组和方向、声音列的测试，9 个通过）；canvas_gl 在 xvfb 下 35 个通过；无 Qt 构建 311 个通过；钉住的文件在 Linux 上没有一个不同。
- **Linux 虚拟机查出的**：17b、17c 之后两批 Qt 头间接带来的 `<cstring>` 和只在断言里用到的 `.count()`；17d 中心线矢量化的泄漏（已知问题 92）；17e 之后 psd 图层名的解码（8.81 节）；17f 之后测试里静态常量被按引用使用（macOS 的链接器放过了，Linux 链接不过）。各自单独提交。
- **与盘点和决定的说法不同的地方**：① 17c 矢量化的进度没有经派发器，保留一次 Qt 排队（8.79 节的理由：经派发器要排两次，进度可能落到帧完成之后）；② 17c `StyleManager` 整个搬到 toonzqt；③ 17d 的锁：持写锁的线程再加读锁算多一层写锁（Qt 5 会卡死，没有代码这样用）；④ 17f 设备格式的 Qt 实现放在 toonzlib 的 `txshsoundcolumn_qt.cpp`，不在 toonzqt 的声音输出后端（tcomposer 不装后端，放进去它的声音就变了）；⑤ 17c 加载关卡的警告没有了消息框的标题（主会话不接受，17h 恢复，8.84 节）。
- **给所有者的跟进**：① Q17-D (b)：渲染不看设备、按场景格式出声音（已知问题 93；会改 macOS、Linux 上影片的声音）；② Q4：无 Qt 构建的标准位置缺省只有文档和桌面，iPad 壳要装自己的；③ 翻译：上面 lupdate 的三条；④ 已知问题 91（`TColorUtils::buildPalette` 读到栅格之前；修了会改变轮廓矢量化的结果）。
- **还要定放在哪一步的**：`audioscrubplayer.h`（拖动试听）和 `tmetaimage.h` 的 `QString`。主会话定在第 17 步里加做 17h（8.84 节）。

### 8.84 第 17h 步：标题、拖帧试听、`tmetaimage.h`（2026-12-04）

主会话看了 17g 的报告以后定的（2026-12-04，所有者委托主会话拍板）：盘点漏掉的两处 Qt 不拖到 GL 那一步，在本分支加做 17h；加载关卡警告的消息框标题是外观变化，恢复成与步前逐字相同。

- **消息框的标题**：`TMessage` 加 `title`（原来自己有消息框的那几条带上那个框的标题，不翻译，与原来相同）。`TXshSimpleLevel` 的两条警告由两个静态函数造出（`partialLoadWarning`、`tooManySamplesWarning`），17a 的文字测试钉住标题和文字（两份期望文件各加四行）。应用里 toonzqt 的 `installCoreFeedbackSinks()` 装在消息接收方前面：带标题的消息照原样 `QMessageBox::warning(nullptr, 标题, 文字)`，其余照旧交给 `TMsgCore`。没有界面接收方的程序（tcomposer、tcleanupper）照 17c 打到标准错误；步前它们也建 `QApplication`，会弹同样的框（发布说明里写了）。没加"真去读一个缺帧的 pli"的测试：`pli_io.cpp` 在报"缺帧"之前先断言帧数相等，调试构建（虚拟机）会停在断言上；这条在人工验收第 23 条。
- **拖帧试听**（照 Q17-D）：`tsound.h` 加 `TSoundScrubPlayer`（播一段、停），`TSoundOutputDevice` 加一个试听播放器的注入点（没设时没有播放器，拖帧不出声）。原来的 `audioscrubplayer.h` 除了基类以外原样搬进 `toonzlib/audioscrubplayer_qt.cpp`，带 Qt 的构建没设注入点时用它，桌面行为不变。`test_scrub_player.cpp` 用假的播放器验证每次拖帧播的是那一帧的样本、后一次先停前一次；Qt 的播放器听感在人工验收第 31 条。`txsheet.cpp` 里别的 Qt 随之去掉（列的默认名照 `QString::toInt` 读数字，两个 `QList`、一个 `QVector`，帧号字母）。
- **`tmetaimage.h`**：`TMetaObjectType::getLocalName()` 返回 `std::wstring`（虚函数，不能照第 4 步把 Qt 版放进 `_qt.cpp`）；tnztools 的辅助线类型在覆盖处转换，编辑辅助线工具的下拉框文字不变。`txshsimplelevel.cpp` 去掉 `<QtCore>`、没用的 `tvectorgl.h`，帧号字母改用 `getLetterW()`。
- **锁**：主会话要求写明"没有代码在持写锁时再加读锁"是怎么查的：写进了 `tthreadmessage.h` 的头注释和 `test_treadwritelock.cpp`（锁只有 `ImageManager` 用；逐个看了它持写锁的 9 个函数里调到的东西）。
- **编译检查**：`txsheet.cpp`、`txshsimplelevel.cpp` 进了无 Qt 编译检查，123 个。
- **虚拟机查出的泄漏（已知问题 94，单独提交，输出不变）**：`TXsheet::makeSound()` 混音抛异常时（没有声卡，声音列问设备就抛 `NoDevice`）调用方交给它的设置对象没人删，每拖一帧泄漏一次（上游就有）。改成由智能指针接管。拖帧测试另设一个设备格式服务，在没有声卡的机器上也照样跑；再加一条让混音抛异常的测试，什么都不播、不泄漏。
- **验证**：macOS 全量 ctest 854 个通过（8ac0521a4 之后；17h 第二部分之后的全套：853 个通过，A/B 634 帧里 633 帧相同、不同的 1 帧是 KD-7，无 Qt 312 个通过，iPad 模拟器 223 个通过、演示壳编得出，真实偏好文件的拷贝改前改后逐字节相同、原文件没动）；Linux 虚拟机：a375b4559 的全量只有 `golden_fx_sweep_font_a`（一向）和拖帧测试不过（上一条），修好后在虚拟机里带 LeakSanitizer 单跑拖帧、声音列、文字、xsheet、方向的 19 个测试全部通过；canvas_gl 35 个、无 Qt 312 个通过。

### 8.85 第 17.1a 步：钉住 OpenGL 画出的东西（2026-12-04）

- 新测试程序 `nexttoonz_toonzlib_gl_tests`（`tests/toonzlib_gl`）：toonzlib 测试的环境，换成 `QGuiApplication` 以便建 OpenGL 上下文（`toonzlib_test_main.cpp` 里 `NEXTTOONZ_TOONZLIB_GL_TESTS`）。关掉 CPU 光栅化器以后钉住每条 OpenGL 路径画出的像素的哈希：`renderFrame` 的整帧退路（7 个场景各两帧）、只有 OpenGL 的 placedRect 渲染（在当前上下文上）、工具加的墨水笔画（普通、选择性、填充）和全彩笔画（抗锯齿开、关）。不同机器的 OpenGL 画得不同，所以按平台各存一份（`.macos.txt`、虚拟机写的 `.linux.txt`）。标签 `canvas_gl`，与 `tests/canvas_gl` 一样只在有窗口系统的地方跑：CI 没有，所以不进 Sanitizers job 和 `tools/vm/env.sh` 的目标列表，虚拟机的步骤脚本在 xvfb 下跑。
- 强制 OpenGL 的 A/B 基线：tcomposer 加 `NEXTTOONZ_VECTOR_RASTERIZER=gl`，单线程（8 线程本来就不稳定，8.6 节），317 帧，用步前的构建连渲两遍逐字节相同。默认 A/B 的基线也在当天用步前的快照重渲（第 14e 步那份里的字体场景随本机字体状态漂了）。
- 虚拟机里 `plastic_basic` 的 placedRect 渲染停在 `ImageRasterizer::build` 的 OpenGL 退路的调试断言上（Mesa 留下一个 OpenGL 错误，已知问题 95），Linux 那组不含这个场景；macOS 钉住它。

### 8.86 第 17.1b 步：头文件里的 OpenGL（2026-12-04）

- `stage.h`、`stageplayer.h`、`stagevisitor.h` 不再包含 `tgl.h`（`stage.h` 被五十多个文件包含，本来就用不着）。`Stage::OpenGlPainter` 移到 `toonz/openglpainter.h`，`ImagePainter::paintImage` 移到 `toonz/imagepaintergl.h`。原来经这几个头间接拿到 `tgl.h` 的 10 个文件自己包含它。
- 删掉 `stagevisitor.cpp` 里没人调用的三个 Qt 函数和 `stage.cpp`、`stage2.cpp`、`cleanuppalette.cpp` 没用的 OpenGL、Qt 包含。`stage.cpp` 原来经这些包含拿到 `Qt::Key_F1` 到 `F3`（shift-trace 的幽灵切换键）：盘点漏了；`OnionSkinMask` 加了同值的常量，界面一侧用 `static_assert` 保证它们等于 Qt 的。

### 8.87 第 17.1c 步：新库 `toonzglview`（2026-12-04）

- 在 toonzlib 上面新建 `toonzglview`（链接 toonzlib 和 `tnzglview`，toonzlib 不链接它），应用包带上它，tnztools 链接它。
- 先搬核心里没人用的：`ImagePainter` 的画法（flipbook、图像查看器；设置类的定义留在 toonzlib 的 `imagepaintersettings.cpp`）；`StrokeGenerator` 的三个画法改成自由函数（`toonz/strokegeneratorgl.h`），经友元类原样搬过去，工具里的调用改成 `drawAllFragments(m_track)` 这样：实际是 9 个文件 11 处（盘点写的 14 处是估计）。
- 与 9.12 节的顺序不同：`OpenGlPainter`、`GLRasterPainter`、Plastic 贴图存储没有在 17.1c 搬。新库在 toonzlib 上面，可以用 toonzlib 的东西，反过来不行；当时核心的 `RasterPainter` 还在用它们，所以随 17.1d 一起搬。

### 8.88 第 17.1d 步：`RasterPainter` 的 OpenGL、场景渲染、Plastic 退路（2026-12-04）

- **后端**（Q17.1-B）：`Stage::RasterPainterGl`（`stagevisitor.h`）是 `RasterPainter` 用 OpenGL 做的事：模板遮罩、`glDrawPixels` 的冲刷、边框、颜色通道遮罩、矢量图（含遮罩、引导线）、网格、Plastic 变形，以及"这个线程能不能画 Plastic"（Q17.1-F：Qt 实现就是原来那句 `qGuiApp` 的比较）。`toonzglview` 用原来的代码实现（`stagevisitorgl.cpp`），`ToonzGlView::install()` 装上。`OpenGlPainter`、`GLRasterPainter`、纹理管理和 `textureutils` 整个搬到 `toonzglview`；`Player::texture()` 改成那边的 `texture_utils::getTextureData(player)`。
- **没装后端时**：`RasterPainter` 只能画到 `setTarget()` 给的栅格上；什么都没有时什么都不画，`hasTargetFailed()` 为真（不会调用空的后端）。画不了的东西都经 `cannotDraw()`：平常照旧放弃（调用方随后改用 OpenGL）；`setDrawWhatItCan(true)` 时略过它、接着画，`missing()` 记下原因（Q17.1-C）。
- **场景渲染**：`ToonzScene::renderFrame()` 的整帧 OpenGL 改成 `toonzglview` 注册的 `GlFrameRenderer`；没有时用 CPU 能画多少画多少，`WithoutOpenGl::report()` 每种原因说一次。只有 OpenGL 的 placedRect 渲染整个搬成 `ToonzGlView::renderFrame()`（Q17.1-D；meshify 和 Plastic 贴图调用）。`PlasticDeformerFx` 的 OpenGL 退路同样注册；没有时清空 tile，每次渲染说一次。
- **贴图作废**（Q17.1-E）：原来 toonzlib 直接调 `texture_utils` 的 7 处（xsheet 析构、xsheet Handle 换 xsheet、关卡的 5 处）改成 `ImageChanges` 的通知（`toonz/imagechanges.h`），在调用的线程上、当时同步发出；`toonzglview` 的贴图存储订阅它，在同一线程上作废，时机与原来相同。`test_image_changes.cpp` 钉住这 7 处和线程。
- **安装**：`ToonzGlView::install()` 在应用、tcomposer、tcleanup、tconverter、toonzpreview、夹具生成器和 OpenGL 钉子测试里，紧跟 `TGLView::install()`。toonzlib 的测试程序故意不装：`test_without_opengl.cpp` 在那里检查上面"没装时"的行为（主会话要在无 Qt 构建里跑，那要等 toonzlib 链接进无 Qt 构建，第 18 步末尾）。
- 发现的遗留：`toonzscene.cpp` 有 8 处 `QString`（内容历史、版本号字符串、关卡名），原来经 `<QImage>` 拿到，盘点没看到；现在明写 `#include <QString>`，仍在编译检查之外。

### 8.89 第 17.1e 步：矢量栅格化的退路、两个样式的 OpenGL（2026-12-04）

- `VectorRasterizerGl`（`toonz/vectorrasterizergl.h`）：`ToonzImageUtils` 的笔画和区域、`TRasterImageUtils` 的整笔和区域、`TLevelColumnFx` 的帧、`ImageRasterizer` 的帧，这 7 处离线 OpenGL 原样搬进 `toonzglview` 注册。**与 9.12 节不同**：没有走 tnzcore 的离线上下文工厂，那个只画整张矢量图，这几处画单笔、区域、笔画属性，各有自己的 OpenGL 状态（alpha 测试、属性栈、保留的上下文、FBO）。没有 OpenGL 时：工具的笔画不加（空矩形），矢量关卡的帧留空，栅格化给一张空图放在原位，每次渲染每种原因说一次。
- `TTextureStyle` 的 `drawStroke`、`drawRegion` 改成 tnzcore 接缝的具名画法（`toonzglview/stylesgl.cpp`），`MyPaintBrushStrokeProp::draw` 用接缝的变换和像素尺寸钩子，与第 8b 步 tnzcore 的样式、属性做法相同。脚本的栅格化器用 tnzcore 的离线上下文代替 `TOfflineGL`（9.12 节原留给第 19 步，顺手做掉：只换了上下文的来源）。此后 toonzlib 一个 OpenGL 函数都不调。
- **强制 OpenGL 的 A/B 抓到的**：`TLevelColumnFx` 的上下文换成更大的时，原来先删旧的再建新的；搬过去时一度先建新的再删旧的，结果各场景第二帧起都不同（43 帧）。改回原来的次序后全同。
- 还有：`ImageLoader` 比较异常消息原来经 `QString`，改成直接比宽字符串（同一个比较）；17.1d 的无 OpenGL 测试的夹具名与命名空间同名，Linux 的编译器报歧义，改名。

### 8.90 第 17.1f 步：toonzlib 不再链接 OpenGL；第 17.1 步整体（2026-12-04）

- toonzlib 的 CMake 去掉 `tnzglview`、OpenGL、GLU、GLEW；剩下几个没用的 GL 包含删掉。新脚本 `ci-scripts/check_toonzlib_links.sh` 检查 toonzlib 不链接 `tnzglview`、`toonzglview`、OpenGL、GLU、GLEW，macOS 和 Linux 的 CI 在构建后跑它（Q17-B 的要求）；对步前的库它确实报错。
- 无 Qt 编译检查：toonzlib 157 个源文件里 138 个（第 17 步末 123 个）。剩下 19 个：脚本 12 个（第 19 步）；经 `boardsettings.h` 的 4 个（`boardsettings`、`movierenderer`、`outputproperties`、`sceneproperties`，片头板写字，第 18 步）；`scenefx`（stdfx 的 `textawarebasefx.h`，18）；`trasterimageutils`（往渲染图上写帧号，18）；`toonzscene`（上面 8.88 节的 8 处 `QString`）。检查里的 138 个，依赖记录里没有一个包含 OpenGL 的头。
- **待办（主会话 2026-12-04）**：`test_without_opengl.cpp`（Q17.1-B，没装 OpenGL 后端时 `RasterPainter` 的行为）暂在 toonzlib 的测试程序里跑；toonzlib 链接进无 Qt 构建以后（第 18 步末尾），把它搬进无 Qt 构建的测试。
- **第 17.1 步最后的验证**：macOS 全量 ctest 863 个通过（含 OpenGL 钉子测试）；默认 A/B 634 帧里只有 KD-7 那 1 帧不同；强制 OpenGL 的 A/B 317 帧全同（每个子步都跑了这两组）；无 Qt 构建 312 个通过；iPad 模拟器 223 个通过，演示壳编得出；所有者的真实偏好文件拷贝改前改后逐字节相同，原文件没动。Linux 虚拟机（c4c96e153）：只有 `golden_fx_sweep_font_a` 不过（一向如此），canvas_gl 和 OpenGL 钉子在 xvfb 下 38 个通过，无 Qt 312 个通过，Linux 的钉子没有变。依赖检查在 Linux 上一开始误报：`ldd` 把 Qt 的库带进来的 libGL 也列出来；改成只看库自己的 NEEDED（`readelf -d`），通过。
- **把 toonzlib 提前链接进无 Qt 构建和 iPad 的估计**（Q17.1-G，只估不做）：要做的是 ① `toonzscene.cpp` 的 8 处 `QString`（约半天）；② `boardsettings.h` 的数据部分去 Qt、画法挂到空的文字服务上，`sceneproperties`、`outputproperties`、`movierenderer` 才编得过（1 到 2 天，与第 18 步重叠，第 18 步还得回头接真的文字服务）；③ `scenefx` 的音符文字（改 stdfx 的 `textawarebasefx.h`，约半天）；④ `trasterimageutils` 的帧号挂空（约半天）；⑤ 无 Qt 构建里排除脚本的源文件、让 toonzlib 真的链接（缺符号、第三方库：libmypaint、json-c，约 1 天）；⑥ iPad：`ios_core.sh` 加 toonzlib 的源文件和依赖，libmypaint 和 json-c 仓库里只有 Windows 的构建脚本，要么取源码（要所有者同意下载），要么 iPad 先不带 MyPaint 样式（1 到 3 天，未知最多）；⑦ 演示壳读场景：`ToonzScene::load` 要 stuff 目录、项目管理器在 iPad 上的布局（1 到 2 天）。合计约 5 到 9 个工作日；会牵出的：第 18 步的一部分要先做一遍空的再做真的，以及 MyPaint 在 iPad 上的去留（产品范围，归所有者）。

### 8.91 第 18a 步：钉住往图里写的字（2026-12-04）

- 新测试程序 `nexttoonz_toonzlib_text_tests`（`tests/toonzlib_text`）：toonzlib 测试的环境，换成 `QGuiApplication`（要字体），默认用 Qt 的 offscreen 平台，所以不要窗口系统，CI 照跑；进了 Sanitizers job 和 `tools/vm/env.sh` 的目标列表。
- **字形随机器变的问题怎么解决**（主会话的要求）：不钉带字的像素哈希。每张图在同一个进程里画两遍：一遍是被测的代码，一遍是测试文件里原样留着的步前 Qt 代码（片头板 `refBoardRaster`、帧号 `refSceneNumbering`、`refGlobalNumbering`），同样的输入，两边必须逐字节相同；这在哪台机器、哪天都成立。片头板里不含字的部分（图片项按整像素、白底）另钉一个哈希：`data/board/withouttext.txt`，macOS 和 Linux 上相同，不分平台。片头板存进场景文件的字节（含非 ASCII 的名字、正文、后缀、字体族名）钉在 `saved.txt`，读回再存钉在 `savedagain.txt`（后缀和字体族名经 `TIStream` 的 QString 读法读回时非 ASCII 字节会变，见 `tstream_qt.cpp`，照原样钉住）。`toonzscene.cpp` 里 8 处 `QString` 的行为（关卡名去场景号、版本号、帧数、内容历史分行）另由 `test_toonzscene_strings.cpp` 对照 QString 的复制品钉住。
- **Linux 上发现的**：Qt 的 FreeType 字体引擎第一次在某个字号画某个字形时与之后画的略有不同（字形缓存），所以先画的被测代码和后画的参考在 Linux 的一个尺寸上差了几个像素。测试改成参考先画一遍再比（两边都是第二次以后的画），之后 Linux 上全同。这是 Qt 原有的行为：同一进程里第一张片头板或帧号可能与之后的略有不同（记在已知问题文档"值得知道但不算 bug 的行为"里）。另外 Qt 5 的 offscreen 平台退出时不释放它的屏幕对象，LeakSanitizer 报出来，作为 Qt 自己的泄漏加进 `lsan.supp`。

### 8.92 第 18b 步：tnzcore 的文字服务（2026-12-04）

- `TTextService`（`include/ttextservice.h`，Q18-A、Q18-B 取 (a)）：核心向界面工具包要的写字能力，一个调用对应原来的一个 Qt 调用：`Font`（字体族、是否指定字体族、像素大小、粗、斜）、`Rect`（double 的矩形）、`Painter`（`setFont`、`setPen`、`setNoPen`、`setBrush`、`flipVertically`、`drawRect`、`fillRect`、两种 `drawText`、`drawImage`、`fontHeight`、`horizontalAdvance`）、`Service`（缺省字体族、`boundingRect`、`readImage`（Q18-C：Qt 的图像读取器）、`paintOn` 栅格、`formatDate`）。整套现在就定下来（Q18-B），stdfx 的文字特效第 19b 步再接；`TFont` 仍只在带 Qt 的构建里。
- 注册处 `ttextservice.cpp` 不带 Qt，进了 `TNZCORE_NOQT_SOURCES`；带 Qt 的构建内建 Qt 的实现（`ttextservice_qt.cpp`），不用安装，做法同标准位置服务。没有 Qt 时没有内建的，程序自己设。
- 测试：注册处在两种构建里（核心测试）；Qt 的服务对照 Qt 本身（`tests/toonzlib_text/test_text_service.cpp`：外接矩形、画笔的每个调用画出的字节、图片读取、缺省字体族）；日期（Q18-D）用固定的区域设置和时间：2026-12-04 中午 UTC 在 `en_US`、`de_DE` 下的长格式日期钉成字符串（UTC−11 到 UTC+11 的时区里日期相同），带时间的和系统区域设置的对照 `QLocale`。

### 8.93 第 18c 步：片头板、帧号经文字服务；toonzlib 最后的 QString（2026-12-04）

- **片头板的数据用标准类型**（Q18-E）：名字、正文、后缀用 `std::wstring`，区域用 `TTextService::Rect`，颜色用 `TPixel32`，字体用 `TTextService::Font`（没有指定字体族时就是 `QFont()` 原样，含它的字体族）。各项按 QList 原来的样子各自分配（设置弹窗拿着某一项的指针，增删其它项时它不能动）。存进场景文件的字节不变（18a 的钉子），读回时照原样保留 `TIStream` 的 QString 读法对非 ASCII 后缀和字体族名做的事。设置弹窗经几个转换函数机械地改（`boardsettingspopup.cpp`），预览图由新的栅格翻回 QImage，像素与原来相同。
- **画法**：片头板和两种帧号都经 `TTextService`，调用和次序与原来的 QPainter 一一对应；18a 的测试对照步前的 Qt 代码逐字节相同。帧号只画在 32 位栅格上：原来在 8 位（Indexed8 的 QImage）和 64 位栅格上 QPainter 本来就画不上，照旧。
- **日期**（Q18-D）：经服务按系统区域设置格式化，桌面行为不变；测试换一个服务注入固定的区域设置和时间，片头板与用同样区域设置和时间的 Qt 代码逐字节相同，并检查问的是"现在"、系统区域设置。
- **没有文字服务时**（Q18-A）：片头板和帧号都不画，像素原样；`MovieRenderer` 不出片头板帧（影片里也不留空位，帧号不后移），每次渲染每种原因 `reportWarning` 一次（`toonz/withouttext.h`）。带 Qt 的构建里用 `TTextService::none()` 模拟没有服务来测：toonzlib_text 测片头板、帧号；线程测试里跑一次带片头板的 `MovieRenderer`，检查没有片头板文件、只警告一次。没有服务时存片头板，没有指定字体族的项写成空的字体族名（桌面读回是 `setFamily("")`）：只发生在没有 Qt 的程序里，记为已知问题 96。
- **toonzlib 剩下的 QString**：stdfx 的 `TextAwareBaseFx` 的音符文字改成 `std::wstring`；`toonzscene.cpp` 的 8 处改掉，关卡名去场景号按 UTF-16 码元数（新的 `toUtf16AsQString`、`fromUtf16AsQString`，对照 QString 测过），内容历史分行、版本号、帧数、异常消息比较都与原来相同；`movierenderer.cpp` 的预览缓存名保持 `QString::number(double)` 的 C 区域设置 `%g`（`QCoreApplication` 在 Unix 上会把进程的区域设置改成环境的）；`tlogger.cpp` 的时间戳用 `<chrono>` 取本地时间，格式不变。
- 无 Qt 编译检查加进 `boardsettings`、`movierenderer`、`outputproperties`、`scenefx`、`toonzscene`、`trasterimageutils`、`withouttext`（145 个）；`sceneproperties` 还经 `tscanner.h` 碰到 Qt，留给 18d。

### 8.94 第 18d 步：toonzlib 链接进无 Qt 构建；MyPaint 的设置表（2026-12-04）

- **toonzlib 成了无 Qt 构建的库**：编译检查的列表改名为 `TOONZLIB_NOQT_SOURCES`，加上 `sceneproperties.cpp`，146 个源文件，toonzlib 除脚本（12 个，第 19 步）和 7 个 `*_qt.cpp` 以外全部。链接 tnzcore、tnzbase、tnzext、画布库，桌面上还有 libmypaint；不链接 Qt。`noqt_test.sh` 的三道库检查（不链接 Qt、不起进程、一个类只在一个库里）现在也查 toonzlib。
- 为此做的：tnzcore 把一直不用 Qt 的源文件加进 `TNZCORE_NOQT_SOURCES`（`trop/` 的十几个栅格运算、`tsop`、日志、插件管理、`TMetaImage`、`tvariant`、流异常、`tpersistset`、`cpuextensions`）；`uncpath.cpp` 在 Windows 上经 tconvert 的 AsQString 函数代替 QString（输出不变）；tnzbase 的扫描参数和纸张格式（场景属性里存着）原样从 `tscanner.cpp` 搬到不带 Qt 的 `tscannerparameters.cpp`，扫描仪名字改存 `std::wstring`，对外仍以 QString 读写。整个链接只缺这些，没有别的。
- **MyPaint**（Q18-F，暂定 (b)，所有者可改）：有 libmypaint 的地方照旧用它；没有的（从 18e 起的 iPad）用 `mypainttable.h`：设置和输入的表（键名、未翻译的名字和说明、最小、缺省、最大值）由 `tools/mypaint/gen_mypaint_table.sh` 用本机装的 libmypaint 一次生成、提交（`mypaint_table.inc`、`mypaint_table_enums.h`；这次是 libmypaint 1.6.1，Homebrew 的；不下载任何东西）。这种笔刷读不了 `.myb`：笔刷文件在却读不了时，样式把调色板给的基值原样留着（不和笔刷自己的值比），所以读进再存出的调色板字节相同。桌面测试 `MyPaintTable.*` 把提交的表与链接的 libmypaint 逐项比对；Linux 虚拟机（Ubuntu 的 libmypaint）也通过。以后改成 (a)（编 libmypaint 源码）只要去掉 `NEXTTOONZ_MYPAINT_TABLE`，别的不用动。
  - **2026-12-26 起读得了 `.myb`**：`mypaintbrushfile.h` 自己读这种文件（一个 JSON 读取函数，不带 Qt，也不要 json-c），上面说的“原样留着”不再需要，iPad 上读进、存出调色板与桌面一致：与笔刷自己的值差不到 0.01 的基值不存。测试 `MyPaintFile.*` 把库里的 271 支笔刷逐项（每个基值、每个输入曲线的每个点）与 libmypaint 读出的比，再从每支笔刷里抽掉一段比。两处要照它来的：`028_splatter.myb` 多一个逗号，json-c 收，所以也收；`014_impasto.myb` 用了 libmypaint 不认识的输入 `surfacemap_x`，它从那里起丢掉同一设置余下的输入。
  - **2026-12-26 改成了只编 libmypaint、不要 json-c 的办法**（所有者批准下载 1.6.1 的源码包）：设置表、生成它的脚本和 `NEXTTOONZ_MYPAINT_TABLE` 都删了，iPad 上全彩画笔画得出来。做法见 [nexttoonz_native_shell_tools.md](nexttoonz_native_shell_tools.md) 6.7 节。
- **测试**：新测试程序 `nexttoonz_toonzlib_noqt_tests`（`tests/toonzlib_noqt`，只在无 Qt 构建里）：不带 Qt 的 main（`std::filesystem` 准备 stuff），跑 toonzlib 测试里不用 Qt、也不用 stdfx 和 OpenGL 的 14 个文件，含 Q17.1-B 的 `test_without_opengl.cpp`（8.90 节的待办做完），外加没有文字服务时的两条；82 个。它们在带 Qt 的构建里照旧在 `nexttoonz_toonzlib_tests` 里跑。这个程序只能在无 Qt 构建里编，所以不进 Sanitizers job 和 `NT_TARGETS`（两者都是带 Qt 的构建）；macOS 的无 Qt CI job 和虚拟机步骤脚本的无 Qt 部分跑它。

### 8.95 第 18e 步：iPad 编 toonzlib；TEnv 的 iOS 分支；演示壳的位置（2026-12-04）

- `ios_core.sh` 读 `TOONZLIB_NOQT_SOURCES`，用 MyPaint 的表（`NEXTTOONZ_MYPAINT_TABLE`）把 toonzlib 编进 iPad 的程序；链接时什么都不缺。toonzlib 的样式进了程序，`vec_styles.pli` 在 iPad 上读得出了（之前按 8d 的约定是拒读），并且画出来与桌面的校验值相同；为此核心测试在 iPad 上像带 Qt 的 toonzlib 测试那样设好库目录和标准图像格式（格式只注册一次，`core_test_formats.h`）。
- **TEnv 的 iOS 分支**（Q18-I）：iOS 也用 `MACOSX` 编，只在 iOS 应用包不同的地方分开（iOS 的包是平的：`<名字>.app/<可执行文件>`）：程序名是包的名字（可执行文件往上一层）；`SystemVar.ini` 先找当前目录下的 `<名字>.app/SystemVar.ini`，没有就用包里的。`test_tenv_paths.cpp` 先对步前的代码钉住 macOS 的查找结果（程序名往上三层，`<名字>.app/Contents/Resources/SystemVar.ini`，经键值存储的工厂看它打开哪个文件），再加分支，macOS 的结果不变；iOS 的那一半在模拟器里跑。
- **演示壳**（Q18-H，这是演示壳的安排，不是 iPad 产品的设置放在哪里的决定，Q4 的跟进仍归所有者）：标准位置用应用自己的 Documents、Library/Caches、Library/Application Support（没有桌面）；一个最小的 stuff（配置文件、项目文件夹名、缺省设置，不带界面的 qss、翻译、图标、房间，也不带库）放在包里，第一次启动拷到 Application Support，设为 TEnv 的 stuff 目录。

### 8.96 第 18f 步：演示壳的"Scene"；第 18 步整体（2026-12-04）

- **演示壳的第四个分段 "Scene"**（Q18-G）：下面出现参考工程的三个基本场景 `vector_basic`、`raster_png_basic`、`toonz_raster_basic`，由 toonzlib 读入（场景随所在的项目一起放进包：项目文件、`scenes.xml`、三个场景和它们用的关卡），用 `ToonzScene::renderFrame` 在相机台上画（桌面的场景图标、打印用的就是它），按屏幕上的大小和缩放重画；滑杆选帧、Play 播放；信息行显示场景名、帧号、画面尺寸、耗时。`demo_core.h` 加了 `nt_demo_scene_*`；读不了时说出原因。
- **与桌面的像素比对**：`tools/ios/compare_camstand.sh` 让桌面（带 Qt 的 toonzlib 测试，和不带 Qt 的）画三个场景各三帧（0、中间、最后）的相机台，640×360、白底，演示壳以 `--dump-camstand` 在 iPad 模拟器里画同样的九张，逐字节比：**九张都与带 Qt 的桌面逐字节相同，不带 Qt 的桌面也一样**。这里桌面用的是 CPU 光栅化器（`TVectorRasterizer` 选中），与 iPad 同一条路；桌面应用的场景图标在 CPU 画不了时会改用 OpenGL，这三个场景用不到。
- **第 18 步整体**：toonzlib 不再用 Qt 写字、不再有 `QString`，整个（除脚本和 `*_qt.cpp`）链接进无 Qt 构建和 iPad；片头板和帧号经文字服务，桌面画出的与改动前逐字节相同；MyPaint 在 iPad 上暂按 (b)。toonzlib 测试里不用 Qt 的 82 个在无 Qt 构建里跑；iPad 模拟器 227 个（含 toonzlib 的样式和 TEnv 的 iOS 分支）。
- **第 18 步最后的验证**：见报告和下面的数字：macOS 全量 ctest、默认 A/B（只有 KD-7 的 1 帧不同）、强制 OpenGL 的 A/B（317 帧全同）、无 Qt 构建、iPad 模拟器、演示壳、Linux 虚拟机、所有者真实偏好文件的拷贝，每个子步都跑了。

### 8.97 第 19a、19b 步：脚本绑定移到 `toonzscript`（2026-12-04）

- **先钉住**：新测试程序 `nexttoonz_script_tests` 在参考工程上跑脚本：场景、关卡和图像、文件、图像处理、矢量转全彩、出错的情形，和一个照应用的做法从头跑到尾的 `.toonzscript` 文件；打印的文字和生成图片的像素都钉住（`tests/script/data/`）。
- **新库 `toonzscript`**（Q19-A）：在 toonzlib 上面、toonzqt 下面，toonzlib 不再链接 QtScript。**文件没有搬**：捷克、挪威、俄语的 `toonzlib.ts` 记着每条文字所在的文件（`../../toonzlib/scriptbinding*.cpp`），搬走以后 lupdate 会改写这些路径，所以源文件留在 `toonzlib/`，由 `toonzscript/CMakeLists.txt` 去编，toonzlib 的翻译源列表照旧列着它们。实际跑过 lupdate 验证：各语言的 `toonzlib.ts` 改前改后产出逐字节相同。
- **顺手修的**：`ScriptEngine` 从来不删它的 `QScriptEngine`（已知问题 98）；脚本的 `Renderer` 从 2016 年起一调用就卡死（已知问题 97，2026-12-04 决定修）；它能跑以后又查出图像缓存的一个真缺陷（已知问题 99，macOS 和 Linux）和两处泄漏（已知问题 100）。
- 矢量转全彩（`Rasterizer`）在脚本线程上建 OpenGL 上下文，Qt 的 offscreen 平台做不到，这一条在 Linux 上跳过。

### 8.98 第 19c 步：钉住特效（2026-12-04）

- `nexttoonz_fx_tests`：19d、19e 要动的 17 个特效各自单独渲两帧，按平台钉住哈希（`tests/fx/data/fx/pins.<平台>.txt`；macOS 和 Linux 有 3 个值不同）；两个文字特效照第 18a 步，与测试里留的步前 Qt 代码在同一进程里各画一遍，逐字节相同（63 种参数，32 位和 64 位）。
- A/B 补了 `fx_sweep_gpu_a`。`fx_sweep_gpuin_a` 在 macOS 上会让 tcomposer 崩溃（`known_differences.yaml` 里早有记录），仍跳过。
- 在 19f 又补了一组（8.101 节）：参考场景里的辉光用的都是输入的光圈图片，从来没画过光圈。

### 8.99 第 19d 步：stdfx 的 Qt 值类型（2026-12-04）

- **`stdfx/qtlike.h`**（stdfx 私有）：`QVector2D`、`QVector3D`（`float` 运算，`length()`、`normalized()` 走 `double`）、`QTransform`（记着变换的种类，种类决定乘、映射、求逆用哪个公式）、`QMatrix`、`QMatrix4x4`、`QPolygonF::containsPoint`、`QPointF`（模糊比较）、`QPoint`、`QRect`（右下在内）、`QSize`，只有特效用到的那些运算。`tests/fx/test_qtlike.cpp` 逐项与所链接的 Qt 5.15 比，随机和特殊输入各两万轮，逐位相同。
- 容器换成标准库。**一处次序从随机变成固定**：散景的深度分段原来是 `QSet<int>`，遍历次序跟着 Qt 的哈希种子，每个进程随机，次序决定两个分段一样近时选谁；现在按升序，是原来可能出现的次序之一。钉子和 A/B 都没有变。

### 8.100 第 19e 步：GPU 特效移出 stdfx；占位特效（2026-12-04，有改动 2026-12-12）

- **新库 `tnzstdfxgl`**（桌面，Q19-B）：ShaderFx 一族、流动画笔，和没有调用者的 `pins.cpp`（留给所有者定）。文件没有搬。应用、tcomposer、tconverter、tcleanup 都装（`initStdFxGl()`）；引擎不再自己声明 ShaderFx，`EngineConfig` 多了一个钩子 `installFxs`，在原来的位置调。stdfx 不再链接 Qt 的 OpenGL、GLEW、GLU 和 `tnzglview`。
- **占位特效**（`stdfx/fxplaceholder.h`）：没有这个库的程序装上以后，场景里的 ShaderFx、流动画笔、Bloom、Lazy Brush 读成占位：参数原样留着不解析（`TIStream::getRawContent()`），端口照场景里的名字建、照连，存的时候原样写回（`TOStream::childWithRawContent()`，按所在的层次重新缩进）；渲染时透明，每次渲染每种特效说一次。桌面程序不装，读不了的特效照旧报错。
- **"存回逐字节相同"怎样验的**：同一个程序、真的特效，同一场景存两次字节就不一样（演员表、特效图的几个集合按指针顺序写，原有的行为），所以整个文件没法逐字节比。改成两层：四个含 GPU 特效的场景，占位程序存出的与真特效的程序存出的比**规范形式**（每个对象的每个词都比，次序也比，只把那几个集合排序；`tests/toonzlib/scene_canonical.h`）；参数原样写回则在流的层面逐字节测，包括换了层次的情形。
- **粒子的 OpenGL 退路**（Q19-C）经 toonzlib 已有的 `VectorRasterizerGl` 注册；没有时画不出的粒子形状每次渲染说一次。
- 占位特效起初报一个空的范围，真的渲染因此根本不去算它，警告也就从来没有出现过（单元测试直接调了画的函数，没看出来）；19h 在 iPad 上看到以后改成报它输入的范围，并加了整次渲染的测试。

### 8.101 第 19f 步：文字特效和辉光经文字服务（2026-12-12）

- `TTextService` 补上（每个都照搬一个 Qt 调用）：字体的描述字符串（Q19-E (a)，.tnz 里的格式不变）、`QFont(族, 点数)`、粗细、整数的字体度量、两端对齐和自动换行、带宽度的画笔；辉光画光圈用到的抗锯齿、平移、缩放、直线、折线、多边形、矩形。只加实际用到的，不是通用画布（2026-12-04 的决定）。
- 没有服务时（无 Qt 构建、iPad）：Text、Time Code、自己画光圈的 Glare 不出图，每次渲染说一次；光圈从输入端口来的 Glare 不需要服务，照常渲染。
- **验证**：文字特效照 19c；辉光 144 种组合（形状、粗细、对称、大小）与步前的 Qt 代码同进程逐字节相同；另钉住 16 个渲染结果（由步前的代码写出，macOS 和 Linux 相同）；A/B 补 96 帧（48 种组合，1 和 8 线程），与第 17.1 步之前的应用逐字节相同。
- 这一步以后 stdfx 的 192 个源文件不带 Qt 的头都编得过。

### 8.102 第 19g 步：stdfx 进无 Qt 构建（2026-12-12）

- `TNZSTDFX_NOQT_SOURCES`：除 OpenCV 的 Lazy Brush、Bloom 以外的全部（Q19-D 暂定 (b)）；带 Qt 的构建就是它加上这两个。`nexttoonz_fx_noqt_tests` 用同一份钉子：17 个特效不带 Qt 渲出的与带 Qt 的逐字节相同。

### 8.103 第 19h 步：引擎、stdfx 上 iPad；演示壳的 "Fx"（2026-12-12）

- **引擎库进无 Qt 构建**（Q19-F）：它剩下的 OpenGL（矢量关卡转图片的退路）也改经 `VectorRasterizerGl`，不再链接 `tnzglview`。引擎的 88 个测试不带 Qt 也全部通过，包括打开每一个参考场景。
- **iPad 的主线程派发器**（`tgcddispatcher.h`，只在 Apple 上）：任务放在自己的队列里，由 GCD 的主队列逐个执行；在一个任务里面等待时（渲染开始时就会），等待自己取队列里的任务来跑，因为主队列不会嵌套执行。macOS 的核心测试、不带 Qt 的引擎测试和 iPad 模拟器用的是同一份代码。
- `run_ios_noqt.sh` 在核心测试之后再跑特效测试和引擎测试；Intel Mac 上模拟器对的就是 macOS 的钉子。
- **演示壳的第五个分段 "Fx"**：模糊、粒子、每帧一种特效的 `fx_sweep_iwa_a`、GPU 特效，经引擎 API 的像素缓冲渲染；渲染略去了什么另起一行显示 ⚠️。整个壳的核心现在都由引擎设置。
- **与桌面的像素比对**（`tools/ios/compare_fx.sh`）：四个场景全部 40 帧，同场景同帧，桌面（带 Qt）也经引擎 API：**不含 GPU、OpenCV 特效的 30 帧与 iPad 模拟器逐字节相同，不带 Qt 的桌面也一样**；另外 10 帧（`fx_sweep_iwa_a` 第 3 帧 Bloom、第 11 帧 Flow Paint Brush，`shader_fx` 的 8 帧）不同，iPad 上每一帧都说明了少的是哪个特效。

### 8.104 第 19 步整体（2026-12-12）

- 脚本、GPU 特效各自成库；stdfx 和引擎 API 不带 Qt 都能编、能测、能上 iPad。iPad 上现在能打开一个带特效的场景并渲染出与桌面逐字节相同的画面，除非用到它没有的特效。
- 留给第 20 步的 Qt：tnzcore、toonzlib、tnzbase 的 `*_qt.cpp`，引擎在带 Qt 的构建里建的应用对象，`QtRunnable`。
- **iPad 上还与桌面不同的**：ShaderFx、Flow Paint Brush（GPU）；Bloom、Lazy Brush（OpenCV，Q19-D 暂定）；Text、Time Code 特效和自己画光圈的 Glare（没有文字服务）；片头板和帧号（第 18 步）。都是场景照读、存回不变、渲染时略去并警告。
- 验证的数字见第 19 步的报告。
- **`fx_sweep_font_a` 的 A/B 基线重做过（2026-12-12）**：12 月 4 日渲的基线与新代码不同，而步前的旧应用（`local/snapshots/2026-12-04_bd3b6e7a8_step17.1-before`）12 月 12 日重渲的与新代码逐字节相同，所以变的是这台 Mac，不是代码。旧基线留在 `ab/phase2/step11/before171_font_dec04`。
  - 看到的变化：字体和排版没有变，笔画变细了，像是系统的字体平滑（笔画加粗）不再起作用。这是推测，没有验证：验证要改这台机器的系统设置。
  - **触发的原因不知道。** 排除了：系统更新（11 月 14 日以后没有重启过）、Qt 更换（10 月 3 日以后没动）、装了新字体（两个字体文件夹 12 月里没有变化）。这段时间里查到的与字体有关的变化只有一处：苹果可下载字体的目录文件 12 月 9 日刷新过，没有证据说明有关系。
  - 这个场景的字体没有指定字族，用系统缺省字体，8.3 节起就见过隔夜变化；规矩不变："改动前"要当天重渲。

### 8.105 第 20a 步：钩子的测量和清单（2026-12-12）

只加测试，没有改产品代码。

**有没有哪个钩子在 `main()` 之前就被用到。** 只有一个：写进数据的翻译（`translateForData`），共 4 次，都是全局对象里的调色板给第一页取名字（"colors"）：`toonzlib/cleanupparameters.cpp` 的两个 `CleanupParameters`，`toonz/tpanels.cpp` 的两个颜色编辑控制器。那时还没有应用对象，也没有装翻译器，Qt 给的就是源文字，与核心自己的版本相同。所以 20e 改成程序在 `main()` 里安装，这 4 处的结果不变。
- 怎么量的：不启动应用。把应用自己的目标文件（去掉 `main.cpp`）和全部库链成一个 `main` 只打印一行的程序，在 lldb 里给 15 个钩子下断点。只在 macOS 上量过。没有包括帧字母的排序（Linux 上是直接编进去的，不经钩子）和移到回收站。
- 钉子：`DesktopServices.PalettesMadeBeforeMainHaveTheSourceText`。

**程序装了哪些服务。** 现在没有一个桌面程序自己装：带 Qt 的构建里，核心内建的就是 Qt 的。iPad 演示壳装标准目录和派发器两个。`tests/toonzlib/test_desktop_services.cpp` 把"什么都不装时，每个都是 Qt 的"逐项钉住：设置、两种翻译、撤销历史的缺省文字、文字服务、缺省字体、标准目录、打开文档、历史日期、Shift-JIS、关卡格式的正则。20e 之后同一张单子要在程序装过之后仍然成立。派发器、声音、psd 图层名已有各自的测试。

**帧字母在 Linux 上的差别（Q9 要的）。** Qt（ICU）与 C 库的 `wcscoll`，在 C、C.UTF-8、en_US.UTF-8 下**完全相同**：24 万多对同一大小写的字母，861 对混合大小写，325 对带重音的拉丁字母，78 对日文和中文。只有系统没有生成对应的语言环境时才不同（虚拟机上的 ja_JP：混合大小写 861 对里差 276 对，日文 78 对里差 11 对），因为 ICU 自带规则，C 库退回按码点排。测试是 `FrameLettersQt.*`，ctest 里另用 en_US 跑一遍。

**钩子的清单：改用核心自己的版本，输出会不会变**（Q20-C 补充要的）：

| 钩子 | 会不会变 | 20e 怎么做 |
|---|---|---|
| 设置存储 | 会：核心自己的什么都不存 | 服务 |
| 写进数据的翻译、界面文字的翻译 | 会：非英文界面 | 服务 |
| 撤销历史的缺省文字 | 会：非英文界面 | 并进界面文字的翻译，不另开接口 |
| 文字服务、缺省字体 | 会 | 服务 |
| 打开文档、标准目录 | 会 | 服务 |
| 主线程派发器 | 会 | 服务 |
| 声音设备格式、拖动播放 | 会 | 服务 |
| 历史记录的日期 | 会：系统语言不是英文时，月份名不同 | 服务 |
| Shift-JIS 解码、psd 图层名的编码 | macOS 不会；Linux 会（已知问题 85） | 服务 |
| 关卡格式的正则 | 用户写了 PCRE 才有的语法时会 | 服务 |
| 移到回收站 | 会：Linux 上核心自己的不会移 | 服务 |
| 帧字母的排序 | 只在 Linux 缺语言环境时会；Windows 没有测过 | 服务。Q9 (b) 原来接受 Linux 的差别，按 Q20-C 的补充改为不变 |
| `TGLEntries` 没装时的警告 | 不影响输出 | 用核心自己的 |
| `renumberFids` | macOS、Linux 不会；Windows 没有测过 | 20b 已换；Windows 保留 Qt 版 |

### 8.106 第 20b 步：清理（2026-12-12）

- **删掉没有调用者的 Qt 成员**：六个读写类的 `define(QString…)`，`TImageReader::getSupportedFormats(QStringList &)`，`TLevelReader`、`TLevelWriter`、`ParsedPli` 的 `QString` 作者，`buildColorChipPalette` 和轨迹点的 `QList` 版，`TContentHistory::deserialize(QString)`，`getUniqueFile(QString)`，`getLastAccessTime()`，`Preferences` 的四个取值，`TEnumProperty` 的三个。少了 `pli_io_qt.cpp`、`tcolorutils_qt.cpp` 两个文件。只在测试里用到的，测试改用不带 Qt 的成员。
- **盘点里有一处错**：`TFrameId(int, QString, …)` 有人用（tnztools 的 4 处），编译时发现，保留。9.15 节已改。
- **`renumberFids`**：macOS、Linux 用核心自己的版本；Qt 的旧代码留在差分测试里做对照。Windows 仍用 Qt 的，因为那里不编测试，等于没有证明过。
- **tzm 进无 Qt 构建**，原来只在带 Qt 的构建里跑的 tzm 测试，现在无 Qt 构建和 iPad 也跑，字节校验值相同。
- **链接**：sound、colorfx 不再链接 Qt；image 的 CMake 只剩 `Qt5::Core`（psd 图层名的编码，和 Windows 的 avi），不再链接 GLUT、OpenGL。它的 dylib 上还看得到 QtGui、QtWidgets，是经 tnzcore、tnzbase 等间接带来的，自己不用，随后面的子步消失。
- `TFileStatus` 的 `getLastModificationTime`、`getCreationTime` 也只有测试在用，没有删：差分测试靠它们比对新旧实现。
- **验证**（7fc676f81，全程在 11.1 节的写保护下跑）：macOS 全量 ctest 936 个通过；A/B（对 `before171`，1 和 8 线程）644 帧里 643 帧相同，不同的 1 帧是 KD-7（`fx_sweep_rand_a` 8 线程的第 1 帧）；OpenGL 光栅化的 A/B 322 帧全部相同；无 Qt 505 个通过，iPad 模拟器核心 234 个、特效 6 个、引擎 46 个通过（无 Qt 和 iPad 核心比第 19h 步各多 1 个，就是 tzm）。Linux 虚拟机（清洁剂构建）897 个里只有一向失败的 `golden_fx_sweep_font_a`，canvas_gl 38 个、无 Qt 497 个通过。
- **没有验证**：Windows。链接去掉了 Qt、GLUT、OpenGL，本机查不了 Windows 能不能链上（Windows 的 CI 已停用，记在已知问题 103）。

### 8.107 第 20c 步：`tnzqt`，核心类的 Qt 成员（2026-12-12）

- **新库 `tnzqt`**（`toonz/sources/tnzqt/`，在 toonzlib 之上）：核心类里收发 Qt 类型的成员，声明仍在核心的头里，定义搬到这里（Q20-A (b)）。头和调用方都没有改。链接它的是界面、桌面程序、tfarm、ffmpegio、toonzscript、tnzstdfxgl 和测试。
- 搬过去的：`TFilePath`、`TFrameId`、`TSystem`、`TFileStatus`、`Preferences`、`TImageCache`、`TProperty`、流、读写类的格式列表、颜色样式、参数、舞台对象等 17 个文件。`TMyPaintBrushStyle::saveBrushAs` 搬进 toonzqt，它的文字仍在 `toonzlib.ts` 里提取。
- 搬的时候拆开了三个文件，因为其中一部分是服务的实现，到 20e 才搬：历史日期、关卡格式的正则、打开文档和标准目录和 Linux 的回收站。
- **Windows**：它的文件系统代码本来就写在 Qt 上，和这些成员在同一个文件里，所以整份留在 tnzcore（`tsystem_win_qt.cpp`、`tlevel_io_win_qt.cpp`），没有编译过（已知问题 103）。
- **验证**（df4953336）：macOS ctest 936 个里 `cli_tcomposer` 失败一次，重跑 5 遍都过，原因见已知问题 83；A/B 644 帧里只有 KD-7 不同；OpenGL 的 322 帧相同；无 Qt 505 个通过；iPad 模拟器 234、6、46 个通过；Linux 虚拟机 897 个里只有一向失败的 `golden_fx_sweep_font_a`，canvas_gl 38 个、无 Qt 497 个通过。
- **A/B 的基线换了一个场景。** `fx_sweep_font_a` 用的是系统缺省字体，它的 2 帧这次与基线不同。拿 2026-12-04 的旧快照在同一时刻渲染，结果与新的逐字节相同，所以变的是这台机器的环境，不是代码。系统偏好设置当天 17:19 改过，是哪一项没有查。基线里只有这个场景用旧快照重做了（`before171dark`、`before171gldark`）。以后这个场景再不同，先用旧快照比。

### 8.108 第 20d 步：生来就是 Qt 的类（2026-12-12）

- `TFont`、`QtRunnable`、`TFunctorInvoker` 搬进 `tnzqt`，头的导出宏跟着换。
- 核心库里剩下的 Qt：各个服务的实现（20e）、扫描仪和引擎的应用对象（20f）、Windows 的那两个文件。
- **验证**（fdff02de0）：macOS ctest 936 个通过；A/B 只有 KD-7 不同；无 Qt、iPad 模拟器、Linux 虚拟机的结果与 20c 相同。

### 8.109 第 20e 步：核心的服务由桌面程序安装（2026-12-12）

- **核心不再按宏挑 Qt**。`QT_CORE_LIB`、`QT_GUI_LIB`、`QT_MULTIMEDIA_LIB` 的分支全部去掉，只有 Windows 的 `renumberFids` 还留着一处（已知问题 103）。8.105 节清单上的每一项，核心里只有自己的版本，外加一个设定函数；没有人设定就用核心自己的。
- **`TnzQt::installServices()`**（`include/tnzqt.h`、`tnzqt/installservices.cpp`）把 Qt 的实现一次装好。应用、tcomposer、tcleanup、tconverter、农场的两个程序、fixture 生成器和带 Qt 的测试程序，都在 `main()` 的第一行调它。不需要应用对象。
- **派发器例外**：`installServices()` 只登记怎么装，真正装还是 `TThread::init()`：应用的 `main()` 和渲染用途的引擎（tcomposer）调它，tcleanup、tconverter 不调，所以什么时候有派发器与以前一样。（f2a396108 的提交说明里写成"tcomposer 不调"，是错的，以这里为准。）
- **撤销历史的缺省文字**并进了界面文字的翻译，上下文仍是 `QObject`，译文不变。
- 新加的设定函数：`setShiftJisCodec`、`TContentHistoryDate::setFormatter`、`TSystem::setRecycleBinService`、`TFrameId::setLetterOrder`、`TThread::setDispatcherInstaller`、`TGLEntries::setMissingHandler`、`Preferences::setLevelFormatMatcher`。帧字母只在 Linux 上装 Qt 的，macOS 两边相同（8.105 节）。
- **链接**：tnzcore、toonzlib、image 在 macOS、Linux 上不再链接 Qt。
- **一处返工**：`tfilepath.cpp` 的 `<atomic>` 放进了只给 Windows 的那段，macOS 上照样能编，Linux 上编不过。第一次在虚拟机里编译失败，测试跑的是旧程序，那次结果作废；改正（b2ab4290b）后重跑。
- **验证**（f2a396108，Linux 是 b2ab4290b）：macOS ctest 937 个通过；A/B 644 帧里只有 KD-7 不同；OpenGL 322 帧相同；无 Qt 504 个（少的一个是随 `TTextService::none()` 删掉的），iPad 模拟器 233、6、46 个通过；Linux 虚拟机 898 个里只有一向失败的 `golden_fx_sweep_font_a`，canvas_gl 38 个、无 Qt 496 个通过。

### 8.110 第 20f 步：扫描仪，引擎的应用对象（2026-12-12）

- **新库 `tnzscanner`**（Q20-D (a)）：TWAIN、WIA、Epson 的扫描仪从 tnzbase 搬出来，只有应用的扫描对话框用它。扫描参数和纸张格式是场景设置的一部分，留在 tnzbase（`tnzbase/tscannerparameters.cpp`）。tnzbase 不再链接 Qt，toonzlib 去掉没用的 libusb。
- **引擎不再建应用对象**（Q20-E (a)，Q11-D 到此结束）：`ensureQtApplication()` 删掉。渲染用的程序自己先建；tcomposer 本来就建了，引擎的测试程序改成自己建。组织名和应用名由 `TnzQt::nameApplication()` 设，tcomposer、tcleanup 各调一次，时机与原来相同（建引擎之前）。
- **明确的错误**：着色器特效改经 `installShaderFxs()` 装（tnzstdfxgl），它负责 `mainScope` 那个对象，没有 `QGuiApplication` 就报错；`Engine::create()` 于是返回 `Code::environment` 和原因。测试是 `engine.without_an_application_object`。只管到经引擎装着色器特效的程序：一个不装它们、也没有应用对象的带 Qt 的程序，画文字时仍会在 Qt 里失败，头文件里写明了。
- **验证**（9956985ac）：macOS ctest 938 个通过；A/B 只有 KD-7 不同；OpenGL 322 帧相同；无 Qt 504 个、iPad 模拟器 233、6、46 个通过；Linux 虚拟机 899 个里只有一向失败的 `golden_fx_sweep_font_a`，canvas_gl 38 个、无 Qt 496 个通过。
- **没有验证**：真的扫描仪（没有设备）。扫描对话框要人工看一眼。

### 8.111 第 20g 步：一份源文件列表（2026-12-12）

- tnzcore、image、tnzbase、toonzlib、tnzstdfx 各只剩一份 `SOURCES`，`CMakeLists.txt` 里也只剩一条路径：带不带 Qt，建的是同一个库。`<库>_NOQT_SOURCES` 全部删掉，`ios_core.sh` 改读 `SOURCES`。不带 Qt 的构建因此换成了桌面的链接顺序。
- **OpenCV 的两个特效**（Q20-F）：CMake 选项 `WITH_OPENCV_FXS`，带 Qt 时默认开，不带时默认关。不带 Qt 的构建从此不要求装 OpenCV。
- tnzcore 在 macOS 上唯一的专用文件（关掉 AppKit 的"重新打开窗口"提示，只有 tcomposer、tcleanup 用）搬进 `tnzqt`，叫 `TnzQt::disableWindowStateRestoration()`。核心不再链接 Carbon、AudioUnit、AudioToolbox。
- **CI 的检查**：`ci-scripts/check_core_links.sh` 接替 `check_toonzlib_links.sh`，在 macOS 和 Linux 的默认构建上检查 11 个核心库：不链接 Qt、OpenGL、GLU、GLEW，也不链接核心之上的库，未定义符号里也没有 Qt 的类和 OpenGL 的函数（Linux 的动态库允许未定义符号，只看链接不够）。拿界面一侧的库试过，它会报错。
- **验证**（4c63877bd，20h 的整套检查）：macOS ctest 938 个通过；A/B 644 帧里只有 KD-7 不同；OpenGL 322 帧相同；无 Qt 504 个，iPad 模拟器 233、6、46 个通过；Linux 虚拟机 899 个里只有一向失败的 `golden_fx_sweep_font_a`，canvas_gl 38 个、无 Qt 496 个通过，链接检查通过。
- **顺手修的一处测试毛病**（4c63877bd）：第一次检查时无 Qt 构建失败，原因不在这一步的代码。macOS 上三个引擎测试程序链接后，同时把同一批动态库复制进同一个目录，偶尔会失败。改成一次只链接一个。

### 8.112 第 20h 步：第 4 节的判据逐条核对（2026-12-12）

| 判据 | 结果 | 依据 |
|---|---|---|
| 1 核心库默认不链接 Qt，没有特殊清单 | 满足（macOS、Linux） | `check_core_links.sh` 在两个平台的默认构建上通过；`_NOQT_SOURCES` 已删。Windows 的 tnzcore、toonzlib、image 仍链接 Qt（已知问题 103） |
| 2 无 Qt 的 CI 作业在、必须绿 | 作业在；这一步的代码当时还没有在 CI 上跑过（2026-12-13 推送，见 8.125 节） | 同一个脚本 `noqt_test.sh` 在本机通过 |
| 3 核心和渲染不起子进程 | 满足 | `noqt_test.sh` 检查无 Qt 构建的库和 iPad 程序不引用任何起进程的函数；两种构建现在是同一份源文件 |
| 4 应用经引擎 API 打开、保存、渲染 | 满足（第 20.1 步之后）：三个命令行程序，以及应用的三个入口 | 8.115、8.116 节 |
| 5 不链接桌面 OpenGL，iPad 模拟器里核心单测通过 | 满足 | 同一个检查；iPad 模拟器 233、6、46 个通过 |

**应用启动过一次**：在 11.1 节的沙箱里启动 4c63877bd 的应用约 45 秒，主窗口的事件循环在跑，`tnzqt`、`tnzscanner`、`tnzstdfxgl` 都载入了；真实的设置目录里没有文件被改。没有操作界面。

**留给用户群试用的**（第 20 步应该看不出任何变化）：打开、保存一个场景；渲染一次；改几项设置，重启后还在；中文界面的撤销历史、文件菜单；播放和拖动声音；"扫描"对话框能打开（没有扫描仪时应照旧提示）。演示壳没有新的可见能力。

所以 Phase 2 还剩：第 20.1 步（后来做完，8.113 到 8.116 节）、第 21 步，以及推送一次让 CI 证实第 2 条。9.15 节末尾的表仍然成立。

### 8.113 第 20.1a 步：钉住应用的渲染（2026-12-12）

只加测试和一次等价的搬动，应用行为不变。

- **取帧**从 `RenderCommand::init()` 搬到 toonzlib 的 `toonz/renderframes.h`：`clampRenderRange()` 定范围，`applicationRenderFrames()` 给出每一帧的时刻和"半帧"。时刻仍是一步步累加出来的。测试 `RenderFrames.*` 里留着原来的代码，拿 9 种拉伸、几千种范围和步长的组合逐位比较。
- **应用的渲染**抄成一份没有界面的代码（`tests/engine/application_render.cpp`），这份是对照，以后不跟着应用改。`test_application_render.cpp` 用它渲染 16 种情形，帧号、像素、写出的文件、组图进度都钉在 `data/application_render.<平台>.txt`；三个新场景按 tcomposer 的做法出的结果钉在同一个文件里。

| 9.16 节的差别 | 情形 | 结果 |
|---|---|---|
| 时间拉伸 | 25→50、50→25、100→30、24→40 步长 3、带场渲染 | 与 tcomposer 取的帧不同，已知问题 104（2026-12-14 已统一：tcomposer 也这样取） |
| 立体右眼 | 有、无拉伸 | 左眼与 tcomposer 相同，右眼不同（2026-12-14 已统一，已知问题 104） |
| 不透明背景 | mp4；png 和 jpg 作对照 | mp4 的帧是不透明的，场景的背景色事后还原。jpg 的背景由写文件的一层加 |
| 预计算 | 关、开、关加 4 线程 | 像素相同 |
| 内存缓存 | 每个特效都勾上"缓存" | 像素相同，缓存管理器事后仍开着 |
| 组图 | 每种情形 | 进度从 0 到帧数减 1 |

- 另外钉了多层渲染的三种情形（按列、按层、按列加拉伸）。
- **内存缓存其实不影响最终渲染**：缓存管理器只认预览登记过的渲染，最终渲染没有登记。`RenderJob` 关掉它的害处在应用里是另一件事：关了不再打开，之后的预览就没有缓存了。20.1c 里应用一侧不许动它。
- **参考工程加了三个场景** `output_stretch`、`output_stereo`、`output_opaque`（素材用现成的 `vec_square`）。它们没有 golden 图：立体的文件名不同，而且要钉的是两种取帧，由上面的测试管。A/B 渲染和 `nt` 也跳过它们。

检查：macOS 测试 946 个全过；A/B 渲染 644 张只有已知的 KD-7 一张不同；OpenGL 的 322 张全同；不带 Qt 的 512 个全过。Linux 上除 `golden_fx_sweep_font_a`（一直如此）全过，不带 Qt 的 504 个全过。Linux 的对照 `application_render.linux.txt` 由 clang 生成，gcc 比对也相同。

### 8.114 第 20.1b 步：引擎用在已初始化的程序和它自己的场景上（2026-12-12）

应用还没有用上它们，应用行为不变。

- **`EngineSetup::byProgram`**（`EngineConfig::setup`，Q20.1-A）：`Engine::create()` 什么都不初始化，只检查程序做过没有：stuff 目录、库目录、图像格式、相机单位、`TThread::init()`、是否在主线程。缺哪样就报哪样（`environment`），补上以后可以再调用。只用于渲染的引擎；给了系统路径或钩子会被拒绝，因为没有人会去用它们。引擎删除时不清图像缓存，那是程序的。
- **`nt::SceneAccess`**（单独的头 `engine/ntsceneaccess.h`，Q20.1-B）：`adopt()` 在程序的 `ToonzScene` 上包一层 `nt::Scene`，不拥有它，也不动"样式的当前场景"；之后改了场景，帧数、相机、输出设置和渲染都跟着变。`saveSubXsheet()` 把一个子表存成单独的场景。这种场景暂不能用引擎清稿。
- **`Scene::save(path, SaveOptions)`**：可以不做缩略图。错误分两种：系统的错误（只读、目录不存在）是 `environment`，其余是 `internal`，应用要靠它决定显示哪句话。tcleanup 只看成败，输出不变。
- core 加了一个查询 `TThread::isInitialized()`。

**证明**（新测试程序 `nexttoonz_engine_program_tests`，`main()` 照应用的顺序自己初始化，再用 `byProgram` 建引擎）：

- *没有二次初始化*：`main()` 在初始化之后留下四个记号（线程初始化的次数、相机单位、笔刷目录、一种格式的类型），建好引擎后都还在。试着让 `create()` 重做一遍这四样，四处检查都报了错。
- *没有漏掉引擎才做的部分*：渲染、特效、缓冲区、读场景和 20.1a 的对照，这几组测试原样在新程序里再跑一遍，用同一批对照文件，全部相同。
- 接管的场景与引擎自己打开的相比，信息和像素相同；存出的文件（整个场景、子表、有无缩略图）与直接调 `ToonzScene::save()` 逐字节相同。

检查：macOS 993 个测试全过，A/B 和 OpenGL 对照照旧（只有 KD-7），不带 Qt 的 553 个全过；Linux 953 个里只有 `golden_fx_sweep_font_a`，不带 Qt 的 545 个全过。

### 8.115 第 20.1c 步：应用的渲染经引擎 API（2026-12-12）

普通、快速、多层渲染都改成 `nt::RenderJob`，场景是应用自己的（`nt::SceneAccess::adopt()`）；引擎在第一次渲染时建（`toonz/appengine.h`）。进度窗、提示、完成后打开翻页窗仍在 `rendercommand.cpp`。预览没有动。

- **`RenderWay::application`**：按应用的算法取帧、右眼晚半帧、不透明背景、不动内存缓存。缺省仍是 `RenderWay::tcomposer`，tcomposer 的输出不变。`setPrecompute()` 单独一项。
- **两种新回报**：`setPrepareCallback()`（组图的进度，Q20.1-E）和 `setEndCallback()`（渲染结束；应用不等渲染，靠它收尾）。
- **`cancel()` 对多层渲染也有效了**，以前引擎里没有作用。正在算的帧照样写完，后面的列不再开始，与应用原来一样。

**与原来不同、但不影响输出的地方**：场景的背景色只在组图时临时改成不透明，渲染还没开始就改回。原来要到渲染结束才改回，而且改的是"那时的当前场景"，渲染失败时干脆不改回（实测：写 mp4 失败后，旧版的场景背景停在不透明）。现在渲染期间改背景色、存盘、换场景都不受影响。

**检查**：
- 引擎的新算法与 20.1a 抄下的旧代码比较：18 种情形的帧号、像素、进度全同，写出的文件逐字节相同。
- 完整检查：macOS 999 个测试全过，A/B 644 张只有 KD-7，OpenGL 322 张全同，不带 Qt 的 559 个全过；Linux 959 个里只有 `golden_fx_sweep_font_a`，不带 Qt 的 551 个全过。
- **真的应用**：在沙箱里让第 20 步的旧版和这一版各跑 12 个场景，执行菜单命令、点"取消"。11 个场景写出的文件相同（mp4 比的是解码后的帧）。多线程取消留下几个文件要看点击的时机，两版各次都在变，留下的文件都与完整渲染的相同。
- 这样跑还查出应用原有的毛病，已知问题 108；读代码查出的是 107。108 后来修了（8.116 节），107 没有。
- 没有试过：渲染时人在界面上继续编辑；Windows（已知问题 103）。

**留给用户群试用的**（应该看不出变化）：渲染成 png 和 mp4；快速渲染；多层渲染；渲染途中取消，再渲染一次；渲染途中继续编辑、改背景色、换场景。演示壳没有新的可见能力。

### 8.116 已知问题 108 的修复，和第 20.1d 步：应用的打开、保存经引擎 API（2026-12-13）

**已知问题 108**（fe7902a30，单独一个提交）。引擎的 `EndReport` 加了 `canceled` 和 `failed`；引擎本来就把取消以后没写出的帧算作跳过、不算失败，应用现在照它办：取消以后不提示、不开翻页窗，除非取消之前真有帧写不出来。新测试用一个"取消以后才算完"的特效重现原来的情形。应用里多线程取消 3 次，误报和空翻页窗都没有再出现；单线程取消和另外 4 种渲染与原来相同。

**第 20.1d 步**（377fff687）。与盘点一致，真正读和写文件的各只有一行，换掉的也就是这两行：

- **打开**：`IoCmd::loadScene()` 读 tnz 改用新的 `nt::SceneAccess::load()`，读进应用自己的场景。它就是 `ToonzScene::load()` 加错误返回，不像 `Engine::openScene()` 那样设工程的文件名规则、相机尺寸、老场景的预乘选项，这些应用自己管。读坏了的场景停在读到的地方，应用照旧接着用；`badInput` 带读取器的原话，其余是 `internal`，应用靠它决定显示哪一句。
- **保存**：`IoCmd::saveScene()` 改用 `Scene::save()`；子表用 `SceneAccess::saveSubXsheet()`；自动保存不做缩略图。
- **没有动的**：询问、换项目、从别的项目导入、清缓存、提示、刷新界面；xdts 和 sxf 的解析（在界面一侧）；另外约 15 处临时读场景，包括导出场景用的 `IoCmd::loadScene(scene, path, import)`（Q20.1-D）。
- **一处时机变了**：引擎以前在第一次渲染时建，现在第一次打开或保存场景时就建。它只做检查（8.114 节）。建不成时打开和保存会报错，而不是绕过引擎。

**检查**：
- 新测试：5 个场景经引擎读入，与直接调 `ToonzScene::load()` 相比，帧数、关卡、工程、存出的规范形式都相同；坏文件和不存在的文件，错误原话相同。存盘的逐字节比较是 20.1b 已有的。
- **真的应用**：沙箱里让改之前和改之后的两版各走 9 组、97 步，每一步之后记下场景路径、工程、关卡、相机、清稿参数、标题栏、"恢复"菜单是否可用。内容：打开参考工程的全部场景；保存、另存、覆盖、自动保存、全部保存、放弃修改重新打开；存子表；换项目、从别的项目导入、取消；新场景；只读文件、只读目录、错误扩展名、坏文件、空文件、缺关卡、上次保存中断留下的 `.tmp`、老版本场景、xdts；带空格和中文的文件名。两版弹出的每一句话、每一步的状态、存出的文件（tnz 比规范形式，其余逐字节）全部相同。
- 完整检查：macOS 1007 个测试全过，不带 Qt 的 567 个全过（含 iPad 模拟器）；A/B 644 张、OpenGL 322 张，与已知的原因以外全同：KD-7 一张，`fx_sweep_font_a` 各张随系统的深浅外观变（这次是浅色，与浅色时存的对照逐字节相同）。Linux 967 个里只有 `golden_fx_sweep_font_a`（一直如此），不带 Qt 的 559 个全过。
- 没有试过：真人操作文件对话框（驱动程序直接调对话框最后调的那个函数）；sxf；`$scenefolder` 素材的询问；Windows（已知问题 103）。

这样跑又查出应用原有的一处毛病，已知问题 110，没有修。

**留给用户群试用的**（应该看不出变化）：打开、保存、另存；开着自动保存画一会儿；在子表里用"子表另存为"；打开另一个项目的场景，选"换项目"和"导入"各一次；改了不存，关掉或打开别的场景时的询问。演示壳没有新的可见能力。

### 8.117 第 21a 步：钉住应用的编辑命令；剪贴板数据类的核心部分（2026-12-13）

**驱动**（`tools/appdrive`，说明在它的 README）。把一个小动态库插进沙箱里的应用，照脚本一步步操作：菜单命令、撤销、重做、选格子、拖选区、拖拖柄、拖列、加帧、新建级别、画一笔。每一步记下发出的通知、当前位置和选择、撤销栈、变了的列和格子、每张画的摘要、存盘内容的摘要、弹出的每句话。钉住的范围是 9.17 节提议的 MVP 清单：19 份用例，共 1600 多步，记录存在 `records/`，以后各子步的新应用都要得出同样的记录。没有照盘点说的把拖动的旧代码抄进测试：驱动直接拖应用里的选区和拖柄，比抄一份更可信。

另有随机编辑（`fuzz:场景:种子:次数`），用来对照两版应用，不存记录。

**数据类**（cd1528ecd）。`TCellData`、`StageObjectsData`、`DrawingData` 对表和级别做的事移进 toonzlib，叫 `TCellDataCore`、`StageObjectsDataCore`、`DrawingDataCore`；界面的三个类名字不变，从它们派生，只留 `QMimeData`、询问调色板的对话框、等待光标和通知。胶片条与工具共用的帧号计算（`updateLevelFramesInXsheet`、`makeSpaceForFrames`）一起移过去。新测试 `XsheetData` 在两种构建里都跑。

**已知问题 111**：在应用里复现，并且比登记的范围大。单独一个提交修了，记录只有 `drag_extend_sound` 变。所有者可否决。

**检查：**
- 拆分前后两版应用，19 份用例的记录全部相同。
- 111 修了以后再跑一遍：只有 `drag_extend_sound` 变，变的都是以前撤销、重做会丢格子的步骤。
- 随机编辑 12 份（3 个场景各 4 个种子，每份约 250 到 280 步）：9 份两版完全相同，其中一份两版都在同一步崩溃（114）。其余 3 份，两版都在的那一段操作结果相同，不同的是停在哪：116 的竞争和 114 的坏内存，每次跑都可能停在别处。其中一份还有存盘内容的摘要不同：两个关联在一起的特效，存盘先后随内存地址变，旧应用自己跑两次也会不同。
- 完整检查与第 21f 步一起做，见 8.118 节。
- 没有试过：竖排以外的时间表方向只有一份用例；真人用鼠标拖。

**查出的应用原有的毛病**（都没有修）：114（选中几列用 Reset Step 时写到数组外面）、115（按住 Shift 拖空格子，撤销时崩溃）、116（后台画小图标时与主线程争用调色板）。114 在第 21b 步、115 在第 21e 步搬到的时候一起修，116 属于界面，只登记。

**留给用户群试用的**：新建场景，第 1 列放一段声音、第 2 列放一段图画；选中图画列的格子，拖选区下边的拖柄缩短，再撤销，格子应该原样回来（以前会变空）。再把两列一起选中缩短、撤销。其余编辑操作应该和以前一样。演示壳没有新的可见能力。

### 8.118 第 21f 步：插件宿主离开 toonzqt（2026-12-13）

**先钉住**（2bb348ee4）。新的测试程序 `nexttoonz_plugin_tests`（`tests/plugins/`）编出仓库里的三个示例插件，用旧宿主记下：菜单条目、每个特效的端口和参数、参数页、存盘再读回、渲出的画面。搬家之后数据文件一个字节没改。

**搬之前修的**：已知问题 113（插件初始化失败后还用已释放的内存，测试用一个专门起不来的插件）；已知问题 119（Linux 上 `dlopen` 的方式不合法，插件一个也装不上，钉行为时才发现；所有者可否决）。

**新库 `tnzfxplugins`**（eebcb90c2；`fxplugins/`，头在 `include/fxplugins/`）。插件表、加载、渲染适配器、参数和端口的接口实现。不链接 Qt 也不链接 OpenGL，列进 `ci-scripts/check_core_links.sh`，无 Qt 构建也编它、跑它的测试。

- 插件描述的参数页变成数据（`PluginParamPage`），控件由 toonzqt 的 `pluginpages.cpp` 照着建；菜单条目也在那里。
- 加载仍在后台线程打开和初始化、在主线程设置（Q21-G），`QThread` 和排队的信号换成 `std::thread` 加主线程派发器。`PluginLoader::load()` 等到加载完才返回，`main()` 和 tcomposer 各自的等待循环去掉了。
- tcomposer 改为链接新库，不再链接 toonzqt。
- 给插件作者用的三个头（`toonz_plugin.h`、`toonz_hostif.h`、`toonz_params.h`）留在 toonzqt/，没有改。
- 清洁剂在 Linux 上查出旧宿主还有：插件描述的数组没有按数组释放、直接引用按字节紧排的结构里的成员。新库里都改好了。示例插件 blur 的两处毛病也改了：漏放一块临时图像；取一个不存在的参数以后照用没初始化的句柄（Linux 上优化过的构建会崩溃）。
- iPad 不装载第三方动态库（9.17 节），这个库没有编进 iPad。

**检查：**
- 插件测试：带 Qt 的 6 个、不带 Qt 的 4 个全过；Linux 虚拟机（ASan、UBSan、泄漏检测）6 个全过。
- 完整检查（72565bc42，含第 21a 步）：macOS 1023 个测试全过，不带 Qt 的 581 个全过，iPad 模拟器 285 个过、2 个跳过（与以前相同）。A/B 渲染 644 张里 639 张、OpenGL 322 张里 320 张相同，不同的几张与第 20.1 步那次逐张相同（KD-7 一张，`fx_sweep_font_a` 各张随系统外观变）。
- Linux：清洁剂构建 1021 个里只有 `golden_fx_sweep_font_a` 失败（一直如此；其中 38 个要窗口系统的 OpenGL 测试在 xvfb 下另跑），不带 Qt 的 573 个全过。清洁剂那一轮在 57353e883 上跑，之后只改了 blur 示例插件、驱动和应用的 `xsheetdragtool.cpp`，插件测试在最后的提交上重跑过。
- 没有试过：在真的应用界面里点插件的菜单和参数页（测试覆盖了菜单条目和参数页的内容）；真正的第三方插件，手上只有仓库里的三个示例；Windows（已知问题 103）。

**没有修、登记的**：118（`TIntParam` 的拷贝不带取值范围，复制整数参数以后范围是乱的）、120（每新建一个插件特效，它的参数页就重复一遍，原有行为，修不修归所有者）、121（特效设置每一页泄漏一个直方图渲染器）。

**留给用户群试用的**：装有第三方特效插件时，从 FX 菜单加一个、改参数、渲染，应该和以前一样。仓库里的三个示例插件只是演示用的，可以拿来试。演示壳没有新的可见能力。

### 8.119 第 21b 步：格子的命令进核心（2026-12-13）

搬进 toonzlib（d83bf7c9a）：

- `TCellCmd`（`toonz/tcellcmd.h`）：删除、剪切、粘贴、插入空格子，Step（1 到 4、Increase、Decrease、Reset）、Reframe。`TColumnCmd`：插入、删除、粘贴整列。`TLevelCmd`：从 cast 里去掉没用到的关卡。
- `TXsheetCmdContext`（`toonz/txsheetcmdcontext.h`）：命令要的几个句柄，由界面传进来，撤销对象各留一份；另有界面装上的几个回调（丢掉选区、删除前检查表达式引用）。应用在 `TApp::getXsheetCmdContext()` 里填。
- 剪贴板、选区、提示框留在界面：复制给出数据，粘贴拿走数据，做不成时返回译好的文字。

**修好的**：112（撤销历史里的格子不释放）、114（Reset Step 读到格子数组外面，选区从空格子开始时撤销不对）。各有测试，写进了发布说明。

**有意的小差别**（19 份应用记录里都没有出现）：
- 粘贴时第一列会落到第 0 列左边、因而做不成的，选区不再跟着移动。
- 剪切先改表、后放剪贴板；重做剪切不再重新放一次剪贴板。
- 删除、剪切、粘贴以后，选区在表的通知发出之后才变。

**登记、没有修**：122、123（撤销或重做后少一格、多一格）。

**检查**：应用驱动的 19 份记录全部相同；`XsheetCmds` 测试 19 个，不带 Qt 全过。

### 8.120 第 21c 步：列的移动和开关进核心（2026-12-13）

搬进 toonzlib（dec57a052）：`TColumnCmd::moveColumns`、`switchColumns`（锁定、预览可见、摄影台可见等开关，对选中的列、全部列或当前列以后的列）。粘贴列时登记关卡，与粘贴放在同一个撤销块里。`toonz/columncommand.cpp` 里的 `ColumnsStatusCommand` 改为调用核心；那里一个从没用到的目标（`TARGET_OTHER`）去掉了。

**检查**：应用驱动的 19 份记录全部相同；`XsheetCmds` 测试增到 22 个，不带 Qt 全过。

### 8.121 第 21d 步：新建画、关卡的帧、新关卡进核心（2026-12-13）

**搬了什么**：
- `TDrawingCmd`（`toonz/tdrawingcmd.h`）：`TTool::touchImage()` 里建画的部分（在空格子、停留或空列上下笔时，要不要新建一张画或一个关卡、往哪些格子里放、怎么重新编号）；新建空白画、插入空白画、复制画；胶片条的增加、删除、清空、复制帧。
- `TDrawingCreationRecord`：“下笔时新建了什么”的记录和它的撤销。所有画图工具的撤销（`TToolUndo`）从它派生。
- `TLevelCmd::createLevel`、`checkNewLevel`：新建关卡和它的检查。新建关卡窗口只剩界面：取值、要不要建文件夹的提问、刷新文件夹列表。
- `TXsheetCmdContext` 加了当前帧、当前关卡、关卡调色板，和“这张画变了”“这些缩略图变了”两个回调。

**有意的小差别**：
- 新建空白画、复制画不再临时改首选项再改回来，选项直接传给命令。
- 新建关卡时，上一级文件夹的列表在关卡建好之后才刷新。
- 画图的撤销里那份调色板副本原来泄漏，现在会释放；帧的撤销用智能指针留住关卡。

**登记、没有修**：124（同一帧清空两次，撤销回来的画不对）。

**检查**：应用驱动的 19 份记录全部相同；新测试 `DrawingCmds` 10 个，不带 Qt 全过。驱动的记录里，画是由命令放进去的，没有用鼠标真的画过每一种工具。

**留给用户群试用的**（所有画图工具都经过这里）：
1. 在空列、空格子、一段停留的中间各画一笔，撤销、重做，看格子和画是不是一起回来。画笔、油漆桶、橡皮、几何、打字各试一下；矢量、Smart Raster、Raster 关卡各一遍。
2. 右键新建空白画、复制画，再撤销。
3. 新建三种关卡，撤销。
4. 在胶片条里增加、删除、清空、复制几帧，撤销、重做。

演示壳没有新的可见能力。

### 8.122 第 21e 步：拖动格子和智能标签进核心（2026-12-13）

**搬了什么**（`toonz/tcelldrag.h`）：
- `TCellMoveDrag`：拖动一块格子。五种方式（直接移动、插入、复制、覆盖、连列的属性一起走）、能不能放、撤销。界面在按下时建一个，告诉它指针在哪一行哪一列，松开时结束。
- `TCellExtendDrag`：智能标签。按帧号的规律往下接，或往上接、缩短、撤销。
- 界面只剩：按键对应哪种方式、选区、光标、画框。

**修好的**：115（撤销插入方式的拖动可能崩溃），带两个测试，写进了发布说明。

**登记的**：125、126、127（撤销或重做后不对），先原样搬、用测试钉住，修复在后面单独的提交里。128（目标列的类型查错列）、129（结果取决于指针路上停没停）、130（剪切帧和 Each 的存法）当时只登记；130 后来修了（8.123 节）。

**验证**：appdrive 的 19 份记录，新旧应用全部相同（对原样搬的那个提交，修复之前）。

### 8.123 修撤销和重做的六处，图像存法、声音列、小图标各一处（2026-12-13，已知问题 122 到 127、130、132、116）

第 21b、21d、21e 步先原样搬，再逐处修，每处一个提交，所有者可以逐条否决：

| 已知问题 | 提交标题 | 一句话 |
| --- | --- | --- |
| 122 | `cells: redoing the deletion of a hold deletes the whole hold` | 删掉一段停留，重做只删一格 |
| 123 | `cells: undoing increase and decrease step counts drawings only` | 选区里夹着空格子时，撤销 Step 丢格子 |
| 124 | `drawings: the history keeps the images of each clear and delete apart` | 同一帧清空或删除两次，撤销回来的画不对 |
| 125 | `xsheet: redoing a copying or inserting drag does what the drag did` | 拖动复制后重做，原来的格子没了 |
| 126 | `xsheet: redoing a drag in a horizontal timeline finds its columns` | 横向时间线里重做拖动，弄乱别的列 |
| 127 | `xsheet: undoing a hold made shorter from its last cell` | 缩短停留后撤销少一格，还会读到数组外面 |

每处的测试都改前失败，断言两条：做了再撤销，回到原样；撤销再重做，与直接做相同。正常操作的结果都不变。

114 和 127 另在虚拟机的 AddressSanitizer 构建里复现过：把 `TXsheet::resetStepCells` 换回改前的版本，`StepIsResetInColumnsOfDifferentLengths` 报 heap-buffer-overflow；127 改前的代码也是。

修完以后，appdrive 的 19 份记录里有两份变了，都随各自的修复更新：`cells_sound.txt`（123）、`drag_move.txt`（125）。另外 17 份不变。

**130**（提交 `frames: the images of a copy, a cut and an Each have names of their own`）与 124 同一类，但直接做的结果也会变对，所以单独决定、单独提交。复制、拷贝、剪切、Each 各用测试或应用用例试过，四条都有毛病，一并修了：
- 图像放进缓存只有一个入口 `addToImageCache()`，名字不重复。
- `DrawingDataCore` 的各份拷贝共用它的图像，最后一份没了才从缓存里删掉。以前剪贴板的图像从不删，靠地址重用时覆盖，这正是弄混的来源。
- 124 里单独写的 `StoredFrames` 并进了 `DrawingDataCore::takeLevelFrames()`，剪切也用它；`setFrames()` 没有人用，删了。
- appdrive 多了两份用例（共 21 份）；原来的 19 份记录一份也没有变。

**128、129** 只登记、钉住现状（决定同 130 一起作出），由用户群试拖动（2026-12-14 起，原定所有者试），修不修仍由所有者决定。写 128 的测试时发现它比登记的窄：该拒绝的不会放行，只会把该放行的拒绝掉。

**132**（提交 `sound columns: one frame of sound is not an empty column`）原因不在拖动，在声音列的 `getRowCount()`：它是最后一格减第一格，一格声音得 0，于是整列算空的，拖动就换上一个新的空列。改成与别的列同样的算法。粘贴后重做丢掉那一格、排在最后时存盘不写，也是它，`cells_sound` 的旧记录里就有。appdrive 多一份用例 `drag_move_sound_last`（共 22 份）。随之有一处输出变化：只有一格的声音列现在会出声、会进影片。

**116**（提交 `icons: the thread draws with a copy of the palette`）小图标的线程复制关卡的调色板时，主线程可能正在改它。
- 做法：主线程要图标的时候就复制一份调色板，交给线程；线程只碰这份副本。第一版只换了绘制用的调色板，ThreadSanitizer 的测试又报出一处：算图像外框的 `TVectorImage::getBBox()` 也读图像自己的调色板，于是给它加了一个接受调色板的重载。一次要许多帧的图标（改了调色板、整个关卡重画）时共用一份，`IconGenerator::SharedPalettes`。
- 为什么不加锁：样式是经 `getStyle()` 直接改的，遍布样式编辑器、撤销和各种工具，锁要加到每一处，漏一处就白加。
- 为什么图标不变：线程以前也是先复制再画，只是晚一点复制；复制的还是同一个调色板（图像自己的，图像还没读进来就用关卡的）。查过所有改调色板的地方，都是改完再通知，通知会重新要图标，所以最后画出来的总是改完的颜色。测试另外核对了图标与文件浏览器里同一张画的图标逐像素相同，改前改后都通过。
- 验证：`IconPalette` 的三个测试。改前：ThreadSanitizer 报 40 份竞争，普通构建里压力测试 5 次崩 5 次，图标的颜色不是要图标时的颜色；改后（连同下面的 135）：ThreadSanitizer 跑三遍都没有报告，普通构建每个测试连过 15 次。
- 没有覆盖的写在已知问题 116 里。

**135**（提交 `the thread pool forgets a task before it frees it`）是 116 的测试在 ThreadSanitizer 下带出来的另一处崩溃，在线程池里，与图标无关：任务刚做完、正在锁外释放时有人 `cancelAll()`，会释放两次。改成先在锁里拿掉、再到锁外释放；116 的测试需要它，所以先做了这个小修，单独一个提交。

**131、133、134** 只登记；131、133 各有一个测试钉住现状，134（把格子拖到还不存在的列，撤销后留下空列）由 126 的测试钉着。

### 8.124 第 21g 步：演示壳的编辑按钮，收口（2026-12-13）

**演示壳**：Scene 页多了一排按钮：Hold longer（当前帧的画多停一格）、Duplicate column（复制最后一列）、Delete cells（删掉当前帧的格子）、Undo、Redo。它们调的是 toonzlib 的 `TCellCmd`、`TColumnCmd` 和 `TUndoManager`，与桌面应用同一套。左下角写着表有几列、当前帧是哪张画、历史走到哪一步；没有东西可撤销时也会说。只改内存里的场景，不写文件。在 iPad Air 模拟器里逐个点过；Redo 另核对过一次：在 `vector_basic` 上点 Duplicate column，信息行是 `2 columns: vec_circle 1 | vec_circle 1`、`history 1/1: Paste Column :  Col2`，Undo 以后回到 `1 column: vec_circle 1`，Redo 以后这两行与直接做时一字不差。

**随机编辑**：旧应用会崩溃的两组（`fuzz:sound_column:6:80`、`fuzz:stage_showcase:4:80`），新应用都能跑完，崩溃就是已知问题 115。另跑了六组：五组跑完；一组在小图标的线程里崩了一次，是旧有的 116，重跑三次都没有再崩。这一轮新登记了 131、132、133，都是第 21 步之前就有的；132 和 116 后来修了（8.123 节）。

**留给用户群试用的。** 应用要经沙箱启动，不会碰到真正的设置。在仓库根下运行：

```
tools/sandbox/run_app.py --timeout 0 -- toonz/build/toonz/OpenToonz.app/Contents/MacOS/OpenToonz
```

| 试什么 | 应当看到 |
| --- | --- |
| 选几格，复制、剪切、粘贴、插入、删除，各撤销、重做一次 | 与以前一样 |
| 只选一段停留的第一格，删除，撤销，重做 | 重做也删掉整段（122） |
| 选区里夹着空格子，Increase Step，撤销 | 下面的格子都在（123） |
| 同一帧清空，画几笔，再清空，撤销到底 | 两次的画都回来（124） |
| 按住 ⌘ 和 Option（其他系统是 Ctrl 和 Alt）拖动一块格子，撤销，重做 | 原来的格子还在，拷贝也在（125） |
| 切到横向时间线，把格子拖到别的列，撤销，重做 | 别的列的名字不变（126） |
| 选一段停留的最后一格，把智能标签往上拖，撤销 | 格子全部回来（127） |
| 移动、复制、删除列，开关列的显示和锁 | 与以前一样 |
| 空格子上直接用画笔画（自动新建画），撤销 | 与以前一样；每种画图工具都走这里 |
| 胶片条里复制、粘贴、删除、重新编号 | 与以前一样 |
| 胶片条里选几帧，Each 2，撤销，再 Each 2，撤销；同一帧剪切、补一帧画几笔、再剪切，一路撤销 | 每一次的画都回来（130） |
| 声音列里选中除第一格以外的全部，拖到别的列，撤销 | 第一格留着，撤销后整段声音回来（132） |
| `tools/ios/run_demo.sh`，点 Scene 页的按钮 | 格子和历史在左下角变化，画面随着变 |

**验证**（连同 8.123 节的全部修复；产品代码在 `60d01ce10`，之后只改了文档和漏检的放行名单）：
- macOS：全量 ctest 1084 条全过。
- A/B（35 个场景，1 和 8 线程，644 帧）：639 帧逐字节相同。不同的 5 帧都是以前就有的：`fx_sweep_font_a` 的 4 帧（基线是另一天的系统字体，8.104 节），`fx_sweep_rand_a` 8 线程的 1 帧（KD-7）。OpenGL 那一组 322 帧里 320 帧相同，另 2 帧也是 `fx_sweep_font_a`。
- 不带 Qt 的构建：macOS 639 条、Linux 631 条全过；iPad 模拟器的测试程序全过，也不起进程。
- Linux 的清洁剂构建（AddressSanitizer 等）：1082 条里，没有显示器时 38 条 OpenGL 测试跑不了，用 xvfb 重跑全过；132 的新测试先报出一处上游就有的漏内存（登记成 136，漏检时放行），之后重跑通过；其余只有一直就失败的 `golden_fx_sweep_font_a`。类型信息的检查（同一个类不在两个库里）通过。
- appdrive：22 份记录全部相同。`cells_sound` 因 132 重录过，另有三份是 130、132 新加的。
- 随机编辑 `fuzz:stage_showcase:1:80`（116 就是它发现的，旧应用几次里崩一次）：新应用连跑五次都跑完，五份日志逐字节相同。

### 8.125 Phase 2 收尾的状态（2026-12-13）

迁移表的 21 步（含 20.1）都做完了，合在 `nexttoonz/phase0` 的 `03aa917bb`（所有者批准的里程碑，已推送）。五条判据都满足。剩下的要所有者定，或留给用户群试用，见本节末尾的清单。

**判据（第 4 节）**

| 判据 | 状态 | 依据 |
|---|---|---|
| 1 核心库的默认目标不链接 Qt | 满足（macOS、Linux） | `ci-scripts/check_core_links.sh`：12 个核心库不链接 Qt，也不链接桌面 OpenGL；本机的默认构建上又跑过一次。macOS、Linux 的 CI 作业都跑它。Windows 的 tnzcore、toonzlib、image 仍链接 Qt（已知问题 103，目标平台之外） |
| 2 无 Qt 的 CI 作业在，而且绿 | 满足 | 第 20 步以后的代码上了三轮 CI，无 Qt 的作业在第一、三轮绿。[第一轮](https://github.com/naco-siren/opentoonz/actions/runs/49208615506)（`03aa917bb`）：无 Qt 的作业过，macOS arm64 的默认构建停在链接示例插件（已知问题 137）。[第二轮](https://github.com/naco-siren/opentoonz/actions/runs/49217564401)（`9727e7fe1`，修了 137）：arm64 过，无 Qt 的作业在 iPad 模拟器里挂住一次，是已知问题 135 的测试写错了，不是产品的问题，`5c899515e` 修了。[第三轮](https://github.com/naco-siren/opentoonz/actions/runs/49224522137)（`8fc398157`）：全部作业都绿（macOS arm64、x86_64、无 Qt，Linux 三个，清洁剂） |
| 3 核心和渲染不起子进程 | 满足 | `noqt_test.sh` 查无 Qt 构建的 64 个库和 iPad 的测试程序，都不引用起进程的函数。外部程序特效默认不启动任何程序（已知问题 76） |
| 4 三个命令行程序，和应用的打开、保存、渲染经引擎 API，golden 全部通过 | 满足 | 第 11 到 11.2 步和第 20.1 步（8.113 到 8.116 节）。macOS 的 golden 全过；Linux 虚拟机里 `golden_fx_sweep_font_a` 一直失败，因为它的系统字体与基线的不同，不是 Phase 2 带来的 |
| 5 无 Qt 的构建不链接桌面 OpenGL，核心单测在 iPad 模拟器里通过 | 满足 | 同一个脚本：iPad 模拟器里核心 234 条、特效 6 条、引擎 46 条全过 |

最后一轮的全部数字在 8.124 节末尾。计划的布局一节另有一条“核心库在 `core/` 下”，属于布局第 9 步，没有开始，不算在这五条里。

**还开着的已知问题。** 登记了 136 条，68 条已修或查明不成立，68 条还开着（其中 4 和 118 是同一个毛病）：

| 类 | 编号 | 说明 |
|---|---|---|
| 等所有者定（9） | 104、105、107、110、120、128、129、131、133 | 改了会改变界面、操作或画面，见下面的清单 |
| 决定不改，或不算 bug（15） | 52、68、72、73、76、82、85、86、90、93、96、101、102、103、134 | 理由写在各条里 |
| 会崩溃，或是未定义行为（10） | 4、14、15、16、17、27、32、77、91、118 | 用户最容易碰到的是 77（渲染成 16 位的 tga）和 15（macOS 上带输入的 GPU 特效）。91 修了会改变轮廓矢量化的结果 |
| 结果不对（15） | 1、2、5、6、7、18、19、30、31、53、63、67、74、78、79 | 用户最容易碰到的是 74：gif、mp4、mov 读进来少最后一帧 |
| 泄漏（11） | 10、20、21、22、23、24、25、65、71、121、136 | 最大的是 121：每打开一种特效的设置就漏几个渲染器。清洁剂测试里放行的在 `tests/lsan.supp` |
| 多线程、OpenGL 退路、偶发（5） | 26、38、39、70、95 | 26、95 只在 OpenGL 退路上，默认的 Skia 不走；38 只影响打印的耗时；70 是测试卡住过一次，没能复现 |
| 只有声明，或注释写反（3） | 3、8、9 | |

已修的里面有两条留了尾巴：57（几处渲染时共用的静态变量）和 116（画子表、场景图标的线程仍在读正在编辑的场景）。`nexttoonz_known_issues.md` 开头说没修的放到 Phase 2 里一并处理；Phase 2 只修了挡路的、会丢内容的和内存错误的一部分，其余还没有排期。

**等所有者定的事项**

1. **可否决的修复。** 主会话代为拍板、已经合并的：108（`fe7902a30`）、111（`72565bc42`）、116（`60d01ce10`）、119（`a6ed5c340`）、122（`135875518`）、123（`260cbbd99`）、124（`52004e41e`）、125（`f262ac364`）、126（`c31894777`）、127（`c159b318f`）、130（`42e2f7a52`）、132（`bda2b6bc6`）、135（`9dc859c35`）。每条一个提交，不要的可以单独退。试算过（没有真的退）：111、119、124、125 的代码后来又改过或搬过，要手工退；其余的代码能直接退，有冲突的只是文档和测试。
2. **132 带来的输出变化。** 只有一格的声音列，以前没有声音，现在会响、会写进影片、会存盘。保留与否由所有者定。
3. **107、110、120。** 107：有一帧渲染失败时，进度窗不关，也不提示。110：打开一个已经不存在的场景，当前场景被清空，没有提示。120：用过几次第三方插件特效以后，参数页重复出现。都有改法，会改变界面。
4. **128、129、131、133。** 128：有时明明空着的目标列拖不过去。129：按住 Shift 从第一行拖，结果取决于中途停没停。131：特效列用智能标签缩短，直接做没有效果，重做却有。133：在特效列上新建空白画失败，却留下一个空关卡。现状都有测试钉住；128、129 由用户群试用，修不修由所有者决定。
5. **104、105。** 104：有时间拉伸、又不从第 1 帧渲染时，应用和 tcomposer 取的帧不同。105：瓦片粒子的画面随编译器（gcc、clang）不同。统一哪一个都会改变某一边的画面。
6. **iPad MVP 的编辑范围（Q21-A）。** 现在按 9.17 节提议的清单做完了；增减都不用返工。
7. **最后一次合并上游。** 做了（2026-12-24，本地分支 `wip/upstream-merge`，合到上游 `0a794c66a`，8.127 节）。当时比 11-19 记的 13 个多：合并基之后上游有 70 个提交。以后只挑修复。
8. **布局第 4a 到 9 步。** 先要定布局稿的 Q4（分成 `core/`、`ui/`、`apps/`）和 Q5（现在搬核心）。约 9 到 12 天。
9. **改名。** 时机和范围；倾向收尾时做第 1 到 3 层，文件格式和命令行的名字不动（9.17 节）。
10. **发布说明。** `nexttoonz_phase2_release_note.md` 还是草稿，要所有者认可。
11. **旧的待定，不挡 Phase 2。** 农场、扫描仪、Canon、stopmotion 的去留；没有调用者的 `pins.cpp`；设置的后续（Q4）；iPad 与桌面的文字不一致（Q5）；iPad 不带 MyPaint（Q18-F）和 OpenCV 特效（Q19-D），都是暂定。

**留给用户群试用的。** 人工验收留给真正做动画的 OpenToonz 用户（中日韩用户更好），不是所有者的待办；界面交互另由主会话用并排对照验收（第 10 节 2026-12-14 的决定，8.126 节）。文档里没有做过的记录。

- 8.6 节的 49 条。第 1 到 11 条另有逐步的操作说明，在共享笔记的 `phase2-noqt-handover.md` 里；那份说明写在沙箱之前，启动应用要改用 8.124 节的命令。
- 8.124 节的表：桌面 12 条，演示壳 1 条。
- 8.112、8.115 到 8.118、8.121 节各有几句“可以试的”，多数与上面重合。

CI 已全绿，并排对照已做（8.126 节），最后一次合并上游已在本地分支上做完、等合进 `nexttoonz/phase0`（8.127 节）：布局 → 改名。用户群的试用不挡后面的几项。

### 8.126 并排对照：工具、两批用例的结果、可行性清点（2026-12-13 到 14）

**工具做出来了**：`tools/sidebyside/`，用法和写法见它的 `README.md`。同一份用例同时喂给几个版本的应用，分三层比：画布逐像素、存出的文件和渲染的帧、每步的整窗截图成对存档。四个问题都有了决定（第 10 节，2026-12-14）。下面依次是第一批的结果、第二批的结果、动手之前的清点（原样留着）。

**第一批六条用例，三方跑一遍**（2026-12-14）：官方 1.8.0、Phase 0 末尾的快照（`6d043a367`）、现在的应用（与 `nexttoonz/phase0` 尖端 `8fc398157` 的源码相同）。连跑两遍，结论相同。**没有未登记的差异**，没有一步做不成，启动前后的检查全过。

| 用例 | 做什么 | 画布 | 文件 | 步骤 |
|---|---|---|---|---|
| `frames` | 打开 `stage_showcase`，用格子、菜单、播放按钮翻帧 | 11 张，只差桌面底色 | 没有改动的文件 | 一致 |
| `cells` | 复制、粘贴、剪切、删除、插入格子，各自撤销重做，存盘 | 26 张，同上 | 3 个，内容相同 | 一致 |
| `brush` | 在空格子上落笔（自动建关卡）、再落笔、撤销到底、重做到底 | 13 张，同上 | 没有存盘 | 一致 |
| `save` | 在矢量关卡和新建的色指定栅格关卡上画，存两次 | 12 张，同上 | 7 个；关卡、场景相同，场景小图标不同（已登记） | 一致 |
| `render_raster` | 从菜单渲染栅格场景 | 4 张，同上 | 8 帧逐字节相同 | 一致 |
| `render_vector` | 从菜单渲染矢量场景 | 3 张，同上 | 8 帧的边缘不同（已登记） | 一致 |

逐条查过、登记了的三种差异（`tools/sidebyside/known_differences.yaml`）：

| 登记 | 归类 | 查到的原因 |
|---|---|---|
| `table-colour` | 上游 | 画布上摄像机外的桌面底色，蓝从 178 变成 179。官方版写死 `glColor3d(.6, .65, .7)`，0.7 乘 255 是 178.5，舍成 178；上游 `ec9dced36` 把它做成偏好项，默认 153,166,179。只放过恰好是这一对颜色的像素，其余像素照比 |
| `vector-edges-render` | Phase 1 | 渲染出的矢量内容的边缘，所有者 2026-11-16 认可过；量得每帧最多 1.72% 的像素超过 2 级 |
| `vector-edges-scene-icon` | Phase 1 | 存场景时写的小图标也改在 CPU 上画（同一份说明列明了） |

Phase 2 的行为修复这一批用例碰不到，由第二批覆盖。

**查明不是差异的**，比较时先抹平：

- 场景、关卡历史里的时间。关卡历史里还有一处次序是碰运气的：同一分钟里改的几帧按毫秒排，登记成已知问题 138，两边一样。
- `.tnz` 里按指针排的两处（已知问题 68）。
- 落笔时的丢点：应用会扔掉相隔不到 10 毫秒的鼠标移动，事件发得太快，同一个应用两次画出的笔触也不同。工具改成隔 30 毫秒发一个点，之后三方的画逐字节相同。

**整窗截图我先看过一遍**（工具不判）：现在的应用与 Phase 0 快照，整个窗口除了矢量列表头的缩略图（Phase 1 的边缘）逐像素相同。与官方版相比看得见的不同，快照里都有，所以是上游改的：xsheet 工具栏多一个按钮，当前列的列头有蓝框，选中的格子颜色亮一些，标题栏高 4 点（SDK 不同）。

**能发现问题吗**：`test_sidebyside.py`（17 项，不启动应用）给比较程序喂人为的差异：一个像素差一级、只有一边变了的步骤、少一步、多一个对话框、场景里改一个值、渲染的边缘超过登记的范围，都要报成未登记。动态库那条硬约束也在里面测：包含应用的头、按名字取类或符号、用运行时接口、出现 C++ 符号，五种都拒绝编出。

**还看不到的**：

- 不带 Cmd 而带 Shift、Option、Control 的快捷键：应用不在前台时，菜单按所有者当时的输入法认这些键，结果不定，工具直接说做不了。
- 数位笔、拖放文件、输入法、文件对话框、右键菜单。
- 工具自己认得的只有专用的三块面板的房间；别的房间和面板只能截图。

**第二批：appdrive 的 22 条改写成黑盒，加上 Phase 2 的每一处修复**（2026-12-14）。59 条用例，每条三方各跑一遍（官方 1.8.0、Phase 0 末尾的快照、现在的应用）。**没有未登记的差异**；没有一步做不成，没有一轮被打断，启动前后的检查全过。

整套重复跑过。第二遍冒出两处第一遍没有的差异，查清是碰运气的，工具已经处理：存盘后“Saved All”的字条 2.5 秒后自己消失，下一步的截图里有没有它看时机（改成等它消失）；`.tnz` 里按指针排的关卡表（已知问题 68）也会夹着子表（比较时一并排好）。之后的第三、四遍（提交 `9d825f581`）都是 59 条、0 处未登记；两遍之间唯一的不同是 `fix_114_memory` 里官方版崩在第 2 步还是第 4 步，那一条本来就是随机崩。

appdrive 的 22 份都有对应的黑盒用例，同名或拆成几条（偏好不同的拆开）；`drag_move_sound_last`、`frames_kept`、`frames_kept_letters` 三份就是下表里 132、124、130 的用例。

**Phase 2 的行为修复，黑盒下都触发得了**（`cases/fix_*.txt`；“旧版”指官方版和快照，两者表现相同）：

| 问题 | 用例做什么 | 旧版 | 我们的 |
|---|---|---|---|
| 111 | 有声音列的表，用智能标签拉长两列，撤销 | 存出的声音缺一段 | 回到原样 |
| 114 | 几列一起 Reset Step，撤销、重做 | 撤销以后最后一格变短，重做少一格；几列一起时崩溃（写到数组外面，崩在哪一步看运气） | 对，不崩 |
| 115 | 按住 Shift 拖动插入，拖过没有列的地方；中间隔着锁住的列、解锁再撤销 | 两种都崩溃 | 对，不崩 |
| 122 | 删掉一段停留，撤销，重做 | 重做只删一格 | 整段删掉 |
| 123 | 选区里有空格子，Increase Step、Decrease Step，撤销 | 丢格子 | 回到原样 |
| 124 | 清空一帧、画一笔、再清空，全部撤销 | 回不到原来的画 | 关卡回到原样 |
| 125 | 拖动复制、拖动插入，撤销，重做 | 重做成了移动；位置不对 | 与拖的时候相同 |
| 126 | 横向时间线里拖动格子，撤销，重做 | 清掉了别的列 | 对 |
| 127 | 从最后一格缩短一段停留，撤销，重做 | 撤销少一格，重做读到数组外面 | 对 |
| 130 | 剪切、复制、再剪切同一帧；两次 Each 2；帧号带字母的粘贴插入 | 撤销以后画是别的一张 | 对 |
| 132 | 声音列拖走到只剩一格 | 剩的那一格没了 | 还在 |

两条要说明：

- 130 和 124 的丢画，只在那一帧有没存盘的笔画时才看得到：应用找不到存下的画时会从磁盘上重新读，没改过的画于是看不出丢。用例因此先画一笔。
- 114 那条会崩的用例（`fix_114_memory`），旧版每次的结果可以不同，登记时整条放过；确定的那一半另有一条用例，按存出的那几行精确登记。

改写其余的用例时又碰到两次已修的毛病，都对得上：`drag_extend_sound` 里的 111，`cells_sound` 里的 123。

**除了这些修复，我们与 Phase 0 快照逐像素相同**，整个窗口、每一步都比，只剩 Phase 1 的矢量缩略图（列头、胶片条、横向时间线的列头）和翻页窗口里的矢量边缘，都按那一块地方和量到的范围登记。

**上游改的、看得见的差别**（官方版与我们不同，快照里已经有）：

| 差别 | 上游提交 |
|---|---|
| xsheet 工具栏多一个按钮（New Assistant Level），后面的右移 | `15fecfa30` |
| 当前列的列头有蓝框 | `bf0092be7` |
| 列和格子的颜色亮一档，选中的格子亮得更多 | `0ca527917` |
| 胶片条的缩略图大一点（每格 77 点，原来 71 点） | `382cb8604` |
| 横向时间线最上面总有一个空列 | `b661104a4` |
| 菜单多八项 | `15fecfa30`、`572d59ac5`、`61f2e6630`、`2036dcbb9`、`a4d7d08e5`、`868d795e7` |
| 画布外的桌面底色差 1 级 | `ec9dced36` |
| 关掉自动新建时，没画成的一笔换帧后不再留在画面上 | `61dc72d7c` |
| 色指定栅格：自动建关卡的一笔，撤销、重做再存盘，官方版存出的是空画；现在对了 | `78469a7c2` |
| 窗口标题栏高 4 点 | 不是提交：标题栏由系统按应用链接的 SDK 画，官方版是 10.14，我们和快照是 26.5 |

前五行和最后一行只能看图，工具判不了，登记在 `picture` 一层，报告里列出来，并在它那块地方量：与官方版不同、与快照相同。没有“未查明”的。

**中文界面跑了一条**（`chinese`）：菜单的标题全部存出来比，复制、粘贴、撤销、重做、画一笔、存盘都按中文标题走通。译文官方版用自带的，另两个用各自提交里的 `.ts` 编。与官方版只差新增的菜单项；其中 Full Clone Sub-Xsheet 等还没有中文译名，上游也没有。

**查到一处以前不知道的旧毛病**，登记成已知问题 139：存色指定栅格关卡时的中间文件只按关卡名取名，同时开着的两个应用各存同名的关卡会互相踩。是三个应用同时跑才露出来的，官方版也有。工具改成每个应用一个临时目录，之后结果稳定。（后来修了，见下面“补上的缺口”。）

工具自己的测试现在 23 项，新加的有：崩溃、整窗逐像素、按内容登记、类别与第三方矛盾时登记不算数。

**从外面覆盖不了的**：

- 不带 Command 的 Shift、Option、Control 快捷键（会按所有者当时的输入法认）。用例里需要的都改走了菜单；带这些键的**拖动**可以。
- 向上拖的智能标签：只在应用自己看见 Control 键按下时才出现。
- 只在右键菜单里有的命令：只粘贴编号、只粘贴格子内容、列的几种批量开关。“只粘贴编号”用偏好设置覆盖了一半。
- 输入框里的字母（关卡名、从关卡表里按名字删）；数字可以填。
- 一条用例中途换偏好：拆成了几条。appdrive 的随机编辑（`fuzz`）没有搬，它要读应用内部的状态。
- 数位笔、拖放文件、输入法、文件对话框，同第一批。

**补上的缺口：画面没变的步骤不算一致**（2026-12-14，主会话判读时指出）。第二批 1124 步里有 104 步各方都“画面没变”，三方一致只说明三方都没变，等于没测。逐条分类：

| 类别 | 步数 | 哪些 |
|---|---|---|
| 本来就不该变 | 72 | 再选一次同一处 28、复制 14、对话框里填数 9（变的是对话框）、存盘和渲染 10（看文件）、没有做成而弹了对话框 11 |
| 不该变，但用例没有写明 | 8 | 删空格子、删锁住的列、声音贴进图画列各 1；剪切一帧以后应用自己已经选到第 1 帧，用例又选一次 5 |
| 应该变，用例选得不好所以看不出 | 23 | `cells_steps` 8（滚动的几行是同一张画；本来就是一格一张的列再 Reframe on 1's）、`cells_paste_numbers` 4（点到了窗口外面）、`level_frames_raster` 和 `_toonz` 4（工程里的画是空白的）、`levels_cast` 3（房间里没有关卡表）、`cells_sound` 2 和 `cells_delete_shifts` 2（删的是空格子） |
| 应该变而确实没有生效 | 1 | `level_frames_raster` 第 9 步：普通栅格关卡插入空帧不能重做，三方都这样，登记成已知问题 140 |

另有几步原来算“变了”，其实只是工具条上的按钮亮了（`cells_steps` 第 2 步、`cells_delete_shifts` 第 10 步），或几乎看不出（`columns_rich` 第 28 到 30 步，粘贴的列在窗口外面），一并改了。

改法：

- **工具**：我们的一方画面没变的步骤分三类列进报告：本来就不该变（工具认得的几种）、用例写明为什么不变（`unchanged <理由>`，写明了却变了也算失败）、应当改变而没有变（**算失败**）。后一类里是用例选得不好还是命令没生效，工具分不出，都要查清。只比画布、各个面板和别的窗口，工具条上的按钮不算。点到窗口外面、点没有完整露出来的列也算做不成。
- **用例**：上面 23 步都改成看得出效果的；工程里的 `t`、`r` 两个关卡画上了每帧不同的画；多一间带关卡表的房间 `cast`。

改完三方重跑全部 59 条，跑了两遍。第一遍有 10 处新的未登记差异，都查清了：

- **新发现一处上游改动**（5 处加 1 个文件）：偏好设成粘贴时只粘编号，往空列里粘贴，1.8.0 没有反应，现在照常粘贴格子，上游 `bfce113e7`。原来那条用例点在窗口外面，三方都没反应，正好盖住了它。
- `cells_sound` 的文件 1 处：用例改了，已知问题 123 留下的差别跟着变；逐步看过，旧版撤销 Increase Step 丢一格，我们的不丢。
- `levels_cast` 3 处：新房间里矢量缩略图的边缘，与别的房间同一条。

第一遍还有 2 步没做成，是新加的防护拦下的：`columns_rich` 里用例点了没有完整露出来的列，改了用例；`drag_extend` 拖动的终点在那样的列上，其实不会滚动，防护放宽到只管起点。

第二遍（`dfb698b40`）：59 条、1131 步，没有失败，没有应当变而没变的步骤；没变的 126 步里，114 步是工具认得的，12 步用例写明了理由。未登记的差异剩 1 处，是工具的归类：`fix_114_memory` 里官方版崩在第 2 步，Phase 0 快照这次崩在第 4 步，工具按“同一步”比，就把它算成了上游的改动。改成只要第三方也崩过、我们没崩，就归我们的修复；用这一遍的记录重出报告，未登记的是 0。应用没有为此再跑一遍。

存出来的 10 个 `.tlv` 与 Phase 0 快照逐字节相同，139 的修复没有改变输出。

**`fix_114_memory` 里我们的一方逐项核对过了。** 旧版每次的结果可以不同，差异整条放过；我们的一方改为与预期记录比（`cases/fix_114_memory.expected`，29 项）：每次撤销回到命令之前、每次重做回到命令之后（画面逐像素），Reset Step 以后存出的四列和全部撤销以后存出的四列逐格与手算的相同。全对。

**菜单栏只读应用自己的菜单，写成了硬约束**：`hands.m` 里只有一个函数碰菜单栏，第一项（系统的苹果菜单）连名字都不问，其余的要与应用的主菜单对得上才读。`build.py` 每次编都查没有第二条路，再插进一个小程序实际读一遍，不对就不留下库；每次启动应用也查，写进报告。

**已知问题 139 修了**（单独提交 `910f61f13`，输出不变，所有者可否决）：中间文件的名字带随机串，见那一条。官方版没有修，工具仍给每个应用单独的临时目录。合并以后，修复和新测试在 CI 的 Linux 三个构建、Sanitizers、arm64 上也都通过了（见第 10 节同日的里程碑）。

工具的测试现在 27 项。

**以下是动手之前的清点（2026-12-13）。**

要做的：把官方发行版 1.8.0 和我们的应用放在一起，做同样的操作，比结果（第 10 节 2026-12-14 的决定）。appdrive（8.117 节）编进了我们的头文件，驱动不了官方版和将来的 AppKit 版，所以另做一套。

这一节的结论都是在本机上实测的，用的是约 170 行的一次性探测代码，没有进仓库（留在共享笔记的 `sidebyside-probe/` 里）。

**结论**：做得成。第一批五条用例里的操作（打开场景、点格子换帧、格子的复制粘贴删除撤销重做、落笔和撤销、存盘、渲染）都已经在两个应用上各走通过一遍，两边同时在后台跑，不动鼠标指针。存出的场景文件和矢量关卡逐字节相同，画布每个通道最多差 1。唯一要定的是从哪里驱动，见下面的“两条路”。

**官方版与我们的关系**

| 项 | 结果 |
|---|---|
| 版本 | 官方版是上游的标签 `v1.8.0`（`065cc1404`，2026-06-19），只有 x86_64，自带 Qt 5.15.2，按 macOS 10.14 的 SDK 编 |
| 分叉基点 | `572d59ac5`（2026-10-28）。`v1.8.0` 是它的祖先，中间 256 个提交（不算合并 171 个，源码 327 个文件）；我们在基点之后又有 491 个提交 |
| 版本号 | 两边都自称 1.8，程序包的标识也相同，只能按进程号区分 |
| 存盘格式 | 同一个场景、同样的操作，两边存出的 `.tnz`、`.pli` 逐字节相同（`.tnz` 的历史里有到分钟的时间，比的时候要抹掉） |
| stuff | 结构相同，不完全一样：官方版带编好的翻译，主题、快捷键、几个房间和特效清单的内容不同，各自多几个文件。两边各用自己的一份，不混用 |

中间那 171 个上游提交里有许多看得见的改动，对照时都会冒出来，例如：表头控件单独一行、当前格子和列的外框、表格颜色；面板可以变成标签、工具属性面板；矢量画笔的自动闭合、自动编组、自动填充；粘贴到空列的修复；缩略图随宽度变；缺省栅格调色板；新的特效（Color Matrix、Drop Shadow）。

要把“上游改的”和“我们改的”分开，有一个现成的办法：`local/snapshots/2026-11-05_6d043a367_phase0-end` 里有 Phase 0 末尾的应用，只比分叉基点多 29 个提交。出现差异时拿它再跑一遍同一条用例：它与官方版也不同，就是上游的；它与官方版相同，就是我们的。

**官方版能不能在沙箱里起来**：能。

- 它没有签名，但也没有隔离标记，直接运行程序文件不会被拦，没有首次启动的系统对话框。应用自己的启动窗用 `preferences.ini` 的 `startupPopupEnabled=false` 关掉。
- 从 `/Applications` 复制一份程序包和一份 stuff（去掉个人的设置、历史、缓存），把副本里 `SystemVar.ini` 的每个路径都改到沙箱，再经 `run_app.py` 的写保护启动。改副本的 `SystemVar.ini` 是必要的：`-TOONZROOT` 不管缓存目录，官方版的缓存目录在 `SystemVar.ini` 里写死在真正的 stuff 下。
- 启动之前核实过：一个小程序装载官方版自己的 `libtnzcore.dylib`，问它解析出的每个路径，都在沙箱里。跑完以后查过，`/Applications/OpenToonz`、缓存目录和 `Application Support` 里没有新文件。

**无障碍接口能读到什么**（两边一样，Qt 5 的实现）

| 东西 | 能不能用 |
|---|---|
| 菜单栏 | 能。是系统菜单，按标题逐级找，能读到可用与否、快捷键。注意标题随选区变（选中格子后“Copy”变成“Copy Cells”），不可用的项硬发也会执行，所以工具要先看可用与否 |
| 对话框 | 能。标题、正文、每个按钮都有，按钮按标题按下有效 |
| 工具栏、房间页签、面板里的按钮、滑块、下拉框 | 能读到标题和位置。普通按钮按下有效；**可勾选的按钮（所有画图工具）按下只会变亮，不执行命令**，要在它的位置上点鼠标 |
| xsheet 的格子、列头 | 读不到，树里根本没有这个元素 |
| 画布、调色板的色块、关卡条 | 读不到，同上 |

读不到的几样只能按坐标点。**“窗口内的相对坐标”两边不通用**：我们的标题栏高 4 点（SDK 不同），缺省房间里画布还宽 86 点（多半因为 xsheet 的最小宽度变了，没有细查）。办法是给两边装同一份专用的房间布局（工具栏、画布、格子三块），窗口按内容区而不是外框定尺寸。这样试下来，内容区里的坐标两边完全一致，画布同样大、同样的缩放。

**三层观察试下来的结果**（`vector_basic` 一个场景）

| 层 | 结果 |
|---|---|
| (a) 画布像素 | 1338×880 的区域，各步都是约 3 万个像素差 1 级，全是背景的同一种灰（178 对 179），其余相同。同一个应用跑两遍逐像素相同。所以容差定 1 级就够 |
| (b) 文件 | `.tnz`、`.pli` 逐字节相同。渲染出的 png 不同：每帧约 2.4% 的像素不同，1.1% 超过 4 级，都在线条边缘。这就是 Phase 1 把矢量渲染改到 CPU 上的变化（`nexttoonz_phase1_release_note.md`），所有者已经认可。所以“帧逐字节比”对带矢量的场景不成立，这些场景要按边缘容差比，或者只比栅格场景 |
| (c) 整窗截图 | 能成对存。外接屏是 1 倍、iMac 自带屏是 2 倍，窗口要固定在同一块屏上 |

**两条路：从进程外面驱动，还是从里面**

| | 外面：单独的驱动程序 | 里面：插一个只用 AppKit 的小动态库 |
|---|---|---|
| 是不是黑盒 | 是 | 操作和观察仍然只有鼠标键盘事件、无障碍接口、窗口截图和文件；不含 OpenToonz 的任何头文件，官方版、我们的、AppKit 版用同一个二进制。但它确实在进程里面，要算“灰盒” |
| 系统权限 | 要“辅助功能”和“录屏与系统录音”两项，现在都没有 | 不要 |
| 抢不抢鼠标 | 事件可以投给指定进程，理论上不抢；没有权限，没能试 | 不抢，实测指针没有动过 |
| 抢不抢前台 | 启动时会抢到前台，之后可以还回去 | 启动时抢 0.03 到 0.22 秒，之后一直在后台 |
| 剪贴板 | 两个应用和所有者共用系统剪贴板：不能同时跑，还会冲掉所有者的内容 | 换成应用自己的，互不相干 |
| 事件走的路 | 与真人操作最接近 | 从应用的事件队列进去，跳过系统的窗口命中判断；模态对话框开着时不如真人可靠 |
| 试过没有 | 没有。没有权限时投递的事件会被系统悄悄丢掉，不报错 | 试过，上面的结果都是这样得到的 |

外面那条路的授权有个代价：系统按“负责进程”记权限。查过，从这里运行的程序，负责进程是 `claude` 本体（标识 `com.anthropic.claude-code`，不是 Claude.app）。勾选它，等于让这台机器上所有的 Claude Code 会话都能控制任何应用、看整个屏幕。要缩小范围，可以把驱动程序做成一个单独的小应用，只给它授权；它不是从 `claude` 里直接起的，才会单独记账。这一点没有试。

倾向走里面这条：不要权限，不打扰所有者，两边可以同时跑，而且已经试通。“黑盒”由规矩保证：动态库只准用系统的框架，出现 OpenToonz 或 Qt 的头文件、符号就算错，用一条检查盯住。真正需要外面那条路的，是系统级的行为（拖放文件进窗口、数位笔、输入法），等有这样的用例再说。

**对所有者的打扰**：两个窗口各出现约半分钟，在别的窗口后面，不抢鼠标，键盘焦点在启动时丢不到四分之一秒。每条用例约 25 到 35 秒，两边同时跑。五条约 3 分钟，22 条约 10 到 15 分钟。随时可以跑，最好不是正在打字的时候。

**试验中的一次失误**：加私有剪贴板之前，有一次两边都按了复制和粘贴，冲掉了当时系统剪贴板里的内容，找不回来。之后的试验查过，系统剪贴板的计数没有再变。

**没有验证的**：外面那条路的任何一步；数位笔的压力；文件对话框；Qt 自己弹出的右键菜单；带 OpenGL 的 3D 视图；中文界面；`vector_basic` 以外的场景。

**“有意不同”清单的初稿**（工具做出来时进 `tools/sidebyside/known_differences.yaml`）

- 我们的，画面：Phase 1 的矢量渲染边缘；已知问题 132（一格的声音列会响）；`nexttoonz_phase2_release_note.md` 里列的其余几条。
- 我们的，操作：111、114、115、122 到 127、130。
- 上游在 1.8.0 之后改的：上面那一类，逐条遇到再登记，写上游的提交号。
- 环境：标题栏高度；标题里的编译日期；文件历史里的时间；背景灰差 1 级。

**要主会话定的**（已定：1 取 (c)，2、3 取 (a)，4 用；第 10 节 2026-12-14）

- **Q-SBS-1 从哪里驱动。** (a) 里面，只用系统框架的动态库；(b) 外面，要所有者授权两项；(c) 先 (a)，需要系统级行为的用例再加 (b)。倾向 (c)。
- **Q-SBS-2 布局。** (a) 专用的三块面板的房间，画布和格子的用例都用它；(b) 缺省房间，逐面板找锚点。倾向 (a)，另加几条只截图、不操作的用例看各个缺省房间。
- **Q-SBS-3 渲染帧怎么比。** (a) 栅格场景逐字节，带矢量的按边缘容差（参考工程已有的那套），登记为“有意不同”；(b) 一律拿 Phase 0 末尾的快照当第三方。倾向 (a)，有疑问的再用 (b)。
- **Q-SBS-4 Phase 0 末尾的快照当第三方**，用来分清差异是上游的还是我们的。倾向用，只在有未登记的差异时跑。

### 8.127 最后一次合并上游（2026-12-24）

**做了什么。** 所有者 2026-12-24 说“你推荐下一步做什么就直接做”，主会话选了这一项（8.125 节第 7 项）。分支 `wip/upstream-merge`，从 `nexttoonz/phase0` 的 `a13d9df05` 开，用 `tools/upstream/merge.sh`（改名阈值 25%）合到上游 `0a794c66a`，中途不再追上游。合并基 `572d59ac5`，之后上游有 70 个提交（不算合并提交是 50 个）。8.125 节写的“落后 13 个”是 2026-11-19 本机取回时的数，之后上游又进了不少。合并提交 `8c622ec70`，之后六个提交：并排对照的新类别（`5a826f5b1`）、设置文件的钉住字节（`748c2c76a`）、appdrive 的六份记录（`7933f8e08`）、TEnv 的并发载入（`748bb87f1`，已知问题 158）、并排对照的登记（`6f526428b`）、文档。只在本地分支上，没有合进 `nexttoonz/phase0`，没有推送。布局、改名、AppKit 都没有动。

**冲突：14 处内容冲突，0 处文件位置的提示**（试合 `--dry-run` 与真合相同）。解法的原则：我们的结构为准（核心不带 Qt、引擎 API、搬过的文件、修过的已知问题不被冲回去），上游的修复尽量收下，落到代码现在的位置。

| 类 | 文件 | 解法 |
|---|---|---|
| 以我们为准，上游的修复搬到现在的位置（8） | `toonz/drawingdata.cpp` | 上游让粘贴样式没变的矢量帧时直接复制整幅图（区域和填色照旧）。这段代码我们已搬到 `toonzlib/drawingdatacore.cpp`，改在那里（`keepsStyles()`） |
| | `toonz/xshcellmover.cpp` | 上游 `317ee813e`（时间轴上移动格子，重做时列不对）就是我们的已知问题 126，已在 `toonzlib/tcelldrag.cpp` 修过。留我们的 |
| | `image/tzm/tiio_tzm.cpp` | 我们的换行（CRLF 改 LF）和 creator 字符串，加上游的析构：不再抛异常，出错时记日志 |
| | `toonzlib/thirdparty.cpp` | 上游的 `resolveToolDir()`（FFmpeg、Rhubarb 的路径为空时不再崩），找程序目录用我们的 `programDir()`（已知问题 63，不靠 `QCoreApplication`） |
| | `toonzlib/preferences.cpp` | 上游的新设置项 `syncSceneAndLevelView`，按我们的条目写法 |
| | `toonzqt/fxsettings.cpp` | 析构两边都要：上游先注销观察者，我们再关直方图的渲染 |
| | `stdfx/shaderfx.cpp` | 我们的 `installShaderFxs`；上游的参数改名（`concept` 是 C++20 的关键字）自动合入 |
| | `common/tvectorimage/tstroke.cpp` | 两边都把笔画 id 的计数改成了原子的（已知问题 33），留我们的注释 |
| 两边都留（2） | `tnzbase/trasterfx.cpp`、`common/tfx/tmacrofx.cpp` | 上游的“精确色谱”（`018fb61b9`、`ecdc40f12`）留给声明要全精度存盘的特效（`preciseSpectrumAlias`，宏特效的成员用自己的别名）；其余参数用我们的精确别名（已知问题 150），上游 `getValueAlias(frame, n)` 的调用改成 `getValueAlias(frame)` |
| 构建，以我们为准（2） | `toonz/sources/CMakeLists.txt`、`tnzext/CMakeLists.txt` | 所有 Mac（含 arm64）都从源码编带着的 SuperLU 4.1，不用 Homebrew 的。语言列表里的繁体中文自动合入 |
| CI（2） | `workflow_windows.yml` | 我们的（Windows CI 停用，已知问题 103） |
| | `workflow_macos.yml` | 我们的，加上游打包时拷 Homebrew 库的一步（见下表） |

**不是冲突但必须改的一处。** 上游 `7dc554613`（矢量区域计算快约 50 倍）在 `tcomputeregions.cpp` 里用了 `QRunnable`、`QThreadPool`，无 Qt 构建编不过。改成核心里的一个小线程池（`std::thread`，按需建，最多每个处理器一个；只把活交给空闲的线程，没有空闲的就由调用者自己做，与上游的规则相同）。

**CI 的取舍。**

| 上游的改动 | 提交 | 取舍 | 理由 |
|---|---|---|---|
| 打包时把经 `@rpath` 引用的 Homebrew 库拷进应用包，包括 GCC 运行库的查找 | `7c01115f6`、`5ff99f77e`、`d8ada05f4`、`f1882b959`、`04b742811` | 收，放在 Modify Library Paths 之前，只在打包的运行里跑 | 我们的包同样会漏这些库。打包只在 master、手动触发、带 `package` 标签的 PR 上做，所以这一步要到下一次打包的运行才真正跑到 |
| Homebrew 下载失败时重试 | `f58c46d84`、`017bafd0d` | 收，改在 `ci-scripts/macos/brew_install.sh`：最多三次，只有日志里是下载失败才重试 | 我们装包走这个脚本，不在 workflow 里 |
| 没有缓存也能构建、`actions/cache` | `f58c46d84` | 不收 | 我们用 ccache 和自己的缓存键 |
| macOS CI 只在 Apple Silicon 上跑（`macos-15`） | `ca0794ba1` | 不收 | 我们钉住 homebrew-core，arm64 和 x86_64 各跑一份；x86 macOS 是首要平台 |
| 系统的 SuperLU、automake 的 `config.sub`、openjph、openexr | `b26db5de6`、`eef573e21`、`625883277`、`bf809497c` | 不收 | 我们编带着的 SuperLU 4.1，不需要这几个包 |
| `macdeployqt` 的 `lzocompress`、`lzodecompress` 参数，`QT_PREFIX` | `7c01115f6` 一带 | 不收 | 第 13a 步起 LZO 在进程里，这两个辅助程序没有了；Qt 的路径照我们的写法 |
| Windows：v142 工具集、`windows-2022` | `7a1f38d26` | 不收 | Windows CI 停用 |
| AppVeyor 的编译时间 | `bd6565909` | 收（自动合入） | 不影响我们，AppVeyor 不跑这个仓库 |
| clang-format 的检查改到 Ubuntu 24.04 | `439f73b71` | 收（自动合入） | |

**上游带来的行为和输出变化**（给所有者看；默认都照上游）。

| 变化 | 上游提交 | 碰到什么 |
|---|---|---|
| GIF 输出多了“Optimize”选项，**默认关**；关着时滤镜链与原来逐字相同，默认输出不变。选项名变成“Mode (Optimize off)”“Max Colors (Optimize off)”“Optimize (up to 5 fps, 32 colors)”。只有用户亲手点过才记住选择（`GifOptimize`） | `e932c6e02`、`8ff2cf3be`、`7f97267f4`、`2b86c40c5`、`47eca0b2c`、`1c985c665` | 输出设置的界面 |
| File 菜单新命令“Open Project Folder”，没有快捷键 | `c76226f7b` | 菜单模板和快捷键文件各加一行；并排对照的 `menus`、`chinese`（`um-menus`，中文界面里没有译名） |
| 新设置“Sync Scene and Level View (Zoom / Pan)”，**默认开**：在场景和关卡编辑之间切换时，缩放和平移跟着走。在 Preferences > Viewer 和 Level Strip 的面板菜单里 | `c003fb8cf` | 设置文件的钉住字节（每份多一行，`748c2c76a`）；并排对照里关卡编辑时画布上的画和两条标尺挪了位置（`um-level-canvas`、`um-level-window`、`um-ruler-top`、`um-ruler-left`）。关掉这一项重跑 `level_frames_vector`、`levels_new`，画布与 Phase 0 逐像素相同 |
| 视图按自己所在窗口的像素比工作，支持 125%、150%、175% 的显示缩放；摄影表的线按像素对齐，当前列的框不再多出一个像素；视图和标尺的中心从 `width() / 2` 改成 `width() * 0.5` | `7ccd773ee` | 本机（Retina 屏旁边接 1 倍的外接屏）矢量笔刷的分段步长减半，画出的笔画控制点不同：appdrive 六份记录只有矢量图像的摘要变了（`7933f8e08`）。并排对照里摄影表和横向时间线的列头（`um-xsheet-*`、`um-horizontal-header`）；演员表房间的视图宽是奇数，整个场景右移一个像素（`um-cast-canvas`、`um-cast-window`） |
| 矢量区域计算快约 50 倍；粘贴样式没变的矢量帧时照搬区域和填色 | `7dc554613` | golden 全部照旧通过，没有一个场景的结果变了；读带填色数据的 pli 时重算区域，碰出了已知问题 158。并排对照里已知问题 130 的两个用例存出的 pli 字节又变了，画不变；剪切再撤销以后存出的与原文件逐字节相同（`um-fix-130-files`、`um-fix-130-saved-unchanged`） |
| 负的 Shrink 放大渲染（预览、输出、任务、tcomposer） | `91550c406` | tcomposer 的帮助文字多一句 |
| 新特效 Tone / Highlight、Cel Color Keep、Cel Color Expand；特效设置里的索引色和组列表、从视图里取色号、滑块范围和可设关键帧的选项、全精度参数、按源的像素格渲染 | `4760f42f6`、`14791c804`、`0cbae2498`、`bc65c6320`、`795bcb774`、`bcc10cd02`、`36f836d74`、`ecdc40f12`、`19045163f`、`018fb61b9` | 特效浏览器多三项 |
| 繁体中文（台湾）的翻译 | `a0a774447` | |
| 文件浏览器记住选中的文件、新建文件夹时改名一致、刷新时保留 SVN 的根 | `004e55e3a`、`f9d4f4003`、`61bddd465` | |
| 修复：当前样式变成 MyPaint 笔刷时卡顿；改方向前断开摄影表的滚动条；横向滚动时间线时列头不再多余地重画；Linux 上重选摄像头；渲染农场改用 `getaddrinfo`；FFmpeg、Rhubarb 路径为空时不崩；Linux 上找 `svn` 而不是 `svn.exe`；TZM 写出器析构不再抛异常；时间轴移动格子重做的列（我们的 126） | `9000a3981`、`329f247b8`、`c09fc4483`、`bf29bfee1`、`5b04a7f94`、`21ec6321a`、`51dc602e6`、`317ee813e` | |
| MSVC 警告、Quantel 和 AVL 的大小转换 | `3e27f44ed`、`483e3594e` | 无 |

**验证**（都在 `748bb87f1`，最后一个改代码的提交；之后的两个提交只改并排对照的登记和文档）。

- `tools/full_run.sh`：无 Qt 698 个、ThreadSanitizer 697 个、Qt 1165 个测试全部通过；appdrive 22 条，记录逐字节相同，没有 `CACHE` 行。第一次跑时 Qt 的 8 个设置文件测试失败（上游的新设置项），appdrive 6 条记录不同（见上表 `7ccd773ee`）；第二次跑时 ThreadSanitizer 报了已知问题 158。都修了才有这次的结果。
- `ci-scripts/check_core_links.sh`：12 个核心库，没有 Qt，没有 OpenGL。
- Linux 虚拟机（`nt-asan`，ASan + UBSan，全部目标）：1114 个测试 1113 个通过，没过的是虚拟机里一直不过的 `golden_fx_sweep_font_a`。设置文件的 Linux 钉住字节就在虚拟机里重写，每份只多新设置项那一行。
- 并排对照全量：69 个用例、1191 步，官方版、Phase 0 快照、我们的三方，在 `local/runs/sidebyside/upstream-merge`；第一遍有问题的 68 个用例重跑了一遍（`again/`）。合并带来的差异登记成新的一类 `upstream-merge`（13 条，`tools/sidebyside/known_differences.yaml` 末尾），每条都查到了上游的提交（见上表）：摄影表列头（三个房间）和横向时间线的列头、上边和左边的标尺、关卡编辑时的画布、演员表房间的画布、菜单、已知问题 130 的两处文件。界限按量到的最大值收紧。登记以后，第一遍剩 4 个用例有问题，重跑那一遍剩 1 个，没有一个用例两遍都有问题，都是环境：`columns`、`cells_steps`、`drawings_created_1` 三方同时报“系统剪贴板被动过”（重跑都过；`columns` 那一遍因此复制失败，后面几步三方各走各的）；`drawings_created_3`、`drawings_created_4` 是官方版文件里的修改时刻（已知问题 138，跨了分钟就不同）。合并之前登记过的条目一条没改；已知问题 130 的两条文件条目的摘要对不上了，另登记在 `upstream-merge` 里。

**碰到的已知问题。** 33（上游同样把笔画 id 计数改成原子的）、126（上游另修了同一处）、150（精确色谱留给要全精度的特效）各补了一句；158 是新的，已修。

**所有者能不能上手试。** 能。合进来的东西都在应用里：File > Open Project Folder；Preferences > Viewer 的 Sync Scene and Level View（默认开，在场景和关卡编辑之间切换看缩放是否跟着）；输出设置里 GIF 的 Optimize；特效浏览器里的三个新特效。启动应用要用 8.124 节的沙箱命令。演示壳没有新的可见能力。

**以后。** 不再整支合并上游，只挑需要的修复（计划 D9）；Phase 3 开头另合上游的 Qt6 通道（#6919）。

### 8.128 改名为 NextToonz（2026-12-25）

**决定（2026-12-25，所有者说接着做改名，主会话拍板；问 3、问 8 单独报给所有者，他可以改）。** 清单分四层（9.17 节），第 1 到 3 层改，第 4 层不动。各问的答案：

| 问 | 决定 |
|---|---|
| 1 版本 | 窗口标题“NextToonz 1.8”，版本号不变，怎么编另议 |
| 2 关于 | 图下加一行“NextToonz, based on OpenToonz”；版权和许可文字照留 |
| 3 图 | 只改文件名（`NextToonz.icns`、`nexttoonz.svg`、`nexttoonz_logo.svg`、`org.nexttoonz.NextToonz.png`），不改图：图标、启动画面、启动窗口的字标里仍画着 OpenToonz，等所有者给新图 |
| 4 指向上游的链接 | 链接和说这些网站的文字都不动。“启动时检查新版本”默认关；即使打开也不发请求（设置和代码留着，入口处直接返回，注释写明等我们自己的发布地址）。**这是行为变化** |
| 5 bundle id | `org.nexttoonz.NextToonz` |
| 6 stuff 的位置 | `/Applications/NextToonz/NextToonz_stuff` |
| 7 旧的项目根 | 文档、桌面里的 `OpenToonz` 存在时也列为项目根，排在 `NextToonz` 之后，只读它的项目列表，不建、不复制、不改写（在里面打开、存项目是用户自己的操作） |
| 8 迁移 | (b)：产品代码不自动迁移，新应用里没有旧 stuff 的路径；`tools/rename/import_settings.py` 手工导入 |
| 9 写进文件的名字 | 仍是 OpenToonz，存出的文件与改名前逐字节相同 |

**做了什么。** 分支 `wip/rename`，从 `wip/layout` 的 `ced4271dc` 开。

- **第一个提交先护住两个名字**（`359229a55`，在任何启动新名字应用的步骤之前）：`tools/sandbox/run_app.py` 和并排对照对 NextToonz、OpenToonz 都禁止读写 `/Applications/<名>`、`~/Library/{Caches,Application Support}/<名>`、`~/Documents/<名>`、`~/Desktop/<名>`；给程序的用户目录里放两个空的 `OpenToonz` 项目文件夹代替真的；并排对照按包自己的可执行文件名复制包，官方版那一侧照旧是 `OpenToonz.app`。
- **名字拆成两个**（`tversion.h`）：应用名 `NextToonz` 决定窗口和对话框标题、Qt 的组织名和应用名（因此 `~/Library/Caches/NextToonz`、`Application Support`、QSettings 都与 OpenToonz 分开）、Linux 的 `~/.config/NextToonz`、Windows 注册表根 `SOFTWARE\NextToonz\NextToonz`、农场的配置目录；写进文件的名字 `OpenToonz` 另设（`TEnv::getFileWriterName()`、`getFileWriterFullName()`），用在场景和 batch 文件的 `<generator>`、关卡的 creator、OCA 的 `originApp`。
- **包**：CMake 工程名和目标 `NextToonz`，`NextToonz.app/Contents/MacOS/NextToonz`；包里的 `SystemVar.ini` 指向 `/Applications/NextToonz/NextToonz_stuff`。Linux 安装到 `/opt/nexttoonz`（`lib/nexttoonz`、`share/nexttoonz`、`bin/NextToonz` 加小写链接 `nexttoonz`），desktop、appdata、图标是 `org.nexttoonz.NextToonz.*`。CI 产物 `NextToonz-…`、`NextToonz.dmg`。Windows 的 workflow、注册表脚本（`ci-scripts/windows/NextToonzRegistrySetup.bat`）跟着改，没有编过、没有试过。
- **项目根**（问 7）：`ToonzFolder::getProjectsFolders` 先列（必要时建）`<文档或桌面>/NextToonz`，再列存在的 `<文档或桌面>/OpenToonz`；新项目仍进第一个。测试 `toonzlib.ProjectsFolders`（两套构建都有）用临时的家目录钉住：旧的不存在就不列、不建；存在就排在后面；同名的文件不算；列的时候不往里写。
- **新版本检查**（问 4）：`latestVersionCheckEnabled` 默认 false，`MainWindow::checkForUpdates` 入口直接返回。设置文件的钉住字节因此每份只变这一行（`102680e3a`，Linux 的照改，在虚拟机里核对）。
- **界面文字**：关于、崩溃窗口、启动窗口、启动画面上的两句、偏好设置里说产品的句子（重启、FFmpeg 和 Rhubarb 没有随附、项目根的两个勾选项、版本检查）、清缓存的提示、像素模式和图像序列的提问、快捷键窗口的标题和方案名（内部 id `defopentoonz` 不变）、对话框的标题“NextToonz”。24 个 `.ts` 里这些消息的原文和译文一起改（264 条），翻译不丢。新加的“NextToonz, based on OpenToonz”有简体中文和日文译文（`c56ec97b7`，主会话要求至少这两种），其余语言显示英文。不改的：说 OpenToonz 网站的句子（报告问题的页面、本地手册的说明），“OpenToonz files (.tnz, .pli, .tlv)”和“OpenToonz Vector Level”（说的是格式），已经作废的消息。
- **手工导入**（问 8）：`tools/rename/import_settings.py` 把旧 stuff 的 `profiles`、`library`、`fxs`、`studiopalette` 复制进新 stuff：只读旧的，只复制新的里没有的文件（独占创建、保留时间），同名的不覆盖、列出来，跳过链接、`.log`、`.DS_Store`，不复制 `projects`；默认只列不写，`--apply` 才复制；拒绝两边重叠、拒绝往 `/Applications/OpenToonz` 里写、拒绝新 stuff 还不存在。测试（`test_import_settings.py`）只用临时造的文件夹，在 `run_app.py --guard-only --no-read` 下跑；没有对所有者的真目录运行过。
- **并排对照的登记**：新类别 `rename`，两条按规则登记的条目（`rename-steps`、`rename-files`）：对话框、窗口标题、存下的文本，把 NextToonz 读成 OpenToonz 以后两边完全相同的，才算这一条；没有放宽任何像素界限。
- **工具**：`full_run.sh`、appdrive（按包的可执行文件名启动，目标文件路径认 `NextToonz.dir`）、golden 和 cli 的 CMake（`$<TARGET_FILE_DIR:NextToonz>`）、cli 测试里 `SystemVar.ini` 的位置、`tools/nt/ntpy/tcomposer.py` 的 Linux 库目录。

**不动的**（第 4 层）：文件扩展名和格式、`TOONZROOT` 等变量名（包括 `OPENTOONZROOT`、`OpenToonzPROFILES`）、tcomposer 等程序名和命令行、农场的 `opentoonz.conf` 文件名、剪贴板格式 `application/x-opentoonz-*`、摄像头标定文件的标识、内部属性名、stuff 里的画笔和示例、测试夹具里的文字、上游的构建文档（布局第 11 步）、历史记录（`tools/vm/records`、本文前面各节）。Windows 缩略图提供程序的 `progId` 也没改：要改得连同它的 CLSID 一起换，Windows 不在目标里。

**会改变输出或界面的。**

- 界面上的产品名（上面那些文字和标题），关于窗口多一行。
- bundle id 变了，macOS 把它当成另一个应用：摄像头、麦克风要重新授权，窗口恢复的偏好分开。
- 用户数据换了位置：第一次启动等于全新安装，旧设置要用导入脚本自己带过来；旧的项目根照样看得见。
- 新版本检查默认关，打开也不发请求。
- 存出的文件不变。证据：ctest 里所有存盘的摘要（golden、appdrive 的 `file` 行）都没变。

**验证。**

- ctest：`build/noqt` 699 个全过；`build/dev` 1160 个（多了 `toonzlib.ProjectsFolders` 两条）全过，第一遍只有 8 条设置文件的测试因为版本检查的默认值不过，重写钉住字节以后过了。
- appdrive 22 条用例在新应用里重录（`7dd90f35e`）：每份与原记录只差对话框标题里的名字（85 行），把 NextToonz 读成 OpenToonz 以后逐字节相同；`file` 行（存盘的摘要）一行没变，没有 `CACHE` 行。
- Linux 虚拟机（`nt-asan`）：1117 个测试 1116 个过，没过的是虚拟机里一直不过的 `golden_fx_sweep_font_a`；Linux 的设置文件钉住字节、`~/.config/NextToonz`、cli 测试的 `SystemVar.ini` 都对。
- 全量运行（`tools/full_run.sh`，在已知问题 159 修好以后的 `58a62d500` 上）：noqt 701、noqt-tsan 700、dev 1160 全过，appdrive 22 条与记录逐字节相同。
- `check_core_links.sh build/dev`：12 个核心库不链 Qt、不链 OpenGL。包里的 `Info.plist`、`SystemVar.ini`、图标核对过。
- 沙箱里启动新应用 40 秒（两个名字的真目录连读都禁止）：它在给它的用户目录里只建了 `Library/Caches/NextToonz`，没有任何 OpenToonz 的目录；所有者的 `settings.naco_siren` 前后一样；进程结束后没有留下。
- 并排对照全量（官方版、Phase 0 快照、我们的，69 个用例，`local/runs/sidebyside/rename`）：没有未登记的差别，没有不稳定的。画布 1161 处、文件 128 处，与布局之后那一次（`local/runs/sidebyside/layout`）一样多；步骤多出的 1244 处全是 `rename-steps`（每一步的窗口标题），`rename-files` 这次没有用到。

**所有者能不能上手试。** 能，在沙箱里：`tools/sandbox/run_app.py -- build/dev/toonz/sources/toonz/NextToonz.app/Contents/MacOS/NextToonz`。要像平常一样不经沙箱用，得先建 `/Applications/NextToonz/NextToonz_stuff`（仓库 `stuff/` 的副本，同 OpenToonz 的老办法），这一步由所有者自己做；然后可以先 `tools/rename/import_settings.py` 看会复制什么，再加 `--apply` 带过来旧设置。演示壳没有新的可见能力。

## 9. 引擎 API 的第一版

D3 定了形状：无模板、`noexcept`、具体类型的 C++ 头，错误用返回值，不暴露 Qt 类型和 `TRasterPT<T>` 之类的模板实例；C ABI 等第一个非 C++ 消费者出现时从它机械派生。本稿只定第一版覆盖什么、什么时候出现。

**第一版只覆盖离线渲染**，也就是 tcomposer 今天做的事：

- `nt::Engine`：用一个配置创建（stuff 目录、键值存储、主线程派发器、线程数、日志回调），进程里一个。它负责注册特效和格式（今天 tcomposer 的 `main` 里那一串初始化）。
- `nt::Scene`：打开、保存、帧数、摄像机尺寸、输出设置；打开失败返回错误码和一段消息。
- `nt::RenderJob`：渲染一段帧，结果要么写文件（按场景的输出设置），要么交给调用方一块像素缓冲（宽、高、行距、像素格式，平铺的 `uint8_t*`，不是 `TRaster32P`）；进度和取消用回调。

**为什么从这里开始。** tcomposer 是现成的、被 golden 测着的唯一消费者：把它改成只经引擎 API 调核心，渲染结果必须逐字节不变，这一步就有了最强的验收。iPad 的第一个垂直切片（打开一个桌面存的场景、画一帧）用的也正是这一组接口。界面的其余部分（xsheet 编辑、工具、Handle）要等第 16、17 步之后才有稳定的东西可以包。

**什么时候出现。** 第 11 步，在线程那一步之后：引擎要持有派发器和线程池，这两样第 9 步才有。头文件从第一天起不带 Qt；实现可以在库还没迁移完时照样链接 Qt，随着后面的步骤自然变成不带 Qt。头文件放在 `include/engine/`，实现是一个新库 `nexttoonzengine`，tcomposer、tconverter、tcleanupper 先后改用它。

**以后的版本**：第 16 步之后加 xsheet 的读与基本编辑、关卡与帧的访问、变更通知（观察者），第 21 步之后加命令。到 Phase 4 由这些头派生 C ABI。

### 9.1 第 11 步的盘点与拆分（2026-11-25；拆分和 Q11 的决定见第 10 节）

主会话要求先盘点、后写代码（第 10 步里程碑定之前不开第 11 步的代码）。对照的要求：`doc/nexttoonz_cli_ci.md` 第 3 节（`render` 只出像素缓冲不写文件、`--progress` 的逐帧事件、退出码、像素哈希）、本节上面的第一版范围（`nt::Engine`、`nt::Scene`、`nt::RenderJob`），已知问题第 48 条的 (c)（帧号显式传下去），以及将来的只读视图（`inspect`，cli_ci 的 C4）。

**tcomposer 今天做的事**（`tcomposer/tcomposer.cpp`，1046 行；都要分进引擎或留在外壳）：

| 部分 | 今天在哪 | 归属 |
|---|---|---|
| 参数（TCli：`-o`、范围、`-step`、`-shrink`、`-multimedia`、`-nthreads single/half/all/n`、`-maxtilesize`、`-<前缀>ROOT` 等路径）、`-farm`、`-id`、`-tmsg`（`TMsgCore` 的套接字）、`TFarmController` 进度、`tcomposer.log`（`TUserLogAppend`）、`DVGui::info`、耗时统计 | `main` | 外壳（cli_ci 3.7：农场参数不进引擎） |
| `QApplication`、`TThread::init()`（Qt 派发器）、`setlocale(LC_NUMERIC)`、`TBigMemoryManager` 的内存不足处理、`TEnv` 的 stuff 目录与路径参数、`Preferences`、`TMeasureManager` 的摄像机单位、工程根、库目录（图案、笔刷、调色板、`TImageStyle`）、缓存目录 | `main` | `nt::Engine` 的创建（配置：stuff 目录、派发器、线程数、日志回调；`Preferences` 到第 15 步前仍在内部） |
| 插件（`PluginLoader::load_entries`，在 toonzqt 里）、`TGLView::install()`（tnzglview）、`loadShaderInterfaces`（ShaderFx） | `main` | 引擎不能依赖 toonzqt：插件和 GL 由外壳经引擎配置里的钩子装上（提议 Q11-F） |
| 格式与特效注册（`Tiio::defineStd`、`initImageIo`、`initSoundIo`、`initStdFx`、`initColorFx`） | `main` | `nt::Engine` |
| 打开场景：`loadSceneProject`、`FilePathProperties`、`TImageStyle::setCurrentScene`（第 51 条）、`scene->load`、`UnsetPremultiplyOptionsInPngLevels`、加载失败的 -2 | `main` | `nt::Scene::open`，返回错误码和消息；当前场景由 `Scene`/`RenderJob` 管（顺带处理第 51 条） |
| 输出路径（`-o` 或输出设置、`+outputs/$scenename.tif`、`decodeFilePath`）、范围、步长、缩小、线程数、分块的默认值取自输出设置；关掉被动缓存 | `main` | `nt::RenderJob` 的选项（不给就取场景的输出设置） |
| `generateMovie`：时间伸缩、立体、场序（`m_frameB`）、`buildSceneFx`、`MovieRenderer` 或 `MultimediaRenderer`，然后 `QCoreApplication::exec()` 等 `onSequenceCompleted` 里的 `quit()` | `generateMovie` | `nt::RenderJob::run()`：开始，再用派发器的 `waitUntil` 等结束（第 9、10 步已经让 `TRenderer` 这样等） |

**`MovieRenderer` 里与第一版有关的事实。**
- 它是 `QObject`（只为一个 `onCanceled` 槽），`onRenderFinished` 在多线程写电影格式时用 `QEventLoop` 加 `QTimer` 等半秒；`MultimediaRenderer` 也是 `QObject`。引擎的实现可以照样链接 Qt，这两处不挡第 11 步，但要记进无 Qt 的待办。
- 写文件以前，每帧在 `saveFrame` 里做后处理：64 位转 32 位（格式不支持 64 位时）、线性色彩空间与伽马、水印（`addMark`）、场景编号（`Preferences`）。只出像素缓冲时，缓冲必须是这一步之后、交给写出器之前的栅格，否则与写文件的结果对不上。所以缓冲输出要在 `MovieRenderer` 里加一个"把后处理过的栅格交给调用方、不写"的出口，而不是另写一个渲染端口。
- 帧完成、帧失败的通知（`Listener::onFrameCompleted/onFrameFailed`）在渲染线程上调，按帧顺序（电影格式）或不按（单张图片，可能几个线程同时存）；序列结束在主线程上（第 10h 步钉住的那条）。返回 false 就停止渲染，这正好是取消。
- **要先查实的一处（可能是老 bug）**：一帧渲染失败时 `onRenderFailure` 置 `m_failure`，`onRenderFinished` 于是不调 `onSequenceCompleted`，而 tcomposer 只在那里 `quit()`。照代码看，tcomposer 遇到渲染失败的帧会一直卡在 `exec()` 里。11a 用一个必然失败的帧验证；是真的就记进已知问题，修法随 11c（`run()` 以 `TRenderer` 的结束为准，不以 `onSequenceCompleted` 为准）。

**第 48 条的 (c)。** 两层：
- 栅格样式特效的帧号：`computePaletteFx`（`tropcm.cpp`）用 `plt->getFrame()`，而 `TRasterStyleFx::Params` 本来就有 `m_frame`。把帧号从 `tcolumnfx.cpp` 经 `TRop::convert` 的调色板重载传下去，就不必为样式特效锁住并切换共用调色板（`PaletteFrameScope::StyleFxs`）。输出不变（10d' 已经让它取对帧），改的是接口，便宜。
- 动画调色板的颜色：`TPalette::setFrame` 把关键帧插值写进调色板自己的样式，颜色就是调色板的状态。要"显式传帧"，得在渲染时用按帧做的调色板快照（克隆一份、设到那一帧、只读），替掉锁住共用调色板这件事。改动大一些，也影响并行度和内存，要单独量。

**提议的拆分。** 每一子步单独可合，验收都是 golden 与 1、8 线程逐字节相同，外加各自的测试：
- **11a（先钉住）**：tcomposer 的命令行行为做成 characterization 测试，对改之前的代码写：一组命令行（范围、步长、缩小、`-o`、`-nthreads` 的几种写法、`-maxtilesize`、多媒体模式、场景不存在、不属于工程、坏参数）的退出码、标准输出里的行、写出的文件名和帧数；渲染失败的一帧（上面那个疑似卡住的地方，先加超时）。不改代码。
- **11b**：`include/engine/` 的头（`nt::Engine`、`nt::Scene`、`nt::RenderJob`、`nt::PixelBuffer`、`nt::Status`），按 D3：无模板、`noexcept`、错误用返回值、不带 Qt 和 `TRasterPT`；新库 `nexttoonzengine`，内部用 toonzlib（照样链接 Qt）。头在无 Qt 构建里编译一次（只包含，不链接），证明不带 Qt。测试：引擎创建、打开参考工程的场景、帧数、摄像机、输出设置，打开失败的错误码。
- **11c**：`RenderJob` 写文件，tcomposer 的 `main` 改成外壳：解析旧参数、农场与 `-tmsg`、日志与旧的输出文字留在外壳，其余经引擎。验收：全部 golden 与 1、8 线程逐字节相同，11a 的命令行测试不变（若 11a 证实了卡住，这里修，测试改成期望的行为并记进发布说明）。
- **11d**：`RenderJob` 只出像素缓冲、逐帧进度和取消。像素格式和回调线程见下面的 Q11-A、Q11-B。测试：缓冲与同一次渲染写给写出器的栅格逐字节相同；取消以后不再有帧回调、`run()` 返回"已取消"（顺带看第 53 条）；回调的次数、顺序、线程。
- **11e**：第 48 条 (c) 的第一层（样式特效的帧号显式传下去，去掉 `StyleFxs` 的锁），加第 51 条（引擎管当前场景，库里没有当前场景时不崩）。第二层（按帧的调色板快照）提议另起一步、先量，见 Q11-E。
- **只读视图**：第一版只给 `Scene` 的摄像机、帧数、输出设置的读接口；头用 pimpl、只加不改，`inspect` 要的调色板、关卡视图以后加在 `Scene` 上不破坏已有的接口（cli_ci 的 C4）。
- tconverter、tcleanupper 改用引擎不放进第 11 步（见 Q11-G）。

**提议请主会话或所有者定的问题。**
- **Q11-A 像素缓冲的格式和像素哈希的定义。** 提议：8 位 RGBA、预乘、字节顺序固定为 R、G、B、A（`TPixel32` 在各平台上的内存顺序不同，引擎转换），64 位输出时给 16 位 RGBA。cli_ci 3.3 现在把 `pixels` 定义为"解码后的 PNG 再预乘的哈希"；PNG 存的是非预乘的，半透明像素经过一次去预乘、再预乘会有舍入，与缓冲的哈希不完全相同。提议把 `pixels` 改成"交给写出器的那块缓冲的哈希"（`nexttoonz` 在进程里渲染，两样都有），解码文件的比较留给外部的 `diff images`。这要改 cli_ci 的契约。
- **Q11-B 回调在哪个线程上。** 提议：逐帧进度、帧失败的回调经派发器送到主线程（iPad 的界面要这样；命令行无所谓），代价是每帧多一次投递；不这样的话回调在渲染线程上、可能并发，调用方自己同步。
- **Q11-C 阻塞还是异步。** 提议两样都给：`start()`、`wait()`、`cancel()`，`run()` 等于前两者。桌面上 `wait()` 照常处理事件（Qt 派发器的 `waitUntil`）。
- **Q11-D Qt 应用对象。** 照 cli_ci 3.6：引擎在初始化时，桌面构建里没有 `QApplication` 就建一个（字体、离屏表面、ShaderFx 要它）；tcomposer 为农场和 `-tmsg` 自己先建，引擎就用它。
- **Q11-E 第 48 条 (c) 的范围。** 提议第 11 步只做第一层；按帧的调色板快照另起一步，先量内存和并行度。
- **Q11-F 插件和 GL 的装法。** 提议引擎配置里留钩子，外壳（tcomposer、将来的 `nexttoonz`）装上 toonzqt 的插件加载和 `TGLView::install()`；引擎库不链接 toonzqt。
- **Q11-G tconverter、tcleanupper。** 提议各自另起一步，排在第 11 步之后、随 cli_ci 的 C2 做；第 11 步只改 tcomposer。

### 9.2 第 11.1 步（tconverter 经引擎 API）的盘点（2026-11-27；拆分和 Q11.1 的决定见第 10 节）

**tconverter 今天做的事**（`tconverter/tconverter.cpp`，604 行）：
- 命令行：`srcName dstName [-w width] [-s sceneName] [-range from to]`（TCli）。目标只给扩展名时写在源旁边；`3gp`、`pli` 不能做目标。
- 设置：比 tcomposer 少得多。macOS、Windows 上不建任何 Qt 应用对象（Linux 上建 `QGuiApplication`），`TEnv` 的四步，`TSystem::hasMainLoop(false)`，`Tiio::defineStd()`、`initImageIo()`、`TGLView::install()`；不注册特效、不读 `Preferences`、不调 `TThread::init()`、不设纹理样式的当前场景（第 51 条修好之前，带自定义纹理的调色板会让它崩）。
- `-s`：用 `loadTnzFile()` 读场景（不找工程、不设文件名属性），只取输出设置里那个格式的属性和重采样质量。
- 四条转换路径：全彩栅格到全彩栅格、全彩栅格到 tlv、tlv（颜色表经 `TRop::convert` 转全彩）到别的格式、pli（矢量经 `TVectorRasterizer` 栅格化）到别的格式；`-w` 按宽度缩放（重采样滤波器取自场景的质量）。
- 输出和退出码：打印 Loading、Level loaded、Conversion in progress、Conversion terminated! 等几行；用法错误、源不存在、扩展名不对、场景不对、目标格式不支持都是 1，`-s` 的场景文件不在是 -1（255，什么都不打印），异常是 -1。

**与引擎 API 第一版的出入**（要先定的）：
- **Q11.1-A 引擎的设置有多重。** `Engine::create()` 照搬的是 tcomposer：建 `QApplication`、注册全部特效和着色器、读 `Preferences`、`hasMainLoop(true)`。tconverter 用不着这些，在 macOS 上还从来不建应用对象。倾向：`EngineConfig` 加一个用途（渲染、只读写关卡），只读写关卡时不建应用对象、不注册特效、`hasMainLoop(false)`，与 tconverter 今天的设置相同；iPad 以后多半也要这种轻的。
- **Q11.1-B 不属于工程的场景。** `openScene()` 要求场景在工程里（tcomposer 的行为），tconverter 的 `-s` 不要求。倾向：给 `openScene()` 一个选项（或另一个函数）只读场景文件本身，只给输出设置用。
- **Q11.1-C 新的接口。** 倾向：`nt::ConvertJob`（源、目标、范围、宽度、可选的场景），`run()` 和逐帧报告；与 `RenderJob` 同一种风格，不另起一套。
- **Q11.1-D 怎样验"逐字节不变"。** tconverter 不在 golden 里。倾向：先照 11a 写命令行的 characterization 测试（四条路径各一个、`-w`、`-range`、`-s`、各种错误），再加一个 A/B 工具，用改之前、改之后两个 tconverter 转同一组关卡，比文件的字节（容器里带时间戳的格式除外，只比像素）。

**提议的拆分**：11.1a 命令行测试和 A/B 工具（只加测试）；11.1b `EngineConfig` 的用途、`openScene()` 的选项、`nt::ConvertJob`；11.1c tconverter 成为外壳。

### 9.3 第 11.2 步（tcleanupper 经引擎 API）的盘点（2026-11-30；拆分和 Q11.2 的决定见第 10 节）

**tcleanup 今天做的事**（`tcleanupper/tcleanupper.cpp`，864 行，程序名 `tcleanup`）：

- **命令行**：`tnzFile [-onlyvisible] [-overwriteAll] [-overwriteNoPaint] [-farm data] [-id n] [-tmsg n]`（TCli）。`tnzFile` 也可以是一个清理设置文件（`.cln`）：这时把同名的 tif（或 `name..tif` 序列）载进一个空场景，清理完不存场景。
- **设置**：
  - 建 `QApplication`，`TEnv` 的四步，`hasMainLoop(false)`；
  - 先连 `TMsgCore`（`-tmsg`，没有就连空地址）；
  - stuff 不在就 `fatalError`，macOS 上是 `abort()`（第 34 条）；
  - 打开 `tcleanup.log`（`TUserLogAppend`）；
  - 工程根、库目录（四个 `setRootDir`，比 tcomposer 少 `TVectorBrushStyle`）、缓存目录；
  - 农场（`TFarmController`）；
  - `initImageIo()`、`Tiio::defineStd()`、`TGLView::install()`（存场景时做场景图标）。
  - 不调 `TThread::init()`，不注册特效。
- **打开场景**：`loadSceneProject`（找不到时打印的那行解引用空指针），设文件名属性，`TImageStyle::setCurrentScene`，`scene->loadNoResources()`（不读关卡）。
- **清理**：
  - 从摄影表（含子摄影表）收集要清理的关卡：带扫描路径的 tlv、全彩、tzi；`-onlyvisible` 跳过预览关掉的列。
  - 每个关卡：关卡旁边有 `.cln` 就用它的参数，否则用场景的；定目标路径（线处理时转成 tlv），`-overwriteNoPaint` 时改写到 `nopaint/`。
  - 逐帧 `TCleanupper` 的 `process`/`finalize`，`LevelUpdater` 写出；第一帧时把默认清理调色板的样式加进关卡的调色板（见下面第 66 条）。
  - 存完关卡，按 `Preferences` 的"清理时存一份未上色的"把结果复制到 `nopaint/`。
- **收尾**：`scene->save()`（覆盖原场景，做场景图标），清缓存，`DVGui::info`。
- **输出和退出码**：标准输出逐行写进度（project、targetPath、cleanupping、每帧的帧名、skipped、updating scene），`tcleanup.log` 里写一份。场景找不到工程 -2，读不了 -3，其余 0（存场景失败也是 0，只打一行错）。

**试跑**：macOS 上在工作目录里放一份 `OpenToonz.app/Contents/Resources/SystemVar.ini`（第 64 条的办法），tcleanup 能清理参考工程 `raster_png_basic` 的副本。全彩的 `bg_gradient` 清理成 `drawings/bg_gradient.tlv`/`.tpl`，生成 `nopaint/` 的两份，场景被覆盖，图标写出。不用加新的夹具。

**查到的旧问题**（提议编号）：
- **第 66 条**：`addCleanupDefaultPalette` 找的路径末尾多一个空格（`"…Cleanup_Palette.tpl "`），默认清理调色板永远找不到，每次打印 "is not found!"。应用的清理房间（`cleanuppopup.cpp`）用的是对的路径。所以今天 tcleanup 的结果和应用里清理的不一样（调色板少了默认样式），迁移表里"与应用里的逐字节相同"的验收照现状达不到。
- 第 34 条（macOS 上 `abort()`）的根子就是第 64 条：TEnv 按相对当前目录的路径找 `SystemVar.ini`。
- "Couldn't find the project" 那行解引用空的 `project`。

**与引擎 API 的出入**（要先定的）：
- **Q11.2-A 第一次写**：清理要改关卡、存场景，引擎 API 到现在只读。
- **Q11.2-B 引擎的用途**：tcleanup 的设置介于两种用途之间。
- **Q11.2-C 打开方式**：`loadNoResources()` 不读关卡，要不要成为 `SceneOpen` 的第三种。
- **Q11.2-D 验收**：怎么验"与以前相同""与应用相同"。
- **Q11.2-E 修哪些旧问题**：第 34/64 条、空指针、第 66 条。

倾向和选项见发给主会话的问题；定了以后写进第 10 节。

### 9.4 下一步的盘点：第 11.3 步（动画调色板的按帧快照，先量）（2026-11-30；只盘点，没有代码）

**为什么是 11.3**：
- 迁移表在 11.2 之后排的是 11.3，再是第 12 步（tnzext）。11.3 的表格写的是"先量内存和并行度，再定做不做"，所以这一步本身只是测量，不改渲染。
- 它不推进"核心去 Qt"。正确性第 10a、10d' 步已经用锁做到了，它要回答的是这把锁花了多少并行度、快照又要多少内存。
- 若主会话宁可先做去 Qt 的第 12 步，11.3 的测量不依赖它，可以往后放。

**今天的做法**（`toonzlib/tcolumnfx.cpp` 的 `PaletteFrameScope`，只剩 `Colours` 一种用途，第 11e 步）：动画调色板（有样式关键帧）在渲染里用到颜色的地方先锁住共用的调色板，把它切到这一帧（`TPalette::setFrame()` 把关键帧插值写进调色板自己的样式），用完切回、解锁。三处：
- 矢量关卡的栅格化（`TVectorRasterizer::rasterize` 或离屏 GL，整帧的绘制都在锁里）；
- 开了抗锯齿柔化的 Toonz 栅格关卡转全彩（`TRop::convert`）；
- 带颜色表特效时 Toonz 栅格转全彩。

几个线程渲同一关卡的不同帧时，在这三处排队。不是动画的调色板不加锁，不受影响。

**按帧快照的做法**：
- 渲染时取"这个调色板在这一帧"的只读克隆（`TPalette::clone()` 后 `setFrame(frame)`），各线程各用各的，不锁共用调色板。
- 先例：颜色表特效的调色板过滤路径（同一文件的 `applyTzpFxs`）已经这样做，每次 `extpltData->m_palette->clone()` 后 `setFrame(frame)`。
- 要定的细节：快照按（调色板、它的版本、帧）缓存还是每次克隆；缓存放在哪里，渲染结束时清掉；调色板在渲染中途被编辑（应用里预览时）怎么办。
- `TPalette` 有脏标记，没有版本号，可能要加一个。

**范围外的同类用法**：
- `toonzlib/stagevisitor.cpp` 里 viewer 的绘制也切共用调色板的帧（五处，有一处注释写着 "Should be locking"）。那是交互绘制，在主线程上，不在渲染线程里，不并发，不在 11.3 的范围；它属于第 17 步（toonzlib 的 viewer 一侧）。
- `tsimplecolorstyles.cpp` 的那处切的是副本，不碰调用者的调色板。

**怎样量**（提议）：
- **原型**：在一个本地分支上，把三处 `PaletteFrameScope` 换成快照（每次克隆，不缓存，最简单的一种），只为测量，不合并。量完再按结果定真做时的形状。
- **负载**：参考工程的 4 个动画调色板场景太小（几帧、320×180），锁的代价显不出来。提议另写一个基准程序：同一个动画调色板关卡渲许多帧，帧大一些（比如 1920×1080，矢量关卡的笔画多一些），1、2、4、8 线程各跑几遍。它放在 `tools/` 或 `tests/` 的基准里，不进 ctest 的默认集合，不加夹具：关卡在程序里生成，或者从参考工程的关卡放大。
- **量什么**：
  - 各线程数下的墙钟时间和加速比，锁对快照；
  - 快照的内存，按样式数和同时在算的帧数估，再实测峰值；
  - 每次克隆加 `setFrame` 的耗时；
  - TSan 下没有调色板的报告（锁和快照都应当没有）。
- **正确性**：原型在 golden 与 1、8 线程下必须逐字节相同，否则测量无意义。

**提议请主会话定的问题**：
- **Q11.3-A 原型放哪**：只在本地分支上、不合并（倾向）；或者以编译开关的形式合并，方便以后再量。
- **Q11.3-B 基准**：上面那个生成负载的基准程序要不要进仓库（倾向进 `tools/bench/` 或 `tests/bench/`，CI 不跑）。
- **Q11.3-C 做不做的判据**，提议：
  - 8 线程下基准的墙钟时间快照比锁快 20% 以上，并且每个快照的内存在调色板本身大小的量级（每帧一份，帧做完就释放），才做；
  - 否则维持现状，把测量结果写进文档和第 48 条，结案。
- **Q11.3-D 先后**：先做 11.3 的测量（倾向，小，一两天），还是先做第 12 步（tnzext 去 Qt，推进主线）、11.3 往后放。

### 9.5 第 12 步（tnzext）的盘点与拆分（2026-11-30；拆分和 Q12 的决定见第 10 节）

tnzext 一共 37 个源文件、约一万行：笔画形变工具的设计器、网格、Plastic 骨骼与形变、`tlin`（SuperLU、BLAS 的封装）。

**Qt**（4 个源文件、3 个头）：
- **骨骼顶点的名字是 `QString`**：
  - `plasticskeleton.h/.cpp`：`PlasticSkeletonVertex::m_name`、`name()`、`setVertexName()`。默认名 "Root"、"Vertex 001"，由 `QString::number(...).rightJustified(3, '_')` 拼出。
  - `plasticskeletondeformation.h/.cpp`：按名字建索引的 `boost::multi_index`、`std::map<QString, Keyframe>`，以及 `vertexDeformation`、`hookNumber`、`vertexName`、`rebindVertex` 等接口。
  - 名字经 `TOStream` 的 `QString` 适配（第 5 步）写进存档。`std::map<QString, …>` 的先后决定关键帧在文件里的顺序。
  - 用到这些接口的有 toonzlib、tnztools（plastic 工具）、toonz、toonzqt、stdfx。
- **`ttexturesstorage.cpp`**：一个 500 MB 的 `QCache<QString, …>`，键是 "<显示列表空间>_<纹理 id>"。它管的是 OpenGL 纹理。
- **`meshtexturizer.cpp`**：可重入的 `QReadWriteLock`。它管的也是 OpenGL 纹理（`glGenTextures` 等，24 处）。

**桌面 OpenGL**（Q1：移到 `tnzglview`）：
- `OverallDesigner.cpp`（42 处 GL 调用）、`Selector.cpp`（12 处）：笔画形变工具在 viewer 里画的东西。
- `meshutils.cpp`（64 处）：网格的 GL 画法（`tglDraw` 一族）。
- `meshtexturizer.cpp`、`ttexturesstorage.cpp`：GL 纹理。
- `plasticdeformer.cpp`（11 处）：调试用的画线。
- `Designer.cpp`、`ExtUtil.cpp`：只包含 `tgl.h`，没有调用。
- 渲染不靠这些：Plastic 形变特效（`toonzlib/plasticdeformerfx.cpp`）默认走 CPU 画布（画布迁移第 7 步），GL 纹理只在 `NEXTTOONZ_VECTOR_RASTERIZER=gl` 的退路和 viewer 里用。

**GLU**：
- `meshbuilder.cpp`（"网格化"，从栅格生成网格）用 `tcg::gluTriangulate`，即 GLU 的多边形细分器。它不画东西，但要链接 GLU，iPad 上没有 GLU。
- 用到它的是应用的网格化命令（`toonz/meshifypopup.cpp`）和夹具生成器，渲染不用。

**SuperLU 与 BLAS**：
- `tlin` 经 SuperLU 4.1（`thirdparty/superlu`，非 Windows 上从源码构建）解 Plastic 的形变方程。BLAS 在 macOS 上用 Accelerate，Linux 上用 OpenBLAS。
- 第 43 条：几个渲染线程同时求解时，SuperLU 内部有数据竞争（TSan，第 9b 步）。12a 查实是 SuperLU 4.1 在两个函数里用函数内静态变量懒初始化常量，只在第一次调用时竞争（见已知问题），Q12-D 的选项相应改了（发给主会话的补充）。
- 进无 Qt 构建和 iPad 模拟器，要为 iOS 构建 SuperLU（BLAS 用 iOS 的 Accelerate）。

**提议的拆分**：
- **12a（只加测试）**，照现状钉住：
  - 骨骼和形变的名字（默认名、改名、重名、`hookNumber`/`vertexName`、`rebindVertex`）；
  - 骨骼和形变存档的字节（含非 ASCII、BMP 以外的名字，钉住 `std::map<QString>` 的先后）；
  - 网格化的结果（`meshbuilder` 对固定的栅格生成的网格，顶点、面、坐标的哈希）；
  - Plastic 求解的多线程结果与单线程逐位相同，加进线程测试，ThreadSanitizer 下看第 43 条。
- **12b**：名字换成标准库的字符串（Q12-A），界面一侧用适配函数；存档逐字节不变。
- **12c**：GL 的部分移到 `tnzglview`（Q12-B），去掉无用的 `tgl.h`。
- **12d**：网格化的细分器（Q12-C）。
- **12e**：第 43 条（Q12-D）。
- **12f**：tnzext 进无 Qt 构建和 iPad 模拟器（Q12-E）。
- 验收照迁移表：`plastic_basic` 的 golden；Plastic 场景读写的 round-trip；加上 12a 的测试不变。

**提议请主会话定的问题**：
- **Q12-A 名字的类型**：
  - 倾向 `std::wstring`，与 `TFilePath`、关卡名等核心里的名字一致；`std::map` 用按 UTF-16 码元比较的比较器，让 BMP 以外的字符的先后与 `QString` 相同，存档的顺序就逐字节不变。
  - 另一种是 UTF-8 的 `std::string`（与引擎 API 一致），比较器同样要照 UTF-16。
- **Q12-B GL 部分怎么移**：倾向按文件整个移进 `tnzglview`，头文件留在 `include/ext/`（照第 8c 步的做法），`meshtexturizer` 和 `ttexturesstorage` 是 GL 纹理的管理者，在界面一侧照样用 `QCache`、`QReadWriteLock`，不必改成标准库；`OverallDesigner`、`Selector` 拆出画的部分。另一种是把锁和缓存也换成标准库再移。
- **Q12-C 网格化的细分器**：
  - (a) 把 SGI 的细分器源码（GLU 里的那份，Mesa 也是它）放进 thirdparty，算法相同，预期网格逐位相同，两个平台对照；
  - (b) 网格化留在桌面，`meshbuilder.cpp` 暂不进无 Qt 构建（iPad 的第一个目标是打开场景、渲染，不新建网格），到第三阶段再定；
  - (c) 换别的三角化（网格会变）。
  - 倾向 (b)，需要时再做 (a)。
- **Q12-D 第 43 条**：倾向先在 12a 的测试里复现、看清，再用一把锁把 SuperLU 的分解串起来（Plastic 求解的并行度降一点，量一下）；如果查清是 SuperLU 的某个全局工作区，改成每线程一份更好，但那是改第三方代码。
- **Q12-E iPad 上的 SuperLU 和 BLAS**：倾向在无 Qt 的构建脚本里从 `thirdparty/superlu` 为 iOS 模拟器构建 SuperLU，BLAS 用 Accelerate；12f 的验收加 Plastic 求解的单测在 iPad 模拟器里通过。

---

### 9.6 第 13 步（外部进程）的盘点与拆分（2026-12-01；只盘点，没有代码）

迁移表第 11.3、12 步做完以后，按表的顺序下一步是 13：核心与渲染路径不再起子进程（D10 第 2 条），连同只为子进程存在的东西。表里的验收：tlv、tzl 写出的字节与改动前相同（新写 round-trip 测试）；含 tlv 的 golden；D10 第 2 条在核心里满足。

**今天的样子**（macOS x86_64 的 Qt 构建，`86241f7b6`）：

- **LZO**（8d-0 做了一半，8.13 节）：
  - `tcodec.cpp` 经注入的 `TLzoService` 压缩、解压；Qt 构建内置的那个在 `tcodec_qt.cpp`，经 `QProcess` 调可执行文件旁边的 `lzocompress`、`lzodecompress`（`thirdparty/lzo/driver`，`lzo1x_1_compress`）。无 Qt 构建没有内置的，抛异常。
  - 用 LZO 的只有 tlv、tzl 的读写（`image/tzl/tiio_tzl.cpp`，7 处 `TRasterCodecLZO`）。
  - **版本不一致**：macOS 上编译用的头是 `thirdparty/lzo/2.03`（`LZO_INCLUDE_DIR`），链接的库却是 Homebrew 的 2.10（`/usr/local/lib/liblzo2.a`）。今天的助手程序就是这样编出来的，在进程内链接以后也一样；Linux 用系统的 2.10，Windows 用预编译的 2.03。
  - `thirdparty/lzo/2.03` 带着源码和 `minilzo`（一个 C 文件，含 `lzo1x_1`），iPad 可以从它编。
  - 已有的测试：`tests/toonzlib/test_d0_io.cpp` 用假的服务测切换；tlv 的测试和 golden 要把两个助手程序放在旁边。
- **ffmpeg**：
  - 进程在 toonzlib 的 `ThirdParty`（`toonzlib/thirdparty.cpp`，`runFFmpeg`、`runFFprobe`、`runFFmpegAudio`、`waitAsyncProcess`，接口直接是 `QProcess&` 和 `QStringList`）。
  - 用它的：image 的 6 个格式（`image/ffmpeg/`：gif、webm、apng、mp4、经 ffmpeg 的 mov、通用的读；`tiio_ffmpeg.cpp` 842 行，约 20 处 `DVGui::warning`），sound 的 mp3 和 ffmpeg 音频（`sound/mp3/tsio_mp3.cpp`、`sound/ffmpeg/tsio_ffmpeg.cpp`）。
  - **分层倒置**：image 和 sound 为此链接 toonzlib（`ThirdParty`，还有 `Preferences`，后者是第 14 步）。
  - 格式在 `Tiio::defineStd()` 里按 `ThirdParty::checkFFmpeg()` 注册；调它的是应用（`toonz/main.cpp`）和引擎（`engine/ntengine.cpp`）。
- **QuickTime、`t32bitsrv`、`tipc`**：
  - `t32bitsrv` 只在 32 位构建（`PLATFORM EQUAL 32`）里编，64 位构建里没有这个程序。
  - `tiio_movW.cpp`、`tiio_movM.cpp`、`tiio_3gpW/M.cpp` 都被 `#if` 挡在 32 位，64 位编出来是空的。
  - 64 位实际编进去的是代理 `tiio_mov_proxy.cpp`、`tiio_3gp_proxy.cpp`（macOS、Linux）：`IsQuickTimeInstalled()` 先看偏好"用 QuickTime 后端"，开着才经 `tipc`（`QLocalSocket`、`QSharedMemory`）连 `t32bitsrv`，连不上返回 false，mov、3gp 落到 ffmpeg。在本仓库编出来的 64 位构建里这条路径走不通，删掉不改行为：偏好开着时它会试着起一个不存在的 `t32bitsrv`，等连接超时（最多 3 秒）后返回 false。
  - 例外是 64 位 Windows：代理同样编进去了，若机器上另装了一个 32 位编的 `t32bitsrv` 和 QuickTime 7，今天能经它读写 mov；删掉以后这样的安装改走 ffmpeg。D10 已定删除，这里记下这个影响（是否有发行版这样带，没有查）。
  - `tipc` 在 tnzcore（`common/tipc/` 4 个文件、`t32bitsrv_wrap.h`），用的还有 `common/tiio/movsettings.cpp` 和 `toonz/main.cpp`。
- **`TMsgCore`**（tnzcore，`QObject` 加 `QTcpServer`，农场和应用之间传消息）：
  - 同一个头声明的 `DVGui::warning/info/error/MsgBox`（参数是 `QString`）是核心里报消息的通道。核心里用它的：image 的 ffmpeg（随 ffmpeg 走）、两个代理（随 QuickTime 删）、stdfx 的着色器特效（4 处）、toonzlib 的 `sceneresources`、`studiopalettecmd`、`tcleanupper`、`tlog`，tcomposer（`connectTo`，把消息发回农场）。
  - 界面一侧用它的十几个文件不受影响。
- **声音输出**：
  - `TSoundOutputDevice` 在 macOS、Linux 上是 `tsound_qt.cpp`（Qt Multimedia 的 `QAudioOutput`，468 行），Windows 上是 `tsound_nt.cpp`（waveOut）。
  - 用它的是 toonzlib 的 `txsheet.cpp`、`txshsoundcolumn.cpp`（播放、拖动听音）和应用的 flipbook、文件浏览。
  - 另有 `tsound_io_qt.cpp`（29 行，`QStringList`）。
  - sound 库本身（aiff、wav、raw）不带 Qt，只有 mp3 和 ffmpeg 音频用 `QProcess`。

**拆分提议**（每个子步单独能验）：

| 子步 | 做什么 | 验收 |
|---|---|---|
| 13a | LZO 在进程内：tnzcore 直接链接 LZO（桌面用现在找到的库，iPad 从 `thirdparty/lzo/2.03/minilzo` 编），内置的服务改成直接调 `lzo1x_1_compress`、`lzo1x_decompress_safe`；无 Qt 构建也有。两个助手程序见 Q13-A | 新写的 round-trip 测试：同一批栅格经改前的助手和改后的进程内写出的 tlv、tzl 逐字节相同（改前的字节存成测试数据）；tcomposer 的 A/B；含 tlv 的 golden；iPad 上读写 tlv |
| 13b | 删 QuickTime 一路：`t32bitsrv`、`tipc`、两个代理、`tiio_movW/M`、`tiio_3gpW/M`、`IsQuickTimeInstalled` 那段注册、"用 QuickTime 后端"偏好的界面 | 全量构建；mov、3gp 经 ffmpeg 读写照旧（有 ffmpeg 时） |
| 13c | `TMsgCore` 移到应用一侧：核心换成注入的消息出口（照 `TLzoService`、`showDocument` 的做法，默认写到标准错误），`DVGui::*` 随 `TMsgCore` 搬到 toonzqt（更正：搬进 tfarm，见第 10 节 2026-12-02 的决定）；应用和 tcomposer 各自装上自己的出口（tcomposer 的那个仍经 TCP 发回农场） | 核心不再有 `TMsgCore`；tcomposer 的农场消息照旧（手动或一个本地的 TCP 测试） |
| 13d | ffmpeg 离开核心，见 Q13-B | 有 ffmpeg 时 gif、mp4、webm、apng、mov 的写出与改前逐字节相同；核心库不链接 toonzlib 的 `ThirdParty` |
| 13e | 声音输出成为注入的服务：`TSoundOutputDevice` 只留接口，Qt 的实现和 Windows 的实现搬到桌面一侧；sound 库（去掉 mp3、ffmpeg）进无 Qt 构建 | 应用里播放声音列（人工验收清单加一条）；无 Qt 构建里读写 wav、aiff |
| 13f | 收口：D10 第 2 条变成检查——核心库（无 Qt 构建的全部库）的未定义符号里没有 `posix_spawn`、`fork`、`exec*`、`system`、`popen`，加进无 Qt 的检查脚本 | 检查在 macOS、Linux、iPad 模拟器上都过 |

**提议请主会话定的问题**：

- **Q13-A 两个 LZO 助手程序**：13a 之后没有核心代码再调它们。
  - (a) 13a 里就删，`tests/` 和打包里复制它们的地方一起改（倾向）。round-trip 测试用存下来的改前字节，不需要它们。
  - (b) 留一个里程碑，作为对照，之后再删。
  - 版本不一致那条（macOS 头 2.03、库 2.10）13a 顺带改成头和库同一个版本，不改输出（倾向：用库自己的头），逐字节由 round-trip 测试证明。
- **Q13-B ffmpeg 怎样离开核心**：
  - (a) 注入一个"起外部进程"的服务，核心照旧拼 ffmpeg 的命令行。最小，但核心仍然假定 ffmpeg 的命令行语义，iPad 接不了 VideoToolbox。
  - (b) 新写一个高层的编解码接口（打开写出器、加一帧、关闭；读帧数、读一帧；读音频），桌面实现包住现在的 ffmpeg 代码，iPad 将来接 VideoToolbox。
  - (c) 倾向：不新写接口，把**格式注册表本身当注入点**。`image/ffmpeg/`、sound 的 mp3 和 ffmpeg、`ThirdParty` 一起搬进一个桌面专用的库（带 Qt），由桌面在初始化时注册这些格式；核心里不再有 ffmpeg。iPad 将来注册自己的 VideoToolbox 格式。注册表（`TLevelWriter::define` 等）已经是插件机制，D10 说的"注入的编解码服务"就是它。
  - (c) 要配的一处：引擎（`ntengine.cpp`）调的 `Tiio::defineStd()` 不再含这些格式，桌面的宿主（tcomposer、tconverter）在建引擎之后自己注册，`EngineUse` 的表里写明。
- **Q13-C "用 QuickTime 后端"偏好**：删界面以后，偏好文件里的这个键照旧读、忽略，写出时照旧写（倾向，文件格式不变），还是不再写。
- **Q13-D 核心消息的文字**：13c 以后核心里剩下的消息不多（toonzlib 4 个文件、stdfx 着色器 4 处、tcomposer）。
  - 倾向：出口收 UTF-8 的 `std::string`，原来 `QObject::tr()` 的地方按第 7 步的 `TTranslatableText` 做（界面翻译）。
  - 或者先一律传英文原文，翻译放到第 17 步。
- **Q13-E 先后**：倾向 13a → 13b → 13c → 13d → 13e → 13f。13a、13b 小，可以先做；13d 牵动 image、sound、toonzlib 三个库的链接关系，最大。第 13 步整体做完再作一个里程碑，还是 13a 到 13c 先作一个。

**不在本步**：Windows 的 avi（`tiio_avi.cpp`，VFW，不起进程）不动；image 库里其余带 Qt 的格式（tzl 的 `QByteArray`、`QString` 17 处，sprite、psd）和 `Preferences` 是第 14 步。

### 9.7 第 13d 步（ffmpeg 离开核心）的细化盘点（2026-12-02；只盘点和加测试，没有改代码）

按第 10 节 Q13-B 的 (c)：格式注册表当注入点，ffmpeg 的格式、`ThirdParty` 搬进桌面专用的库，由桌面的宿主注册。

**要搬的**（约 3,300 行）：
- `image/ffmpeg/`：`Ffmpeg` 类（`tiio_ffmpeg.cpp`，起进程、临时文件、ffprobe）和 6 个格式（gif、webm、mp4、apng、经 ffmpeg 的 mov、通用读取器 `TLevelReaderFFmpeg`，后者也读 webp、3gp 和 "ffvideo"），连同各自的写出属性类（`Tiio::GifWriterProperties` 等，选项面板按扩展名从注册表取）。共 2,858 行。
- `sound/ffmpeg/tsio_ffmpeg.cpp`：经 ffmpeg 读 mp3、ogg、flac、m4a、aac 和 "ffaudio"。
- `toonzlib/thirdparty.cpp` 和 `include/thirdparty.h`：找 ffmpeg、起进程、等进程；还有 Rhubarb（自动口型，`toonz/autolipsyncpopup.cpp` 用）。
- `sound/mp3/tsio_mp3.cpp`：没有哪个目标编它（`sound/CMakeLists.txt` 不列），mp3 由上面那个读；死代码，提议删掉。

**注册的地方**（决定原文写的是 `Tiio::defineStd()`，实际是下面两个；`Tiio::defineStd()` 是 tnzcore 的标准格式，与 ffmpeg 无关）：
- image 的 `initImageIo()`（`image/tiio.cpp`）：ffmpeg 找得到（`ThirdParty::checkFFmpeg()`，看偏好设置里的 ffmpeg 路径）时注册 webm、gif、mp4、apng、webp、ffvideo，以及 mov、3gp。
- sound 的 `initSoundIo()`（`sound/tsio.cpp`）：mp3、ogg、flac、m4a、aac、ffaudio。
- 调它们的：应用（`toonz/main.cpp`，先 `ThirdParty::initialize()` 自动找 ffmpeg）、引擎（`ntengine.cpp`，tcomposer、tconverter 等经它）。tcomposer、tconverter 不调 `ThirdParty::initialize()`，只看偏好里存的路径。
- 搬了以后：`initImageIo()`、`initSoundIo()` 不再注册这些格式；桌面库提供一个注册函数，应用和 tcomposer、tconverter 在建引擎之后各调一次。

**链接关系的变化**：
- sound 链接 toonzlib 只为了 `ThirdParty`，搬了以后不用链接 toonzlib。
- image 链接 toonzlib 还为了 `Preferences`（另外 3 处，第 14 步），这一步后仍要。
- 桌面库链接 Qt、toonzlib（`Preferences`、`ThirdParty` 的路径）、image、sound；应用、tcomposer、tconverter 链接它。

**只加测试的部分（已做）**：新的测试程序 `tests/movie/`（`nexttoonz_movie_tests`，标签 movie，已加进清洁剂 workflow 和 `tools/vm/env.sh` 的目标列表）。
- 找到 ffmpeg 时（和应用启动时一样自动找）重新注册格式；gif、mp4、webm、apng、mov 各写一个 8 帧的关卡两遍：两遍的帧逐像素相同，字节也相同（webm 除外：Matroska 每次写一个随机的 segment UID，偏移 283 处 16 字节，帧相同）；读回来的大小对、帧数按现状钉（gif、mp4、mov 少一帧，已知问题第 74 条）。没有 ffmpeg 的机器（CI、Linux 虚拟机）上全部跳过。
- `NEXTTOONZ_MOVIE_WRITE=<目录>` 把写出的文件留下：13d 改前、改后在同一台机器上各写一次，四种格式比字节，webm 比 `ffmpeg -f framemd5` 的帧。改前的一份已经在本机写过（ffmpeg 9.0.2，`local/runs/movie/2026-12-02_before-13d/`，`2728b1471` 的构建）。
- 单独一个程序的原因：ffmpeg 的等待（`ThirdParty::waitAsyncProcess`）跑一个事件循环，会送达 stdfx 初始化时投递的事件（着色器特效的 `SCMDelegate`），它建 `QOffscreenSurface`，要 GUI 应用对象；toonzlib 的测试程序加载 stdfx、只有 `QCoreApplication`，在那里会崩。tcomposer 有 `QApplication`，tconverter 不加载 stdfx，不受影响。

**提议请主会话定的问题**：
- **Q13d-A 库的名字和位置**：倾向新目录 `toonz/sources/ffmpegio/`、目标 `ffmpegio`，源文件留在原处（照 8c、12c），只把 `ThirdParty` 的源文件也留在 toonzlib 的目录里由它编；头文件不动，调用点不改。
- **Q13d-B 宿主怎样注册**：倾向桌面库导出 `initFfmpegIo()`（找到 ffmpeg 时注册影片和音频格式），应用在 `initImageIo()`、`initSoundIo()` 之后调，tcomposer、tconverter 在建引擎之后调；引擎 API 不加东西，`EngineUse` 的表里写明"影片格式由宿主注册"。或者 `EngineConfig` 加一个"额外的格式"回调（引擎多一个钩子，宿主少一行）。
- **Q13d-C 删 `sound/mp3/`**：倾向删（没有目标编它）。
- **Q13d-D 第 74 条**：倾向 13d 不修（行为不变的搬家），单独记着，以后修读取器时再改测试的期望。

### 9.8 第 14 步（image 的其余）的盘点与拆分（2026-12-03；只盘点，没有代码）

迁移表第 14 步写的是"sprite 的 QImage、psd 的 QTextCodec、`Preferences` 的 3 处"，验收是 `test_level_formats.cpp` 加 psd、sprite。实测下来比表里写的多，下面按 `libimage.dylib` 和各目标文件的未定义符号（13 步之后的构建）列。

**image 库现在的样子。** 无 Qt 构建里只有 pli 的三个文件（8d）。所以无 Qt 构建和 iPad 模拟器今天能读写的位图格式一个也没有：tlv、tzl、png 都不在。tnzcore 里的标准格式（`Tiio::defineStd()`：jpg、bmp）和 psd 的解析（`common/psdlib/`）也不在 `TNZCORE_NOQT_SOURCES` 里，迁移表没有给它们排步。

**image 的源文件里还碰 Qt 的**（`ffmpeg/` 13d 已搬走，不算）：
- **只有界面文字的翻译**：png、tga、sgi、tif、exr、svg、sprite、avi 的写出属性类，加上 tnzcore 的 jpg、bmp。每个类在头里 `Q_DECLARE_TR_FUNCTIONS(XxxWriterProperties)`（带 `<QCoreApplication>`），`updateTranslation()` 里用 `tr()` 设属性名和选项名（`setQStringName`、`setItemUIName`）。谁调：应用启动时装好翻译后调一次 `Tiio::updateFileWritersPropertiesTranslation()`（`toonz/main.cpp`），格式设置面板（`formatsettingspopups.cpp`）显示 `getQStringName()`、`getUIName()`。png、tga、sgi、tif 除此以外不碰 Qt。
- **机械的字符串与容器**：
  - tzl：`QString` 的 creator、帧号字母的 `QByteArray`、`TFrameId(int, QString)`、`TContentHistory::deserialize(QString)`；都有第 4、7 步留下的 `std::wstring` 版本。
  - tzm：一处 `QString::fromStdString(...).toStdWString()`。
  - exr：`QMap<int, std::wstring>`、`QString::endsWith("_HF")`。
  - plt（`tzp/tiio_plt.cpp`）：`isDefaultName` 用 `QString` 判 "Ink_"、"Paint_" 加数字。
  - psd 的解析（tnzcore 的 `psdlib/psd.cpp`，11 个符号）：文件名按 `#` 切开、`QString::number`。
  - avi（只在 Windows 编）：编解码器名的 `QString`。
- **svg 写出器**：`QFile` 加 `QTextStream`，`FixedNotation`、精度 1 写坐标。`<QApplication>`、`<QDesktopWidget>` 包含了但没用。读取器（nanosvg，在文件里）只经 `getQString().toStdString()` 拿路径。
- **psd 读取器**：`filename#图层名.psd` 按名字找图层时，把图层名用 `QTextCodec::codecForName(Preferences::instance()->getLayerNameEncoding())` 编码后比较。这个偏好没有界面、不读不写，值固定是 `"SJIS"`（`preferences.h` 的注释"Fixed to SJIS for now"）。这是 image 链接 toonzlib 的唯一原因：`libimage.dylib` 从 toonzlib 只引用 `Preferences::instance()`，从 tnzbase 什么也不引用。sprite 包含 `preferences.h`、`toonzfolders.h`、`<QProcess>`、`<QDir>`，都没用。
- **sprite 写出器**（42 个符号）：每帧做成 `QImage`（ARGB32 预乘），按 alpha 找裁切框，结束时 `copy`、`scaled`（默认的最近邻）、`QPainter::drawImage` 拼到透明的大图上，`QImage::save(..., "PNG")` 写出，`QTextStream` 写一个说明文字的 .txt；"Individual" 模式每帧存一个 png。
- `pli/pli_io_qt.cpp`：已经是只进 Qt 构建的 `*_qt.cpp`，不用动。

**第三方库。** 桌面用的是：libpng、libjpeg 来自 Homebrew，libtiff 是仓库里改过的 `thirdparty/tiff-4.0.3`，zlib 是系统的；tinyexr、nanosvg 是头文件或在源文件里。iPad 模拟器的构建（`run_ios_noqt.sh`）现在自己编 minilzo、lz4、SuperLU，只链系统的 zlib。仓库的 `thirdparty/` 里有 `libpng-1.6.21`、`tiff-4.0.3`、`libjpeg-turbo-2.0.6`、`zlib-1.2.8` 的源码，都可以照 minilzo 的做法编给 iPad（libjpeg-turbo 不带 SIMD）。

**测试现状。** 迁移表写的 `test_level_formats.cpp` 在 toonzlib 的测试里（`tests/toonzlib/`），只有 pli、tlv、png 三种（更正：盘点时的报告误写成"不存在"）。其余格式（tif、tga、sgi、exr、bmp、jpg、svg、psd、tzm、mesh、plt、tzp、sprite）没有任何测试。仓库里没有 psd 文件；tif 只有 `stuff/library` 里的几张。

**提议的拆分**（每步都单独可合并，桌面输出不变）：

| 子步 | 内容 | 验收 |
|---|---|---|
| 14a | 只加测试（Qt 构建）：新的测试文件，每个格式读一份夹具（像素哈希）、写了再读（像素相同）；psd 的夹具用一个小 Python 脚本生成（平面、多图层、ASCII 和日文图层名），放进 `tests/` 的数据目录（Fixtures-Update 尾注）；sprite 钉 .txt 的内容和解码后的像素；svg 的坐标格式加一个与 `QTextStream` 的差分测试（照 8a 的做法：大量随机 double、正好在 .x5 上的值、负零） | 新测试在改前的代码上通过 |
| 14b | 写出属性的翻译改经核心的翻译出口（Q14-A） | lupdate 前后 .ts 相同；应用的格式设置面板人工看一眼（中文、日文） |
| 14c | 机械的部分：tzl、tzm、exr、plt、psdlib、svg 写出器（与 Qt 逐字节相同的定点数格式）、jpg、bmp；psd 的图层名编码（Q14-C），image 不再链接 toonzlib、tnzbase | 14a 的测试；各格式写出的字节与改前相同（A/B，macOS 和虚拟机） |
| 14d | sprite（Q14-B） | 同上 |
| 14e | 进无 Qt 构建：`IMAGE_NOQT_SOURCES` 是除 avi（和按 Q14-B 搬走的 sprite）以外的全部，tnzcore 加 jpg、bmp、`Tiio::defineStd()`、psdlib；iPad 模拟器编第三方库（Q14-D），14a 的测试在无 Qt 构建和 iPad 模拟器里跑 | 无 Qt、iPad 模拟器里格式测试全过；"不起进程"的检查照旧 |

**提议请主会话定的问题**：
- **Q14-A 写出属性的界面文字怎样翻译。** (a) 核心照旧在 `updateTranslation()` 里翻译，只是不经 `tr()`，改经第 7 步的翻译出口（`translateForData` 那个注入的翻译器，Qt 构建里就是 `QCoreApplication::translate`），文字写成 `TTranslatableText("TifWriterProperties", QT_TRANSLATE_NOOP("TifWriterProperties", "Byte Ordering"))`，上下文与 `Q_DECLARE_TR_FUNCTIONS` 给的相同，lupdate 抽出的条目不变；`translateForData` 的注释从"只用于存进数据的文字"放宽到"以及核心在 `updateTranslation()` 时翻好存进属性的界面名"。改 10 个类，调用点和界面不动。(b) 照 Q2 的本意，属性只存未翻译的 `TTranslatableText`，界面显示时翻译：要改 `TProperty`（工具也用它，第 16、17 步的地盘）和格式设置面板。倾向 (a)，(b) 留到 `TProperty` 整体去 Qt 时。
- **Q14-B sprite 写出器。** (a) 照 13d 的 ffmpeg，搬到桌面专用的库（放进 `ffmpegio`，名字不改，宿主另调一个总是注册的函数），代码不动，iPad 暂时没有 sprite 导出。(b) 在核心里用栅格运算重写：裁切、最近邻缩放、贴到透明底上都能逐像素复现，但 `QImage::save` 先按 Qt 的公式去预乘再交给 PNG，image 自己的 png 写出器去预乘的算法不同，半透明像素可能差 1；要逐像素相同就得把 Qt 的去预乘照抄过来、直接调 libpng；文件的字节（压缩、块）无论如何会变。倾向 (a)：风险最小、桌面字节不变；iPad 要导出时再按 (b) 做。
- **Q14-C psd 图层名的编码。** 值固定是 `"SJIS"`，所以 image 直接写死 `"SJIS"`（与偏好的值相同，行为不变），不再链接 toonzlib。编码器：Qt 构建内置用 `QTextCodec` 的实现（放在 `tiio_psd_qt.cpp`，照 Q9-A 的做法，第 20 步随其余 `*_qt.cpp` 搬出），无 Qt 构建用 iconv 的 `CP932`。iconv 的 `SHIFT_JIS` 把 0x5C 当成日元符号，`CP932` 当反斜杠，与 Qt 的 SJIS 更接近，但波浪线等少数字符仍可能不同；14a 加一个差分测试列出差别，写进已知问题。倾向如此；另一个选择是做成注入的编码服务、各宿主自己装，多一个接口，我看不值。toonzlib 的 `txshsimplelevel.cpp` 里同样的一处留给 toonzlib 的步。
- **Q14-D iPad 的第三方库。** (a) `run_ios_noqt.sh` 照 minilzo 的做法从仓库的 `thirdparty/` 编 libpng、libtiff（用仓库里改过的 4.0.3）、libjpeg-turbo（不带 SIMD），全部格式在 iPad 模拟器里测。(b) iPad 先只上不要第三方库或只要 zlib 的格式（tlv、tzl、pli、tzm、mesh、tga、sgi、exr、svg、psd、bmp），png、tif、jpg 等以后。倾向 (a)；如果 libtiff 或 libjpeg-turbo 给 iOS 编超过半天，退到 (b) 并报告。png 和 tlv 对 iPad 最要紧，无论如何先上。
- **Q14-E 范围。** 把 tnzcore 的 jpg、bmp、`Tiio::defineStd()` 和 psdlib 并进第 14 步（表里没排，image 的 psd 读取器要 psdlib 才能链接）；avi（只在 Windows、VFW）不进无 Qt 构建，留在 Qt 构建，Windows 的去 Qt 到分叉时再说。倾向如此，迁移表照改。

### 9.9 第 15 步（`Preferences`）的盘点与拆分（2026-12-03；只盘点，没有代码）

迁移表第 15 步写的是"`Preferences` 换成注入的键值存储（Q4），桌面实现放进 toonzqt、文件格式不变"，进入无 Qt 构建一栏是"`preferences.cpp` 移出或变薄"，验收是"用改动前的构建写一份 preferences.ini，新构建读进再写出，逐字节相同"。下面是第 14 步之后的实测。

**`Preferences` 现在的样子。** `preferences.cpp` 1195 行，`preferences.h` 617 行，`preferencesitemids.h` 257 行（只有枚举，不碰 Qt）。
- 是带 `Q_OBJECT` 的单例，有 4 个信号：`startAutoSave`、`stopAutoSave`、`autoSavePeriodChanged`（由 `autosaveEnabled`、`autosavePeriod` 两项的回调发出）、`fillOnlySaveboxChanged`（`setValue` 里值变了才发）。连接它们的只有 8 处：`toonz/tapp.cpp` 2 处，`toonz/preferencespopup.cpp` 4 处，`tnztools/filltool.cpp`、`rastererasertool.cpp` 各 1 处。
- 每一项是 `PreferencesItem`：`QString idString`、`QMetaType::Type type`、`QVariant value/min/max`、编辑后回调（成员函数指针）。181 项：Bool 91、Int 41、QString 23、QColor 20、Double 4、QSize 1（`iconSize`）、QVariantMap 1（`colorCalibrationLutPaths`）。
- 存储是 `std::unique_ptr<QSettings>`（INI），文件是 `ToonzFolder::getMyModuleDir()/preferences.ini`，不存在时从模板目录复制。读：Bool、Int、Double、QString 是 `contains && canConvert(type)` 后原样存 `QVariant`（从 INI 读来的都是 `QString`，`getIntValue` 等再转换）；QSize 先读 `@Size(...)`，再兼容旧的 `idX`、`idY`；QColor 读 "r g b a" 字符串，再兼容旧的 `id_R/_G/_B/_M` 和 `id.r/.g/.b`；QVariantMap 读 `@Variant(...)`，值都转成字符串。写（`setValue`）：颜色写 "r g b a" 字符串，Bool 写字符串 "1"/"0"，其余把 `QVariant` 原样交给 QSettings（于是 int 写成 `80`，double 按 Qt 的最短表示，QSize 写 `@Size(80 45)`，map 写 `@Variant(` 加 QDataStream 的二进制转义）。`resolveCompatibility` 处理 5 个改名的旧键。
- 关卡格式（`LevelFormat`）：`QString m_name`、`QRegularExpression m_pathFormat`（不分大小写，必须整串匹配 `fp.getQString()`）、优先级、`LevelOptions`；存成 QSettings 数组 `levelFormats`（`size` 和 `1/name`、`1/regexp`……）。两个内置格式的名字用 `Preferences::tr()` 翻译后**存进文件**；读入时按 `tr("PNG")` 认出 V1.5 以前的旧条目并静默改写。
- 其余 Qt：语言、样式表、房间的列表（`QStringList`、`QMap<int, QString>`，目录用的是已经不带 Qt 的 `TSystem`）；`getCurrentStyleSheet()` 用 `QFile`、`QTextStream`、`QRegularExpression` 读 qss（只有应用启动时用）；约 25 个返回 `QString` 的内联取值函数。
- 回调的副作用：单位（`TUnit`，tnzbase，不带 Qt）、`TImageWriter` 的背景色（不带 Qt）、`TUndoManager::setUndoMemorySize`（`TUndoManager` 在第 16 步之前只在 Qt 构建里声明，第 6 节的例外）。
- 头里包含 `<QString>`、`<QObject>`、`<QMap>`、`<QRegularExpression>`、`<QVariant>`、`<QDataStream>`、`<QMetaType>`；`preferences.cpp` 还包含了没用到的 `tscenehandle.h`（QObject）、`<QAction>`。

**谁在用。** 包含 `preferences.h` 的 .cpp 有 162 个。
- 核心一侧：toonzlib 25 个文件约 95 处，几乎都是 bool、int、double、颜色、尺寸的取值；用到返回 `QString` 的只有 `toonzscene.cpp`（`getUnits() == "pixel"`、`getDefRasterFormat()`）、`toonzfolders.cpp`（`getCustomProjectRoot()`、`getCurrentRoomChoice()`）、`thirdparty.cpp`（ffmpeg、rhubarb 的路径和超时，也写回）、`orientation.cpp`（第 17 步搬去 toonzqt）。关卡格式的匹配：`toonzscene.cpp` 1 处，应用里 `loadfoldercommand.cpp`、`flipbook.cpp`、`ocaio.cpp` 各 1 处。`txshsimplelevel.cpp` 用 `getLayerNameEncoding()`（已经是 `std::string`）。engine 3 处（`getDefLevelDpi`、`isSaveUnpaintedInCleanupEnable`、构造）。image 在 14c 之后不再用（`tiio_ffmpeg.cpp` 那一处在 ffmpegio 里）。
- 界面一侧：toonz 82 个文件约 500 处，toonzqt 20 个约 80 处，tnztools 24 个约 80 处，stopmotion 2 个。`setValue(id, QVariant)` 的调用 84 处（toonz 77、tnztools 3、stopmotion 4）；`getItem()`（`QMetaType`、`QVariant` 的 min、max）只在 `preferencespopup.cpp`（约 25 行）；`LevelFormat` 的成员只在 `preferencespopup.cpp`（约 10 行）。
- toonzlib 现在整个不在无 Qt 构建里（第 17、19 步才进），`preferences.cpp` 要依赖的 `ToonzFolder`、`TCamera` 的实现也还带 Qt。所以这一步之后 `preferences.cpp` 能做到"编译时碰不到 Qt"，链接和在无 Qt 构建里跑要等 toonzlib 的步。

**键值存储现在的样子。** 6b 的 `TKeyValueStore`（tnzcore）只有字符串的读写；桌面实现是 tnzcore 的 `tkeyvaluestore_qt.cpp`（照 Q9-A 的做法放在只进 Qt 构建的文件里，第 20 步随其余 `*_qt.cpp` 搬出，所以迁移表这一行写的"桌面实现放进 toonzqt"实际在 6b 已经定成这样，不另搬）；无 Qt 构建内置的是空实现。

**为什么逐字节不变是可以保证的。** 桌面仍由 QSettings 写文件。QSettings 写出的 INI 只取决于它内存里最后的键和每个值的 `QVariant` 类型，与 `setValue` 的先后无关（新键的位置不看调用顺序，`remove` 后重写的数组也一样）。所以存储的类型化方法只要把同样的类型交给 QSettings（int 给 int、double 给 double、尺寸给 `QSize`、map 给值都是 `QString` 的 `QVariantMap`、颜色和 bool 照旧给字符串），读的一侧照旧用 `QVariant` 的转换，文件就不变。要小心的是 `QVariant` 的几处语义，见 Q15-E。

**提议的拆分**（每步都单独可合并，桌面输出不变）：

| 子步 | 内容 | 验收 |
|---|---|---|
| 15a | 只加测试（Qt 构建）：一个只进 Qt 构建的探针程序，以给定的 TOONZROOT 起 `Preferences`，按脚本读出每一项（文本）、把每一项设回当前值或给定值、增删关卡格式、设 LUT 路径，退出时 QSettings 写出文件；ctest 把读出的文本和写出的 ini 与 `tests/toonzlib/data/preferences/` 下的期望文件逐字节比较（Fixtures-Update 尾注）。输入：没有文件（从模板复制）、手写的旧版文件（5 个改名的旧键、旧的颜色和尺寸写法、V1.5 以前的 PNG 关卡格式、空格式、非 ASCII、逗号和引号）、QSettings 自己写的全类型文件（`@Size`、`@Variant` 的 map） | 新测试在改前的代码上通过；期望文件就是"改动前的构建写出的 preferences.ini" |
| 15b | 键值存储加类型化的读写：int、double、尺寸、字符串到字符串的 map 的读（取不到或不能转换时返回空）和写，`remove`（连同子键）和"有没有这个 group"；bool 和颜色仍走字符串。桌面实现照上面的对应交给 QSettings；无 Qt 内置的空实现照旧什么都不存 | `test_tkeyvaluestore_qt.cpp` 照 6b 的做法加：同一组值用 QSettings 直接写和经存储写，文件逐字节相同；读的一侧与 `QVariant` 的转换逐值相同 |
| 15c | `Preferences` 的数据部分去 Qt：项改成自己的类型枚举和不带 Qt 的值（`std::wstring`、`TPixel32`、`TDimension`、`std::map`），经 15b 的存储读写；`LevelFormat` 的名字和模式改成 `std::wstring`，匹配见 Q15-C；内置格式名经第 7 步的数据翻译出口（`translateForData`，上下文仍是 "Preferences"，lupdate 的条目不变）；带 Qt 类型的成员（返回 `QString` 的取值、`setValue(id, QVariant)`、给设置面板的 `getItem`、`getCurrentStyleSheet`、语言和样式表的列表）照第 4 步的做法在头里声明、在 toonzlib 新的 `preferences_qt.cpp` 里定义；toonzlib、engine 里用 `QString` 版本的十几处改用 std 版本；`TUndoManager` 那一个回调在 .cpp 里按 Qt 构建条件编译，第 16 步去掉条件 | 15a 全过（ini 逐字节相同）；A/B 只剩已知差别；lupdate 前后 toonzlib.ts 相同 |
| 15d | 信号去掉（Q15-B），`Preferences` 不再是 QObject；8 处连接改接适配器 | 15a 全过；应用里人工验收：自动保存的开关和间隔、填充工具"只在保存框内"的切换 |
| 15e | 无 Qt 的编译检查（Q15-D）：无 Qt 构建编译 `preferences.cpp`（只编译不链接），"碰不到 Qt 的头"的检查覆盖它；Qt 构建里一个注入内存存储的 `Preferences` 测试（不经 QSettings：类型化读写、旧键兼容、关卡格式的读写和匹配） | 无 Qt 的检查过；新测试过；虚拟机照旧 |

**提议请主会话定的问题**：
- **Q15-A 形状。** (a) `Preferences` 留在 toonzlib，里面不带 Qt；界面要的 Qt 便利接口照第 4 步的做法（头里声明、前置声明 `QString`、`QVariant`，定义在 `preferences_qt.cpp`），500 多处界面调用一处不改，只改 8 处信号连接、设置面板里 `getItem` 和 `LevelFormat` 的约 35 行，以及只因 `preferences.h` 不再间接包含 Qt 头而编不过的界面文件（机械地补包含）。(b) 现在就拆：核心只留一个"核心设置"对象（toonzlib、engine 实际读的约 50 项），界面的 `Preferences` 搬进 toonzqt、包着它；这是 Q4 (c) 的一半，要动 160 多个文件的包含和全部核心调用点。倾向 (a)；Q4 的跟进（要不要收缩到 (c)）在第 15 步做完时连同 (b) 一起报所有者。
- **Q15-B 信号。** (a) 核心里改成观察者回调（加、删监听者，同步调用，时机与现在发信号的地方相同）；toonzqt 加一个 QObject 适配器，带同名的 4 个信号，第一次用到时向 `Preferences` 登记；8 处连接只把发送者从 `Preferences::instance()` 换成适配器。(b) 8 处直接改用回调（要自己管理解除登记：设置面板会析构）。倾向 (a)：与第 16 步 Handle 的做法同形，界面一侧的代码几乎不动。
- **Q15-C 关卡格式的模式匹配。** 模式是用户可写的正则（PCRE 语法，`QRegularExpression`，不分大小写，整串匹配）。(a) 模式存成字符串；匹配用编译时选定的内置实现：Qt 构建照旧用 `QRegularExpression`（放在 `preferences_qt.cpp`，行为不变），无 Qt 构建用 `std::regex`（ECMAScript、不分大小写）：两个内置格式的模式在两边结果相同，用户写了 PCRE 独有的语法（后顾、占有量词、`\p{..}` 等）时无 Qt 构建可能不同，记已知问题。(b) 两边都用 `std::regex`：桌面对用户模式的行为可能变，不取。(c) 做成注入的匹配服务：多一个接口，现在只有一个用处，不值。倾向 (a)。
- **Q15-D 无 Qt 一侧做到哪里、怎么验证。** toonzlib 还不在无 Qt 构建里。(a) 这一步只保证 `preferences.cpp` 和 `preferences.h` 编译时碰不到 Qt：无 Qt 构建多一个只编译不链接的目标编它，"碰不到 Qt 的头"的检查覆盖它；行为用 Qt 构建里注入内存存储的测试验证（15e）；真正链接、在无 Qt 构建和 iPad 模拟器里跑，等 toonzlib 的步。无 Qt 构建内置的存储仍是空的（什么都不存）：iPad 壳把设置存在哪里、什么格式，是 Q4 的另一个跟进，第 15 步做完时报所有者。(b) 现在就把 `preferences.cpp` 连同它依赖的 `ToonzFolder`、`TCamera` 等一起搬进无 Qt 构建：要先清那些文件的 Qt，超出这一步。倾向 (a)。
- **Q15-E `QVariant` 的几处语义怎么处理。** 新代码里值有了确定的类型，有三处与现在的不完全一样，都只在界面一侧可见：① `fillOnlySaveboxChanged` 现在比较的是 `QVariant`：从文件读来的值是字符串 "1"，面板设的是 bool `true`，Qt 5 认为两者不等，于是启动后第一次设成同样的值也会发一次信号；新代码只在值真的变了时才发（多发的那次只是让工具把同一个值再设一遍）。② `setValue(id, QVariant)` 现在把调用方给的 `QVariant` 原样写进文件；新代码按这一项的类型转换后再写，只有调用方给了不同类型的值（比如给 int 项传字符串）时写出的字可能不同——15c 时逐个查 84 处调用，有这样的就在 15a 的测试里钉住或照原样处理。③ 不成对的 UTF-16 代理项（字符串项里几乎不可能出现）转成 `std::wstring` 再转回可能不同。倾向：① 接受，记进第 8 节；② 查清后按查的结果办，查出的都报；③ 接受，不专门处理。
- **其余我自己按惯例定、不另问的**：内置关卡格式名的翻译走 `translateForData`（Q14-A 同样的理由：译文存进数据）；`getLayerNameEncoding()` 这一步不删（Q4 跟进清单里已有）；`preferences.h` 不用条件包含给界面留 Qt 头，界面缺的包含机械补上（条件包含会让 Qt 构建里核心误用 `QString` 也编得过）。

### 9.10 第 16 步（Handle、`PaletteController`、撤销）的盘点与拆分（2026-12-03；只盘点，没有代码）

迁移表第 16 步：Handle 的信号换成观察者回调、toonzqt 配 Qt 适配器；`TUndoManager` 去 QObject；移除 `tundo.h` 里 `NEXTTOONZ_WITH_QT` 的条件（第 10h 步的临时例外），`TUndo` 的历史文字不再是 `QString`。进入无 Qt 构建的是 9 个 Handle 和 `PaletteController`。验收：toonzlib 的单测加 Handle 通知的测试；应用里人工验收。下面是第 15 步之后（phase0 = `7941aae30`）的实测。

**9 个 Handle 和 `PaletteController`**（toonzlib，共约 1800 行）都是带 `Q_OBJECT` 的类，界面靠它们的信号知道"当前的场景、xsheet、帧、列、关卡、对象、特效、洋葱皮、调色板变了"。
- 信号 57 个：`TSceneHandle` 10 个（其中 `preferenceChanged(const QString &)`）、`TPaletteHandle` 13 个（5 个 `broadcast*` 用来在两个调色板 Handle 之间互相转发，`connectBroadcasts` 是 Handle 连 Handle）、`TFrameHandle` 7 个（其中 `triggerNextKeyframe(QWidget *)` 两个带界面类型）、`TXsheetHandle`、`TXshLevelHandle`、`TFxHandle` 各 5 个、`TObjectHandle` 4 个、`TOnionSkinMaskHandle` 2 个、`TColumnHandle` 1 个；`PaletteController` 5 个（其中 `colorPassivePicked(const QColor &)`）。
- 槽：`TFrameHandle`（下一帧、上一帧、播放开关……）、`TObjectHandle`、`TFxHandle`、`TSceneHandle`、`PaletteController`（`editLevelPalette` 等）都有公开的槽，别处用 `SLOT()` 连到它们。
- 别的 QObject 用法：`TFrameHandle` 播放和拖动时间轴用 `startTimer`/`timerEvent`；`TSceneHandle` 切换场景时用一个 3 秒的单次 `QTimer` 晚些删掉旧场景（注释说是为了躲开迟到的信号写已释放的场景）；`TFrameHandle` 有 `QString` 的帧名转换；`TFxHandle` 存一个 `QString` 的"上一个动作"；`toonzqt/stageobjectselection.cpp` 对 xsheet Handle 用了一次 `blockSignals`。
- **谁连这些信号**：字符串形式的 `connect(…, SIGNAL(xsheetChanged()), …)` 约 430 处（toonz 267、toonzqt 96、tnztools 38、toonzlib 26、stopmotion 5），成员函数指针形式约 95 处，分布在 74 个文件里；还有若干 `SLOT()` 连到 Handle 的槽。字符串形式的连接在运行时才按名字查，名字或发送者不对时编译照过，只在运行时打一行警告、连接失败。
- **谁用 Handle**：几乎都在界面（toonz、toonzqt、tnztools、stopmotion）。toonzlib 里只有 `PaletteController`（自己 new 三个 `TPaletteHandle` 并连它们的信号）和 7 个命令文件（`fxcommand`、`palettecmd`、`studiopalettecmd`、`tstageobjectcmd`、`doubleparamcmd`、`stageobjectutil`，以及抽象接口 `tapplication.h`）拿 Handle 调 `notify*()`、`get*()`。Handle 都由应用（`TApp`）创建，`PaletteController` 除外。engine、tcomposer、测试都不用 Handle。

**撤销**（tnzcore 的 `tundo.h`，第 10h 步起的例外：`TUndo::getHistoryString()` 和 `TUndoManager`、`TUndoScopedBlock` 只在 Qt 构建里声明；`tundo.cpp` 不在无 Qt 构建里）。
- `getHistoryString()` 返回 `QString`、缺省用 `QObject::tr("Unidentified Action")`，重写它的有 210 处：toonz 107、toonzlib 58、toonzqt 24、tnztools 12、头文件里的 8、tnzcore 1（`TUndoBlock` 拼 "%1  etc.."）。读它的只有历史面板（`toonz/historypane.cpp`）和 `TUndoBlock`。
- `TUndoManager` 是单例 QObject，信号 `historyChanged`、`somethingChanged`，连接和发出共约 47 行。`TUndoManager::manager()` 本身（`add`、`beginBlock`……）在约 125 个文件里用，不涉及 Qt，不用改。第 15c 步 `Preferences` 的撤销内存回调按 `NEXTTOONZ_WITH_QT` 条件编译，等这一步去掉。

**提议的拆分**（每步都单独可合并，桌面行为不变）：

| 子步 | 内容 | 验收 |
|---|---|---|
| 16a | 只加测试（Qt 构建）：每个 Handle 和 `PaletteController` 一个记录器（遍历它的元对象连上全部信号），按脚本做 `set*`、`notify*`、切换场景、调色板的 broadcast、播放和拖动的开始结束，把信号的顺序和参数钉住；`TUndoManager` 的 `add`、`undo`、`redo`、分块、`popUndo`、内存上限各会发哪些信号；`TUndoBlock` 拼出的历史文字 | 新测试在改前的代码上通过 |
| 16b | 撤销（Q16-B、Q16-C）：历史文字改成 `std::wstring`；`TUndoManager` 不再是 QObject，信号改回调、toonzqt 加适配器；`tundo.h` 的条件全部去掉，`tundo.cpp` 进无 Qt 构建；`Preferences` 那处条件编译去掉 | 16a 的撤销部分照旧通过；历史面板人工看一眼；无 Qt 构建和 iPad 里跑撤销的单测 |
| 16c | 9 个 Handle 按 Q16-A 拆成核心的类和 Qt 的类；`tapplication.h` 跟着改 | 16a 的 Handle 部分照旧通过；人工验收 |
| 16d | `PaletteController` 同样拆 | 同上 |
| 16e | 核心的 Handle、`PaletteController` 加进第 15e 步的无 Qt 编译检查；Qt 构建里用普通回调（不经 Qt）测通知 | 无 Qt 的检查过；新测试过 |

**提议请主会话定的问题**：
- **Q16-A Handle 怎样给界面留住信号。** (a) 每个 Handle 变成纯 C++（观察者回调），toonzqt 给每个 Handle 实例配一个 Qt 适配器对象，发同名信号、带原来的槽；约 530 处连接（74 个文件）把发送者（和连到 Handle 槽的接收者）机械地换成适配器。好处是一个 Handle 只有一个类；坏处是改动大，而其中约 430 处是字符串形式的连接，漏改或改错编译照过、只在运行时失败（要另写检查：扫描所有 `connect` 的返回值或运行时警告）。(b) 每个 Handle 拆成两个类：核心的类（不带 Qt，持有状态、`notify*` 调观察者回调，新名字，比如 `TXsheetHandleCore`），和保留原名的 Qt 类（`class TXsheetHandle : public QObject, public TXsheetHandleCore`，构造时把自己登记成观察者、照旧发同名信号，原来的槽、计时器、带 `QWidget`/`QString` 的信号和成员都留在它身上）。界面的 530 处连接一处不改；toonzlib 里 7 个命令文件和 `tapplication.h` 改用核心的类（界面传进去的是 Qt 类，自动向上转换）；`tapplication.h` 返回核心的类，工具一侧的 `TTool::Application` 用同名的取值函数返回 Qt 类（就是 `TApp` 创建的那些对象，`static_cast` 向下转换）。Qt 类的头文件路径不变（界面的包含不动），实现放 toonzqt（终态的位置，以后不用再搬）。倾向 (b)：改动集中、界面不动、没有只在运行时才暴露的风险；两个类名是代价，在头文件里写清楚。
- **Q16-B 历史文字。** (a) `TUndo::getHistoryString()` 改成返回 `std::wstring`（已经翻译好的界面文字）；210 处重写机械地改返回类型、在返回处加 `.toStdWString()`（界面和 toonzlib 里照旧用 `tr()` 翻译；toonzlib 到它自己进无 Qt 构建的步再换成注入的界面翻译出口，记一条跟进）；缺省的 "Unidentified Action" 和 `TUndoBlock` 的 "%1  etc.." 在 tnzcore 里照第 15e 步那样按构建选内置实现（Qt 构建 `QObject::tr`，上下文不变，lupdate 不变；无 Qt 构建英文原文）；历史面板转回 `QString`。(b) 返回不翻译的 `TTranslatableText`（要加参数），界面显示时翻译：合 Q2 的本意，但 210 处里大多数要拼关卡名、帧号，得重写成"上下文、原文、参数"，量大易错。倾向 (a)。
- **Q16-C `TUndoManager` 的信号。** (a) 照第 15d 步 `Preferences` 的做法：核心里回调，toonzqt 一个单例适配器 `TUndoManagerSignals` 发同名信号，约 47 行连接换发送者（成员函数指针和字符串都有，数量小，逐个看）。(b) 照 Q16-A (b) 的子类：`TUndoManager` 是 tnzcore 里的单例，要让桌面换成子类得先给单例加注入，不值。倾向 (a)。
- **其余我按惯例定、不另问的**：Handle 和 `PaletteController` 的信号参数里的 Qt 类型在核心的回调里换成核心类型（`QString` → `std::string`/`std::wstring`、`QColor` → `TPixel32`），Qt 类照旧发原来的类型；`triggerNextKeyframe(QWidget *)` 这类只有界面用的信号整个留在 Qt 类上；`TFrameHandle` 的播放计时器和 `TSceneHandle` 晚删旧场景的计时器留在 Qt 类上，核心经两个虚函数交给它（核心的缺省：不计时、立刻删）；Handle 连 Handle 的 broadcast 在核心里用观察者转发，Qt 类照旧发 `broadcast*` 信号；回调在发信号的地方同步调用、按登记的顺序（与直接连接相同）。

### 9.11 第 17 步（toonzlib 的大部分）的盘点与拆分（2026-12-04；只盘点，没有代码）

迁移表第 17 步：其余 QObject 模型类去 QObject；`QMessageBox`、光标改成回调；`orientation.cpp` 移到 toonzqt；toonzlib 的 viewer 一侧 GL 移到 `tnzglview`（Q1）；toonzlib 的线程原语（Q9-B）。进入无 Qt 构建一栏是"toonzlib 的大部分"，验收同第 16 步。下面是第 16 步之后（phase0 = `89c0bd73f`）的实测。

**量。** toonzlib 有 159 个源文件（139 个加 `sandor_fxs` 的 20 个）。现在无 Qt 构建里只编 6 个（第 15e、16e 步的编译检查：`preferences.cpp` 和 5 个 Handle 的核心类）。做了一次试验（没有提交）：把 159 个全放进编译检查，**107 个编不过，52 个已经能编**。编不过的大多卡在头上：

| 头 | 卡住的源文件数 | 卡在什么 | 归哪一步 |
|---|---|---|---|
| `txshlevel.h` | 20 | `QObject` 基类 | 17 |
| `txshcolumn.h` | 17 | `QPair` | 17 |
| `scriptbinding.h` | 11 | QtScript | 19 |
| `tcenterlinevectorizer.h` | 8 | `QObject`、信号 | 17 |
| `ttileset.h` | 6 | `QString` | 17 |
| `tstageobject.h` | 6 | `QStack` | 17 |
| `sceneproperties.h` | 4 | `QList`、`QString` | 17 |
| `cleanupparameters.h` | 3 | `QString` | 17 |
| `imagemanager.h` | 2 | `QReadWriteLock` | 17 |
| `boardsettings.h` | 2 | `QFont`、`QPainter`、`QImage` | 18 |
| 各卡 1 个 | — | `txshnoteset.h`、`tstageobjectspline.h`、`tstageobjectcmd.h`、`sceneresources.h`、`rasterstrokegenerator.h`、`preferencesitem.h`、`onionskinmask.h`、`navigationtags.h`、`multimediarenderer.h`、`fullcolorpalette.h`、`cleanupcolorstyles.h`、`Naa2TlvConverter.h`、`orientation.h`、`tthread_qt.h`、`scriptengine.h` | 17（后两个随 19） |

源文件本身用 Qt 的（不算 QtScript 的 12 个）有 50 多个，按种类分：

1. **还剩的 QObject 类**（Handle 和 `PaletteController` 第 16 步已拆）：
   - `TXshLevel`：只是继承 `QObject`，没有信号、槽，也没有用元对象的地方；`TXshSimpleLevel` 带 `Q_OBJECT`，同样没有用到。
   - `MovieRenderer`、`MultimediaRenderer`：各有一个槽 `onCanceled()`，全树没有人连它（死代码）。两者都有一处跑嵌套事件循环的等待：`MovieRenderer` 结束时可选地停 500 毫秒（`QEventLoop` 加 `QTimer`），`MultimediaRenderer` 等每段渲染结束（`m_eventLoop.exec()`）。第 9b 步的派发器已经有 `waitUntil`，照用即可。
   - `FullColorPalette`：带 `Q_OBJECT`，没有信号；读写用 `QFile`、`QSaveFile`。
   - `StyleManager`（自定义样式的图样管理）：信号 `pinsToTopChanged`、`patternAdded`，界面只有 `toonzqt/styleeditor.cpp` 一处连接；生成样式小图用 `QOffscreenSurface`、`QOpenGLContext`（归 GL 部分）。
   - `VectorizerCore`（`tcenterlinevectorizer.h`）：信号 `partialDone(int, int)`，在工作线程里发出，`toonz/vectorizerpopup.cpp` 用排队连接接（2 处）；槽 `onCancel()` 用直接连接（注释说必须直接）。改成回调时要保住"进度在主线程上收到"：界面的适配器自己再发一个排队的信号（或经派发器 `post`）。
   - `TXshSoundColumn`：一个 500 毫秒的单次 `QTimer`（开始播放后 500 毫秒查一次声音是不是已经放完，放完就关设备；没放完就不再查）；以及下面第 5 条的 `QAudioDeviceInfo`。
2. **对话框和光标**：`txshsimplelevel.cpp` 加载时两处 `QMessageBox::warning`（"File load warning"、"Image format not supported"）；`studiopalettecmd.cpp` 一处 `setOverrideCursor(Qt::WaitCursor)`；`toonzscene.cpp` 加载场景资源时一个 `QProgressDialog`。
3. **线程原语**（Q9-B 留给这一步的）：`stagevisitor.cpp` 的 `QThreadStorage<std::vector<char> *>`（每个线程一块缓冲，线程退出时删）；`stage.cpp` 只是包含了 `<QThreadStorage>`，没用；`imagemanager` 的两把 `QReadWriteLock(Recursive)`：表锁（多处写锁，`getInfo`、`getImage` 里读锁，**建图期间一直拿着读锁**，所以不同图可以同时建）和每个图的建图锁（只用写锁，等于递归互斥）。标准库的 `std::shared_mutex` 不可递归，要自己做一个与 Qt 5 递归读写锁语义相同的（同一线程可重入读、可重入写、拿着写锁时可再拿读锁；读升写仍然死锁，与 Qt 相同）。另有两处 `QThread::currentThread() == qGuiApp->thread()`（`stagevisitor.cpp`、`stylemanager.cpp`）换成第 9b 步的 `TThread::isMainThread()`。
4. **`orientation.cpp`**（1548 行，xsheet 的竖排、横排布局：`QRect`、`QPainterPath`、`QBoxLayout`、`tr()`，读 `Preferences` 的布局名）。核心里用它的不止界面：`TXsheet` 每个方向存一个 `ColumnFan`（构造时用方向的 `LAYER`、`CAMERA_LAYER` 两个像素尺寸），`TXshSoundLevel` 按方向缓存"每个像素的波形值"（用 `FRAME`、`INDEX`、`SOUND_AMPLITUDE`），`tstageobjecttree.cpp` 取竖排的 `ColumnFan`。界面一侧 27 处经 `getColumnFan`、`getValueAtPixel` 用它们。所以不能整个搬走，见 Q17-E。
5. **声音列的格式**：`TXshSoundColumn::getOverallSoundTrack` 在 Windows 以外用 `QAudioDeviceInfo::defaultOutputDevice()` 把格式改成默认输出设备支持的（采样率不支持就改 44100，再取 `nearestFormat`），没有设备时抛 `NoDevice`。它不只用于播放：`TXsheet::makeSound` 也走它，**渲染出的影片的声音格式取决于这台机器的默认输出设备**（`MovieRenderer`、`moviegenerator`、`rendercommand`）。见 Q17-D。
6. **界面文字 `tr()`**：toonzlib 15 个文件约 120 处（`fxcommand` 21、`sceneproperties` 19、`customvectorbrushexporter` 18、`stageobjectutil` 14、`palettecmd` 13、`tstageobjectcmd` 8、`studiopalettecmd` 8、`mypaintbrushstyle` 5、`avicodecrestrictions` 5、`doubleparamcmd` 3、`orientation` 2，其余各 1），其中撤销的历史文字 58 处（第 16 步的 Q16-B 留下的 Q7 跟进）。大多带 `%1` 参数。见 Q17-C。
7. **头里的 Qt 容器和字符串**（机械）：上表中归 17 的那些头里的 `QPair`、`QList`、`QStack`、`QSet`、`QMap`、`QString`、`QStringList`；`stage2.h` 的三个检查单例（`CameraTestCheck` 等）存一个 `QAction *`，读它的勾选状态（界面 6 处 `setToggle`）。
8. **其余文件级的 Qt**：
   - 路径和文件：`toonzfolders.cpp` 的 `QStandardPaths`（文稿、桌面、缓存、应用数据 4 个目录），`mypaintbrushstyle.cpp` 的 `QStandardPaths`（MyPaint 笔刷目录），`tproject.cpp` 的 `QDir`、`QFileInfo`，`fullcolorpalette.cpp` 的 `QSaveFile`，`customvectorbrushexporter.cpp` 的 `QDir`、`QTemporaryFile`。
   - 存储：`studiopalette.cpp` 用 `QSettings` 读写调色板表（一个 INI 文件，键是调色板 id），第 6b 步的 `TKeyValueStore::open(path)` 正合用（要加列出全部键）。
   - JSON：`mypaintbrushstyle.cpp` 保存改过的 MyPaint 笔刷时用 `QJsonDocument` 读原笔刷、改 `base_value`、写出（`QJsonObject` 的键按字母序、缩进是 Qt 的格式，写出的 `.myb` 字节由它决定）。
   - 文字编码：`txshsimplelevel.cpp` 的 `QTextCodec`（psd 图层名的 SJIS，与第 14 步 image 一侧同一件事，照那里的 iconv 做法）。
   - 正则：`txshlevelcolumn.cpp`、`txshmeshcolumn.cpp`、`txshsimplelevel.cpp` 的 `QRegularExpression`，模式都写死在代码里（不是用户写的）。
   - 时间：`tlog.cpp` 的 `QDateTime`（日志里的时间戳格式要照旧）。
   - 调试输出：`autoclose.cpp`、`Naa2TlvConverter.cpp`、`tstageobjectspline.cpp` 的 `qDebug`；`tcenterlineskeletonizer.cpp` 的 `QWidget`、`QPainter` 都在 `_SSDEBUG` 条件里（平时不编）。
   - 没用的包含：`stage.cpp` 的 `<QThreadStorage>`，`tstageobject.cpp` 的 `<QMetaObject>`，`cleanupcolorstyles.cpp` 的 `<QApplication>`，`imagestyles.h` 的 `<QCoreApplication>`（待逐个确认）。
   - 归别的步：`boardsettings.cpp`、`trasterimageutils.cpp` 的写字（`QFont`、`QPainter`，第 18 步）；`scriptbinding*`、`scriptengine`（第 19 步）；`thirdparty.cpp` 第 13d 步已经由 `ffmpegio` 编译，不在 toonzlib 里。

**GL 部分比迁移表写的宽。** 迁移表只列了 viewer 一侧的四样，实际 toonzlib 有 14 个源文件直接调 GL（不算 `scriptbinding_rasterizer.cpp`，它随第 19 步），另有 4 个（`stage.cpp`、`stage2.cpp`、`cleanuppalette.cpp`、`txshsimplelevel.cpp`）只包含 GL 的头：
- viewer 一侧（交互画布上画）：`stagevisitor.cpp` 的 `OpenGlPainter` 和 `RasterPainter` 的 GL 部分（模板缓冲遮罩、`glDrawPixels` 冲刷、矢量图 `tglDraw`），`imagepainter.cpp`，`glrasterpainter.cpp`，`strokegenerator.cpp`（工具画笔迹），`mypaintbrushstyle.cpp`、`imagestyles.cpp` 的 GL 画法，`textureutils.cpp`（Plastic 的贴图存储）。用它们的是 toonz（`sceneviewer`、`imageviewer`、`flipbook`、`moviegenerator`、`scanpopup`、`meshifypopup`）、tnztools（十几个工具）、toonzqt（`flipconsole.h`）。
- 离线渲染的 GL 退路（Skia 路径画不了时才走，第 8 步以来的样子）：`toonzscene.cpp` 的两个 `renderFrame`（第一个先用 `RasterPainter::setTarget` 在 CPU 上画，遇到 Plastic 变形、网格、遮罩、颜色遮罩、画不到画布上的矢量样式、引导线时整帧改用 GL；第二个带 `placedRect` 的直接用 GL，`meshifypopup` 和 Plastic 贴图用）、`imagebuilders.cpp`、`tcolumnfx.cpp`、`toonzimageutils.cpp`、`trasterimageutils.cpp`、`plasticdeformerfx.cpp`、`stylemanager.cpp`（样式小图）。
- **库的方向有个硬约束**：`tnzglview` 在 toonzlib 下面（toonzlib 为了上面这些退路链接它，第 8c 步），而 viewer 一侧的这些类要用 `Stage`、`ToonzScene`、`TXsheet`，搬进 `tnzglview` 就成环。所以迁移表"移到 `tnzglview`"的字面做不到，要另定落点，见 Q17-B。

**提议的拆分**（每步都单独可合并，桌面输出不变；GL 另起一个子步序列，见 Q17-A）：

| 子步 | 内容 | 验收 |
|---|---|---|
| 17a | 只加测试（Qt 构建），在改前的代码上钉住：`ImageManager` 的递归加锁和不同图同时建（含 TSan）；两个方向的 `dimension` 值、`ColumnFan` 的折叠和存读、`TXshSoundLevel` 每像素的波形值；`VectorizerCore` 的进度序列和取消；`StyleManager` 的两个信号；`studiopalette` 调色板表的 INI 读写字节；`FullColorPalette` 存出的字节；`tlog` 的时间戳格式；MyPaint 笔刷存出的 `.myb` 字节；`txshlevelcolumn`、`txshmeshcolumn`、`txshsimplelevel` 里那几个固定正则的匹配表；有代表性的若干条 `tr()` 文字（含 `%1`）在英文下的结果；声音列 `getOverallSoundTrack` 在这台机器上给出的格式（只记录，见 Q17-D） | 新测试在改前的代码上通过 |
| 17b | 头里的 Qt 容器和字符串换成标准库（上面第 7 条）；界面一侧调用多的，照第 4 步的做法在 `*_qt.cpp` 留 Qt 便利接口，少的改调用点；`stage2.h` 的 `QAction *` 换成普通的 bool，界面在动作切换时设 | 编译检查多出 50 来个源文件；A/B 不变 |
| 17c | 去 QObject：`TXshLevel`、`TXshSimpleLevel`、`FullColorPalette`、`MovieRenderer`、`MultimediaRenderer`（删死槽，等待改派发器的 `waitUntil`）、`StyleManager`（信号改 `TListenerList`，界面那一处连接直接登记）、`VectorizerCore`（`TListenerList` 加原子的取消标记；`vectorizerpopup` 的适配器保住排队到主线程）；`QMessageBox` 改第 13 步的 `reportWarning`（上下文照旧，lupdate 不变）；光标和进度框见 Q17-F | 17a 全过；人工：加载出错的关卡看到同样的警告；矢量化的进度条和取消 |
| 17d | 线程原语：`thread_local` 换 `QThreadStorage`（线程退出时释放，与原来相同）；tnzcore 加与 Qt 5 语义相同的递归读写锁（`tthread.h` 一侧，单测钉住重入读、重入写、写中读、多读并行），`imagemanager` 改用它；两处主线程判断改 `TThread::isMainThread()` | 17a 的 `ImageManager` 测试（含 TSan）照旧通过；A/B 的多线程 golden 不变 |
| 17e | 其余文件级 Qt（上面第 8 条）：标准目录照第 6c 步加进应用信息服务；调色板表经 `TKeyValueStore`；`QSaveFile` 等经 `TSystem`；psd 图层名照第 14 步的 iconv 做法；固定的正则换 `std::regex`（17a 的匹配表钉住）；`tlog` 的时间用 `std::chrono` 加 `strftime`，格式照旧；`qDebug` 删或改 `std::cerr`；MyPaint 笔刷的存出见 Q17-G；`tr()` 按 Q17-C | 17a 全过；lupdate 前后 toonzlib.ts 相同 |
| 17f | `orientation` 按 Q17-E 拆；声音列按 Q17-D | 17a 的方向和波形测试照旧通过；人工：xsheet 竖排、横排各切一次，声音列显示波形、拖动试听 |
| 17g | 编译检查扩到 toonzlib 除 GL、QtScript、写字（第 18 步）以外的全部源文件；"碰不到 Qt 的头"的检查覆盖它们 | 无 Qt 的检查过；虚拟机照旧 |

GL 的子步（toonzlib 真正链接进无 Qt 构建、进 iPad 模拟器，也在那里）等 17g 之后另做一次细化盘点再拆（照第 13d 步的做法，写在 9.12 节），先量清楚 golden 场景里哪些会走 GL 退路。

**提议请主会话定的问题**：
- **Q17-A 第 17 步怎么收尾。** 这一步比第 16 步大得多（107 个源文件编不过），GL 又牵涉库的方向。(a) 第 17 步只做上面 17a 到 17g（不碰 GL），收尾时 toonzlib 除 GL、QtScript、写字以外"编译时碰不到 Qt"；GL 移出作为第 17.1 步（先细化盘点，再拆），toonzlib 真正链接进无 Qt 构建和 iPad 模拟器放在 17.1 的末尾（那时 QtScript 的源文件先从 `TOONZLIB_NOQT_SOURCES` 里排除，第 19 步再正式拆库）。(b) 照迁移表一步做完，含 GL：一次报告太大，审起来难。(c) 先做 GL：GL 的落点没定，先做会卡住。倾向 (a)。迁移表这一行照此改写，原行的"移到 `tnzglview`"改成指向 Q17-B。
- **Q17-B（先定方向，17.1 细化）GL 的落点。** `tnzglview` 在 toonzlib 下面，viewer 一侧的类搬不进去。(a) 在 toonzlib 上面新建一个界面一侧的 GL 库（暂名 `toonzglview`）：viewer 一侧的绘制器搬进去；离线的 GL 退路照第 8 步栅格化后端的做法，核心只认接口，由这个库在启动时注册；toonzlib 不再链接 `tnzglview`。链接它的是 toonzqt、tnztools、toonz、stopmotion、tcomposer 等要 GL 退路的程序。(b) viewer 一侧放进 toonzqt：少一个库，但 toonzqt 是控件库，tcomposer 要 GL 退路时得链接整个 toonzqt，不取。(c) 留在 toonzlib，只在桌面构建里编：与 Q1 的终态（核心库不链接桌面 GL）不合。倾向 (a)。
- **Q17-C toonzlib 的界面文字。** (a) 照第 7 步 `translateForData` 的样子，在 tnzcore 加一个给界面的翻译出口（Qt 构建 `QCoreApplication::translate`，无 Qt 构建原文），调用点写成 `QT_TRANSLATE_NOOP("上下文", "原文")` 加显式上下文，与现在 `tr()` 的上下文逐个相同（类里的 `tr` 是类名，`QObject::tr` 是 "QObject"），lupdate 的条目不变；`%1` 用一个照 `QString::arg` 规则（替换编号最小的占位符）的小函数，单测对照。(b) 返回不翻译的 `TTranslatableText`，界面显示时翻译：合 Q2 的本意，但要改 120 处的返回类型和它们的调用方，Q16-B 已经因为同样的理由没取。(c) 带 `tr()` 的函数挪进 `*_qt.cpp`：15 个文件都要拆，命令的逻辑和文字分在两处，不取。倾向 (a)；它也了结第 16 步留下的那 58 处。
- **Q17-D 声音列的格式。** 渲染出的影片的声音格式取决于默认输出设备，这是现有的行为。(a) 设备查询搬进声音输出服务（`TSoundOutputDevice` 加"取设备支持的最接近格式"，Qt 构建的实现就是现在这段 `QAudioDeviceInfo` 代码，结果逐个相同）；无 Qt 构建没有设备时格式不改（不抛异常）；记一条已知问题："渲染的声音格式随设备变"。500 毫秒的检查经派发器延时执行（派发器加 `postAfter`，Qt 实现用 `QTimer::singleShot`，时机不变；无 Qt 的缺省立刻执行）。(b) 渲染不再看设备，按场景的格式出：改变 macOS、Linux 上影片的声音（输出变化，要所有者定），不在这一步做。倾向 (a)；(b) 作为所有者的跟进报上去。
- **Q17-E `orientation` 怎么拆。** (a) `orientation.h` 留在核心，只保留核心要的：`Orientation` 基类的 `dimension()`、`Orientations` 的注册表（`all()`、`COUNT`、`topToBottom()`、`leftToRight()`）；带 `QRect`、`QPainterPath` 的布局成员照第 4 步的做法在头里声明、数据放进 toonzqt 里的两个具体类，应用启动时注册；没有注册时（无 Qt 构建、测试程序）用一张内置的表，数值与默认布局相同，于是核心算出的 `ColumnFan` 和波形缓存与现在相同。界面的 27 处不改。(b) 把每像素的波形缓存和 `ColumnFan` 的像素尺寸搬到界面：核心更干净，但要改 27 处和存读，量大。倾向 (a)。
- **Q17-F 光标和进度框。** 一处等待光标（调色板表的命令）、一处加载场景资源的进度框。(a) 在 `tmessage.h` 旁边加两个可安装的回调："忙"的作用域和进度（开始、步进、结束），Qt 应用装上与现在相同的光标和 `QProgressDialog`，无 Qt 缺省什么都不做。(b) 挪到调用方：光标那处可以（调用方都在界面），进度框在 `ToonzScene::loadScene` 深处，要层层加参数，不取。倾向 (a)，光标那处若调用方确实都在界面，就按 (b) 挪出去、只为进度加回调。
- **Q17-G MyPaint 笔刷的存出。** 写出的 `.myb` 的字节由 `QJsonDocument` 决定（键的顺序、缩进、数字的写法）。(a) 这一个函数挪进 toonzlib 的 `mypaintbrushstyle_qt.cpp`，桌面照旧；无 Qt 构建里"保存改过的 MyPaint 笔刷"先不可用（返回失败和一条消息），记进 iPad 的功能差异，等有 JSON 库的决定再补。(b) 现在就引入一个 JSON 库（要下载，所有者同意），照 Qt 的格式写：多一个依赖，只为一个功能。(c) 自己写一个最小的 JSON 读写：要照 Qt 的格式逐字节对上，测试不少。倾向 (a)；读笔刷本身（libmypaint 自己解析）不受影响。
- **其余我按惯例定、不另问的**：`QMessageBox` 改 `reportWarning`（上下文照旧）；`QThreadStorage` 改 `thread_local`；固定的正则改 `std::regex` 并在 17a 钉住匹配表；`QStandardPaths` 照第 6c 步加进应用信息服务，无 Qt 构建给 iPad 的目录留给壳（Q4 的跟进清单里加一条）；调色板表在无 Qt 构建里经内置的空存储（不保存），与第 15 步 `Preferences` 相同，同样记进 Q4 的跟进；死槽、没用的包含、`_SSDEBUG` 里的调试代码不动或直接删（输出无关，记在提交里）；只包含 GL 头而不调 GL 的 4 个文件去掉包含，随 17b、17e 做。

### 9.12 第 17.1 步（toonzlib 的 GL）的细化盘点与拆分（2026-12-04；只盘点，没有代码）

第 17 步按 Q17-A 把 GL 留给这一步；Q17-B 已定 (a)：在 toonzlib 上面新建一个界面一侧的 GL 库（暂名 `toonzglview`），viewer 一侧的绘制器搬进去，离线的 GL 退路由它在启动时注册，toonzlib 不再链接 `tnzglview`，CI 的依赖检查加一条"toonzlib 不链接 `tnzglview`"。下面是细化的结果。

**量。** toonzlib 里直接调 GL 的源文件 14 个（`stagevisitor`、`imagepainter`、`glrasterpainter` 及其私有的 `texturemanager`、`strokegenerator`、`mypaintbrushstyle`、`imagestyles`、`textureutils`、`toonzimageutils`、`trasterimageutils`、`tcolumnfx`、`toonzscene`、`imagebuilders`、`plasticdeformerfx`；脚本的 `scriptbinding_rasterizer` 随第 19 步），只包含 GL 头、一个 GL 函数都不调的 3 个（`stage.cpp`、`stage2.cpp`、`cleanuppalette.cpp`；`txshsimplelevel.cpp` 的已在 17h 去掉）。公开头里，`stagevisitor.h`、`stage.h`、`stageplayer.h` 包含 `tgl.h`（带进 GL、GLU、GLUT 的头），`stageplayer.h`、`textureutils.h` 还带进 tnzext 的 `ttexturesstorage.h`；`stage.h` 被 24 个 toonzlib、14 个 toonz、10 个 tnztools、5 个 toonzqt、2 个 stopmotion 的文件包含，而它用不着 `tgl.h`。toonzlib 链接 `tnzglview`（第 8c 步）、GL、GLU、GLEW（`imagepainter.cpp` 还在运行时查 GLEW 的扩展）。

**第 8 步留下的接缝 toonzlib 一处都没用。** tnzcore 的 `tglentries.h` 有交互画布的钩子、按名字登记的 GL 画法（`setDrawer`）、离线上下文的工厂（`OfflineContext`：清屏、画一张矢量图、读回栅格），由 `TGLView::install()` 在 toonz、tcomposer、tconverter、tcleanup、toonzpreview 启动时装上；tnzcore 和 colorfx 的退路都经它走。toonzlib 却直接用 `TOfflineGL`、`tglDraw`，`plasticdeformerfx.cpp` 还直接调 `TGLView::qtSurface`。

**按用途分三类。**
- **只在交互画布上画**（核心里没人用，搬走即可）：`OpenGlPainter`（toonz 的 `sceneviewer`、`moviegenerator`）；`ImagePainter::paintImage` 和它的 `Painter`（`sceneviewer`、`imageviewer`）；`GLRasterPainter`（toonz 的 `scanpopup`，tnztools 的 `typetool`、`rasterselectiontool`）；`StrokeGenerator` 的四个画法（tnztools 14 个文件，其余部分是几何，核心要留）；Plastic 的贴图存储（`textureutils`、`Player::texture()`）。唯一的反向依赖：模型改了要把显卡里的贴图作废，`txsheet.cpp`、`txshsimplelevel.cpp`（5 处）、`txsheethandlecore.cpp` 直接调 `texture_utils::invalidate*`。
- **两边都用**：`Stage::RasterPainter`：交互画布画栅格和矢量；离线时 `ToonzScene::renderFrame` 先让它画到 CPU 目标（`setTarget`），画不了再整帧改用 GL。样式的 GL 画法 `TTextureStyle::drawStroke`、`drawRegion` 和 `MyPaintBrushStrokeProp::draw`：`tglDraw` 经虚函数走到它们，交互画布和离线退路都走；CPU 版本（`*OnCanvas`）已经有了。
- **离线渲染的 GL 退路，10 处**（CPU 光栅化器画不了，或者没选它的时候）：① 4 个参数的 `renderFrame`：遇到画不到画布上的样式、界面线程里的 Plastic 变形、网格的线框、叠放或刚性、遮罩、颜色遮罩、引导线、自动闭合画失败，整帧改用 GL（场景图标、`icongenerator`、`print` 用它）；② 5 个参数的 `renderFrame`：**只有 GL**，没有 CPU 路径（`meshifypopup` 和 Plastic 贴图用，Mac、Linux 上借当前上下文开一个 `QOpenGLFramebufferObject`，读回经 `QImage`）；③ `TLevelColumnFx::doCompute`；④ `ImageRasterizer::build`；⑤ `PlasticDeformerFx::doCompute`；⑥–⑧ `toonzimageutils` 的两个笔画、一个区域；⑨⑩ `trasterimageutils` 的一个笔画、一个区域。③④⑥–⑩ 都是"开一个离线上下文、画一张矢量图（或一笔、一个区域）、读回"，正是第 8 步那个工厂做的事；①②⑤ 是整帧或整个网格的 GL 绘制，要用 `RasterPainter` 和贴图。
- **同一批文件里的 Qt**：`stagevisitor.cpp` 三个没人调用的函数（`rasterToQImage`、`drawRasterImages(QPainter&…)`、`getRaster(int, QTransform&)`）和"是不是界面线程"的判断（`qGuiApp`、`QThread`，界面线程以外不画 Plastic 变形）；`stage.cpp` 没用的 `QImage`、`QPainter` 等包含；`imagebuilders`、`toonzscene`、`plasticdeformerfx` 的 `QImage`、`QOffscreenSurface`、FBO 只用在 GL 退路里，随 GL 走；`trasterimageutils` 往渲染结果上写帧号（`QPainter`、`QFont`）是第 18 步的写字。

**能用来比对的手段。** A/B 渲染除了默认的 CPU 路径，还能用 `NEXTTOONZ_VECTOR_RASTERIZER` 强制走 GL 退路（第 6 到 8 步的"OpenGL 退路单线程 277 帧"就是这样比的）；它覆盖 ③④⑤ 和 ① 的整帧退路，覆盖不到 ②（只有界面调）和交互画布。

**提议的拆分**（每步单独可合并，桌面像素不变）：

| 子步 | 内容 | 验收 |
|---|---|---|
| 17.1a | 只加测试，在改前的代码上钉住：强制 GL 退路的 A/B 基准（单线程）；② 5 参数 `renderFrame` 在一个网格场景上的输出（Qt 构建、带 GL 的测试程序里）；⑥–⑩ 在没选 CPU 光栅化器时的输出；场景图标 | 新测试在改前的代码上通过 |
| 17.1b | 头文件拆开：`stagevisitor.h` 拆成核心的 `Visitor`、`Picker`、`RasterPainter` 声明和 GL 的 `OpenGlPainter`；`stage.h`、`stageplayer.h` 去掉 `tgl.h`；`ImagePainter::VisualSettings` 等纯数据放进自己的头；删掉上面三个没人调用的 Qt 函数和没用的包含 | 编译通过，A/B 不变 |
| 17.1c | 新建 `toonzglview`（链接 toonzlib、tnzglview），各程序启动时装上；只在交互画布上用的那几样搬进去（`OpenGlPainter`、`ImagePainter` 的画法、`GLRasterPainter` 和 `texturemanager`、`StrokeGenerator` 的画法、Plastic 贴图存储），贴图作废改成核心的通知（见 Q17.1-E） | A/B、golden 不变；人工：viewer、flipbook、工具的笔迹、Plastic |
| 17.1d | `RasterPainter` 的 GL 部分和 ①②⑤ 的整帧 GL 改由 `toonzglview` 注册（见 Q17.1-B、C）；界面线程的判断改成注入的（见 Q17.1-F） | 默认和强制 GL 的 A/B 都不变；17.1a 的钉子不变 |
| 17.1e | ③④⑥–⑩ 改经 tnzcore 的离线上下文工厂；样式的 GL 画法照第 8b 步登记成按名字的 drawer | 同上 |
| 17.1f | toonzlib 不再链接 `tnzglview`、GL、GLU、GLEW；CI 依赖检查加"toonzlib 不链接 `tnzglview`"（Q17-B）；编译检查扩到 toonzlib 除写字、脚本以外的全部；全套检查 | 同第 16 步，外加强制 GL 的 A/B |

**提议请主会话定的问题**：
- **Q17.1-A 新库叫什么、放哪些。** (a) 叫 `toonzglview`，放上面"只在交互画布上画"的全部和 ①②⑤ 的 GL 实现；`StrokeGenerator` 拆成核心的几何类和 `toonzglview` 里的画法（tnztools 14 个文件的调用从成员函数改成自由函数，像素不变）。(b) 放进已有的 toonzqt：tcomposer 为了 ①⑤ 的退路得链接整个控件库，Q17-B 已经否了。倾向 (a)。
- **Q17.1-B `RasterPainter` 怎么拆。** 它约 800 行的访问逻辑（`stagevisitor.cpp` 410 到 1250 行前后）两边共用，只有画法分 CPU 目标和 GL。(a) 类留在核心，GL 的那几处（开始和结束、模板遮罩、冲刷栅格、画矢量、阴影、网格、Plastic）改经一个核心声明、`toonzglview` 实现并在启动时装上的后端接口；没装后端时只有 CPU 目标能用。(b) 复制成两个类：800 行重复，以后改一处忘一处。倾向 (a)。
- **Q17.1-C 退路在没有 GL 的构建里怎么办（iPad、无 Qt）。** 那里没有 `toonzglview`，①③④⑤⑥–⑩ 遇到 CPU 画不了的东西时没有退路可走。(a) 照 CPU 路径能画多少画多少，画不了的那部分缺着，经 `reportWarning` 说一句（每次渲染一次）；桌面照旧有退路，像素不变。(b) 当作渲染失败。(c) 先把 CPU 路径补全再拆：那是 Phase 3 画布的活，会把这一步拖得很长。倾向 (a)；CPU 路径的缺口（遮罩、颜色遮罩、网格显示等）列成清单报所有者。
- **Q17.1-D ② 只有 GL 的那个 `renderFrame`。** 它的用户都在界面（`meshifypopup`、Plastic 贴图）。(a) 整个搬进 `toonzglview`，核心里不留；(b) 留在 `ToonzScene` 上，内部经注册的实现。倾向 (a)：核心少一个只能在桌面上用的入口。
- **Q17.1-E 贴图作废。** (a) 核心加一个"关卡或 xsheet 的图变了"的通知（照第 16 步的 `TListenerList`），`toonzglview` 的贴图存储订阅它；作废的时机和次数与现在相同，加测试钉住。(b) 改由界面的 Handle 去作废：模型在没有 Handle 时也会变（撤销、脚本），会漏。倾向 (a)。
- **Q17.1-F "是不是界面线程"。** `RasterPainter` 只在界面线程上画 Plastic 变形（别的线程上 `QOffscreenSurface` 会崩）。tcomposer 也建 `QApplication`，所以这里不能换成"是不是主线程"（第 17d 步记下的）。(a) 改成 `toonzglview` 注入的判断"这个线程能不能画 GL"，Qt 实现就是现在这句，结果逐个相同；没注入时为否。倾向 (a)。
- **Q17.1-G 第 17.1 步的收尾。** Q17-A 说 toonzlib 真正链接进无 Qt 构建和 iPad 模拟器放在 17.1 的末尾，但做完 17.1 还有写字的 6 个文件（`boardsettings`、`movierenderer`、`outputproperties`、`sceneproperties` 经 `boardsettings.h`，`scenefx` 经 stdfx 的 `textawarebasefx.h`，`trasterimageutils` 的帧号）编不过，它们是第 18 步的。(a) 17.1 收尾时编译检查覆盖 toonzlib 除写字、脚本以外的全部，链接进无 Qt 和 iPad 挪到第 18 步末尾；(b) 17.1 里先放一个空的文字服务，让它们先编过、先链接：第 18 步还得回头改一遍。倾向 (a)。
- **没有 OpenGL 时 CPU 画不了的清单**（Q17.1-C 的要求；17.1 做完时按代码核对过，`toonz/withoutopengl.h` 的各项）。桌面有 OpenGL，全部照旧；iPad 和无 Qt 构建在这些地方缺东西，并经 `reportWarning` 每次渲染每种原因说一次：
  1. 场景相机台图里的 Plastic 变形（交互画布上的；场景图标本来就不变形）。
  2. 网格的显示：线框、叠放顺序、刚性（交互画布）。
  3. 遮罩（TAB Pro 的遮罩列）：遮罩形状不画，被遮的内容整个画出。
  4. 颜色通道遮罩（viewer 的通道按钮）。
  5. 引导线（guided drawing）的笔画。
  6. CPU 画布画不了的矢量样式（以 `TVectorRasterizer` 的判断为准）。
  7. 墨水检查里的自动闭合缺口。
  8. Plastic 变形 fx 的输出，在 CPU 路径画不了时（没有画布构建、网格无效、没有输入）。
  9. 渲染里矢量关卡的帧，样式 CPU 画不了时（`TLevelColumnFx`、`ImageRasterizer`）。
  10. 工具往栅格图上加的笔画、区域，样式 CPU 画不了时（`ToonzImageUtils`、`TRasterImageUtils`）。
  另外整块不在核心里的：只有 OpenGL 的 placedRect 渲染（meshify 的预览、子 xsheet 的 Plastic 贴图）、交互画布的 3D 视图、flipbook 的图像绘制、工具的笔迹预览，iPad 要在自己的画布上另做（Phase 3）。这是 iPad 的功能范围，列进给所有者的跟进。
- **其余按惯例定、不另问的**：样式的 GL 画法照第 8b 步登记成按名字的 drawer（`TTextureStyle`、`MyPaintBrushStrokeProp`）；`plasticdeformerfx.cpp` 不再直接调 `TGLView::qtSurface`，改经注册的实现；`imagepainter.cpp` 的 GLEW 扩展检查随它搬走；`stage2.cpp`、`cleanuppalette.cpp` 没用的 GL 包含直接删掉；脚本的 `scriptbinding_rasterizer` 留给第 19 步。

### 9.13 第 18 步（写字、toonzlib 进无 Qt 构建、演示壳读场景）的盘点与拆分（2026-12-04；只盘点，没有代码）

第 18 步原来的内容（迁移表）：`tfont_qt`、toonzlib 里写字的 `QPainter`、stdfx 的文字特效改成注入的文字服务（Q5 (a)：桌面实现仍用 Qt，像素不变）。第 17.1 步的决定又把三件事并进来：toonzlib 真正链接进无 Qt 构建和 iPad（Q17.1-G），`toonzscene.cpp` 的 8 处 `QString`，以及演示壳读场景、合成一帧。

**toonzlib 还差什么（编译）。** 157 个源文件里 138 个已在无 Qt 编译检查里，剩下 19 个：
- 脚本 12 个（`scriptbinding*`、`scriptengine`，QtScript，第 19 步）：无 Qt 构建里排除即可，toonzlib 别的文件不引用它们。
- 经 `boardsettings.h` 的 4 个：`boardsettings` 本身（片头板：数据和画法都用 Qt），`outputproperties`（只要这个类型完整），`sceneproperties`（存读 `<clapperboardSettings>`），`movierenderer`（取片头板的栅格；**另有自己的 `QString`**：预览缓存的名字、片头板文件名的拼接）。
- `scenefx`：只因 stdfx 的 `textawarebasefx.h` 里一个 `QString` 成员（音符文字）。
- `trasterimageutils`：往渲染结果上写场景号、全局帧号（`QPainter`、`QFont`）。
- `toonzscene`：8 处 `QString`。逐条的语义（换成标准库时要守住的）：内容历史的读（UTF-8 解码，等同 `deserializeW(::to_wstring(...))`）和写（按 `||` 切行，Qt 的 `indexOf` 返回 -1 处要改成 `npos`，切点是 ASCII，字节相同）；`".tmp"`；版本号和帧数（无区域设置的十进制，等同 `std::to_string`）；异常消息的比较；空名判断；`getLevelNameWithoutSceneNumber` 按 UTF-16 码元数前 5 到 7 个字符（只在名字前几个字符有 BMP 以外的字时与 `std::wstring` 不同）。

**toonzlib 还差什么（链接）。** 试着把这 138 个目标文件和无 Qt 的核心库链成一个库：缺 68 个符号。
- 一大半是上面 19 个文件里定义的（`ToonzScene`、`TSceneProperties`、`MovieRenderer`、`buildSceneFx` 等）。
- tnzcore 里有十几个本来就没有 Qt、只是还没列进无 Qt 源文件表的文件：`tmetaimage`、`trop` 的若干个（去斑、抗锯齿、距离变换、边界）、`tsop`（声音混合）、`tstreamexception`、`tpersistset`、`tvariant`、`cpuextensions`，加进表即可。带 Qt 的：`tlogger`（取当前时刻的字符串、一个 `getQString`，小改），`uncpath`（`QString`，引擎用），`tfunctorinvoker`、`tpluginmanager`（toonzlib 不用）。
- 第三方：libmypaint（和它依赖的 json-c）。macOS 的无 Qt 构建可以链 Homebrew 的；iPad 上没有（见 Q18-F）。toonzlib 里只有 `mypaintbrushstyle.cpp` 调 libmypaint，用途是笔刷设置：读 `.myb`、基值、存读调色板时的设置键名。**画 MyPaint 样式的矢量笔画用不到 libmypaint**（用的是替代的实心轮廓样式），所以场景渲染不依赖它。
- Qt 的链接（Widgets、Script、Multimedia）在无 Qt 构建里本来就不带；`_qt.cpp` 已排除。

**写字（第 18 步原来的部分）。** 落进渲染输出像素、桌面必须逐字节不变的有三处：片头板（`boardsettings.cpp`，经 `MovieRenderer` 进影片和单独存的帧）、场景号和全局帧号（`trasterimageutils.cpp`，经 `MovieRenderer` 和应用的 `moviegenerator`）、stdfx 的两个文字特效（`Iwa_TextFx`、`Iwa_TimeCodeFx`，golden 的 `fx_sweep_font_a`，只在 Linux 上比较，macOS 上字体状态会漂，KD-4）。片头板和帧号**目前没有任何测试**。
- 片头板的数据部分（项的名字、比例矩形、颜色、字体的族/粗/斜、文字、图片项的缩放方式、文件名后缀）可以换成标准类型，存读的字节要守住 `tstream_qt.cpp` 的 `QString` 规则（写 UTF-8；`fileNameSuffix` 和字体族按字节读进 `QChar`，非 ASCII 本来就不能往返）。画法：按矩形自动缩字号（`QFontMetricsF::boundingRect` 逐像素试）、对齐画字、图片项用 Qt 的图片读取器读文件再缩放画上、日期按系统区域设置格式化（`QLocale`）。界面 `boardsettingspopup.cpp` 有 93 处直接读写 `QString`、`QColor`、`QRectF`、`QFont&`。
- 帧号：默认字体、像素字号 = 高度的 4%（取整）、粗体、上下翻转的变换、白底和半透明灰底、白字。
- stdfx 的文字特效：`Iwa_TextFx` 存的是 `QFont::toString()` 的字符串（存进 .tnz），对齐存 Qt 的 `Qt::Alignment` 整数；排版用换行和对齐的 `boundingRect`、画框线；`Iwa_TimeCodeFx` 用点数字号的 Helvetica（Windows 上 Arial）。stdfx 整个库还带着 Qt（约 25 个文件），离开 Qt 是第 19b 步。
- `TFont`（tnzcore 的 `tfont_qt.cpp`）：字形的矢量轮廓和抗锯齿位图、字体列表、度量。用户只有工具（文字工具，结果进关卡图，不直接进渲染输出）和界面（偏好里的界面字体）。tnzcore 的无 Qt 构建本来就不含它。
- 一个文字服务要覆盖的：字体列表和样式；字体描述（族、像素或点数字号、粗、斜、粗细）及其 Qt 字符串格式；度量（上升、下降、行高、单行宽度、换行对齐的外框）；往 RGBA 栅格上画字（点或矩形，对齐、换行、颜色），外加填矩形（不透明和半透明）、描边矩形、上下翻转；字形的轮廓和位图（只给 `TFont`）；片头板另要"读图片文件并缩放画进矩形"和"按区域设置格式化日期"。

**演示壳读场景、合成一帧。**
- 现在：演示壳只读单个关卡（pli、tlv、png），用 `TVectorRasterizer` 或 `TRop` 画出来；不碰 toonzlib、`TEnv`、项目。iPad 的核心由 `tests/core/ios_core.sh` 编：tnzcore、image、tnzbase 的无 Qt 部分，tnzext、sound、colorfx 的 6 个文件、画布和 Skia，第三方的 LZ4、minilzo、SuperLU、libjpeg-turbo、libpng、libtiff 都从树里编。
- 合成一帧有两条路：(A) 特效渲染（`buildSceneFx` + `MovieRenderer`/`TRenderer`，引擎 API 走的就是它）：要 stdfx（第 19b 步才离开 Qt）、`movierenderer`（片头板）、派发器；引擎库本身要第 19、20 步以后才进无 Qt 构建。(B) 相机台渲染（`ToonzScene::renderFrame`，CPU 光栅化器）：只要 toonzlib 和已有的核心库，不建特效图；toonzlib 的测试里已在参考场景上跑。**依赖最少的是 (B)**。参考工程里 `vector_basic`、`raster_png_basic`、`toonz_raster_basic` 三个场景只用基本关卡，特效节点只有 toonzlib 自己的三种，读它们不要 stdfx。
- 读场景要的：`ToonzScene::load` 经 `scenes.xml` 找到项目文件（参考工程自带，不要项目根）；关卡读取；`Preferences`（无 Qt 时键值存储是空的，全取缺省值）；stuff 目录要设上（`TEnv::setStuffDir`），但这三个场景用不到其中的文件；工作室调色板会试着建目录（出错被接住）；图像缓存要一个可写的根目录。
- iPad 上会坏的路径假设：`TEnv` 用 `-DMACOSX` 编，按桌面 `.app/Contents/...` 的布局找 `SystemVar.ini` 和程序目录，iOS 的包是平的；无 Qt 时标准位置只有文档和桌面，缓存目录是空的（第 17e 步记下的"iPad 壳要装自己的"）；`getUserNameW` 读环境变量 `USER`，没有时是 "none"；stuff 若打进包里是只读的，而图像缓存析构时会删它的根目录。

**提议的拆分**（每步单独可合并，桌面像素不变）：

| 子步 | 内容 | 验收 |
|---|---|---|
| 18a | 只加测试，在改前的代码上钉住：片头板的栅格（几种项、自动缩字号、图片项）、场景号和全局帧号的像素（Qt 构建，按平台存哈希，字体随机器变）；片头板的存读字节（含非 ASCII 的 `fileNameSuffix`、字体族）；`toonzscene` 的 8 处行为（内容历史的切行、版本号、去场景号的关卡名）；`Iwa_TextFx`、`Iwa_TimeCodeFx` 的像素（同上，按平台） | 新测试在改前的代码上通过 |
| 18b | 纯数据去 Qt：片头板的数据换标准类型（界面一侧的弹窗经转换函数）、`textawarebasefx.h` 的音符文字换 `std::wstring`、`toonzscene` 和 `movierenderer` 的 `QString`、`tlogger` | A/B、钉子不变 |
| 18c | 文字服务的接口和桌面实现（见 Q18-A、B）；片头板、帧号经它画 | 同上，外加 18a 的像素钉子 |
| 18d | toonzlib 链接进无 Qt 构建：tnzcore 补列源文件、排除脚本、MyPaint 按 Q18-F 处理；`test_without_opengl.cpp` 等搬进无 Qt 的测试（8.90 节的待办）；CI | 无 Qt 构建里 toonzlib 链接成功，它的测试通过 |
| 18e | iPad：`ios_core.sh` 加 toonzlib；`TEnv` 的 iOS 路径、标准位置和缓存目录由壳装上（见 Q18-H、I） | iPad 模拟器里 toonzlib 的测试通过 |
| 18f | 演示壳读参考场景、用相机台渲染合成一帧显示（见 Q18-G） | 所有者能在模拟器里打开三个场景、拖帧看 |

**提议请主会话定的问题**：
- **Q18-A 文字服务放哪、桌面实现怎么来。** (a) 接口在 tnzcore（与第 17e 步的标准位置一样）：带 Qt 的构建里，tnzcore 的 Qt 实现就是内置的缺省（`_qt.cpp`），程序不必安装，tcomposer、测试、应用都与原来相同；iPad 以后装 CoreText 的实现；无 Qt 且没装时不画字，经 `reportWarning` 说一次（照 `WithoutOpenGl` 的做法）。(b) 实现放 toonzqt、由程序安装：tcomposer 为了片头板和帧号得链接控件库，不取。倾向 (a)。
- **Q18-B 这一步做到哪。** (a) 接口按上面的清单一次定全；片头板、帧号在这一步改经服务；stdfx 的两个文字特效随第 19b 步（stdfx 整体离开 Qt）再改，那时接口已经够用；`TFont` 留在 tnzcore 只在 Qt 构建里编的部分，它的用户都在界面（文字工具、界面字体），iPad 的文字工具是 Phase 3 的事。(b) 照迁移表字面，stdfx 文字特效和 `TFont` 也在这一步改：stdfx 这时还整个带着 Qt，改了也进不了无 Qt 构建，等于做两遍。倾向 (a)，迁移表第 18 行照此改写。
- **Q18-C 片头板图片项的读取。** (a) 经文字服务的"读图片文件并画进矩形"，Qt 实现照旧用 Qt 的图片读取器，桌面逐字节不变；(b) 改用核心的图片读取器（`TImageReader`）：解码细节（颜色配置、格式支持）可能不同，输出会变。倾向 (a)。
- **Q18-D 片头板的日期格式。** 现在按系统区域设置（`QLocale::system()`）格式化"今天"和"现在"。(a) 也放进服务，Qt 实现照旧；iPad 用系统的；(b) 核心里固定一种格式：桌面输出会变。倾向 (a)。
- **Q18-E 片头板数据和界面的接缝。** 界面 `boardsettingspopup.cpp` 有 93 处直接改 `QFont&`、`QColor`、`QRectF`、`QString`。(a) 核心用标准类型，toonz 一侧加几个转换函数，弹窗的调用机械地改；(b) 核心保留 Qt 便利接口放进 `_qt.cpp`（第 4 步的做法）：`font()` 返回可改的 `QFont&` 这种不能照搬。倾向 (a)。
- **Q18-F MyPaint 样式在 iPad 上**（主会话先问所有者；技术选项和代价。先取了 (b)；2026-12-26 改成 (a) 但不带 json-c，见 [nexttoonz_native_shell_tools.md](nexttoonz_native_shell_tools.md) 6.7 节）：
  - (a) 取 libmypaint 1.6.1 的源码（要所有者同意下载；ISC 许可），json-c 0.19 的源码本机 Homebrew 的缓存里已经有一份（不必再下载；MIT 许可），在 `ios_core.sh` 里编：约 1 天。之后 iPad 上的 MyPaint 笔刷绘画（工具，Phase 3）也能用。
  - (b) iPad 先不带 libmypaint：`TMyPaintBrushStyle` 里用到 libmypaint 的几处（设置表、读 `.myb`、基值）挂到一个小接口后面，桌面实现是 libmypaint；iPad 的实现只带一张设置表（键名、名字、最小/缺省/最大值），在本机用已装的 libmypaint 一次生成、提交进仓库，不下载。含 MyPaint 样式的调色板照样能读能存、字节相同，场景照样渲染（画法不用 libmypaint）；读不了 `.myb` 笔刷文件（只影响用笔刷作画）。约 1 到 2 天。
  - (c) iPad 不带 MyPaint 样式：读到这种样式换成一个占位的实色样式。最省（约半天），但 iPad 上读出、存回的调色板会变，所有者的场景在 iPad 上看起来也不同。
  - 倾向 (b)：不下载，读场景和渲染与桌面相同；等 iPad 有了笔刷工具再做 (a)。
- **Q18-G 演示壳的第一帧走哪条路。** (a) 相机台渲染（`ToonzScene::renderFrame`，CPU），先用参考工程里三个只用基本关卡的场景，打进演示壳的包；特效渲染等 stdfx（19b）和引擎（19、20）。(b) 这一步就让特效渲染能在 iPad 上跑：要先把 stdfx 和 `movierenderer` 搬离 Qt，远超这一步。倾向 (a)。
- **Q18-H iPad 上的 stuff 和可写目录。** (a) 包里只带一个最小的 stuff（几个空目录，不带 29 MB 的整个 stuff），壳在启动时设 `TEnv::setStuffDir`，并装上标准位置的服务（缓存给应用的 Caches 目录，文档给 Documents），图像缓存的根放在可写的地方；(b) 整个 stuff 打进包：大，且有只读写入的问题。倾向 (a)。
- **Q18-I `TEnv` 的 iOS 路径。** (a) 加 iOS 的分支：iOS 上 `TEnv` 不按桌面 `.app/Contents` 去找 `SystemVar.ini` 和程序目录，路径只从壳设的值来；桌面的分支不动，行为不变。(b) 改成通用的"由程序告诉核心"：桌面也要改，没有必要。倾向 (a)。
- **其余按惯例定、不另问的**：tnzcore 那十几个没有 Qt 的文件直接列进无 Qt 源文件表；`tlogger` 的时刻字符串用 `strftime` 照 `QTime::toString` 的格式（钉住）；脚本的 12 个文件在无 Qt 构建里排除，第 19 步再拆库；`toonzscene` 的 `getLevelNameWithoutSceneNumber` 照 UTF-16 码元计数（与 Qt 逐个相同）。
- **报主会话**：已知问题 95 只在 OpenGL 钉子测试里会触发（虚拟机的调试构建，那一个场景已在 Linux 上排除）；CI 不跑 `canvas_gl` 标签，golden 和别的测试都不走那条路，没有让 CI 或虚拟机断言。

### 9.14 第 19 步（脚本绑定、stdfx、渲染一侧剩下的 Qt、演示壳渲染带特效的场景）的盘点与拆分（2026-12-04；只盘点，没有代码）

迁移表里第 19 步是 QtScript 绑定移出 toonzlib（Q3 (a)），19b 是 stdfx 进无 Qt 构建；主会话要这一次一起盘点，外加渲染引擎一侧还剩的 Qt、toonzlib 还没进无 Qt 的文件，以及演示壳要渲染带特效的场景还缺什么。下面的数字是在 ba19f83cd 上量的。

**toonzlib 还没进无 Qt 构建的文件。** 165 个源文件里 146 个在 `TOONZLIB_NOQT_SOURCES`（第 18d 步）。剩下 19 个：脚本 12 个（下一段）；7 个 `*_qt.cpp`（`preferences_qt`、`stage2_qt`、`tstageobject_qt`、`txshsoundtextlevel_qt`、`txshsoundcolumn_qt`、`audioscrubplayer_qt`、`mypaintbrushstyle_qt`），它们是第 4 步定下的"带 Qt 类型的成员放 `_qt.cpp`"，本来就只在 Qt 构建里，第 20 步收口时再看要不要搬到界面一侧。所以脚本移走以后，toonzlib 在无 Qt 构建里就是完整的。

**脚本绑定（QtScript）。**
- 12 个源文件、12 个头，约 3560 行：`scriptbinding.cpp`（基类、包装）、`_scene`、`_level`、`_image`、`_image_builder`、`_files`、`_rasterizer`、`_centerline_vectorizer`、`_outline_vectorizer`、`_toonz_raster_converter`、`_renderer`（用 `MovieRenderer`，经 `QEventLoop`、`QWaitCondition` 等渲染完），`scriptengine.cpp`（`ScriptEngine`，`QObject`，在自己的线程里跑脚本、把输出经信号送出）。12 个头都在 toonzlib 的 moc 列表里；toonzlib 链接 `Qt5::Script` 只为它们。
- 用的地方：toonzqt 的 `ScriptConsole` 控件（包含 `toonz/scriptengine.h`）、应用的 `scriptconsolepanel.cpp`、应用 `main.cpp`（命令行打开 `.toonzscript` 时直接跑脚本）。tcomposer 等命令行程序不用。`toonz/scriptengine.cpp`（另一个带 `QScriptEngineDebugger` 的引擎）不在任何 CMake 列表里，是死文件。
- 现在没有任何脚本的测试；参考工程有 `scripts/` 目录，只有 `scenes.xml`。
- 翻译：这 11 个绑定文件里有约 83 处 `tr()`，现在在各语言的 `toonzlib.ts` 里。移到别的库，如果翻译跟着库走，`toonzlib.ts` 就会变（Q2 要求 lupdate 产出的 .ts 不变）；翻译按上下文查找，与在哪个库无关，所以可以让 toonzlib 的翻译源列表照旧包含这些文件，.ts 一字不变（见 Q19-A）。
- 做法（Q3 (a)，不换引擎）：新库 `toonzscript`，在 toonzlib 上面、toonzqt 下面（toonzqt 的控件要用它），源文件原样搬过去，头文件路径不变（调用点不改），导出宏换成它自己的；toonzlib 不再链接 `Qt5::Script`，toonzqt 和应用链接 `toonzscript`。

**stdfx。** 在无 Qt 的编译选项下逐个试编了 stdfx 在 CMake 里列出的 193 个源文件（只做语法检查，`-fsyntax-only`）：163 个已经编得过，30 个编不过。按原因分：
- **只是 Qt 的值类型**，约 20 个：`QList`、`QVector`、`QMap`、`QSet`、`QPair`（粒子、散景、辉光、肥皂泡、色调曲线等），`QPointF`、`QPoint`、`QRect`、`QSize`，`QVector2D`、`QVector3D`、`QMatrix`、`QTransform`、`QPolygonF`（径向、旋转模糊，桶形畸变，地面凹凸，分形噪声，走廊、旋转渐变）。换成标准库和核心类型是机械的，但 `QVector2D`、`QVector3D` 用 `float` 运算，`normalized()` 等有 Qt 自己的模糊比较，`QPolygonF` 的点在内判定有填充规则：要逐个照 Qt 的语义复制，并像 tconvert 的 AsQString 函数那样在 Qt 构建里对照 Qt 测，否则输出会变。`stdfx.cpp` 只多包含了一个没用的 `<QCoreApplication>`；两个粒子特效用 `QString` 处理端口名。
- **两个文字特效**：`Iwa_TextFx`、`Iwa_TimeCodeFx`（见下面单独一段）。
- **GPU 特效**（OpenGL，Qt 的 OpenGL 类）：ShaderFx 一族（`shaderfx.cpp`、`shadingcontext.cpp`、`shaderinterface.cpp`，从 `library/shaders` 的接口文件在运行时声明特效，`SCMDelegate` 每次渲染开始建一个 `QOffscreenSurface`，所以 tcomposer 和引擎要 `QGuiApplication`），和 `iwa_flowpaintbrushfx.cpp`（用 `QOpenGLContext`、`QOpenGLTexture`、`QPainter` 画笔触）。迁移表已定 ShaderFx 和 GLSL 特效不进无 Qt 构建、留 Phase 3；流动画笔原来没算进去。
- **OpenCV**：`iwa_bloomfx.cpp`（只在找得到 OpenCV 时编）和 `naru_lazybrush.cpp`。iPad 上没有 OpenCV。
- 语法检查过了的里面还有链接时的问题：两个粒子特效在 CPU 光栅化器没选中或画不了时退到 `TOfflineGL`（与第 17.1e 步 toonzlib 的那 7 处同类）；`pins.cpp` 用 `TOfflineGL`、`wglMakeCurrent`，但它定义的三个函数在整个树里没有调用者，是死代码。stdfx 链接 `Qt5::OpenGL`、GLEW、GLU、`tnzglview`、toonzlib、OpenCV。
- 参考工程的覆盖：GPU 特效在 `fx_sweep_gpu_a`、`fx_sweep_gpuin_a`、`shader_fx`；流动画笔、辉光（OpenCV）、散景、分形噪声在 `fx_sweep_iwa_a`；两个文字特效在 `fx_sweep_font_a`（只在 Linux 上比，依赖 CI 机器的字体）；经典粒子在 `particles_basic`。A/B 的 634 帧（1 线程和 8 线程）覆盖它们。

**两个文字特效走文字服务。** 第 18b 步的 `TTextService` 还不够，要补：
- 字体描述字符串：`Iwa_TextFx` 的字体参数（`TFontParam`）存的是 `QFont::toString()`，进 .tnz；构造时把缺省字体的描述改成 30 像素再存回。服务要能把这种字符串读成字体、再写回（Qt 的实现就是 `QFont::fromString`、`toString`；iPad 的实现要能读 Qt 的这种格式，文件格式不变）。
- 点数字号和粗细：`Iwa_TimeCodeFx` 用 `QFont("Helvetica", 点数)`（Windows 上 Arial）、`setWeight(Normal)`，取 `ascent()`。
- 排版标志：`Qt::TextWordWrap`、`Qt::AlignJustify`、垂直居中；外框线用有宽度的画笔（`QPen` 宽度）画 `drawRect`。
- 画在预乘的 ARGB32 上，再按行翻进栅格（与片头板相同的做法）。
- 测试照第 18a 步：同一进程里对照测试里留的步前 Qt 代码逐字节相同；没有服务时特效不出图、每次渲染说一次（照 Q18-A）。

**渲染引擎一侧还剩的 Qt。**
- 引擎库 `nexttoonzengine`：公开头不带 Qt；`ntengine.cpp` 在没有 Qt 应用对象时建一个 `QApplication`（为了 ShaderFx 的 `QOffscreenSurface`），并设 Qt 的组织名、应用名（`QSettings` 的存放位置跟着它）；链接 toonzlib、stdfx、sound、image、colorfx、tnzbase、tnzcore 和 Qt。stdfx 进了无 Qt 构建以后，它剩下的 Qt 只有这两件，GPU 特效经已有的 `installGraphics` 钩子装。
- stdfx：上面那些。
- 桌面才有、不进核心的：tcomposer、tcleanup、tconverter 的 `main`（Qt 应用对象）；ffmpegio（经 ffmpeg 外部进程的影片格式，Q6）；tfarm（渲染农场，Qt 网络）；声音输出（第 13e 步已在 toonzqt）。
- 第 20 步的：tnzcore 里 Qt 的主线程派发器和 `TThread::QtRunnable`（`*_qt.cpp`）搬出 tnzcore。
- 所以，没有 Qt 时要渲染一个带特效的场景，挡路的只有 stdfx（以及要不要用引擎库，Q19-F）；`buildSceneFx`、`TRenderer`、`MovieRenderer`、线程池、图像缓存都已经在无 Qt 构建和 iPad 里。

**演示壳要渲染带特效的场景还缺什么。**
- stdfx 的 CPU 部分编进 iPad（`ios_core.sh` 读一个 `TNZSTDFX_NOQT_SOURCES`），程序调 `initStdFx()`；GPU 特效、OpenCV 特效在 iPad 上不在（Q19-B、Q19-D），读到它们的场景要能读进来（见 Q19-B 的占位）。
- 主线程派发器：`TRenderer` 把"渲染完"等消息发给主线程派发器；没有 Qt 时内建的派发器要有人在等的时候抽，iPad 的主线程是 UIKit 的事件循环。壳要装一个把消息投到主队列（GCD）的派发器（`TThread::setMainThreadDispatcher`），或者只在后台线程上渲染、用引擎的 `CallbackThread::render`。
- 渲染入口：(a) 经引擎 API（`nt::Engine`、`RenderJob` 的 `Output::buffers`，演示壳本来就是那套 C ABI 的参照），要引擎库进无 Qt 构建；(b) 壳自己的 `demo_core` 直接用 `buildSceneFx` 加 `TRenderer`。见 Q19-F。
- 文字特效在 iPad 上没有文字服务（与片头板相同）：不出图、警告。Plastic 变形 fx 没有 OpenGL 时 CPU 能画就画，否则警告（第 17.1 步）。
- 与桌面比对：选不含 GPU、OpenCV、文字、随机的特效场景，单线程，和桌面（tcomposer，或 toonzlib 测试里的同一条渲染路）逐字节比，照第 18f 步的脚本做。

**提议的拆分**（每个子步单独可合并，桌面像素不变）：

| 子步 | 内容 | 验收 |
|---|---|---|
| 19a | 只加测试：新测试程序 `nexttoonz_script_tests`（带 Qt，QtScript），在参考工程上跑脚本：读场景、关卡信息、图像构建、矢量转全彩、中心线和轮廓矢量化、Toonz 栅格转换、文件操作、渲染一个场景到文件；输出（打印的文字、生成文件的哈希）钉住。进 Sanitizers 和 `NT_TARGETS` | 改前的代码上全过 |
| 19b | 新库 `toonzscript`：12 个文件原样搬过去；toonzlib 不再链接 `Qt5::Script`、moc 列表去掉它们；toonzqt、应用链接新库；翻译按 Q19-A；删掉死文件 `toonz/scriptengine.cpp` | 19a 的钉子不变；A/B；各语言 .ts 逐字节不变；脚本控制台人工验收 |
| 19c | stdfx 的钉子：两个文字特效照 18a 做差分测试（Qt 构建，`tests/toonzlib_text`）；一个不经 tcomposer 的特效渲染测试（toonzlib 测试里用 `buildSceneFx` 加 `TRenderer` 渲几个 CPU 特效场景的几帧，钉住哈希，之后在无 Qt 构建里对照）；值类型的替身（下一步）先写对照 Qt 的测试 | 改前的代码上全过 |
| 19d | stdfx 的 Qt 值类型换掉（约 20 个文件），按 Qt 的语义复制 `QVector2D`、`QVector3D`、`QPolygonF` 等用到的那几个运算 | A/B（1、8 线程）逐字节；19c 的钉子不变 |
| 19e | GPU 特效移出 stdfx：ShaderFx 一族和流动画笔搬进新的桌面库（Q19-B），程序安装它（应用、tcomposer、引擎经 `installGraphics`）；粒子的 OpenGL 退路改成注册的（Q19-C）；删掉没有调用者的 `pins.cpp`；stdfx 不再链接 Qt OpenGL、GLEW、GLU、`tnzglview` | 两种 A/B 逐字节；GPU 特效的场景不变 |
| 19f | 文字服务补上字体描述、点数字号、粗细、排版标志、带宽度的画笔；两个文字特效经它画；没有服务时的行为和测试 | 19c 的差分测试逐字节；A/B |
| 19g | stdfx 进无 Qt 构建（`TNZSTDFX_NOQT_SOURCES`；OpenCV 的按 Q19-D）；19c 的特效渲染测试在无 Qt 构建里跑，与 Qt 构建逐字节相同；CI 的无 Qt 检查覆盖它 | 无 Qt 构建里 stdfx 链接、测试通过 |
| 19h | iPad：`ios_core.sh` 加 stdfx；（按 Q19-F）引擎库进无 Qt 构建；演示壳加"Fx"分段，渲染几个 CPU 特效场景，信息行同 Scene；装主线程派发器；与桌面逐字节比对 | iPad 模拟器里特效测试通过；比对结果写进报告 |

**提议请主会话定的问题**：
- **Q19-A 脚本库放哪、翻译怎么办。** (a) 新库 `toonzscript`，在 toonzlib 和 toonzqt 之间；翻译仍算在 `toonzlib.ts` 里（toonzlib 的翻译源列表照旧包含这些文件），各语言的 .ts 逐字节不变；(b) 并进 toonzqt：toonzqt 是界面库，命令行跑脚本也要拉上它；(c) 新库带自己的 .ts：约 83 条译文要从 `toonzlib.ts` 挪到新文件，翻译者的文件会变。倾向 (a)。
- **Q19-B GPU 特效（ShaderFx 一族、流动画笔）去哪、没有时怎样。** (a) 搬进 stdfx 上面的新桌面库（比如 `tnzstdfxgl`，链接 Qt OpenGL），程序安装；没有它的程序（iPad、无 Qt）读到这些特效时用占位的特效：场景照样读进来、存回逐字节不变，渲染时这个节点不出图（透明）、每次渲染说一次（照 `WithoutOpenGl`）；ShaderFx 的接口文件仍从 `library/shaders` 读，所以占位要记下原来的标识和参数原样存回；(b) 放进 `toonzglview`：那是 toonzlib 的 OpenGL，stdfx 在它上面，层次不对；(c) 流动画笔改成 CPU 画：输出会变，归所有者。倾向 (a)。
- **Q19-C 粒子特效的 OpenGL 退路。** (a) 照第 17.1e 步注册（桌面装、行为不变；没有时只用 CPU，CPU 画不了的粒子形状说一次）；(b) 直接删掉退路：桌面在 CPU 画不了时会少画东西，输出变化。倾向 (a)。
- **Q19-D OpenCV 特效在 iPad 上。**（产品范围，最终归所有者，像 Q18-F）(a) 为 iPad 编 OpenCV（要下载源码，体积大、编译久）；(b) iPad 上不带，用 Q19-B 的占位（场景照读、存回不变，那个节点不出图、警告）；(c) 把辉光改成不用 OpenCV 的实现：输出可能变。倾向暂定 (b)。
- **Q19-E 文字特效的字体描述。** (a) 文件格式不变，仍是 `QFont::toString()` 的字符串，服务负责读写（Qt 的实现照旧；iPad 的实现读 Qt 的这种格式）；(b) 换成核心自己的格式：文件变、旧场景要转换。倾向 (a)。
- **Q19-F 演示壳经引擎 API 渲染吗。** (a) 是：19h 把引擎库也带进无 Qt 构建和 iPad（它剩下的 Qt 只是建 Qt 应用对象和设组织名，GPU 特效经 `installGraphics` 钩子装），演示壳经 `RenderJob` 的 `Output::buffers` 拿像素，顺带在 iPad 上走一遍那套 C ABI；(b) 否：壳在 `demo_core` 里直接用 `buildSceneFx` 加 `TRenderer`，引擎库留到第 20 步。倾向 (a)，工作量约多 1 天。
- **Q19-G 迁移表的编号。** 表上"19"（脚本）和"19b"（stdfx）两行并成第 19 步，子步记作上面的 19a 到 19h（避免与旧的"19b"混淆）。倾向是。
- **其余按惯例定、不另问的**：值类型的替身放在 stdfx 自己的私有头里，在 Qt 构建里对照 Qt 测；`stdfx.cpp` 没用的 Qt 包含直接删；新测试程序照例同步 Sanitizers 目标和 `NT_TARGETS`（只在无 Qt 构建里编的除外，照第 18d 步）；特效渲染的比对照第 18f 步的脚本做。
- **估计**：19a、19b 约 2 天；19c 约 1 天；19d 约 2 天（替身的语义最费事）；19e 约 1 到 2 天；19f 约 1 天；19g 约 1 天；19h 约 2 天（含 Q19-F 的引擎）。合计约 10 到 12 个工作日。

### 9.15 第 20 步（收口：核心库不链接 Qt）的盘点与拆分（2026-12-12；只盘点，没有代码）

数字在 b0ba56c60 的 x86_64 macOS 构建上量：库的依赖用 `otool`、`nm` 看，"谁在用"按链接符号精确数（1576 个目标文件，不含测试）。

**核心库现在还带多少 Qt。**

| 库 | CMake 链接的 Qt | 实际用到的 Qt 符号 | 只在带 Qt 的构建里编的文件 |
|---|---|---|---|
| stdfx、tnzext、tnzcanvas、tnzskia | 无 | 0 | stdfx 的两个 OpenCV 特效（不是 Qt 的原因） |
| sound、colorfx | Core；Core、Gui | 0，只剩链接行 | 无 |
| image | Core、Gui、Network、Widgets，外加 GLUT 和 OpenGL | 7 个 Core | `pli_io_qt`、`tiio_psd_qt`、`tiio_tzm`，Windows 的 avi |
| tnzcore | Core、Gui、Network | 122 个 Core，89 个 Gui | 18 个 `*_qt.cpp` 和 `tfunctorinvoker.cpp` |
| tnzbase | Core、Gui | 17 个 Core，3 个 Gui | 5 个 `*_qt.cpp` 和扫描仪 |
| toonzlib | Core、Gui、Multimedia、Widgets | 96、5、35、3 | 7 个 `*_qt.cpp` |
| 引擎 | Core、Gui、Widgets | 12、1、1 | 无，`ntengine.cpp` 里有一段 |

image 的 GLUT、OpenGL 是 CMake 里的旧链接行；引擎经它间接带上。判据"核心不链接桌面 GL"在带 Qt 的构建里因此还没满足（无 Qt 构建已满足）。

**`*_qt.cpp` 里的接口成员。**
- 除了下面说的内建钩子，**核心自己不用它们**：用的是 173 个界面和桌面的目标文件（toonz 87、tnztools 38、toonzqt 29、ffmpegio 9、tfarm 4、tnzstdfxgl 2，tcomposer、tcleanupper、tconverter、toonzscript 各 1）。没有一个是虚函数。
- 约 15 个在本机构建里没有调用者，可以直接删：`TImageReader`、`TImageWriter`、`TLevelReader`、`TLevelWriter`、`TSoundTrackReader`、`TSoundTrackWriter` 的 `define(QString…)`，`TImageReader::getSupportedFormats(QStringList &)`，`ParsedPli::getCreator`、`setCreator`，`TColorUtils::buildColorChipPalette(QList…)`，`TSystem::getUniqueFile(QString)`，`TFileStatus::getLastAccessTime()` 等。删之前再查测试和 Windows 专用的代码。（原来还列了 `TFrameId(int, QString, …)`，是错的：构造函数有两个链接符号，统计时只看了没人引用的那个；tnztools 有 4 处在用，20b 编译时发现，没有删。）
- 试链接：把这些目标文件（连同 `TFunctorInvoker` 和 moc，共 36 个）单独链成一个动态库，放在**无 Qt 构建**的 tnzcore、tnzbase、image、toonzlib 之上，macOS 上一次链成（只另外要 libmypaint）。也就是说它们只用核心已经导出的东西，不必为搬家另开接口。

**Windows 上定义在别的库里的成员（第 11 节记的风险）。** 用 clang 以 MSVC 为目标编了一个最小的例子，只看目标文件里的符号，**没有链接，也没有用 MSVC 试**：
- 整个类是 `dllimport` 时，`inline` 的成员在 `/Od` 和 `/O2` 下仍然会向 DLL 要符号；核心不带 Qt 就导不出这些符号，所以**第 6 节和 Q2 说的内联适配在 Windows 上链接不上**。`__forceinline` 和模板成员在 clang 下可以，但 MSVC 的 `/Ob0`（调试构建）不保证强制内联。
- 在另一个库里定义这些成员：clang 给警告（`dllexport` 与原来的 `dllimport` 不一致），目标文件里有定义、有导出指令，名字正是调用者要的。按这个结果，第 11 节写的"搬走就链接不上"可能过于悲观。MSVC 预计是警告 C4273，要在 Windows CI 上证实。

**核心自己用的内建钩子**（`#ifdef QT_CORE_LIB`、`QT_GUI_LIB`、`QT_MULTIMEDIA_LIB`，这几个宏是全局定义的）。
- 已经有安装函数的，改成由程序安装即可：设置存储（QSettings）、写进数据的翻译、打开文档、标准目录、文字服务、拖动播放、声音设备格式、缺省字体、主线程派发器。
- 还没有安装函数的：

| 钩子 | 带 Qt 与不带 Qt 的差别 |
|---|---|
| `renumberFidsWithQt` | macOS、Linux 上没有，差分测试已证明，Qt 版可以删；Windows 上没有测过（那里不编测试），20b 在 Windows 上保留 Qt 版 |
| 撤销历史的缺省文字（`tr`） | 只差翻译 |
| 历史记录的日期 | 月份名：系统语言与英文 |
| 图层名、Shift-JIS 解码 | macOS 相同；Linux 因 ICU 不同（已知问题 85） |
| 帧字母的顺序（Q9） | macOS 相同；Linux 是 ICU 与 `wcscoll`，Q9 定了第 20 步要量 |
| 关卡格式的正则 | 内建和常见的写法相同；用户写了 PCRE 才有的语法时不同 |
| 移到回收站 | 只有 Linux 走 Qt |

- 有没有哪个钩子在 `main()` 之前（静态初始化里）就被用到：20a 查了，只有一个，没有影响（8.105 节）。

**线程池和派发器。** 线程池本身早已是标准库。`TThread::QtRunnable` 的 7 个子类都在界面里（`tnzcamera.h`、样片查看器、图标生成、样式管理器、文件浏览器、矢量化样片、批处理），`TFunctorInvoker` 只有 tnzstdfxgl、tnztools、toonzqt 用，Qt 的派发器由 `TThread::init()` 装。三样都可以整体搬走，核心不用改逻辑。

**引擎建的应用对象（Q11-D 说好第 20 步去掉）。** `ensureQtApplication()` 做三件事：没有 `QApplication` 时建一个，建 ShaderFx 要找的 `mainScope` 子对象，设 Qt 的组织名和应用名（QSettings 的位置跟着它）。tcomposer、tcleanup、tconverter 和应用都自己先建了应用对象，只有引擎的测试程序靠引擎建。

**Windows。** `tsystem_qt.cpp`（887 行）在 Windows 上是**整个**文件系统和进程信息的实现（文件状态、目录列表、复制、改名、主机名、临时目录），核心直接调用它；`tsound_nt.cpp` 只用 `QString`，扫描仪的 WIA 用 `QImage`，avi 用 `tr()`。所以 Windows 的 tnzcore 不改写这一块就离不开 Qt。

**扫描仪。** 只有应用用（5 个目标文件）。`TScannerParameters` 是场景设置的一部分，要留在核心；其余 6 个文件里，拦住无 Qt 的只是名字用了 `QString`。

**可以顺手做的。** `tiio_tzm.cpp` 现在已经能不带 Qt 编过（第 17h 步把 `TMetaImage` 的 `QString` 去掉了），`image/CMakeLists.txt` 里排除它的注释和 `tiio.cpp` 的 `#ifdef` 已过时。

**提议的拆分**（每个子步单独可合并，桌面输出不变）：

| 子步 | 内容 | 验收 |
|---|---|---|
| 20a | 只加测试和测量：帧字母在 Linux 上的差分测试（Q9 要的）；查 `main()` 之前有没有用到钩子；各程序装了哪些钩子的清单测试 | 改前的代码上全过；差别写进报告 |
| 20b | 清理：没有调用者的成员、`renumberFidsWithQt` 删掉；tzm 进无 Qt 构建；sound、colorfx、image 去掉没用的 Qt、GLUT、OpenGL 链接 | 全部测试；A/B；tzm 的读写在无 Qt 构建里通过 |
| 20c | 新的适配库（Q20-A）：先只搬 `tfilepath_qt.cpp` 一个文件，再搬其余（原来要先推上去看 Windows CI，2026-12-12 取消） | macOS、Linux 全部测试 |
| 20d | 其余接口成员、`QtRunnable`、`TFunctorInvoker`、`TFont` 搬进适配库；`saveBrushAs` 搬进 toonzqt | 同上；翻译文件逐字节不变 |
| 20e | 内建钩子改成由适配库一次装好，每个程序的 `main` 开头调一次；核心里的 `QT_*_LIB` 分支删掉 | 20a 的清单；设置文件逐字节不变；A/B；命令行测试 |
| 20f | 扫描仪（Q20-D）、引擎的应用对象（Q20-E） | 引擎、命令行测试；扫描对话框人工看一眼 |
| 20g | 一份源文件列表：`_NOQT_SOURCES` 删掉，`ios_core.sh` 改读 `SOURCES`；默认构建里也检查核心库不链接 Qt、不链接桌面 GL | 两种构建的核心目标文件来自同一列表；检查进 CI |
| 20h | 收口：第 4 节的判据逐条验证；iPad 模拟器全部核心单测；写 Phase 2 还剩什么 | 判据表 |

**提议请主会话定的问题**（标了"所有者"的要转）：
- **Q20-A 带 Qt 类型的成员搬到哪。** (a) 头文件里的内联适配（第 6 节、Q2 原来的写法）：上面的试验说明 Windows 上不行；(b) 一个新的桌面库，在 toonzlib 之上，装这些成员的定义和有状态的东西（派发器、QSettings、文字服务等）：调用点一处不改，macOS 上试链接通过，Windows 要靠 20c 证实；(c) 改成普通函数：最干净，但 173 个目标文件的源码要改。倾向 (b)，名字暂叫 `tnzqt`；Windows 不行时，只在 Windows 上把这些文件留在 tnzcore 里（与 Q20-B 一致）。
- **Q20-B Windows 的 tnzcore。**（平台范围，所有者）(a) Windows 上允许 tnzcore 继续链接 Qt，判据只管 macOS、Linux、iPad；(b) 用 Win32 重写 `tsystem_qt.cpp` 的 Windows 部分：本机没有 Windows，CI 也不在 Windows 上跑测试，等于盲写文件操作。倾向 (a)。**不用定了：所有者 2026-12-12 把 Windows 放到目标平台之外，见第 10 节。**
- **Q20-C 没有安装函数的钩子。** (a) 有差别的全部做成可安装的服务，桌面照旧用 Qt，输出不变；(b) 直接改用核心自己的版本：少几个接口，但 Linux 的排序和解码、历史日期的语言、用户写的 PCRE 正则会变（所有者）。倾向 (a)；`renumberFidsWithQt` 已证明相同，直接删。
- **Q20-D 扫描仪。** (a) 搬进单独的桌面库，`TScannerParameters` 留在核心；(b) 留在 tnzbase，名字改成标准字符串，iPad 上不编。扫描仪的去留所有者还没定，倾向 (a)：以后要删就是删一个库。
- **Q20-E 引擎的应用对象。** (a) 去掉，由程序负责，头文件里写明；渲染用途下没有应用对象时返回明确的错误；组织名由适配库设；(b) 留着。倾向 (a)。
- **Q20-F OpenCV 的两个特效。** 合成一份列表后用 CMake 选项控制，找不到 OpenCV 或 iPad 上关掉（Q19-D 不变）。倾向是。
- **Q20-G 无 Qt 的 CI job "阻塞"。**（所有者）这要给分支加保护并改走 PR，是仓库设置；单人项目也可以维持"推送前看 CI"。倾向维持，把判据改写成"job 在且必须绿"。
- **Q20-H 应用的打开、保存、渲染经引擎 API，放在哪一步。** 第 4 节判据第 4 条要求它，三个命令行程序已经做到，但**应用里没有一处用 `nt::`，迁移表里也没有哪一行写着要做**。(a) 加一步 20.1，先单独盘点；(b) 并进第 21 步；(c) 改判据，移到 Phase 3（范围变化，所有者）。倾向 (a)。难点是引擎的 `Scene` 自己读文件、自己拥有场景，而应用的场景在内存里、正被编辑，API 要先能接管一个已有的场景；这一点是看接口得出的，没有试做。

**其余按惯例定、不另问的**：每个子步都跑 Linux 虚拟机；测试程序照例同步 Sanitizers 目标和 `NT_TARGETS`；翻译仍算在原来的 .ts 里（照 Q19-A），.ts 逐字节不变。

**第 20 步之后，Phase 2 还差什么。**（2026-12-13 起以 9.17 节末尾的表为准。）

| 项 | 现状 | 放在 |
|---|---|---|
| 判据 4：应用的打开、保存、渲染经引擎 API | 没做，没有步号：`iocommand.cpp`（3624 行）直接 `scene->load`、`save`，`rendercommand.cpp` 直接建 `MovieRenderer` | Q20-H |
| 第 21 步：编辑命令进库（cell、column、level 的基本编辑，Q7） | 没做。主要在 `cellselection.cpp` 4006 行、`columncommand.cpp` 1933、`xsheetcmd.cpp` 2353、`filmstripcommand.cpp` 2504；只搬 iPad MVP 要的，要单独盘点 | 21 |
| 第 21 步：插件宿主的渲染适配器进核心 | 没做。`toonzqt/pluginhost.cpp` 1554 行，渲染和参数界面（`QLabel`、`QFormLayout`）混在一个文件里，要先拆 | 21 |
| 分叉与改名、布局第 8、9 步（清理遗留，核心搬进 `core/`） | 等第 20 步的库边界；时机归所有者 | 20 之后 |
| 命令行计划的 C9、C10 | 第 20 步之后可以做，不在 Phase 2 判据里 | 另排 |
| 所有者的待定事项 | 农场、扫描仪、Canon、stopmotion 的去留，设置的后续（Q4），iPad 的文字（Q5）、OpenCV 特效（Q19-D） | 所有者 |

留给 Phase 3、不算欠账的：ShaderFx 和其余 GLSL 特效、交互画布、Qt6。

**估计**：20a 约 1 天，20b 约 1 天，20c 约 1 天加一次 Windows CI 的来回，20d 约 2 天，20e 约 2 天，20f 约 1 到 2 天，20g 约 1 天，20h 约 1 天，合计约 10 到 12 个工作日。Q20-H 选 (a) 时另算，先盘点再估。

### 9.16 第 20.1 步（应用的打开、保存、渲染经引擎 API）的盘点（2026-12-12；只盘点，没有代码）

**现在的样子。** 应用里没有一处用 `nt::`。

| 入口 | 应用里的代码 | 引擎现有的 | 差什么 |
|---|---|---|---|
| 打开 | `IoCmd::loadScene()`，约 290 行：询问、换项目、清缓存、`scene->load()`、导入资源、出错后的提示、刷新界面 | `Engine::openScene()` | 真正读文件的只有一行；其余是界面的事。应用还能打开 xdts、sxf（解析在界面一侧，用 Qt 的 JSON），能把别的项目的场景导入当前项目 |
| 保存 | `IoCmd::saveScene()`，约 180 行，真正写文件的也是一行 | `Scene::save(路径)` | 应用还要：只存一个子表、自动保存时不做缩略图、分清系统错误和其它错误（提示不同） |
| 渲染 | `RenderCommand`（911 行）：普通、快速、多层渲染 | `RenderJob` | 见下面"渲染的差别" |

应用里另外还有约 15 处临时读一个场景：看信息、做缩略图、导出片段、批处理、版本控制；两处批量改写场景（预乘选项、导出场景）。各种预览（`Previewer`、`PreviewFxManager`、样本窗）直接用渲染器，是交互画面的一部分。

**两个结构上的障碍。**
1. **场景是谁的。** 引擎的 `Scene` 自己读文件、自己拥有场景。应用的场景归 `TSceneHandleCore`，一直在被编辑，换场景 3 秒后才删。API 要先能接管一个已有的场景。
2. **引擎的初始化。** `Engine::create()` 做一整套初始化（项目、图像格式、特效、线程池），每个进程只能做一次；应用的 `main()` 自己也做同一套，中间穿插启动画面、翻译、插件。要有一种"初始化已经做过"的用法。

**渲染的差别。** `RenderJob` 是照 tcomposer 搬的，应用的算法与它不完全一样。**直接换过去，下面前两条会改变应用的输出：**

| 项 | 应用 | `RenderJob`（tcomposer） |
|---|---|---|
| 时间拉伸下取哪些帧 | 范围是场景的帧，拉伸后取整向上 | 范围当作拉伸以后的帧，取整向下 |
| 立体渲染的右眼 | 比左眼晚半帧 | 与左眼同一帧 |
| 背景色 | 不支持透明的视频格式，渲染时把背景改成不透明，完成后改回 | 不改 |
| 预计算 | 看偏好设置 | 总是开 |
| 渲染时的内存缓存（`TPassiveCacheManager`） | 不动 | 关掉，而且不再打开 |
| 组图的进度 | 有进度条 | 没有回报 |

第一条是用两边代码里的公式算出来的，没有实际渲染对照：没有时间拉伸时，范围 40 帧以内、步长 1 到 5 的全部组合都相同。有拉伸时，例如 25 拉到 50、渲染第 11 到 20 帧，应用取源帧 10.0 到 19.5，tcomposer 取 5.0 到 14.5；100 拉到 30、第 1 到 11 帧，应用出 4 帧，tcomposer 出 3 帧。批处理和农场用 tcomposer，所以同一个场景在应用里直接渲染和放进批处理渲染，今天就可能不一样（已知问题 104）。

**提议的拆分**（每个子步可以单独合并，应用的输出不变）：

| 子步 | 内容 | 验收 | 估计 |
|---|---|---|---|
| 20.1a | 只加测试：把应用算帧的部分提成不带界面的函数，钉住它取的帧；用参考场景按应用的做法渲染一遍，存下对照 | 应用行为不变 | 1 天 |
| 20.1b | 引擎：已初始化的程序可以直接用；接管一个已有的场景（不拥有它）；`save` 补子表、缩略图、错误种类 | 新单测；命令行工具逐字节不变 | 2 天 |
| 20.1c | `RenderJob` 补上面表里的差别（由调用者选），应用的三种渲染改用它 | 与 20.1a 的对照逐字节相同；**所有者在应用里试**：渲染、取消、渲染时继续编辑 | 2 到 3 天 |
| 20.1d | 应用的打开、保存改用它 | 存出的文件规范形式相同；**所有者在应用里试**：打开、保存、另存、自动保存、子表、换项目 | 1 到 2 天 |

合计约 6 到 8 个工作日。风险最大的是 20.1c：应用没有自动测试，渲染时界面还在响应，只能靠人工。

**要定的问题**：
- **Q20.1-A 应用怎么得到引擎。** (a) 加一种"初始化已由程序做好"的用法，应用的 `main()` 不动；(b) 应用的 `main()` 改由 `Engine::create()` 初始化。倾向 (a)：(b) 要改启动顺序，没有自动测试能看住。
- **Q20.1-B 场景归谁。** (a) 引擎借用应用的场景，只在打开、保存、渲染时包一层；(b) 引擎拥有场景，应用拿指针。倾向 (a)：应用里直接拿 `ToonzScene *` 的地方太多，(b) 等于提前做 Phase 3。接管的接口放在单独的头里，不进给别的程序用的公共头。
- **Q20.1-C 应用与 tcomposer 取帧不同怎么办。** (a) 两边各保持现在的输出，`RenderJob` 多一个选项；(b) 统一成应用的算法，tcomposer 在有时间拉伸时的输出会变（**输出变化，归所有者**）。倾向这一步先 (a)；要不要统一另问所有者，因为今天的不一致本身像是缺陷。
- **Q20.1-D 范围。** 只算上面表里的三个入口，还是连那 15 处临时读场景和各种预览一起。倾向只算三个入口；预览随 Phase 3 的 viewer，临时读场景的以后顺手换。
- **Q20.1-E 组图的进度条。** (a) 引擎加一个进度回报，界面不变；(b) 去掉这个进度条（**界面变化，归所有者**）。倾向 (a)。

### 9.17 第 21 步（编辑命令进库、插件宿主进核心）和 Phase 2 收尾的盘点（2026-12-13；只盘点，没有代码）

行数是按函数粗量的，包含注释。

**现在的样子。** 编辑 xsheet 的算法大多早就在 toonzlib（`TXsheet` 的插入、删除、重排等，`test_xsheet_ops.cpp` 有测试）。留在应用里的是外面一层：取当前的表、记撤销、处理选区和剪贴板、弹提示、刷新界面。这一层没有自动测试。

已经有的条件：

- 撤销管理器、`Preferences`、界面文字（`uiText()`）都不带 Qt。
- "当前场景、当前表、当前列"等句柄的核心部分在 toonzlib（第 16 步），不带 Qt，能通知变化。
- 同类命令已有先例在库里：`tstageobjectcmd.cpp`、`fxcommand.cpp`，做法是把句柄作参数传进去。

挡路的四样：

| 障碍 | 在哪 | 说明 |
|---|---|---|
| 剪贴板的数据类 | `TCellData`（226 行）、`StageObjectsData`（1229 行）、`DrawingData`（460 行） | 都派生自 `QMimeData`，而撤销也用它们存旧内容，所以不只是复制粘贴的事 |
| `TApp::instance()` | 六个命令文件里约 420 处 | 大部分是取当前表、通知变化、标记"改过了"，句柄的核心部分都有 |
| 提示和询问 | 错误、警告，以及"会破坏表达式引用，继续吗"（`expressionreferencemanager.cpp`，1036 行，连着函数编辑器） | 命令里直接弹窗 |
| 新建一张画的逻辑 | `TTool::touchImage()`（约 300 行）和 `ToolUtils::TToolUndo`，在 tnztools | "新建空白画""复制画"靠它，画笔落在空格子上也靠它；它读当前工具，还临时改偏好 |

**提议的 iPad MVP 范围（Q21-A，归所有者）。** 依据是 Phase 4 的"画、播、xsheet 基本编辑、导入导出"：在触屏的时间轴上做完一段逐帧动画，不缺哪一步。

| 类 | 要搬的 | 为什么 MVP 少不了 | 现在在哪 |
|---|---|---|---|
| 格子 | 复制、剪切、粘贴、删除、插入空格 | 最基本的编辑 | `cellselection.cpp`，约 760 行 |
| 格子 | 增减一格停留；一拍一、一拍二、一拍三 | 定节奏 | `cellselectioncommand.cpp`，约 500 行 |
| 格子 | 拖动选区换位置；拖柄拉长、缩短 | 触屏上的主要手势，比菜单用得多 | `xshcellmover.cpp`、`xsheetdragtool.cpp`，约 850 行 |
| 画 | 新建空白画、复制一张画、在空格子上落笔时自动建画 | 逐帧作画每一张都要 | `cellselection.cpp` 约 500 行，`tool.cpp` 约 300 行 |
| 列 | 插入、删除、复制、剪切、粘贴、换位置 | 分层 | `columncommand.cpp` 约 580 行，拖动约 70 行 |
| 列 | 显示、锁定的开关 | 画的时候要隐藏、锁住别的层 | `columncommand.cpp`；改名已在库里 |
| 关卡 | 新建关卡（矢量、Smart Raster、栅格） | 没有它就没有东西可画 | `levelcreatepopup.cpp` 里约 340 行，和对话框写在一起 |
| 关卡 | 加帧、删帧、复制帧；从场景里清掉不用的关卡 | 管理画 | `filmstripcommand.cpp` 约 340 行，`levelcommand.cpp` 约 210 行 |

加上三个数据类，一共约 6000 行；计划原来说的"全部"是约 25000 行。

不搬、留给 Phase 3 的：

- 关键帧的编辑、曲线；子表（合并、展开、克隆）；中间画。
- 只贴数字、改帧号、自动输入帧号、标签、批注、打印摄影表。
- 把选中的笔画或图像贴进格子（属于画图工具）；矢量列的转换；还原到清理后的版本。

三处要所有者知道的边界：

- **便宜的可以顺带**：倒放、来回（swing）、每隔几格、覆盖粘贴、填满空格。每条只有几十行，算法已在库里，全带上约多 1 天。倾向这一步不带，范围写得越窄越好验收。
- **导入没有算进来**：MVP 要"导入导出"，而应用里导入一个文件的代码（`IoCmd::loadResources`）连着进度条、复制到项目的询问、文件夹展开。核心部分（读关卡、放进格子）已在库里。倾向留到 Phase 4，按 iPad 的文件选择方式做。
- **画笔本身不在这一步**：工具（tnztools）还带 Qt 和 OpenGL，去掉是 Phase 3 的事。所以第 21 步之后 iPad 上能编辑 xsheet，还不能画。

**插件宿主的现状。** 第三方插件是动态库，接口是纯 C，不带 Qt。宿主在 toonzqt：`pluginhost.cpp` 1554 行，连同接口实现和头文件共约 4500 行。

- 真正用 Qt 控件的只有三处：特效菜单的条目、参数页面（`ParamView`、`UIPage` 在加载插件时就带上了建控件的代码）、"关于"页。渲染一侧只有几处 `QString`、`QList`、找文件的 `QDir`，以及一个加载线程（`QThread`）。
- 插件表 `plugin_dict_` 定义在菜单的文件里（`addfxcontextmenu.cpp`），菜单析构时清空它。
- tcomposer 的源码只为它包含 toonzqt 的头文件；宿主搬走后，应当不必再链接整个界面库（没有试）。
- 没有自动测试。仓库里有三个示例插件（`plugins/blur`、`geom`、`multiplugin`），单独编译，可以拿来当测试对象。
- iPad 上不允许装载第三方的动态库，所以宿主进核心对 iPad 的好处只是"含插件的场景有同一套适配器"，真正得益的是 tcomposer。

**读代码时看到的毛病**（都没有在程序里试过；登记为已知问题 111 到 113，没有修）：

- 111：第 1 列是声音列时，用拖柄缩短别的列再撤销，应当会发现格子回来是空的（撤销里列号算错）。
- 112：删除、剪切格子的撤销对象泄漏（选区和格子数据）。
- 113：插件初始化报告失败时没有中止加载，接着使用刚释放的内存。

另外，列的显示、锁定开关在桌面上一直不能撤销。照搬，不改。

**提议的拆分。**

| 子步 | 内容 | 验收 | 估计 |
|---|---|---|---|
| 21a | 先钉住现状：用 8.115、8.116 节那套驱动让**旧的应用**在沙箱里逐条执行上表的菜单命令、撤销、重做，每步存下场景。拖动和新建关卡没有菜单命令可用，照 20.1a 把旧代码抄进测试当参照。三个数据类拆成"不带 Qt 的内容"（toonzlib）和"剪贴板外壳"（界面） | 两个版本的应用，每步场景相同 | 3 到 4 天 |
| 21b | 格子：复制、剪切、粘贴、删除、插入、停留、一拍几 | 与 21a 的记录相同；新单测在三个平台的两种构建和 iPad 模拟器里过 | 3 天 |
| 21c | 列：插入、删除、复制、剪切、粘贴、换位置、开关 | 同上 | 2 到 3 天 |
| 21d | 画和关卡：`touchImage()` 里建画的部分、空白画、复制画、新建关卡、加减帧、清掉不用的关卡 | 同上；加上画笔落在空格子上的几种偏好组合 | 3 到 4 天 |
| 21e | 拖动：移动选区、拉长缩短。鼠标处理留在界面，计算和撤销进库 | 与抄下的旧代码逐步比较，含随机的拖动序列 | 2 到 3 天 |
| 21f | 插件宿主：加载、插件表、渲染适配器进核心；菜单和参数页面留在 toonzqt；tcomposer 不再链接 toonzqt | 先用三个示例插件钉住旧宿主渲出的画面和建出的参数，再搬；画面逐字节相同 | 3 天 |
| 21g | 收口：所有者试用的应用、验收清单、文档；演示壳的 Scene 页加几个编辑按钮（加一格、复制列、删除、撤销） | 所有者在应用和模拟器里试 | 1 到 2 天 |

合计约 17 到 22 个工作日。桌面输出和操作都不变。21f 与别的子步没有关系，可以先做、后做或不做。风险最大的是 21d：`touchImage()` 每个画图工具都用。

**要定的问题**：

- **Q21-A MVP 的范围（归所有者）。** 上面两张清单。倾向照表，不顺带便宜的，不含导入。
- **Q21-B 命令放在哪。** (a) toonzlib，照 `TStageObjectCmd` 的写法；(b) 新库；(c) 直接写成引擎的公共接口。倾向 (a)：先例和依赖都在那里。
- **Q21-C 命令怎样知道"当前的表"。** (a) 传一个小结构，里面是几个句柄的指针，撤销对象也拿着它；(b) 核心里设一个全局的"当前应用"。倾向 (a)：一个进程里可以有两个场景，测试也好写。撤销时用的仍是"那一刻的当前表"，与现在一样。
- **Q21-D 剪贴板。** (a) 命令只收、只给数据，剪贴板归外壳；(b) 核心里加剪贴板服务。倾向 (a)：iPad 的剪贴板本来就另有一套。
- **Q21-E 提示和询问。** (a) 命令返回"做了、没做、为什么"和已翻译的文字，外壳决定怎么显示；"会破坏表达式引用"做成外壳可装的检查，没装就直接做，等于桌面关掉这项偏好；(b) 把表达式检查也搬进核心。倾向 (a)。
- **Q21-F 建画的逻辑。** (a) 从 `TTool::touchImage()` 抽出，工具改为调用它；(b) 抄一份，工具不动。倾向 (a)，(b) 会留下两份以后各走各的。
- **Q21-G 插件宿主。** 放哪：(a) 单独的小库；(b) toonzlib。加载线程：(a) 照旧在后台线程装载、在主线程设置；(b) 都在主线程。倾向都取 (a)：插件的初始化函数今天就在后台线程里跑，不给第三方代码换环境。给插件作者用的三个头留在原处。
- **Q21-H 引擎 API 要不要现在就给编辑接口。** 倾向不要：命令行计划的 C7 和 Phase 4 的 C 接口才有用户，到那时按用法定。
- **Q21-I 三个毛病。** 112 不改变输出，搬的时候顺手修。111 和 113 倾向在搬之前各用一个单独的提交修：111 会丢内容，113 是内存错误。111 的修法会改变撤销的结果，请定夺。

---

**Phase 2 收尾还剩什么**（取代 9.15 节末尾的表；2026-12-13 合并之后的状态和等所有者定的清单在 8.125 节）：

| 项 | 现状 | 谁定 | 估计 |
|---|---|---|---|
| 第 21 步 | 做完（2026-12-13，8.117 到 8.124 节），留给用户群试用；MVP 的范围（Q21-A）所有者可改 | 范围归所有者，做法归主会话 | |
| 判据 2：无 Qt 的 CI 作业必须绿 | 满足：`8fc398157` 的 CI 全绿（8.125 节） | | |
| 第 20、20.1、21 步合进 `nexttoonz/phase0` | 做完（2026-12-13，`03aa917bb`） | | |
| 人工验收 | 8.6 节的清单 49 条，加 8.124 节的表和另外几节"可以试的"（8.125 节列全了）；文档里没有做过的记录 | 留给用户群试用；界面交互由主会话并排对照（8.126 节） | |
| 发布说明 | 草稿 `nexttoonz_phase2_release_note.md`，随步更新 | 所有者认可 | |
| 布局第 4a 到 7 步 | **还没做**，本来排在第 8 步之后的间隙里。第 8、9 步要在它们之后：`core/` 在仓库根下，得先有根的 CMake 入口 | 主会话（Q4、Q5 除外） | 约 5 到 6 天 |
| 布局第 8 步：清理遗留 | 清单 2026-11-19 已同意，在分叉时删。**其中一项做不到**：`include/toonz4.6` 仍有 10 个源文件在用（tnzcore、tnztools、toonzlib），只能改成搬到用它的库旁边。`appveyor.yml` 另有四个 workflow 和 README 的徽标引用 | 主会话 | 0.5 到 1 天 |
| 布局第 9 步：核心库搬进 `core/` | 纯搬，公共头分到各库，加一个包含路径的检查 | 形状（布局 Q4）、时机（布局 Q5）归所有者，还没定 | 3 到 5 天 |
| 分叉（D9） | 计划写明 Phase 2 起不再承诺能与上游合并。最后一次合并 2026-12-24 做了，合到上游 `0a794c66a`（70 个提交，8.127 节），在本地分支上，等合进 `nexttoonz/phase0`。以后只挑修复；Phase 3 开头还要合并上游的 Qt6（#6919） | 所有者（之后的做法）；合并已做 | 合进去以后无 |
| 改名为 NextToonz | 做完（2026-12-25，8.128 节），在本地分支 `wip/rename` 上，没合并 | 主会话拍板，问 3、问 8 所有者可改 | |
| 所有者的旧待定 | 农场、扫描仪、Canon、stopmotion 的去留；设置的后续（Q4）；iPad 的文字（Q5）、OpenCV 特效（Q19-D 暂定）；已知问题 104、105、107、110 | 所有者 | 都不挡 Phase 2 |

不在 Phase 2 判据里、另排的：命令行计划的 C7（等第 21 步）、C9、C10（现在就能做）。脚本引擎已定留到 Phase 3（Q3）。Windows 照旧停用（已知问题 103）。

**改名是什么。** 不算翻译，`toonz/` 下有 96 个文件提到 OpenToonz；翻译文件里另有 518 处。分四层，可以分开做：

| 层 | 内容 | 风险 |
|---|---|---|
| 1 看得见的名字 | 窗口标题、关于、启动画面、图标、安装包 | 小；翻译里的文字要跟着改 |
| 2 程序和包的身份 | `OpenToonz.app`、bundle id `io.github.opentoonz.OpenToonz`、CMake 的工程名 | macOS 当成另一个应用，摄像头、麦克风要重新授权 |
| 3 用户数据的位置 | `/Applications/OpenToonz/OpenToonz_stuff`、`~/.config/OpenToonz`、`~/Library/Caches/OpenToonz`、`SystemVar.ini` | 最大：已有的设置、库、项目要带过来；好处是从此不与上游的 OpenToonz 共用一份设置 |
| 4 格式和命令行 | `.tnz` 等文件、`TOONZROOT` 等变量名、tcomposer 等三个程序名 | 倾向不改，改了会坏掉旧场景和农场脚本 |

**提议的收尾顺序**：第 21 步 → 合并、推送、看 CI → 并排对照（原为所有者验收，2026-12-14 改） → 最后一次合并上游（2026-12-24 做了，8.127 节） → 布局第 4a 到 9 步 → 改名。理由：第 21 步还要往核心加文件，放在搬家之前；上游的合并放在搬家之前，冲突最少；改名最后，不与搬家混在一起。改名也可以不等，第 1 层任何时候都能做。

**归所有者的问题**：

1. 第 21 步的 MVP 范围（Q21-A）。
2. 布局 Q4（源码按 `core/`、`ui/`、`apps/` 分层）和 Q5（核心在 Phase 2 收口时搬）。倾向都照原稿的 (a)。
3. 分叉之后怎样对待上游。倾向：搬家之前最后合并一次（2026-12-24 做了，8.127 节），之后只挑需要的修复，Phase 3 开头合并 Qt6 那一支。
4. 改名的时机和范围。倾向收尾时做第 1 到 3 层，第 4 层不动；第 3 层首次启动时把旧的设置复制一份，不动原来的。
5. 上表里的旧待定事项，不急。

## 10. 需要所有者决定的问题

**所有者的决定（2026-11-18）：Q1 到 Q8 都按本节写的倾向执行，Q4、Q5 标为要跟进。** 所有者的原话是逐条的"可以"，Q4 加了"但 mark 一下需要 followup"，Q5 同上。即：

- Q1 取 (b)：每迁移一个库就把它 viewer 一侧的 GL 入口移到界面一侧的新库 `tnzglview`，无 Qt 构建同时不带桌面 GL，Phase 2 结束时核心单测在 iPad 模拟器里通过。迁移表为此加了第 8 步（tnzcore 与 colorfx 的 GL），第 12、17 步各加了 tnzext、toonzlib 的那一部分；离线的 GL 退路改成 `tnzglview` 注册的栅格化后端（第 5 节）。
- Q2 取两个 (a)：Qt 便利重载做成由 `NEXTTOONZ_QT_INTEROP` 打开的内联适配；核心只产生源文本加上下文，界面翻译，现有 .ts 不变。
- Q3 取 (a)：QtScript 绑定移出 toonzlib 成单独的可选库，不换引擎；换不换、换成什么到 Phase 3 合并 Qt6 时再定。
- Q4 取 (a)，**要跟进**：注入的键值存储，桌面实现仍用 QSettings、文件不变。跟进的是两件事：要不要在 (a) 之后继续收缩到 (c)（`Preferences` 整个搬到 toonzqt，核心只收显式传入的值）；iPad 壳把设置存在哪里、用什么格式。第 15 步做完时带着这两个问题回到所有者。
- Q5 取 (a)，**要跟进**：注入的文字与字体服务，桌面实现仍用 Qt，桌面像素不变。跟进的是：iPad 的 CoreText 实现与桌面的 Qt 文字必然画得不一样，同一个场景在两个平台上文字的像素不会一致，要不要、什么时候改成 Skia 文字让各平台一致（会改变桌面的文字像素，要像 Phase 1 那样出对照图）。第 18 步做完时带着这个问题回到所有者。
- Q6 取 (a)：桌面的编解码服务保留外部 ffmpeg 进程；LZO 直接链接。
- Q7 取 (b)：Phase 2 只要求 tcomposer、tconverter、tcleanupper 和应用的打开、保存、渲染入口经引擎 API；编辑命令只搬 iPad MVP 需要的那部分，其余放到 Phase 3。计划里 Phase 2 的工作项和完成判据已经照此修改。
- Q8 取 (a)：无 Qt 构建的 CI job 在下一次推送时加，只在 macOS x86_64 上；Linux 不加。因为 tnzcore 里不带 Qt 的部分第 1 步就能在 iPad 模拟器里跑了，同一个 job 从第 2 步起也跑 `run_ios_noqt.sh`。

**决定（2026-11-18，所有者委托主会话拍板）。** 第 4 步之后又有两件事要定：第 6 节补充里 Q2 落实方式的改动，和新的 Q9。所有者的原话是"我没什么大意见，你拍板吧"，把这类设计层面的取舍交给了主会话。主会话的决定：

- **Q2 的落实方式认可第 4 步的做法**：带 Qt 类型的成员照样在核心头里声明（前置声明 `class QString;` 等），定义放进只在 Qt 构建里编译的 `*_qt.cpp`。理由：调用点不用改；类在每个编译单元里都一样，没有 ODR 问题；不带 Qt 的核心代码调用它们会在编译时失败。第 20 步在 Windows 上的 DLL 导入问题只影响 Windows，留在第 11 节的风险里，到那一步再处理。以后各步遇到同类接口照此做，不再另问。
- **Q9 取 (b)**：macOS 和 iPadOS 用 CoreFoundation（第 4 步已做，顺序不变）；Windows 自己调用 `CompareStringEx`；Linux 用 C 库的排序，不引入 ICU。理由：Apple 平台是首要目标，已与 Qt 一致；Linux 只是 CI 的测试床，不值得为帧字母的顺序多一个依赖。**接受的差异**：核心不再链接 Qt 之后，Linux 上非 ASCII 字母（以及大小写混合时）的帧顺序可能与今天 Qt 经 ICU 给出的顺序不同。做到第 20 步时要用差分测试量出 Linux 上与 Qt/ICU 顺序的差别并记下来，对 golden 或已有测试有影响就报告。帧字母的顺序由 `test_tfilepath.cpp` 的 `TFrameId.LetterOrderIsPinned` 钉住（ASCII 字母、大小写混合、多字母后缀；各平台共同的部分在所有平台上检查，Apple 的完整顺序只在 Apple 上检查）。

以后遇到同类的设计取舍，仍先停下来报告主会话，由主会话决定；涉及外观、产品范围、推送与合并的，仍由所有者本人决定。

**第 6 步的决定（2026-11-18，所有者委托主会话拍板）。** 第 6 步开工前报告了四个设计取舍，主会话都按本稿的建议定了，并加了要求：

1. **拆成 6a、6b、6c**，每个子步单独提交、单独验证：6a 是 `TFileStatus`、文件操作、文件时间和目录列表，换成 `std::filesystem`、`std::chrono`；6b 是 `tenv` 的设置文件；6c 是应用与进程信息。`TFileStatus::getPermissions()` 原来返回 `QFile::Permissions`（模板类型，不能前置声明），改成核心自己的标志类型，三个调用点一起改，Qt 一侧需要时按 Q2 的做法提供转换。
2. **目录列表的顺序按 Q9 的规则**：Apple 上与 Qt 逐一相同，用差分测试证明；Linux 上用 C 库的排序，接受差异。另外要先查一遍 `readDirectory_DirItems` 的调用方，确认没有持久化的输出或场景加载的结果依赖列表的顺序（序列帧的枚举是不是最后进了以 `TFrameId` 为键的 map、关卡扫描、调色板和库目录的浏览），结论写进 6a 的"做成的样子"；有依赖的地方要显式排序，不靠列表的顺序。
3. **`SystemVar.ini` 取 (a)**：把 Q4 的注入式键值存储提前到 6b 引入；桌面实现放在只在 Qt 构建里编译的文件里，文件逐字节不变（用改动前后写出的 ini 对照）；接口就是第 15 步要用的那个，第 15 步直接复用，Q4 的"要跟进"标记不变。
4. **应用与进程信息**按本稿列的四条：可执行文件的路径、环境变量、主机名、临时目录用平台调用，在 Qt 构建里与 Qt 的返回值逐字对照（macOS 上 `applicationDirPath` 在 .app 包里返回 `Contents/MacOS`，`TEnv` 由它推出 stuff 目录，符号链接解析与否也要一致）；`QUuid` 只要格式一致（带花括号的 v4 形式），加一个格式测试；`TSystem::showDocument` 做成注入的服务，桌面用 Qt 实现；`getSystemValue` 原样移到 Qt 一侧。

**6a 开工时的决定（2026-11-18，所有者委托主会话拍板）：`TFileStatus` 的提前退出取 (a)，去掉。** 原来的构造函数在还没有 `QCoreApplication` 时把任何路径都报告成不存在（上游 `4600efb66` 为了避开 QFileInfo 在静态初始化期的崩溃加的）。选项是 (a) 去掉，核心永远报告磁盘上的真实状态；(b) 由 Qt 一侧设一个"应用已存在"的钩子来保留这个行为。理由：那是给 QFileInfo 打的补丁，`std::filesystem` 没有这个问题；(b) 会把 Qt 的补丁带进核心，还要求无 Qt 构建和 iPad 在引擎启动时设钩子，违背去 Qt 的目的。附带要求：把 `QCoreApplication` 存在之前的调用逐个列进 6a 的"做成的样子"，并确认两次 `setWorkingDirectory` 之间有没有代码读到第一次的结果；加一个单元测试，证明没有 `QCoreApplication` 时 `TFileStatus` 对存在和不存在的路径都报告真实状态；验证 golden、多线程对照、tcomposer 初始化 stuff 目录的前后对照（目录内容和 `SystemVar.ini` 逐字节比较）；应用自身的启动路径（便携模式、首次运行、stuff 目录缺失时的创建）列成人工验收清单；这是 Phase 2 第一个会改变运行时行为的改动，风险节加一条，Phase 2 的发布说明到时也要提。

**6a 做完后的决定（2026-11-18，所有者委托主会话拍板）。** 6a 报告了两处与第 6 步决定字面不同的做法，主会话都认可：

1. **用 POSIX 加 CoreFoundation，不用 `std::filesystem`。** 理由：逐字节相同是这一阶段的验收标准，`std::filesystem` 做不到就不用；POSIX 和 CoreFoundation 在 iPadOS 上都可用（`clonefile` 也在），与首要目标一致。第 5 节的那一行已照此改写，后面的步骤按改写后的做。
2. **文件时间的 `QDateTime` 成员留在 Qt 一侧**，按 Q2 的做法；第一个不带 Qt 的调用者出现时再加 `std::chrono` 的版本。

另外：tconverter 在 macOS（和 Windows）上从不能用到能用这一条，Phase 2 的发布说明要单列；已知问题第 29、30 条记下了。

**6b 开工时的决定（2026-11-18，所有者委托主会话拍板）：键值存储的形状。** 6b 要引入的键值存储接口第 15 步直接复用，而 `Preferences` 存的值有 bool、int、double、字符串、颜色、尺寸、map，还有 group 和数组，QSettings 在 INI 里按类型写。主会话的决定：

1. **形状取 (b)**：6b 只定骨架（抽象类、工厂与注入、桌面实现的位置）和字符串的读写；别的类型到第 15 步按 `Preferences` 的实际需要加。约束：键的表示和 group、数组的路径写法现在就定，并且与 QSettings 的约定一一对应（`group/key`；数组是 `name/size` 和从 1 起的 `name/1/key`），因为 `SystemVar.ini` 和 `preferences.ini` 都要逐字节不变；接口给"按类型读写"留出扩展的位置，但不实现，也不留存根。
2. **注入**：核心声明工厂 `TKeyValueStore::open(路径)`；Qt 构建里 tnzcore 的 `*_qt.cpp` 提供 QSettings 的实现作为默认，各程序的 `main` 不改；无 Qt 构建的默认是不读也不写的空实现，iPad 壳以后自己注入。默认实现的切换点只有一处（一个可设置的工厂函数），并有一个单元测试证明注入内存实现之后 `tenv` 的读写走的是它。
3. **范围**：6b 只换 `SystemVar.ini` 的两处；`tenv` 其余的 Qt（当前目录、家目录、标准目录、可执行文件的目录、环境变量、首次运行时复制 stuff）放到 6c，Windows 注册表的 `getSystemValue` 也在 6c；`tenv.cpp` 等 6c 之后再进无 Qt 构建。

验证：Linux 首次运行写出的 `SystemVar.ini` 与改动前逐字节相同；读同一份含逗号、非 ASCII、引号的 ini，新旧取到的值逐字相同。

**6c 开工时的决定（2026-11-18，所有者委托主会话拍板）。** 6c 开工前报告了三个取舍，主会话都按建议定了：

1. **没有 Qt 应用对象时，可执行文件的路径给真实路径**（Q-A 取 (a)），与 6a 同一个思路；有应用对象时与 `applicationFilePath`、`applicationDirPath` 逐字相同。macOS 上 .app 包内、裸可执行文件、经符号链接启动三种形态都要对照（规范化、符号链接解析与否都照 Qt）。由此 tconverter 在 macOS 和 Windows 上的便携检查多看一处（可执行文件旁边的 `portablestuff`），并进发布说明的 tconverter 条目。
2. **首次运行复制 stuff 那段照 Qt 的语义改写**（Q-B 取 (a)）：6a 在 `tsystem.cpp` 里照 Qt 写的那些操作，加上照 Qt 写的 `removeRecursively`，经一个只给核心内部用的头 `tsystem_qtsemantics.h` 暴露（不进 `toonz/sources/include`，头注释写明"照 Qt 5.15 语义，不是公共接口"）；`removeRecursively` 和复制目录树进 6a 那套差分测试（至少嵌套目录、隐藏文件、指向目录的符号链接、只读文件）。
3. **返回 Qt 类型的函数照第 4 步的先例加 std 版本**（Q-C）：`getHostNameW`、`getUserNameW`、`getUniqueFileW`，原来的 Qt 版本留在 `tsystem_qt.cpp` 当包装，调用点不改；`getSystemValue`（Windows 注册表）和 `isDLLBlackListed` 留在 Qt 一侧。`showDocument` 照 6b 做成注入的服务，切换点只有一处，并有测试；Qt 构建默认用 `QDesktopServices`，无 Qt 构建默认返回 false。

顺带的两件事：`setWorkingDirectory` 把当前目录转成 Latin-1 的缺陷原样保留，记为已知问题；Haiku 分支留在 `#ifdef HAIKU` 里继续用 Qt，无 Qt 构建不支持 Haiku。

**第 7 步开工时的决定（2026-11-18，所有者委托主会话拍板）。**

1. **样式的界面文字（Q7-A 取 (a)）**：核心公共头里的 `TTranslatableText`，字段只有三项：上下文、UTF-8 的源文本、是否翻译。新增虚函数 `getDescriptionText`、`getParamNameText`、`getParamRangeText` 返回它；原来的 `getDescription`、`getParamNames`、`getParamRange(int, QStringList &)` 改成非虚的 Qt 包装，调用点不改（Q2 的做法）。要翻译的串写成 `TTranslatableText("类名", QT_TRANSLATE_NOOP("类名", "文本"))`，全树统一这一种写法；不改 lupdate 的参数，lupdate 产出的 .ts 必须逐字节不变。MyPaint 这类运行时的串标为不翻译，与现状一致。
2. **核心存进数据的译文（Q7-B 取 (a)）**：一个窄的翻译服务，照 6b、6c 的做法（可设置的函数指针，唯一切换点，有注入测试）。只给"核心把译文存进数据"的地方用，目前只有 `TPalette` 第一页的名字 "colors"；头注释写明这一限制，免得以后被当成通用的翻译入口。Qt 构建默认 `QCoreApplication::translate`，无 Qt 构建默认原样返回。所以无 Qt 构建和 iPad 在壳注入服务之前，新建调色板的页名是英文的 "colors"；注入它是 iPad 壳要做的事之一。
3. **验证**：一个导出程序装上每种语言的译文，导出全部注册样式的描述、参数名、枚举项和新调色板的页名。改动前用 Phase 2 之前应用包里的库和 `84f17b336` 的头，改动后用新构建，两份逐字节相同。对新源码跑 lupdate，产出的 .ts 与改动前一样。导出程序和结果放在 `toonz/build-phase1/ab/phase2/`，不进版本库，做成的样子里写明怎么重跑。

**第 7 步做完后的决定（2026-11-18，所有者委托主会话拍板）。** 第 7 步那一栏原来写的"矢量图、样式进入无 Qt 构建"做不到：那些源文件要链接 `tsimplecolorstyles.cpp` 和离线 GL，而它们带着桌面 GL。主会话认可的安排：矢量图和样式里剩下的不带 GL 的 Qt 放到第 8 步开头，和桌面 GL 迁出核心一起做，第 8 步结束时矢量图和样式进无 Qt 构建；迁移表的第 7、8 步已照此改写。要求：`QString::number(x, 'g', 17)` 和 `toDouble` 进了 `.tpl` 文件，替代实现要与 Qt 逐字节相同（负零、inf、nan、指数格式、小数点），用大量随机 double 和边界值的差分测试覆盖；帧号区间的解析也与旧代码差分对照；`QDir::match` 的通配规则（`*`、`?`、`[]`、大小写）照 Qt 5.15 移植并对照；GL 迁到 `tnzglview` 时核心库对外的类布局不变（无 Qt 构建和 Qt 构建的核心对象要能互换），样式的 GL 入口留在 viewer 一侧；开工前先把第 8 步的拆分和每个子步的验证方式报主会话确认。

**第 8 步开工前的决定（2026-11-18，所有者委托主会话拍板）。** 拆成 8a（矢量图和样式里不带 GL 的 Qt）、8b（核心对 GL 的每次使用都经接缝，实现暂留在 tnzcore）、8c（GL 搬进新库 `tnzglview`，tnzcore 和 colorfx 不再链接 GL）、8d（矢量图、样式、colorfx 进无 Qt 构建和 iPad 模拟器），每个子步验证完再进下一个。四件事都按建议：

1. **Q8-A 接缝**取三种：给薄壳的"viewer 画布"钩子；给直接画 GL 的样式函数和属性类 `draw` 的按类注册的 GL 画法；给图标、图案笔刷和 `TVectorRasterizer` GL 退路的离线栅格化后端。三种都做成可设置、唯一切换点、有注入测试；核心类的布局在两种构建里相同，GL 虚函数的声明留在原来的类里。函数体搬到 tnzglview 以后经友元结构访问私有成员，类注释里写明那是 tnzglview 的实现细节。
2. **Q8-B** 每个要 GL 的程序在 `main` 里显式调 `TGLView::install()`。逐个程序判断能否走到 GL 路径（OpenToonz、tcomposer 要；tconverter、tcleanup、两个农场程序查清），结论列成表写进做成的样子。
3. **Q8-C** 没装 tnzglview 时 GL 入口什么都不画，图标和图案笔刷改走默认的 Skia 栅格化器，结果与桌面不同；写进文档和 iPad 待办。保险：桌面 Qt 构建里接缝未装而 GL 入口被调用时，一次性往标准错误打一行（Debug 构建下 assert），免得漏了 install 的程序悄悄什么都不画；无 Qt 构建里不打。
4. **Q8-D** 没有调用者的调试画法（`drawPointSquare`、`drawPointCross`、`drawLinks`）删掉，提交信息里逐个列名；有调用者的 `drawQuadratic`、`drawStrokeCenterline` 搬进 tnzglview；`#ifdef` 里默认不编译的原样不动。

另外：8a 的数字对照里，`QString::number(x, 'g', 17)` 对 inf、nan、负零的输出以 Qt 5.15 实测为准，样本写进测试；8c 的 viewer 人工验收清单到里程碑时与 6a 的清单合并成一份交给所有者。

**8b 开工后的决定（2026-11-18，所有者委托主会话拍板）：接缝的细化。** 实测之后，属性类（`TSimpleStrokeProp`、`OutlineStrokeProp`、`OutlineRegionProp`、`VectorBrushProp`、colorfx 的 `TMatrioskaStrokeProp` 和模板 `TOptimizedStrokePropT<T>`）用到的 GL 只有压入变换、弹出变换和像素大小。主会话取了细化的做法：

- 属性类的函数体留在核心，这几处 GL 调用换成"viewer 画布"接缝的钩子。
- 画布钩子另带一个"在外面保存全部 GL 属性"的开关，给 colorfx 里 11 个经 `drawThroughGl` 画的区域样式。
- 按类注册的 GL 画法只留给 9 个带着样式自己 GL 状态的函数：中心线、两个图案笔刷、FlowLine、Sketch、两个条纹填充、点阴影、`TNormal2`。

理由：属性类的裁剪和缓存逻辑留在核心，8d 的无 Qt 单测才覆盖得到；模板不用按实例化逐个注册；搬走的代码少，逐字节相同也更好证明。代价是没装 tnzglview 时"压入、弹出变换"是空操作，按 Q8-C 无害。

**"viewer 画布"接缝的钩子到此为止**：建画布、线条平滑的状态、压入变换、弹出变换、像素大小的平方、在外面保存全部属性的开关。再要加新钩子要先问主会话，免得它慢慢长成一张 GL 函数表（那是 Q8-A 否决的 (b)）。

离线 GL 的接缝交出一个上下文对象（清空、设为当前、画、取回栅格）。图案关卡加载时跨帧重用同一个上下文、帧与帧之间不清空，这一行为用对照测试钉住。

**8c 开工时的决定（2026-11-18，所有者委托主会话拍板）。** 8b 留下的那一条：`tsimplecolorstyles.cpp` 里只在 Windows 上编译的显示列表管理器是死代码（`getDisplayListId` 没有调用者，`clearLists` 清的是一张永远空着的表），按 Q8-D 的同一标准删掉，提交信息里列名。8c 照第 8 步的决定做：新库 tnzglview 收下 GL 工具层、接缝的实现、9 个画法和 Q8-D 要搬的函数；tnzcore 和 colorfx 不再链接 GL 与 tnzglcanvas，用 nm 或 otool 证明；头留在 `include/`，名字不变，调用点不改，只改链接；各程序按"能否走到 GL 路径"逐个判断是否调 `TGLView::install()`，列表写进做成的样子；接缝未装时的告警照 Q8-C。

**8c 做完后的决定（2026-11-18，所有者委托主会话拍板）。** 两处与原来写的不同，都认可：

1. **更正 Q8-D**：原文说 `drawQuadratic` "有调用者，搬进 tnzglview"，那是当时看错了。有调用者的是 `magnettool.cpp` 里同名的文件内局部函数，与核心的不是同一个。`outlineApproximation.cpp` 的 `drawQuadratic` 只被没有调用者的 `drawOutline` 用，两个都删是对的。Q8-D 里要搬的因此只有 `drawStrokeCenterline`。
2. **链接 tnzglview 的库**：除了迁移表原来写的 toonzqt、tnztools、toonz，还有 toonzlib、tnzext、tnzstdfx。它们自己直接用 `TOfflineGL`、`tglDraw` 和模板缓冲，调用点不改就只能也链接它。迁移表已改成实际情况。

然后进 8d：矢量图、样式（含 `tpalette`、`tsimplecolorstyles`）和 colorfx 全部，连同它们要的 traster、timage、tnzcanvas，进无 Qt 构建和 iPad 模拟器。新写不带 Qt 的单测：建矢量图，算区域，经 Skia 画布画出来，与 Qt 构建逐字节相同。验证照旧：无 Qt 的三道检查、iPad、Linux 虚拟机。8d 完成后第 8 步收口，整理第 8 步整体的做成的样子和人工验收清单。

**8d 开工时的决定（2026-11-18，所有者委托主会话拍板）：前置一个 8d-0。** 按符号算依赖闭包，矢量图、样式、colorfx 进无 Qt 构建，要从 tnzcore 再拉 45 个源文件进来，其中 6 个还带 Qt：
- `timagecache.cpp`：栅格分配失败时压缩缓存，trop 也用缓存；
- `tcodec.cpp`：LZO 经 `QProcess`；
- `tlevel_io.cpp`；
- `tcontenthistory.cpp`；
- `tsystempd.cpp`；
- `tstringid.cpp`。

主会话取 (a)：在 8d 本体之前，照已有的做法把这 6 处清掉，范围只限这 6 个文件。不取 (b)，即用过渡钩子切断到图像缓存和关卡读写的边。逐条要求：

- `tstringid`：`std::mutex`，照第 1 步。
- `tsystempd`：回收站那段照 Q2 搬进 `_qt.cpp`，`qDebug` 照第 4 步。
- `timagecache`：`QThreadStorage` 换成 `thread_local`。两者都在线程结束时析构值，时机不同；缓存开关只是 `bool *`，应当没有影响，确认后写进做成的样子。`QString` 的重载照 Q2 处理。多线程渲染对照（8 线程那组）必须逐字节相同，并在清洁剂构建里跑一遍，ThreadSanitizer 现成的话顺带跑。
- `tcodec` 的 LZO：做成注入的服务，照 `showDocument` 的做法。Qt 构建默认用 `QProcess`，行为不变；无 Qt 构建默认"不支持"，要有明确的错误路径，不能静默返回空数据。读 LZO 压缩的 tlv 关卡，前后对照逐字节相同；参考工程里要是没有这样的 tlv，先生成一个加进对照语料。第 13 步到时直接接链接库的实现。
- `tlevel_io`：照第 5 步 `timage_io` 的先例。格式表要是有顺序依赖（扩展名的枚举顺序进了界面或输出），用对照钉住。
- `tcontenthistory`：它存进文件，要与 Qt 逐字节对照；本地时间的格式至少在 UTC、东八区和一个有夏令时的时区里各比一遍。

迁移表第 9、13 步的相应条目标为"8d-0 已做一部分"。

**8d-0 开工后的决定（2026-11-18，所有者委托主会话拍板）：清单封口。** 把整个闭包在无 Qt 构建里试编一遍，只有 7 个编译单元编不过，都卡在三个头上：`tcontenthistory.h`、`tthread.h`、`tproperty.h`。逐个定：

- `tthread.h`：只有 `tsimplecolorstyles.cpp` 包含它，那里已经用不着了，去掉包含。
- `tproperty.h` 取 (a)：
  - 成员换成 `std::wstring`，两种构建的类布局相同。`QString` 接口照 Q2，对前向声明的 `QString` 声明，定义在 `tproperty_qt.cpp`，约 480 个调用点不动。
  - `TEnumProperty::Item` 的两个公有字段，给 `Item` 加 Qt 一侧的访问函数（Q2）。直接读字段的约 10 行界面代码改成调这些函数，不在调用点手写转换，以后的调用者也走这条路。
  - 对照测试照第 7 步的翻译导出：每个工具和格式的属性名、枚举项的界面文字，改动前后导出逐字相同。
  - `TPropertyGroup` 存进文件（场景和输出设置里的图像读写属性），参考工程里含输出设置的场景，前后读写逐字节相同。
  - 有没有以 `QString` 名字作键的查找（例如按界面名找枚举项）依赖 `QString` 的比较语义（大小写、规范化），有的话用对照钉住。
- `tlevel_io.h` 的 `getCreator` 照 Q7-A：新加返回 `std::wstring` 的虚函数，`getCreator()` 改成非虚的 Qt 包装，image 库里的三个重写跟着改；`m_creator` 换成 `std::wstring`。
- colorfx 里已经用不着的 Qt 包含，在 8d 本体里去掉。

8d-0 的清单到此为止：6 个源文件，加上 `tproperty.h`、`tcontenthistory.h`、`tlevel_io.h` 三个头。再有新发现先问。

**8d 本体开工时的决定（2026-11-18，所有者委托主会话拍板）。**

1. **pli 读取器取 (a)。**
   - image 库照 tnzcore 的做法加一个 `IMAGE_NOQT_SOURCES` 清单，先只放 pli 的三个文件（`pli_io.cpp`、`tags.cpp`、`tiio_pli.cpp`）。
   - 新的注册函数 `initPliIo()` 由 `initImageIo()` 调用。Qt 构建里的注册顺序不变，格式表的顺序用测试钉住。
   - 三个文件照现成的先例清掉 Qt；`ParsedPli` 的 `getCreator`、`setCreator` 照 Q2 做成包装。
   - 验证：参考工程全部 pli 读出的矢量图（笔触、区域、调色板、帧列表）与 Qt 构建逐项相同，写回的字节逐字节相同，含带 creator 字段的文件。
   - 这是把迁移表第 13 步（image 库）提前做了一小块，表里已注明。
2. **CI 的 iPad 那一步取 (i)。**
   - `skia_pack.sh` 多认一个 `iosSim-x64`，同样缓存；`noqt_test.sh` 多一个参数，传 iOS 的 Skia 目录。CI 和本机跑同一套脚本。
   - workflow 只改文件，推送时才在 GitHub 上跑到。做成的样子的"未验证"里写明这一点，并列出"macOS-noqt 作业在 GitHub 的 runner 上找不找得到 iPad 模拟器的运行时"，推送后第一件事就是看它。

**8d 本体开工后的决定（2026-11-18，所有者委托主会话拍板）：toonzlib 的样式。** 参考工程的 `vec_styles.pli` 是"每种样式都放一个"的调色板，里面有 toonzlib 自己的样式：纹理（tag 4），还有 MyPaint 和两个图像样式。它们的类在 toonzlib，无 Qt 构建里没有注册，读这个文件会抛出 "Unknown color style id"。

主会话取 (a)：
- 无 Qt 构建测其余 12 个 pli，`vec_styles.pli` 只在 Qt 构建里测，做成的样子写明原因。
- 这几个样式随 toonzlib 的迁移进来，并进 iPad 待办：在那之前读不了用这些样式的关卡。
- 读到不认识的样式 id 时抛异常，这个行为不改；这也是否决 (c)（放占位样式继续读）的理由。
- 加一个测试把它钉住：无 Qt 构建里读 `vec_styles.pli`，应当抛出 "Unknown color style id"，不能崩溃，也不能交回半成品。toonzlib 的样式进来以后，这个测试会从"应当抛出"变成"应当读出"，提醒更新。

**8d 本体的决定（2026-11-19，所有者委托主会话拍板）：三处老的数据竞争。** 8 线程同时读并画 pli 的新测试在 ThreadSanitizer 下找出三处数据竞争，都是老代码，Qt 构建同样有：
1. 笔画 id（`tstroke.cpp` 的 `++maxStrokeId`，一个普通的全局 int）：并发建笔画会拿到重复的 id。
2. `TBigMemoryManager::instance()` 是不加锁的延迟构造；`putRaster` 里的统计计数器没有同步。
3. `tsmartpointer.cpp` 的 `getInstanceCounter` 在普通指针上做双重检查加锁。

主会话取 (a)，现在就修，TSan 跑干净。要求：
- 修复单独一个提交，提交信息逐条写明三处竞争、TSan 报告的摘要和修法；做成的样子写明这是第 9 步（线程）提前做的一小块。
- 单线程的行为逐字节不变：golden、554 帧、GL 退路照旧与 8d-0 对照；8 线程那组逐字节相同。
- 第 1 处是真问题：已知问题文档里加一条，标"已修复（Phase 2 第 8d 步）"，发布说明也提一句，因为它可能解释过去多线程渲染里偶发的怪现象。
- `getInstanceCounter` 用 `std::atomic`，可以用 acquire/release，但不为性能把双重检查写复杂，简单优先。
- 8 线程读画 pli 的测试留在无 Qt 和 Qt 两种构建里常跑；TSan 构建的跑法写进测试 README 的 Sanitizers 一节。

**第 1 到 8 步作为里程碑准备时的决定（2026-11-19，所有者委托主会话拍板）。** 整理后的分支 `tidy/phase2-steps1-8` 与 `wip/phase2-noqt` 末端内容相同；里程碑本身（推送、合并）等所有者定。准备中定了三件事：
1. tcleanup 在 macOS 上单独运行时找不到 `SystemVar.ini` 而中止：记为已知问题第 34 条（原有问题，注明崩溃报告的来源），不修。人工验收第 11 条改在应用里做清理。
2. Windows 的 workflow 加 `workflow_dispatch` 触发，只加这个，不加推送触发。推送后手动跑一次，验证 Windows 上的盲改，不必开 PR。
3. arm64 的矢量校验和表要不要再拆一张：等 CI 的结果出来再定，先不动。

**第一轮 CI 之后的决定（2026-11-20，所有者委托主会话拍板）：arm64 的校验和。** arm64 上除了画面，`regions/computed` 和 `regions/filled` 两个数据项也不同（8.16 节）。取 (B)：这两项各拆成两项。结构项只含整数（笔画数、区域数、样式、每个区域由哪些边围成），三个平台必须相同，不进分平台的表；几何项是 double 的原始位，按平台。另一个选项 (A) 是把这两项也当作随平台变，一轮 CI 就能填满，但 arm64 上区域的结构真错了也会被盖住，所以不取。为了少走一轮 CI，arm64 的表现在就填满：画面项和那两个几何项的值取自日志，结构项按定义用 x86_64 的值。arm64 的结构项若真的不同，下一轮会失败并打出实际值。`NEXTTOONZ_PRINT_HASHES` 的输出文件和 macOS workflow 失败时上传它，照样加上。三张表的提交都带 `Fixtures-Update:`。

做的时候有一处与上面的字面不同：几何项就是原来的整项，整数和坐标的位都在里面，改名为 `…/exact`。这样它在 arm64 上的值日志里已经有了。如果只哈希坐标的位，那是新的值，日志里没有，又要多走一轮 CI。结构项相同的平台上，整项不同就等于坐标不同，两种做法查出的东西一样。

**第 9 步开工时的决定（2026-11-20，所有者委托主会话拍板）。** 第 9 步拆成 9a 到 9d：
- 9a：tnzcore 里换成标准库的小地方，不改线程行为。`isMainThread` 改用 `std::thread::id`；`TSystem::sleep` 改用 `std::this_thread::sleep_for`，顺带修掉已知问题第 35 条（经空指针调用）；`getProcessorCount` 改用 `hardware_concurrency`；`tmetaimage.h` 的读写锁改用 `std::shared_mutex`。
- 9b：主线程派发器 `TMainThreadDispatcher`（`post`、`isMainThread`、`waitUntil`），`TThread::Message` 经它投递。
- 9c：`Executor` 的内部去掉 Qt：工作线程改用 `std::thread` 和条件变量；`Runnable` 仍是 QObject，信号不变。动手之前，先单独提交 `Executor` 的 characterization 测试，并在旧代码上跑通。覆盖：按优先级和插入顺序调度、`maxActiveTasks` 与 `maxActiveLoad`、`removeTask`/`cancelAll` 的 canceled 信号、专用线程、`shutdown` 的 terminated 信号、信号的先后和投递线程、任务抛异常时 exception 与 finished 的先后、`shutdown` 时还没开始的任务的 canceled 投递。
- 9d：`Runnable` 去掉 QObject。核心的 `Runnable` 改为通知钩子，在今天发信号的同一位置调用；`TThread::QtRunnable`（QObject，信号和槽与今天相同）给 Qt 一侧用，19 个子类机械地换基类。之后 `tthread.cpp` 和 `threadmessage.cpp` 进无 Qt 构建和 iPad。
- 验证：每个子步都跑 golden，加 28 个场景 × `-nthreads` 1 和 8，与改动前逐字节相同；改变线程行为的子步（9b 到 9d）的单测和渲染都在 ThreadSanitizer 下跑。9d 的人工验收（预览、渲染进度与取消、图标、文件浏览器的帧数、矢量化样例、批处理）到里程碑时与 8.6 节的清单合并。

四个问题都取了倾向：
- Q9-A (a)：Qt 的派发器和 `TThread::QtRunnable` 照 Q2 放在 tnzcore 的 `*_qt.cpp` 里，Qt 构建内置。各程序的 `main` 不用改，tnzbase 和 toonzlib 的子类也能用。第 20 步搬出 tnzcore，已写进迁移表。
- Q9-B (ii)：toonzlib 和 stdfx 的线程原语留给各自的步。迁移表里已加明确条目：stdfx 的在第 10 步，toonzlib 的在第 17 步。tnzbase 的在第 10 步、tnzext 的在第 12 步，本来就在表里。第 9 步只做 tnzcore 和 Qt 适配。
- Q9-C (a)：线程优先级照 `QThread::setPriority` 在 macOS 和 Linux 上的实际映射做，不改调度行为。映射表写进代码注释和"做成的样子"；风险里记一条"iPad 上线程优先级尚未按 QoS 调整"。
- Q9-D：可以有一个本地的 Qt 加 ThreadSanitizer 构建，照 `doc/nexttoonz_layout.md` 4.8 节放在检出根下的 `build/tsan-qt/`。Qt 本身没有插桩，Qt 内部的报告用一份 suppressions 文件压掉，与 `lsan.supp` 并列入库、带注释；`tests/README.md` 的 Sanitizers 一节补上 TSan 的跑法。

**第 9c 步之后的决定（2026-11-20，所有者委托主会话拍板）：`TThread::shutdown()` 等工作线程退出。** 9c 把工作线程改成了脱离的 `std::thread`，它们不能 join。`shutdown()` 和执行器析构原来都不等线程退出，9c 之前的 Qt 版本也不等。选项有三个：(a) `shutdown()` 有界地等；(b) 无限期地等；(c) 保持现状、只加测试。取 (a)：
- `shutdown()` 发完 canceled 和 terminated 以后，经派发器的 `waitUntil` 等所有工作线程退出。等的时候照常处理事件，`sendBlocking()` 和排队的投递都能进行，不会死锁。
- 超时 5 秒，到了照旧返回，并在标准错误上记一行，写明还剩几个线程。
- 睡着的专用线程同时叫醒、放走。
- 执行器析构不等，语义不变。
- 加 `Executor::liveWorkerCount()` 和"shutdown 返回后计数为 0"的测试。

理由：退出时的释放后使用不是 9c 新加的风险，但现在可以用很小的代价，把它从"碰运气"变成"有界等待"；5 秒对退出应用的用户没有感觉，长任务超时以后行为与今天相同。这是应用退出时机的变化，写进发布说明。

**第 10 步盘点后的决定（2026-11-20，所有者委托主会话拍板）。** 第 10 步按盘点拆成 7 个子步，顺序是 10a → 10b → 10d → 10c → 10e → 10f → 10g：
- 10a：第 41 条，动画调色板的当前帧（先做）；
- 10b：`TRenderer` 的等待改经派发器，去掉 `processEvents` 自旋和 `qGuiApp`；
- 10d：tnzbase 的线程原语换成标准库，并复核第 40 条；
- 10c：`TRenderSettings` 的离屏表面改成不透明句柄；
- 10e：stdfx 的线程原语，并复核第 42 条的 bokeh；
- 10f：`TCacheResource` 的 `QRegion`、缓存池的 `QSettings` 和 `QDir`；
- 10g：`TFontParam` 和机械的 Qt 容器、字符串。

另外两个问题：
- Q10-B 取 (b)：`tundo.h` 的 `TUndoManager` 去 QObject 挪到第 16 步，与 Handle 的观察者回调一起做；迁移表已改。
- Q10-C 取 (a)：`QRegion` 换成一个最小的矩形并集区域类，带与 `QRegion` 的差分测试。

Q10-A（第 41 条的修法会改变输出，单线程下抗锯齿柔化那一步也会）由所有者本人定。在他答复之前，10a 只做可复现的场景，即证明问题存在，不改输出。

**所有者的决定（2026-11-20）：Q10-A 同意，第 41 条的修法可以改变输出。** 原话"里程碑+同意 10a"（同时决定第 9 步作为里程碑合并推送）。输出变化的范围是动画调色板配抗锯齿柔化大于 0 的 Toonz 栅格关卡，写进了发布说明；修法和验证见 8.24 节。

**决定（2026-11-20，所有者委托主会话拍板）：已知问题第 48 条取 (b)。** 只在 Toonz 栅格的两处颜色表转换（时间短）上锁切帧；矢量路径对没有动画的调色板不切帧。先用代码证明矢量绘制不读调色板的帧，写进 as-built；再加复现场景（Toonz 栅格 + 纹理是图像序列的纹理样式）。作为第 10d 步之后单独的一小步 10d'。边界：这个修法只应改变多线程下本来就随运行变化的输出；复现场景以外的任何 golden 帧在 1 线程下变了，就停下来报告，那说明理解有误。新场景的 golden 照第 10a 步的做法（本机生成、`BASELINE.json` 写出处、`Fixtures-Update:`）。(c)（帧号显式传给 `TRop::convert` 和样式特效）是对的长期做法，记进迁移表第 11 步引擎 API 的设计条目，不在这里做。

**决定（2026-11-20，所有者委托主会话拍板，依据 Q10-A）：第 49 条在 10d' 里一并修。** `applyTzpFxsOnVector` 末尾的颜色表转换不切帧，与第 41 条是同一个 bug 在另一条路径上，所有者对 Q10-A 的同意按同一精神适用：用 10a 的 `PaletteFrameScope` 包住那次转换，加复现场景（矢量关卡 + 动画调色板 + 颜色表特效）和 golden，记为已知问题新条目并标已修复；发布说明里第 41 条的输出变化范围扩写为"动画调色板 + 抗锯齿柔化的 Toonz 栅格关卡，以及动画调色板 + 颜色表特效的矢量关卡"。主会话把这个扩展告诉所有者，所有者不同意时撤回。

**决定（2026-11-25，所有者委托主会话拍板）：加一小步 10h，让 tnzbase 进无 Qt 构建。** 迁移表第 10 步承诺"tnzbase 全部（扫描仪除外）"进无 Qt 构建，10a 到 10g 都不包括这件事；10g 之后剩下的只有 `TRenderer` 的渲染任务还是 `QtRunnable`。10h：渲染任务改成普通 `Runnable`、完成通知经派发器投递，要求在同一线程、同一时机投递，先写 characterization 测试钉住（含失败、异常和中止）；tnzbase 加无 Qt 源文件清单（扫描仪除外），进无 Qt 构建和 iPad 测试；验证照旧。

**决定（2026-11-25，所有者委托主会话拍板）：`tundo.h` 取 (A)。** 10h 做的时候发现 tnzbase 的参数经 `tnotanimatableparam.h` 包含 `tundo.h`，而 `TUndo` 的 `getHistoryString()` 返回 `QString`、`TUndoManager` 是 `QObject`（Q10-B 把它挪到了第 16 步）。三个选项：(A) 这两样只在 Qt 构建里声明；(B) 把 tnzbase 的参数撤销挪到 Qt 一侧（模板要显式实例化，只是把问题搬家）；(C) 等第 16 步（第 10 步的承诺落空）。取 (A)，作为"两种构建里核心类布局相同"这条规则的唯一、有期限的例外，第 16 步必须去掉。要求：醒目注释写明是临时例外、不要照此再加；条件宏用我们自己的 `NEXTTOONZ_WITH_QT`（CMake 在 `WITH_QT` 下定义），不靠 `QT_CORE_LIB`；无 Qt 构建里 `TUndoManager` 根本不声明，误用编译不过；第 6 节、第 11 节和迁移表第 16 步各记一条。

**决定（2026-11-25，所有者委托主会话拍板）：stdfx 进无 Qt 构建单独成一步，第 19b 步。** 第 10 步没把 stdfx 带进无 Qt 构建（8.33 节）。它包含 toonzlib 和 tnzext 的头，要等那两个库先无 Qt，所以排在 toonzlib 的模型步（第 16 到 19 步）之后、第 20 步收口之前，编号按表顺延成 19b。内容：直接用 Qt 的 27 个源文件照 Q2 的做法清理；GL 和 `tnzglview` 的依赖按 Q1 的决定走，ShaderFx 受编译选项控制、留 Phase 3；用 OpenCV 的那部分在 iPad 上怎样取舍，留到那一步再定。

**决定（2026-11-25，所有者委托主会话拍板）：第 11 步按 9.1 节的拆分（11a 到 11e）和只读视图的范围做；Q11-A 到 Q11-G 都取 9.1 节的倾向，附下面的约束。** 所有者对第 10 步里程碑的答复到之前只做 11a（只加测试），11b 起等里程碑定了再动。
- Q11-A：8 位 RGBA、预乘、字节顺序写死为内存里的 R、G、B、A；64 位输出时 16 位 RGBA。契约里的缓冲带宽、高、行距、位深和"预乘、线性"标记，不出现平台相关的 BGRA。`pixels` 哈希改成"交给写出器的那块缓冲"的哈希，在 cli_ci 3.3 节和 schema 里改，提交信息里单列这是契约改动。（这一句由 2026-11-26 的决定改掉了：`pixels` 不改，另加 `buffer_pixels`，见下面那条。）
- Q11-B：回调默认经派发器送到主线程（iPad 壳的主线程由它注入的派发器决定）；另给一个选项，让回调在渲染线程上直接到（命令行工具和测试用）。文档写明两种模式下回调里允许做什么。
- Q11-C：`start()`、`wait()`、`cancel()`、`run()` 都给；`cancel()` 沿用现状，只是告知，不打断正在算的帧；`wait()` 带超时。
- Q11-D：Qt 构建里，引擎在没有应用对象时建一个与今天 tcomposer 相同类型的（`QApplication`，行为逐字节不变要它），有就复用；标为"桌面临时垫片，第 20 步移除"。无 Qt 构建里没有这一段。第 11a 步查明它必须是 GUI 一级的应用对象：加载了 stdfx 的程序每次渲染开始时，ShaderFx 的 `SCMDelegate` 都建一个 `QOffscreenSurface`，不管场景里有没有着色器特效，没有 `QGuiApplication` 就崩溃（8.34 节）。
- Q11-E：第 48 条 (c) 第 11 步只做第一层（样式特效的帧号经 `TRasterStyleFx::Params::m_frame`）；调色板快照另起一步、先量，即迁移表的 11.3。
- Q11-F：插件加载和 `TGLView::install()` 由外壳经引擎配置里的钩子装，引擎库不链接 toonzqt。
- Q11-G：tconverter、tcleanupper 各自一步，排在第 11 步之后（迁移表的 11.1、11.2）。
- 疑似老 bug（渲染失败的帧让 tcomposer 卡在 `exec()`）：11a 的测试带超时把它钉住；证实了就在 11c 修成"失败的帧也结束、退出码非零"，记进已知问题和发布说明（从挂住到报错的行为变化，主会话认可）。

**决定（2026-11-26，所有者委托主会话拍板）：像素哈希的契约取 (b)。** 第 11a 步时发现，把 `pixels` 改成"交给写出器的缓冲"属于契约第 2 节说的"改意思"，要升主版本，半透明像素的哈希会变、已有基线对不上。所以 `pixels` 保持"解码文件再预乘"的定义不变，新加可选字段 `buffer_pixels` 放缓冲的哈希（格式 `RGBA8p`/`RGBA16p`，线性时加 `-linear`，R、G、B、A 字节顺序，行从上到下），不升版本。写在 `doc/nexttoonz_cli.md` 第 3 节和 `tools/nt/schemas/render*.schema.json`（只改 schema 和契约文档，前端代码不动），cli_ci 3.3 节的引用随之改。

**决定（2026-11-27，所有者委托主会话拍板）：第 11d 步的五处取舍都取提议的倾向。**
1. 只出缓冲、不写文件时，后处理按任务的输出路径的格式（不给路径就用输出设置的）：缓冲是"假如写这个格式，写出器会收到的缓冲"，只是不建写出器、不写盘，电影格式的声轨和场记板帧也不出。`FrameReport` 里带上推导出的格式名。
2. float 帧（128 位渲染且写出器收 float，即 EXR）在 v1 里不给缓冲：报告里缓冲为空，注明原因；不偷偷转成 16 位。契约里 `buffer_pixels` 加一句"RGBA32f 时为空，v2 再定"。
3. `buffer_pixels` 由引擎算：自带 SHA-256（一个独立的源文件），用 FIPS 180-4 的公开向量和至少一个跨多块（超过 64 字节）的输入做单测；字符串格式与 `tools/nt` 的 `pixels` 相同（`sha256:` 加小写十六进制）。`FrameReport` 直接给它，另给 `nt::PixelBuffer` 的公开哈希函数。
4. 取消不算错误：`run()`、`wait()` 返回 ok，另给 `canceled()` 和三个计数（写成的、失败的、没算的）；语义照 Q11-C，只告知，正在算的帧算完。命令行层怎样表达取消（可能是单独的退出码）留给 CLI 实现时定，引擎层不加码；契约文档里注明。
5. `start()` 立即返回；`wait(超时)` 和 `run()` 必须在主线程上调（它们处理主线程的事件，主线程模式的回调在里面送达），Debug 构建里 `assert`，Release 里返回 `environment` 而不是死锁，写进头注释；`cancel()` 任何线程都可以调，回调里也行；立体输出时报告里给左右两个缓冲。

**决定（2026-11-27，所有者委托主会话拍板）：第 11.1 步按 9.2 节的倾向做，拆成 11.1a、11.1b、11.1c。** Q11.1-A：`EngineConfig` 加"只读写关卡"的轻用途，不建应用对象、不注册特效，与 tconverter 今天的设置相同，注明 iPad 可以复用。Q11.1-B：`openScene()` 加只读场景文件（不找工程）的选项。Q11.1-C：`nt::ConvertJob`，与 `RenderJob` 同一种风格。Q11.1-D：先写命令行的 characterization 测试，再加新旧两个 tconverter 的字节级 A/B 工具（容器里带时间戳的格式只比像素）。11.1a（只加测试和工具）可以在第 11 步里程碑定之前先做，11.1b 起等里程碑。

**决定（2026-11-27，所有者委托主会话拍板）：Q11.1-A 的细化，取 (a)。** 轻用途不建应用对象，但经 `TEnv` 给出程序所在的目录，让 tlv 的转换在 macOS、Windows 上从"坏"变成"能用"（第 60 条的前一半），这是行为的变化，进发布说明；toonzlib 的样式也注册（只是注册表项，不需要应用对象），`vec_styles` 这类关卡能读。第 60 条在 11.1c 标"已修复"时附上 tlv 转换的 A/B 对照：Linux 上原本就好的输出作参照，macOS 上修后应与之逐字节相同。第 61 条（`-w` 对 pli 必崩）若在 11.1c 里一行能修就顺手修，否则留条目。11.1b 起等第 11 步的里程碑。

**决定（2026-11-30，所有者委托主会话拍板）：tconverter 的矢量转换（已知问题第 62 条）在 11.1c 修，取 (a)。** 每帧设成关卡的调色板（一行），矢量转栅格从"坏"（上游 2020 年起每帧 1×1 的空图）变成"能用"，进发布说明，与第 60 条同性质。验收：A/B 中 pli 各组的预期变化逐组列出；修后 macOS 与 Linux 的输出逐字节相同；测试检查尺寸和非空，并至少一组与 tcomposer 渲同一关卡同一帧的结果对照，确认画出的就是渲染器画的东西。同时：轻用途注册 colorfx 的样式（`initColorFx()`）照 11.1b 的做法；macOS 上找 ffmpeg 靠应用对象一事记为第 63 条，不动。

**决定（2026-11-30，所有者委托主会话拍板）：tconverter 的矢量输出 macOS 对 Linux 不逐字节相同，接受，按 golden 的跨平台标准**（预乘后通道差超过 2 的像素不超过 0.5%；`vector_styles` 这类只在 Linux 上比的照旧）。先用不超过半小时查一条线索：画布迁移文档 Phase 1 §3.5 记过各用本机像素格式时两平台逐位相同、指定 BGRA 时有像素差 1；若 tconverter 这条路径建 Skia 表面时显式指定了颜色类型，改成与 tcomposer 相同的方式能让两平台逐字节相同、且 macOS 输出不变，就改（单独提交），否则把查到的写进第 62 条。

**决定（2026-11-30，所有者委托主会话拍板）：第 11.2 步按 9.3 节的倾向做，拆成 11.2a、11.2b、11.2c。**
- **Q11.2-A**：`Scene::save(path)` 和 `nt::CleanupJob` 分开。`Scene::save` 写出的场景要与今天 tcleanup 覆盖存的逐字节相同（已知不确定的指针序部分除外，照 11a 的比法）；`CleanupJob` 的报告里带每个关卡写出的文件清单。
- **Q11.2-B**：新的用途 `EngineUse::scenes`，就是 tcleanup 今天的设置；`EngineConfig` 的头注释里列出三种用途各自做和不做的设置。
- **Q11.2-C**：`SceneOpen::noResources`（在工程里，不读关卡）。
- **Q11.2-D**：新旧 tcleanup 的字节 A/B，加一条人工验收（应用的清理房间清同一场景）；那一条写明第 66 条修后，预期调色板与应用一致。
- **Q11.2-E**：
  - 第 34、64 条：macOS 上相对路径找不到 `SystemVar.ini` 时，退到程序所在包的 `Contents/Resources`，只在以前失败的地方改变行为，进发布说明；
  - `fatalError` 改成打印后 `exit(1)`；
  - "找不到工程"的空指针修；
  - 第 66 条修：tcleanup 的输出变得与应用一致（调色板多出默认样式），属于"从坏变对"，进发布说明，A/B 里这一项列为预期的变化。主会话说明：这是命令行工具与应用对齐，不是外观决定，由它替所有者定，并在汇报里告诉所有者。
- 先做 11.2a（只加测试和工具，照现状钉住，含第 66 条）。

**决定（2026-11-30，所有者委托主会话拍板）：线程池的测试加看门狗（已知问题第 70 条）。** 一条测试超过 60 秒没结束，就把线程池的状态（排队的任务、活着的工作线程、各任务的状态）和各线程的调用栈（取最简单可靠的办法）打印到标准错误，以失败退出，不挂到 ctest 的超时。单独一个小提交，写进第 70 条"下次出现时看哪里"。

**决定（2026-11-30，所有者委托主会话拍板）：scenes 用途也注册 colorfx 的样式（`initColorFx()`）。** 注册样式只是注册表项，与 levels 用途一致，三种用途读同样的关卡不再各不相同。单独一个小提交，`ntengine.h` 头注释里三种用途的表跟着改，加一条测试（scenes 用途下读 `vec_styles.pli` 成功）。

**决定（2026-11-30，所有者委托主会话拍板）：第 11.3 步排在第 12 步之后，Q11.3-A 到 C 预先定下。** 取 Q11.3-D 的第二种：先做第 12 步（tnzext 去 Qt，推进主线）。正确性已由锁保证，动画调色板的多线程性能不在首要目标（x86 macOS 和 iPad 跑通一套完整栈）的关键路径上。到做 11.3 时直接用：
- 原型只放本地分支；
- 基准程序进 `tools/bench/`，CI 不跑；
- 判据：8 线程下快 20% 以上，并且每个快照的内存在调色板本身的量级，就做；否则写进文档和第 48 条，结案。

**决定（2026-11-30，所有者委托主会话拍板）：第 12 步拆成 12a 到 12f，Q12-A 到 E 按 9.5 节的倾向。**
- **Q12-A**：名字换成 `std::wstring`，`std::map` 和索引用按 UTF-16 码元比较的比较器（macOS 的 `wchar_t` 是 UTF-32，BMP 以外的字符按码点和按 UTF-16 码元排得不同）；12a 的测试含这种名字，钉住今天 `QString` 的顺序。
- **Q12-B**：GL 的部分按文件移进 `tnzglview`，头留在 `include/ext/`；照第 8c 步用 nm、otool 证明 tnzext 不再引用 GL。
- **Q12-C**：取 (b)，网格化暂留桌面；iPad 的待办里写"新建网格（Plastic 的网格化）在 iPad 上不可用，需要时按 (a) 引入 SGI 细分器的源码"。
- **Q12-E**：为 iOS 模拟器从 `thirdparty/superlu` 构建 SuperLU，BLAS 用 Accelerate。先查桌面 macOS 的 SuperLU 现在链的是哪个 BLAS：若也是 Accelerate，iPad 与 macOS 的 Plastic 求解应可逐位相同，12f 加这条对照；若不是，记下差异，按容差比。

**决定（2026-11-30，所有者委托主会话拍板）：12b 换成 `std::wstring` 以后按 UTF-8 正确读，已知问题第 28 条对 Plastic 骨骼名顺带修好**，从坏变对，进发布说明；第 28 条注明"Plastic 名字已修（12b），其他走 `QString` 读的地方仍照旧"。要钉住两点：
- 名字在存档里被别处按名字引用（形变的顶点形变、关键帧表，骨骼与形变按名字配对）时，所有读路径都改到同一个解码上，不能一边对、一边乱码，以致配对失败；
- 被旧版本"读坏再存回"的文件（存的是乱码字符的 UTF-8），在新版本里读出的就是那串乱码，不会更糟；加一条测试钉住。

**决定（2026-11-30，所有者委托主会话拍板）：第 43 条（Q12-D）取 (a)。** tlin 第一次求解前用 `std::call_once` 串行做一次会经过 `dpanel_bmod`、`dcolumn_dfs` 的小分解，不改第三方代码；`call_once` 本身建立了先后关系，之后各线程读那些静态量不再是竞争。要求：
- 预热用的矩阵确实走到两处懒初始化：用 TSan 证明修后 8 线程首次并发求解 0 报告，而不只是"不再看到"；
- 预热只在第一次求解时做一次，量它的耗时（应是微秒级）；
- 在 tlin 的注释和第 43 条里写明依赖的是 SuperLU 4.1 哪两个函数的静态量，升级 SuperLU 时要复查。

Windows 用预编译的库，同样受益。原先"一把锁串起全部分解"的方案作废。

**决定（2026-12-01，所有者委托主会话拍板）：Q12-E 的对照走退路，按容差比较；Plastic 求解跨平台不逐位相同登记为已知问题第 72 条。** 12f 查明模拟器带自己的 Accelerate 和 libm（8.51 节）。
- 含 Plastic 的场景在跨平台比较时标为 `tolerant`（`doc/nexttoonz_cli_ci.md` 3.4 节）。
- `tests/known_differences.yaml` 加候选条目 KD-8，等人批准。
- 要逐位相同，得各平台自带参考 BLAS 和三角函数，会改桌面输出，暂不做。

**决定（2026-12-01，所有者委托主会话拍板）：第 13 步按 9.6 节拆成 13a 到 13f，Q13-A 到 E 如下。**
- **Q13-A**：取 (a)。13a 里就删两个 LZO 助手程序，`tests/` 和打包里复制它们的地方一起改；round-trip 测试用存下来的改前字节。macOS 的版本不一致改成头和库同一个版本（用库自己的头），逐字节由 round-trip 测试证明；三个平台各用哪个 LZO 版本写进做成的样子。
- **Q13-B**：取 (c)，格式注册表当注入点。`image/ffmpeg/`、sound 的 mp3 和 ffmpeg 音频、`ThirdParty` 一起搬进一个桌面专用的库，由桌面的宿主在建引擎之后注册；`Tiio::defineStd()` 不再含这些格式，`EngineUse` 的表里写明。iPad 将来注册 VideoToolbox 的格式（iPad 待办里记一句）。
- **Q13-C**：偏好文件里"用 QuickTime 后端"的键照旧读、忽略，写出时保留原值不动（文件格式不变；偏好整体是第 14 步的事）；界面去掉。64 位 Windows 上另装 32 位 `t32bitsrv` 的用户改走 ffmpeg，这一条进发布说明。
- **Q13-D**：消息出口收 UTF-8 的 `std::string`，原来 `tr()` 的地方按第 7 步的 `TTranslatableText` 做。
- **Q13-E**：顺序照 9.6 节；里程碑建议在 13a 到 13c 之后先作一个（小、风险低），13d 到 13f 另一个。
- 第 12 步的里程碑等所有者定之前，13a 只先写只加测试的部分：round-trip 测试用改前的助手生成并存下字节；改代码等里程碑。
  - 做了（`ea18396e0`）：`tests/toonzlib/test_lzo_bytes.cpp` 在代码里造一个 4 帧的 tlv（640×360：填色区域加抗锯齿描线、LZO 压不小的噪声、几乎空的帧、比栅格小的存盘框），经改前的 `lzocompress` 写出，存成 `tests/toonzlib/data/lzo_before/level.tlv`（128,628 字节，`86241f7b6`，x86_64 macOS）。tzl 的写出器写出同样的字节，一个文件钉住两种。三条测试：再写一遍（tlv、tzl）与它逐字节相同；读它，帧在存盘框内逐像素相同；写了再读也相同。连写两遍字节相同。
  - Linux 虚拟机（系统的 LZO 2.10）上这三条也过，写出的字节与 macOS 的相同。
  - 这个文件不在夹具保护（`.githooks/fixture-guard.sh`）的范围里；要不要加进去，13a 时一起定。

**决定（2026-12-02，所有者委托主会话拍板）：LZO 各平台的版本不同，压出的字节不同，接受（已知问题第 73 条）。** 13a 查明 lzo1x_1 在 2.03 和 2.10 之间改过：同样的输入，两版压出的字节不同，但互相能解对方的输出。
- 不改任何平台现有的输出：macOS、Linux 用系统的 2.10，MSVC 用 `thirdparty` 预编译的 2.03（与改前的助手相同），iPad 用 `thirdparty` 的 minilzo 2.03。
- 单测按 LZO 版本各钉一份字节，并检查另一版本写的能读、解出的像素逐字节相同。
- `doc/nexttoonz_cli_ci.md` 3.4 节注明：tlv、tzl 的文件字节跨平台只比解码后的像素。
- 以后的可选项：把 LZO 2.10 的 minilzo 放进 `thirdparty`，iPad（和 MSVC）都用它，各平台字节一致。要从 oberhumer.com 下载，需所有者同意，现在不做（iPad 待办里记了）。

**决定（2026-12-02，所有者委托主会话拍板）：13c 的 `TMsgCore` 和 `DVGui::warning/info/error/MsgBox` 搬进 tfarm，不进 toonzqt。** tcomposer、tcleanup 要用它的 TCP 客户端把消息发回农场，它们链接 tfarm 而不链接 toonzqt；照 9.6 的原文放 toonzqt，就得把整个 GUI 库拖进命令行程序。
- toonzqt、tnztools 加链接 tfarm；头文件留在 `include/` 原名，调用点不改（照 8c）；搬过去的符号用 tfarm 自己的导出宏。
- tfarm 提供把它装成核心消息出口的函数，应用、tcomposer、tcleanup 各调一次。
- 9.6 节的原文相应更正。

**决定（2026-12-02，所有者委托主会话拍板）：Windows 构建文档去掉 QuickTime 和 `srv` 文件夹的部分；钉住改前字节的测试数据进夹具保护。**
- `doc/how_to_build_win.md`、`how_to_build_win_chs.md`、`how_to_build_win_ja.md`：删掉"生成 `srv` 文件夹"那一节（QuickTime SDK、32 位构建、打包 `t32bitsrv.exe`），"运行"里复制 `srv` 的那一步，英文、中文改成一句"不再需要"，日文只删不改写。`srv` 里只有 `t32bitsrv` 用（它的路径在删掉的 `t32bitsrv_wrap.cpp` 里），代码里没有别处用这个文件夹。
- 夹具保护的范围见 8.57 节。

**决定（2026-12-02，所有者委托主会话拍板）：第 13d 步按 9.7 节的倾向（Q13d-A 到 D）。**
- **A**：新目录 `toonz/sources/ffmpegio/`，目标 `ffmpegio`，源文件留在原处。
- **B**：`ffmpegio` 导出 `initFfmpegIo()`，宿主显式调；引擎 API 不加钩子，`EngineUse` 的表写明。
- **C**：删 `sound/mp3/`（先用 `git grep` 和 CMake 确认确实没有目标编它）。
- **D**：已知问题第 74 条 13d 不修，保持开放；条目写清用户可见的是少了哪一帧，排进以后修读取器的步骤。
- 打包：三个平台的安装、打包要带上 `ffmpegio`；tcleanup 和农场程序要不要影片格式，写明。
- 更正：Q13-B 的 (c) 原文说"`Tiio::defineStd()` 不再含这些格式"，注册点实际是 image 的 `initImageIo()` 和 sound 的 `initSoundIo()`（`Tiio::defineStd()` 是 tnzcore 的标准格式，与 ffmpeg 无关）。

**决定（2026-12-02，所有者委托主会话拍板）：第 13e 步，声音输出成为注入的服务。**
- **Q13e-A**：桌面实现放 toonzqt；核心留抽象的 `TSoundOutputDeviceImp` 和 `setSoundOutputBackend`（工厂），公开 API 和调用点不变，应用启动时装上。
- **Q13e-B**（没取提议的倾向）：Windows 的 `tsound_nt.cpp`（WinMM，不用 Qt）留在 tnzcore，作为 Windows 的内置后端，经同一个工厂接口注册，免得 Windows 走另一条代码路径。理由：它不带 Qt，不违反核心去 Qt；Windows 不是产品目标、只能由 CI 盲验，两千多行的搬家不值得冒险。第 20 步的条目和风险节记一句。
- **Q13e-C**：删 `TSoundInputDevice` 和两个实现里的录音部分；删前确认应用里的录音走的不是它。
- **Q13e-D**：sound 库进无 Qt 构建和 iPad，wav、aiff 往返逐字节的单测。
- 人工验收清单加一条：应用里播放声音列、拖动听音、flipbook 带声音播放。

**决定（2026-12-02，所有者委托主会话拍板）：第 13f 步，Q13f-A 取 (a)，外部程序 fx 的执行改成注入。**
- 切换点默认没有实现时，行为与 iPad 一致（不写输出），无 Qt 构建里加测试钉住（不认识的 fx 名回退到 `TExternalProgramFx`，不起进程、不崩）。
- 桌面实现放 `ffmpegio`；应用和 tcomposer 装，与 `initFfmpegIo` 放在同一处；引擎库不装。
- 装上后的桌面行为必须与今天逐位相同；参考工程里没有走外部程序 fx 的场景，所以加一条桌面测试（用 `/bin/cp` 这样的小程序，只在 macOS、Linux 跑）。
- Windows 的 `CreateProcess` 那段是盲改，在做成的样子里标明，里程碑时手动触发 Windows 的构建验证。
- 检查：`noqt_test.sh` 用 `nm -u` 查 `posix_spawn`、`fork`、`vfork`、`exec*`、`system`、`popen`，处理 Linux 符号的版本后缀；第三方静态库若带进来这些符号，不悄悄放宽，列成带理由的白名单并报告；iPad 模拟器的程序同样查。

**决定（2026-12-02，所有者委托主会话拍板）：第 13f 步，Q13f-B，macOS、Linux 的执行器暂时只执行可执行文件、不传参数，(a)（传参数）等所有者决定。**
- 执行器的接口照 (a) 带参数（可执行文件、替换好变量的参数）；Unix 的实现不传，切换点是 `ffmpegio/externalprogram.cpp` 的 `kPassArgumentsOnUnix`；Windows 不变。
- 启用的桌面测试钉"程序被执行、没有参数"和"tile 不变"；(a) 的测试（`/bin/cp` 复制到固定位置、参数替换、输出读回）写好但 `DISABLED_`。
- 不修这个 fx（输出不写回 tile）。已知问题第 76 条写全三件事：Unix 的命令行从 2016 年起是没初始化的缓冲区、现在定义成不传；任何平台输出都不写回；`#ifdef CICCIO` 的死代码删了。

**决定（2026-12-03，所有者决定，原话"可以，默认关掉"）：第 13f 步，Q13f-C，外部程序 fx 默认不再启动任何外部程序。**
- 应用和 tcomposer 都不装执行器；`ffmpegio` 里的桌面实现和接口保留，留给以后"真正修好这个 fx"那一步（传参数、输出写回 tile、只允许 `plugins/externFxs` 下登记过的程序）。
- 不加偏好设置或环境变量开关，默认关是唯一的状态。
- 桌面实现的测试自己装执行器（启用和 `DISABLED_` 两条照旧）；另加一条 CLI 测试钉住 tcomposer 的装配下没有执行器。
- 发布说明加一条行为变化：外部程序 fx 不再启动外部程序；像素不变，因为它的输出从没写回画面。

**决定（2026-12-03，所有者委托主会话拍板）：第 14 步按 9.8 节拆成 14a 到 14e，Q14-A 到 E 都取倾向。** 附加要求：
- Q14-A (a)：加一条测试，钉住 Qt 构建里写出属性的翻译上下文和源文字不变（否则 .ts 会悄悄失配）。
- Q14-B (a)：`ffmpegio` 的名字已经名不副实（ffmpeg 的格式、外部程序、sprite），这一步不改名，在第 8 节记一笔"桌面专用的 IO 库，名字待第 20 步前后定"；iPad 没有 sprite 导出，记进已知问题。
- Q14-C：iconv `CP932` 与 Qt 的 SJIS 不同的字符，差分测试的结果列全报给主会话；桌面（Qt 构建）的字节必须不变。写死 `"SJIS"` 时，那个从不读写的偏好项的去留记进 Q4 的跟进清单，这一步不删。
- Q14-D (a)：只用仓库 `thirdparty/` 里已有的源码，不下载任何东西，需要下载就停下报告；半天的退路同意。iPad 上 libtiff、libjpeg 的版本若与 macOS 的不同，照 LZO 的做法按版本钉字节，或说明为什么不需要。
- Q14-E：同意，迁移表照改。
- 14a 的新测试数据放 tests 下套件的 `data/`（提交带 `Fixtures-Update:`）；有新的测试程序就同时加进 `workflow_sanitizers.yml` 和 `tools/vm/env.sh` 的 `NT_TARGETS`；数据路径一律由 CMake 传绝对路径。
- iPad 演示壳是范围问题，主会话去问所有者，先不做；14e 不要做出妨碍它的选择（读 tlv、png 的入口要能从一个普通目录读文件）。

**主会话追认（2026-12-03）：Q14-C 的做法改为"无 Qt 的编码器在 CP932 之上复现 Qt 的表"。** 原来的决定是 iconv 的 CP932、把与 Qt 不同的字符列出来记进已知问题；第 14c 步做的时候改成了在 CP932 之上按 Qt 的表修正，所有 BMP 字符与 macOS 上 Qt 的 "SJIS" 相同，测试按零差别钉住（8.63 节）。理由：桌面读 psd 时按 Qt 的表解码图层名、存进场景，iPad 找图层时要编码回同样的字节。主会话追认，理由成立。第 85 条（Linux 上带 ICU 的 Qt 与 Qt 自己的表不同）记一笔即可。

**决定（2026-12-03，所有者的范围决定，原话"加"）：第 14 步之后加一个 iPad 演示壳，第 14.1 步。** 排在 14e 之后。
- 内容：一个 iOS 应用目标，链接无 Qt 的核心，从参考工程读关卡的一帧，用 Skia 画出来显示；至少 tlv、pli（矢量）、png 各一个，能切换。目的是让所有者在 iPad 模拟器上亲手看到真实素材。
- 要有一条命令（放在 `tools/` 下）构建、装进模拟器并启动，以及几步"怎么试"的说明。
- 它是演示壳，不是产品：不做编辑、不做场景、不追求界面；代码要干净到以后能长成 Phase 4 的壳或被干净地扔掉，设计里说明倾向哪一个。
- 14e 结束、动手之前，先给主会话一个简短设计（目录、UI 层、读哪些格式、怎样接 Phase 1 的 Skia 和画布 IR、进不进 CI），取舍带倾向。

**决定（2026-12-03，所有者委托主会话拍板）：第 15 步按 9.9 节拆成 15a 到 15e，Q15-A 到 E 都取倾向；9.9 节末尾"按惯例自己定的"三条追认。** 附加要求：
- Q15-A：(b)（现在就拆成核心设置加 toonzqt 的 `Preferences`）并入 Q4 的跟进清单，写明要动 160 多个文件这个量，第 15 步做完时报所有者。
- Q15-C：内置关卡格式和默认设置里实际出现的正则全部列出来，在 `QRegularExpression` 和 `std::regex` 两种引擎下各跑一遍、钉成测试，结果必须一致；只有用户自定义的 PCRE 独有语法才归已知问题。`std::regex` 遇到非法模式会抛异常，无 Qt 的路径要接住、按"不匹配"处理，测试钉住。
- Q15-E ①：先查 `fillOnlySaveboxChanged` 的接收者在"设同值多发一次"时实际做了什么（重绘、重算……），确认少发这一次没有可见后果再接受，结论写进第 8 节；有可见后果就保留旧行为。② 类型不符的调用列全了报主会话。③ 接受。
- 15a 的期望文件是受保护的数据（`tests/` 下的 `data/`），提交带 `Fixtures-Update:`。全类型那份输入要有中文、日文路径，带空格、分号、逗号、百分号、反斜杠的字符串值，以及 QColor、QSize、QVariantMap 的各种边界，逐字节钉住 QSettings 的转义。
- 15b 起每步照常做 A/B、全量 ctest、无 Qt、iPad、虚拟机；另加一项人工验收：所有者机器上现有的真实偏好文件（`stuff/profiles/layouts/settings.*/preferences.ini`）只读拷贝到临时目录，用拷贝在改动前后各启动一次、比字节，不写原文件。

**决定（2026-12-03，所有者委托主会话拍板）：第 16 步按 9.10 节拆成 16a 到 16e，Q16-A 取 (b)、Q16-B 取 (a)、Q16-C 取 (a)；9.10 节末尾"按惯例自己定的"几条追认。** 附加要求：
- Q16-A (b)：16a 的记录器测试钉住"信号相对于状态变化的时刻"：收到信号时去读 Handle 的状态、记下读到的值，不只是信号的顺序和参数（核心先改状态、观察者后发信号，最容易悄悄变的就是这里）。核心类到 Qt 类的向下转换只经一个集中的小函数（调试构建里用 `dynamic_cast` 断言），并写明"应用里的每个 Handle 实例都是 Qt 类"由谁保证（创建点列全）。`PaletteController` 自己 new 的三个 `TPaletteHandle` 怎样变成 Qt 类，16d 动手前先报主会话一句方案。同步回调里接收者增删观察者或销毁 Handle 时的行为要有定义，钉进 16e 的测试（Qt 的直接连接对此是安全的）。核心类的名字统一用一个后缀，定了就全用它；本节记一句将来（界面全部换掉以后）留下哪个名字。
- Q16-B (a)：toonzlib 那 58 处暂留 `tr()`，记进 Q7（翻译）的跟进。历史面板显示的文字改前改后逐条相同，16a 的测试覆盖有代表性的若干类撤销（不必 210 个全测，每个库至少几种，含带参数 `%1` 的）。
- 这一步界面连接多，人工验收清单加几条覆盖面广的操作（切帧、切列、切关卡时各面板跟不跟着变，调色板编辑，撤销、重做和历史面板，播放），做完时列出来。
- **核心类的后缀（16c 时按要求定下，记在这里）：`Core`**（`TXsheetHandleCore`、`TPaletteHandleCore`、`PaletteControllerCore`……，全部用它）。将来界面全部换掉、Qt 类不再需要以后，核心类拿回原名（`TXsheetHandle`），`Core` 后缀去掉；在那之前原名属于 Qt 类。

**决定（2026-12-04，所有者委托主会话拍板）：第 17 步按 9.11 节拆成 17a 到 17g，GL 另做第 17.1 步；Q17-A 到 Q17-G 都取 (a)；9.11 节末尾"按惯例自己定的"几条追认。** 附加要求：
- Q17-B：新的 GL 库建好后，CI 的依赖检查加一条"toonzlib 不链接 `tnzglview`"，免得以后退回去。
- Q17-C：17a 先加测试，把现有的界面文字（含 `%1` 替换后的结果和上下文名）钉住，再改实现。
- Q17-D："渲染出的声音格式取决于本机默认输出设备"记成已知问题，并列进给所有者的跟进清单；这一步不改行为。
- Q17-E：内置的默认表和 toonzqt 的布局实现是两份数值，要有一个带 Qt 的测试逐项比对两者相等，防止以后漂移。
- Q17-G：先看仓库里现成的东西能不能用（比如 libmypaint 带的 json-c）；能用且写出的字节相同，就不必放进 `_qt.cpp`；不行就按 (a)，不下载。
- 17d：自制的递归读写锁要有单独的测试（递归读、读锁之内再拿锁的现有用法、多线程争用），在 TSan 构建下跑；依赖了 Qt 5 语义里的哪几条，写进第 8 节。
- 17c：`VectorizerCore` 的进度从工作线程经派发器投递到界面线程，取消保持即时生效；这条界面连接没有自动化覆盖，加进人工验收清单。`MovieRenderer` 改用 `waitUntil` 以后，A/B 的帧对比和 `cli_tcomposer` 照旧全过。
- 节奏：17a 到 17g 连着做，每个子步各自提交、各自跑相应的检查；遇到新的要拍板的问题、输出有变化或检查不过时才停。17g 之后整体报告；17.1 的细化盘点（9.12 节）等主会话回复再开始。

**决定（2026-12-04，所有者委托主会话拍板）：第 17 步后来加做的 17h（漏掉的两处 Qt、消息框标题恢复）见 8.84 节；第 17.1 步按 9.12 节拆成 17.1a 到 17.1f，Q17.1-A 到 Q17.1-G 都取 (a)。** 附加要求：
- 分支：第 17 步的里程碑等所有者，`wip/phase2-step17` 冻结在 bd3b6e7a8；17.1 从那里另开 `wip/phase2-step17.1`。
- Q17.1-A：`StrokeGenerator` 的 14 处调用改完以后，画笔类工具的笔迹预览进人工验收清单（没有自动化覆盖的都列上）。
- Q17.1-B：后端没装时 `RasterPainter` 的行为要有测试（在无 Qt 构建里跑），不能是空指针解引用。
- Q17.1-C：CPU 画不了的清单写进 9.12 节，并单列进给所有者的跟进（这是 iPad 的功能范围，归所有者）；`reportWarning` 同一种原因每次渲染只报一次。
- Q17.1-E：通知要写明在哪个线程发、订阅方在哪个线程作废贴图，与现在的时机一致；人工验收加"Plastic 网格改图以后贴图刷新"。
- Q17.1-G：链接进无 Qt 和 iPad 挪到第 18 步末尾。17.1f 的报告里估一下：若暂时把写字的 6 个文件像 QtScript 那样排除（必要时加桩），toonzlib 在 17.1 末尾就链接进无 Qt 构建和 iPad 要多少工作量、会牵出什么（所有者想早点在演示壳上看到读场景）；只估不做，提不提前由主会话定。
- 每个子步两种 A/B（默认、强制 GL）都要全同（KD 登记的除外）；强制 GL 那组的基线在 17.1a 里用步前的构建录下来。
- 节奏同第 17 步：17.1a 到 17.1f 连着做，各自提交、各自检查；遇到新的要拍板的问题、输出变化、检查不过才停。全部做完整体报告。

**决定（2026-12-04，所有者委托主会话拍板）：第 17.1 步按 8.85 到 8.90 节接受，与 9.12 节不同的三处做法（17.1c 的顺序、17.1e 的退路不走 tnzcore 的工厂、脚本栅格化器顺手换上下文）同意。** 另外：
- Q17.1-G：不提前。toonzlib 链接进无 Qt 构建和 iPad 仍在第 18 步末尾。MyPaint 样式在 iPad 上怎么办（下载源码还是先不带）由主会话先问所有者；第 18 步的盘点写清楚各选项的技术做法和代价。
- Q17.1-B 的测试暂留在 toonzlib 的测试程序里；toonzlib 进无 Qt 构建以后搬过去（8.90 节的待办）。
- `toonzscene.cpp` 的 8 处 `QString` 并进第 18 步。
- 已知问题 95 只登记，不修；它若让虚拟机或 CI 的调试构建断言，报主会话。
- 第 18 步先盘点（9.13 节），从 de010f9e2 另开 `wip/phase2-step18`；`wip/phase2-step17.1` 冻结在 de010f9e2。

**决定（2026-12-04，所有者委托主会话拍板）：第 18 步按 9.13 节拆成 18a 到 18f；Q18-A、B、C、D、E、G、H、I 都取 (a)；Q18-F 暂定 (b)，所有者可改。** 附加要求：
- Q18-F（暂定 (b)，所有者可改；iPad 的产品范围最终归所有者）：不下载 libmypaint；生成设置表的脚本和所用的 libmypaint 版本要提交、写明；加一个带 libmypaint 的桌面测试，逐项比对提交的表与库里实际的值。以后改成 (a) 不必返工。
- 18a：片头板和帧号的钉子要落到渲染像素（或与字形无关的稳定量）；字体随机器变时，说明怎么在 CI 的三个平台上稳定，做不到就按平台分基线并说明。新基线带 `Fixtures-Update:`。
- Q18-A：无 Qt 构建没有文字服务时，片头板和帧号的行为要明确（跳过并 `reportWarning` 一次），有测试。
- Q18-D：按系统区域设置格式化的日期进不了确定性测试：测试里注入固定的区域设置和时间；桌面行为不变。
- Q18-H：这只是演示壳的安排，不是 iPad 产品的设置存放决定（Q4 的跟进仍归所有者）。
- Q18-I：`TEnv` 的 iOS 分支不得改变桌面的任何路径；加测试钉住 macOS 现有的查找结果。
- 18d 之后把 Q17.1-B 的测试搬进无 Qt 构建（8.90 节的待办）。
- 18f：演示壳加一个"Scene"分段，读那三个基本场景，滑块选帧，相机台渲染；信息行显示场景名、帧、耗时。与桌面同场景同帧的相机台渲染做一次像素比对，结果写进报告（有差异要说明来源）。新测试程序照例同步 Sanitizers 的目标列表和 `NT_TARGETS`。
- 节奏同前：18a 到 18f 连着做，各自提交、各自检查；遇到新的要拍板的问题、输出变化、检查不过才停。18f 做完整体报告并停下。`wip/phase2-step17` 和 `wip/phase2-step17.1` 保持冻结。

**决定（2026-12-04，所有者委托主会话拍板）：第 18 步（ba19f83cd）接受。第 19 步按 9.14 节拆成 19a 到 19h；Q19-A、B、C、E、F 取 (a)；Q19-G 是（迁移表的 19、19b 两行并成第 19 步）；Q19-D 暂定 (b)，所有者可改（iPad 的产品范围）。** 附加要求：
- Q19-B：桌面上现在能出 GPU 特效的程序（应用、tcomposer 等）都必须照旧装上那个库，输出逐字节不变；A/B 里要有含 ShaderFx、流动画笔的场景，没有就在 19c 里补。占位节点"场景照读、存回不变"要有往返测试（存回的 .tnz 逐字节相同）。
- 19d 值类型：照 Qt 语义复制的（`QVector2D`、`QVector3D`、`QPolygonF` 等）每个都要有与 Qt 实际结果逐项对照的测试（在带 Qt 的构建里跑），再加特效层面的渲染钉子；任何一帧变了就停下来报告，不自行登记成已知差异。
- 19f 文字特效：字体描述格式不变；同一进程里新旧代码各画一遍、逐字节相同，照 18a。
- 两个死文件（`toonz/scriptengine.cpp`、stdfx 的 `pins.cpp`）这一步不删，列进给所有者的跟进。
- 19a、19b 脚本：钉子除了绑定的行为，还要有一条跑 `.toonzscript` 的端到端测试；脚本控制台面板进人工验收；lupdate 之后 `toonzlib.ts` 逐字节不变要实际跑一次验证（结果可以不提交，写明怎么验的）。
- 19h：演示壳加"Fx"分段（或并进 Scene），与桌面同场景同帧逐字节比对，结果写进报告；GPU、OpenCV 的占位在信息行里显示警告。iPad 的主线程派发器要有测试（至少在 macOS 上用同一份 GCD 代码跑）。
- 新测试程序照例同步 Sanitizers 目标和 `NT_TARGETS`（能在带 Qt 的构建里编的）。
- 节奏：19a 到 19h 连着做，各自提交、各自检查；19b 做完、19e 做完各报一次简短进度（不停）；遇到新的要拍板的问题、输出变化、检查不过才停。19h 做完整体报告并停下。不 push、不合并；`wip/phase2-step17`、`17.1`、`18` 保持冻结。

**决定（2026-12-04，所有者委托主会话拍板）：第 19 步中途的两件事。**
- 已知问题 97（脚本的 `Renderer` 卡死）：修。现状必然卡死，没有现有输出会被改变。单独一个提交；测试取消 DISABLED、钉住输出、给等待加超时；查 `TRenderPort` 其它子类有没有同样漏写 override，只查不改。
- `Iwa_GlareFx` 画光圈的 `QPainter`：文字服务扩成小的 2D 绘图服务，Qt 实现逐调用照搬，桌面逐字节不变；只加辉光实际用到的调用，不设计成通用画布；测试照 18a 新旧同进程各画一遍，另加渲染钉子，A/B 没有覆盖就补。iPad 和无 Qt 构建这一步不做实现，没有服务时按占位处理（不出图、警告一次），列进 iPad 的功能差异和给所有者的跟进（以后用 Skia 还是别的来画、像素与桌面不同是否接受，归所有者）。

**决定（2026-12-12，所有者委托主会话拍板）：第 19 步报告里的几件事。**
- 已知问题 99（图像缓存压缩图像后没有忘掉地址）的修复 6e7707908：保留。与 Windows 分支一致，只在压缩之后才有区别，带改前失败的测试。主会话会告诉所有者，所有者可以否决。
- 占位特效的往返测试比规范形式，不比整个文件的字节：同意。同一程序存两次字节不同，记在已知问题 68（原有行为，不修）。
- `fx_sweep_font_a` 的 A/B 基线重做：同意；原因的记录见 8.104 节。
- `FxHistogramRenderPort::onRenderFinished()` 的漏写：不改，记为已知问题 102。

**进度（2026-12-12，主会话转告）：第 17、17.1、18、19 步的里程碑已获所有者批准，合并推送为 b0ba56c60。** 这是这四步第一次上 Windows、arm64 和 Fedora 的 CI，写这一行时还在跑。第 20 步先盘点（9.15 节），问题 Q20-A 到 Q20-H 待定。

**决定（2026-12-12，所有者委托主会话拍板）：第 20 步。**
- Q20-A、C、D、E、F 按 9.15 节的倾向；拆分 20a 到 20h 同意。
- Q20-C 补充：凡是改用核心版本会改变输出的钩子，一律做成服务，桌面输出不变；清单报给主会话，不自行改输出。
- Q20-B、Q20-G、Q20-H，和 20c 推一次看 Windows CI，归所有者（当天已答复，见下一条决定）。
- 先做 20a 和 20b，报告后停在 20c 之前。
- 20a 查钩子有没有在 `main()` 之前用到时，用测试程序，不启动应用。
- 操作上的硬规矩：启动应用进程必须在沙箱里，见 11.1 节。`popups.ini` 不去改。

**决定（2026-12-12，所有者本人，主会话转告）：第 20 步归所有者的几个问题。**
- **Windows（Q20-B 和 20c 的 Windows CI）**：所有者的原话是"我倾向于在彻底实现 windows 之前先 disable 它的 CI，keep it broken until macOS & iOS are done"。
  - fork 上的 `workflow_windows.yml` 已停用（`gh workflow disable`，文件不动），里程碑也不再触发它。20c 不需要 Windows 验证。
  - Windows 是**目标平台之外**，待 macOS 和 iOS 完成后再定外壳和核心的去 Qt。在那之前构建允许坏着，不为它花工夫，也不盲写 Win32；Windows 的 tnzcore 链不链接 Qt 现在不定。
  - 不删 Windows 的代码分支（`#ifdef _WIN32` 等）和 CMake 里 Windows 的部分；顺手能保持的就保持，保持不了的记进已知问题 103。
  - Q20-A 的新库仍按"定义在另一个库里"做，只是不在 Windows 上验证。
  - Linux 的 CI 不变，仍必须绿。
- **Q20-G**：无 Qt 的 CI job "存在且必须绿"，不加分支保护。第 4 节的判据照此改写。
- **Q20-H 取 (a)**：Phase 2 加一步 20.1，应用的打开、保存、渲染经引擎 API。第 20 步做完后先单独盘点，带问题停下。
- 节奏（主会话定）：20c 到 20h 连着做，各自提交、各自检查；20d 之后发一条简短进度；遇到要拍板的新问题、输出变化、检查不过才停。

**决定（2026-12-13，所有者委托主会话拍板）：第 20.1 步。**
- Q20.1-A (a)、B (a)、D 只算三个入口、E (a)；拆分 20.1a 到 20.1d 同意。
- Q20.1-C 先 (a)：这一步两边各保持现在的输出。应用与 tcomposer 取帧不一致要不要统一（已知问题 104）、瓦片粒子在 gcc 与 clang 下要不要统一（已知问题 105），都是输出变化，由主会话转给所有者，这一步都不动。
- 20.1a 的对照要覆盖 9.16 节表里六项差别的每一项，每项至少一个场景；没有就在参考工程里补。
- 20.1b：接管已有场景的接口放单独的头；"初始化已做好"的用法要有测试证明不会二次初始化，也不会漏掉引擎自己才做的那部分。
- 20.1c、20.1d 各自做完都停一下，简短报告，给出所有者在应用里试的具体步骤；不必等所有者试完再做下一个子步。
- 分支 `wip/phase2-step20.1` 从 61034419d 开；`wip/phase2-step20` 冻结在那里，已被主会话接受。不推送、不合并。

**决定（2026-12-13，所有者委托主会话拍板）：第 21 步。**
- Q21-B、C、D、E、F、G、H 都按 9.17 节的倾向；拆分 21a 到 21g 同意。
- Q21-I：
  - 112（泄漏）：搬的时候顺手修，带测试。
  - 113（插件初始化失败后用已释放的内存）：搬之前单独一个提交修，带测试，清洁剂构建下要能抓到。
  - 111（第 1 列是声音列时拖柄缩短再撤销丢格子）：先在 21a 的驱动里实际复现并钉住现状；复现得了就单独一个提交修（撤销应恢复原样），写进发布说明，**所有者可否决**；复现不了就只登记、不改。
- Q21-A（MVP 的范围）和 9.17 节末尾归所有者的几项，由主会话去问。答复之前先做不依赖范围的 21a（按提议的清单钉）和 21f；到 21b 之前还没有答复就停下等。
- 从 7f998be51 接着在 `wip/phase2-step21` 上做；21a、21f 各自做完发简短报告。不推送、不合并。

**决定（2026-12-13，所有者委托主会话拍板）：21a 报告之后。**
- 已知问题 114、115：搬的时候修，各带一个测试（清洁剂构建下改之前要失败），写进发布说明。116 只登记。
- 已知问题 130：修，单独一个提交，所有者可否决；剪切帧、Each、拷贝帧各写测试去试，有同样毛病的同一提交里修。128、129 只登记并钉住现状，等所有者试过拖动再定。
- 第 21d 步三处有意的小差别（8.121 节）：同意，写进发布说明。
- 第 21 步的报告：接受。132、116 修，各自单独提交，所有者可否决；116 要说明做法和为什么不改变画出的图标。128、129、131、133 只登记并钉住现状，不修，转所有者；撤销后留下空列登记成 134，不改。
- 之后的事（最后一次合并上游、布局 4a 到 9、改名）都归所有者，没有他的答复不开始。
- Q21-A（MVP 的范围）：**暂定按 9.17 节提议的清单做，所有者可改。** 清单里都是任何范围都会包含的基本编辑，以后增减不返工。所以 21b、21c、21d、21e、21g 连着做，不停在 21b 之前。
- 每个子步用 appdrive 的 19 份记录对照新旧应用，必须全部相同，已登记的修复除外。21d 经过所有画图工具，做完单独发报告，并给所有者试用步骤；21g 做完发整体报告，停下。
- **已知问题 122 到 127 六处都修**（2026-12-13，所有者委托主会话拍板；所有者可否决）：都是撤销、重做之后结果不对，正常操作的结果不变。先原样搬完并钉住现状，再修；每处单独一个提交，带一个改前失败的测试，断言“做了再撤销回到原样”和“撤销再重做与直接做相同”；写进发布说明。
- 已知问题 119（Linux 上插件装不上）的修复保留（同上）。118、121 只登记；120 归所有者，不修。
- 虚拟机的全量测试要跑在当时的尖端上，报告写明是哪个提交。

**决定（2026-12-13，所有者委托主会话拍板，所有者可否决）：已知问题 108 修。** 单独一个提交，带测试，写进发布说明。

**决定（2026-12-13，所有者委托主会话拍板，所有者可否决）：第 21 步收尾报告之后。** 收尾（`2ce7c08cc`）接受。收尾时先做了、事后报告的三件都同意：
- 已知问题 135 修（取消后台任务时，同一个任务可能被释放两次）。单独一个提交，带测试。
- 测试 `ACancelWithThreadsIsNoError` 去掉对 `done` 的断言。取消来得晚时渲染可能已经做完，`done` 是真是假取决于时机；测试要证明的“取消不算出错”仍在查。
- 已知问题 136（读声音列的格子时漏内存）只登记，在 `tests/lsan.supp` 里放行，不修。

132 带来的输出变化由主会话单独向所有者说明，保留与否由所有者定。

**决定（2026-12-13，所有者本人，主会话转告）：第 20、20.1、21 步的里程碑。** 批准合并、推送；`nexttoonz/phase0` 现在是 `03aa917bb`。其余等所有者定的事没有答复，清单在 8.125 节；答复之前不开始。

**决定（2026-12-14，所有者本人，主会话转告）：谁来验收。**

- 人工验收不由所有者做，留给真正做动画的 OpenToonz 原用户群，中日韩用户更好。8.6、8.124 节的清单不再是所有者的待办。有直观的进展时仍然叫所有者上手看。
- 界面交互的验收交给主会话，办法是并排对照：官方发行版 1.8.0 和我们的版本做同样的操作，比结果。将来的 AppKit 版用同一套办法。现在就做这套工具，先拿 Phase 2 的应用验一遍。
- 第 10 节和历史记录里“所有者试用”“所有者在应用里试”的旧话，凡是还没做的，都按这一条理解，不逐处改。

**决定（2026-12-14，所有者委托主会话拍板）：并排对照工具（暂名 `tools/sidebyside`）的设计。**

- 黑盒：只经鼠标键盘事件和无障碍接口操作，只经截图和存出的文件观察，对 Qt 版、官方版、AppKit 版一视同仁。
- 两个应用都在沙箱里，各有自己的用户目录和 stuff 副本。官方版的 stuff 从 `/Applications/OpenToonz/OpenToonz_stuff` 只读复制，绝不直接启动官方版去读写真实设置；启动前核实两边实际解析到的路径。
- 操作：菜单和按钮优先按标题找，找不到的用窗口内相对坐标；画布上的落笔和拖动用合成的鼠标事件。同一份脚本喂给两边，窗口尺寸、布局、语言先摆成一致。
- 观察分三层，分别出结果：(a) 画布区域逐像素比；(b) 存出的文件按规范形式比，渲染的帧逐字节比；(c) 每步的整窗截图成对存档并附索引，供模型判读，工具自己不判。
- “有意不同”另立一份清单，报告把差异分成“已登记”和“未登记”。
- 用例先小后大：第一批五条左右，跑通再把 appdrive 的 22 份尽量改写成黑盒版本。
- 先清点可行性，带着问题报告，再写工具。清点的结果在 8.126 节；它对“从哪里驱动”“相对坐标”“帧逐字节比”三点提出了修改，都接受了（下一条决定）。

**决定（2026-12-14，所有者委托主会话拍板）：并排对照的四个问题（8.126 节）。**

- Q-SBS-1 取 (c)：先只做从里面驱动，不要求所有者授任何系统权限；真有需要系统级行为的用例再谈外面那条路。
- Q-SBS-2 取 (a)：专用的三块面板的房间。Q-SBS-3 取 (a)：栅格场景逐字节，带矢量的按边缘容差并登记。Q-SBS-4：Phase 0 末尾的快照当第三方。
- 插进去的动态库只许用系统框架，不含 OpenToonz、Qt 的头，写成硬约束，构建时检查它的包含和链接。它只做三件事：合成输入事件、截窗口图、读无障碍树。读不到的状态一律经存出的文件和截图看，不许为了方便去读应用内部。
- 私有剪贴板、沙箱路径核实、真目录没有新文件，都由工具在每次启动前后自动检查，写进报告。启动之前有一步不成（库没编出来等），就不启动应用。
- 报告每条用例三层各一行，差异分“已登记”“未登记”，附成对截图的索引页。
- “有意不同”分三类登记：上游 1.8.0 到分叉基点之间的改动、Phase 1 认可的渲染变化、Phase 2 的行为修复。未登记的差异一律先当作我们的回归来查，查清再归类。
- 已知问题 128、129 由用户群试用；修不修仍由所有者决定。

**决定（2026-12-14，所有者委托主会话拍板）：并排对照扩到 22 条（结果在 8.126 节“第二批”）。**

- 顺序：先改写会碰到 Phase 2 修复的用例（111、114、115、122 到 127、130、132），再改写其余的。每一处修复，官方版和 Phase 0 的快照要表现出原来的毛病，我们的表现正确，差异登记进“Phase 2 的行为修复”；黑盒下触发不了的写明原因。官方版崩溃是一种结果，附崩溃前最后一步，不打断整轮。
- 上游在 1.8.0 到分叉基点之间改过的、看得见的界面差别逐条登记进“上游改动”，写上提交；查不到的标“未查明”。
- 整窗截图由主会话判读：索引页里三方同一步的图并排，另给一份只含“我们与 Phase 0 快照逐像素不同”的步骤清单。
- 中文界面至少跑一条。带 Shift、Option、Control 的快捷键改走菜单项或工具按钮，覆盖不了的列出来。
- 动态库除那三件事以外允许做的杂事，以 `hands.m` 开头和 `tools/sidebyside/README.md` 里的清单为准：不进程序坞并还回焦点、私有剪贴板、面板不因失活隐藏、按键时告诉窗口键盘在它那里、崩溃时留下调用栈并立即结束。前四件主会话已认可；第五件是“崩溃当作结果”这一条要的。要再加先作决定。

**决定（2026-12-14，所有者委托主会话拍板）：第二批判读之后（结果在 8.126 节“补上的缺口”）。**

- 应当改变画面的命令没有改变画面，直接算失败，不算一致；画面没变的步骤在报告里分三类标出。
- 动态库的第五件杂事（崩溃时留下调用栈并立即结束）认可。
- 读无障碍树不读系统的苹果菜单，只读应用自己的菜单栏项：硬约束，要有检查。
- 已知问题 139 修，单独提交，输出不变，带能复现的测试；记为所有者可否决的修复。
- `fix_114_memory` 旧版的差异可以整条放过，我们的一方要与预期记录逐项核对。

**决定（2026-12-14，所有者本人，主会话转告）：并排对照的里程碑。** `wip/sidebyside`（`698065356`）合并进 `nexttoonz/phase0`，为 `07ea62ca8`，树与分支相同，已推送。CI 全部通过：Linux 三个构建、Sanitizers、Fixture Guard、macOS x86_64、noqt、arm64（arm64 排了几次才轮上机器，之前的都是取消，没有失败）。已知问题 139 的修复和测试 `TlvLevel.ProcessesSavingLevelsOfTheSameName` 第一次在 Linux、Sanitizers、arm64 上编译和运行，都通过。已知问题 140 修不修、139 的修复要不要否决，所有者还没有答复。

**所有者的决定（2026-12-14，所有者本人，主会话转告）：已知问题一律都修。** 原话：“一律都修，没必要等上游反馈——我们的目的是重做一个 next-gen 的实现，而不是当维护者给上游擦屁股”。所以：

- 139 的修复不否决；140 修；此前“只登记、等所有者定”的都修。
- 以后新发现的真毛病（崩溃、丢数据、撤销重做不对、无提示的失败）默认就修，不必再问修不修，事后报告。
- 做法（主会话定）：在 `wip/fix-registered` 上逐条修，一条一个提交，每条带能复现的测试；界面上的问题同时加一条并排对照用例，登记为有意的不同。会改变渲染输出或外观的先列出两种取法和建议，由主会话定，所有者仍可反对。原写“由用户群试过再定”的手感问题（128、129），有明确的错误行为就修，纯属偏好的列出来不动。合并上游、仓库布局、改名、Windows 不在此列。

**决定（2026-12-14，所有者委托主会话拍板；改变输出的各条所有者可反对，主会话逐条转告）：清点表的分类和顺序。**

- 甲、乙照做。乙里的取法：129 按“停留剩下的格子还在”统一；131 直接做就缩短；27 溢出的帧号取 0；2 只还原 `\'`、`\"`，不还原 `\\`。
- 丙一八条（1、5、74、79、91、107、110、120）都修。提交说明和已知问题里写明输出或外观变了什么、哪些基线或钉值跟着改（`Fixtures-Update`），给一个最小的前后对照。改变计算结果的（91、5、1）先确认现在的结果确实是越界读写或错误的产物，不是有人依赖的行为；拿不准的单独报给主会话。
- 丙二：104 取甲（两边把范围当作场景帧）；105 取甲（按 clang 的求值次序分成两句，另三处同样写法的一并改），改完取消 Ubuntu gcc 的单独钉值；18(a) 取甲（自带的随机数）；93 取甲（按场景的声音格式出）；68 取甲（存盘时按编号排）；76 取乙（不装执行器、不修）；90 不做，登记为“不做”并写明理由。104 和 105 各自单独一个提交、单独一批，便于所有者否决时整个撤回。
- 丁不动，44 补“已关闭”的标记。
- 批次：甲 → 丙一里用户最容易碰到的 107、110、120、74 → 乙 → 其余丙一 → 丙二。每批的报告把改变输出的单列。不 push、不合并。

下面保留原文，作为决定的依据。原文里的步号已经按加了第 8 步之后的编号改过。

下面每个问题都写了选项和本稿的倾向。

**图标画副本（已知问题 116 的剩余部分，2026-12-15，所有者委托主会话拍板）。** 子表图标不在主线程上画：重子表会让界面停顿（每层 500 笔，5 层 34 毫秒、20 层 142 毫秒）。改为主线程收集图层并复制，线程画副本；这一段在核心里（`FrameSnapshot`，`toonz/framesnapshot.h`），不依赖 Qt，`icongenerator` 只是调用者，界面换成 AppKit 时原样复用。主线程单次停顿以 30 毫秒为界，图标像素与改前相同。落实时有一处与“复制图像”字面不同：栅格图层不复制整幅图，取快照时直接合成到图标大小的私有缓冲，开销与图像大小无关。每类图像的保证和实测数字见已知问题 116。

**关掉按类型的别名假设（已知问题 145、146，2026-12-15，所有者委托主会话拍板）。** 像素类改用 `memcpy` 读写整数（145）之外，gcc 和 clang 编的全部目标都加 `-fno-strict-aliasing`（146），不逐处追更：旧代码里像素和整数互相强转的地方很多，按标准都是未定义行为。145 的写法不因为加了开关就退回去。

**GLSL 特效的像素只在 Linux 上比（已知问题 15，2026-12-16）。** 主会话给的原则：结果随 GPU 变的场景不在 macOS 上逐像素比，也不靠放大容差过 CI；macOS 上只验证渲得出、不崩、不是空的。

**Q1 桌面 OpenGL 在无 Qt 构建里怎么办。** Phase 1 之后 tnzcore、toonzlib、colorfx、tnzext 里还有交互 viewer 一侧的 GL 代码（画布文档 Q3、Q4 定的是留到 Phase 3）。macOS 有 GL，无 Qt 构建链接它没有问题；iPadOS 没有桌面 GL，带着它就编不过。选项：

- (a) Phase 2 的无 Qt 构建只在 macOS 上做，允许链接 GL；核心在 iPad 上编译等 Phase 3 把 viewer 移到画布之后。最省事，但 iPad 的第一个能跑的核心要等到 Phase 3 结束。
- (b) Phase 2 里，每迁移一个库，就把它的 viewer 一侧的 GL 入口移出核心库，放进一个界面一侧的新库（比如 `tnzglview`，toonzqt、tnztools、toonz 链接它），无 Qt 构建同时不带 GL；Phase 2 结束时核心单测在 iPad 模拟器里通过。多出来的工作主要是拆文件，粗估两到四周，没有细算。
- (c) 无 Qt 构建用源文件清单把带 GL 的文件排除出去，不移动；混在同一个文件里的 GL 代码用条件编译隔开。比 (b) 省事，但条件编译会留在代码里，到 Phase 3 再清。

倾向 (b)：所有者的第一个目标就是 x86_64 macOS 加 iPadOS，"核心在 iPad 模拟器里跑"是 Phase 2 最有意义的里程碑；这些 GL 入口在 Phase 3 本来就要离开核心，提前挪位置不算浪费。

**Q2 核心头里的 Qt 便利接口和翻译怎么处理。** 两件相关的事：

- 便利重载（`TFilePath(QString)` 之类）：(a) 第 6 节的内联适配，由界面一侧的宏打开；(b) 单独的 `*_qt.h` 适配头，界面机械地加 include；(c) 直接删掉，界面显式转换。倾向 (a)，波及最小，适配集中。
- 核心产生的、给用户看的文字（样式名、参数名、格式属性名）：(a) 核心只产生源文本加上下文，界面用 `QCoreApplication::translate` 翻译；核心里用一个与 `QT_TRANSLATE_NOOP` 同名的标记宏，lupdate 照样能提取，现有 .ts 文件和译文不变；iPad 以后自己决定怎么翻；(b) 核心带一个自己的翻译查表，读 .qm 文件；(c) 核心只给不翻译的英文。倾向 (a)。

**Q3 QtScript 绑定。** 计划写的是"Phase 2 变为可选编译"，脚本引擎的长期选择在 Phase 2 末。选项：(a) 绑定移出 toonzlib，成为单独的库，桌面默认编、无 Qt 构建不编，引擎仍是 QtScript，到 Phase 3 合并 Qt6 时再定换什么；(b) Phase 2 里就换掉 QtScript（QJSEngine、QuickJS 等）。倾向 (a)：换引擎会改变脚本的行为，和去 Qt 的"行为不变"目标冲突，应当单独做。

**Q4 Preferences。** 核心里有约 100 处读设置。选项：(a) 核心经一个注入的键值存储接口读写，桌面实现放在 toonzqt、仍用 QSettings，用户的 preferences.ini 一个字节都不变；tcomposer 与 iPad 各有自己的实现；(b) 核心自己读写 INI 文件，必须与 QSettings 的 INI 方言（转义、`@Variant`、编码）逐字兼容，风险高；(c) `Preferences` 整个移到 toonzqt，核心需要的值由调用方显式传入。倾向 (a)，并在第 15 步用改动前后的 preferences.ini 逐字节对照验收。(c) 更干净，但要改的调用点多，可以作为 (a) 之后的逐步收缩。

**Q5 文字、字体和 QImage。** 核心里用 QPainter 往栅格上写字（片头板、帧号）、用 QRawFont 取字形（字体关卡）、文字特效用 QFont。选项：(a) 注入的文字与字体服务，桌面实现继续用 Qt、放在界面一侧，桌面像素逐位不变；iPad 实现走 CoreText；(b) 改用 Skia 的文字（已经是依赖），各平台一致，但桌面的文字像素会变，要像 Phase 1 那样出对照图给所有者看。倾向 (a)：Phase 2 的原则是行为不变；(b) 可以以后作为外观改进单独做。

**Q6 ffmpeg 在桌面上的形态**（计划待定事项之一）。选项：(a) 编解码服务接口的桌面实现保留外部 ffmpeg 进程，行为不变；(b) 改为链接 libav。倾向 (a)：(b) 带来许可证（GPL/LGPL 组件）和打包的问题，而 iPad 反正要另写 VideoToolbox 的实现，接口定下来以后桌面随时可以换。LZO 不在此列，直接链接（`thirdparty/lzo` 已在树里）。

**Q7 Phase 2 在界面一侧做到哪里为止。** 计划的完成判据有"桌面 Qt UI 通过引擎 API 调用核心"，工作项有"把 GUI 里约 25k 行编辑命令搬进库"。按字面，这意味着 `TApp::instance()` 的 2,388 处调用都要经过引擎 API，工作量很可能超过 Phase 2 的其余部分之和。选项：(a) 照计划全做；(b) Phase 2 只要求 tcomposer、tconverter、tcleanupper 和应用的"打开、保存、渲染"入口经引擎 API，命令只搬 iPad MVP 需要的那部分（cell、column、level 的基本编辑），其余放到 Phase 3 和 viewer 上画布一起做；(c) Phase 2 不搬命令。倾向 (b)，并相应修改计划里 Phase 2 的完成判据。

**Q8 无 Qt 构建的 CI job 什么时候加、加在哪。** 计划写"在 Linux 与 macOS 上编译并跑单测"。选项：(a) 下一次推送时在 macOS x86_64 的 workflow 里加一个 job（配置 `WITH_QT=OFF`，几十个编译单元，一两分钟）；Q1 选 (b) 时再加 iPad 模拟器；Linux 不加；(b) Linux 和 macOS 都加；(c) 到 Phase 2 末尾再加。倾向 (a)：符合"先做 x86_64 macOS 和 iPadOS"的平台重点；Linux 的全量构建和清洁剂 job 已经覆盖了 Linux 上的编译，无 Qt 构建在 Linux 上本机虚拟机里测过（第 8 节）。

**Q9 不带 Qt 时，Apple 以外的平台上帧字母怎么排序（第 4 步发现，2026-11-18 起待定）。** `TFrameId` 的字母（`pippo.0001a.tzp` 的 `a`）原来按 `QString::localeAwareCompare` 排序，它决定同一帧号下带字母的帧在关卡里的先后。Qt 在 macOS 上调用 CoreFoundation 的 `CFStringCompare`，第 4 步在 Apple 平台上直接做同一个调用，所以 macOS 和 iPadOS 上逐位相同，也不需要 Qt。在 Linux 上 Ubuntu 的 Qt 用 ICU 的排序规则，在 Windows 上用 `CompareStringEx`；第 4 步在这两个平台的 Qt 构建里仍然问 Qt，行为不变。问题在于核心最终不链接 Qt 之后（第 20 步），这两个平台怎么办；现在只有 Linux 的无 Qt 构建（本机虚拟机，不在 CI 上）用 C 库的 `wcscoll` 临时顶着。选项：(a) Linux 链接 ICU、Windows 调用 `CompareStringEx`，与今天逐位相同；(b) Windows 调用 `CompareStringEx`（与 Qt 相同），Linux 改用 C 库的排序，只有大小写或重音不同的字母顺序可能与今天不同；(c) 所有平台都改用一个固定的、与语言环境无关的顺序，各平台一致，但 macOS 上带字母的帧顺序会变。倾向 (b)：Linux 目前只是 CI 测试床（D5），为它多一个 ICU 依赖不划算；(a) 留到 Linux 成为产品目标时再说。不影响现在的任何一步，第 20 步之前定即可。（2026-11-18 已定，取 (b)，见本节开头。）

---

## 11. 风险与未验证事项

- **Windows 的声音输出仍在 tnzcore**（第 13e 步的决定）。`tsound_nt.cpp`（WinMM）不用 Qt，作为 Windows 的内置后端留在核心里，经与 Qt Multimedia 相同的接口注册；13e 改它是盲改（只把类改成接口的实现、删掉录音部分），只有 Windows 的 CI 能编。分叉（第 20 步之后）时再搬。
- **应用本身没有自动测试。** golden 和单测覆盖的是 tcomposer 和库；线程、Handle、Preferences 这几步改的是应用每天都走的路径，只能靠人工验收。第 9、10、15、16、17 步在合并前都要所有者在应用里试用。
- **std 与 Qt 的细微语义差别。** 字符串：无效 UTF-8 的替换字符、大小写不敏感比较（QString 用 Unicode 大小写折叠）。路径：`QDir::cleanPath` 的规则、大小写不敏感的文件系统。时间：`QDateTime` 的时区与夏令时。线程：`QThreadStorage` 在线程退出时析构，`thread_local` 的析构顺序不同；线程优先级（Qt 在 macOS 上设 QoS）。容器：`QHash` 的遍历顺序。这些都要靠差分测试逐一钉住，不能靠读代码。
- **头文件改动的波及。** 第 1 步一个互斥锁改了 68 个源文件，其中界面 27 个；而且第一次只在 macOS 上编译，Linux 上又查出 14 个文件要改（一处只在 Linux 编译的代码，13 处间接包含），每一步都必须在 Linux 虚拟机里全量编译一次。字符串和路径那几步的波及会大一个量级；第 6 节的适配能减少，但减不到零。界面文件只在本机和 CI 的全量构建里编译，Windows 只在 master 上跑 CI。
- **Windows 从第 20 步起不再验证。** 所有者 2026-12-12 决定停用它的 CI，允许构建坏着；待 macOS 和 iOS 完成后再定外壳和核心的去 Qt（第 10 节；已知会坏的地方在已知问题 103）。
- **Windows 是盲改的。** 第 1 步改了三个只在 Windows 上编译的文件（avi、mov、3gp 的读写器），本机和 Linux 都编不到。D5 里 Windows 的产品地位待定，CI 的 Windows workflow 只在 master 上跑，这些文件可能长期没人编译。第 6a 步把 Windows 的 `TFileStatus` 也改了（仍由 `QFileInfo` 填，搬进 `tsystem_qt.cpp`，去掉了提前退出），同样没有编译过。
- **OpenGL 退路在多线程下不确定，还会崩溃**（已知问题第 26 条，第 1 步验证时发现）。用 `NEXTTOONZ_VECTOR_RASTERIZER=gl` 加 `-nthreads 8` 渲染，同一个构建两次的结果不同，`vector_cmapped_fx` 间歇段错误；改动前的构建也一样。默认的 Skia 路径在 8 线程下确定。它的后果是：碰线程的步骤在 GL 退路上只能做单线程对照。
- **`TRenderer` 的等待方式**（第 5 节"线程"）：桌面靠"等的时候处理事件"保持响应。新的派发器接口要保留这个能力，否则界面会在渲染时冻结；只有人工能验证。
- **arm64 没有跑过。** 第 1 步在 x86_64 macOS、x86_64 Linux 和 x86_64 的 iPad 模拟器上测过；arm64 只编译链接过（iPad device 模式）。
- **CI 没有跑过第 1 步。** 分支没有推送。macOS arm64、Ubuntu gcc、Fedora 三个 job 本机没有对应的环境（Linux 虚拟机是 Ubuntu 24.04 的 clang 清洁剂构建）。
- **无 Qt 构建仍然要求全部第三方库。** 它走同一个顶层配置，TIFF、Boost、SuperLU 等都要找到（OpenCV 从第 20g 步起不要），`superlu41` 也会编译，虽然第 1 步的那 10 个文件一个都不用。iPad 构建时第三方库的来源是另一回事（Phase 1 的 Skia 用的是预编译包），本稿没有设计。
- **第一个改变运行时行为的改动**（6a，`TFileStatus` 去掉"没有 `QCoreApplication` 就当不存在"的检查）。只有在应用对象建立之前的调用会看到不同的结果：以前一律"不存在"，现在是真实状态。6a 的"做成的样子"逐个列了这些调用和判断；自动测试覆盖不到应用自己的启动路径（便携模式、首次运行、stuff 目录缺失时的创建），列成了人工验收清单，到里程碑时交给所有者。Phase 2 的发布说明要提这一条。实测（lldb，macOS 的 6 个程序）应用、tcomposer、tcleanup 和农场的两个程序在应用对象之前一次都不问；受影响的只有 tconverter，它在 macOS 和 Windows 上根本不建应用对象，6a 之前在这两个平台上什么都转不了，之后能用了。
- **要跟进的两个决定。** Q4（设置存储收缩到哪一步、iPad 存在哪）和 Q5（各平台文字像素不一致、要不要改用 Skia 文字）是按"行为不变"先做的，所有者要求跟进，分别在第 15 步和第 18 步做完时回到所有者；计划的待定事项表里各有一行。
- **GL 退路搬家以后的验证。** 第 8 步之后，离线渲染的 GL 退路要由 tcomposer 链接 `tnzglview` 才有；Phase 1 以来用它证明"OpenGL 路径逐位不变"的那套对照（画布文档 8.1 节）从此只在链接了它的程序里能做。
- **定义在别的库里的成员函数**（第 6 节的补充）。`tfilepath_qt.cpp` 原来在 tnzcore 里，第 20c 步搬进了 `tnzqt`。在 macOS 和 Linux 上，一个类的成员定义在另一个动态库里没有问题；在 Windows 上 `TFilePath` 整个类是 `__declspec(dllimport)` 的，成员必须从 tnzcore 的 DLL 导出，搬走就链接不上。那时要么给这几个成员单独去掉导入标记，要么在 Windows 上把它们留在一个链接 Qt 的小库里。Windows 的地位待定，记下，不在现在处理。**2026-12-12 补充**：用 clang 以 MSVC 为目标试编，在另一个库里定义这些成员能得到正确的导出名（有警告），内联反而不行；没有链接、没有用 MSVC 试，见 9.15 节和 Q20-A。
- **无 Qt 构建里内容历史的日期**（8d-0）：Qt 构建照旧用系统语言环境的月份名；无 Qt 构建用英文月份名，只在英文语言环境下与桌面相同，存进关卡和场景的历史记录会不同。iPad 壳要不要按语言环境写，到 iPad 时再定。
- **`qWarning` 换成了 `fprintf(stderr, ...)`**（第 4 步，`tfilepath.cpp` 的四处警告）。在默认的 Qt 消息处理下两者都写到标准错误；Qt 在 macOS 上没有控制台时会改写系统日志，这几条警告在应用里因此可能换了去处。只是警告，不是行为。
- **iPad 上线程优先级尚未按 QoS 调整**（第 9 步，Q9-C）。线程池的优先级照 `QThread::setPriority` 在 macOS 和 Linux 上的映射做，桌面的调度行为不变；iPadOS 上照样走 pthread 的调度参数，没有按 Apple 建议的 QoS 类设定。要不要改、改成什么，iPad 壳的性能调优时再定。
- **`tundo.h` 的临时例外**（第 10h 步，第 6 节）。`TUndo` 在两种构建里虚表不同，`TUndoManager` 只在 Qt 构建里有。同一个构建里所有编译单元看到的一样，所以没有 ODR 问题；风险在于有人照这个模式在别的头里也加条件，或者第 16 步忘了去掉。缓解：头里醒目注释、`#error` 拦住宏不一致的编译单元、迁移表第 16 步写明要移除。
- **工作量。** 计划给 Phase 2 估的是 6 到 9 人月；第 7 节的 21 步里，第 9、10、16、17、21 步各自可能就是几周。Q7 的选择对总量影响最大。

---

## 12. 附录：泄漏 Qt 的公共头

第 1 步之后，八个核心库的编译单元里经各个头碰到 Qt 的数量（一个编译单元可以经多个头碰到）。"直接包含"是编译单元自己包含 Qt 的头。

| 头 | 编译单元 | 头 | 编译单元 |
|---|---|---|---|
| `tfilepath.h` | 419 | `toonz/tstageobject.h` | 25 |
| `tconvert.h` | 301 | `toonz/scriptbinding.h` | 23 |
| `timagecache.h` | 225 | `toonz/sceneproperties.h` | 16 |
| `tundo.h` | 208 | `toonz/tcenterlinevectorizer.h` | 16 |
| `tnotanimatableparam.h` | 195 | `tmsgcore.h` | 13 |
| `trasterfx.h` | 193 | `orientation.h` | 13 |
| `tstream.h` | 181 | `tcacheresource.h` | 11 |
| `tcolorstyles.h` | 154 | `toonz/txshsoundlevel.h` | 11 |
| 直接包含 | 132 | `tcontenthistory.h` | 9 |
| `toonz/txshlevel.h` | 85 | `toonz/txshsoundcolumn.h` | 9 |
| `tsystem.h` | 84 | `tthread.h` | 8 |
| `timage_io.h` | 67 | `toonz/imagestyles.h` | 8 |
| `toonz/imagemanager.h` | 58 | `toonz/txsheethandle.h` | 8 |
| `toonz/txshsimplelevel.h` | 57 | `tsound_io.h` | 7 |
| `toonz/txshcolumn.h` | 48 | `tipc.h` | 7 |
| `toonz/preferences.h` | 40 | `toonz/tscenehandle.h` | 7 |
| `tfxattributes.h` | 39 | `toonz/scriptbinding_files.h` | 7 |
| `ext/plasticskeleton.h` | 28 | `image/ffmpeg/tiio_ffmpeg.h` | 7 |
| `ext/plasticskeletondeformation.h` | 28 | `toonz/ttileset.h` | 6 |
| `tsimplecolorstyles.h` | 27 | `tiio.h` | 26 |

第 1 步之前排第一的 `tthreadmessage.h`（470）和 `tpalette.h`（140）、`tstroke.h`（76）、`tgldisplaylistsmanager.h`（13）已经不在表里：它们自己不再包含 Qt，包含它们的编译单元仍可能经别的头碰到 Qt。一共有 122 个头在第 1 步之前是泄漏者。

### 11.1 操作须知：启动应用进程必须在沙箱里（硬规矩，2026-12-12 起）

**规矩。** 任何会启动应用进程的操作（手工运行、lldb、sample，也包括 tcomposer、tcleanup、tconverter），都要先把 stuff 目录指到沙箱，启动前确认解析到的 profiles 不在 `/Applications/OpenToonz/OpenToonz_stuff`，改名（8.128 节）以后也不在 `/Applications/NextToonz/NextToonz_stuff`。做不到就不启动，改用测试程序。所有者自己上手试不受这条限制。

**为什么。** 构建出来的应用包里，`Contents/Resources/SystemVar.ini` 指向所有者正在用的 `/Applications/OpenToonz/OpenToonz_stuff`，而 OpenToonz 一启动就重写那里的设置。两次出过问题：
- 2026-12-12 为了下断点，直接用 `lldb -b … -- …/OpenToonz.app/Contents/MacOS/OpenToonz` 启动，没有给 `-TOONZROOT`。断点没有停住，`alarm` 只结束了 lldb，应用留了下来。`preferences.ini`、`popups.ini` 和个人房间列表被重写；前后对照 11 月 19 日的副本，只有 `popups.ini` 里启动窗口的一个坐标不同，不能确定是不是这次造成的。
- 测试 `cli_tcleanup` 里已知问题 64 的用例，从第 11.2c 步起在 macOS 上每跑一次，就往真实目录的 `toonzfarm/tcleanup.log` 追加几行（这个用例要看 tcleanup 能不能找到自己应用包里的 `SystemVar.ini`）。现在它在自己的应用包里跑一份 tcleanup 的副本，指向测试的 stuff 副本。

**怎么做。** 一律经 `tools/sandbox/run_app.py`（macOS）：

```
tools/sandbox/run_app.py -- build/dev/toonz/sources/toonz/NextToonz.app/Contents/MacOS/NextToonz [参数]
tools/sandbox/run_app.py --lldb "breakpoint set -n main" --lldb run -- <程序> [参数]
tools/sandbox/run_app.py --timeout 0 --guard-only -- ctest …
```

- 它自己建一份 stuff 的副本，经 `-TOONZROOT` 或 `SystemVar.ini` 交给程序，并打印 profiles 的位置；`--stuff` 指到真实目录、或命令行自带 `-TOONZROOT` 时拒绝启动。
- 真正的保证不靠参数：程序在 `sandbox-exec` 下跑，系统拒绝它和它启动的一切（包括 lldb 下的程序）写 `/Applications/OpenToonz`、`/Applications/NextToonz` 和应用包的 `SystemVar.ini` 指到的目录。启动前先试一次，确认确实写不进去。
- 到时间或结束后，连同 lldb 留下的程序一起结束。时限默认 600 秒；`--guard-only` 默认不限（2026-12-25 起），因为整套 ctest 会超过它，被杀时看起来像内存不够：ctest 退出码 137，却没有失败的测试。命令里仍写明 `--timeout 0`。
- **用户的 `~/Library` 也不动**（2026-12-13 起）。stuff 沙箱管不到 `~/Library/Caches/OpenToonz`：应用在那里给未命名的场景建 `temp/untitled<N>`，每个渲染进程用自己的进程号建一个图像缓存目录。到那天为止，自动操作和测试在那里留下了约 950 个空目录，没有删。现在脚本给程序一个自己的用户目录（`CFFIXED_USER_HOME`，缓存、崩溃报告、Documents 都在里面，结束后删掉），同时拒绝它写真实的 `~/Library/Caches/OpenToonz` 和 `~/Library/Application Support/OpenToonz`；`--guard-only` 也一样。改名以后两个名字都拒绝，连同 `~/Documents`、`~/Desktop` 下两个名字的项目文件夹；给程序的用户目录里放两个空的 `OpenToonz` 项目文件夹，代替真的（8.128 节）。
- 测试自己会建 stuff 副本，用 `--guard-only` 只加写保护；本机的全量 ctest 都这样跑：`tools/sandbox/run_app.py --timeout 0 --guard-only -- tools/full_run.sh --skip-appdrive`，appdrive 另外跑（它自己有沙箱，不能套两层）。
- 它管不到绕过它直接启动的情况。要连这种情况也堵住，得让开发构建的 `SystemVar.ini` 默认不指向真实目录；那会改变所有者直接打开构建产物时用的设置，没有做。

### 11.2 操作须知：这台 Intel iMac 的 Homebrew 包不要升级（2026-12-13 起）

**规矩。** 不要在本机跑 `brew upgrade`，也不要装会连带升级已有包的东西；装新包前先用 `brew install --dry-run` 看它要动什么。（决定，2026-12-13，所有者委托主会话拍板。）

**为什么。** Homebrew 从 2026 年 9 月起不再给 Intel 出预编译包。升级就要从源码编（cmake 半小时，OpenCV 后面还有 Qt 6 和 VTK），而且库的版本一变，本机的测试结果也可能跟着变。

**CI 怎么办。** `macos-15-intel` 的两个作业用 `ci-scripts/macos/brew_install.sh`：把 homebrew-core 固定在 2026-08-23 的提交，装那时的官方预编译包。有包要从源码编时，脚本马上停下报错。这个脚本只给 CI 用，在本机会拒绝运行。以后要加一个包，先确认它在那个提交里有 Intel 包。
