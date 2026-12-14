# sidebyside：和官方发行版并排对照（macOS）

同一份用例同时喂给几个版本的应用，比结果：哪里与官方版不同，是不是有意的。界面交互的验收靠它（`doc/nexttoonz_core_noqt.md` 8.126 节和第 10 节 2026-12-14 的决定）。开发工具，不参与产品构建，CI 不跑。

```bash
PY=<主检出>/local/cache/venv/bin/python   # 要 numpy 和 Pillow，tools/setup/bootstrap.sh 建的
$PY tools/sidebyside/sidebyside.py run \
  --app official=/Applications/OpenToonz.app,/Applications/OpenToonz/OpenToonz_stuff \
  --app phase0=<快照>/OpenToonz.app,git:6d043a367 \
  --app ours=toonz/build/toonz/OpenToonz.app,git:HEAD \
  tools/sidebyside/cases/*.txt
$PY tools/sidebyside/sidebyside.py report <输出目录>   # 改了登记以后重新比，不重跑
$PY tools/sidebyside/test_sidebyside.py               # 工具自己的测试，不启动应用
```

- `--app 名字=程序包,stuff`。stuff 是一个目录，或 `git:<提交>`（取那个提交的 `stuff/`）。第一个是拿来比的标准，最后一个是要看的；给三个时，中间那个只用来分清差异是谁的。
- 输出默认在 `local/runs/sidebyside/<日期>_<时刻>_<提交>/`：`index.html` 给人看，`report.json` 给程序看。有未登记的差异、没跑完的用例或没过的检查时返回 1。
- 一条用例约 15 到 40 秒，几个应用同时跑。窗口会出现在别的窗口后面，不动鼠标，启动时焦点离开不到四分之一秒。

## 怎样驱动，怎样看

`hands.m` 编成一个小动态库插进应用，三件事：合成鼠标键盘事件、截窗口图、读无障碍树。**硬约束：只用系统框架，不包含、不链接、也不按名字去找应用或 Qt 的任何东西**，所以官方版、我们的、将来的 AppKit 版用同一个。`build.py` 每次编都检查它的包含、链接和符号，不合格就不留下库，也就一个应用都不启动。读不到的状态只从存出的文件和截图看，不要给它加别的本事。

为了能在后台跑，它还做几件杂事：应用不进程序坞，启动后把焦点还回去；复制粘贴用应用自己的剪贴板；面板窗口在应用不在前台时也不隐藏；不带 Cmd 的键先交给菜单、再交给窗口。AppKit 版的剪贴板（`NSPasteboard`）还没有处理，到时候要补。

所有应用用同一个房间（`room.ini`：工具栏、画布、时间表），窗口的内容区一样大，所以内容区里的坐标通用。

## 启动前后的检查

每次启动自动做，写进报告；有一项不过，这次的结果就不算数。

| 什么时候 | 查什么 |
|---|---|
| 启动前 | 动态库编出来了，合格；程序包和 stuff 都是副本；`SystemVar.ini` 里只有沙箱的路径；装载应用自己的核心库问一遍，各目录都落在沙箱里（`paths.cpp`）。不过就不启动 |
| 启动时 | 经 `tools/sandbox/run_app.py --no-read`：真目录既不能写也不能读 |
| 结束后 | 没有打开过真目录里的文件；进程都没了；真目录里没有新的或改过的文件；系统剪贴板没有变；没有崩溃报告；系统确实禁止了它读写真目录 |

## 比什么

| 层 | 怎样比 |
|---|---|
| 画布 | 每一步截下的画布逐像素比，不留容差 |
| 文件 | 用例新建或改过的工程文件。`.tnz`、关卡先抹掉每次存都会变的（历史里的时间和次序、已知问题 68 和 138 的两种次序），再逐字节比；png 逐像素比 |
| 整窗截图 | 成对存进 `index.html`，由人或模型判读，**工具不判**。工具只报告能确定的：某一步做不成、弹了不同的对话框、开的窗口不同、一边变了另一边没变。两边都没变的步骤也列出来：多半是用例写错了 |

## 登记“有意不同”

`known_differences.yaml`，分三类：`upstream`（1.8.0 到分叉基点之间上游改的）、`phase1`（Phase 1 认可的渲染变化）、`phase2`（Phase 2 的行为修复）。规矩：**没登记的差异先当作我们的回归来查，查清原因才登记**，理由里写提交号或文档；范围（`bounds`）按量得的值留一点余地，不要放宽到能藏住别的东西。归属栏是拿第三方推的线索，不是结论。

## 写用例

`cases/<名字>.txt`，第一行 `#` 是说明：

| 写法 | 做什么 |
|---|---|
| `scene vector_basic` | 打开参考工程里的场景 |
| `answer <按钮> to <文字>` | 预先说好：出现含这段文字的对话框时按哪个按钮。没说好的对话框算这一步做不成 |
| `menu Edit/Copy Cells` | 按标题走菜单。标题随选择变（选中格子时是 Copy Cells）；不可用的项算做不成 |
| `tool Brush Tool`、`button Next Frame` | 点主窗口里那个标题的按钮 |
| `cell 3 0`、`cells 1 0 3 0` | 点一个格子（行 列，从 0 起）；从一个拖到另一个 |
| `stroke 300 300 600 420` | 在画布上按下、经过各点、放开（画布左上角为 0 0） |
| `key cmd+z`、`key b` | 按键。没有 Cmd 时不能带 Shift、Option、Control：菜单会按当时的输入法认，结果不定 |
| `files outputs 8` | 等工程的那个目录里有了 8 个 png |

跑完先看报告里“画面没有变的步骤”：除了复制、渲染这类操作，有一条就说明用例没做到想做的事。
