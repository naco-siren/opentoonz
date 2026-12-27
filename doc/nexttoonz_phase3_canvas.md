# NextToonz viewer 与工具上画布：设计草案

版本 0.9，2026-12-26（0.1 误以为 IR 缺虚线的起始相位，0.2 改正；0.3 起记各步的结果，见 8.4 节；0.4 记第 9 节各项决定，改写第 11 步；0.5 记第 6 步；0.6 记第 7 步，拾取的剪裁规则改正；0.7 记第 8、10 步，重数第 5 节；0.8 记第 9 步；0.9 记工具库拆开和第 11 步）。本文是 `doc/nexttoonz_plan.md` Phase 3 的设计草案，把 viewer 的场景、叠加层和工具的绘制改成发画布 IR，把工具的输入、命中测试、变换从 Qt 和 OpenGL 里拿出来。画布 IR 本身见 `doc/nexttoonz_canvas_ir.md`，下称"画布文档"。

桌面的方向已定（2026-12-25，所有者；plan D2）：走原生，macOS 用 AppKit，iPad 用 UIKit；不合并上游 Qt6 通道，不做 `QRhiWidget` 后端。AppKit 壳在工具层可用之后另开，不在本文范围；壳要承载工具得实现什么，清单在 [nexttoonz_native_shell_tools.md](nexttoonz_native_shell_tools.md)。Qt5 应用保留到 AppKit 版追平为止，本文的每一步都要让它照常能用。

调查基线：`nexttoonz/phase0`，提交 `b9d332eef`。数字是 2026-12-25 用脚本重新量的，口径见附录 A，不沿用计划附录的旧数字。标"读代码"的结论没有运行验证。

---

## 目录

1. 结论摘要
2. 实测：还剩多少 OpenGL
3. viewer 一帧怎样画出来
4. 工具层对 Qt 和 GL 的依赖
5. 没搬的编辑命令
6. 画布 IR 够不够
7. 目标状态
8. 迁移步骤与验证
9. 定下的问题
10. 风险与未验证事项
11. 附录 A：测量口径

---

## 1. 结论摘要

- **全树还有 2,881 处 `gl*(` 调用**（另有 `tgl*` 1,054、`glu*` 54、`glut*` 5）。其中 127 处不算产品的 OpenGL（测试与工具 25，核心里的残留 102，见 2.2）。去掉它们、GL 后端、离线退路和 ShaderFx，要改成发 IR 的约 2,330 处，**近一半在工具层**（1,064），其中特效手柄一个文件就有 432。
- **场景内容离"不用 GL"只差几样。** `Stage::RasterPainter` 已经能画进一块栅格（`setTarget()`，Phase 2 第 17.1d 步），矢量图、栅格图、洋葱皮、透明度、滤色都走 CPU；画不了的只有六种：Plastic 变形、网格显示、遮罩、通道掩码、引导笔画、个别矢量样式。**iPad 只读 viewer 的最短路径就是它，再叠一层经 IR 画的叠加层**（第 7.4 节）。
- **叠加层是最好的第一块。** `viewerdraw.cpp`（相机框、安全框、网格与参考线、规格框、圆盘、相机遮罩、色卡）只有直线、矩形和文字，不碰工具状态，却让一张图看起来像 viewer。拦着它的只有两件事：它从 `TApp::instance()` 取数据，从 GL 矩阵回读变换。
- **画布 IR 缺的不多**：一种"反差"混合、文字、设备坐标下的贴图、拾取编号，以及场景整体的通道掩码（第 6 节）。叠加层只碰到文字一样，其余的 IR 已经够画。
- **3D 相机视图不需要 3D 的 IR。** 它用正交投影，每一层是空间里的一张平面，投影后就是一个二维仿射；深度测试要么恒真，要么是在刚清过的深度上画（读代码）。
- **拾取可以整个离开 OpenGL。** `GL_SELECT` 只有一处实现（`SceneViewer::pick`），调用只有 5 处，全在两个工具里（`EditTool`、`SkeletonTool`）。换成"一张只记命中、不出像素的画布"，画法不变，只换后端。
- **工具输入去 Qt 比看上去小。** `TMouseEvent` 里的 Qt 类型只有三种；按键处理有 11 个文件，`Qt::Key_*` 71 处。真正重的是工具与应用的联系：`getApplication()` 640 处。这一项不能在本阶段一次做完，按工具逐个收窄。

---

## 2. 实测：还剩多少 OpenGL

### 2.1 按用途

`gl` 列不含 `glu`、`glut`、`tgl`。

| 用途 | 文件 | gl | tgl | 主要在哪 | 去向 |
|---|---|---|---|---|---|
| `SceneViewer` 与 `viewerdraw` | 2 | 364 | 60 | `sceneviewer.cpp` 210、`viewerdraw.cpp` 154 | 第 2、4、5 步 |
| 场景绘制器 | 7 | 240 | 48 | `stagevisitorgl.cpp` 88、`imagepainter.cpp` 69、`strokegeneratorgl.cpp` 35、`glrasterpainter.cpp` 33 | 第 5、8 步 |
| 矢量图、网格、样式的绘制，`tgl` 公用函数 | 11 | 346 | 199 | `tgl.cpp` 82、`meshutils_gl.cpp` 77、`tglregions.cpp` 56 | 随调用者一起消失 |
| 工具 `draw()` 及公用函数 | 38 | 578 | 557 | `edittool.cpp` 159、`skeletontool.cpp` 98、`toolutils.cpp` 64、`plastictool.cpp` 57 | 第 7 步 |
| 特效手柄 | 1 | 432 | 42 | `edittoolgadgets.cpp` | 第 7 步 |
| 辅助线、复制器、输入管理 | 15 | 54 | 85 | `assistant.cpp` 21 | 第 7 步 |
| 其余 GL 控件 | 25 | 303 | 30 | `styleeditor.cpp` 61（色轮）、`imageviewer.cpp` 52、`cleanuppreview.cpp` 33、`canvassizepopup.cpp` 31、`planeviewer.cpp` 23 | 第 8 步 |
| LUT 校准 | 1 | 14 | 0 | `lutcalibrator.cpp` | 第 8 步 |
| ShaderFx 与 GPU 特效 | 4 | 125 | 8 | `pins.cpp` 54、`shadingcontext.cpp` 49 | 第 9 步 |
| OpenGL 离线退路、离屏上下文 | 5 | 151 | 11 | `tofflinegl.cpp` 56、`vectorrasterizergl.cpp` 54 | 最后删 |
| GL 画布后端 | 1 | 147 | 0 | `tglcanvas.cpp` | 最后删 |
| 核心里的残留 | 13 | 102 | 13 | `tvectorrenderer.cpp` 44、`strokestyles.cpp` 22、`plasticdeformer.cpp` 11 | 见 2.2 |
| 测试与工具 | 4 | 25 | 1 | | 不算 |

合计 2,881。

### 2.2 核心里的 102 处不是真的依赖

核心库不链接 OpenGL，由 `ci-scripts/check_core_links.sh` 守着。剩下的这些分三种：

- 不进构建的旧文件（`tvectorrenderer.cpp`）；
- 只在 `_DEBUG`、`GL_DEBUG`、`DEBUG_DRAW_TANGENTS` 下编译的调试绘制（`strokestyles.cpp`、`plasticdeformer.cpp`、`tcomputeregions.cpp`、`tvectorbrush.cpp`）；
- 名字恰好以 `gl` 开头的核心接缝（`glFallback()`、`glFrameRenderer()`），不是 OpenGL。

计划的完成判据写"全树 `gl*(` 调用为 0"，照字面这些也要清。前两种直接删，第三种改判据的写法更合理：用 `check_core_links.sh` 那样的符号检查，不数源码里的字样。

### 2.3 GL 控件

具体的控件 14 个：`SceneViewer`、`ImageViewer`（flipbook 的画面）、`PlaneViewer`、它的 9 个小样图（调层次、调粗细、二值化、去锯齿、亮度对比度、线条淡化、网格化、矢量化、导出关卡），`HexagonalColorWheel`、首选项里的 30-bit 检测器。计划写的 15 多算了 `TQOpenGLWidget`（ShaderFx 用的基类，不是界面控件）。

9 个小样图的画法几乎一样：开混合、按矩阵贴一张栅格、关混合。`PlaneViewer` 换掉以后它们各剩两三行。

---

## 3. viewer 一帧怎样画出来

### 3.1 次序（`SceneViewer::paintGL`）

1. 冻结时直接贴上次抓的图，结束。
2. `drawBuildVars`：从 `TApp` 取帧、表、相机，算出 `m_drawCameraAff`、`m_drawTableAff`，把 viewer 交给当前工具。
3. 剪裁（`glScissor`，局部刷新用）、清背景。
4. `drawCameraStand`：圆盘、色卡、关卡编辑时的白底；3D 视图时压入 3D 矩阵、画立体框；然后 `drawScene`。
5. 预览（`drawPreview`，经 `ImagePainter::paintImage`）。
6. `drawOverlay`：相机遮罩、规格框、网格与参考线、相机框、安全框、中心裁切框；3D 视图的俯视、侧视按钮；辅助线、复制器、**工具的 `draw()`**。
7. 左上角的状态文字；LUT 校准（把整帧经 FBO 过一遍）。

### 3.2 场景内容（`drawScene`）

2D 视图用 `Stage::RasterPainter`：连续的栅格图先在内存里叠好，一次 `glDrawPixels` 上去；矢量图逐张 `tglDraw`；中间夹着 Plastic、网格时先冲掉已叠的栅格。它的 GL 已收在 `RasterPainterGl` 这一个接口后面（10 个函数，`stagevisitorgl.cpp`），`setTarget()` 时不走它。

3D 视图用 `Stage::OpenGlPainter`：每层平移到自己的 z 再画，栅格图走 `GLRasterPainter` 贴纹理，外加投影到两面墙上的影线。

