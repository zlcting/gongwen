#!/bin/bash
# Build-only dependencies for Apple Silicon. Run from the project root.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."
mkdir -p .build/debs
if [[ ! -x .build/compiler/ziglang/zig ]]; then
  python3 -m pip install --no-deps --target .build/compiler ziglang==0.13.0
fi
cd .build/debs
while read -r digest file; do
  case "$file" in g*) path=g/gcc-mingw-w64 ;; *) path=m/mingw-w64 ;; esac
  if [[ ! -f "$file" ]]; then
    curl -fsSL --retry 2 "https://deb.debian.org/debian/pool/main/$path/$file" -o "$file"
  fi
  echo "$digest  $file" | shasum -a 256 -c -
  bsdtar -xOf "$file" data.tar.xz | bsdtar -xf -
done <<'DEBS'
de82029988c900fdcc3fa2b6bdbb4ceb917e18d031c92296c3304f0818b6d857  g++-mingw-w64-i686-win32_12.2.0-14+deb12u1+25.2+b1_arm64.deb
7e311b2fa07983032941cf9743172a10898f6bab91f7f3cb8cdb20462b59aebe  gcc-mingw-w64-i686-win32_12.2.0-14+deb12u1+25.2+b1_arm64.deb
1317a00bbbc3866a6d23ff177bc3f6c92ccbfc9489f8d5314bfac76cf60ffc19  mingw-w64-common_10.0.0-3_all.deb
359eb8e9c28f25916a80f20eed80d8f46efa73b0db8db712a6c95301cd13c25b  mingw-w64-i686-dev_10.0.0-3_all.deb
DEBS
