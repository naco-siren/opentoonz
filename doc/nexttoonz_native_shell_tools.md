# 原生壳要承载现有工具，得实现什么

第三阶段第 7、10 步之后的清点（2026-12-26），给排 AppKit 壳的工期用。只有清单，没有代码。UIKit 壳要的东西相同，不同的地方单独注明。

**进展（2026-12-26）：走了乙路，工具库已经拆开。** 全部工具都在不带 Qt 的 `core/tnztools` 里（文字工具最后一个进去，见 6.4）；选项条等留在 `toonz/sources/tnztoolsqt`。做了什么、与原计划不同的地方见第 6 节。第 1 到 5 节是动工之前的清点，数目没有再改。

相关文档：画布与工具的设计见 [nexttoonz_phase3_canvas.md](nexttoonz_phase3_canvas.md)。

---

## 1. 结论

**挡在最前面的不是壳，是工具库自己还是一个 Qt 库。** 工具的绘制、拾取、输入事件、右键菜单都已经不带 Qt 和 OpenGL，壳照接口实现就行，合计估 1,500 到 2,000 行。可是 `tnztools` 仍然链接 Qt 的 Core、Gui、Widgets 和界面库 `toonzqt`，原因与绘制无关：选项条、选区、剪贴板、信号槽、`tr()`。

所以有两条路：

| 路 | 做法 | 壳何时能用上工具 | 代价 |
|---|---|---|---|
| 甲 | AppKit 应用先链接 Qt，只用它的非界面部分，不开 Qt 窗口 | 第 3 节做完就行 | 应用包里带着 Qt；要让 Qt 的事件循环跟着 AppKit 走，否则排队的信号和 `QTimer` 不动；`toonzqt` 也被带进来。iPadOS 走不通 |
| 乙 | 先把 `tnztools` 拆成不带 Qt 的工具库和留在 Qt 应用里的选项条 | 第 4 节做完之后 | 第 4 节的活，但 UIKit 壳同样需要，做一次两边用 |

**建议走乙。** 甲省下的只是时间差：为它写的事件循环衔接以后要扔掉，而第 4 节的活一件也少不了。乙可以和壳并行：壳先接第 3 节里与工具无关的部分（视图、输入、文字），工具库同时拆。

规模的口径：“现有行数”是 Qt 应用里对应代码的实测行数；“估计”是照着它判断的，没有试写过。

---

## 2. 已经有的，不用再写

| 是什么 | 在哪 |
|---|---|
| 不带 GL 的画面：场景、背景、相机框、安全框、规格框 | `toonz/viewer/viewerpicture.h`，演示壳在用 |
| 工具的画笔 `TToolPainter`、拾取 `TCanvasHitTester` | `core/toonzlib` |
| Skia CPU 画布 | 演示壳在用；macOS 上由单元测试覆盖 |
| 文字服务的 CoreText 实现（618 行） | `toonz/sources/tnzapple/ttextservice_apple.cpp`，macOS 与 iOS 共用 |
| 回到主线程执行（GCD） | `core/tnzcore/include/tgcddispatcher.h` |
| 当前对象的句柄，不带 Qt 的一套 | `T…HandleCore`，在 `core/toonzlib` |
| 编辑命令和它们的撤销 | 第 10 步，`TCellCmd`、`TColumnCmd`、`TLevelCmd`、`TDrawingCmd`、`TKeyframeCmd`、`TSheetCmd`、`TSubsheetCmd`、`TStageObjectCmd` |
| 撤销历史 | `tundo.h`，不带 Qt |

---

## 3. 壳要实现的

### 3.1 工具看见的视图：`TToolViewport`

`toonz/sources/include/tools/toolviewport.h`。29 个必须实现的函数，另有 3 个带默认值的（视图矩阵、3D 视图矩阵、相机框），前两个实际上也必须给。Qt 应用里由 `SceneViewer` 实现。

| 组 | 函数 | 现有行数 | 估计 |
|---|---|---|---|
| 坐标 | `getPixelSize`、`getDevPixRatio`、`getViewMatrix`、`winToWorld`、`worldToPos`、`getDpiScale`、`getGeometry`、`getCameraRect` | 约 170 | 120 |
| 刷新 | `invalidateAll`、`GLInvalidateAll`、`GLInvalidateRect`、`invalidateToolStatus`（名字里的 GL 只是历史，与 OpenGL 无关） | 约 70 | 50 |
| 移动视图 | `pan`、`zoom`、`rotate` | 约 150 | 100 |
| 拾取 | `pick`（用 `TCanvasHitTester` 重画一遍工具）、`posToColumnIndex`、`posToColumnIndexes`、`posToRow` | 约 120 | 120 |
| 读像素 | `readPixels`：取色器要。CPU 画布直接读那块栅格 | 11 | 20 |
| 参考线、镜像 | `getHGuide…`、`getVGuide…`、`getIsFlippedX/Y` | 约 20 | 20；第一版可以返回没有 |
| 3D 视图 | `is3DView`、`rotate3D`、`projectToZ`、`get3dViewMatrix` | 约 60 | 第一版返回“不是 3D” |
| 焦点、输入法 | `setFocus`、`resetInputMethod` | 约 30 | 30 |

