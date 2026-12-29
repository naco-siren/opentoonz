#!/bin/bash
# Builds the iPad demo shell (toonz/sources/ios_demo, step 14.1 of
# doc/nexttoonz_core_noqt.md) for the iOS simulator, installs it in an iPad
# simulator, starts it and takes a picture of its screen. The simulator is on
# the Mac that NEXTTOONZ_IOS_HOST names, by default not this one
# (simulator.sh). It has no window there; --show opens one, for who sits at it.
#
#   tools/ios/run_demo.sh [--build-only | --show] [<skia-pack dir>]
#
# Run from anywhere in the checkout. <skia-pack dir> is the unpacked
# skia-pack for the simulator of this Mac (iosSim-Release-x64 on Intel,
# iosSim-Release-arm64 on Apple Silicon); by default NEXTTOONZ_IOS_SKIA, or
# the one in the machine-local cache that every worktree shares
# (tools/setup/skia_pack_dir.sh). --build-only stops
# after making the app (CI). NEXTTOONZ_IOS_SIMULATOR picks the simulator
# (a name or UDID); by default our own, "NextToonz iPad", made if it is not
# there. If the script started it, it shuts it down, with --show
# after waiting for the return key; without a terminal to press it in, the simulator stays on.
# NEXTTOONZ_IOS_DEMO_WORK is where it builds (default build/ios-demo).
#
# What it says to the person running it is in Chinese: it is for the
# project's owner to try.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
build_only=0 show=0
case "${1:-}" in
  --build-only) build_only=1; shift ;;
  --show) show=1; shift ;;
esac
arch=$(uname -m)
skia=${1:-${NEXTTOONZ_IOS_SKIA:-}}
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
if [ -z "$skia" ]; then
  skia_arch=iosSim-$([ "$arch" = x86_64 ] && echo x64 || echo arm64)
  skia=$("$root/tools/setup/skia_pack_dir.sh" "$skia_arch" 2>&1) ||
    fail "本机的共用缓存里没有 iOS 模拟器用的 Skia 预编译包。" \
         "在终端运行下面这一行（从 GitHub 下载 30 到 60 MB，放进共用缓存），然后再运行一次本脚本：
$(tail -n 1 <<< "$skia")"
fi
ls "$skia"/out/*/libskia.a > /dev/null 2>&1 ||
  fail "指定的目录里没有 Skia 预编译包（skia-pack）：$skia" \
       "核对参数或 NEXTTOONZ_IOS_SKIA；都不给，就用本机共用缓存里的那一份。"
tiff_config=$root/thirdparty/tiff-4.0.3/libtiff/tif_config.h
if [ ! -f "$tiff_config" ] || grep -qE '^#define (LZMA|JBIG)_SUPPORT' "$tiff_config"; then
  fail "这个检出里的 libtiff 还没配置过，或者配置带上了 iPad 没有的库（lzma、jbig）。" \
       "在终端运行下面这一行（一两分钟，不下载），然后再运行一次本脚本：
  (cd $(printf %q "$root/thirdparty/tiff-4.0.3") && CFLAGS=-fPIC CXXFLAGS=-fPIC ./configure --disable-lzma --disable-jbig && make)"
fi

"$root/tools/mypaint/libmypaint_src.sh" > /dev/null 2>&1 ||
  fail "本机的共用缓存里没有 libmypaint 的源码（全彩画笔用），或者它的校验和不对。" \
       "在终端运行下面这一行（从 GitHub 下载 0.5 MB，放进共用缓存），然后再运行一次本脚本：
  $(printf %q "$root/tools/mypaint/libmypaint_src.sh") --fetch"

# --- the core, as the iPad tests build it, and the app
[ "$build_only" = 0 ] || . "$root/tools/macos/quietly.sh"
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
    "$root/toonz/sources/tnzapple/ttextoutlines_apple.cpp" \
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
# the licences of what is linked in (the button "Licences")
mkdir -p "$app/licences"
for l in LICENSE LICENSE_{boost,filetga,flowblur_lic,kissfft,libjpeg,libjpeg-turbo,libmypaint} \
         LICENSE_{libpng,libtiff,lz4,skia,spidersymbol,superlu,tinyexr_openexr,dwango}; do
  cp "$root/stuff/doc/LICENSE/$l.txt" "$app/licences/" ||
    fail "缺许可证文字 stuff/doc/LICENSE/$l.txt。"
done
codesign --force --sign - "$app" > /dev/null 2>&1 ||
  fail "给演示程序签名（本机的临时签名）失败。"
echo "  （用了 $((SECONDS - started)) 秒）"
echo "做好了：$app"
[ "$build_only" = 0 ] || exit 0

# --- an iPad simulator
. "$root/tools/ios/simulator.sh"
ios_on true || fail "连不上放模拟器的那台 Mac（$NEXTTOONZ_IOS_HOST）。" \
    "看它开着没有。演示程序已经编好，在 $app。"
ios_on xcrun simctl list runtimes available 2>/dev/null | grep -q '^iOS' ||
  fail "$NEXTTOONZ_IOS_HOST 上没有 iOS 模拟器的运行环境（runtime）。" \
       "在那台 Mac 上打开 Xcode > Settings（设置）> Components（组件），下载一个 iOS 模拟器（iOS Simulator）。"
echo "启动 iPad 模拟器（在 $NEXTTOONZ_IOS_HOST 上）……"
trap ios_simulator_done EXIT
ios_simulator_boot ||
  fail "iPad 模拟器没能启动。" \
       "看上面的报错；设了 NEXTTOONZ_IOS_SIMULATOR 的话，核对名字。"
device=$ios_device
ios_put "$app" || fail "把演示程序拷过去失败，上面是原因。"
ios_on xcrun simctl install "$device" "$ios_put_at" ||
  fail "把演示程序装进模拟器失败。"
[ $show = 0 ] || ios_on open -a Simulator --args -CurrentDeviceUDID "$device" || true
ios_on xcrun simctl launch "$device" org.nexttoonz.demo > /dev/null ||
  fail "演示程序没能启动。"

if [ $show = 0 ]; then  # no window anywhere: a picture of its screen
  sleep 5
  ios_there
  ios_on xcrun simctl io "$device" screenshot "$ios_folder/screen.png" > /dev/null 2>&1 &&
    ios_on cat "$ios_folder/screen.png" > "$work/screen.png" ||
    fail "截不到模拟器的屏幕。"
  echo "演示程序在 $NEXTTOONZ_IOS_HOST 的模拟器里起来了，屏幕的截图：$work/screen.png"
  echo "要在那台 Mac 前面动手试：$0 --show"
  exit 0
fi

cat <<'EOF'

演示程序已经在那台 Mac 的 iPad 模拟器里打开了（Simulator 窗口）。怎么试：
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
  8. 右下角的"Licences"：程序里用到的各个库的许可证文字，往下滚动，点右上角的勾关掉。
EOF

[ -n "$ios_booted_here" ] || exit 0  # it was on before: it stays on
echo
if [ -t 0 ]; then
  read -r -p "试完了按回车键，关掉这台模拟器：" _ || true
else
  ios_booted_here=  # nobody to press it: do not shut it under their eyes
  echo "试完了在那台 Mac 上关掉这台模拟器：xcrun simctl shutdown $device"
fi