**3D 是一组二维仿射。** 投影是 `glOrtho`，视角是平移、等比缩放和绕 x、y 轴的旋转（`mult3DMatrix`）。一层的所有点 z 相同，投影后屏幕坐标是层内坐标的仿射函数。深度测试在 3D 视图里打开，层用 `GL_ALWAYS` 画，等于没有深度测试，所以画家算法加逐层仿射就够，IR 不加第三维。**立体框不是这样**：它用 `GL_LEQUAL` 画在刚清过的深度上，原来读代码以为也等于没有，第 4 步量出来不等于（8.4 节）。

### 3.3 变换和像素大小从哪来

这是最隐蔽的依赖：绘制代码不收参数，而是**回读 GL 的当前矩阵**。

| 途径 | 处数 | 说明 |
|---|---|---|
| `tglGetPixelSize2()` | 工具 43（23 个文件），viewer 5 | 读模型视图矩阵的行列式 |
| `getPixelSize()` | 工具 215（40 个文件） | `m_viewer->getPixelSize()`，返回 `drawOverlay` 在压好工具矩阵之后存下的值，乘了设备像素比 |
| `glGetDoublev` 读矩阵 | 工具 25（9 个文件），多在辅助线 | 求视口在当前坐标里的范围，或把投影与模型视图乘起来 |
| `gluProject`、`glGetDoublev` | `sceneviewer.cpp` | 3D 视图的拖动与按钮位置 |
| `glGetFloatv` | `ViewerDraw::drawCameraMask` | 求视口的四角 |

换成 IR 以后全部有直接来源：`TCanvas::transform()`、`pixelSize()`、`deviceBounds()`。**注意 `getPixelSize()` 比 `tglGetPixelSize2()` 多一个设备像素比**，两者不能互换，Retina 屏上差一倍。

---

## 4. 工具层对 Qt 和 GL 的依赖

`tnztools` 连同头文件 158 个文件、89,135 行。继承 `TTool` 的类三十余个，实现 `draw()` 的有五十余处（含几何工具的各图元、骨架工具的子工具）。

### 4.1 绘制

（4.1、4.2 节是调查时的样子，第 7 步已经全部搬掉，见 8.4 节。）

- 立即模式的线段、圆、矩形、圆点占绝大多数：`tglDrawSegment` 251、`glVertex2d` 165、`tglColor` 109、`tglDrawCircle` 66、`tglDrawDisk` 18、`tglDrawRect` 16、`tglFillRect` 11。
- 变换是压栈、平移、缩放、旋转：`glPushMatrix` 69、`glTranslated` 33、`glScaled` 24、`glRotated` 20。对应 `save()`、`concat()`、`restore()`。
- 点线图案 27 处，见 6.1。
- 反差混合 3 处（选区框、公用的 `drawRect`、矢量橡皮）：`GL_ONE_MINUS_DST_COLOR, GL_ONE_MINUS_SRC_ALPHA`。全树没有真正的 XOR（`GL_COLOR_LOGIC_OP`）。
- 屏幕坐标的贴图 11 处，在 `toolutils.cpp`（气泡提示：`QPainter` 画成 `QImage` 再 `glDrawPixels`）和 `skeletontool.cpp`。
- 文字 9 处，`tglDrawText`，GLUT 的单线字体。
- 读回像素 2 处（`stylepicker.cpp`，取色器）。
- 指尖、笔刷等工具的光标圈是逐像素描的边，用 `tglDrawSegment` 画成锯齿轮廓（四个栅格工具各 48 处）。

### 4.2 拾取

`TTool::pick()` → `SceneViewer::pick()` → `GL_SELECT` 模式重画整个 viewer。工具在 `draw()` 里用 `glPushName` 标出每个手柄（`edittoolgadgets.cpp` 28、`skeletontool.cpp` 9、`edittool.cpp` 7），并在 `isPicking()` 时画得大一圈，好点中。

返回值的规则要原样保留：取**最后一条**有名字的命中记录，即画得最晚的那个；名字取栈底那一个。命中框是 5×5 个窗口像素。线按中心线算，不计线宽。

场景内容的命中（`posToColumnIndex`、`posToRow`）已经是 `Stage::Picker`，纯几何，不用动。

### 4.3 输入与界面

（调查时的样子。前七行里的输入、菜单、停用原因，以及 `TToolViewer` 一行，第 6 步已经做了，见 8.4 节。）

| 依赖 | 实测 | 换成什么 |
|---|---|---|
| `TMouseEvent` 的 `Qt::MouseButtons`、`Qt::MouseButton`、`QPointF` | 一个类三个成员；工具直接用按键状态的 4 个文件 20 处 | 核心的枚举和 `TPointD`；Qt 的换算留在 `sceneviewerevents.cpp` |
| `keyDown(QKeyEvent *)` | 18 处，11 个文件；`Qt::Key_*` 71 处，12 个文件 | 核心的按键事件：键、修饰、文字 |
| `isEventAcceptable(QEvent *)` | 4 个文件 | 同上 |
| 光标 | `getCursorId()` 返回整数，49 个文件 | 不用动。整数到 `QCursor` 的对应在界面一侧 |
| 右键菜单 `addContextMenuItems(QMenu *)` | 4 个工具 | 不带 Qt 的菜单接口 `TToolMenu`，由壳实现（见 8.4 节） |
| 停用原因 `updateEnabled()` 返回 `QString` | 3 个文件 | 第 16 步那样的 `std::wstring` |
| 工具条 `ToolOptionsBox` | `tooloptions*.cpp`、`createOptionsBox` | 留在 Qt 一侧；各壳按 `TPropertyGroup` 自己建 |
| `TToolViewer` 本身是 `QOpenGLWidget` | 工具调它的方法 40 种、173 处 | 拆成不带 Qt 的接口（7.3 节），`SceneViewer` 实现它 |
| `TTool::getApplication()` | 640 处，54 个文件 | 核心的句柄已在 `TXsheetCmdContext` 里；工具逐个改收上下文 |
| 界面文字 `tr()` | 626 处，51 个文件 | 跟第 21 步的做法，提取后按键查 |

另有不属于工具绘制、只是住在 `tnztools` 里的 Qt 部件（`tooloptionscontrols`、`screenpicker`、`cursormanager`）。它们归界面，将来随第 10 步搬出去。

---

## 5. 没搬的编辑命令

按 `TUndo` 子类数（含间接继承），不按行数。第 10 步（2026-12-26）之前和之后：

| 在哪 | 之前 | 现在 | 主要文件（现在） |
|---|---|---|---|
| 核心（toonzlib） | 73 | 124 | `tcellcmd` 27、`tstageobjectcmd` 21、`tdrawingcmd` 16、`tsheetcmd` 13、`palettecmd` 12、`studiopalettecmd` 8、`tsubsheetcmd` 6 |
| 界面 `toonz` | 108 | 51 | `studiopalettecmd` 7、`styleselection` 6、`iocommand` 4、`cellselection` 3、`fileselection` 3 |
| 工具 `tnztools` | 39 | 39 | `plastictool_*` 17、`strokeselection` 6、`vectorselectiontool` 3 |
| 界面 `toonzqt` | 35 | 35 | `paramfield` 19、`styleselection` 8、`functionselection` 4 |

（108 减 51 是 57，核心只多了 51：几个只差细节的类并成了一个。）

`toonz` 里还在的行数，括号里是之前的：`cellselection.cpp` 2,193（3,158）、`subscenecommand.cpp` 177（2,646）、`xsheetcmd.cpp` 1,270（2,353）、`filmstripcommand.cpp` 735（2,040）、`columncommand.cpp` 502（1,367）、`cellselectioncommand.cpp` 531（1,265）。

**留在界面里的 51 个，为什么**：

| 哪些 | 为什么 |
|---|---|
| 载入、存、导出、清理的命令（`iocommand` 等） | 一半是对话框和文件系统；自成一步 |
| 区域、笔画粘贴成格子；各个图像处理窗口（调层次、二值化、画布大小……） | 撤销的是图像，数据来自工具的剪贴板或窗口里的设置 |
| 调色板、画室调色板、样式选区 | 选区本身在界面里；核心已有 `palettecmd` |
| 口型、遮罩合并、合并色指定 | 对话框里的计算，没有拆 |
| 文件浏览器、关卡表的文件夹 | 只有这个界面才有的东西 |

工具里的 39 个属于"画完一笔要能撤销"，工具搬到核心时必须一起走。`toonzqt` 的 35 个里，函数编辑器和特效参数的要等表达式引用那一套（`ExpressionReferenceManager`，还靠界面的树模型）拆开。

---

## 6. 画布 IR 够不够

### 6.1 逐项对照

| 要画的 | 现在的 GL 写法 | IR 现状 | 要补的 |
|---|---|---|---|
| 线段、矩形、圆、圆点 | 立即模式 | 有：`strokePath`、`fillPath` | 无。圆的分段数照 `tglDrawCircle` 的算法在发射端算 |
| 点线 | `glLineStipple`，12 种图案，最多用 `0xCCCC`（2 空 2 实） | 够。`0xCCCC` 从两个空像素开始，写成第一段长度为 0 的虚线即可；`tsimplecolorstyles.cpp` 的 `stippleToDash()` 已经这样做 | 把它从那个文件的内部挪到公共头 |
| 重复因子不是 1 的点线 | `glLineStipple(5, 0xAAAA)` 一处 | 够。把 16 位整个展开、每段乘 5，周期 80 像素，GL 后端还原出因子 5 | 无 |
| 反差的橡皮筋线 | 上面的混合方式 | 只有 `SrcOver` | `TCanvasBlend::Contrast`。Skia 一侧用 `SkBlenders` 或读底色混合，都是 CPU，确定 |
| 文字 | GLUT 单线字体，随画布缩放 | 没有 | 见 Q2。本轮先用回调，由后端一侧画 |
| 屏幕坐标的贴图（气泡、3D 按钮） | `glRasterPos` 加 `glDrawPixels` | 有 `drawImage`，坐标系是当前变换 | 一个帮手：把当前变换换成平移，取整到像素。`glRasterPos` 落在视口外时整张不画，这个毛病不保留 |
| 栅格图平铺 | `GLRasterPainter`，超过纹理上限切块 | 有 `drawImage`，GL 后端一张图一个纹理 | 切块移进 GL 后端；IR 不知道纹理上限 |
| 洋葱皮、透明度、滤色 | 矢量经颜色函数，栅格在 CPU 上合成 | 不用 IR 管：发射前颜色已经算好 | 无 |
| Plastic 变形的贴图 | `tglDraw(网格, 纹理)`，洋葱皮时再叠一遍加法混合的纯色 | 有带纹理坐标的 `drawMesh`；没有加法混合 | `TCanvasBlend::Plus`；或者改成一次画完，见第 5 步 |
| 网格线框、叠放顺序、刚性 | 逐顶点颜色 | 有 | 无 |
| 通道掩码（只看红等） | 矢量用 `glColorMask`，栅格 `setChannel` | 没有 | 整个场景内容画进一层再过一遍颜色矩阵：`saveLayer(滤色)` |
| 遮罩列（TAB Pro） | 模板缓冲 | 有 `clipPath`、`clipMesh`，但遮罩是任意一张图 | 同一层机制，按目标透明度合成。入口还在（`TXshColumn::isMask`），没有界面能打开它，放最后 |
| 局部刷新的剪裁 | `glScissor` | `clipPath`，GL 后端走模板 | GL 后端认出"设备坐标的整数矩形"时用 `glScissor` |
| 拾取编号 | `glPushName` | 没有 | 6.2 |
| LUT 校准 | 整帧过一遍着色器 | 不是绘制 | 画布之外的后处理，后端各自实现 |
| 取色器读像素 | `glReadPixels` | 没有 | 画布之外：从刚画完的帧读，壳提供 |