逐列、逐行拾取（`posToColumnIndex` 一组）用核心的 `Stage::Picker`，按图像算，不用 GL。它认矢量、栅格、Toonz 栅格三种图像，网格图层点不中，Qt 应用也是这样。

### 3.2 工具画的东西

| 是什么 | 要做什么 | 估计 |
|---|---|---|
| 次序和坐标 | 场景画完之后画工具：先判断要不要画（工具停用但图层只读时也画），再叠上“视图矩阵 × 工具矩阵 × 图层 DPI”。现在写在 `SceneViewer::drawOverlay` 里，约 70 行 | 60；更好的做法是搬进核心，两个壳共用 |
| `TToolPainter::Shell` | 4 个函数。`drawText`、`textWidth` 必须有，量法是大写字母 7 个单位高；`drawImage`、`drawStroke` 只在样式没有画布画法时才被调用，不实现就不画。Qt 应用的实现共 150 行 | 60 |
| 取色器 | 画完之后要给 `T_RGBPicker` 补一次 `onImageChanged()` | 几行 |

### 3.3 输入

`toonz/sources/include/tools/toolevents.h`，两个结构：`TMouseEvent`、`TKeyEvent`。

| 是什么 | 注意 | 现有行数 | 估计 |
|---|---|---|---|
| 指针 | 位置有两份：`m_pos` 是左下角原点的设备像素，`m_mousePos` 是左上角原点的逻辑像素。还要压感、按下的键、是哪个键引起的、是不是数位笔 | 60 | 80 |
| 高频点 | 数位笔一次给出的多个点逐个送（`m_isHighFrequent`）。AppKit 要关掉事件合并；UIKit 用 `coalescedTouches` | — | 40 |
| 按键 | 键码用 Qt 的数值，壳要一张对照表；粘贴是单独的标志加剪贴板文字，换行写成 `\r` | 75 | 120 |
| 派发 | 按下、移动、抬起、双击、右键、进入、离开，以及“没收到抬起就先补一次”“拖动中不换工具”等规矩。`SceneViewer` 的 `onPress/onMove/onRelease` 已经只认 `TMouseEvent`，但里面混着擦洗时间轴、预览子相机、对比快照 | 约 450 | 200，建议抽成核心里的一个类 |
| 临时换工具 | 按住空格平移、按住键换工具、松开恢复（`storeTool`、`restoreTool`） | 约 180 | 80 |
| 输入法 | 文字工具的 `onInputText`，组字串、已定串、替换范围 | 20 | AppKit `NSTextInputClient` 约 150；UIKit 用 `UITextInput`，更多 |
| 滚轮与触控板手势 | 平移、缩放、旋转 | 约 260 | 100 |

### 3.4 光标

`getCursorId()` 返回整数，`tools/cursors.h` 里约 60 种，另可叠加装饰（反相、自由手等标记）。Qt 应用的对应在 `cursormanager.cpp`（311 行，读图标资源拼成光标）。AppKit 照样要一张表加一段拼图，估 200 行；图标资源现成。iPadOS 没有光标，跳过。

### 3.5 右键菜单

`TToolMenu`，5 个函数。Qt 应用的实现 30 行。AppKit 用 `NSMenu`，估 60 行，前提是有命令表：`addCommand` 给的是命令的编号，文字、图标、快捷键由应用提供。只有 4 个工具用到。

### 3.6 应用对象和句柄

`TApplication`（`core/toonzlib/include/toonz/tapplication.h`）：15 个取句柄和当前样式的函数，加上壳自己持有的那套句柄，估 200 行。但工具现在拿的是带 Qt 的 `TApplicationQt`，见 4.2。

### 3.7 编辑命令的上下文

`TXsheetCmdContext`：8 个句柄加 13 个回调。回调都可以不给，命令照样执行；不给的后果如下。

| 回调 | 不给会怎样 | 第一版 |
|---|---|---|
| `canDeleteColumns` | 删列不问，引用它的表达式失效 | 不给 |
| `dropCellSelection`、`dropSelection`、`selectCells`、`moveCellSelection`、`selectColumns`、`moveColumnSelection`、`moveKeyframeSelection` | 撤销之后选区停在旧位置，可能指向已经不在的单元格 | 有摄影表界面时必须给；只有画面时不用 |
| `contentsMoved` | 折叠、展开子摄影表后，表达式里的名字不跟着改 | 有函数编辑器时给 |
| `subsheetClosed`、`iconsChanged` | 缩略图不更新 | 有缩略图时给 |
| `drawingChanged`、`currentImageChanged` | 撤销新建的帧之后，工具还拿着旧图 | **必须给** |

