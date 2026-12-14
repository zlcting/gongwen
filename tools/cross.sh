#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
. tools/zig-env.sh
root="$PWD/.build/debs/usr"
gcc="$root/lib/gcc/i686-w64-mingw32/12-win32"
sys="$root/i686-w64-mingw32"
cxx="$gcc/include/c++"
out=.build/win
mkdir -p "$out" dist
flags=(--target=i686-w64-windows-gnu -march=i686 -mno-sse2 -Os -ffunction-sections -fdata-sections -fno-ident
  -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -DUNICODE -D_UNICODE -DNOMINMAX
  -DMINIZ_NO_STDIO -DMINIZ_NO_TIME -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES
  -Icore -Ithird_party/pugi -Ithird_party/json -Ithird_party/miniz -I.build/native)
objects=()
for f in "${@}"; do
  obj="$out/$(basename "$f").obj"
  objects+=("$obj")
  if [[ "$f" == *.cpp ]]; then
    clang++ "${flags[@]}" -std=c++17 -include tools/mingw-string.h -nostdinc++ -isystem "$cxx" -isystem "$cxx/i686-w64-mingw32" -isystem "$cxx/backward" -isystem "$sys/include" -c "$f" -o "$obj"
  elif [[ "$f" == *.rc ]]; then
    zig rc /c 65001 /i apps/windows /fo "$obj.res" -- "$f"
    objects[ $((${#objects[@]}-1)) ]="$obj.res"
  else
    clang "${flags[@]}" -isystem "$sys/include" -c "$f" -o "$obj"
  fi
done
zig lld-link /lldmingw /alternatename:__image_base__=___ImageBase /machine:x86 /safeseh:no /subsystem:windows,6.01 /opt:ref /map:.build/win/GongWen.map /stack:8388608 /out:"${OUTPUT:-dist/GongWen.exe}" \
 "$sys/lib/crt2.o" "$gcc/crtbegin.o" "${objects[@]}" "$gcc/libstdc++.a" "$gcc/libgcc.a" "$gcc/libgcc_eh.a" \
 "$sys/lib"/lib{mingw32,mingwex,msvcrt,moldname,comdlg32,comctl32,shell32,gdi32,user32,ole32,advapi32,kernel32}.a "$gcc/crtend.o"