### 6.2 拾取

IR 加一对调用 `pushId(int)`、`popId()`，默认什么也不做。加一个后端 `TCanvasHitTester`（在 `core/canvas`，只用标准库）：给它一个设备坐标的小矩形，对每次绘制判断形状碰没碰到，记下当时的编号。它与 `GL_SELECT` 的规则一致：后画的赢，编号取栈底，线不计宽度，虚线的空隙也算，剪裁不算（`GL_SELECT` 不看模板缓冲和剪裁框；0.5 以前误写成"剪裁有效"）。

这样工具只写一份 `draw`，画和拾取是同一段代码对着两个后端跑，与现在的结构相同，但不需要上下文，iPad 上直接能用，也能单测。

### 6.3 不加的

- 不加线宽、混合之类的画布状态。它们照旧随每次调用。
- 不加"当前颜色"。工具代码里很多地方设一次颜色画好几笔，搬的时候由工具一侧的小帮手（7.3 节的 `TToolPainter`）记住，IR 不背。

---

## 7. 目标状态

### 7.1 一份绘制，三个后端

```
   场景（Stage::visit）      叠加层        工具 draw()
            \                  |               /
             \                 |              /
              ----------  TCanvas（路径级 IR）  ----------
              |                |                |         \
        TGlCanvas        TSkiaCanvas      将来的 Metal    TCanvasHitTester
     （过渡：Qt 应用）   （测试、离屏、     （iPad 与        （拾取）
                         iPad 只读）       AppKit）
```

- GL 后端是过渡期的保证：Qt 应用每一步都能用，画面能与官方版并排对照。
- Skia CPU 用于测试、离屏和 iPad 的第一版。
- Metal 后端本轮不做。画布文档 7.4 节的网格级 IR 到那时再定。这里只守一条：**发射端不许依赖 GL 后端的行为**，每个新绘制器都要有 Skia 一侧的测试。

### 7.2 viewer 分成"取数据"和"画"

现在 `ViewerDraw` 一边从 `TApp` 取数据一边画。拆成：

- **取数据**，留在界面：Qt 应用从 `TApp` 取，iPad 从自己的文档取，填进一个普通结构；
- **画**，进核心：只收结构和画布。

叠加层的形状（名字可议）：

```cpp
// core/toonzlib/include/toonz/viewer/vieweroverlay.h
struct ViewerCamera { TRectD rect; std::string name; bool isReference, isSolid; };

namespace ViewerOverlay {
void drawCameraBox(TCanvas &canvas, const ViewerCamera &camera, double pixelSize);
void drawSafeArea(TCanvas &canvas, const TRectD &camera, const std::vector<SafeArea> &areas);
void drawGuides(TCanvas &canvas, const TRectD &visible, const Guides &guides);
void drawFieldGuide(TCanvas &canvas, int size, double aspect, const TextPainter &text);
...
}
```

核心函数里不出现 `TApp`、`Preferences::instance()`、Qt 类型。颜色也从结构里来。

### 7.3 工具

- **输入**：核心的 `TMouseEvent`（按键用自己的枚举，坐标用 `TPointD`）和按键事件。Qt 到核心的换算只在 `sceneviewerevents.cpp` 一处。
- **绘制**：`virtual void draw(TToolPainter &painter)`，旧的 `draw()` 没有了（第 7 步一次搬完，没有让两种并存）。`TToolPainter`（`toonz/viewer/toolpainter.h`）是画布外面薄薄一层：记住当前颜色、线宽、虚线，提供圆、圆点、矩形、手柄编号，带像素大小和设备像素比。文字和画布不画的样式由壳提供（`TToolPainter::Shell`）。
- **viewer 接口**：`TToolViewer` 拆出不带 Qt 的 `TToolViewport`：视图仿射、像素大小、设备像素比、dpi 缩放、坐标换算、刷新、命中查询、参考线。`TToolViewer` 继承它，`SceneViewer` 不变。工具用到的 40 种方法里大部分本来就不带 Qt 类型；带的是取部件、窗口几何、光标、焦点、输入法、FBO 几种。
- **位置**：搬完绘制、输入、撤销、上下文四样的工具进 `core/tools`。本阶段不求全部进去，先笔刷、选择、填充、编辑工具，这些是 iPad 的 MVP。

### 7.4 iPad 只读 viewer 的最短路径

1. 演示壳的 `nt_demo_scene_render` 已经用 `ToonzScene::renderFrame` 画相机台，只画相机里的部分，白底。
2. 换成任意视图仿射的 `RasterPainter::setTarget()`，画布大小就是屏幕大小。
3. 同一块栅格上架一个 `TSkiaCanvas`，画叠加层：相机框、安全框、规格框。
4. 壳里加手势：双指缩放平移改的是视图仿射。

第 2 步要的入口（`ToonzScene::drawFrame`）已经收仿射。所以第 2 步迁移（叠加层经 IR）一完成，演示壳就能显示"像 viewer 的画面"。不需要 Metal：1 倍图的一帧在 CPU 上，拖动时可以先画半分辨率。实际帧时间等做出来再量。

---

## 8. 迁移步骤与验证

### 8.1 步骤

每步可单独合并。"画面"一栏是默认路径（Qt 应用，GL 后端）相对前一步的预期。

| 步 | 内容 | 画面 | 怎样证明 |
|---|---|---|---|
| 1 | **钉住**：叠加层的旧 GL 画法原样抄进测试作对照物；几个代表性工具的 `draw()` 加像素基线 | 不变，不改产品代码 | 测试自己跑两遍相同 |
| 2 | 叠加层经 IR；`ViewerDraw` 改成取数据加调用 | 逐像素不变 | 与第 1 步的对照物逐像素比；并排对照全量 |
| 3 | 演示壳的只读 viewer（7.4 节） | 桌面不变 | iPad 模拟器与桌面 Skia 后端逐字节比 |
| 4 | `SceneViewer` 其余部分：白底、预览红框、运动路径、状态文字；局部剪裁（立体框见 8.4 节，没有搬） | 逐像素不变 | 同第 2 步 |
| 5 | 场景内容：网格、3D 视图的影线和相机经画布；Plastic、网格、3D 视图在 CPU 上也能画（比原定少搬五样，都只有 Qt5 版在用，留在 GL 上，清单在本节末） | 2D 不变；3D 视图可能有零星像素，单列 | 像素对照；新增的 Skia 画法另立基线 |
| 6 | 输入去 Qt：`TMouseEvent`、按键事件、`TToolViewport` | 不变 | 编译加 appdrive 全部记录 |
| 7 | 工具 `draw` 经 IR，`TCanvasHitTester` 换掉 `GL_SELECT`（原定分批，实际一次搬完） | 逐像素不变，除了浮动选区的边 | 第 1 步的基线；拾取用新旧两套同时跑，扫一遍屏幕上的点，结果相同 |
| 8 | `ImagePainter`（flipbook、预览）、`PlaneViewer` 与 9 个小样图、色轮、LUT | 目标不变 | 像素对照 |
| 9 | ShaderFx：按用到的着色器决定改 CPU 还是等 Metal 后端（结果：自带的 9 个加流动画笔都有 CPU 画法，桌面照旧用显卡，见 8.4 节） | 桌面不变，除了 macOS 上模糊到画面边上的内容 | golden；CPU 与显卡逐像素比 |
| 10 | 编辑命令搬进库（第 5 节），与上面并行 | 不涉及 | appdrive 记录逐字节相同 |
| 11 | **收尾**：删掉核心里不编译的旧文件和调试代码（2.2 节 102 处里的前两种；第三种是名字碰巧以 `gl` 开头的核心接缝，不删）；链接检查要管到 macOS 和 iPad 的产品，见本节末。留在 GL 上的清单里的东西不删 | 不变 | 链接检查；三套 ctest |

**决定（2026-12-25，主会话）：“删 GL”指 macOS 和 iPad 的产品（核心加原生壳）不链接 GL、GLU、GLUT、GLEW。** Qt5 参照版和 Linux 版连同 GL 画布后端一直留着，每次 CI 都要编过、测过。