估 100 到 150 行。Qt 应用的在 `tapp.cpp`。

### 3.8 选项条

工具的参数在 `TPropertyGroup` 里（`getProperties()`），壳遍历它建控件：开关、滑块、数值、下拉、按钮、曲线。改了之后调 `onPropertyChanged(name, addToUndo)`。

Qt 应用的选项条共 6,513 行（`tooloptions` 与 `tooloptionscontrols`），大头是各工具自己的排版和联动。原生壳先做通用的一种：按属性顺序排，估 600 到 900 行，所有工具都能用，只是不如原来紧凑。再按需要给选择工具、动画工具、文字工具专门的面板。

### 3.9 服务

设置目录、标准文件夹、主线程派发、文字、日志、错误提示、界面文字的翻译。演示壳已经设了前三样。工具另外会问用户（`DVGui::question` 一类），在乙路里要变成接口，见 4.2。估 200 行。

### 3.10 合计

| | AppKit | UIKit 另加或减 |
|---|---|---|
| 视图、绘制、输入、光标、菜单、应用、上下文、服务 | 约 1,900 行 | 减光标，加触控笔与输入法 |
| 通用选项条 | 600 到 900 行 | 可共用逻辑，控件另写 |

---

## 4. 工具库要先去掉的 Qt（乙路）

`toonz/sources/tnztools` 加 `include/tools`：90 个 `.cpp`，其中 38 个除了 `tr()` 和 `getApplication()` 以外已经没有 Qt 的名字。

### 4.1 直接留在 Qt 应用里的

不改写，挪到界面一侧的库：

- `tooloptions`、`tooloptionscontrols`（含头文件 6,513 行）
- `cursormanager`、`screenpicker`
- `plastictool` 和 `typetool` 里各自的选项面板

难点在接口方向：`TTool::createOptionsBox()` 现在由工具自己建 Qt 控件，要倒过来，由选项条按工具的名字来建。**小到中。**

### 4.2 要换成不带 Qt 的

| 是什么 | 规模（实测） | 怎么换 | 工作量 |
|---|---|---|---|
| `getApplication()` 返回带 Qt 的句柄 | 640 处。用得最多的是当前工具 112、当前图层 75、摄影表 71 | 返回类型改成 `TApplication`，多数调用不用动；接信号的要改（下一行） | 中 |
| 信号槽 | 选项条以外约 20 处 `connect`，在填充、三种画笔、几何、动画、Plastic、取样式这几个工具里；`Q_OBJECT` 在工具一侧约 12 个类 | 句柄核心已有不带 Qt 的监听方式 | 中 |
| `ToolHandle` | 270 行 | 照其余句柄的做法分出 `ToolHandleCore`；`QString` 换掉 | 小 |
| 选区：`TSelection`、`TSelectionHandle`，在 `toonzqt` | 310 行，被 15 个文件用 | 命令注册（`enableCommand`）连着 Qt 的命令表，要拆成“选区”和“选区支持哪些命令” | **中，牵涉最广** |
| 剪贴板 | `strokeselection`、`rasterselection`、`typetool`、`plastictool`、`hookselection`，约 60 处 | 仿照编辑命令：数据类留在核心，放上和取下剪贴板由界面做。与 Qt 应用互相粘贴的格式要不要保持，得定 | 中 |
| `tr()` | 633 处 | 已有 `uiText()` 和提取工具，机械替换 | 中，量大但简单 |
| 对话框：`DVGui::…`、`QMessageBox` | 13 个 `.cpp` | 一个提问接口 | 小 |
| 文字工具 | `typetool` 与 `typetooltext` 共 3,310 行，用 `QPainterPath`、`QTextDocument` 取字形轮廓和排版，还有自己的编辑窗口 | 字形轮廓换 CoreText；排版要重写，结果不会与 Qt 逐像素相同 | **大，单独立步** |
| 全彩画笔的笔尖 | `bluredbrush` 用 `QImage`、`QPainter`、`QRadialGradient` 画软笔尖，三个工具共用 | 自己算径向渐变和叠加，可以要求逐像素相同 | 中 |
| 动画工具里的矩阵 | `edittoolgadgets` 用 `QPointF`、`QTransform` | 换 `TPointD`、`TAffine` | 小 |
| 零散的容器、计时、设置 | `QMap`、`QList`、`QSet`、`QElapsedTimer`、`QSettings` | 标准库 | 小 |

### 4.3 建议的次序

