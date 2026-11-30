# SPDX-License-Identifier: MIT
"""Print app.rc entries and C++ avatar ID arrays for src/assets/avatars."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
AVATARS = ROOT / "src" / "assets" / "avatars"
GROUPS = [
    ("KOKORO", "Female"),
    ("KOKORO", "Male"),
    ("MOSS", "Female"),
    ("MOSS", "Male"),
]

print("// app.rc")
next_id = 1
ranges = {}
for engine, gender in GROUPS:
    files = sorted((AVATARS / engine / gender).glob("*.svg"))
    ids = []
    for path in files:
        rel = path.relative_to(ROOT).as_posix()
        print(f'{next_id:>3} SVG "../{rel}"')
        ids.append(next_id)
        next_id += 1
    ranges[(engine, gender)] = ids

print("\n// EarthvoVm.cpp")
for (engine, gender), ids in ranges.items():
    values = ", ".join(str(value) for value in ids)
    print(f"static const int {engine}_{gender.lower()}[] = {{{values}}};")
print(f"// total={next_id - 1}")
