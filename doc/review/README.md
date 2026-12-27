# doc/review：审阅材料

所有者据以做决定的对照图，跟着提交走，在 GitHub 和 iPad 上直接能看（`doc/nexttoonz_layout.md` 4.7 节，Q1 的决定 (a)）。

规矩：

- 位置：`doc/review/<主题>/<步>/`，每个主题一个 README（内容索引、总量和预算），每一步的 README 说明图怎么读、怎么重做。
- 只放所有者要看的成品：三联图、接触印样、放大局部。原始的逐帧输出放本机的 `local/runs/`，不进版本库。
- 单张不超过 300 KB；每个主题的总量写在它的 README 里。超出预算时转单独的仓库（Q1 的 (c)）。
- 普通 git，不走 LFS。`doc/**` 在 workflow 的 `paths-ignore` 里，加图不触发构建。
- 改了这里或任何文档后跑 `tools/docs/check_links.py`。

| 主题 | 内容 | 总量 |
|---|---|---|
| [canvas](canvas/README.md) | 画布 IR 迁移（Phase 1）第 2 到 9 步的 OpenGL 与 Skia 对照 | 见它的 README |
| [phase2](phase2/README.md) | 核心去 Qt（Phase 2）里改变渲染结果的步骤：第 10a 步的动画调色板 | 见它的 README |
| [phase3](phase3/README.md) | viewer 与工具上画布（Phase 3）：iPad 只读 viewer，工具今天的画法 | 见它的 README |
| [native_shell](native_shell/step1/README.md) | AppKit 壳与 Qt 应用并排：第一步 | 约 0.2 MB |
| [tlv_thumbnails](tlv_thumbnails/step1/README.md) | `.tlv` 缩略图的位置（已知问题 185） | 约 0.1 MB |