1. `ToolHandle` 分出核心，`getApplication()` 改类型。
2. 选区和剪贴板。
3. 选项条倒过来，挪出库。
4. `tr()`、信号、零散类型。做到这里，除文字工具和三个用软笔尖的工具外都能不带 Qt 编译。
5. 软笔尖。
6. 文字工具，最后做；壳的第一版可以没有它。

检查方法与以前相同：链接检查加上“没有 Qt”，工具画面的固定图片（103 个状态）在不带 Qt 的构建里也跑，appdrive 记录逐字节不变。

---

## 5. 壳的第一版能到哪

按乙路做到第 4 步，壳有第 3 节的视图、绘制、输入和通用选项条，就能在画面上用：矢量与 Toonz 栅格画笔、填充、橡皮、选择、动画、骨架、控制点、胶带、取样式、尺、视图三件套。用不上的：文字、全彩画笔、软边几何与橡皮（软笔尖没换之前）、屏幕取色（`screenpicker` 是 Qt 部件，AppKit 有 `NSColorSampler`）。

没有验证的：

- 工具在不带 Qt 的构建里从来没有编译过，4.2 的数目来自按名字统计，不是编译结果。
- CPU 画布上拖动时的速度。演示壳只画静止画面和平移缩放；工具拖动时每一步要重画的范围，写这一节时还没有量过（后来量了，见 [nexttoonz_phase3_canvas.md](nexttoonz_phase3_canvas.md) 8.5 节）。

---

## 6. 拆开之后（2026-12-26）

### 6.1 两个库

| 库 | 在哪 | 内容 | 依赖 |
|---|---|---|---|
| `tnztools` | `core/tnztools`，头文件在它的 `include/tools` | 全部工具、选区、`ToolHandleCore`、`TToolServices`、`TToolRaster` | `toonzlib` 及以下。不带 Qt，不带 OpenGL |
| `tnztoolsqt` | `toonz/sources/tnztoolsqt`，头文件仍在 `toonz/sources/include/tools` | 选项条、文字工具的历史窗口、光标、屏幕取色、`ToolHandle`，以及 `TToolServices` 和 `TToolRaster` 的 Qt 实现 | `tnztools`、`toonzqt` |

工具靠静态对象登记。`TTool::createOptionsBox()` 没有了，由选项条按工具建控件。界面文字仍然都在 `tnztools.ts` 里，596 条没有增减。

### 6.2 工具向界面要的：`TToolServices`

`core/tnztools/include/tools/toolservices.h`。壳继承它，用 `install()` 装上；不装，提问一律当作“取消”，其余什么也不做。

| 函数 | 用在哪 | 壳要写的 |
|---|---|---|
| `ask`、`askRemembered` | 替换运动路径、胶带影响填色、Plastic 改名与粘贴 | 一个提示框；后者带“记住我的选择” |
| `choose` | 控制点工具点到几列重叠的笔画 | 指针旁的菜单 |
| `showHint` | 胶带按记住的选择取消时 | 指针旁的一句话 |
| `saveVectorBrush`、`saveVectorSelectionAs` | 把选中的笔画存成矢量画笔 | 保存面板。Qt 一侧约 180 行，其中检查名字的部分以后可以共用 |
| `warn` | 文字工具说明排不了版的原因 | 一个提示框 |
| `makeTypeToolWindow` | 文字工具的历史窗口 | 可以不写：没有窗口，“文字历史”开关不起作用 |
| `handlePendingEvents` | 长操作中途让界面重画 | 可以不写 |
| `levelIconsChanged`、`splineIconChanged`、`sceneIconChanged` | 缩略图作废 | 有缩略图时写 |
| `cursorPicture` | 画在画布上的光标（自由手、反相等） | 与 3.4 的光标表同一段拼图 |
| `savedFlag`、`saveFlag` | 编辑辅助线的“自动切换并保持” | `NSUserDefaults` |

**回答可以晚到。** 答案都从回调回来：Qt 的模态框当场回，原生壳的面板可以过一会儿再回。工具两种都不能指望，`test_tool_services.cpp` 按晚到的次序测。

### 6.3 画进图里的像素：`TToolRaster`

软笔尖、它的叠加与擦除、手绘形状的填充，原来用 `QPainter`。现在是一个接口两份实现：

- 核心自带一份，不用任何库，按 `QPainter` 的算式写。没有 Qt 的程序用它。
- `tnztoolsqt` 装上原来的 `QPainter` 代码。**桌面版画出来的像素因此逐字节不变。**

