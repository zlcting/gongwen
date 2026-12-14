"""Check LLD's i686 map for the string ABI mismatch that crashed file import."""
from pathlib import Path
import sys


def check_map(lines):
    # Only public definitions have an address, symbol, RVA and object owner.
    # Ignore private GCC clones (.isra.0) and section descriptions.
    expected = {
        f"basic_stringI{char}St11char_traitsI{char}ESaI{char}EE{method}"
        for char in ("c", "w")
        for method in ("6substrEjj", f"12_M_constructIPK{char}EEvT_S8_St20forward_iterator_tag")
    }
    for line in lines:
        fields = line.split()
        if len(fields) < 4 or not fields[1].startswith("__Z"):
            continue
        for suffix in tuple(expected):
            if fields[1].endswith(suffix):
                if not fields[-1].endswith(".cpp.obj") or ":" in fields[-1]:
                    raise SystemExit(f"Unexpected i686 string implementation: {line.strip()}")
                expected.remove(suffix)
    if expected:
        raise SystemExit(f"Check toolchain or LLD map format. Missing: {sorted(expected)}")


if __name__ == "__main__":
    check_map(Path(sys.argv[1]).read_text(encoding="utf-8").splitlines())
    print("i686 string ABI: narrow and wide substr and constructors from Clang objects")
