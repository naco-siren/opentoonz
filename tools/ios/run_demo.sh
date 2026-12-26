#!/bin/bash
# Builds the iPad demo shell (toonz/sources/ios_demo, step 14.1 of
# doc/nexttoonz_core_noqt.md) for the iOS simulator, installs it in an iPad
# simulator and starts it.
#
#   tools/ios/run_demo.sh [--build-only] [<skia-pack dir>]
#
# Run from anywhere in the checkout. <skia-pack dir> is the unpacked
# skia-pack for the simulator of this Mac (iosSim-Release-x64 on Intel,
# iosSim-Release-arm64 on Apple Silicon); by default NEXTTOONZ_IOS_SKIA, or
# skia-pack/iosSim-Release-<arch> next to the checkout. --build-only stops
# after making the app (CI). NEXTTOONZ_IOS_SIMULATOR picks the simulator
# (a name or UDID); by default the first iPad there is, or a new one.
# NEXTTOONZ_IOS_DEMO_WORK is where it builds (default build/ios-demo).
#
# What it says to the person running it is in Chinese: it is for the
# project's owner to try.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
build_only=0
if [ "${1:-}" = --build-only ]; then build_only=1; shift; fi
arch=$(uname -m)
skia=${1:-${NEXTTOONZ_IOS_SKIA:-$root/../skia-pack/iosSim-Release-$([ "$arch" = x86_64 ] && echo x64 || echo arm64)}}
work=${NEXTTOONZ_IOS_DEMO_WORK:-$root/build/ios-demo}

fail() {
  echo >&2
  echo "出错了：$1" >&2
  [ -z "${2:-}" ] || echo "怎么办：$2" >&2
  exit 1
}

# --- what it needs
command -v xcrun > /dev/null ||
  fail "找不到 xcrun，也就是没装 Xcode 或它的命令行工具。" \
       "从 App Store 装 Xcode，然后在终端运行：sudo xcode-select -s /Applications/Xcode.app"
xcrun --sdk iphonesimulator --show-sdk-path > /dev/null 2>&1 ||
  fail "Xcode 里没有 iOS 模拟器的 SDK。" \
       "打开 Xcode > Settings（设置）> Components（组件），装上 iOS 平台；装好后再运行一次本脚本。"