**决定（2026-12-26，主会话）：两份有意不同。** 原生壳用核心这一份，Qt 版继续用 `QPainter`，旧应用的输出不变。所以同一笔软笔尖在两个应用里可以不是同样的字节：软边最多差 2 级，硬的笔尖最多 17 级、平均 1.2，硬的笔画最多 32 级、平均 0.8，一笔里浓淡变化最多 7 级，叠加和擦除最多 1 级（满分 255，`test_tool_raster_qt.cpp` 量的，整张表见 6.5）。以后拿 Qt 版与原生壳并排对照时，这算已登记的差别，超出这些数才算错。

### 6.4 文字工具：`TTextOutlines`

3,310 行拆成三份：

| | 在哪 | 行数 |
|---|---|---|
| 工具本身：打字、光标、输入法、摆放、撤销、历史 | `core/tnztools/typetool.cpp`、`typetooltext.cpp` | 1,760 |
| 字形：字体列表、度量、轮廓、一个字的灰度图、整段排版 | 接口 `core/tnzcore/include/ttextoutlines.h`；Qt 实现 `tnzqt/ttextoutlines_qt.cpp`（417），Core Text 实现 `tnzapple/ttextoutlines_apple.cpp`（211） | |
| 历史窗口：编辑框、预览、导入导出 | `tnztoolsqt/typetoolwindow.cpp`，经 `TToolServices::makeTypeToolWindow()` 交给工具 | 752 |

程序用 `TTextOutlines::setService()` 装上一份实现；没有装，文字工具点了没有反应。历史仍存在 `typetool.ini`，经核心的 `TKeyValueStore`，字节不变。

原生壳与 Qt 版有这几处不同：

- **Markdown 排版只有 Qt 版有**（`QTextDocument`）。Core Text 实现没有写，工具会照原来的提示说“这个构建里没有”。普通文字、竖排都能用。
- 所选字体里没有的字，Qt 版画一个方框，Core Text 实现换一个有这个字的字体来画。
- 灰度图的抗锯齿由各自的库决定，字的边缘不会逐像素相同；轮廓来自同一份字体文件。

Qt 版改动前后做了对照：10 组字体与方向，加 4 组 Markdown，走一遍打字、换行、光标、删除、输入法、改字号、换字体、摆放、撤销重做。笔画坐标、区域、像素、`typetool.ini` 的字节和 280 张画面全部相同。

有意的不同只有两处，都是原来的毛病：打开偏好设置不再改动文字工具当前的字体（两处原来共用一个全局对象）；基本平面以外的字（如生僻汉字）现在画得出来，原来会截成另一个字。

之后又单独修了一处：选 Light、Medium、Condensed 这类样式，画出来就是那个样式，原来只分粗体、斜体（已知问题 181，有对照图）。

`TFont` 类没有了；`TFontManager` 还在，只剩界面字体的列表。

还留着 Qt 的是选项条和屏幕取色，本来就是 Qt 部件，壳另写。

### 6.5 怎么保证没有变

- **画布调用逐项相同。** `tests/unit/tnztools` 用不带 Qt 的假应用把工具走一遍，83 种状态（工具、选项、拖动、点折线、悬停），每种记下它向画布要的全部内容，存摘要。同一份记录在 Mac 不带 Qt、Mac 带 Qt、Linux 上全对得上（文字工具用测试自己的方块字，不看机器上的字体）；iPad 模拟器上比了 76 种，都相同，另外 6 种的工具会留着上一个用例的半条线，要单独一个进程才能比，那里是一个进程连着跑的。数取到小数点后四位，再往后是各平台的舍入。
- **桌面上的画面不变**：`tests/unit/tnztools_gl` 的 104 个固定图片用例、appdrive 的 34 份记录都没有改。
- **提问晚到**：`test_tool_services.cpp`，4 项。**软笔尖、橡皮、撤销重做**：`test_tool_raster.cpp`，9 项。
- **文字工具**：`test_type_tool.cpp`，8 项（打字、光标、输入法、摆放、撤销、历史）；`test_text_outlines_apple.cpp`，5 项。
- **不许倒退**：`layout.tools_without_opengl` 查源码（`core/tnztools` 里没有任何 Qt 的名字，整个 `core` 没有 OpenGL），`ci-scripts/check_core_links.sh` 查链接。

核心自己的软笔尖与 `QPainter` 的差别（`nexttoonz_tools_qt_tests` 会打印，0 到 255 级）：

| | 最多差 | 平均差 |
|---|---|---|
| 软的笔尖、笔画 | 2 | 0.3 以下 |
| 硬的笔尖（硬度 100） | 17 | 1.2 |
| 硬的笔画 | 32 | 0.8 |
| 一笔里浓淡变化 | 7 | 0.5 |
| 叠加、擦除 | 1 | 0.05 以下 |
| 手绘形状的填充 | 1% 的边缘像素差四分之一以上 | |

差别都在硬边那一圈：`QPainter` 的圆是折线，面积比真圆小 0.55%；核心按面积算，差 0.04%。

