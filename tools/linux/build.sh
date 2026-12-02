#!/bin/bash
# Linux test build used by Claude on this PC (no window needed: run under xvfb-run).
# raylib comes from build/_deps (fetched by the Windows build); objects are cached in build-linux/.
set -e
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$ROOT/build-linux"; mkdir -p "$OUT/obj"
INC="$OUT/include"
[ -d "$INC/X11" ] || { mkdir -p "$INC"; tar xzf "$ROOT/tools/linux/linux_headers.tar.gz" -C "$INC"; }
RL="$ROOT/build/_deps/raylib-src/src"
CFLAGS="-O2 -D_GNU_SOURCE -DPLATFORM_DESKTOP_GLFW -D_GLFW_X11 -DGRAPHICS_API_OPENGL_33 -I$RL -I$RL/external/glfw/include -I$INC"
for f in rcore rshapes rtextures rtext rmodels utils raudio rglfw; do
  o="$OUT/obj/$f.o"; [ -f "$o" ] || gcc -c $CFLAGS -w "$RL/$f.c" -o "$o" &
done
wait
g++ -std=c++20 -O1 -w -I"$RL" -I"$RL/external/glfw/include" -I"$INC" "$ROOT"/src/*.cpp "$OUT"/obj/*.o /usr/lib/x86_64-linux-gnu/libGL.so.1 -lX11 -lm -lpthread -ldl -o "$OUT/Hollowroot"
echo "LINUX BUILD OK"