ls "$skia"/out/*/libskia.a > /dev/null 2>&1 ||
  fail "找不到 iOS 模拟器用的 Skia 预编译包（skia-pack）：$skia" \
       "用 ci-scripts/skia/skia_pack.sh 取一份（会下载），或者把它的目录作为参数传给本脚本。"
[ -f "$root/thirdparty/tiff-4.0.3/libtiff/tif_config.h" ] ||
  fail "仓库里的 libtiff 还没配置过（桌面构建会做这一步）。" \
       "在 thirdparty/tiff-4.0.3 里运行 ./configure，或者先照常编一次桌面版。"

# --- the core, as the iPad tests build it, and the app
echo "编核心（第一次要几分钟，之后只编改过的）……"
started=$SECONDS
. "$root/tests/unit/tnzcore/ios_core.sh" simulator "$work" "$skia" ||
  fail "编核心失败，上面是编译器的输出。"
echo "  （用了 $((SECONDS - started)) 秒）"

demo=$root/toonz/sources/ios_demo
app=$work/NextToonzDemo.app
rm -rf "$app"
mkdir -p "$app/levels"
echo "编演示程序……"
started=$SECONDS
"${ios_cxx[@]}" "${ios_core_flags[@]}" -fobjc-arc -I"$demo" \
    -I"$root/toonz/sources/tnzapple" -framework ImageIO \
    "$demo/main.mm" "$demo/demo_core.cpp" \
    "$root/toonz/sources/tnzapple/ttextservice_apple.cpp" \
    "${ios_core_objects[@]}" "${ios_core_libs[@]}" -o "$app/NextToonzDemo" ||
  fail "编演示程序失败，上面是编译器的输出。"
"$root/ci-scripts/check_core_links.sh" --product "$app/NextToonzDemo" ||
  fail "演示程序链接了 Qt 或 OpenGL，上面是检查的输出。"
cp "$demo/Info.plist" "$app/"
levels=$root/tests/fixtures/reference_project/drawings
cp "$levels"/tz_rect.tlv "$levels"/tz_rect.tpl "$levels"/vec_circle.pli \
   "$levels"/bg_gradient.0*.png "$app/levels/"
# a minimal stuff folder (step 18e, decision Q18-H: the shell's arrangement,
# not where the iPad product keeps its settings): the configuration files,
# the project folders' names and the default settings; no interface (qss,
# translations, icons, rooms); of the library, the shader effects' interfaces
# (step 9 of doc/nexttoonz_phase3_canvas.md: the programs are in the core)
stuff=$root/stuff
mkdir -p "$app/stuff/config" "$app/stuff/profiles/layouts" "$app/stuff/projects"
cp "$stuff"/config/*.txt "$stuff"/config/*.xml "$stuff"/config/*.ini "$app/stuff/config/"
cp -R "$stuff"/config/fdg "$stuff"/config/pap "$app/stuff/config/"
cp "$stuff"/profiles/project_folders.txt "$app/stuff/profiles/"
cp -R "$stuff"/profiles/layouts/settings "$app/stuff/profiles/layouts/"
mkdir -p "$app/stuff/library/shaders"
cp "$stuff"/library/shaders/*.xml "$app/stuff/library/shaders/"
# the three basic scenes of the reference project (step 18f), in their
# project (scenes.xml says which), with the levels they use
project=$root/tests/fixtures/reference_project
dst=$app/project/reference_project
mkdir -p "$dst/scenes" "$dst/drawings"
cp "$project"/reference_project_otprj.xml "$dst/"
cp "$project"/scenes/scenes.xml "$project"/scenes/vector_basic.tnz \
   "$project"/scenes/raster_png_basic.tnz "$project"/scenes/toonz_raster_basic.tnz \
   "$dst/scenes/"
# one with depth and one with a Plastic deformation, for the viewer (step 5 of
# doc/nexttoonz_phase3_canvas.md)
cp "$project"/scenes/stage_showcase.tnz "$project"/scenes/plastic_basic.tnz \
   "$dst/scenes/"
cp "$levels"/arm.* "$levels"/vec_markers.pli "$dst/drawings/"
# and its scenes with effects (step 19h)
cp "$project"/scenes/fx_blur_over_colorcard.tnz "$project"/scenes/particles_basic.tnz \
   "$project"/scenes/fx_sweep_iwa_a.tnz "$project"/scenes/shader_fx.tnz \
   "$dst/scenes/"
cp "$levels"/vec_blurred.* "$levels"/card_main.*.png "$levels"/card_back.*.png \
   "$levels"/card_ref.*.png "$dst/drawings/"
cp "$levels"/tz_rect.tlv "$levels"/tz_rect.tpl "$levels"/vec_circle.pli \
   "$levels"/bg_gradient.0*.png "$dst/drawings/"
codesign --force --sign - "$app" > /dev/null 2>&1 ||
  fail "给演示程序签名（本机的临时签名）失败。"
echo "  （用了 $((SECONDS - started)) 秒）"
echo "做好了：$app"
[ "$build_only" = 0 ] || exit 0

# --- an iPad simulator
xcrun simctl list runtimes available 2>/dev/null | grep -q '^iOS' ||
  fail "没有 iOS 模拟器的运行环境（runtime）。" \
       "打开 Xcode > Settings（设置）> Components（组件），下载一个 iOS 模拟器（iOS Simulator）。"
device=${NEXTTOONZ_IOS_SIMULATOR:-$(xcrun simctl list devices available |
    grep -m1 'iPad' | sed -E 's/.*\(([0-9A-F-]{36})\).*/\1/' || true)}
