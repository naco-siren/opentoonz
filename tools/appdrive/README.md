# appdrive：照脚本操作应用，记下每一步改了什么（macOS）

用来钉住编辑命令的现状：第 21 步（`doc/nexttoonz_core_noqt.md` 9.17 节）把命令从界面搬进核心，搬之前和搬之后的应用按同一份脚本各跑一遍，日志必须逐字节相同。开发工具，不参与产品构建，CMake 不编它，CI 不跑；全量（`tools/full_run.sh`）用 `--check` 在 `brix` 上跑全部用例（`tools/brix/README.md`）。

```bash
tools/appdrive/drive.py <NextToonz.app> <输出目录> tools/appdrive/cases/*.txt
tools/appdrive/drive.py <NextToonz.app> <输出目录> fuzz:stage_showcase:3:80
tools/appdrive/drive.py --compare <目录甲> <目录乙>
tools/appdrive/drive.py --compare tools/appdrive/records <目录>
tools/appdrive/drive.py --check <NextToonz.app> <输出目录>
```

`--check` 跑 `cases/` 里的全部用例（后面写了用例文件就只跑这几个），然后核对：每条都跑完（`DONE`）、日志里没有 `CACHE` 行、每份日志与 `records/` 里的记录逐字节相同。有一条不对就返回 1，并打印是哪条、怎么看差别。全部约半小时。

- 应用总是经 `tools/sandbox/run_app.py` 启动：设置、素材、工程都是 `/private/tmp/nt_appdrive` 里的副本，碰不到真的设置；应用用自己的剪贴板，不动本机的；不进程序坞、不抢焦点。那个目录是固定的（日志里因此没有随机路径），所以同一时间只能跑一份。
- `driver.mm` 编成动态库插进应用，用本检出的头文件编译。新旧两版应用如果在驱动用到的类上布局不同，旧应用要用它自己那个提交的检出来跑。
- 画面区的缩放和原点由驱动定死（一个像素是 0.5，原点在整点上），不随显示器变：应用自己会把摄影机框放进画面区，画面区多大又看主显示器，矢量画笔的平滑和点中什么都跟着它变（已知问题 182）。
- 一条用例一到两分钟。输出放 `local/runs/appdrive/`。
- `records/` 是 `cases/` 在应用里的记录，也就是钉住的行为。有意改变行为时重录，提交说明里写明哪几行变了、为什么（`Fixtures-Update:`）。

## 日志

每个步骤一行，下面缩进的是它引起的变化，没有变化就什么都没有：

| 行 | 内容 |
|---|---|
| `signals` | 发出的通知（场景、表、列、帧、级别、选择等），`*2` 是两次 |
| `current`、`selection` | 当前行、列、级别、对象、所在的表；当前的选择 |
| `history` | 撤销栈的位置、总数、最上面一条的类型和说明文字 |
| `top`、`top col NN` | 当前表的列数、帧数；每列的类型、名字、父节点、开关，`行:级别.帧` |
| `sub …` | 子表，格式相同 |
| `level …` | 级别的类型、路径、每帧图像的摘要 |
| `file` | 级别集合和表按存盘格式写出来的摘要；全文在输出目录的 `files/<摘要>.txt` |
| `clipboard`、`scene` | 剪贴板里是哪种数据；场景改没改过 |
| `ASKED`、`ANSWER` | 弹出的对话框和按钮；选了哪个。没有给答案的一律关掉 |
| `texts …` | 文字工具的历史窗口（开过之后才有）：开着没有、在哪一页、正文、字体和格式、每条记录、按钮；`preview` 是 Preview 页的大小和摘要，图在 `files/<摘要>.png` |
| `returned` | 步骤没有做成，或者函数有返回值 |
| `CACHE misplaced` | 图像缓存里登记错的地址（`TImageCache::misplacedAddresses()`），每个 id 只记一次。新建的图碰巧落在这个地址上就会被当成那个 id 的图（已知问题 99、157），所以不论这次撞没撞上，有这一行就是错 |

最后一行是 `DONE`。没有的话就是应用崩溃或超时，看 `<用例>.app.log`（里面有调用栈）。

## 步骤

用例的第一行写说明（`#`），然后 `scene <参考工程的场景>`，再往下一行一步。行和列从 0 数起。

