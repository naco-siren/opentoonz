# 时间轴：看和走

原生壳的窗口，macOS 12.7.6，单倍屏，画布 1280×776。由 `tools/appdrive/cases_shell/` 里的 `timeline.txt`、`timeline_looks.steps`、`timeline_kinds.steps` 拍下。

| 图 | 是什么 | 看什么 |
|---|---|---|
| `layers.png` | `stage_showcase`，19 层里最上面的六层，停在第 6 帧 | 层的名字、眼睛、锁；一张画从哪帧停到哪帧；第 12 帧以后颜色深一些，场景到那里为止 |
| `dark.png` | 同上，系统的深色外观，第 12 帧 | 颜色取自 Qt 应用的 Default 主题，浅色时取自 Light 主题；小菱形是关键帧 |
| `drawn.png` | 新场景里画了三张，又在第 2 列第 2 帧画了一张 | 格子随画随长；第 3 帧没有画，自动停在上一张；选中的一格有蓝框 |
| `sound.png` | `sound_column` | 声音列是一段画着斜线、有名字的格子，不能在这里改 |

做法见 [`nexttoonz_native_shell_tools.md`](../../../nexttoonz_native_shell_tools.md) 9.11 节。
