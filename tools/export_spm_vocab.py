# SPDX-License-Identifier: MIT
"""Export a SentencePiece model to a compact C++-readable table.

The C++ runtime must not depend on Python, but tokenizer.model is a protobuf
file. This developer-only tool turns it into:

    id<TAB>piece(utf8)<TAB>score

which MossTokenizer can load directly. Run once when the model is updated:

    python tools/export_spm_vocab.py
"""
from __future__ import annotations

import argparse
from pathlib import Path

import sentencepiece as spm


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument(
        "--model",
        default="models/moss/MOSS-TTS-Nano-100M-ONNX/tokenizer.model",
    )
    parser.add_argument(
        "--output",
        default="resources/moss_spm_vocab.tsv",
    )
    args = parser.parse_args()

    model = Path(args.model).resolve()
    output = Path(args.output).resolve()
    processor = spm.SentencePieceProcessor(model_file=str(model))

    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("w", encoding="utf-8", newline="\n") as handle:
        for piece_id in range(processor.GetPieceSize()):
            piece = processor.IdToPiece(piece_id)
            score = processor.GetScore(piece_id)
            handle.write(f"{piece_id}\t{piece}\t{score:.9g}\n")
    print(f"wrote {processor.GetPieceSize()} pieces to {output}")


if __name__ == "__main__":
    main()
