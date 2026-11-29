# SPDX-License-Identifier: Apache-2.0
"""Generate compact Mandarin G2P tables for the C++ Kokoro frontend.

The tables are derived from pypinyin + misaki's pinyin-to-IPA mapping at
development time. The shipped C++ app only reads the generated TSV resources.
"""
import json
import pathlib
import sys

from pypinyin import Style, lazy_pinyin
from misaki import zh
from misaki.transcription import pinyin_to_ipa

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "src" / "assets" / "zh"
VOCAB = ROOT / "build" / "Release" / "models" / "kokoro" / "Kokoro-82M-v1.0-ONNX" / "tokenizer.json"

OUT.mkdir(parents=True, exist_ok=True)
allowed = set(json.loads(VOCAB.read_text(encoding="utf-8"))["model"]["vocab"])


def ipa_for(pinyin: str) -> str:
    # Match misaki ZHG2P.py2ipa + legacy_call exactly: first variant, official
    # retone mapping, then drop the combining mark (CHAR 815).
    return "".join(zh.ZHG2P.retone(p) for p in pinyin_to_ipa(pinyin)[0]).replace(
        chr(815), ""
    )


char_rows = []
pinyins = set()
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

print(f"chars={len(char_rows)} pinyins={len(ipa_rows)}")