### 6.6 还没有的

- **拖动还不够快**：5K 上画布一帧约 240 毫秒（桌面的画笔 9 到 28 毫秒）。数字和时间去向见 [nexttoonz_phase3_canvas.md](nexttoonz_phase3_canvas.md) 8.5 节，还没有优化。
- Windows 的 CMake 跟着改了，没有编过。

### 6.7 iPad 上的 libmypaint（2026-12-26）

全彩画笔总是经 libmypaint 画，几何工具和 Toonz 栅格画笔用 MyPaint 样式时也经它。macOS、Linux、Windows 用系统或包管理器的 libmypaint；iPad 没有，所以把它的源码编进程序。

- **取源码**：`tools/mypaint/libmypaint_src.sh --fetch`，从 GitHub 取 1.6.1 的发布包（0.5 MB，ISC 许可）放进本机共用缓存，版本和 SHA-256 钉在 `tools/setup/versions.env`，每次都核对。CI 用同一个脚本，发布包放在 Actions 的缓存里。包里的配置脚本、生成脚本都不解出来，也不运行。
- **编哪些**：只有画笔引擎，7 个 C 文件，列在 `thirdparty/libmypaint/embedded/CMakeLists.txt`，iPad 的构建脚本 `ios_core.sh` 读这份列表。其余的是 libmypaint 自己的分块画布，我们的工具画在自己的图上（`toonz/mypainthelpers.hpp`），用不着。
- **不带 json-c、glib、gettext**：同一目录里的 `config.h` 关掉后两个；`json.h` 顶替 json-c 的头，只为编得过，什么也不读。`.myb` 由我们自己的 `MyPaintBrushFile` 读，`mypaint::Brush::fromFile()` 填进画笔。libmypaint 遇到坏的曲线（只有一个点、多于 64 个点、点的次序乱）会让程序停下，填之前先挡掉。
- **许可**：发布 iPad 程序时要附上 libmypaint 的 `COPYING`（ISC）。

**对照**：测试 `MyPaintStrokes.*` 用库里 271 支笔刷各画一笔（轻重和倾斜都在变，中间横过一条已有的颜色，让涂抹和擦除类的笔刷有东西可画），每一笔的像素数、各通道之和、全部像素的校验值存在 `tests/unit/tnztools/data/mypaint_strokes.txt`。记录是桌面用系统的 libmypaint 画出来的。`NEXTTOONZ_MYPAINT_EXACT=1` 要求校验值相同；平时只要求总和相近，因为别的处理器、别的数学库末位会不同。`PaintsWithMyPaint.*` 用全彩画笔工具画，一次纯色样式、一次 MyPaint 样式，连同撤销、重做，也核对校验值；选的笔刷不看指针速度，因为工具用的是真的时钟。对照图：[review/phase3/ipad_mypaint](review/phase3/ipad_mypaint/README.md)。

桌面构建加 `-DNEXTTOONZ_EMBEDDED_LIBMYPAINT=ON` 也能改用编进去的这一份（缺省关），用来比较两者。

---

## 7. AppKit 壳第一步（2026-12-27，结构经主会话批准；结果在 7.9，还不支持的在 7.10）

目标：不带 Qt、不带 OpenGL 的 macOS 程序，打开场景，在画面上画一笔，撤销，存盘。

### 7.1 两层

| 层 | 在哪 | 内容 |
|---|---|---|
| 共用的，纯 C++ | 新库 `core/shell`（`tnzshell`，在 `tnztools` 之上） | 下表前三个类。不认识 AppKit，iPad 壳以后照用；没有窗口也能测 |
| AppKit 的，Objective-C++ | `toonz/sources/appkit`，产物 `NextToonzNative.app`，部署目标 13.0；`noqt` 和 `dev` 预设都编 | 窗口、视图、菜单、面板 |

| 类 | 做什么 |
|---|---|
| `ShellApplication`（`TApplication`） | 持有一套 `T…HandleCore`；“换了列、帧、级别、场景以后谁跟着更新”的规矩照 `TApp` 抄。原型是 `tests/unit/tnztools/tools_test_env.h` |
| `ShellViewport`（`TToolViewport`） | 视图矩阵、大小、像素比；平移、缩放、旋转；收 `TMouseEvent`、`TKeyEvent`，照 `SceneViewer::onPress/onMove/onRelease` 的规矩送给工具，去掉预览子相机、对比快照、3D、擦洗；用 `ViewerPicture::Kept` 画，工具画在它的 `Paint` 里 |
| `ShellDocument` | 打开、存盘（`SceneResources` 加 `ToonzScene::save`，与 Qt 版同一套）、换帧、撤销重做、脏标记 |
| `NTCanvasView`（`NSView`） | `CAMetalLayer`；`NSEvent` 到 `TMouseEvent` 只在这一处转换 |
| `NTAppDelegate`、`NTToolServices`、`NTPainterShell` | 菜单和面板；`TToolServices`；`TToolPainter::Shell`（文字用现成的 Core Text 服务） |