- 跟着 GL 画布后端一起留的，第 5 步和第 11 步都以这张清单为准（2026-12-26，主会话认可）：

  | 留在 GL 上的 | 在哪 | 原生壳用什么 |
  |---|---|---|
  | 栅格图像的贴图 | `RasterPainterGl`（`GLRasterPainter`、`glDrawPixels`） | `RasterPainter` 的 CPU 合成，以后是 Metal 后端 |
  | 桌面上 Plastic 变形的贴图 | `stagevisitorgl.cpp` 的 `onPlasticDeformedImage` | `toonz/viewer/stagemesh.h` |
  | 3D 视图的平移 | `OpenGlPainter`，用 GL 矩阵 | `RasterPainter::setLook()` |
  | 遮罩列（Q7，到时再问所有者） | `TStencilControl`，模板缓冲 | 没有；没有界面能到达（已知问题 161） |
  | 颜色遮罩（只看某个通道） | `RasterPainterGl::setColorMask` | 栅格图像按像素算；矢量图像还画不了，`RasterPainter` 会报告缺了它（`WithoutOpenGl::ColorMask`） |
  | 3D 视图的立体框（Q5） | `ViewerDraw::draw3DFrame`，带深度测试 | `Viewer3D::drawBox`，按次序画 |
  | 应用的 GL 控件、矢量层的 OpenGL 退路 | `toonz/sources/toonz`、`toonzqt` | 不适用 |
  | 测试里的旧 GL 画法副本（Q6） | `tests/unit/*_gl` | 不适用 |

- **链接检查管的是产品**：`ci-scripts/check_core_links.sh <构建目录>` 查 12 个核心库，macOS 和 Linux 的 CI 都跑；`--product <程序>` 查核心和壳合在一起的程序，连 OpenGL ES 也算。iPad 演示程序现在就查（`tools/ios/run_demo.sh` 编完就跑，CI 只编不运行时也跑）；AppKit 和 UIKit 的正式壳有了以后，各自的打包步骤加一行。
- 两个 Apple 平台共用的壳代码先放 `toonz/sources/tnzapple/`，等界面库的目录定下来一起搬（2026-12-26，主会话）。
- **“测过”从这里开始**：GL 画布后端的测试（标签 `canvas_gl`，`WITH_CANVAS_GL_TESTS`）进了 Sanitizers 作业，每项在自己的 `xvfb-run` 里用 Mesa 软件渲染跑，泄漏检查照开。工具绘制的 12 项在那个渲染器上的摘要 2026-12-26 补上了（已知问题 162）。
- **放在 Sanitizers 作业，不放 Ubuntu clang 的普通作业**，因为这样连泄漏和内存错误一起查。时间：虚拟机里 59 项一项接一项 135 秒；多编 115 个文件（几乎全是 tnztools）。最近一次 CI 里这个作业 42 分钟，其中编译 11 分钟、测试 28 分钟。估计有编译缓存时多 3 到 5 分钟，第一次没有缓存时多约 10 分钟；推送后以实测为准，经常超过 10 分钟就搬到普通作业。

第 1 到第 10 步已做（8.4 节）。圆盘和色卡原来排在第 4 步，提前到第 2 步一起搬了。

### 8.2 像素基线怎样立

GL 的像素随驱动不同，不能把一份基线拿到所有机器上比。用三种，各管一段：

1. **新旧同场**：旧画法留在测试里，和新画法在同一个进程、同一个上下文里各画一遍，逐像素比。最强，任何机器都能跑。适合不依赖应用状态的绘制（叠加层、公用函数）。旧画法的副本在删 GL 时一起删。
2. **按渲染器存摘要**：工具的 `draw()` 依赖私有状态，没法留副本。测试用固定的假 viewer 和假应用摆好状态，画出来，存摘要，表里按 `GL_RENDERER` 分栏。没有登记过的渲染器只检查两遍相同，并把图写出来，不算通过也不算失败，打印"没有基线"。
3. **IR 的文字记录**：经 IR 之后，`TCanvasRecorder::dump()` 与平台无关，可以进 CI。每个搬过的绘制器都加一份。

全应用一级照旧：并排对照（画布逐像素，与官方版和上一步比）、appdrive。现有用例没有打开过网格、规格框、安全框，第 2 步补一条。

### 8.3 测试放在哪

- 叠加层：`tests/unit/toonzlib_gl`（对照旧画法）与 `tests/unit/toonzlib`、`toonzlib_noqt`（IR 记录与 Skia 像素），都是现有目标。
- 工具：要链接 `tnztools`、`toonzqt`，现有目标都不链，新建 `tests/unit/tnztools_gl`，标 `canvas_gl`。和 `toonzlib_gl` 一样只在 `WITH_CANVAS_GL_TESTS` 打开时编，CI 不开这个选项，所以不进 `workflow_sanitizers.yml` 的目标表和 `tools/vm/env.sh`。

### 8.4 已做的

**第 1 步，钉住。** `tests/unit/tnztools_gl`：假应用、假 viewer，29 张图。工具 10 个 21 张（标尺、控制点、泵、矢量选择、挂钩、跟踪、动画、骨架、几何、橡皮和笔刷的光标），场景 4 个各两张（`Stage::OpenGlPainter`，开关洋葱皮），给第 5 步用。摘要在 `data/tools.txt`，有本机的 AMD Radeon Pro 5700 和 Ubuntu 24.04 的 Mesa 软件渲染两栏；别的渲染器上跳过，只查画了东西、两遍相同。**没钉的**：位图类工具的光标、填充、文字、Plastic、辅助线，以及拾取（`pick()` 在假 viewer 里总是返回"没有"）。第 7 步搬到哪一批，先补哪一批。

**第 2 步，叠加层。** `toonz/viewer/vieweroverlay.h`（toonzlib）收画布和数据，`ViewerDraw` 只剩取数据。旧画法抄在 `toonzlib_gl/test_viewer_overlay.cpp`，7 个视图里逐像素相同；IR 的文字记录在 `toonzlib` 与 `toonzlib_noqt`。圆盘的显示列表去掉了，它带着建表时的背景色，几个 viewer 共用，背景色不同时后建的那个会画错。`draw3DCamera`、`draw3DFrame` 还是 GL（见第 4 步）。

**第 3 步，iPad 只读 viewer。** `toonz/viewer/viewerpicture.h`（toonzlib）：背景、圆盘、色卡，场景，规格框、相机框、安全框，画进一块 CPU 栅格。演示壳多了第六个分段 Viewer，单指平移、双指缩放、双击复位、五个开关。三个场景各三个视图，iPad 模拟器与桌面（带 Qt、不带 Qt）逐字节相同（`tools/ios/compare_camstand.sh`）。没有洋葱皮；相机名和规格框的数字当时没有，第 4 步里补上。

帧时间：1592×1871 像素，iPad Air 模拟器（本机 Intel），`toonz_raster_basic` 一帧 19 到 32 毫秒，每动一下整幅重画。真机没有量。

**第 4 步，`SceneViewer` 其余部分**（立体框除外）。`vieweroverlay.h` 加了关卡编辑时的底色框、预览未就绪的红框、运动路径、定位窗的十字、左上角的状态文字；`toonz` 里只剩取数据（`ViewerDraw`）。运动路径、十字、状态文字原来没列在步骤里，因为同在 `SceneViewer`，一起搬了。

- 对照：旧画法抄进 `test_viewer_overlay.cpp`，7 个视图、平滑开关各一遍，逐像素相同。并排对照加了用例 `viewer_rest`（运动路径、状态文字、3D 视图、冻结），与 033db2564 比画布 0 处不同。
- **局部剪裁**：`TGlCanvas` 的 `clipPath` 遇到落在整像素上的矩形、又不要抗锯齿时，用 `glScissor`，别的照旧用模板。它也管住剪裁期间画布以外的 GL 代码，`paintGL` 因此用一个画布剪裁代替了自己的 `glScissor`。测试：同一个矩形多写一个顶点就不被认出来、走模板，两种画出来的图逐字节相同。
- **清背景留着 `glClear`**，没有换成画布上的填充。清屏是画面表面的事，不受混合状态影响；换成填充就要先假定混合方式没有被前面的代码改过。原生壳由自己的表面来清，`ViewerPicture` 已经是这样。
- **一处行为变了**：3D 视图里打开相机测试时，viewer 退回平面视图，但运动路径还按 3D 的分支画，不跟缩放和平移走。现在按平面视图画。读代码发现，没有截图。
- 顺手修了一处漏画：`draw3DCamera` 的投影里四条连线少了 `glBegin`，从来没画出来（已知问题 165，单独一个提交，画面有变化）。
- 冻结的画面、3D 视图的两个按钮仍是 `glDrawPixels`，Canon 定格拍摄的两处、调试用的帧率图仍是 GL。

**平台字体（Q2）。** `toonz/sources/tnzapple/ttextservice_apple.h`：用 Core Text 和 Core Graphics 实现整个 `TTextService` 接口，不含 AppKit 和 UIKit，两种原生壳共用。`ViewerOverlay::textBy()` 用任一个文字服务给叠加层写字：按屏幕像素大小画成一小块图，再放到画布上，画面没有旋转时对齐到整像素。演示壳的 viewer 用上了，桌面版没有动。

- 对照图：`doc/review/canvas/viewer_text/`。字高与旧字相同，中日文能显示。
- 测试 `AppleTextService.*` 7 项，在 `toonzlib_noqt` 里，只在苹果平台编。查的是位置、对齐、换行、粗体、方向和颜色，不查字形的像素，因为系统一升级就可能变。
- 演示壳导出给逐字节比较的 9 张图不写字，与桌面仍逐字节相同。
- 演示壳里别的用到文字的地方（文字特效、片头板）还没有接这个服务。

**立体框没有搬：深度测试确实起作用**（按 Q5 停下来报告）。地板和侧墙的边线先画（浅色），中线后画（0.7 的灰）。中线比边线远的地方被深度挡住。本机 AMD Radeon Pro 5700，两档缩放、两档深度、9 个 theta、12 个 phi，共 432 个视角：

| 比什么 | 不同的视角 | 差多少 |
|---|---|---|
| 去掉深度测试 | 367 | 一般视角 1 到几个像素，在中线的端点；地板或墙侧对着人时整条线，最多约 700 像素。右上角“俯视”“侧视”两个按钮正好到这样的视角 |
| 去掉深度测试之后，再把三维点在 CPU 上投影成二维 | 21 | 1 到 4 像素，舍入 |

改画的次序补不齐：地板或墙的投影窄于 3 到 20 像素时先画中线，另加一档缩放后的 648 个视角里，相同的约 310 个，差 1 到 4 像素的约 250 个，差 100 像素以上的仍有 14 到 22 个，都是几乎侧对着人的角度。