| 步骤 | 做什么 |
|---|---|
| `do MI_X` | 执行菜单命令 |
| `undo`、`redo` | 撤销、重做 |
| `answer <问题的一部分>=><按钮>` | 以后弹出这个问题时按哪个按钮；`2+Apply`：先选第 2 个选项，再按 Apply |
| `cells r0 c0 r1 c1` | 选格子，当前位置移到左上角 |
| `columns a b …` | 选列 |
| `frames <级别> <帧> …` | 在级别条里选帧，不存在的跳过 |
| `current r c` | 当前行和列 |
| `keyframes r,c …` | 选关键帧（那里有没有都行） |
| `rename <级别\|-> <帧> …` | 给选中的格子改内容，等于在格子里打字；写几对就每列各一对 |
| `extend r0 c0 r1 c1 <插入> <向上> r …` | 选这些格子，拖它们的拖柄，依次经过各行 |
| `move r0 c0 r1 c1 <键> r,c …` | 选这些格子，拖着走；键：`s` Shift、`c` Ctrl、`a` Alt、`-` 没有 |
| `movecolumns <抓住的列> c …` | 拖选中的列 |
| `preset <帧率>` | 做一个带帧率的输出预设，在 Output Settings 里选它 |
| `load <工程里的文件> …` | 从当前格起导入，留在原处（如 `+drawings/vec_wave.pli`、`+drawings/bg_gradient..png`） |
| `newdefault <类型>`、`namecolumn <列> <名>` | 新建级别的窗口什么都不改就点 OK；给一列改名，空着是恢复原名 |
| `point <键> r,c …`、`grab <键> r,c …` | 在摄影表的窗口部件上，从第一个格子按下，经过其余的，松手；`grab` 按在格子的把手上，空格子没有把手，就等于 `point` |
| `mark fixed\|moving r …` | 在标尺上洋葱皮标记的位置，从第一行按下，经过其余的，松手；按在当前行上，拖的就是当前帧 |
| `opacity fixed\|moving r <百分比\|auto>` | 那个标记的不透明度，在它的小窗口里设 |
| `ruler r <菜单项>` | 标尺右键菜单里的一项 |
| `range r …` | 抓住播放范围在第一行的那一端，拖过其余的 |
| `played once\|loop [n [numbers\|cells <行>]]` | 播放，写下依次到过的行；`loop` 到第 n 张停。后两个只有 Qt 应用的驱动认：放到第五张时在标尺的数字或第一列的格子上点一下 |
| `toggle eye\|lock c` | 点那一列的眼睛（在画布上看不看得见）或锁 |
| `addframes <从> <到> <步长>` | “添加帧”弹窗按确定 |
| `newlevel vector\|toonz\|raster <名> <从> <到> <步长> <增量>` | “新建级别”弹窗按确定 |
| `removelevel <名>` | 从场景里删掉级别 |
| `tool T_X`、`draw x0 y0 x1 y1` | 换工具；用当前工具画一笔 |
| `press <l\|m\|r> <键> x,y …` | 在画布上按下鼠标，依次移到各点，松开。坐标是从画布正中量起的逻辑像素，y 向上；键同 `move` |
| `hover <键> x,y …`、`double x,y` | 不按键移过各点；双击 |
| `key <键名> <键> [文字]`、`type <文字>` | 给画布一个按键（键名同 Qt 的快捷键写法，修饰键多一个 `k`：小键盘）；逐字输入。`returned wanted` 是工具要这个键，`left to the shortcuts` 是留给快捷键 |
| `clipboard <文字>` | 把文字放上应用自己的剪贴板 |
| `menu x,y [<菜单项>]` | 在画布上点右键，记下弹出菜单的各项（`[x]` 是勾上的）；给了菜单项就选它 |
| `option <属性>=<值>` | 改当前工具的一个选项，属性用它在代码里的名字 |
| `style <号>`、`newstyle <页>`、`newpage`、`namestyle <名>`、`namepage <页> <名>` | 当前级别的调色板：选样式，新建样式和页，给当前样式、给一页改名。做完把整个调色板记进日志 |
| `color <r,g,b,a> …`、`wheel <h,s,v> …` | 把当前样式的颜色依次拖到这几个值，在最后一个松手；后一个按色轮的数（0–359、0–100、0–100） |
| `reply <按钮>` | 下一个弹出的问题按哪个按钮，只管一次 |
| `file <文件名>` | 下一个文件对话框选哪个文件（工作目录里的）；没有给就取消。驱动让应用用 Qt 自己的文件对话框，系统的它够不着 |
| `write <文件名> <内容>`、`fill <文件名> <字节数>`、`read <文件名>` | 在工作目录里写一个文件（`\n`、`\t`、`\r`、`\xNN` 是一个字节）、写一个那么大的文件、把一个文件的内容记进日志 |
| `texts button <按钮>`、`texts text <文字>`、`texts row <n>`、`texts tab Source\|Preview` | 在文字工具的历史窗口里按按钮、换掉正文、选一条记录、换页 |
| `texts font\|style\|size\|format <值>`、`texts linebreaks 0\|1` | 同一窗口的字体、样式、字号、文档格式、保留换行 |
| `texts kept` | 等草稿存盘，把 `typetool.ini` 记进日志 |
| `pref <名> <值>` | 改首选项，名字见 `driver.mm` 的 `preference()` |
| `flip` | 换时间表的方向 |
| `save <路径>` | 存场景（工作目录里） |
| `put r c <级别\|-> <帧> <数>`、`lock c 0\|1`、`name c <名>`、`expression c <式子>` | 布置现场，不进撤销 |

