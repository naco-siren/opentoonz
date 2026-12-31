#!/bin/bash
# Builds NextToonzNative, the application on AppKit (section 7 of
# doc/nexttoonz_native_shell_tools.md), and starts it on a copy of the
# reference project, away from the settings in use.
#
#   tools/appkit/run.sh [--fresh] [--build-only] [<scene>]
#
# Run from anywhere in the checkout. <scene> is the name of a scene of
# tests/fixtures/reference_project (default stage_showcase). What is drawn and
# saved goes to the copy, <local>/runs/native/reference_project, and the
# settings to <local>/runs/native/stuff; what it keeps in the user's Library
# (the copies for recovering a scene) to <local>/runs/native/home. All stay from
# one run to the next; --fresh sets them aside and makes new ones.
#
# What it says to the person running it is in Chinese: it is for the
# project's owner to try.
set -euo pipefail

root=$(cd "$(dirname "$0")/../.." && pwd)
local=${NEXTTOONZ_LOCAL:-$(dirname "$(git -C "$root" rev-parse --path-format=absolute --git-common-dir)")/local}
place=$local/runs/native
project=$place/reference_project stuff=$place/stuff home=$place/home
build=$root/build/noqt
fresh=0 build_only=0 scene=stage_showcase
for a in "$@"; do
  case $a in
    --fresh) fresh=1 ;;
    --build-only) build_only=1 ;;
    -h|--help) sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    -*) echo "没有这个选项：$a" >&2; exit 2 ;;
    *) scene=$(basename "$a" .tnz) ;;
  esac
done

fail() {
  echo >&2
  echo "出错了：$1" >&2
  [ -z "${2:-}" ] || echo "怎么办：$2" >&2
  exit 1
}

# Before anything is copied there or set aside: never the settings and scenes
# somebody uses, which run_app.py knows (and keeps the program from)
for d in "$project" "$stuff" "$home"; do
  [ ! -L "$d" ] || fail "$d 是一个链接，不往里面放东西。" "删掉这个链接再运行。"
  python3 "$root/tools/sandbox/run_app.py" --check "$d" ||
    fail "$d 碰到了真的设置或场景的目录，什么也没有做。" "看看 NEXTTOONZ_LOCAL 指着哪里。"
done

[ -f "$root/tests/fixtures/reference_project/scenes/$scene.tnz" ] ||
  fail "参考工程里没有场景 ${scene}。" \
       "可用的在 tests/fixtures/reference_project/scenes/，写文件名就行，不带 .tnz。"
for tool in cmake ninja; do
  command -v $tool > /dev/null || fail "找不到 ${tool}。" "在终端运行：brew install $tool"
done

log=$(mktemp -t nexttoonz_native)
# the libtiff of thirdparty/ is built in its own folder, once per checkout
tiff=$root/thirdparty/tiff-4.0.3
if [ ! -f "$tiff/libtiff/.libs/libtiff.a" ]; then
  echo "编 libtiff（每个检出一次，一两分钟，不下载）……"
  flags="-fPIC -mmacosx-version-min=$(. "$root/tools/setup/versions.env" && echo "$macos_min")"
  (cd "$tiff" && CFLAGS=$flags CXXFLAGS=$flags ./configure --disable-lzma --disable-jbig && make -j4) > "$log" 2>&1 ||
    { tail -20 "$log" >&2; fail "编 libtiff 失败，完整的输出在 ${log}。"; }
fi
[ "$build_only" = 0 ] || . "$(dirname "$0")/../macos/quietly.sh"
echo "编译（第一次要几分钟，之后只编改过的）……"
started=$SECONDS
if [ ! -f "$build/build.ninja" ]; then
  (cd "$root" && cmake --preset noqt) > "$log" 2>&1 ||
    { tail -20 "$log" >&2; fail "配置失败，完整的输出在 ${log}。"; }
fi
cmake --build "$build" --target NextToonzNative > "$log" 2>&1 ||
  { grep -E -A5 "error|FAILED" "$log" | head -40 >&2; fail "编译失败，完整的输出在 ${log}。"; }
rm "$log"
app=$build/toonz/sources/appkit/NextToonzNative.app
echo "  （用了 $((SECONDS - started)) 秒）"
echo "做好了：$app"
[ "$build_only" = 0 ] || exit 0

mkdir -p "$place"
if [ $fresh = 1 ]; then
  aside=$(date +%Y-%m-%d_%H%M%S)
  for d in "$project" "$stuff" "$home"; do [ ! -d "$d" ] || mv "$d" "$d.$aside"; done
fi
# what this checkout has now, and beside it what the program has kept there
rsync -a --exclude /profiles/env --exclude '/profiles/layouts/settings.*' \
  --exclude /profiles/layouts/personal --exclude /projects --exclude /sandbox "$root/stuff/" "$stuff/"
[ -d "$project" ] || cp -R "$root/tests/fixtures/reference_project" "$project"
echo "画的和存的都在这份副本里：$project"
echo "设置（笔粗、窗口大小等）在 ${stuff}，下次打开还在；--fresh 重新开始"
echo "（工具用菜单 Tools 或 B、S、H、Z 键；关掉窗口或 Command-Q 退出）"
exec python3 "$root/tools/sandbox/run_app.py" --timeout 0 --stuff "$stuff" --home "$home" -- \
    "$app/Contents/MacOS/NextToonzNative" "$project/scenes/$scene.tnz"