**决定（2026-12-26，主会话）：两边有意不同。** Qt5 版的立体框留着 GL 和深度测试，画面不变；原生壳按次序画，没有深度测试。两种画法在上表 432 个视角里有 367 个不同：一般视角只在中线的端点差 1 到几个像素，明显的差别只在几乎侧对的角度，是两种浅灰谁压着谁。`draw3DCamera` 用 `GL_ALWAYS` 画，不受影响，第 5 步搬了。原生壳的画法已经写好（`Viewer3D::drawBox`），演示壳在用。

**第 5 步，场景内容。** 目标是让没有 OpenGL 的壳画得出桌面 viewer 里的场景；桌面上能一份代码两边用的，就换成同一份。

- **3D 视图**：`toonz/viewer/viewer3d.h`。`Look`（平移、缩放、两个角度）给出每一层平面的二维仿射，影线、相机框、立体框都按它画。`RasterPainter::setLook()` 让 CPU 画家逐层换仿射，`ViewerPicture` 加了 3D 选项。
- **网格与 Plastic**：`toonz/viewer/stagemesh.h`。网格线、堆叠次序、刚度的着色两边共用；变形后的画面在 CPU 上用画布的三角网格加贴图画，栅格、Toonz 栅格、矢量、子摄影表都能贴。以前 CPU 画家遇到它们只能放弃。
- **演示壳**：Viewer 分段多了“3D”按钮（单指转动，双指平移、缩放），多了 `stage_showcase`、`plastic_basic` 两个场景。图在 `doc/review/canvas/viewer_3d/`。
- 桌面的画面：网格和影线与旧画法逐像素相同（`toonzlib_gl` 的 `StageMeshGl`、`Viewer3DGl`，旧画法抄在测试里）。相机框改成先投影再画，80 个视角里 16 个差 1 到 4 像素，是舍入。并排对照 `viewer_rest`、新加的 `viewer_plastic`，画布与改之前 0 处不同（与 033db2564 比，只多 165 的那四条线）。
- CPU 画的 Plastic 与 GL 的位置相同，边缘不同：GL 的贴图是阶梯边，CPU 的有抗锯齿。

**留在 GL 上的**，与原计划不同，清单在 8.1 节末。理由：Q1 定下来以后，GL 画家只有 Qt5 版在用，原生壳走 `RasterPainter` 的 CPU 路，将来接 Metal 后端。这些贴图带着显存缓存，搬到 GL 画布上画面不会更好，只多一份出错的机会。

**第 6 步，输入去 Qt。** 壳和工具之间的头文件都不含 Qt 和 OpenGL 了，在 `toonz/sources/include/tools/`：

| 头文件 | 内容 |
|---|---|
| `toolevents.h` | `TMouseEvent`（自己的按键枚举，坐标是 `TPointD`）、`TKeyEvent`（键、修饰、文字、是不是粘贴） |
| `toolviewport.h` | `TToolViewport`：工具向 viewer 要的东西，加了 `getDevPixRatio()` |
| `toolmenu.h` | `TToolMenu`：工具往右键菜单里加命令、动作、开关、分隔线 |
| `inputmanager.h`、`inputstate.h`、`track.h`、`keyhistory.h`、`tooltimer.h` | 笔刷的输入流水线，计时改用 `steady_clock` |

- `TToolViewer` 还是 Qt5 版的 viewer 基类（`QOpenGLWidget` 加 `TToolViewport`），搬到自己的 `toolviewer.h`；`tool.h` 不再带进部件。
- 换算只在 `sceneviewerevents.cpp` 一处。键和鼠标按键的数值特意与 Qt 的相同，由 `static_assert` 盯着；修饰键的数值不同，所以 `TKeyEvent` 不给出那几位，只能问 `isShiftPressed()`、`isCtrlPressed()`。改的时候漏过一处 `modifiers() & Qt::ControlModifier`，照样编得过，Ctrl 加方向键变成移一整格；是下面的新用例抓到的，现在这样写编不过。
- 菜单与原计划不同，不是返回命令名的列表：骨架和 Plastic 的菜单项带勾选、带当场的对象，列表装不下。
- `updateEnabled()`、`disableString()` 返回 `std::wstring`。
- **对照**：appdrive 加了按键、打字、鼠标、右键菜单、工具选项等 8 种步骤和两条用例（`tools_keys`、`tools_menus`，共 158 步，18 个工具），记录取自这一步之前的应用（033db2564），新应用逐字节相同。
- **盯着的检查**：`layout.viewer_includes` 逐个编上表的 8 个头文件，间接带进 Qt 或 GL 就失败。
- 工具的 `.cpp` 里仍有 Qt（`tr()`、撤销说明、对话框、`TProperty` 的界面文字），也还用着 `TTool::getApplication()`，不属于这一步。

**第 7 步，工具绘制与拾取。** 工具的 `draw()` 收一个 `TToolPainter`，所有工具都经它画；点手柄用同一段 `draw()` 对着 `TCanvasHitTester` 再跑一遍，全在 CPU 上。`tnztools` 不再直接链接 OpenGL、GLUT、`Qt5::OpenGL`，只因为取色器还链着 GL 视图库 `tnzglview`。

| 新东西 | 在哪 | 做什么 |
|---|---|---|
| `pushId()`、`popId()` | `TCanvas` | 给中间画的东西一个编号；只有记录器和命中测试看它 |
| `TCanvasBlend::Contrast` | 画布 | 选区框的反差混合；Skia 没有现成的，用自己的 blender |
| `TCanvasHitTester` | `core/canvas` | 哪个编号在指针下面，规则见 6.2 节 |
| `TToolPainter`；`strokegeneratorpainter.h` 的两个函数 | `core/toonzlib/viewer` | 工具画图用的一层；正在画的笔画的预览 |
| `TGlToolPainter`、`TToolHitTester` | `toonzglview` | Qt5 版 viewer 上的那两个，文字仍是 GLUT 的字 |

- **先钉住再搬。** 搬之前补了全部工具的画面（`test_tool_states.cpp`，103 个用例、1220 张图，后来加了一个）和 55 张“每隔 6 像素点一下是哪个手柄”的图，摘要按驱动登记。搬完以后逐像素相同，例外只有：浮动位图选区的边（可见，单独一个提交，对照图在 `doc/review/phase3/step7/`）；辅助线和 Plastic 骨架的线有舍入，测试图里每张最多 8 个像素差 1 到 2 级，应用里约一百个像素的抗锯齿差一档；FloorBump 特效横线手柄的名字现在整个字框都能点，原来只有笔画能点。
- **与原计划不同：没有分批。** 基类的虚函数和所有覆盖一起改，一个提交。公用函数（`toolutils`、特效手柄、辅助线）被各批共用，分批就要新旧各留一份；有上面的图盯着，一次搬完更稳。
- **`SceneViewer::pick()`** 只跑工具的 `draw()`，不再重画整个 viewer；3D 视图的矩阵在 CPU 上算。viewer 冻结时照旧什么也点不中。
- **GL 清零（2026-12-26 补完）**：RGB 取色工具原来自己读帧缓冲，现在问 viewer 要像素（`TToolViewport::readPixels()`），平均色在 CPU 上算；`tnztools` 不再链接 `tnzglview`。源码检查 `layout.tools_without_opengl` 没有例外了；链接检查 `ci-scripts/check_core_links.sh` 也查 `tnztools`（库和未定义符号两样）。
- **画在 viewer 上的东西不用 Qt 画（同日补完）**：气泡、挂钩标记、骨架工具的图号框和箭头改经文字服务（`TTextService`，加了 `textBounds()`、`drawEllipse()`、`TextDontClip`）画成图再贴；桌面上那个服务就是 `QPainter`，在 1、1.25、1.5、2 倍屏上与旧的逐像素相同，Apple 的服务也有了这几样。偏好“在笔画末端画光标”原来用 `QPainter` 直接画在 GL 控件上，也改成贴图；并且只在位置变了才要求重画，旧代码每画一帧都要求下一帧（读代码）。光标正好落在半个像素上时，旧画法有一行重复，新的没有（8 个像素）。
- **`tnztools` 里还有的 Qt 绘制**，同一项源码检查列了名单，14 个文件：工具选项栏、光标管理、屏幕取色（都是 Qt 应用的控件）；软画笔的渐变、文字工具的字形轮廓、剪贴板图片、套索的遮罩（画进图像里的，不是画在 viewer 上的，换掉会改输出）。
- **没有 GL 时缺的**：`TToolPainter::Shell` 不给就不画文字，画布不支持的矢量样式也留空。原生壳用到工具时实现它。
- **暂时没人用、没有删的**：`tglAlphaOnlyColorMask`、`tglBuildMipmaps`、`tglGetBounds`，第 8、11 步一起清。
- **真的应用里也比过**：并排对照新用例 `tools_handles`（编辑、选择、骨架、Plastic 的手柄，平面和 3D 视图），连同 viewer 的另外 9 条，拿第 6 步的应用比；除了上面那一处舍入，画布逐像素相同。
- **钉图时顺手发现的老问题**，已修：跟踪工具的右箭头（168）、编辑辅助线工具偶尔无故选中一条辅助线（169）、反向动力学的数组用错 `delete`（170）、工具里的九处泄漏（171）。泄漏以前没报，是因为软件渲染器上没有摘要的用例标成“跳过”，把它盖住了；现在 104 个用例都有摘要。
- **验证**（89054fcee）：iMac 全量（无 Qt 744、TSan 743、Qt 1324）和 Linux 四个作业（asan 1310、gcc 与 clang 各 1147、Fedora 只构建）都没有失败；appdrive 24 份记录不变（ce257b505，之后只改了测试和文档）。Windows 构建未验证。

**第 10 步，编辑命令进库**（主会话把它提到第 8、9 步之前，原生壳先用得上它）。格子、画、关卡、关键帧、时间表的帧和子表的命令连同撤销搬进 `core/toonzlib`，不带 Qt。新文件：`tkeyframecmd`、`tsheetcmd`、`tsubsheetcmd`、`tsubsheetclonecmd`、`tlevelcmd`、`keyframedatacore`。

