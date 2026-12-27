# AppKit 壳第二步：方格（2026-12-27）

同一幅画面画两遍：左边是原来的办法（整幅一次画，工具画在上面），中间是方格拼的，右边是两者的差，放大四倍、反色，白就是相同。1280×960 像素，由 `ShellViewportTest.LooksAsDrawnInOneGo` 存下（设 `NEXTTOONZ_TOOL_PICTURES`），截最不一样的地方放大 7 倍。数字和原因在 `doc/nexttoonz_native_shell_tools.md` 8.7 节。

| 图 | 不同的像素 | 最多差 |
|---|---:|---:|
| `vector_edges.png`，矢量线的边缘 | 497（0.04%） | 27 级 |
| `selection_box.png`，选择框，反色的虚线 | 0 | 0 |
| `dashes.png`，正在拉的斜虚线，只有全彩栅格上有 | 30，零散的单个像素 | 黑白互换 |

![矢量线的边缘](vector_edges.png)

![选择框](selection_box.png)

![斜虚线](dashes.png)
