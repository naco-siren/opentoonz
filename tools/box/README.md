# tools/box：在家里的 Linux 机器上跑 Linux 检查

一条命令把一个提交送到家里的 Linux 机器上，照 GitHub 的 Linux 作业构建、测试，再把结果取回来。2026-12-25 起，合并前的 Linux 检查用它，不等 GitHub 的 CI（规矩见 `doc/nexttoonz_cli_ci.md` 4.2.1 节）。

```bash
tools/box/run.sh HEAD            # quick：合并前必跑
```

```bash
tools/box/run.sh HEAD full       # 里程碑前
```

- 检查的是**提交**，没提交的改动不在里面。提交推到那台机器上的裸仓库（`run/<提交>` 分支），不经过 GitHub。
- `tools/full_run.sh` 里已经有它（`linux`，编译过了就在后台开始，跑的是默认的两个作业）；这里是单独跑的办法。
- 结果在 `local/runs/box/<时间>_<提交>/`，先看 `summary.txt`：每步的耗时、没过的测试、golden 有多少帧与基线逐像素相同、内存和交换区最多用了多少、磁盘各占多少。每个作业一个文件夹，里面是每步的日志、`LastTest.log` 和 CI 会上传的那份结果包（`results/`）。
- 退出码：0 全过；1 有作业没过；3 那台机器没有应答。
- 连接断了，那边照常跑完。用 `NT_BOX_RUN=<时间>_<提交>` 加同一条命令可以接着等。
- 同时只跑一轮，后来的排队。

| 组 | 作业（workflow 里的名字） | 容器 | 做什么 |
|---|---|---|---|
| `asan` | Sanitizers：`asan-ubsan` | ubuntu:24.04，clang | `asan` 预设，全部 ctest，包括 GL 画布，查泄漏 |
| `gcc` | Linux：`Ubuntu`（gcc） | ubuntu:22.04 | `ci-linux` 预设，全部 ctest，安装后冒烟 |
| `clang` | Linux：`Ubuntu`（clang） | ubuntu:22.04 | 同上；golden 的 Linux 基线来自这个作业 |
| `fedora` | Linux：`Fedora` | fedora:latest | 只编译 |
| `quick`（默认） | `clang` 和 `asan` | | 合并前必跑。`clang` 管“核心和工具不链接 Qt、不链接 OpenGL”的检查和优化构建，`asan` 都没有（2026-12-26 起；之前只有 `asan`，工具库在 Linux 上仍链着 OpenGL 就没有查出来） |
| `full` | 四个作业 | | |

## 那台机器

环境变量 `NT_BOX_HOST` 是它在 ssh 里的名字，默认 `nuc6`（2026-12-26 起的专用机）。脚本里没有写死别的，换机器只要一条命令：新机器装好 Ubuntu，能用密钥登录、有免密 sudo，然后

```bash
tools/box/bootstrap.sh <ssh 名字>
```

它装 podman（免 root）和几个小包，建裸仓库，建好四个作业的镜像，约 9 分钟。重复跑无害。

同时跑几个，按机器自己算，写在 `summary.txt` 开头：编译 = 线程数；链接 = 内存 GB ÷ 4，至少 1；测试 = 线程数的四分之三。要改就设 `NT_JOBS`、`NT_LINKS`、`NT_TESTS`。

没有应答时 `run.sh` 马上退出，不等。这时 `asan` 改用本机的 lima 虚拟机（`tools/vm/`），另外三个作业没有本地替代，看 GitHub。

### 磁盘

第一次搭在一台只剩 36 GB 的机器上，没有设限，镜像加构建目录把那块盘写满过一次。所以现在有三道限制，设在机器那一侧（`job.py`）：

- 空闲不到 25 GB（`NT_FREE_GB`），或者自己占的已经超过 60 GB（`NT_LIMIT_GB`），作业不开始，写明原因；
- 跑到一半空闲不到 10 GB，停掉那个作业；
- 每个作业只留一份镜像、一份构建、一份 Skia，新的建好就删旧的；日志只留最近 10 次；ccache 的上限用 workflow 自己写的。

