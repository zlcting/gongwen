#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
cmake -S . -B .build/native -G Ninja -DCMAKE_BUILD_TYPE=Release
bash tools/cross.sh core/{roles,format,font_catalog}.cpp third_party/pugi/pugixml.cpp third_party/miniz/{miniz,miniz_zip,miniz_tdef,miniz_tinfl}.c apps/windows/{main.cpp,settings.cpp,profiles.cpp,fonts.cpp,app.rc}
python3 tests/mingw_strings.py .build/win/GongWen.map
