# SPDX-License-Identifier: Apache-2.0
"""Generate compact Mandarin G2P tables for the C++ Kokoro frontend.

The tables are derived from pypinyin + misaki's pinyin-to-IPA mapping at
development time. The shipped C++ app only reads the generated TSV resources.
"""
import json
import pathlib
import re
import sys

from pypinyin import Style, lazy_pinyin
from misaki import zh
from misaki.transcription import pinyin_to_ipa
from misaki.zh_frontend import ZH_MAP

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "src" / "assets" / "zh"
VOCAB = (
    ROOT / "models" / "kokoro" / "Kokoro-82M-v1.1-zh-ONNX-fp16" / "tokenizer.json"
)

OUT.mkdir(parents=True, exist_ok=True)
allowed = set(json.loads(VOCAB.read_text(encoding="utf-8"))["model"]["vocab"])


def ipa_for(pinyin: str) -> str:
    # Match misaki ZHG2P.py2ipa + legacy_call exactly: first variant, official
    # retone mapping, then drop the combining mark (CHAR 815).
    return "".join(zh.ZHG2P.retone(p) for p in pinyin_to_ipa(pinyin)[0]).replace(
        chr(815), ""
    )


def bopomofo_for(pinyin: str, char: str) -> str:
    initial = lazy_pinyin(char, style=Style.INITIALS)[0]
    final = lazy_pinyin(char, style=Style.FINALS_TONE3)[0]
    # Misaki rule: zhi/chi/shi/ri and zi/ci/si use apical vowels, not /i/.
    if re.match(r"i\d", final):
        if initial in ("z", "c", "s"):
            final = final.replace("i", "ii", 1)
        elif initial in ("zh", "ch", "sh", "r"):
            final = final.replace("i", "iii", 1)
    tone = final[-1:] if final[-1:].isdigit() else "5"
    plain = final[:-1] if final[-1:].isdigit() else final
    return ZH_MAP.get(initial, initial) + ZH_MAP.get(plain, plain) + tone


char_rows = []
pinyins = set()
pinyin_example = {}
for codepoint in range(0x3400, 0xA000):
    char = chr(codepoint)
    try:
        result = lazy_pinyin(char, style=Style.TONE3, neutral_tone_with_five=True)
    except Exception:
        continue
    if not result:
        continue
    pinyin = result[0]
    if not pinyin or any(ch.isspace() for ch in pinyin):
        continue
    char_rows.append((char, pinyin))
    pinyins.add(pinyin)
    pinyin_example.setdefault(pinyin, char)

(OUT / "pinyin.tsv").write_text(
    "".join(f"{char}\t{pinyin}\n" for char, pinyin in char_rows), encoding="utf-8"
)

ipa_rows = []
for pinyin in sorted(pinyins):
    try:
        ipa_rows.append((pinyin, ipa_for(pinyin)))
    except Exception as exc:  # pragma: no cover - diagnostic only
        print(f"skip {pinyin}: {exc}", file=sys.stderr)
(OUT / "pinyin_ipa.tsv").write_text(
    "".join(f"{pinyin}\t{ipa}\n" for pinyin, ipa in ipa_rows), encoding="utf-8"
)

bopomofo_rows = []
for pinyin in sorted(pinyins):
    try:
        bopomofo_rows.append((pinyin, bopomofo_for(pinyin, pinyin_example[pinyin])))
    except Exception as exc:  # pragma: no cover - diagnostic only
        print(f"skip bopomofo {pinyin}: {exc}", file=sys.stderr)
(OUT / "pinyin_bopomofo.tsv").write_text(
    "".join(f"{pinyin}\t{phones}\n" for pinyin, phones in bopomofo_rows),
    encoding="utf-8",
)

print(f"chars={len(char_rows)} pinyins={len(ipa_rows)} bopomofo={len(bopomofo_rows)}")