每次的 `summary.txt` 末尾写着一共占了多少、还剩多少。2026-12-26 四个作业都跑过之后，`~/nexttoonz` 8.9 GB，镜像 20.2 GB（podman 为容器里的用户号把每个镜像另存一份，所以是镜像大小的两倍）。

东西都在 `~/nexttoonz`（裸仓库、每个作业的检出和构建、ccache、Skia、`runs/`），加上 podman 自己存的镜像。不用这台机器了，全部删掉：

```bash
ssh <ssh 名字> 'podman ps -aq --filter name=nexttoonz- | xargs -r podman rm -f; podman images -q "localhost/nexttoonz-*" | xargs -r podman rmi -f; rm -rf ~/nexttoonz'
```

## 怎样做到和 GitHub 一样

`job.py` 不抄一份步骤：它读**那个提交里的** workflow 文件，照着做。

- 镜像：作业写的发行版，加作业自己的 “Install libraries” 里列的包。包的清单变了才重建。
- 步骤：作业里每个 `run:` 原样执行，路径、环境变量都和 GitHub 上一样。`uses:` 的步骤（检出、缓存、上传）由机器上的文件夹代替。遇到不认识的条件或 `${{ }}` 就报错停下，所以 workflow 改了不会悄悄漏跑。
- GitHub 的 Ubuntu 镜像自带、作业没有写明的东西，在 `RUNNER_PACKAGES` 里。其中 `fonts-dejavu-core` 和 `fonts-liberation` 影响画面：少一个，`golden_fx_sweep_font_a` 就不过。

和 GitHub 不同的地方：并行度；没有 sudo；libtiff 和构建目录留着，下次只编改了的。

## 基线

2026-12-25 用提交 f9bf2c335 比过，35 个场景、326 帧，要求每个像素都相同（golden 测试本身留容差）：

| | 与基线逐像素相同 |
|---|---|
| 基线取自 CI 的 clang 作业的场景（位图、特效，以及只在 Linux 上比的 `fx_sweep_font_a`、`fx_sweep_gpu_a`、`vector_styles`） | `clang`、`gcc` 两个容器里都全部相同 |
| 基线在 Mac 上画的场景（带矢量的，2026-11-16 起） | 不同，81 帧，都在容差以内。CI 上也一样，这是编译器和数学库的差别 |
| `shader_fx` 第 4、5 帧 | 22.04 容器差 1 个像素，24.04 容器相同 |

`gcc` 和 `clang` 两个容器互相比，326 帧全部相同。所以 Linux 的 golden 基线可以从 `clang` 容器取，GL 画布的基线从 `asan` 容器取（只有这个作业编 GL 测试），不必等 CI。用基线之前先看图，提交带 `Fixtures-Update:`。

## 耗时

2026-12-26 在 `nuc6` 上量的（i7-6770HQ，4 核 8 线程，16 GB 内存；同时 8 个编译、3 个链接、6 个测试），单位秒：

| 作业 | 镜像 | Skia | 编译 | 测试 | 冷，合计 | 热（只改了测试） |
|---|---|---|---|---|---|---|
| `asan` | 180 | 369 | 701 | 1091 | 约 39 分钟 | 14.7 分钟 |
| `gcc` | 160 | 350 | 1148 | 112 | 约 30 分钟 | 1.8 分钟 |
| `clang` | 和 gcc 共用 | 共用 | 1015 | 178 | 约 20 分钟 | 2.9 分钟 |
| `fedora` | 177 | 不编 | 1153 | 不测 | 约 22 分钟 | 6 秒 |
| `quick` | | | | | 约 1 小时 | 约 18 分钟 |
| `full` | | | | | 约 1 小时 52 分钟 | 约 20 分钟 |

- 改了核心的头文件，热构建会接近冷构建，但镜像和 Skia 不用重做。
- `asan` 的测试时间基本由 `cli_tcleanup` 一项决定（ASan 下约 12 分钟）。
- 内存最多用到 8 GB（Fedora 编译），没有用到交换区。