- **接口**：每个命令收一个 `TXsheetCmdContext`（8 个句柄加 13 个回调：选中、通知、问用户、翻译好的名字……），返回 `TCmdResult`（做没做、为什么没做）。Qt 应用在 `tapp.cpp` 里填一次；对话框、菜单、剪贴板、选区留在界面。
- **先录再搬**：appdrive 加了 10 条用例（现在 34 条），记录取自搬之前的应用。搬完 30 条逐字节相同，4 条不同的都是旧命令做错的地方，见提交说明。
- **行为改动**（全部不是画面）：移动选中的关键帧只算一次撤销；什么也没改的命令不进历史；关键帧、播放范围、改画、删帧的撤销恢复原样，旧的按数值重建，丢掉插值和循环；这些撤销会把场景标成已改；锁住的列不再被移动和粘贴关键帧；克隆出的关卡按列的次序命名，旧的按内存地址；打开子表的撤销回到打开它的格子。完整清单在 2ab3a2b44 的说明里。
- **搬的时候抓到的老问题**：已知问题 172 到 174，已修。照旧留着的两条：折叠、展开子表的撤销不把子表从关卡表里拿走；撤销克隆、粘贴列以后，空列的特效节点还在。

**第 8 步，单张图像的窗口。** flipbook、画布上的预览、弹出窗口里的 9 个小样图和色轮，画法都在核心，画在一个 `ImagePicture::Surface` 上：

| 新东西 | 在哪 | 做什么 |
|---|---|---|
| `imagepicture.h` | `core/toonzlib/viewer` | 一张图像在一个窗口里：通道、对比、加载框、安全框、棋盘底、网格、骨架线；`RasterSurface` 在 CPU 上画 |
| `TGlImageSurface` | `toonzglview` | Qt 应用的 OpenGL 窗口。同一份画法，栅格仍是 `glDrawPixels` |
| `colorwheel.h` | `core/toonzlib/viewer` | 色轮的布局、取色、画面 |
| `lut3d.h` | 同上 | 显示器校准表：读 `.cube`、`.3dl`，换算颜色和整张画面 |

- **Qt 应用里画面不变**：测试里留着旧画法的副本（`old_imagepainter.h`、`old_colorwheel.h`），逐像素比，差 0；例外是色轮上的小方标正好落在两行像素之间时换一行（最多 24 个像素），色轮里零星像素差一级。真的应用里也比过（并排对照新用例 `image_windows`，7 个小样图窗口、flipbook、预览），所有窗口逐像素相同；色轮单独各跑一次，点、拖取到的颜色相同。取色逐点比过四种大小的窗口，全部相同。
- **CPU 上**：栅格图逐像素相同；棋盘格的边和矢量线按各自的取舍，另定容差。
- **小样图现在不会因为浮点图像崩溃**（已知问题 175）。
- `PlaneViewer` 的子类只剩一个 `paint(Surface &)`，两三行。`m_useTexture` 那条路从来走不到，删了。
- **校准**：核心算颜色；Qt 应用的窗口照旧用着色器过一遍。原生壳可以用 `Lut3d::convert(raster)`，以后换成 Metal。只认 UTF-8（旧的靠 Qt 还认 UTF-16 的文件，没有软件写这种）。
- **界面里还有的 GL**：`sceneviewer.cpp`、`viewerdraw.cpp`（viewer 自己的），偏好设置里的 30 位显示检查，图标生成器里网格和样条的小图标（样式小图、矢量图标在 CPU 上画，GL 只是退路），`dummyprocessor.cpp`（没有入口的调试代码）。

**第 9 步，着色器特效。** 特效本身（参数、端口、要多大的图）和接口文件的解析回到 `core/stdfx`，不带 Qt。跑程序的一方在 `ShaderPrograms`（`stdfx/shaderprograms.h`）后面，有两个：

| | 跑什么 | 用在哪 |
|---|---|---|
| OpenGL（`tnzstdfxgl`） | GLSL 文件本身，任何接口都行 | 桌面应用、tcomposer，和以前一样 |
| CPU（`shaderprogramscpu.cpp`） | 自带的 9 个，用 C++ 照着写了一遍 | 没有 OpenGL 的程序：无 Qt 构建、iPad、以后的原生壳；桌面上显卡没有着色器时也用它 |

- **每个着色器的决定**：自带的 9 个都改 CPU，不等 Metal。一帧 1920×1080 在这台 iMac 上，八个用 13 到 161 毫秒，与走显卡差不多（显卡每帧都要新建上下文、来回拷贝，约 140 到 190 毫秒）；`radialblurGPU` 要 1.2 秒，每个像素最多取 4,000 个点。
- **用户自己写的着色器**：没有 OpenGL 时照旧是占位，场景照读、存回不变、不画。要画就得有 GLSL 编译器，等 Metal 后端再说。
- **流动画笔**也回到核心，走画布；`tnzstdfxgl` 只留它的 OpenGL 画法，`NEXTTOONZ_VECTOR_RASTERIZER=gl` 时用。
- **CPU 画得对不对**：没有噪点的 5 个（光晕、HSL 混合、闪光、两种模糊）与 Linux 基线相同，最多 0.01% 的像素差两级以上；靠噪点的 4 个差 0% 到 6%。与本机显卡比，前 5 个相同（不到 1% 的像素），后 4 个同类而不同图：噪点是正弦值的最后几位，每种显卡都不一样，以前在两台机器之间就不同。
- **桌面输出**：四个用到这些特效的场景，新旧 tcomposer 逐字节相同，两种矢量画法都比了。随后单独一个提交改了一处：macOS 上没有 transform feedback，着色器算不出输入要多大，现在由 CPU 算（已知问题 15）。画比相机大时，两种模糊和闪光在画面边上的内容有变化，与 Linux 一致；图在 [review/phase3/step9](review/phase3/step9/README.md)。
- **查出并改了一个**：太阳光晕在 AMD 的 Mac 上画出两倍的光芒（已知问题 176），现在各机器都画设定的道数。
- 两份程序要一起改：改了 GLSL 文件，也要改 C++ 那份，对照测试是 `tests/unit/toonzlib_gl/test_shader_programs.cpp`。
- 没有动：`pins.cpp`（没有调用者，留给所有者定）。
- **原生壳要做的**：把 `stuff/library/shaders/*.xml` 带进包里，启动时调 `loadShaderInterfaces()`。演示壳已经这样做了。

**工具库拆开**（步骤表之外，主会话加的）。工具进了 `core/tnztools`，不带 Qt；选项条等留在 `toonz/sources/tnztoolsqt`。文字工具后来也进去了，字形经 `TTextOutlines` 向程序要。见 [nexttoonz_native_shell_tools.md](nexttoonz_native_shell_tools.md) 第 6 节。本文前面写的 `tnztools` 指拆开之前的那个库。

**第 11 步，收尾。** 壳还没有，能做的都做了：

- **核心里没有 OpenGL 的代码了，不编译的也没有。** 删掉 `tvectorrenderer.cpp`、`macofflinegl.*`、几段只在调试构建里编译的 GL 绘制，以及只在调试构建里登记的样式 `OutlineViewerStyle`（编号 99，正式版从来没有）。用 GLU 的网格细分头文件和 `offscreengl.h` 挪到用它们的 GL 库旁边。`layout.tools_without_opengl` 现在查整个 `core`；计划里“`gl*(` 调用为 0”按它算，它列着 7 个名字像而不是的。
- **产品的链接检查**：`check_core_links.sh --product` 现在能沿着一个程序查它带的每个库，也能查整个 `.app`（里面的每个程序和库）。拿 Qt 应用的包试过，会报错。
- **壳出现之前谁来代替它**：工具的测试程序，它链接的就是壳要链接的（核心、工具、Skia、Metal），只差壳自己。macOS 的查 11 个文件，iPad 的查静态链接成的 4 个程序，加上演示应用；都没有 Qt、OpenGL、OpenGL ES。查的地方：`tools/full_run.sh`、macOS 无 Qt 作业的 `noqt_test.sh`、`run_ios_noqt.sh`。
- **AppKit 壳有了**（2026-12-27，[nexttoonz_native_shell_tools.md](nexttoonz_native_shell_tools.md) 7.9 节）：本机全量和 macOS 的无 Qt 检查都查 `NextToonzNative.app`（14 个程序和库）。UIKit 的壳出来时照样加一行。

### 8.5 拖动时一帧要多久（2026-12-26）

先只量了现状（下面第一张表），再按主会话定的顺序做了前两步，重量了一遍（“只画变了的”那一段）。2026-12-27 又量了平移、缩放、转动和换帧，把合成和矢量分给了多个线程（“第二轮”那一段，**现在的数字看那里**）。

**量的是什么。** `nexttoonz_drag_bench`：画面区 5120×2880（iMac 5K 全屏），场景三到四列，每列与 1920×1080 的摄影机一样大：铺满的彩色背景、有线有色的 Toonz 栅格、200 条矢量笔画、（全彩用例）一张局部的彩色图；工具在最上面一列上拖 120 步。每一步之后同一帧两条路各画一遍：桌面现在的 OpenGL，和原生壳用的 CPU 画布。i7-10700K，Radeon Pro 5700，单位毫秒，中位数，括号里是 95% 分位。机器上没有别的工作，只有两个系统进程各占着一个核。两条路画出的图平均差不到 0.5 级。没有算进去的：Qt 控件和系统合成那一层，两边都没有。

| 拖动 | 工具处理一个事件 | 工具要求重画的部分 | OpenGL，只画要求的 | OpenGL，整个画面区 | CPU 画布，整个画面区 |
|---|---:|---:|---:|---:|---:|
| 画笔，矢量 | 0.05 以下 | 0.1% | 28 (43) | 109 (127) | 232 (248) |
| 画笔，Toonz 栅格 | 0.3 | 0.2% | 10 (12) | 103 (109) | 244 (270) |
| 画笔，全彩 | 0.7 | 0.1% | 9 (11) | 119 (125) | 259 (270) |
| 选区，矢量 | 0.1 | 100% | 94 (101) | 93 (98) | 245 (261) |
| 选区，Toonz 栅格 | 0.05 以下 | 100% | 101 (109) | 100 (107) | 259 (278) |
| 选区，全彩 | 0.05 以下 | 100% | 115 (122) | 115 (123) | 264 (282) |
| 画笔，矢量，只有这一列 | 0.05 以下 | 0.1% | 26 (43) | 27 (42) | 156 (164) |
| 画笔，Toonz 栅格，只有这一列 | 0.3 | 0.2% | 0.5 (0.7) | 35 (39) | 62 (70) |
| 画笔，矢量，画面区 2560×1440 | 0.05 以下 | 0.1% | 26 (41) | 47 (61) | 105 (112) |
| 画笔，Toonz 栅格，画面区 2560×1440 | 0.3 | 0.2% | 7 (9) | 31 (34) | 106 (114) |