`fuzz:<场景>:<种子>:<次数>` 是随机的步骤，同一个种子总是同样的步骤；最后撤销 25 次、重做 25 次。它用来对照两版应用，不存记录：应用自己在一些组合下会崩溃，两版要停在同一步。

`fuzz.py` 的 `timeline()` 从同样的随机步骤里只留时间轴有的那些；`cases_native/timeline_random_*.txt` 是用它写出来的，算式在文件的第一行。

## 不带 Qt 的应用

`native.py` 用同样的步骤驱动 AppKit 的 `NextToonzNative.app`，与 Qt 应用并排比（`doc/nexttoonz_native_shell_tools.md` 7.7、7.9 节）。`native_driver.mm` 同样插进去，造 `NSEvent` 直接交给画面区的视图；产品里没有测试代码。

```bash
tools/appdrive/native.py --ratio 2 <NextToonz.app> <NextToonzNative.app> <输出目录>
tools/appdrive/native.py --check <NextToonzNative.app> <输出目录>
tools/appdrive/native.py --alone --ratio 2 --window 2560x1440 <NextToonzNative.app> <输出目录> tools/appdrive/cases_shell/times.steps
```

- 第一条跑 `cases_native/`，加上 `cases/` 里的 `drag_extend` 和 `drag_move`：两边写下的画、摄影表、撤销栈和存出的文件要逐位相同。`--ratio` 是一点几个像素，跑到那样的屏幕上去；1 倍时没有那样的屏幕也行。
- 第二条跑 `cases_shell/`，只有壳才有的：菜单、面板问什么、按键、时间轴（`ruler_drag`、`cells_drag`、`grip_drag`、`tab_drag`、`layer_drag`、`layer_twice`、`layer_right`、`right`、`line`、`pinch_line`、`wheel_line`）。记录在 `records_shell/`。
- `key` 是造出来的按键，菜单认不出 ⌫；`hit` 是系统的键盘事件，要窗口在最前面。`held <图名> grip_drag …` 在松手之前拍一张；`field <名字>` 点进数字框（`click` 点中的是同名的滑块）。
- 其中 `panels.txt` 用真的鼠标和键盘事件操作选项条和工具栏（`click`、`choose`、`slide`、`type`、`says`，按 VoiceOver 念的名字找控件），窗口要在最前面，**会抢走焦点**。所以第二条和下面量时间的都在没人用的 Mac 上跑：`tools/brix/run.sh`。
- 第二条还比一次缩放停手后的画面：`View > While Zooming` 的三种方式各来一遍（`cases_shell/settled.steps`），要逐位相同；不同就把图和日志留在 `local/runs/native-settled/`。
- 第三条量时间（画、平移、缩放、拖选项条的滑块、换帧），结果在标准错误里，包括几张画面是全的、停手后多久全部画好。这几秒窗口会盖在最前面，不收鼠标，也不抢焦点。
- 两个应用并排量“从事件到窗口变了”：`tools/appdrive/native.py --seen <NextToonz.app> <NextToonzNative.app> <输出目录>`，步骤是 `cases_shell/seen.steps`，办法写在 `seen.h` 开头。约一分半钟，窗口盖在最前面。这个时刻比真的显示早，不能与第三条的数比。
- 工作目录是 `/private/tmp/nt_appdrive_native`，也只能同时跑一份。
- 两个驱动都有的步骤里多了 `saveall <路径>`（场景和级别一起存）和 `look <名>`（存一张图到 `files/`）；只有壳有的写在 `native_driver.mm` 开头。
