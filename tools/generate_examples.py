# SPDX-License-Identifier: MIT
"""Generate C++ built-in example arrays from sample/中英文示例.txt."""
import pathlib

ROOT = pathlib.Path(__file__).resolve().parents[1]
SOURCE = ROOT / "sample" / "中英文示例.txt"
OUTPUT = ROOT / "src" / "assets" / "examples" / "Examples.h"


def is_chinese(text: str) -> bool:
    return any("\u3400" <= ch <= "\u9fff" or "\uf900" <= ch <= "\ufaff" for ch in text)


def escape(text: str) -> str:
    return text.replace("\\", "\\\\").replace('"', '\\"')


def main() -> None:
    chinese = []
    english = []
    for line in SOURCE.read_text(encoding="utf-8-sig").splitlines():
        line = line.strip()
        if not line:
            continue
        (chinese if is_chinese(line) else english).append(line)

    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    body = [
        "// SPDX-License-Identifier: MIT",
        "// Generated from sample/中英文示例.txt by tools/generate_examples.py.",
        "#pragma once",
        "",
        "#include <cstddef>",
        "",
        "namespace earthvo {",
        "namespace examples {",
        "",
        f"inline constexpr const wchar_t* Chinese[] = {{",
    ]
    body.extend(f'    L"{escape(line)}",' for line in chinese)
    body.extend([
        "};",
        "",
        f"inline constexpr size_t ChineseCount = {len(chinese)};",
        "",
        "inline constexpr const wchar_t* English[] = {",
    ])
    body.extend(f'    L"{escape(line)}",' for line in english)
    body.extend([
        "};",
        "",
        f"inline constexpr size_t EnglishCount = {len(english)};",
        "",
        "} // namespace examples",
        "} // namespace earthvo",
        "",
    ])
    OUTPUT.write_text("\n".join(body), encoding="utf-8")
    print(f"chinese={len(chinese)} english={len(english)} -> {OUTPUT}")


if __name__ == "__main__":
    main()