CPU 画好的图还要拷给显卡：5K 是 11 毫秒，2560×1440 是 3 毫秒（偶尔 40 和 13）。

所以按现在的画法，三四列的场景在 5K 上，画布这条路拖动时每秒约 4 帧；桌面画笔每秒 35 帧以上，桌面拖选区每秒 9 到 11 帧。60 帧每秒的预算是 16.7 毫秒。

**时间花在哪。**

1. **画布每次画整个画面区。** 画笔每一步其实只动了 0.1% 到 0.2%，桌面靠这个（只重画要求的那一块）才跟得上手；画布那条路现在没有“只画一块”。选区不同：工具每一步都要求重画全部，桌面也一样慢。
2. **场景的各列占 CPU 那一帧的八九成**（三四列时 204 到 234 毫秒）。逐列单独量：

   | 列 | OpenGL | CPU 画布 |
   |---|---:|---:|
   | 铺满的彩色背景 | 59 | 58 |
   | Toonz 栅格 | 35 | 35 |
   | 局部的彩色图 | 25 到 30 | 23 到 29 |
   | 200 条矢量笔画 | 9 | 123 到 132 |

   - 栅格列两条路一样贵，因为是同一段代码：`TRop::quickPut()` 在 CPU 上单线程把图放大到画面区，每帧重做，图没变也重做。桌面的“整个画面区”慢也是因为它。
   - 矢量笔画是两条路差别最大的地方：显卡 9 毫秒，CPU 约 130 毫秒。取样看，其中四分之三是 Skia 填充抗锯齿路径，近五分之一是给边缘描那圈半像素的细线。也是单线程，笔画没变也每帧重画。
3. **其余的**：场景自己的一层（清空、合成）13，桌面颜色和色卡 6.5，背景 3，摄影机框 1.6；工具自己画的东西，画笔 0.1 到 3，浮动选区 12 到 14。
4. **桌面矢量画笔那 28 毫秒里有 18 毫秒是工具自己**：预览线分成很多小网格，每个小网格都单独设置、恢复一遍 OpenGL 状态。CPU 画布画同样的东西是 3 毫秒。

**没有量的**：iPad 真机；真的应用里从手到屏幕的延迟；旋转过的画面；几十列的场景。

**顺序和理由**（主会话定，2026-12-26）：① 画布只重画变了的那一块；② 没变的列留着上一次的结果；③ 重量同一张表，画笔一步的目标是中位数 16 毫秒以内；④ Skia 的 Metal 后端排在最后，只在数字说明还需要时才做。理由：CPU 画布每帧全画不能当原生壳的日常路径；先接 Metal 也解决不了，因为栅格列那段 `quickPut()` 在两条路上一样贵，是同一段 CPU 代码。①、② 必须不改变任何一个像素；Qt 5 应用的 OpenGL 路径不动。

**只画变了的（①、②，已做）：`ViewerPicture::Kept`**

- **怎样知道变了哪里。** 不靠调用的人说全，而是自己比：矢量图、网格、色卡、摄影机框记下画它们的每一次画布调用（内容的校验值加所占的范围），栅格记下放在哪、怎样放、每 64×64 一块的校验值，再和上一次比。工具给的脏矩形（`TTool::Viewer::invalidateRect()` 的那个，连同它在改哪张图，`ViewerPicture::Changes`）一路传到这里，只用来说**哪里不用看**；说不清就都看，结果一样，只是慢。
- **只重画那一块。** 碰到这一块的笔画整条画在一张草稿上，再只取这一块（Skia 裁剪后的边缘不保证与不裁剪时相同，所以不靠它裁剪）；`TRop::quickPut()` 加了“只写这个矩形”的参数，定点数的位置不变。工具自己画的东西每次整个画，画之前先恢复它上次盖住的地方。`changed()` 说出这次哪里变了，给显卡只拷那一块。
- **留着没变的列。** 变的地方超过画面区的 1/16 时（拖选区），把变了的那一列以下的合成一张留着；它以上的栅格列各留一张放大好的（最多四张）。
- **例外。** 三维视图、只有 OpenGL 能画的东西，照旧整个画。变了的那一列**以上**的矢量列，在变的那一块里要重画（先画到一层上再合成，舍入会差一级，不是逐位相同）。
- **不改像素，怎样保证。** 测试 `KeptAtRandom`：七列各种图的场景，随机地画、移、改透明度、换颜色、移摄影机、换视图、换工具画的东西，每一步都和整个重画的逐位比，并查 `changed()` 盖住了所有变了的像素；11 个参考场景逐帧来回也比；故意改坏三处，测试都会失败。基准程序每个用例拖到最后也比一次。

重量的结果（同一台机器、同样的用例；含工具和拷给显卡；毫秒，中位数，括号里 95% 分位）：

| 拖动 | 只画变了的 | 其中：场景 | 工具自己画的 | 拷给显卡 | 对照：画布整个画 | 对照：OpenGL，只画要求的 |
|---|---:|---:|---:|---:|---:|---:|
| 画笔，矢量 | **9.8** (16.4) | 2.5 | 3.6 | 3.8 | 248 | 28 |
| 画笔，Toonz 栅格 | **5.8** (8.7) | 5.5 | 0.05 | 0.3 | 259 | 10 |
| 画笔，全彩 | **5.0** (8.0) | 4.7 | 0.05 | 0.3 | 273 | 9 |
| 选区，矢量 | 113 (148) | 91 | 13 | 9 | 258 | 94 |
| 选区，Toonz 栅格 | 24 (30) | 4.0 | 15 | 4 | 262 | 101 |
| 选区，全彩 | 20 (23) | 3.9 | 12 | 4 | 266 | 115 |
| 画笔，矢量，只有这一列 | **8.7** (15.0) | 2.5 | 3.1 | 3.3 | 154 | 26 |
| 画笔，Toonz 栅格，只有这一列 | **2.5** (3.2) | 2.2 | 0.04 | 0.3 | 62 | 0.5 |
| 画笔，矢量，画面区 2560×1440 | **5.0** (8.1) | 0.8 | 3.1 | 1.1 | 105 | 26 |
| 画笔，Toonz 栅格，画面区 2560×1440 | **3.0** (4.4) | 2.7 | 0.03 | 0.2 | 106 | 7 |

（最后一列是第一次量的数，不含拷给显卡，OpenGL 不需要。）

**画笔的目标达到了**，5K 上 5 到 10 毫秒，不需要 Metal。没有到 60 帧每秒的：

- **拖矢量选区，113 毫秒**：200 多条大笔画每一步真的都变了，占画面区六成，时间全在 Skia 单线程填充路径上。桌面也要 94 毫秒。要更快只能把填充分给多个线程，或者换到显卡上。
- **拖栅格选区，20 到 24 毫秒**：一多半是工具自己画的浮动选区（那张图每步放大一次）。桌面是 100 毫秒以上。
- **平移、缩放、转动视图，以及换帧**：什么都变了，还是整个画，这一步没有解决，见下面第二轮。

**第二轮：视图移动和换帧（2026-12-27）**

用例加了平移、放大三倍后平移、缩放、转动、换帧；画面区除 5K 和 2560×1440 外加了 iPad Air 的 2360×1640。场景还是三列。机器还是同一台 iMac，**iPad 那几行只是同样多的像素，不是 iPad 的速度**。

做了三件事，都不改变任何一个像素：

- **合成分给多个线程。** `TRop::quickPut()` 的几个查看用内核和 32 位的 `TRop::over()` 按行分块（`TParallel`，全程序共用，连调用的线程在内最多 8 个，`NEXTTOONZ_THREADS` 可改，1 是单线程）。每个像素的算法没有动。
- **矢量分给多个线程。** `TCanvasSplitter` 把一张图的绘制拆成小份，记下每份占哪里、要等哪几份；互不相碰的同时画在同一张图上，压在别人上面的等下面的先画完。
- **整个重画时不再来回拷贝。** 原来 `Kept` 整个重画比直接画还慢 20 到 50 毫秒；现在只剩工具那一层的一次拷贝和几毫秒的比较。

结果（毫秒，中位数，括号里 95% 分位；含工具和拷给显卡）：

| 视图移动 | 之前 | 现在 | 其中：比较 | 拷给显卡 | 对照：桌面 OpenGL，之前 | 现在 |
|---|---:|---:|---:|---:|---:|---:|
| 平移，5K | 309 (394) | 79 (86) | 3.6 | 12 | 97 | 34 |
| 放大后平移，5K | 256 (272) | 84 (94) | 3.7 | 13 | 128 | 44 |
| 缩放，5K | 290 (357) | 83 (98) | 3.6 | 12 | 94 | 35 |
| 转动，5K | 305 (334) | 82 (92) | 3.7 | 12 | 113 | 38 |
| 换帧，5K | 222 (244) | 74 (80) | 3.6 | 10 | 95 | 35 |
| 平移，2560×1440 | 126 (142) | 33 (38) | 3.5 | 3.2 | 30 | 14 |
| 放大后平移，2560×1440 | 85 (94) | 29 (35) | 3.6 | 3.3 | 40 | 19 |
| 缩放，2560×1440 | 129 (153) | 33 (43) | 3.5 | 3.2 | 29 | 14 |
| 转动，2560×1440 | 130 (148) | 36 (39) | 3.8 | 3.4 | 39 | 16 |
| 换帧，2560×1440 | 109 (126) | 32 (37) | 3.5 | 3.0 | 29 | 14 |
| 平移，2360×1640 | 118 (129) | 31 (36) | 3.5 | 3.6 | 26 | 13 |
| 放大后平移，2360×1640 | 93 (105) | 30 (35) | 3.5 | 3.5 | 40 | 18 |
| 缩放，2360×1640 | 117 (151) | 34 (41) | 3.6 | 3.7 | 28 | 14 |
| 转动，2360×1640 | 130 (153) | 33 (36) | 3.4 | 3.4 | 36 | 14 |
| 换帧，2360×1640 | 100 (112) | 29 (33) | 3.5 | 2.5 | 26 | 14 |