if [ -z "$device" ]; then
  type=$(xcrun simctl list devicetypes | grep -m1 'iPad' |
      sed -E 's/.*\((com\.apple[^)]*)\).*/\1/' || true)
  runtime=$(xcrun simctl list runtimes available | grep -m1 '^iOS' |
      awk '{print $NF}')
  [ -n "$type" ] || fail "这个 Xcode 里没有 iPad 的模拟器机型。" \
      "打开 Xcode > Window > Devices and Simulators，加一台 iPad 模拟器。"
  device=$(xcrun simctl create "NextToonz iPad" "$type" "$runtime") ||
    fail "新建 iPad 模拟器失败。" "打开 Xcode > Window > Devices and Simulators，手动加一台 iPad 模拟器。"
fi
echo "启动 iPad 模拟器……"
xcrun simctl boot "$device" 2> /dev/null || true
open -a Simulator --args -CurrentDeviceUDID "$device" || true
xcrun simctl bootstatus "$device" -b > /dev/null ||
  fail "iPad 模拟器没能启动。" "打开 Simulator 应用看看出了什么问题，再运行一次本脚本。"
xcrun simctl install "$device" "$app" ||
  fail "把演示程序装进模拟器失败。"
xcrun simctl launch "$device" org.nexttoonz.demo > /dev/null ||
  fail "演示程序没能启动。" "在模拟器的主屏上找 \"NextToonz Demo\" 图标，点一下试试。"

cat <<'EOF'

演示程序已经在 iPad 模拟器里打开了（Simulator 窗口）。怎么试：
  1. 点上方的前三个分段，切换三个关卡：Toonz 栅格（tlv）、矢量（pli）、全彩（png 序列）。
  2. 拖下方的滑杆换帧，或者点 Play 播放。
  3. 在矢量关卡上按住 Option 键、用鼠标拖动来"双指"缩放：松手后画面会按新的倍率重新画，边缘始终清晰（这是我们自己的画布 IR 和 Skia 在画）；栅格关卡放大就是普通的插值。
  4. 左下角的小字是：关卡名、格式、帧号、画面尺寸，以及读出并画出这一帧用了多少毫秒。
  5. 点上方第四个分段"Scene"：下面会出现五个场景（前三个是基本的三种关卡，stage_showcase 列多，
     plastic_basic 带 Plastic 变形——图标不画变形，所以这里是直的），由 toonzlib 读入、在相机台上画出（和桌面版场景图标、打印用的
     是同一种画法）。拖滑杆换帧、点 Play 播放；左下角是场景名、帧号、画面尺寸和画这一帧
     用的毫秒数。
     场景上方一排按钮改的是这个场景的摄影表，用的是桌面版同一套命令：Hold longer（当前帧的
     画多停一格）、Duplicate column（把最后一列复制一份）、Delete cells（删掉当前帧的格子，后面的
     往上移）、Undo、Redo。左下角多两行：表有几列、当前帧每列是哪张画；历史里走到第几步。
     只改内存里的场景，文件不动；换一个场景再编辑，上一个场景的历史就清空。
  6. 点第五个分段"Fx"：下面出现四个带特效的场景，由核心的特效库渲染（与桌面的 tcomposer 走同一条路）：
     Blur（色卡上的模糊）、Particles（粒子）、One fx a frame（每一帧是一种不同的特效，左下角写着名字，
     拖滑杆一帧帧看）、Shader fx（太阳光晕，桌面版用显卡画，这里在 CPU 上画）。iPad 上还没有的特效（Bloom）
     不画出来，左下角会有一行 ⚠️ 说明少了什么，这是预期的。
  7. 点第六个分段"Viewer"：同样这些场景，像桌面版的画布那样看：相机外面也看得到，有圆盘、相机底色、
     相机框、安全框、规格框，上方一排按钮逐样开关。一根手指（鼠标拖动）平移；按住 Option 键拖动
     是双指缩放；连点两下回到原处。每动一下都由核心在 CPU 上按屏幕像素重新画，左下角是毫秒数。
     只能看，不能画。相机名和规格框的数字用系统字体写。
     plastic_basic 在这里是弯的，上面的绿线是网格。按钮"3D"换成 3D 视图：一根手指转动，两根手指平移、
     缩放，连点两下回到原处。看得到相机照到的范围，和各列在地面、墙上的投影线。
EOF