### 7.2 线程

全部在主线程：事件、工具、撤销、`Kept::draw()`。只有 `draw()` 里面按现在的做法分给几个线程，返回时都已做完。所以工具和场景不用加锁。代价是整屏重画时（5K 上约 80 毫秒）事件要排队，下一步的方格方案再解决。

### 7.3 画面怎么到屏幕

1. 工具、句柄、视图变了，只标记“要重画”，工具给了范围就带上（`Kept::Changes`）。
2. AppKit 每次刷新屏幕前调一次 `displayLayer:`，不论来了多少事件，只画一次。（不是 `updateLayer`：`CAMetalLayer` 不把重画转给它，写在那里就永远停在第一张画面。）
3. `Kept::draw()` 画进留着的栅格，只把 `changed()` 那一块拷进一张留着的 Metal 纹理，再整张拷到 `CAMetalLayer` 的画面上显示。
   最多两张画面在去屏幕的路上，再多就等其中一张显示出来再画，主线程从不停下来等空位。
4. 层不带颜色配置，与 Qt 版的窗口一样不做颜色转换，两个应用看起来是同样的颜色。

**像素比**：按 backing 像素画（这台 iMac 是 2 倍），窗口挪到倍数不同的屏幕上就跟着变。工具拿到的坐标和像素比，要与 Qt 应用在同样的屏幕上给的一致。

**内存**：`Kept` 照默认上限 512 MB。窗口变大小、全屏时重建纹理，验收时看内存不涨。

帧时间量两个：从事件的时间戳到 Metal 报的 `presentedTime`；5K 上平移时主线程被 `draw()` 占住的最长一段。后者是下一步方格方案的基线。

### 7.4 事件怎么到工具

- **指针**：关掉系统的事件合并，每个点逐个送，画面合并着画。Command 当 Ctrl，Option 当 Alt，Control 加点按当右键，与 Qt 版相同。数位板从 `NSEvent` 的 `tabletPoint` 取压感和“是不是笔”，没有设备，只能写明没验。
- **触控板**：双指平移、捏合缩放、转动，以指针处为中心。鼠标滚轮缩放。平移手和缩放两个工具走同一套函数，按住空格临时平移。
- **按键**：先给工具，工具不要的交给菜单，不吞。左右键换帧，上下键换列。
- **画在哪**：没有摄影表，所以窗口里有一行文字，“列 n 帧 m 工具 x”。
- **空格子上落笔**：与 Qt 应用同样的做法，自动建级别或帧，经 `TToolServices`；列进对照脚本。

### 7.5 不支持的（返回空或“没有”，开工后逐项列清单）

3D 视图、参考线、镜像、逐列逐行拾取、输入法、右键菜单、画在画布上的光标、描图纸、选项条、摄影表、调色板。右键没有菜单，就什么都不做。工具选项用默认值，颜色用级别当前的样式。菜单里只放画笔、选择、平移手、缩放四个工具。

### 7.6 不碰真的设置

程序只认 `-TOONZROOT`，没有给就报错退出，不去读 `SystemVar.ini`，也没有默认目录。`run_app.py` 的名单加上它；哪些目录碰不得只有 `run_app.py` 那一份名单，由它拒绝、由系统沙箱挡住，程序里不另抄。这是这一步的做法，正式产品的默认目录以后另定。

**没存的改动**：关窗口、退出、打开别的场景时用系统的标准面板问：存、不存、取消。存盘失败要弹出来说原因，改动仍算没存。

### 7.7 验收怎么做

- **逐位对照**：一份步骤脚本，坐标从视图中心算起，视图的大小和缩放定死。Qt 应用由 appdrive 的驱动喂 Qt 事件；壳由另一个同样插进去的小动态库造 `NSEvent`，直接调视图的 `mouseDown:` 等，产品里不留测试代码。1 倍和 2 倍像素比各跑一遍。两边各存一份场景，比图层的像素、笔画和撤销后的样子。
- **已登记的例外**：软笔尖两边本来就不同（6.3 节的数）。栅格画笔用硬笔尖比逐位相同，软笔尖比不超出登记的数。
- `core/shell` 自己的测试进无 Qt 的名单（TSan、iPad、Linux 都跑）；产品链接检查加上 `NextToonzNative.app`；`layout.tools_without_opengl` 的检查范围加上 `core/shell`。

### 7.8 已定的（2026-12-27，主会话）