| 拖动 | 上一轮 | 现在 | 对照：桌面 OpenGL，只画要求的，现在 |
|---|---:|---:|---:|
| 画笔，矢量 | 9.8 (16.4) | 9.3 (16.5) | 31 |
| 画笔，Toonz 栅格 | 5.8 (8.7) | 4.2 (5.8) | 9.8 |
| 画笔，全彩 | 5.0 (8.0) | 4.2 (6.0) | 9.5 |
| 选区，矢量 | 113 (148) | 50 (55) | 37 |
| 选区，Toonz 栅格 | 24 (30) | 23 (27) | 49 |
| 选区，全彩 | 20 (23) | 21 (25) | 51 |
| 画笔，矢量，只有这一列 | 8.7 (15.0) | 8.3 (14.8) | 27 |
| 画笔，Toonz 栅格，只有这一列 | 2.5 (3.2) | 2.6 (3.3) | 0.4 |
| 画笔，矢量，画面区 2560×1440 | 5.0 (8.1) | 4.8 (8.0) | 26 |
| 画笔，Toonz 栅格，画面区 2560×1440 | 3.0 (4.4) | 2.4 (3.7) | 7.5 |

- **桌面应用也快了，而且已经生效。** Qt 5 应用的 OpenGL 路径没有动，但它的栅格列本来就用同一个 `TRop::quickPut()` 放大，所以 5K 上整个画面区从约 100 降到 35 到 50 毫秒。输出逐位不变。
- **怎样保证逐位相同。** `Parallel.QuickPutAndOverMakeTheSamePixels`（各种图、转或不转、整张或一块，1 个和 7 个线程）、`CanvasSplitter`（400 张随机的图，任意允许的先后，1 个和 3 个线程）、`Kept.TheSamePixelsHoweverManyThreads`（九个参考场景，1、2、5、8 个线程），`KeptAtRandom` 照旧。这些在线程检查器（TSan）下也通过。
- **还没有到 60 帧每秒**：视图移动和换帧在 2560×1440 上约 30 毫秒，5K 上约 80 毫秒。大片互相压着的矢量填色分不开，八个线程只快一倍。

**平移能不能只画露出来的一条：量过，现在不做**

原想把留着的画面整体挪位，只画露出来的那一条，要求逐位等于整个重画。

- 栅格列、视图没有转动：可以，相差 0 个像素（一次挪 1000 像素时差 2 个，能算出来补画）。视图转动 10° 时差几个到约 2000 个像素。
- 矢量列不行。Skia 用单精度坐标，形状跨过 512、1024、2048 这类位置时舍入不同；碰到画面边缘的形状裁剪也不同。2560×1440 上矢量列挪 17 像素差 8 到 693 个像素，挪 300 像素差约 900 到 1400 个，最大差 29 级。能事先证明不变的只有小笔画。

| 方案 | 像素 | 得到什么 | 结论 |
|---|---|---|---|
| A. 只在没有矢量列、视图没有转动时挪位，其余整个重画 | 不变 | 估计 5K 上从约 43 降到 24 毫秒，只惠及纯栅格的场景 | 不做：要写不少证明代码，以后会被 B 取代 |
| B. 画在钉在场景上的固定方格里（512×512 一块），“整个重画”就定义为画出所有方格 | 原生壳那条路变一次：矢量列约 0.1% 到 0.4% 的像素，都在线条边缘，个别差到 192 级 | 平移、转动过的视图、任何内容都成立；方格直接当显卡纹理，手势中的缩放和转动也用得上 | **壳那一步的既定方向** |
| C. 现在不挪，每次整个重画 | 不变 | 上面表里的数字 | **现在的做法** |

- B 量过的代价（只有矢量列，5K，八个线程）：画满全部方格 20 到 114 毫秒，不分方格是 12 到 79 毫秒；平移满 512 像素补画一列 3 到 17 毫秒。
- **选 C 的理由**（主会话定，2026-12-27）：B 的好处要靠壳把方格当纹理用才拿得全，现在做一半，到时还要改。B 和纹理、手势中的缩放转动一起设计，放在 AppKit 壳里做。
- **到时要做的**：B 会改变原生壳那条路的像素，要登记为输出变化并告诉所有者。Qt 5 应用和渲染输出不受影响。
- **缩放和转动**仍超过 16 毫秒，同样留到那时定，两个办法：手势进行中先显示变换过的旧画面、停手后重画清晰的（外观变化，要所有者点头）；或者用 Skia 的 Metal 后端。

**内存**

画面都是画面区大小、每像素 4 字节。至少三张，有栅格列时四张；只画一部分时多留一张底图；拖大块时再留变的那一列以下的两张和以上的最多四张。`setMemoryLimit()` 设总量上限，不设是 512 MB，放不下的就不留，画得慢一些但画出来的一样；`memory()` 说现在用了多少；`clear()` 全部还掉。

| 画面区 | 一张 | 至少（有栅格列） | 不设上限最多 | 默认上限下最多 |
|---|---:|---:|---:|---:|
| 5120×2880 | 56 MB | 225 MB | 619 MB | 506 MB |
| 2560×1440 | 14 MB | 56 MB | 155 MB | 155 MB |
| iPad Air，2360×1640 | 15 MB | 59 MB | 162 MB | 162 MB |

iPad 的壳应当自己设上限；设 104 MB 就是七张，够留底图和下面的两张。

怎样重跑见 [tools/bench/README.md](../tools/bench/README.md)。

---

## 9. 定下的问题

| | 问题 | 状态 | 决定 |
|---|---|---|---|
| Q1 | 桌面长期用 Qt 还是 AppKit 壳 | 已定（所有者） | 走原生：macOS 用 AppKit，iPad 用 UIKit；不做 Qt6；Qt5 版保留到追平为止，Linux 上可以长期留着。见 plan D2 |
| Q2 | viewer 里的小字（相机名、规格框的数字、手柄提示）怎么画 | 已定（主会话）；出对照图给所有者看 | 平台字体，经现有的文字服务。过渡期桌面仍用旧画法，像素不变；演示壳和以后的原生壳用平台字体，中日文能显示（旧的 GLUT 字体画不出） |
| Q3 | 叠加层放哪 | 已定（2026-12-25，主会话） | 先放 toonzlib 的单独子目录：`core/toonzlib/viewer/`，头在 `toonz/viewer/`；工具进核心时再建 `core/tools`。从第一天起不含 Qt 和 GL 头，连间接的都不行，由测试 `layout.viewer_includes` 问编译器来保证 |
| Q4 | 过渡期桌面画面的标准 | 已定（主会话） | GL 后端上逐像素不变；做不到的逐条单列，附对照图，由主会话看 |
| Q5 | 3D 视图改成逐层仿射（3.2 节） | 已定（主会话） | 做。2026-12-25 量过：层不受影响，立体框受影响。2026-12-26 定：Qt5 版的立体框留着带深度测试的 GL 画法，原生壳用按次序画的 `Viewer3D::drawBox`；两边有意不同，432 个视角里 367 个不同（8.4 节） |
| Q6 | 旧 GL 画法的副本 | 已定（主会话） | 留在测试里，GL 后端在就留着；文件头写明来源提交和“只作对照物” |
| Q7 | 遮罩列（TAB Pro） | 已定（主会话） | 保留 GL 画法，不搬，登记为“没有界面能到达”（已知问题 161）；删 GL 时再问所有者 |
| Q8 | 完成判据 | 已定（主会话），按 Q1 收窄 | 产品的库和程序不链接 GL、GLU、GLUT、GLEW，由链接检查保证。Q1 之后限定到核心和原生壳；Qt5 参照版和 Linux 版可以链接 GL（8.1 节末的决定） |

除 Q5 的立体框以外，都是 2026-12-25 定的。

---

## 10. 风险与未验证事项

- **点线的起点。** 画布文档记过：AMD 的 macOS 驱动在一次"什么也没改"的 `glLineStipple` 之后，会从别处开始点线。GL 后端已经避开这种调用。叠加层几乎全是点线，第 2 步最先碰到它。如果对不上，用 `tools/gltrace` 比两边的调用序列。
- **回读的矩阵与传入的矩阵舍入不同。** `glGetDoublev` 读回来的可能是单精度过一遍的值。`TGlCanvas::pixelSize()` 为此仍回读。改成显式传值的地方可能差最后一位，进而改变圆的分段数。
- **`RasterPainter` 在 CPU 上画整屏的速度。** 桌面 viewer 不受影响（仍走 GL）。iPad 上未量。
- **工具状态依赖全局。** 640 处 `getApplication()` 意味着假应用要填够多的句柄，第 1 步的工具基线能覆盖哪些工具，要做了才知道。
- **`TTool` 是静态对象**，构造时登记。测试程序链接 `tnztools` 就得到全部工具，但它们的偏好项（`TEnv`）会读设置目录，必须在沙箱里跑。
- **Windows**：代码跟着改，不验证。
- **Qt 应用的手感**（拖动时的刷新次数、延迟）自动测试看不到，第 7 步以后要人试一遍各个工具。

---

## 11. 附录 A：测量口径

- 范围：版本库里的 `.cpp`、`.h`、`.mm`、`.c`，去掉 `thirdparty/`；去掉注释和字符串之后，匹配 `gl`、`glu`、`glut`、`tgl` 后接大写字母的标识符再接左括号。声明也算一处；`#if` 不管真假都算。
- 工具层：`toonz/sources/tnztools` 与 `toonz/sources/include/tools`。
- 撤销类：顺着 `class X : public Y` 找到 `TUndo` 为止，只认写在同一行的第一个基类，模板和多重继承的第二个基类会漏。
