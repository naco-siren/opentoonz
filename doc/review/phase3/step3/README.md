# 第 1、3 步：iPad 只读 viewer 与钉住的画面

- `ipad_viewer.png`：演示壳的 Viewer 分段，场景 `toonz_raster_basic`，五样叠加层全开。圆盘、相机底色、相机框、安全框、规格框都经画布 IR 由 Skia 在 CPU 上画。同样的画面与桌面逐字节相同（`tools/ios/compare_camstand.sh`）。自己开：`tools/ios/run_demo.sh`，点第六个分段。
- `pinned_drawings.png`：桌面 viewer 上工具和场景今天的 OpenGL 画法，`tests/unit/tnztools_gl` 记的 29 张（各截中间 400×300）。以后搬工具时逐像素与它们比。重做：给那个测试程序设 `NEXTTOONZ_TOOL_PICTURES=<文件夹>`。

## 图

![ipad_viewer.png](ipad_viewer.png)

![pinned_drawings.png](pinned_drawings.png)