1. 共用部分单独成库 `core/shell`。
2. Qt 版的 `SceneViewer` 这一步不改，规矩先有两份，靠 7.7 的对照保证一致。**壳追上以后要收成一份**，不能让两份长期并存。
3. 软笔尖按登记的例外处理。

### 7.9 做完以后（2026-12-27）

`NextToonzNative.app` 能打开场景、画、选择、平移、缩放、换列换帧、撤销重做、存盘，存之前该问的都问。并排的图：[doc/review/native_shell/step1](review/native_shell/step1/README.md)。

**上手试**：`tools/appkit/run.sh`，编好并在沙箱里打开参考工程的一份副本（`local/runs/native/`，画的存的留在那里；`--fresh` 换一份新的）。

**逐位对照**（`tools/appdrive/native.py`，5 份脚本，1 倍和 2 倍像素比各一遍，全部相同）。比的是每一步以后每个控制点的全部二进制位、栅格图的每个像素、摄影表、撤销栈、场景文件的内容，以及最后存出来的 `.pli`、`.tlv`、`.tif`、`.tnz`（只去掉文件里记的钟点）。脚本里有：矢量、Toonz 栅格、全彩栅格的画笔，空格子和空列上落笔，平移、缩放、转动以后再画，选择工具移动，撤销重做。

| 例外 | 结果 |
|---|---|
| 软笔尖，Toonz 栅格（7.7 节登记过） | 两笔共 17580 个像素，2711 个不同，最多差 3 级，平均 1.1，在 6.3 节登记的范围内 |
| 软笔尖，全彩栅格 | 逐位相同 |

对照抓到两个真的错，都已修：

- 壳没有告诉画面哪一列是当前列，所以刚读进来的矢量画没有算填色区域，笔画也没有按 Qt 应用那样取整，存出来会差不到 1/128。`ViewerPicture::Options` 加了 `column`，测试 `ShellDocumentTest.TheCurrentDrawingHasItsRegions`。
- 上面 7.3 节的 `displayLayer:`。驱动原来自己去叫重画，把它遮住了；现在驱动的图和时间只看程序自己画出来的。

**时间**（这台 iMac 的 5K 屏，画面 5120×2708，`stage_showcase`；`cases_shell/times.steps`，跑两次，每次各量两遍）：

| 动作 | 从事件到显示，中位 | 十次里九次低于 | 主线程被占，中位 | 最长一段 | 每秒画面 |
|---|---|---|---|---|---|
| 画笔一步 | 34–42 毫秒 | 47–49 | 6–7 毫秒 | 44–79 毫秒 | 44–56 |
| 平移一步 | 70–80 毫秒 | 81–90 | 40–48 毫秒 | 50–60 毫秒 | 19–20 |

画笔最长的一段是落笔的第一张，整屏重画。平移每步都整屏重画，**主线程 40–48 毫秒、最长 60 毫秒就是方格方案的基线**。去屏幕的路上放三张画面时，画笔从事件到显示是 57 毫秒，所以限成两张。

**内存**：窗口来回变大小 200 次，2400×1300 点时共 293 到 313 MB，只随窗口变大而涨；留着的画面最多 277 MB（上限 512）。

**没验的**：数位板（没有设备，照文档写）；触控板的捏合、转动和双指平移只看过代码，驱动造不出这些事件；真的全屏按钮（换了屏幕、铺满全屏的大小验过）。Windows 不编这个目标，核心的改动没有在 Windows 上编过。

### 7.10 还不支持的

| 类 | 什么 |
|---|---|
| 画面 | 3D 视图、参考线、镜像、描图纸、预览、对比快照、播放 |
| 输入 | 输入法（文字工具因此不在菜单里）、右键菜单、带修饰键的滚轮换帧、逐列逐行拾取 |
| 光标 | 工具自己的光标图案，用系统的代替 |
| 面板 | 选项条、摄影表、调色板；工具菜单只有画笔、选择、平移手、缩放 |
| 场景 | 打开别的工程里的场景时直接换到那个工程，不问要不要导入；没有版本控制（SVN）；存盘前不检查坏掉的表达式；不自动删没用到的级别；有级别放在 `$scenefolder` 里时不能另存到别的文件夹，会说明原因 |
| 首选项 | 没有界面；“统一可见开关”“预读栅格级别”不起作用；换列不自动换到辅助线工具；级别没有缩略图 |

与 Qt 应用有意不同的：

- 每个指针事件都送给工具。Qt 应用丢掉相隔不到 10 毫秒的。
- 工具正在用时不能重做。Qt 应用不问。
- 上下键总是换列。Qt 应用里它们在矢量画笔下换帧。
- “存盘”连级别一起存，相当于 Qt 应用的 Save All。

`SceneViewer` 和 `ShellViewport` 各有一份规矩，壳追上以后收成一份（7.8 第 2 条）。
